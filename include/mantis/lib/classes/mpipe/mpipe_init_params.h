#pragma once

#include <cstddef>
#include <mantis/lib/classes/msdr/msdr_params.h>

namespace mantis::params {
    struct pipe_init_params {
        size_t tx_chan_num;
        size_t rx_chan_num;
        msdr_params source_params;
    };
} // namespace mantis::params
