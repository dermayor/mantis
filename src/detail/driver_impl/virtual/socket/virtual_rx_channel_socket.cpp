#include "mantis/detail/driver_impl/virtual/socket/virtual_rx_channel_socket.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/detail/utilities/prints.h"

mantis::driver_impl::virtual_i::virtual_rx_channel_socket::virtual_rx_channel_socket(
    params::msdr_params _params, params::mchannel_params _channel_params)
    : virtual_rx_channel(std::move(_params), _channel_params), sock(this->get_params().socket_params) {

    if (const auto err = this->sock.bind(); !errors::succeeded(err)) {
        throw mantis::runtime_error(errors::mantis_errno(err));
    }
}

size_t mantis::driver_impl::virtual_i::virtual_rx_channel_socket::read(char* data, size_t sample_size,
                                                                       size_t num_samples, double timeout) {
    const auto [err, bytes] = this->sock.recv(data, sample_size * num_samples, sample_size, timeout);
    if (!errors::succeeded<errors::error_code::TIMEOUT>(err)) {
        utils::pwarn(errors::mantis_errno(err));
    }
    return bytes / sample_size;
}
