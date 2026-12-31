#include "fake_usrp.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <string>
#include <thread>
#include <uhd/build_info.hpp>
#include <uhd/device.hpp>
#include <utility>

namespace {
    constexpr double B200_MAX_CLOCK = 61.44e6; // for a single channel in each direction
    constexpr double TX_BUFFER_S = 0.02;

    std::weak_ptr<fake::usrp> last_usrp;

    //! device time, in seconds
    double now() {
        static const auto start = std::chrono::steady_clock::now();
        return 100 + std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }

    void sleep_until(double time) {
        if (const double seconds = time - now(); seconds > 0) {
            std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
        }
    }

    //! b200, x300, or empty for no device
    std::string get_type() {
        const char* type = std::getenv("MANTIS_FAKE_USRP");
        return type != nullptr ? type : "";
    }

    //! of the b200 series
    std::string get_product() {
        const char* product = std::getenv("MANTIS_FAKE_PRODUCT");
        return product != nullptr ? product : "B210";
    }
} // namespace

// ------------------------------------------------------------ replacements for libuhd
const std::string uhd::build_info::enabled_components() {
    return std::string("LibUHD, USB, B200, X300, MPMD") + (std::getenv("MANTIS_FAKE_DPDK") != nullptr ? ", DPDK" : "");
}

uhd::device_addrs_t uhd::device::find(const device_addr_t& hint, device_filter_t) {
    fake::last_find = hint;
    const std::string type = get_type();
    if (type.empty()) {
        return {};
    }
    device_addr_t address;
    address["type"] = type;
    address["product"] = type == "b200" ? get_product() : "X310";
    address["serial"] = "FAKE01";
    if (type != "b200") {
        address["addr"] = "192.168.40.2";
    }
    for (const auto& key : hint.keys()) {
        if (address.has_key(key) && address[key] != hint[key]) {
            return {};
        }
    }
    return {address};
}

uhd::usrp::multi_usrp::sptr uhd::usrp::multi_usrp::make(const device_addr_t& address) {
    auto usrp = std::make_shared<fake::usrp>(address, get_type() == "b200");
    last_usrp = usrp;
    return usrp;
}

// ------------------------------------------------------------ device
uhd::device_addr_t fake::last_find;

fake::usrp::usrp(const uhd::device_addr_t& _address, bool _is_b200)
    : address(_address), gpio_src(12, "RFB"), is_b200(_is_b200),
      master_clock_rate(address.cast<double>("master_clock_rate", 0)) {}

std::shared_ptr<fake::usrp> fake::usrp::get() { return last_usrp.lock(); }

size_t fake::usrp::count_active() {
    std::lock_guard guard(this->lock);
    size_t count = 0;
    const auto add = [&](const auto& streamers) {
        for (const auto& [channels, streamer] : streamers) {
            count += streamer.expired() ? 0 : channels.size();
        }
    };
    add(this->rx_streamers);
    add(this->tx_streamers);
    return count;
}

std::shared_ptr<fake::tx_streamer> fake::usrp::get_last_tx() {
    std::lock_guard guard(this->lock);
    return this->tx_streamers.empty() ? nullptr : this->tx_streamers.back().second.lock();
}

void fake::usrp::validate(size_t new_channels) {
    const auto check_unique = [this](const auto& streamers) {
        std::lock_guard guard(this->lock);
        std::set<size_t> used;
        for (const auto& [channels, streamer] : streamers) {
            for (const size_t num : channels) {
                if (!streamer.expired() && !used.insert(num).second) {
                    throw uhd::runtime_error("channel is already being streamed");
                }
            }
        }
    };
    check_unique(this->rx_streamers);
    check_unique(this->tx_streamers);
    if (!this->is_b200) {
        return;
    }

    // b200_impl::update_enables
    if (this->count_active() == 3) {
        throw uhd::runtime_error("b200: 2 RX 1 TX and 1 RX 2 TX configurations not possible");
    }

    // b200_impl::set_auto_tick_rate, which also considers channels that no one uses, and enforce_tick_rate_limits
    const double max_clock = B200_MAX_CLOCK / static_cast<double>(new_channels);
    double fastest = this->master_clock_rate;
    if (this->master_clock_rate == 0) {
        for (size_t num = 0; num < CHANNELS; num++) {
            fastest = std::max({fastest, this->rx.at(num).rate.load(), this->tx.at(num).rate.load()});
        }
    }
    if (fastest > max_clock) {
        throw uhd::value_error("Requested sampling rate exceeds maximum tick rate");
    }
}

uhd::rx_streamer::sptr fake::usrp::get_rx_stream(const uhd::stream_args_t& args) {
    auto streamer = std::make_shared<rx_streamer>(*this, args.channels);
    {
        std::lock_guard guard(this->lock);
        this->rx_streamers.emplace_back(args.channels, streamer);
    }
    this->validate(args.channels.size());
    return streamer;
}

uhd::tx_streamer::sptr fake::usrp::get_tx_stream(const uhd::stream_args_t& args) {
    auto streamer = std::make_shared<tx_streamer>(*this, args.channels);
    {
        std::lock_guard guard(this->lock);
        this->tx_streamers.emplace_back(args.channels, streamer);
    }
    this->validate(args.channels.size());
    return streamer;
}

uhd::time_spec_t fake::usrp::get_time_now(size_t) { return {now()}; }

uhd::tune_result_t fake::usrp::set_rx_freq(const uhd::tune_request_t& request, size_t num) {
    this->rx.at(num).freq = request.target_freq;
    return {};
}

uhd::tune_result_t fake::usrp::set_tx_freq(const uhd::tune_request_t& request, size_t num) {
    this->tx.at(num).freq = request.target_freq;
    return {};
}

// ------------------------------------------------------------ gpio
std::vector<fake::usrp::gpio_call> fake::usrp::take_gpio_calls() {
    std::lock_guard guard(this->gpio_lock);
    return std::exchange(this->gpio_calls, {});
}

void fake::usrp::set_gpio_attr(const std::string& bank, const std::string& attr, uint32_t value, uint32_t mask,
                               size_t) {
    if (bank != "FP0" || this->gpio_fails) {
        throw uhd::runtime_error("The hardware has no GPIO bank " + bank);
    }
    {
        std::lock_guard guard(this->gpio_lock);
        this->gpio_calls.push_back({attr, value, mask});
    }
    if (attr != "OUT" && attr != "DDR") {
        return;
    }
    auto& reg = attr == "OUT" ? this->gpio_out : this->gpio_ddr;
    const uint32_t current = reg;
    std::this_thread::yield();
    reg = (current & ~mask) | (value & mask);
}

uint32_t fake::usrp::get_gpio_attr(const std::string& bank, const std::string& attr, size_t) {
    if (bank != "FP0" || attr != "READBACK" || this->gpio_fails) {
        throw uhd::runtime_error("The hardware has no gpio attribute " + attr);
    }
    return (this->gpio_out & this->gpio_ddr) | (this->gpio_in & ~this->gpio_ddr);
}

std::vector<std::string> fake::usrp::get_gpio_src(const std::string& bank, size_t) {
    if (this->is_b200 || bank != "FP0") {
        throw uhd::not_implemented_error("get_gpio_src() not implemented for this motherboard!");
    }
    return this->gpio_src;
}

void fake::usrp::set_gpio_src(const std::string&, const std::vector<std::string>& src, size_t) { this->gpio_src = src; }

// ------------------------------------------------------------ rx
void fake::rx_streamer::issue_stream_cmd(const uhd::stream_cmd_t& cmd) {
    if (cmd.stream_mode == uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS) {
        this->left = 0;
        this->device.streaming--;
        return;
    }
    if (this->channels.size() > 1 && cmd.stream_now) {
        throw uhd::runtime_error("Invalid recv stream command - stream now on multiple channels in a single streamer "
                                 "will fail to time align.");
    }
    this->rate = this->device.get_rx_rate(this->channels.front());
    for (const size_t num : this->channels) {
        if (this->device.get_rx_rate(num) != this->rate) {
            throw uhd::runtime_error("channels of the same streamer have different rates");
        }
    }

    const bool continuous = cmd.stream_mode == uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS;
    this->device.streaming += continuous;
    this->left = continuous ? std::numeric_limits<size_t>::max() : cmd.num_samps;
    this->start_time = cmd.stream_now ? now() : cmd.time_spec.get_real_secs();
    this->late = this->start_time < now() - 0.01;
    this->received = 0;
}

size_t fake::rx_streamer::recv(const buffs_type& buffs, size_t num_samples, uhd::rx_metadata_t& metadata,
                               double timeout, bool one_packet) {
    metadata.reset();
    if (buffs.size() != this->channels.size()) {
        throw uhd::runtime_error("wrong number of buffers");
    }
    if (this->late) {
        this->late = false;
        this->left = 0;
        metadata.error_code = uhd::rx_metadata_t::ERROR_CODE_LATE_COMMAND;
        return 0;
    }

    const size_t count = std::min({num_samples, this->left, one_packet ? this->get_max_num_samps() : num_samples});
    const double ready = this->start_time + static_cast<double>(this->received + count) / this->rate;
    if (count == 0 || ready - now() > timeout) {
        sleep_until(now() + timeout);
        metadata.error_code = uhd::rx_metadata_t::ERROR_CODE_TIMEOUT;
        return 0;
    }
    sleep_until(ready);

    metadata.has_time_spec = true;
    metadata.time_spec = uhd::time_spec_t(this->start_time) +
                         uhd::time_spec_t::from_ticks(static_cast<long long>(this->received), this->rate);
    const auto first = static_cast<size_t>(std::llround(this->start_time * this->rate)) + this->received;
    for (size_t i = 0; i < this->channels.size(); i++) {
        auto* samples = static_cast<sample*>(buffs[i]);
        for (size_t j = 0; j < count; j++) {
            samples[j] = {static_cast<float>((first + j) % 65536), static_cast<float>(this->channels[i])};
        }
    }
    this->received += count;
    this->left -= count;
    return count;
}

// ------------------------------------------------------------ tx
size_t fake::tx_streamer::send(const buffs_type& buffs, size_t num_samples, const uhd::tx_metadata_t& metadata,
                               double) {
    if (buffs.size() != this->channels.size()) {
        throw uhd::runtime_error("wrong number of buffers");
    }
    this->last = {.samples = {}, .metadata = metadata};
    for (size_t i = 0; i < buffs.size(); i++) {
        const auto* samples = static_cast<const sample*>(buffs[i]);
        this->last.samples.emplace_back(samples, samples + num_samples);
    }

    const double start = metadata.has_time_spec ? metadata.time_spec.get_real_secs() : now();
    this->busy_until = std::max(this->busy_until, start) +
                       static_cast<double>(num_samples) / this->device.get_tx_rate(this->channels.front());
    sleep_until(this->busy_until - TX_BUFFER_S);

    if (metadata.end_of_burst) {
        std::lock_guard guard(this->lock);
        for (size_t i = 0; i < this->channels.size(); i++) {
            uhd::async_metadata_t message;
            message.channel = i; // uhd counts from the first channel of the streamer
            message.has_time_spec = false;
            message.event_code = uhd::async_metadata_t::EVENT_CODE_BURST_ACK;
            this->messages.push_back(message);
        }
    }
    return num_samples;
}

bool fake::tx_streamer::recv_async_msg(uhd::async_metadata_t& metadata, double timeout) {
    const double deadline = now() + timeout;
    do {
        {
            std::lock_guard guard(this->lock);
            if (!this->messages.empty()) {
                metadata = this->messages.front();
                this->messages.pop_front();
                return true;
            }
        }
        sleep_until(std::min(deadline, now() + 0.001));
    } while (now() < deadline);
    return false;
}
