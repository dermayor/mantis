//
// Created by Jon Kler on 6/9/25.
//

#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"
#include <mantis/detail/driver_impl/uhd/supported_device_types/b200.h>
#include <mantis/detail/utilities/prints.h>

static constexpr double lowest_valid_mcr = 5e6; // from uhd website
static constexpr double highest_valid_mcr = 61.44e6;

mantis::errors::error_code mantis::supported_devices::b200::validate(const params::msdr_params& params) {
    /// b200 series allows auto mcr;
    if (params.master_clock_rate.empty()) {
        mantis::utils::pwarn("Using Auto MCR");
        return errors::error_code::SUCCESS;
    }

    const auto requested_mcr = driver_impl::uhd_i::parse_mcr(params, lowest_valid_mcr);
    if (!requested_mcr.has_value() || *requested_mcr < lowest_valid_mcr || *requested_mcr > highest_valid_mcr) {
        return errors::error_code::INVALID_MCR;
    }

    return errors::error_code::SUCCESS;
}

mantis::go::msdr::sptr mantis::supported_devices::b200::make(uhd::device_addr_t address, params::msdr_params& params) {

    auto usrp = driver_impl::uhd_i::init(address, params);

    return driver_impl::uhd_i::make_msdr(usrp, address, params);
}
