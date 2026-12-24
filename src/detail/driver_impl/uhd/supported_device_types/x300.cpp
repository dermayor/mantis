//
// Created by Jon Kler on 4/16/25.
//

#include "mantis/detail/driver_impl/uhd/supported_device_types/x300.h"
#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"
#include <algorithm>

mantis::go::msdr::sptr mantis::supported_devices::x300::make(uhd::device_addr_t address, params::msdr_params& params) {
    auto usrp = driver_impl::uhd_i::init(address, params);

    return driver_impl::uhd_i::make_msdr(usrp, address, params);
}

const std::vector<double> mantis::supported_devices::x300::valid_mcrs = {200e6, 184.32e6};

mantis::errors::error_code mantis::supported_devices::x300::validate(const params::msdr_params& params) {

    const auto requested_mcr = driver_impl::uhd_i::parse_mcr(params, 200e6); // use 200MHz as default
    if (!requested_mcr.has_value() ||
        std::find(x300::valid_mcrs.begin(), x300::valid_mcrs.end(), *requested_mcr) == x300::valid_mcrs.end()) {
        return errors::error_code::INVALID_MCR;
    }

    return errors::error_code::SUCCESS;
}
