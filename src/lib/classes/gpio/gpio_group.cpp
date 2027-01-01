#include "mantis/lib/classes/gpio/gpio_group.h"
#include "mantis/detail/gpio/gpio_bank.h"

using ec = mantis::errors::error_code;

namespace {
    //! mask of a single pin given by the user. 0 is refused by the claim, and shifting too far would be undefined
    uint32_t to_mask(size_t num) { return num < mantis::interfaces::i_gpio::MAX_PINS ? 1U << num : 0; }
} // namespace

mantis::go::gpio_group::gpio_group(std::vector<size_t> _pins, std::unique_ptr<gpio::gpio_claim> _claim)
    : pins(std::move(_pins)), claim(std::move(_claim)) {}

mantis::go::gpio_group::~gpio_group() = default;

bool mantis::go::gpio_group::is_valid() const { return this->claim->is_valid(); }

ec mantis::go::gpio_group::set_output_all(bool level) {
    return this->claim->set_outputs(this->claim->get_mask(), level ? this->claim->get_mask() : 0);
}

ec mantis::go::gpio_group::set_input_all() { return this->claim->set_inputs(this->claim->get_mask()); }

ec mantis::go::gpio_group::write_all(bool level) {
    return this->claim->write(this->claim->get_mask(), level ? this->claim->get_mask() : 0);
}

ec mantis::go::gpio_group::write_levels(const std::vector<bool>& levels) {
    if (levels.size() != this->pins.size()) {
        return ec::INVALID_ARGUMENT;
    }
    uint32_t mask = 0;
    for (size_t i = 0; i < levels.size(); i++) {
        mask |= levels[i] ? to_mask(this->pins[i]) : 0;
    }
    return this->claim->write(this->claim->get_mask(), mask);
}

std::pair<ec, std::vector<bool>> mantis::go::gpio_group::read_all() {
    const auto [err, mask] = this->claim->read(this->claim->get_mask());
    if (err != ec::SUCCESS) {
        return {err, {}};
    }
    std::vector<bool> levels;
    for (const size_t num : this->pins) {
        levels.push_back((mask & to_mask(num)) != 0);
    }
    return {err, levels};
}

ec mantis::go::gpio_group::set_output(size_t num, bool level) {
    return this->claim->set_outputs(to_mask(num), level ? to_mask(num) : 0);
}

ec mantis::go::gpio_group::set_input(size_t num) { return this->claim->set_inputs(to_mask(num)); }

ec mantis::go::gpio_group::write(size_t num, bool level) {
    return this->claim->write(to_mask(num), level ? to_mask(num) : 0);
}

std::pair<ec, bool> mantis::go::gpio_group::read(size_t num) {
    const auto [err, levels] = this->claim->read(to_mask(num));
    return {err, levels != 0};
}
