#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_gpio.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <memory>
#include <numeric>
#include <string>

namespace {
    //! on the x300 series this is the bank of radio A
    constexpr const char* BANK = "FP0";

    //! pin numbers first, first + 1, ..., first + count - 1
    std::vector<size_t> make_range(size_t first, size_t count) {
        std::vector<size_t> pins(count);
        std::iota(pins.begin(), pins.end(), first);
        return pins;
    }

    //! from the FPGA source and the manual of UHD, as there is no way to ask. Boards before revision 6 have no headers
    std::vector<size_t> get_b200_pins(const std::string& product) {
        if (product == "B210") {
            return make_range(0, 10); // 0 to 7 on J504, 8 and 9 on J400
        }
        if (product == "B200") {
            return make_range(8, 2); // only has J400
        }
        if (product.starts_with("B200mini") || product.starts_with("B205mini")) {
            return make_range(0, 8);
        }
        return {};
    }

    /**
     * @brief both radios of the x300 series have a bank, but there is a single connector. Each of its pins is connected
     * to one of them, so make sure that all belong to the one we use
     */
    std::vector<size_t> init_x300_pins(uhd::usrp::multi_usrp& usrp) {
        auto sources = usrp.get_gpio_src(BANK);
        if (std::ranges::any_of(sources, [](const auto& source) { return source != "RFA"; })) {
            std::ranges::fill(sources, "RFA");
            usrp.set_gpio_src(BANK, sources);
        }
        return make_range(0, sources.size());
    }
} // namespace

mantis::interfaces::i_gpio::uptr mantis::driver_impl::uhd_i::uhd_gpio::make(const uhd::usrp::multi_usrp::sptr& usrp,
                                                                            const params::msdr_params& params) {
    std::vector<size_t> pins;
    try {
        if (params.type == "b200") {
            pins = get_b200_pins(params.product);
        } else if (params.type == "x300") {
            pins = init_x300_pins(*usrp);
        }
    } catch (const std::exception& e) { // no reason not to use the rest of the device
        utils::pwarn(std::string("GPIO is not available: ") + e.what());
        return nullptr;
    }
    return pins.empty() ? nullptr : std::make_unique<uhd_gpio>(usrp, pins);
}

void mantis::driver_impl::uhd_i::uhd_gpio::set_inputs(uint32_t mask) {
    this->usrp->set_gpio_attr(BANK, "DDR", 0, mask);
}

void mantis::driver_impl::uhd_i::uhd_gpio::set_outputs(uint32_t mask, uint32_t levels) {
    // the direction has to be last, so that the pin never has the wrong level
    this->usrp->set_gpio_attr(BANK, "CTRL", 0, mask);
    this->usrp->set_gpio_attr(BANK, "OUT", levels, mask);
    this->usrp->set_gpio_attr(BANK, "DDR", mask, mask);
}

void mantis::driver_impl::uhd_i::uhd_gpio::write(uint32_t mask, uint32_t levels) {
    this->usrp->set_gpio_attr(BANK, "OUT", levels, mask);
}

uint32_t mantis::driver_impl::uhd_i::uhd_gpio::read() { return this->usrp->get_gpio_attr(BANK, "READBACK"); }
