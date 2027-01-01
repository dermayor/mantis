#pragma once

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
        void stop();

        /**
         * @brief wait until the current receive should begin
         * @param metadata its time spec is ignored if streaming continuously. In case of a TIMEOUT only the code is
         * changed, so that receiving again keeps waiting for the same time
         * @param max_wait give up after this many seconds
         */
        wait_result wait(go::mrx_metadata& metadata, double max_wait);

      private:
        std::mutex lock;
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
        void attach_stream(interfaces::i_rx_stream::sptr) override { this->schedule.stop(); }

        /**
         * @brief actually receive samples. Intended for internal use, doesn't check who the channel belongs to
         * @return number of samples received
         */
        virtual size_t read(char* data, size_t sample_size, size_t num_samples, double timeout) = 0;

      private:
        rx_schedule schedule;
    };
} // namespace mantis::driver_impl::virtual_i
