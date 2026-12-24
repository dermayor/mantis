#pragma once

#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_rx_channel.h>
#include <mantis/detail/driver_impl/virtual/socket/net_utils/msocket.h>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief virtual rx from socket class. The socket is bound on construction, clients are accepted on receive
     */
    class virtual_rx_channel_socket : public virtual_rx_channel {
      public:
        virtual_rx_channel_socket(params::msdr_params _params, params::mchannel_params _channel_params);

        ~virtual_rx_channel_socket() override = default;

        //! waits up to timeout seconds for the data
        size_t read(char* data, size_t sample_size, size_t num_samples, double timeout) override;

      private:
        net::msocket sock;
    };
} // namespace mantis::driver_impl::virtual_i
