//
// Created by Jon Kler on 6/5/25.
//
//
#include "mantis/detail/driver_impl/uhd/supported_device_types/unknown.h"
#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"
#include "mantis/detail/utilities/prints.h"

mantis::errors::error_code mantis::supported_devices::unknown::validate(const params::msdr_params& params) {

    utils::pwarn("Using unsupported UHD device. Skipping config arg validation");

    return errors::error_code::SUCCESS;
}

mantis::go::msdr::sptr mantis::supported_devices::unknown::make(uhd::device_addr_t address,
                                                                params::msdr_params& params) {

    auto usrp = driver_impl::uhd_i::init(address, params);

    utils::pwarn("Using unsupported UHD device, attempting to initialize 1 Tx and rx channel");
    return driver_impl::uhd_i::make_msdr(usrp, address, params, 1);
}
