#pragma once

#include <condition_variable>
#include <deque>
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_channel.h>
#include <mantis/lib/driver_specific/interfaces/i_tx_channel.h>
#include <mutex>

namespace mantis::driver_impl::virtual_i {
    //! async messages waiting to be collected. If no one does so the oldest are dropped
    class async_message_queue {
      public:
        void push(size_t channel_num, time_tag time, metadata_errors::async_mtx_metadata_error_codes code);

        //! see i_tx_channel::recv_async_message
        errors::error_code pop(go::async_mtx_metadata& message, double timeout);

        void clear();

      private:
        std::mutex lock;
        std::condition_variable cv;
        std::deque<go::async_mtx_metadata> messages;
    };

    /**
     * @brief functionality shared by all virtual tx channels: scheduling and async messages. Derived classes only need
     * to implement write()
     */
    class virtual_tx_channel : public virtual_channel<interfaces::i_tx_channel> {
      public:
        using virtual_channel::virtual_channel;

        ~virtual_tx_channel() override = default;

        size_t send(const char* data, size_t sample_size, size_t num_samples, go::mtx_metadata& tx_metadata) override;

        /**
         * @brief virtual channels emit LATE when a scheduled send missed its time (samples are still sent), and
         * BURST_ACK once a send with end_of_burst is done. If no one collects the messages the oldest are dropped.
         */
        errors::error_code recv_async_message(go::async_mtx_metadata& message, double timeout) override;

        //! virtual channels don't need the stream, but whoever takes the channel next shouldn't get old messages
        void attach_stream(interfaces::i_tx_stream::sptr) override { this->messages.clear(); }

        /**
         * @brief actually transmit the samples. Intended for internal use, doesn't check who the channel belongs to
         * @return number of samples sent
         */
        virtual size_t write(const char* data, size_t sample_size, size_t num_samples, double timeout) = 0;

      private:
        async_message_queue messages;
    };
} // namespace mantis::driver_impl::virtual_i
