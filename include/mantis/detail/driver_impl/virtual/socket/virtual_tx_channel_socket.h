#pragma once

#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_tx_channel.h>
#include <mantis/detail/driver_impl/virtual/socket/net_utils/msocket.h>

namespace mantis::driver_impl::virtual_i {
    /**
     * @brief virtual tx to socket class. Attempts to connect on construction, if there is no one to connect to will
     * retry on every send
     */
    class virtual_tx_channel_socket : public virtual_tx_channel {
      public:
        virtual_tx_channel_socket(params::msdr_params _params, params::mchannel_params _channel_params);

        ~virtual_tx_channel_socket() override = default;

        size_t write(const char* data, size_t sample_size, size_t num_samples, double timeout) override;

      private:
        net::msocket sock;
        bool warned{false};
    };
} // namespace mantis::driver_impl::virtual_i
