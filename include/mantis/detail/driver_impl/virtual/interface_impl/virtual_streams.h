#pragma once

#include <mantis/config.h>
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_rx_channel.h>
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_tx_channel.h>
#include <mantis/lib/driver_specific/interfaces/i_stream_factory.h>
#include <vector>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief receives from several virtual channels, one after the other. If a channel received less than the others,
     * what the others have is kept for the next receive, so that all buffers always stay aligned
     * @note there is no common clock, so aligned only means that no channel is ever ahead of another
     */
    class virtual_rx_stream : public interfaces::i_rx_stream {
      public:
        explicit virtual_rx_stream(const std::vector<go::mrx_channel::sptr>& channels);

        size_t receive(const std::vector<char*>& buffs, size_t sample_size, size_t num_samples,
                       go::mrx_metadata& rx_metadata) override;

        errors::error_code start(std::optional<time_tag> start_time) override {
            return this->schedule.start(start_time);
        }

        void stop() override { this->schedule.stop(); }

      private:
        struct source {
            std::shared_ptr<virtual_rx_channel> channel;
            std::vector<char> pending; // received, but not yet given to the user
        };

        std::vector<source> sources;
        rx_schedule schedule;
        //! for metadata without a timeout. A copy, since the config may change while streaming, and isn't thread safe
        const double default_timeout{config::DEFAULT_TIMEOUT};
    };

    /**
     * @brief transmits on several virtual channels, one after the other. If a channel sent less than the others, the
     * others skip what they already sent once the user continues from there
     */
    class virtual_tx_stream : public interfaces::i_tx_stream {
      public:
        explicit virtual_tx_stream(const std::vector<go::mtx_channel::sptr>& channels);

        size_t send(const std::vector<const char*>& buffs, size_t sample_size, size_t num_samples,
                    go::mtx_metadata& tx_metadata) override;

        errors::error_code recv_async_message(go::async_mtx_metadata& message, double timeout) override {
            return this->messages.pop(message, timeout);
        }

      private:
        struct sink {
            std::shared_ptr<virtual_tx_channel> channel;
            size_t ahead = 0; // samples sent, which weren't reported as such to the user
        };

        void push_message(metadata_errors::async_mtx_metadata_error_codes code);

        std::vector<sink> sinks;
        async_message_queue messages;
        //! for metadata without a timeout. A copy, since the config may change while streaming, and isn't thread safe
        const double default_timeout{config::DEFAULT_TIMEOUT};
    };

    //! streams of virtual SDRs. Dead channels are only marked as such, there is nothing to turn on
    class virtual_stream_factory : public interfaces::i_stream_factory {
      public:
        interfaces::i_tx_stream::sptr make_tx_stream(const std::vector<go::mtx_channel::sptr>& channels,
                                                     const std::vector<go::mtx_channel::sptr>& dead) override;

        interfaces::i_rx_stream::sptr make_rx_stream(const std::vector<go::mrx_channel::sptr>& channels,
                                                     const std::vector<go::mrx_channel::sptr>& dead) override;
    };
} // namespace mantis::driver_impl::virtual_i
