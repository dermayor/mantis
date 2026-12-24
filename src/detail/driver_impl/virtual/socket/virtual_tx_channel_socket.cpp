#include "mantis/detail/driver_impl/virtual/socket/virtual_tx_channel_socket.h"
#include "mantis/detail/utilities/prints.h"

static constexpr double CONSTRUCTION_CONNECT_TIMEOUT_S = 0.1;

mantis::driver_impl::virtual_i::virtual_tx_channel_socket::virtual_tx_channel_socket(
    params::msdr_params _params, params::mchannel_params _channel_params)
    : virtual_tx_channel(std::move(_params), _channel_params), sock(this->get_params().socket_params) {
    if (!errors::succeeded(this->sock.connect(CONSTRUCTION_CONNECT_TIMEOUT_S))) {
        utils::pwarn("Could not connect to server, will retry on send");
        this->warned = true;
    }
}

size_t mantis::driver_impl::virtual_i::virtual_tx_channel_socket::write(const char* data, size_t sample_size,
                                                                        size_t num_samples, double timeout) {
    const auto [err, bytes] = this->sock.send(data, sample_size * num_samples, sample_size, timeout);

    // this is called in a loop, so only warn once for every disconnection
    if (err == errors::error_code::SOCKET_CONECTION_FAILURE && !this->warned) {
        utils::pwarn("Could not connect to server, samples are not being sent");
    }
    this->warned = (err == errors::error_code::SOCKET_CONECTION_FAILURE);

    return bytes / sample_size;
}
