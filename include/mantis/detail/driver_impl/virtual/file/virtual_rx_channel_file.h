#pragma once

#include <fstream>
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_rx_channel.h>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief virtual rx channel from file.
     * "receives" buffers from the file and loops back to the start upon file completion.
     * If the file doesn't exist yet, opening it is attempted again on every receive
     */
    class virtual_rx_channel_file : public virtual_rx_channel {
      public:
        virtual_rx_channel_file(params::msdr_params _params, params::mchannel_params _channel_params);

        ~virtual_rx_channel_file() override = default;

        size_t read(char* data, size_t sample_size, size_t num_samples, double timeout) override;

      private:
        bool open_file();

        std::ifstream input_file;
    };
} // namespace mantis::driver_impl::virtual_i
