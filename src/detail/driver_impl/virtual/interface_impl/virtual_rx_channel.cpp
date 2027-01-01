#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_rx_channel.h"
#include <algorithm>

//! a single wait is at most this long, as a time too far away can't be represented by the clock
static constexpr double MAX_WAIT_S = 3600;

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
    {
        std::lock_guard guard(this->lock);
        this->streaming = false;
        this->start_time.reset();
        this->stop_count++;
    }
    this->stopped.notify_all();
}

mantis::driver_impl::virtual_i::wait_result
mantis::driver_impl::virtual_i::rx_schedule::wait(go::mrx_metadata& metadata) {
    std::unique_lock guard(this->lock);
    if (!this->streaming) {
        guard.unlock();
        return wait_for_time_spec(metadata);
    }
    if (!this->start_time.has_value()) {
        return wait_result::ON_TIME;
    }

    const time_tag time = *this->start_time;
    const size_t count = this->stop_count;
    double left = seconds_until(time);
    const auto result = left < 0 ? wait_result::LATE : wait_result::ON_TIME;
    while (left > 0) {
        const std::chrono::duration<double> wait_time(std::min(left, MAX_WAIT_S));
        if (this->stopped.wait_for(guard, wait_time, [&]() { return this->stop_count != count; })) {
            metadata.code = metadata_errors::mrx_metadata_error_codes::TIMEOUT;
            return wait_result::STOPPED;
        }
        left = (time - time_tag{UNIX_TIME_NOW}).get_real_secs();
    }
    this->start_time.reset();
    return result;
}

size_t mantis::driver_impl::virtual_i::virtual_rx_channel::receive(char* data, size_t sample_size, size_t num_samples,
                                                                   go::mrx_metadata& rx_metadata) {
    this->validate_not_in_pipe();
    const auto waited = this->schedule.wait(rx_metadata);
    if (waited == wait_result::STOPPED) {
        return 0;
    }
    const size_t received =
        this->read(data, sample_size, num_samples, rx_metadata.timeout.value_or(this->default_timeout));
    finish_receive(rx_metadata, waited == wait_result::LATE, received == num_samples);
    return received;
}

void mantis::driver_impl::virtual_i::virtual_rx_channel::attach_stream(interfaces::i_rx_stream::sptr stream) {
    this->schedule.stop();
    if (stream != nullptr) { // taken, and not released
        this->default_timeout = config::DEFAULT_TIMEOUT;
    }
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
