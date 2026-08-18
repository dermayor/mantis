#pragma once

#include <mantis/lib/classes/metadata/mrx_metadata.h>

namespace mantis::interfaces {
    /**
     * @brief rx channel interface.
     */
    class i_rx_channel {
      public:
        /**
         * @brief function to receive rx data into the data pointer. users should use the templated receive instead
         * @param data data ptr to read to
         * @param sample_size size of each sample e.g 8 for complex<float>
         * @param num_samples number of samples to receive
         * @param rx_metadata metadata
         * @return returns num samples received, relevant error can be read from the metadata post call */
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
    };
} // namespace mantis::interfaces
