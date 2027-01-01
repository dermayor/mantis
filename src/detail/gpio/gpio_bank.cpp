#include "mantis/detail/gpio/gpio_bank.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <exception>
#include <iterator>
#include <string>

using ec = mantis::errors::error_code;

namespace {
    std::vector<size_t> list_pins(const mantis::interfaces::i_gpio::uptr& driver) {
        auto pins = driver == nullptr ? std::vector<size_t>{} : driver->get_pins();
        if (std::ranges::any_of(pins, [](size_t num) { return num >= mantis::interfaces::i_gpio::MAX_PINS; })) {
            throw mantis::runtime_error("GPIO pin numbers must be lower than " +
                                        std::to_string(mantis::interfaces::i_gpio::MAX_PINS));
        }
        return pins;
    }
} // namespace

// ------------------------------------------------------------ bank
mantis::gpio::gpio_bank::gpio_bank(interfaces::i_gpio::uptr _driver)
    : pins(list_pins(_driver)), driver(std::move(_driver)) {}

std::vector<size_t> mantis::gpio::gpio_bank::get_taken() {
    std::lock_guard guard(this->lock);
    std::vector<size_t> nums;
    std::ranges::copy_if(this->pins, std::back_inserter(nums),
                         [this](size_t num) { return (this->taken >> num & 1U) != 0; });
    return nums;
}

void mantis::gpio::gpio_bank::close() {
    std::lock_guard guard(this->lock);
    this->free_pins(this->taken);
    this->driver.reset();
}

void mantis::gpio::gpio_bank::free_pins(uint32_t mask) noexcept {
    // pins which were never turned into outputs already are inputs
    if (const uint32_t changed = mask & this->outputs; changed != 0 && this->driver != nullptr && this->valid) {
        try {
            this->driver->set_inputs(changed);
        } catch (const std::exception& e) {
            utils::pwarn(std::string("Could not turn GPIO pins back into inputs: ") + e.what());
        }
    }
    this->taken &= ~mask;
    this->outputs &= ~mask;
}

// ------------------------------------------------------------ session
std::pair<ec, std::unique_ptr<mantis::gpio::gpio_claim>>
mantis::gpio::gpio_session::take(const std::vector<size_t>& nums) {
    const auto& pins = this->bank->get_pins();
    if (pins.empty()) {
        return {ec::GPIO_UNAVAILABLE, nullptr};
    }
    if (nums.empty()) {
        return {ec::INVALID_ARGUMENT, nullptr};
    }
    uint32_t mask = 0;
    for (const size_t num : nums) {
        if (std::ranges::find(pins, num) == pins.end()) {
            return {ec::INVALID_GPIO, nullptr};
        }
        if ((mask >> num & 1U) != 0) { // twice
            return {ec::INVALID_ARGUMENT, nullptr};
        }
        mask |= 1U << num;
    }

    std::lock_guard guard(this->bank->lock);
    if (!this->open) {
        return {ec::CHANNEL_CLOSED, nullptr};
    }
    if (!this->bank->valid) {
        return {ec::INVALID_SDR, nullptr};
    }
    if ((this->bank->taken & mask) != 0) {
        return {ec::GPIO_IN_USE, nullptr};
    }
    auto claim = std::make_unique<gpio_claim>(this->shared_from_this(), mask);
    this->bank->taken |= mask;
    this->held |= mask;
    return {ec::SUCCESS, std::move(claim)};
}

void mantis::gpio::gpio_session::close() noexcept {
    std::lock_guard guard(this->bank->lock);
    this->bank->free_pins(this->held);
    this->held = 0;
    this->open = false;
}

// ------------------------------------------------------------ claim
mantis::gpio::gpio_claim::~gpio_claim() {
    std::lock_guard guard(this->session->bank->lock);
    if (this->session->open) { // otherwise they are already free, and may even belong to someone else
        this->session->bank->free_pins(this->mask);
        this->session->held &= ~this->mask;
    }
}

bool mantis::gpio::gpio_claim::is_valid() const {
    std::lock_guard guard(this->session->bank->lock);
    return this->session->open && this->session->bank->valid;
}

template <typename Func> ec mantis::gpio::gpio_claim::use(uint32_t which, Func func) {
    if (which == 0 || (which & ~this->mask) != 0) {
        return ec::INVALID_GPIO;
    }
    auto& bank = *this->session->bank;
    std::lock_guard guard(bank.lock);
    if (!this->session->open) {
        return ec::CHANNEL_CLOSED;
    }
    if (!bank.valid || bank.driver == nullptr) {
        return ec::INVALID_SDR;
    }
    try {
        return func(bank);
    } catch (const std::exception& e) {
        utils::perror(std::string("GPIO failed: ") + e.what());
        return ec::GPIO_FAILURE;
    }
}

ec mantis::gpio::gpio_claim::set_inputs(uint32_t which) {
    return this->use(which, [&](gpio_bank& bank) {
        bank.driver->set_inputs(which);
        bank.outputs &= ~which;
        return ec::SUCCESS;
    });
}

ec mantis::gpio::gpio_claim::set_outputs(uint32_t which, uint32_t levels) {
    return this->use(which, [&](gpio_bank& bank) {
        bank.outputs |= which; // even if it fails, as it may have been done partially. This way it's undone later
        bank.driver->set_outputs(which, levels & which);
        return ec::SUCCESS;
    });
}

ec mantis::gpio::gpio_claim::write(uint32_t which, uint32_t levels) {
    return this->use(which, [&](gpio_bank& bank) {
        if ((which & ~bank.outputs) != 0) {
            return ec::GPIO_NOT_OUTPUT;
        }
        bank.driver->write(which, levels & which);
        return ec::SUCCESS;
    });
}

std::pair<ec, uint32_t> mantis::gpio::gpio_claim::read(uint32_t which) {
    uint32_t levels = 0;
    const ec err = this->use(which, [&](gpio_bank& bank) {
        levels = bank.driver->read() & which;
        return ec::SUCCESS;
    });
    return {err, levels};
}
