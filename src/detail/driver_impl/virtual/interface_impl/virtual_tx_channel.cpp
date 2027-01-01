#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_tx_channel.h"
#include <algorithm>
#include <cmath>

static constexpr size_t MAX_ASYNC_MESSAGES = 128;
static constexpr double MAX_ASYNC_TIMEOUT_S = 3600.0 * 24;

void mantis::driver_impl::virtual_i::async_message_queue::push(size_t channel_num, time_tag time,
                                                               metadata_errors::async_mtx_metadata_error_codes code) {
    go::async_mtx_metadata message{};
    message.channel = channel_num;
    message.has_time_spec = true;
    message.time_spec = time;
    message.code = code;

    {
        std::lock_guard guard(this->lock);
        if (this->messages.size() >= MAX_ASYNC_MESSAGES) {
            this->messages.pop_front();
        }
        this->messages.push_back(message);
    }
    this->cv.notify_one();
}

mantis::errors::error_code mantis::driver_impl::virtual_i::async_message_queue::pop(go::async_mtx_metadata& message,
                                                                                    double timeout) {
    const std::chrono::duration<double> wait_time(std::isnan(timeout) ? 0.0
                                                                      : std::clamp(timeout, 0.0, MAX_ASYNC_TIMEOUT_S));

    std::unique_lock guard(this->lock);
    if (!this->cv.wait_for(guard, wait_time, [this]() { return !this->messages.empty(); })) {
        return errors::error_code::TIMEOUT;
    }

    message = this->messages.front();
    this->messages.pop_front();
    return errors::error_code::SUCCESS;
}

void mantis::driver_impl::virtual_i::async_message_queue::clear() {
    std::lock_guard guard(this->lock);
    this->messages.clear();
}

void mantis::driver_impl::virtual_i::virtual_tx_channel::attach_stream(interfaces::i_tx_stream::sptr stream) {
    this->messages.clear();
    if (stream != nullptr) { // taken, and not released
        this->default_timeout = config::DEFAULT_TIMEOUT;
    }
}

size_t mantis::driver_impl::virtual_i::virtual_tx_channel::send(const char* data, size_t sample_size,
                                                                size_t num_samples, go::mtx_metadata& tx_metadata) {
    using error_codes = metadata_errors::async_mtx_metadata_error_codes;
    this->validate_not_in_pipe();

    if (wait_for_time_spec(tx_metadata) == wait_result::LATE) {
        this->messages.push(this->get_channel_num(), this->get_time_now(), error_codes::LATE);
    }

    const size_t sent =
        this->write(data, sample_size, num_samples, tx_metadata.timeout.value_or(this->default_timeout));

    if (tx_metadata.end_of_burst && sent == num_samples) {
        this->messages.push(this->get_channel_num(), this->get_time_now(), error_codes::BURST_ACK);
    }

    tx_metadata.start_of_burst = false;
    tx_metadata.has_time_spec = false;
    return sent;
}

mantis::errors::error_code
mantis::driver_impl::virtual_i::virtual_tx_channel::recv_async_message(go::async_mtx_metadata& message,
                                                                       double timeout) {
    this->validate_not_in_pipe();
    return this->messages.pop(message, timeout);
}
