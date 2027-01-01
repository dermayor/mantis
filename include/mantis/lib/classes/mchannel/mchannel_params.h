//
// Created by Jon Kler on 6/8/25.
//

#pragma once

#include <cstddef>

namespace mantis::params {
    /**
     * @brief Struct to hold mchannel parameters
     * @param channel_num sdr channel num, starting from 0
     * @param is_valid initial validity of the channel. Live state is held by the channel itself (i_channel::is_valid)
     */
    struct mchannel_params {

        size_t channel_num{0};
        bool is_valid{true};
    };
} // namespace mantis::params