#pragma once

#include <mantis/config.h>
#include <string>
#include <vector>

namespace mantis {
    //! what a channel (port) of an SDR is currently used for
    enum class channel_usage {
        //! can be taken
        FREE,
        //! taken on its own
        SINGLE,
        //! part of a pipe
        PIPE,
        //! turned on only because the SDR can't work without it. No one can use or control it. Tx sends zeros, and
        //! whatever rx receives is dropped
        DEAD,
    };

    //! "free", "single", "pipe" or "dead"
    [[nodiscard]] std::string MANTIS_API to_string(channel_usage usage);

    //! usage of all channels of an SDR, by channel number
    struct sdr_usage {
        std::vector<channel_usage> tx;
        std::vector<channel_usage> rx;
    };
} // namespace mantis
