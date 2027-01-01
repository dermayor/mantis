#pragma once

#include <mantis/lib/classes/mpipe/mpipe.h>
#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/lib/errors/error_codes.h>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

/**
 * @file
 * @brief hands out channels of an SDR, creating their streams on demand.
 *
 * Every channel handed out keeps a channel_lease alive. Once no one holds any of the channels of a lease, their streams
 * are closed and they are free again.
 */
namespace mantis::allocator {
    /**
     * @brief things an SDR can't do. By default all channels are independent
     */
    struct channel_rules {
        //! channels of the same direction share an LO, so they can only be used together
        bool shared_lo = false;
        //! can't run with exactly 3 channels on, so the 4th has to be on as well
        bool no_three_channels = false;
        //! highest master clock rate when 2 channels of the same direction are on, 0 for no limit
        double max_dual_mcr = 0;
    };

    //! rules by msdr_params::type. Apply to virtual SDRs too, so that a virtual b200 behaves like a real one
    [[nodiscard]] channel_rules get_rules(const params::msdr_params& params);

    /**
     * @brief take a single tx channel
     * @return CHANNEL_IN_USE if it is taken, for other errors see mantis::get_tx_channel
     */
    [[nodiscard]] std::pair<errors::error_code, go::mtx_channel::sptr> take_tx_channel(go::msdr& msdr,
                                                                                       size_t channel_num);

    //! same as take_tx_channel
    [[nodiscard]] std::pair<errors::error_code, go::mrx_channel::sptr> take_rx_channel(go::msdr& msdr,
                                                                                       size_t channel_num);

    //! open a pipe on the given SDR, ignoring source_params. See go::mpipe::open_pipe
    [[nodiscard]] std::pair<errors::error_code, go::mpipe::sptr> open_pipe(go::msdr& msdr,
                                                                           const params::pipe_init_params& init_params);
} // namespace mantis::allocator
