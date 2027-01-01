#pragma once

#include <mantis/lib/classes/metadata/mrx_metadata.h>
#include <mantis/lib/driver_specific/interfaces/i_stream.h>
#include <optional>

namespace mantis::interfaces {
    /**
     * @brief rx channel interface.
     */
    class i_rx_channel {
      public:
        virtual ~i_rx_channel() = default;

        /**
         * @brief function to receive rx data into the data pointer. users should use the templated receive instead
         * @param data data ptr to read to
         * @param sample_size size of each sample e.g 8 for complex<float>
         * @param num_samples number of samples to receive
         * @param rx_metadata metadata
         * @return returns num samples received, relevant error can be read from the metadata post call
         * @note unless start() was called every call receives a separate block, and whatever arrives in between is lost
         * @note a driver may fill the time spec of the metadata with the time of the samples. Clear has_time_spec
         * before using the metadata again, otherwise the next block is scheduled for the past. Not needed after start()
         * @throw mantis::runtime_error if the channel is part of a pipe, use mpipe::receive instead
         */
        virtual size_t receive(char* data, size_t sample_size, size_t num_samples, go::mrx_metadata& rx_metadata) = 0;

        /**
         * @brief wrapper for receive function which auto determine sample size
         * @param data data ptr to read to
         * @param num_samples number of samples to receive
         * @param rx_metadata metadata
         * @return returns num samples received, relevant error can be read from the metadata post call
         */
        template <typename T> size_t receive(T* data, size_t num_samples, go::mrx_metadata& rx_metadata) {
            return receive(reinterpret_cast<char*>(data), sizeof(T), num_samples, rx_metadata);
        }

        /**
         * @brief start receiving continuously. From now on receive() returns consecutive samples, with nothing lost in
         * between, and ignores the time spec of the metadata. Samples must be received as fast as they arrive,
         * otherwise the metadata code will be BUFFER_OVERFLOW
         * @param start_time sdr time to start at, nullopt for as soon as possible. The first receive waits for it, and
         * its timeout only counts from there. stop() ends the wait. If the time has already passed receive() fails with
         * LATE, call stop() before trying again
         * @return ALREADY_STREAMING if already started
         * @throw mantis::runtime_error if the channel is part of a pipe, use mpipe::start instead
         */
        virtual errors::error_code start(std::optional<time_tag> start_time = std::nullopt) = 0;

        //! stop receiving continuously, dropping samples which weren't received yet. Does nothing if not started
        virtual void stop() = 0;

        /**
         * @brief intended for internal use. Called when the channel is taken with the stream it should use, and with a
         * nullptr when it is released. Channels which are part of a pipe aren't given one
         */
        virtual void attach_stream(i_rx_stream::sptr stream) = 0;
    };
} // namespace mantis::interfaces
