#pragma once

#include <mantis/config.h>
#include <mantis/lib/classes/mchannel/mrx_channel.h>
#include <mantis/lib/classes/mchannel/mtx_channel.h>
#include <mantis/lib/classes/mpipe/mpipe_init_params.h>
#include <memory>
#include <vector>

namespace mantis::go {

    class mpipe {
        using sptr = std::shared_ptr<mpipe>;

      public:
        [[nodiscard]] mpipe::sptr open_pipe(params::pipe_init_params& init_params);

      private:
        std::vector<mtx_channel> tx_channels;
        std::vector<mrx_channel> rx_channels;

        mpipe() = delete;
    };

} // namespace mantis::go
