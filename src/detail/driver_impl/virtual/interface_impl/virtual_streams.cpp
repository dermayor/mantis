#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_streams.h"
#include "mantis/detail/utilities/exceptions.h"
#include <algorithm>
#include <cstring>

namespace {
    template <typename Virtual, typename ChannelSptr> std::shared_ptr<Virtual> to_virtual(const ChannelSptr& channel) {
        auto virtual_channel = std::dynamic_pointer_cast<Virtual>(channel);
        if (virtual_channel == nullptr) {
            throw mantis::runtime_error("Not a virtual channel");
        }
        return virtual_channel;
    }
} // namespace

mantis::driver_impl::virtual_i::virtual_rx_stream::virtual_rx_stream(
    const std::vector<go::mrx_channel::sptr>& channels) {
    for (const auto& channel : channels) {
        this->sources.push_back({to_virtual<virtual_rx_channel>(channel), {}});
    }
}

size_t mantis::driver_impl::virtual_i::virtual_rx_stream::receive(const std::vector<char*>& buffs, size_t sample_size,
                                                                  size_t num_samples, go::mrx_metadata& rx_metadata) {
    const auto waited = this->schedule.wait(rx_metadata);
    if (waited == wait_result::STOPPED) {
        return 0;
    }
    const deadline end(rx_metadata.timeout.value_or(this->default_timeout));

    std::vector<size_t> received;
    for (size_t i = 0; i < this->sources.size(); i++) {
        auto& [channel, pending] = this->sources[i];
        size_t samples = std::min(num_samples, pending.size() / sample_size);
        if (samples > 0) {
            std::memcpy(buffs[i], pending.data(), samples * sample_size);
            pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(samples * sample_size));
        }
        if (samples < num_samples) {
            samples += channel->read(buffs[i] + samples * sample_size, sample_size, num_samples - samples, end.left());
        }
        received.push_back(samples);
    }

    const size_t common = std::ranges::min(received);
    for (size_t i = 0; i < this->sources.size(); i++) {
        auto& pending = this->sources[i].pending;
        pending.insert(pending.begin(), buffs[i] + common * sample_size, buffs[i] + received[i] * sample_size);
    }
    finish_receive(rx_metadata, waited == wait_result::LATE, common == num_samples);
    return common;
}

mantis::driver_impl::virtual_i::virtual_tx_stream::virtual_tx_stream(
    const std::vector<go::mtx_channel::sptr>& channels) {
    for (const auto& channel : channels) {
        this->sinks.push_back({to_virtual<virtual_tx_channel>(channel), 0});
    }
}

void mantis::driver_impl::virtual_i::virtual_tx_stream::push_message(
    metadata_errors::async_mtx_metadata_error_codes code) {
    for (const auto& [channel, ahead] : this->sinks) {
        this->messages.push(channel->get_channel_num(), channel->get_time_now(), code);
    }
}

size_t mantis::driver_impl::virtual_i::virtual_tx_stream::send(const std::vector<const char*>& buffs,
                                                               size_t sample_size, size_t num_samples,
                                                               go::mtx_metadata& tx_metadata) {
    if (wait_for_time_spec(tx_metadata) == wait_result::LATE) {
        this->push_message(metadata_errors::async_mtx_metadata_error_codes::LATE);
    }
    const deadline end(tx_metadata.timeout.value_or(this->default_timeout));

    size_t common = num_samples;
    for (size_t i = 0; i < this->sinks.size(); i++) {
        auto& [channel, ahead] = this->sinks[i];
        if (ahead < num_samples) {
            ahead += channel->write(buffs[i] + ahead * sample_size, sample_size, num_samples - ahead, end.left());
        }
        common = std::min(common, ahead);
    }
    for (auto& sink : this->sinks) {
        sink.ahead -= common;
    }

    if (tx_metadata.end_of_burst && common == num_samples) {
        this->push_message(metadata_errors::async_mtx_metadata_error_codes::BURST_ACK);
    }
    tx_metadata.start_of_burst = false;
    tx_metadata.has_time_spec = false;
    return common;
}

mantis::interfaces::i_tx_stream::sptr mantis::driver_impl::virtual_i::virtual_stream_factory::make_tx_stream(
    const std::vector<go::mtx_channel::sptr>& channels, const std::vector<go::mtx_channel::sptr>&) {
    return std::make_shared<virtual_tx_stream>(channels);
}

mantis::interfaces::i_rx_stream::sptr mantis::driver_impl::virtual_i::virtual_stream_factory::make_rx_stream(
    const std::vector<go::mrx_channel::sptr>& channels, const std::vector<go::mrx_channel::sptr>&) {
    return std::make_shared<virtual_rx_stream>(channels);
}
