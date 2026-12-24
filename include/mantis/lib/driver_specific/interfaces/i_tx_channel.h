#pragma once

#include <mantis/lib/classes/metadata/async_mtx_metadata.h>
#include <mantis/lib/classes/metadata/mtx_metadata.h>
#include <mantis/lib/driver_specific/interfaces/i_stream.h>
#include <mantis/lib/errors/error_codes.h>

namespace mantis::interfaces {
    /**
     * @brief tx channel interface.
     */
    class i_tx_channel {
      public:
        virtual ~i_tx_channel() = default;

        /**
         * @brief function to transmit data from the data pointer. users should use the templated send instead
         * @param data data ptr to send
         * @param sample_size size of each sample e.g. 8 for complex<float>
         * @param num_samples number of samples to send
         * @param tx_metadata metadata
         * @return returns num samples transmitted. Less than num_samples if the timeout in the metadata expired or an
         * error occurred, use recv_async_message for more details
         * @throw mantis::runtime_error if the channel is part of a pipe, use mpipe::send instead
         */
        virtual size_t send(const char* data, size_t sample_size, size_t num_samples,
                            go::mtx_metadata& tx_metadata) = 0;

        /**
         * @brief wrapper for send function which auto determines sample size for ease of use
         * @param data data ptr to send
         * @param num_samples number of samples to send
         * @param tx_metadata metadata
         * @return returns num samples transmitted. Less than num_samples if the timeout in the metadata expired or an
         * error occurred, use recv_async_message for more details
         */
        template <typename T> size_t send(const T* data, size_t num_samples, go::mtx_metadata& tx_metadata) {
            return send(reinterpret_cast<const char*>(data), sizeof(T), num_samples, tx_metadata);
        }

        /**
         * @brief receive async data from channels (underflows, etc...)
         * @param message metadata to fill
         * @param timeout timeout in seconds to wait
         * @return TIMEOUT if request timed out, SUCCESS if succeeded
         */
        virtual mantis::errors::error_code recv_async_message(go::async_mtx_metadata& message, double timeout) = 0;

        //! intended for internal use, see i_rx_channel::attach_stream
        virtual void attach_stream(i_tx_stream::sptr stream) = 0;
    };
} // namespace mantis::interfaces
