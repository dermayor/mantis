//
// Created by Jon Kler on 4/7/25.
//

#pragma once

#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <mantis/lib/errors/error_codes.h>
#include <vector>

namespace mantis::interfaces {
    /**
     * @brief class to find and initialize sdrs. To be implemented by all driver types
     * crtp used to allow for static inheritance-like behavior
     */
    template <typename DriverDeviceFinder> class i_device_finder {
      public:
        /**
         * @brief finds requested number of sdrs and initializes them before placing in the provided vector.
         * @param required_num num sdrs to init, use 0 to init all
         * @param o_initialized_sdrs  vector which will be filled with initialized msdr objects
         * @param params msdr params to search for/use for init
         * @return SUCCESS if at least required_num sdrs were initialized
         */
        [[nodiscard]] static errors::error_code init(unsigned int required_num,
                                                     std::vector<go::msdr::sptr>& o_initialized_sdrs,
                                                     const params::msdr_params& params) {
            return DriverDeviceFinder::init(required_num, o_initialized_sdrs, params);
        }

        /**
         * @brief return params of all sdrs which are available for connection (i.e. not already managed by mantis)
         * @param params params to search/filter by
         */
        [[nodiscard]] static std::vector<params::msdr_params> find_unused(const params::msdr_params& params) {
            return DriverDeviceFinder::find_unused(params);
        }

        /**
         * @brief return number of sdrs available for connection
         * @param params params to search/filter by
         */
        [[nodiscard]] static size_t get_num_connected_unused(const params::msdr_params& params) {
            return DriverDeviceFinder::get_num_connected_unused(params);
        }
    };
} // namespace mantis::interfaces
