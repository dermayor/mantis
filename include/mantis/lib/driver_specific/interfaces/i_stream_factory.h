#pragma once

#include <mantis/lib/classes/mchannel/mrx_channel.h>
#include <mantis/lib/classes/mchannel/mtx_channel.h>
#include <mantis/lib/driver_specific/interfaces/i_stream.h>
#include <memory>
#include <vector>

namespace mantis::interfaces {
    /**
     * @brief creates the streams of a single SDR. Streams are only created once channels are taken, as that is when we
     * find out which channels have to be streamed together. Implemented by every driver
     */
    class i_stream_factory {
      public:
        virtual ~i_stream_factory() = default;

        /**
         * @brief create a stream of all given channels. May throw driver exceptions
         * @param channels channels to stream, in the order of the user's buffers
         * @param dead channels which have to be on even though no one uses them, see channel_usage::DEAD
         */
        virtual i_tx_stream::sptr make_tx_stream(const std::vector<go::mtx_channel::sptr>& channels,
                                                 const std::vector<go::mtx_channel::sptr>& dead) = 0;

        //! same as make_tx_stream
        virtual i_rx_stream::sptr make_rx_stream(const std::vector<go::mrx_channel::sptr>& channels,
                                                 const std::vector<go::mrx_channel::sptr>& dead) = 0;
    };
} // namespace mantis::interfaces
