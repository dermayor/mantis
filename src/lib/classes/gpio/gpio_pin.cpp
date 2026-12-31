#include "mantis/lib/classes/gpio/gpio_pin.h"
#include "mantis/detail/gpio/gpio_bank.h"

using ec = mantis::errors::error_code;

mantis::go::gpio_pin::gpio_pin(size_t _num, std::unique_ptr<gpio::gpio_claim> _claim)
    : num(_num), claim(std::move(_claim)) {}

mantis::go::gpio_pin::~gpio_pin() = default;

bool mantis::go::gpio_pin::is_valid() const { return this->claim->is_valid(); }

ec mantis::go::gpio_pin::set_output(bool level) {
    return this->claim->set_outputs(this->claim->get_mask(), level ? this->claim->get_mask() : 0);
}

ec mantis::go::gpio_pin::set_input() { return this->claim->set_inputs(this->claim->get_mask()); }

ec mantis::go::gpio_pin::write(bool level) {
    return this->claim->write(this->claim->get_mask(), level ? this->claim->get_mask() : 0);
}

std::pair<ec, bool> mantis::go::gpio_pin::read() {
    const auto [err, levels] = this->claim->read(this->claim->get_mask());
    return {err, levels != 0};
}
