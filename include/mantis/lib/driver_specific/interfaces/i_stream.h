#pragma once

#include <mantis/lib/classes/metadata/async_mtx_metadata.h>
#include <mantis/lib/classes/metadata/mrx_metadata.h>
#include <mantis/lib/classes/metadata/mtx_metadata.h>
#include <mantis/lib/classes/time_tag.h>
#include <mantis/lib/errors/error_codes.h>
#include <memory>
#include <optional>
#include <vector>

namespace mantis::interfaces {
    /**
     * @brief receives from one or more channels of an SDR at once. Implemented by every driver, used through a channel
     * or an mpipe
     */
    class i_rx_stream {
      public:
        using sptr = std::shared_ptr<i_rx_stream>;

        virtual ~i_rx_stream() = default;

        //! see go::mpipe::receive. There must be a buffer for every channel (dead ones excluded)
        virtual size_t receive(const std::vector<char*>& buffs, size_t sample_size, size_t num_samples,
                               go::mrx_metadata& rx_metadata) = 0;

        //! see i_rx_channel::start
        virtual errors::error_code start(std::optional<time_tag> start_time) = 0;

        //! see i_rx_channel::stop
        virtual void stop() = 0;
    };

    /**
     * @brief transmits on one or more channels of an SDR at once. Implemented by every driver, used through a channel
     * or an mpipe
     */
    class i_tx_stream {
      public:
        using sptr = std::shared_ptr<i_tx_stream>;

        virtual ~i_tx_stream() = default;

        //! see go::mpipe::send. There must be a buffer for every channel (dead ones excluded)
        virtual size_t send(const std::vector<const char*>& buffs, size_t sample_size, size_t num_samples,
                            go::mtx_metadata& tx_metadata) = 0;

        //! see i_tx_channel::recv_async_message
        virtual errors::error_code recv_async_message(go::async_mtx_metadata& message, double timeout) = 0;
    };
} // namespace mantis::interfaces
