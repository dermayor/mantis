#pragma once

#include <cstddef>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <vector>

namespace mantis::params {
    /**
     * @brief parameters used to open an mpipe
     * @param tx_chan_num number of tx channels required, the first free ones are used
     * @param rx_chan_num number of rx channels required, the first free ones are used
     * @param source_params params of the sdr to take the channels from
     * @param tx_channels specific tx channels to use, instead of tx_chan_num. Buffers are in the same order
     * @param rx_channels specific rx channels to use, instead of rx_chan_num. Buffers are in the same order
     */
    struct pipe_init_params {
        size_t tx_chan_num{0};
        size_t rx_chan_num{0};
        msdr_params source_params;
        std::vector<size_t> tx_channels{};
        std::vector<size_t> rx_channels{};
    };
} // namespace mantis::params
