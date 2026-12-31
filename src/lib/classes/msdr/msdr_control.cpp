#include "mantis/lib/classes/msdr/msdr_control.h"
#include "mantis/detail/gpio/gpio_bank.h"

using ec = mantis::errors::error_code;

mantis::go::msdr_control::msdr_control(std::shared_ptr<gpio::gpio_bank> bank)
    : session(std::make_shared<gpio::gpio_session>(std::move(bank))) {}

mantis::go::msdr_control::~msdr_control() = default;

bool mantis::go::msdr_control::has_gpio() const { return !this->get_gpio_pins().empty(); }

const std::vector<size_t>& mantis::go::msdr_control::get_gpio_pins() const {
    return this->session->get_bank().get_pins();
}

std::pair<ec, mantis::go::gpio_pin::sptr> mantis::go::msdr_control::get_gpio(size_t num) {
    auto [err, claim] = this->session->take({num});
    if (err != ec::SUCCESS) {
        return {err, nullptr};
    }
    return {err, std::make_shared<gpio_pin>(num, std::move(claim))};
}

std::pair<ec, mantis::go::gpio_group::sptr> mantis::go::msdr_control::get_gpio_group(const std::vector<size_t>& nums) {
    auto [err, claim] = this->session->take(nums);
    if (err != ec::SUCCESS) {
        return {err, nullptr};
    }
    return {err, std::make_shared<gpio_group>(nums, std::move(claim))};
}

void mantis::go::msdr_control::close() noexcept { this->session->close(); }
