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

mantis::driver_impl::virtual_i::wait_result
mantis::driver_impl::virtual_i::rx_schedule::wait(go::mrx_metadata& metadata, double max_wait) {
    std::optional<time_tag> time;
    {
        std::lock_guard guard(this->lock);
        if (this->streaming) {
            time = this->start_time;
        } else if (metadata.has_time_spec) {
            time = metadata.time_spec;
        }
    }

    const auto result = wait_until(time, max_wait); // without the lock, so that stop doesn't have to wait for us
    if (result == wait_result::TIMEOUT) {
        metadata.code = metadata_errors::mrx_metadata_error_codes::TIMEOUT;
        return result;
    }

    std::lock_guard guard(this->lock);
    if (this->start_time == time) { // otherwise it was started again in the meantime
        this->start_time.reset();
    }
    return result;
}

size_t mantis::driver_impl::virtual_i::virtual_rx_channel::receive(char* data, size_t sample_size, size_t num_samples,
                                                                   go::mrx_metadata& rx_metadata) {
    this->validate_not_in_pipe();
    const deadline end(rx_metadata.timeout);
    const auto waited = this->schedule.wait(rx_metadata, end.left());
    if (waited == wait_result::TIMEOUT) {
        return 0;
    }
    const size_t received = this->read(data, sample_size, num_samples, end.left());
    finish_receive(rx_metadata, waited == wait_result::LATE, received == num_samples);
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
