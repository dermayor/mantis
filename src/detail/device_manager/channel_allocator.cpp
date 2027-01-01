#include "mantis/detail/device_manager/channel_allocator.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <set>

namespace {
    using namespace mantis;
    using ec = errors::error_code;

    constexpr double SAFE_RATE = 1e6; // supported by everything, and divides most rates

    /**
     * @brief owns the streams and the control of channels which were taken together. The channels are free once it is
     * destroyed
     */
    struct channel_lease {
        std::shared_ptr<std::mutex> lock; // shared with the msdr, which may be gone before we are
        std::vector<go::mtx_channel::sptr> tx, dead_tx;
        std::vector<go::mrx_channel::sptr> rx, dead_rx;
        interfaces::i_tx_stream::sptr tx_stream;
        interfaces::i_rx_stream::sptr rx_stream;
        go::msdr_control::sptr control; // of all channels, except for dead ones

        channel_lease() = default;
        channel_lease(const channel_lease&) = delete;
        channel_lease& operator=(const channel_lease&) = delete;

        ~channel_lease() {
            if (this->lock == nullptr) { // never handed out
                return;
            }
            std::lock_guard guard(*this->lock);
            // streams have to be closed before the channels can be taken again
            const auto detach = [](auto& channels) {
                for (auto& channel : channels) {
                    channel->attach_stream(nullptr);
                }
            };
            detach(this->tx);
            detach(this->rx);
            this->tx_stream.reset();
            this->rx_stream.reset();
            // GPIO pins go last, as they may control something that the streams need, i.e. an antenna switch
            this->control->close();
            this->set_control(nullptr);
            this->set_usage(channel_usage::FREE, channel_usage::FREE);
        }

        //! whether there is a direction with more than 1 channel
        [[nodiscard]] bool is_dual() const {
            return this->tx.size() + this->dead_tx.size() > 1 || this->rx.size() + this->dead_rx.size() > 1;
        }

        //! give all channels that can be used the same control
        void set_control(const go::msdr_control::sptr& new_control) {
            for (auto& channel : this->tx) {
                channel->set_control(new_control);
            }
            for (auto& channel : this->rx) {
                channel->set_control(new_control);
            }
        }

        void set_usage(channel_usage used, channel_usage dead) {
            const auto set = [](auto& channels, channel_usage usage) {
                for (auto& channel : channels) {
                    channel->set_usage(usage);
                }
            };
            set(this->tx, used);
            set(this->rx, used);
            set(this->dead_tx, dead);
            set(this->dead_rx, dead);
        }
    };

    //! channels wanted in a single direction
    struct request {
        size_t count = 0;
        std::vector<size_t> channels; // specific ones, or empty for the first free ones
    };

    template <typename ChannelSptr> bool is_free(const ChannelSptr& channel) {
        return channel->get_usage() == channel_usage::FREE;
    }

    template <typename ChannelSptr> size_t count_used(const std::vector<ChannelSptr>& channels) {
        return channels.size() - std::ranges::count_if(channels, is_free<ChannelSptr>);
    }

    //! pick the requested channels out of all channels of the sdr
    template <typename ChannelSptr>
    ec pick(const std::vector<ChannelSptr>& all, const request& wanted, ec insufficient,
            std::vector<ChannelSptr>& o_picked) {
        if (!wanted.channels.empty()) {
            for (const size_t channel_num : wanted.channels) {
                if (channel_num >= all.size()) {
                    return insufficient;
                }
                if (!is_free(all[channel_num])) {
                    return ec::CHANNEL_IN_USE;
                }
                o_picked.emplace_back(all[channel_num]);
            }
            return ec::SUCCESS;
        }

        if (all.size() < wanted.count) {
            return insufficient;
        }
        for (const auto& channel : all) {
            if (o_picked.size() < wanted.count && is_free(channel)) {
                o_picked.emplace_back(channel);
            }
        }
        return o_picked.size() < wanted.count ? ec::INSUFFICIENT_FREE_CHANNELS : ec::SUCCESS;
    }

    //! add a free channel to dead, if there is one that wasn't picked
    template <typename ChannelSptr>
    bool pick_dead(const std::vector<ChannelSptr>& all, const std::vector<ChannelSptr>& picked,
                   std::vector<ChannelSptr>& o_dead) {
        for (const auto& channel : all) {
            if (is_free(channel) && std::ranges::find(picked, channel) == picked.end()) {
                o_dead.emplace_back(channel);
                return true;
            }
        }
        return false;
    }

    /**
     * @brief with an automatic master clock uhd considers the rates of all channels, even those that no one uses any
     * more. One that was left too fast for 2 channels would fail the new stream, and whoever left it there may be long
     * gone
     */
    void slow_down_free_channels(go::msdr& msdr, double max_rate) {
        const auto too_fast = [&](const auto& channel) { return is_free(channel) && channel->get_rate() > max_rate; };
        if (std::ranges::none_of(msdr.get_tx_channels(), too_fast) &&
            std::ranges::none_of(msdr.get_rx_channels(), too_fast)) {
            return;
        }
        // all of them, as the clock has to be a multiple of every rate
        utils::pwarn("Resetting the rates of channels which aren't in use, as they are too fast for 2 channels");
        const auto reset = [](const auto& channels) {
            for (const auto& channel : channels) {
                if (is_free(channel)) {
                    channel->set_rate(SAFE_RATE);
                }
            }
        };
        reset(msdr.get_tx_channels());
        reset(msdr.get_rx_channels());
    }

    //! make sure that the sdr is able to stream the picked channels, turning on dead ones if it has to
    ec apply_rules(go::msdr& msdr, channel_lease& lease) {
        const auto params = msdr.get_params();
        const auto rules = allocator::get_rules(params);
        const size_t used_tx = count_used(msdr.get_tx_channels());
        const size_t used_rx = count_used(msdr.get_rx_channels());

        if (rules.shared_lo && ((!lease.tx.empty() && used_tx > 0) || (!lease.rx.empty() && used_rx > 0))) {
            return ec::SHARED_LO_IN_USE;
        }

        const size_t total_tx = used_tx + lease.tx.size();
        const size_t total_rx = used_rx + lease.rx.size();
        if (rules.no_three_channels && total_tx + total_rx == 3) {
            // the lonely channel needs a partner in its own stream, so that stream has to be ours
            const bool added = total_tx == 1
                                   ? !lease.tx.empty() && pick_dead(msdr.get_tx_channels(), lease.tx, lease.dead_tx)
                                   : !lease.rx.empty() && pick_dead(msdr.get_rx_channels(), lease.rx, lease.dead_rx);
            if (!added) {
                return ec::UNSUPPORTED_CHANNEL_LAYOUT;
            }
        }

        if (rules.max_dual_mcr > 0 && lease.is_dual() &&
            std::strtod(params.master_clock_rate.c_str(), nullptr) > rules.max_dual_mcr) {
            return ec::INVALID_MCR;
        }
        return ec::SUCCESS;
    }

    std::pair<ec, std::shared_ptr<channel_lease>> take(go::msdr& msdr, const request& tx, const request& rx,
                                                       channel_usage usage) {
        const auto lock = msdr.get_stream_lock();
        std::lock_guard guard(*lock);
        const auto lease = std::make_shared<channel_lease>();

        if (const auto err = pick(msdr.get_tx_channels(), tx, ec::INSUFFICIENT_TX_CHANNELS, lease->tx);
            err != ec::SUCCESS) {
            return {err, nullptr};
        }
        if (const auto err = pick(msdr.get_rx_channels(), rx, ec::INSUFFICIENT_RX_CHANNELS, lease->rx);
            err != ec::SUCCESS) {
            return {err, nullptr};
        }
        if (const auto err = apply_rules(msdr, *lease); err != ec::SUCCESS) {
            return {err, nullptr};
        }

        try {
            if (const double max_rate = allocator::get_rules(msdr.get_params()).max_dual_mcr;
                max_rate > 0 && lease->is_dual()) {
                slow_down_free_channels(msdr, max_rate);
            }
            if (!lease->tx.empty()) {
                lease->tx_stream = msdr.get_stream_factory()->make_tx_stream(lease->tx, lease->dead_tx);
            }
            if (!lease->rx.empty()) {
                lease->rx_stream = msdr.get_stream_factory()->make_rx_stream(lease->rx, lease->dead_rx);
            }
        } catch (const std::exception& e) { // driver errors
            utils::perror(std::string("Could not create stream: ") + e.what());
            return {ec::STREAM_FAILURE, nullptr};
        }

        // channels of a pipe aren't given their stream, as they can't be streamed on their own
        if (usage == channel_usage::SINGLE) {
            for (auto& channel : lease->tx) {
                channel->attach_stream(lease->tx_stream);
            }
            for (auto& channel : lease->rx) {
                channel->attach_stream(lease->rx_stream);
            }
        }
        lease->control = std::make_shared<go::msdr_control>(msdr.get_gpio_bank());
        lease->set_control(lease->control);
        lease->set_usage(usage, channel_usage::DEAD);
        lease->lock = lock; // from now on the lease has to be returned
        return {ec::SUCCESS, lease};
    }

    //! pointers to the channels which keep the lease alive
    template <typename ChannelSptr>
    std::vector<ChannelSptr> share(const std::shared_ptr<channel_lease>& lease,
                                   const std::vector<ChannelSptr>& channels) {
        std::vector<ChannelSptr> shared;
        for (const auto& channel : channels) {
            shared.emplace_back(lease, channel.get());
        }
        return shared;
    }

    template <typename ChannelSptr> std::vector<size_t> get_nums(const std::vector<ChannelSptr>& channels) {
        std::vector<size_t> nums;
        for (const auto& channel : channels) {
            nums.emplace_back(channel->get_channel_num());
        }
        return nums;
    }

    //! nullopt if count contradicts the specific channels, or if there are duplicates
    std::optional<request> make_request(size_t count, const std::vector<size_t>& channels) {
        const std::set<size_t> unique(channels.begin(), channels.end());
        if (unique.size() != channels.size() || (!channels.empty() && count != 0 && count != channels.size())) {
            return std::nullopt;
        }
        return request{.count = count, .channels = channels};
    }
} // namespace

mantis::allocator::channel_rules mantis::allocator::get_rules(const params::msdr_params& params) {
    if (params.type == "b200") { // b200, b210, b200mini, etc...
        return {.shared_lo = true, .no_three_channels = true, .max_dual_mcr = 30.72e6};
    }
    return {};
}

std::pair<mantis::errors::error_code, mantis::go::mtx_channel::sptr>
mantis::allocator::take_tx_channel(go::msdr& msdr, size_t channel_num) {
    if (msdr.get_tx_channels().empty()) {
        return {ec::NO_TX_CHANNELS, nullptr};
    }
    const auto [err, lease] = take(msdr, {.count = 1, .channels = {channel_num}}, {}, channel_usage::SINGLE);
    return {err, lease == nullptr ? nullptr : share(lease, lease->tx).front()};
}

std::pair<mantis::errors::error_code, mantis::go::mrx_channel::sptr>
mantis::allocator::take_rx_channel(go::msdr& msdr, size_t channel_num) {
    if (msdr.get_rx_channels().empty()) {
        return {ec::NO_RX_CHANNELS, nullptr};
    }
    const auto [err, lease] = take(msdr, {}, {.count = 1, .channels = {channel_num}}, channel_usage::SINGLE);
    return {err, lease == nullptr ? nullptr : share(lease, lease->rx).front()};
}

std::pair<mantis::errors::error_code, mantis::go::mpipe::sptr>
mantis::allocator::open_pipe(go::msdr& msdr, const params::pipe_init_params& init_params) {
    const auto tx = make_request(init_params.tx_chan_num, init_params.tx_channels);
    const auto rx = make_request(init_params.rx_chan_num, init_params.rx_channels);
    if (!tx.has_value() || !rx.has_value() ||
        (tx->count + tx->channels.size() + rx->count + rx->channels.size() == 0)) {
        return {ec::INVALID_ARGUMENT, nullptr};
    }

    const auto [err, lease] = take(msdr, *tx, *rx, channel_usage::PIPE);
    if (lease == nullptr) {
        return {err, nullptr};
    }
    return {ec::SUCCESS, std::make_shared<go::mpipe>(share(lease, lease->tx), share(lease, lease->rx),
                                                     interfaces::i_tx_stream::sptr(lease, lease->tx_stream.get()),
                                                     interfaces::i_rx_stream::sptr(lease, lease->rx_stream.get()),
                                                     get_nums(lease->dead_tx), get_nums(lease->dead_rx))};
}
