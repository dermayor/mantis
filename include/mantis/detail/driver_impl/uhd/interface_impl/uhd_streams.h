#pragma once

#include <atomic>
#include <mantis/lib/driver_specific/interfaces/i_stream_factory.h>
#include <mutex>
#include <uhd/usrp/multi_usrp.hpp>
#include <vector>

namespace mantis::driver_impl::uhd_i {
    /**
     * @brief receives from one or more channels using a single uhd streamer, which keeps them aligned
     */
    class uhd_rx_stream : public interfaces::i_rx_stream {
      public:
        /**
         * @param _source sdr
         * @param _channels channel numbers, in the order of the user's buffers
         * @param _dead channels which have to be part of the stream, but whose samples are dropped
         */
        uhd_rx_stream(uhd::usrp::multi_usrp::sptr _source, std::vector<size_t> _channels, std::vector<size_t> _dead);

        //! stops the radio if it is still streaming
        ~uhd_rx_stream() override;

        size_t receive(const std::vector<char*>& buffs, size_t sample_size, size_t num_samples,
                       go::mrx_metadata& rx_metadata) override;

        errors::error_code start(std::optional<time_tag> start_time) override;

        //! waits for an ongoing receive to end
        void stop() override;

      private:
        /**
         * @brief send a command which starts streaming. Several channels only stay aligned if they start at a set time,
         * so if there isn't one use the near future
         * @return seconds until the samples start arriving, if we were the ones to choose the time
         */
        double issue_start(uhd::stream_cmd_t cmd, std::optional<uhd::time_spec_t> time);

        uhd::usrp::multi_usrp::sptr source;
        std::vector<size_t> channels;
        std::vector<size_t> dead;
        uhd::rx_streamer::sptr streamer;
        const size_t sample_size; //!< of the format that the streamer was created with, in bytes

        std::mutex lock; // a uhd streamer may only be used by a single thread
        //! makes receive let stop go first, as otherwise a thread receiving in a loop may never let go of the lock
        std::atomic<bool> stopping{false};
        bool streaming{false};
        double start_delay{0};                // added to the timeout of the first receive
        std::vector<std::vector<char>> trash; // samples of dead channels
        //! buffers of the current receive, a member so that its memory is reused. Guarded by lock
        std::vector<void*> all_buffs;
    };

    /**
     * @brief transmits on one or more channels using a single uhd streamer, which keeps them aligned
     */
    class uhd_tx_stream : public interfaces::i_tx_stream {
      public:
        /**
         * @param _source sdr
         * @param _channels channel numbers, in the order of the user's buffers
         * @param _dead channels which have to be part of the stream, but only transmit zeros with minimum gain
         */
        uhd_tx_stream(uhd::usrp::multi_usrp::sptr _source, std::vector<size_t> _channels, std::vector<size_t> _dead);

        //! gives dead channels their gain back
        ~uhd_tx_stream() override;

        size_t send(const std::vector<const char*>& buffs, size_t sample_size, size_t num_samples,
                    go::mtx_metadata& tx_metadata) override;

        errors::error_code recv_async_message(go::async_mtx_metadata& message, double timeout) override;

      private:
        uhd::usrp::multi_usrp::sptr source;
        std::vector<size_t> channels;
        std::vector<size_t> dead;
        uhd::tx_streamer::sptr streamer;
        const size_t sample_size; //!< of the format that the streamer was created with, in bytes
        bool in_burst{false};
        std::vector<char> zeros; // sent by dead channels
        //! buffers of the current send, a member so that its memory is reused
        std::vector<const void*> all_buffs;
        std::vector<double> dead_gains; // from before they were dead, same order as dead
    };

    //! creates streams of a single uhd device
    class uhd_stream_factory : public interfaces::i_stream_factory {
      public:
        explicit uhd_stream_factory(uhd::usrp::multi_usrp::sptr _source) : source(std::move(_source)) {}

        interfaces::i_tx_stream::sptr make_tx_stream(const std::vector<go::mtx_channel::sptr>& channels,
                                                     const std::vector<go::mtx_channel::sptr>& dead) override;

        interfaces::i_rx_stream::sptr make_rx_stream(const std::vector<go::mrx_channel::sptr>& channels,
                                                     const std::vector<go::mrx_channel::sptr>& dead) override;

      private:
        uhd::usrp::multi_usrp::sptr source;
    };
} // namespace mantis::driver_impl::uhd_i
