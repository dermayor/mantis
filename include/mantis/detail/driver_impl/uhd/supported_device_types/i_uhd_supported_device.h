//
// Created by Jon Kler on 4/15/25.
//

#pragma once

#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <mantis/lib/errors/error_codes.h>
#include <uhd/usrp/multi_usrp.hpp>
#include <utility>

namespace mantis::interfaces {
    /**
     * @brief helper class used to validate certain params (mainly master_clock_rate) when configuring a known sdr type
     * so we dont, for example, try to configure a b200 with a 200MHz MCR.
     * Uses crtp for static virtual-function-like behavior
     */
    template <typename Device> class i_uhd_supported_device {
      public:
        /**
         * makes msdr
         * @param address uhd device address
         * @param params params to configure by
         * @note calls validate() before attempting initialization
         * @return SUCCESS and a ptr if succeeded, nullptr and the validation error if validation failed
         */
        static std::pair<errors::error_code, mantis::go::msdr::sptr> make(uhd::device_addr_t address,
                                                                          params::msdr_params& params) {
            if (const auto err = Device::validate(params); !errors::succeeded(err)) {
                return {err, nullptr};
            }
            return {errors::error_code::SUCCESS, Device::make(address, params)};
        }
    };
} // namespace mantis::interfaces
