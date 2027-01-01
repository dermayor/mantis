//
// Created by Jon Kler on 4/16/25.
//

#include "mantis/detail/driver_impl/uhd/supported_device_types/x400.h"
#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"
#include <algorithm>

mantis::go::msdr::sptr mantis::supported_devices::x400::make(uhd::device_addr_t address, params::msdr_params& params) {
    auto usrp = driver_impl::uhd_i::init(address, params);

    return driver_impl::uhd_i::make_msdr(usrp, address, params);
}

const std::vector<double> mantis::supported_devices::x400::valid_mcrs = {250e6, 245.76e6};

mantis::errors::error_code mantis::supported_devices::x400::validate(const params::msdr_params& params) {

    const auto requested_mcr = driver_impl::uhd_i::parse_mcr(params, 250e6); // use 250MHz as default
    if (!requested_mcr.has_value() ||
        std::find(x400::valid_mcrs.begin(), x400::valid_mcrs.end(), *requested_mcr) == x400::valid_mcrs.end()) {
        return errors::error_code::INVALID_MCR;
    }

    return errors::error_code::SUCCESS;
}
