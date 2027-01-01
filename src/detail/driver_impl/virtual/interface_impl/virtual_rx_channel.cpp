#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_rx_channel.h"

mantis::errors::error_code mantis::driver_impl::virtual_i::rx_schedule::start(std::optional<time_tag> _start_time) {
    std::lock_guard guard(this->lock);
    if (this->streaming) {
        return errors::error_code::ALREADY_STREAMING;
    }
    this->streaming = true;
    this->start_time = _start_time;
    return errors::error_code::SUCCESS;
}

void mantis::driver_impl::virtual_i::rx_schedule::stop() {
    std::lock_guard guard(this->lock);
    this->streaming = false;
    this->start_time.reset();
}

std::optional<mantis::time_tag> mantis::driver_impl::virtual_i::rx_schedule::next(const go::mrx_metadata& metadata) {
    std::lock_guard guard(this->lock);
    if (this->streaming) {
        return std::exchange(this->start_time, std::nullopt);
    }
    return metadata.has_time_spec ? std::optional(metadata.time_spec) : std::nullopt;
}

size_t mantis::driver_impl::virtual_i::virtual_rx_channel::receive(char* data, size_t sample_size, size_t num_samples,
                                                                   go::mrx_metadata& rx_metadata) {
    this->validate_not_in_pipe();
    const bool late = wait_until(this->schedule.next(rx_metadata));
    const size_t received = this->read(data, sample_size, num_samples, rx_metadata.timeout);
    finish_receive(rx_metadata, late, received == num_samples);
    return received;
}

mantis::errors::error_code
mantis::driver_impl::virtual_i::virtual_rx_channel::start(std::optional<time_tag> start_time) {
    this->validate_not_in_pipe();
    return this->schedule.start(start_time);
}

void mantis::driver_impl::virtual_i::virtual_rx_channel::stop() {
    this->validate_not_in_pipe();
    this->schedule.stop();
}
