#pragma once

#include <condition_variable>
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_channel.h>
#include <mantis/lib/driver_specific/interfaces/i_rx_channel.h>
#include <mutex>
#include <optional>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief when to start receiving. Virtual channels never lose samples between calls, so all there is to continuous
     * receive is waiting for the start time once
     */
    class rx_schedule {
      public:
        //! see i_rx_channel::start
        errors::error_code start(std::optional<time_tag> _start_time);

        //! also ends a wait for the start time
        void stop();

        /**
         * @brief wait until the current receive should begin
         * @param metadata its time spec is ignored if streaming continuously. If stopped its code is set to TIMEOUT
         * @return STOPPED if stop was called while waiting for the time given to start, there is nothing to receive
         * then
         */
        wait_result wait(go::mrx_metadata& metadata);

      private:
        std::mutex lock;
        std::condition_variable stopped;
        size_t stop_count{0}; // tells a wait that it was stopped, even if streaming started again since
        bool streaming{false};
        std::optional<time_tag> start_time; // until a receive gets there
    };

    /**
     * @brief functionality shared by all virtual rx channels: scheduling and metadata. Derived classes only need to
     * implement read()
     */
    class virtual_rx_channel : public virtual_channel<interfaces::i_rx_channel> {
      public:
        using virtual_channel::virtual_channel;

        ~virtual_rx_channel() override = default;

        size_t receive(char* data, size_t sample_size, size_t num_samples, go::mrx_metadata& rx_metadata) override;

        errors::error_code start(std::optional<time_tag> start_time) override;

        void stop() override;

        //! virtual channels don't need the stream, but whoever takes the channel next has to start over
        void attach_stream(interfaces::i_rx_stream::sptr stream) override;

        /**
         * @brief actually receive samples. Intended for internal use, doesn't check who the channel belongs to
         * @return number of samples received
         */
        virtual size_t read(char* data, size_t sample_size, size_t num_samples, double timeout) = 0;

      private:
        rx_schedule schedule;
    };
} // namespace mantis::driver_impl::virtual_i
