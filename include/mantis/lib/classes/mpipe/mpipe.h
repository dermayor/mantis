#pragma once

#include <mantis/config.h>
#include <mantis/lib/classes/mchannel/mrx_channel.h>
#include <mantis/lib/classes/mchannel/mtx_channel.h>
#include <mantis/lib/classes/mpipe/mpipe_init_params.h>
#include <mantis/lib/classes/msdr/msdr_control.h>
#include <mantis/lib/driver_specific/interfaces/i_stream.h>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mantis::go {

    /**
     * @brief a group of tx and rx channels which all belong to the same SDR, and are streamed together. All rx channels
     * are aligned with each other, and so are all tx channels.
     *
     * The channels can be configured one by one (see get_tx_channels), but only the pipe can send and receive. They are
     * in use for as long as the pipe (or any channel taken from it) exists.
     *
     * @note mantis doesn't check what channels of a pipe have in common. For example, both rx channels of a b210 share
     * an LO, so tuning one of them also tunes the other
     */
    class MANTIS_API mpipe {
      public:
        using sptr = std::shared_ptr<mpipe>;

        /**
         * @brief open a pipe using the first SDR matching the params that is able to provide the channels. Channels
         * which are already in use aren't affected
         * @return SUCCESS and a pipe on success
         * @return INVALID_ARGUMENT and a nullptr if no channels were requested, or if the same one was requested twice
         * @return NO_SDRS_CONNECTED / NO_MATCHING_SDR / INVALID_SDR and a nullptr if there is no relevant sdr
         * @return INSUFFICIENT_TX_CHANNELS / INSUFFICIENT_RX_CHANNELS and a nullptr if the sdr doesn't have enough
         * channels
         * @return INSUFFICIENT_FREE_CHANNELS and a nullptr if the sdr has enough channels, but they are in use
         * @return CHANNEL_IN_USE and a nullptr if a specific channel was requested and is in use
         * @return SHARED_LO_IN_USE and a nullptr if a channel sharing its LO with a requested one is in use
         * @return UNSUPPORTED_CHANNEL_LAYOUT and a nullptr if the sdr can't stream these channels along with those that
         * are already in use
         * @return INVALID_MCR and a nullptr if the master clock rate is too high for this number of channels
         * @return STREAM_FAILURE and a nullptr if the driver failed to create a stream
         */
        [[nodiscard]] static std::pair<errors::error_code, sptr> open_pipe(const params::pipe_init_params& init_params);

        mpipe() = delete;

        //! intended for internal use, see open_pipe
        mpipe(std::vector<mtx_channel::sptr> _tx_channels, std::vector<mrx_channel::sptr> _rx_channels,
              interfaces::i_tx_stream::sptr _tx_stream, interfaces::i_rx_stream::sptr _rx_stream,
              std::vector<size_t> _dead_tx_channels, std::vector<size_t> _dead_rx_channels);

        //! tx channels, in the same order as the buffers given to send
        [[nodiscard]] const std::vector<mtx_channel::sptr>& get_tx_channels() const { return this->tx_channels; }

        //! rx channels, in the same order as the buffers given to receive
        [[nodiscard]] const std::vector<mrx_channel::sptr>& get_rx_channels() const { return this->rx_channels; }

        /**
         * @brief numbers of tx channels which are only on because the SDR can't work without them, i.e. a b210 can't
         * run 1 tx and 2 rx channels. Nothing can be done with them, and no one else can take them while the pipe is
         * open. They transmit zeros with minimum gain whenever the pipe transmits
         */
        [[nodiscard]] const std::vector<size_t>& get_dead_tx_channels() const { return this->dead_tx_channels; }

        //! same as get_dead_tx_channels. Whatever they receive is dropped
        [[nodiscard]] const std::vector<size_t>& get_dead_rx_channels() const { return this->dead_rx_channels; }

        //! controls what belongs to the whole SDR, i.e. GPIO. All channels of the pipe have the same one
        [[nodiscard]] const msdr_control::sptr& get_control() const;

        //! whether the SDR has GPIO pins, see get_control
        [[nodiscard]] bool has_gpio() const { return this->get_control()->has_gpio(); }

        //! true as long as all channels are valid
        [[nodiscard]] bool is_valid() const;

        /**
         * @brief transmit on all tx channels at once
         * @param buffs a buffer for each tx channel
         * @param sample_size size of each sample e.g. 8 for complex<float>
         * @param num_samples number of samples to send from each buffer
         * @param tx_metadata metadata, common to all channels
         * @return number of samples sent from each buffer. The next call must continue from there
         * @throw mantis::runtime_error if the number of buffers isn't the number of tx channels
         */
        size_t send(const std::vector<const char*>& buffs, size_t sample_size, size_t num_samples,
                    mtx_metadata& tx_metadata);

        //! wrapper for send which determines the sample size
        template <typename T>
        size_t send(const std::vector<const T*>& buffs, size_t num_samples, mtx_metadata& tx_metadata) {
            std::vector<const char*> char_buffs;
            char_buffs.reserve(buffs.size());
            for (const T* buff : buffs) {
                char_buffs.emplace_back(reinterpret_cast<const char*>(buff));
            }
            return this->send(char_buffs, sizeof(T), num_samples, tx_metadata);
        }

        //! see i_tx_channel::recv_async_message. message.channel tells which channel it came from
        errors::error_code recv_async_message(async_mtx_metadata& message, double timeout);

        /**
         * @brief receive from all rx channels at once. Unless start() was called every call receives a separate block,
         * and whatever arrives in between is lost
         * @param buffs a buffer for each rx channel
         * @param sample_size size of each sample e.g. 8 for complex<float>
         * @param num_samples number of samples to receive into each buffer
         * @param rx_metadata metadata, common to all channels
         * @note a driver may fill the time spec of the metadata with the time of the samples. Clear has_time_spec
         * before using the metadata again, otherwise the next block is scheduled for the past. Not needed after start()
         * @return number of samples received into each buffer. Sample n of all buffers was received at the same time
         * @throw mantis::runtime_error if the number of buffers isn't the number of rx channels
         */
        size_t receive(const std::vector<char*>& buffs, size_t sample_size, size_t num_samples,
                       mrx_metadata& rx_metadata);

        //! wrapper for receive which determines the sample size
        template <typename T>
        size_t receive(const std::vector<T*>& buffs, size_t num_samples, mrx_metadata& rx_metadata) {
            std::vector<char*> char_buffs;
            char_buffs.reserve(buffs.size());
            for (T* buff : buffs) {
                char_buffs.emplace_back(reinterpret_cast<char*>(buff));
            }
            return this->receive(char_buffs, sizeof(T), num_samples, rx_metadata);
        }

        /**
         * @brief start receiving continuously on all rx channels, see i_rx_channel::start
         * @return NO_RX_CHANNELS if the pipe has none
         */
        errors::error_code start(std::optional<time_tag> start_time = std::nullopt);

        //! see i_rx_channel::stop
        void stop();

        /**
         * @brief set all tx channels at once, return the actual value of each channel. Aligned channels need the same
         * rate, so it should be set this way
         */
        std::vector<double> set_tx_rate(double rate);
        std::vector<double> set_tx_freq(double freq, std::optional<double> lo = std::nullopt);
        std::vector<double> set_tx_gain(double gain);

        //! same, for rx channels
        std::vector<double> set_rx_rate(double rate);
        std::vector<double> set_rx_freq(double freq, std::optional<double> lo = std::nullopt);
        std::vector<double> set_rx_gain(double gain);

      private:
        std::vector<mtx_channel::sptr> tx_channels;
        std::vector<mrx_channel::sptr> rx_channels;
        //! nullptr if there are no channels in that direction
        interfaces::i_tx_stream::sptr tx_stream;
        interfaces::i_rx_stream::sptr rx_stream;
        std::vector<size_t> dead_tx_channels;
        std::vector<size_t> dead_rx_channels;
    };

} // namespace mantis::go
