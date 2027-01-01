#pragma once

#include <iostream>
#include <mantis/config.h>
#include <mantis/detail/driver_impl/virtual/socket/net_utils/msocket_params.h>

namespace mantis::params {

    /**
     * @brief added parameters for virtual SDR device.
     * @param filename The file to read/write data from/to. Used as is, unless there is more than one channel in that
     * direction, in which case _<tx/rx>_channel_<channel_num> is added before the extension. Will use socket params if
     * left empty
     * @param socket_params The base socket parameters for the sdr. If there is more than one channel in the same
     * direction, channel_num is added to the port
     * @param tx_channel_count The number of TX channels to create. Default is 1.
     * @param rx_channel_count The number of RX channels to create. Default is 1.
     */
    struct MANTIS_API virtual_msdr_params {
        std::string filename;

        mantis::params::msocket_params socket_params{};

        int tx_channel_count = -1; // -1 means unspecified
        int rx_channel_count = -1; // -1 means unspecified

        //! set by mantis on virtual SDRs and their channels, setting it manually does nothing
        bool is_virtual = false;

        [[nodiscard]] static bool compare(const virtual_msdr_params& specific, const virtual_msdr_params& generic);
    };
} // namespace mantis::params
