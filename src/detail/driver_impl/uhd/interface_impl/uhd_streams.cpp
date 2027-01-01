#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_streams.h"
#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"
#include "mantis/detail/utilities/general.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <chrono>
#include <thread>

namespace {
    //! enough for the command to reach the device in time
    constexpr double ALIGNED_START_DELAY_S = 0.05;
    //! how long to wait for samples which were already on their way when the stream was stopped
    constexpr double DRAIN_TIMEOUT_S = 0.05;
    constexpr auto MAX_DRAIN_TIME = std::chrono::seconds(1);
    //! a start time which is closer than this is left to uhd
    constexpr double NEAR_START_S = 0.02;
    //! how often to check whether stop was called, while waiting for a start time
    constexpr auto STOP_CHECK_INTERVAL = std::chrono::milliseconds(5);
    //! how often to read the time of the device while waiting, as its clock drifts away from the one of the computer
    constexpr double MAX_CLOCK_AGE_S = 1;

    uhd::stream_args_t get_stream_args(const std::vector<size_t>& channels, const std::vector<size_t>& dead) {
        uhd::stream_args_t args{mantis::config::CPU_SAMPLE_FORMAT, mantis::config::OTW_SDR_FORMAT};
        args.channels = channels;
        args.channels.insert(args.channels.end(), dead.begin(), dead.end());
        return args;
    }

    template <typename ChannelSptr> std::vector<size_t> get_nums(const std::vector<ChannelSptr>& channels) {
        std::vector<size_t> nums;
        for (const auto& channel : channels) {
            nums.emplace_back(channel->get_channel_num());
        }
        return nums;
    }
} // namespace

mantis::driver_impl::uhd_i::uhd_rx_stream::uhd_rx_stream(uhd::usrp::multi_usrp::sptr _source,
                                                         std::vector<size_t> _channels, std::vector<size_t> _dead)
    : source(std::move(_source)), channels(std::move(_channels)), dead(std::move(_dead)),
      streamer(this->source->get_rx_stream(get_stream_args(this->channels, this->dead))),
      sample_size(utils::get_sample_size()), trash(this->dead.size()) {}

mantis::driver_impl::uhd_i::uhd_rx_stream::~uhd_rx_stream() {
    if (!this->streaming) {
        return;
    }
    try {
        this->streamer->issue_stream_cmd(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS);
    } catch (const std::exception& e) { // device is probably gone
        utils::pwarn(std::string("Failed to stop streaming: ") + e.what());
    }
}

mantis::driver_impl::uhd_i::uhd_rx_stream::first_sample
mantis::driver_impl::uhd_i::uhd_rx_stream::issue_start(uhd::stream_cmd_t cmd, std::optional<uhd::time_spec_t> time) {
    // the rate of dead channels isn't up to the user, but has to match for the streamer to work
    for (const size_t channel : this->dead) {
        const double rate = this->source->get_rx_rate(this->channels.front());
        if (this->source->get_rx_rate(channel) != rate) {
            this->source->set_rx_rate(rate, channel);
        }
    }

    first_sample first{.delay = 0, .time = time};
    if (!time.has_value() && this->channels.size() + this->dead.size() > 1) {
        first.delay = ALIGNED_START_DELAY_S;
        time = this->source->get_time_now() + uhd::time_spec_t(first.delay);
    }
    cmd.stream_now = !time.has_value();
    if (time.has_value()) {
        cmd.time_spec = *time;
    }
    this->streamer->issue_stream_cmd(cmd);
    return first;
}

std::optional<double> mantis::driver_impl::uhd_i::uhd_rx_stream::wait_for(const uhd::time_spec_t& time) {
    using clock = std::chrono::steady_clock;
    double left = (time - this->source->get_time_now()).get_real_secs();
    while (left > NEAR_START_S) {
        const std::chrono::duration<double> wait_time(std::min(left - NEAR_START_S / 2, MAX_CLOCK_AGE_S));
        const auto end = clock::now() + std::chrono::duration_cast<clock::duration>(wait_time);
        while (clock::now() < end) {
            if (this->streaming && this->stopping) {
                return std::nullopt;
            }
            std::this_thread::sleep_until(std::min(end, clock::now() + STOP_CHECK_INTERVAL));
        }
        left = (time - this->source->get_time_now()).get_real_secs();
    }
    return std::max(left, 0.0);
}

size_t mantis::driver_impl::uhd_i::uhd_rx_stream::receive(const std::vector<char*>& buffs, size_t _sample_size,
                                                          size_t num_samples, go::mrx_metadata& rx_metadata) {
    uhd_i::validate_sample_size(_sample_size, this->sample_size);
    while (this->stopping) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::lock_guard guard(this->lock);
    uhd::rx_metadata_t uhd_md = rx_metadata.convert_to_uhd_md_rx();

    first_sample first = std::exchange(this->pending_start, {});
    if (!this->streaming) {
        uhd::stream_cmd_t cmd{uhd::stream_cmd_t::STREAM_MODE_NUM_SAMPS_AND_DONE};
        cmd.num_samps = num_samples;
        first = this->issue_start(cmd, uhd_md.has_time_spec ? std::optional(uhd_md.time_spec) : std::nullopt);
    }

    double timeout = rx_metadata.timeout.value_or(this->default_timeout) + first.delay;
    if (first.time.has_value()) { // after the command was sent, as reading the time of the device isn't free
        const auto left = this->wait_for(*first.time);
        if (!left.has_value()) {
            rx_metadata.code = metadata_errors::mrx_metadata_error_codes::TIMEOUT;
            return 0;
        }
        timeout += *left;
    }

    this->all_buffs.assign(buffs.begin(), buffs.end());
    for (auto& buff : this->trash) {
        buff.resize(std::max(buff.size(), num_samples * this->sample_size));
        this->all_buffs.push_back(buff.data());
    }

    const size_t received = this->streamer->recv(this->all_buffs, num_samples, uhd_md, timeout, rx_metadata.one_packet);
    go::mrx_metadata::from_uhd_md_rx(rx_metadata, uhd_md);
    return received;
}

mantis::errors::error_code mantis::driver_impl::uhd_i::uhd_rx_stream::start(std::optional<time_tag> start_time) {
    std::lock_guard guard(this->lock);
    if (this->streaming) {
        return errors::error_code::ALREADY_STREAMING;
    }
    std::optional<uhd::time_spec_t> time;
    if (start_time.has_value()) {
        time.emplace(start_time->get_full_secs(), start_time->get_frac_secs());
    }
    this->pending_start = this->issue_start(uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS, time);
    this->streaming = true;
    return errors::error_code::SUCCESS;
}

void mantis::driver_impl::uhd_i::uhd_rx_stream::stop() {
    this->stopping = true;
    std::lock_guard guard(this->lock);
    this->stopping = false; // whoever is waiting still has to wait for the lock
    if (!this->streaming) {
        return;
    }
    this->streamer->issue_stream_cmd(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS);
    this->streaming = false;
    this->pending_start = {};

    // whatever is left would otherwise be returned by the next receive
    const size_t max_samples = this->streamer->get_max_num_samps();
    const size_t channel_count = this->channels.size() + this->dead.size();
    std::vector<std::vector<char>> dropped(channel_count, std::vector<char>(max_samples * this->sample_size));
    std::vector<void*> buffs;
    for (auto& buff : dropped) {
        buffs.push_back(buff.data());
    }
    uhd::rx_metadata_t metadata;
    const auto deadline = std::chrono::steady_clock::now() + MAX_DRAIN_TIME;
    do {
        this->streamer->recv(buffs, max_samples, metadata, DRAIN_TIMEOUT_S, true);
    } while (metadata.error_code != uhd::rx_metadata_t::ERROR_CODE_TIMEOUT &&
             std::chrono::steady_clock::now() < deadline);
}

mantis::driver_impl::uhd_i::uhd_tx_stream::uhd_tx_stream(uhd::usrp::multi_usrp::sptr _source,
                                                         std::vector<size_t> _channels, std::vector<size_t> _dead)
    : source(std::move(_source)), channels(std::move(_channels)), dead(std::move(_dead)),
      streamer(this->source->get_tx_stream(get_stream_args(this->channels, this->dead))),
      sample_size(utils::get_sample_size()) {
    for (const size_t channel : this->dead) {
        this->dead_gains.push_back(this->source->get_tx_gain(channel));
        this->source->set_tx_gain(this->source->get_tx_gain_range(channel).start(), channel);
    }
}

mantis::driver_impl::uhd_i::uhd_tx_stream::~uhd_tx_stream() {
    this->streamer.reset(); // the channels must be off by then
    try {
        for (size_t i = 0; i < this->dead_gains.size(); i++) {
            this->source->set_tx_gain(this->dead_gains[i], this->dead[i]);
        }
    } catch (const std::exception& e) { // device is probably gone
        utils::pwarn(std::string("Failed to restore gain: ") + e.what());
    }
}

size_t mantis::driver_impl::uhd_i::uhd_tx_stream::send(const std::vector<const char*>& buffs, size_t _sample_size,
                                                       size_t num_samples, go::mtx_metadata& tx_metadata) {
    uhd_i::validate_sample_size(_sample_size, this->sample_size);
    if (!this->in_burst) {
        // the rate of dead channels isn't up to the user, but has to match for the streamer to work
        for (const size_t channel : this->dead) {
            const double rate = this->source->get_tx_rate(this->channels.front());
            if (this->source->get_tx_rate(channel) != rate) {
                this->source->set_tx_rate(rate, channel);
            }
        }
    }

    this->all_buffs.assign(buffs.begin(), buffs.end());
    if (!this->dead.empty()) {
        // uhd reads a sample even if there is nothing to send
        this->zeros.resize(std::max(this->zeros.size(), std::max<size_t>(num_samples, 1) * this->sample_size));
        this->all_buffs.insert(this->all_buffs.end(), this->dead.size(), this->zeros.data());
    }

    uhd::tx_metadata_t uhd_md = tx_metadata.convert_to_uhd_md_tx();
    double timeout = tx_metadata.timeout.value_or(this->default_timeout);
    if (!this->in_burst && num_samples > 0 && !uhd_md.has_time_spec && this->all_buffs.size() > 1) {
        // several channels are only aligned if they start at a set time
        uhd_md.start_of_burst = true;
        uhd_md.has_time_spec = true;
        uhd_md.time_spec = this->source->get_time_now() + uhd::time_spec_t(ALIGNED_START_DELAY_S);
        timeout += ALIGNED_START_DELAY_S;
    }
    const size_t sent = this->streamer->send(this->all_buffs, num_samples, uhd_md, timeout);

    if (tx_metadata.end_of_burst && sent == num_samples) {
        this->in_burst = false;
    } else if (sent > 0) {
        this->in_burst = true;
    }

    // only the first buffer of a burst is scheduled, the rest follow it. Same as the virtual channels
    if (sent > 0 || num_samples == 0) {
        tx_metadata.start_of_burst = false;
        tx_metadata.has_time_spec = false;
    }
    return sent;
}

mantis::errors::error_code
mantis::driver_impl::uhd_i::uhd_tx_stream::recv_async_message(go::async_mtx_metadata& message, double timeout) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(std::max(timeout, 0.0));
    uhd::async_metadata_t uhd_md;
    do {
        const std::chrono::duration<double> left = deadline - std::chrono::steady_clock::now();
        if (!this->streamer->recv_async_msg(uhd_md, std::max(left.count(), 0.0))) {
            return errors::error_code::TIMEOUT;
        }
    } while (uhd_md.channel >= this->channels.size()); // no one cares about dead channels

    message = go::async_mtx_metadata::to_async_mtx_md(uhd_md);
    message.channel = this->channels[uhd_md.channel]; // uhd counts from the first channel of the streamer
    return errors::error_code::SUCCESS;
}

mantis::interfaces::i_tx_stream::sptr
mantis::driver_impl::uhd_i::uhd_stream_factory::make_tx_stream(const std::vector<go::mtx_channel::sptr>& channels,
                                                               const std::vector<go::mtx_channel::sptr>& dead) {
    return std::make_shared<uhd_tx_stream>(this->source, get_nums(channels), get_nums(dead));
}

mantis::interfaces::i_rx_stream::sptr
mantis::driver_impl::uhd_i::uhd_stream_factory::make_rx_stream(const std::vector<go::mrx_channel::sptr>& channels,
                                                               const std::vector<go::mrx_channel::sptr>& dead) {
    return std::make_shared<uhd_rx_stream>(this->source, get_nums(channels), get_nums(dead));
}
