#pragma once

#include <fstream>
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_tx_channel.h>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief virtual tx channel to file
     * "send" all data into file. The file is opened (and overwritten!) on the first send, so a channel which is never
     * used doesn't touch it
     * @note file data will be overwritten if initialized with the same filename twice
     */
    class virtual_tx_channel_file : public virtual_tx_channel {
      public:
        //! @throw mantis::runtime_error if the directory of the file doesn't exist
        virtual_tx_channel_file(params::msdr_params _params, params::mchannel_params _channel_params);

        ~virtual_tx_channel_file() override = default;

        size_t write(const char* data, size_t sample_size, size_t num_samples, double timeout) override;

      private:
        std::ofstream output_file;
        bool warned{false};
    };
} // namespace mantis::driver_impl::virtual_i
