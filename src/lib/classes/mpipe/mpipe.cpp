#include "mantis/lib/classes/mpipe/mpipe.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/lib/bindings.h"
#include <algorithm>

namespace {
    //! call a function on every channel, returning all results
    template <typename Channels, typename Func> std::vector<double> for_each(const Channels& channels, Func func) {
        std::vector<double> actual;
        for (const auto& channel : channels) {
            actual.emplace_back(func(*channel));
        }
        return actual;
    }

    //! the driver has no way of checking this, and would go out of bounds
    void validate_buffs(size_t buffs, size_t channels, const std::string& direction) {
        if (channels == 0) {
            throw mantis::runtime_error("The pipe has no " + direction + " channels");
        }
        if (buffs != channels) {
            throw mantis::runtime_error("Got " + std::to_string(buffs) + " buffers for " + std::to_string(channels) +
                                        " " + direction + " channels");
        }
    }
} // namespace

std::pair<mantis::errors::error_code, mantis::go::mpipe::sptr>
mantis::go::mpipe::open_pipe(const params::pipe_init_params& init_params) {
    return mantis::open_pipe(init_params);
}

mantis::go::mpipe::mpipe(std::vector<mtx_channel::sptr> _tx_channels, std::vector<mrx_channel::sptr> _rx_channels,
                         interfaces::i_tx_stream::sptr _tx_stream, interfaces::i_rx_stream::sptr _rx_stream,
                         std::vector<size_t> _dead_tx_channels, std::vector<size_t> _dead_rx_channels)
    : tx_channels(std::move(_tx_channels)), rx_channels(std::move(_rx_channels)), tx_stream(std::move(_tx_stream)),
      rx_stream(std::move(_rx_stream)), dead_tx_channels(std::move(_dead_tx_channels)),
      dead_rx_channels(std::move(_dead_rx_channels)) {}

const mantis::go::msdr_control::sptr& mantis::go::mpipe::get_control() const {
    return this->tx_channels.empty() ? this->rx_channels.front()->get_control()
                                     : this->tx_channels.front()->get_control();
}

bool mantis::go::mpipe::is_valid() const {
    const auto valid = [](const auto& channel) { return channel->is_valid(); };
    return std::all_of(this->tx_channels.begin(), this->tx_channels.end(), valid) &&
           std::all_of(this->rx_channels.begin(), this->rx_channels.end(), valid);
}

size_t mantis::go::mpipe::send(const std::vector<const char*>& buffs, size_t sample_size, size_t num_samples,
                               mtx_metadata& tx_metadata) {
    validate_buffs(buffs.size(), this->tx_channels.size(), "tx");
    return this->tx_stream->send(buffs, sample_size, num_samples, tx_metadata);
}

mantis::errors::error_code mantis::go::mpipe::recv_async_message(async_mtx_metadata& message, double timeout) {
    if (this->tx_stream == nullptr) {
        return errors::error_code::NO_TX_CHANNELS;
    }
    return this->tx_stream->recv_async_message(message, timeout);
}

size_t mantis::go::mpipe::receive(const std::vector<char*>& buffs, size_t sample_size, size_t num_samples,
                                  mrx_metadata& rx_metadata) {
    validate_buffs(buffs.size(), this->rx_channels.size(), "rx");
    return this->rx_stream->receive(buffs, sample_size, num_samples, rx_metadata);
}

mantis::errors::error_code mantis::go::mpipe::start(std::optional<time_tag> start_time) {
    if (this->rx_stream == nullptr) {
        return errors::error_code::NO_RX_CHANNELS;
    }
    return this->rx_stream->start(start_time);
}

void mantis::go::mpipe::stop() {
    if (this->rx_stream != nullptr) {
        this->rx_stream->stop();
    }
}

std::vector<double> mantis::go::mpipe::set_tx_rate(double rate) {
    return for_each(this->tx_channels, [&](auto& channel) { return channel.set_rate(rate); });
}

std::vector<double> mantis::go::mpipe::set_tx_freq(double freq, std::optional<double> lo) {
    return for_each(this->tx_channels, [&](auto& channel) { return channel.set_freq(freq, lo); });
}

std::vector<double> mantis::go::mpipe::set_tx_gain(double gain) {
    return for_each(this->tx_channels, [&](auto& channel) { return channel.set_gain(gain); });
}

std::vector<double> mantis::go::mpipe::set_rx_rate(double rate) {
    return for_each(this->rx_channels, [&](auto& channel) { return channel.set_rate(rate); });
}

std::vector<double> mantis::go::mpipe::set_rx_freq(double freq, std::optional<double> lo) {
    return for_each(this->rx_channels, [&](auto& channel) { return channel.set_freq(freq, lo); });
}

std::vector<double> mantis::go::mpipe::set_rx_gain(double gain) {
    return for_each(this->rx_channels, [&](auto& channel) { return channel.set_gain(gain); });
}
