#include "mantis/detail/device_manager/device_manager.h"
#include "mantis/detail/device_manager/channel_allocator.h"
#include "mantis/detail/utilities/config_io.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <nlohmann/json.hpp>

#ifdef M_UHD

#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_device_finder.h"
#include "mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h"

#endif

#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_device_finder.h"

mantis::device_manager& mantis::device_manager::get_instance() {
    static device_manager device_manager;
    return device_manager;
}

mantis::device_manager::device_manager() {
    this->configure();
    this->dispatch_monitoring_thread();
}

mantis::device_manager::~device_manager() {
    {
        std::lock_guard guard(this->monitoring_lock);
        this->running = false;
    }
    this->monitoring_cv.notify_all();

    if (this->monitoring_thread.joinable()) {
        this->monitoring_thread.join();
    }
}

void mantis::device_manager::dispatch_monitoring_thread() {
    this->running = true;
    // copied, as the config may be changed while we're running
    this->monitoring_thread = std::thread([this, sleep_time = config::MONITOR_THREAD_SLEEP_TIME]() {
        std::unique_lock guard(this->monitoring_lock);
        while (!this->monitoring_cv.wait_for(guard, std::chrono::milliseconds(sleep_time),
                                             [this]() { return !this->running; })) {
            guard.unlock();
            this->check_sdrs();
            guard.lock();
        }
    });
}

void mantis::device_manager::check_sdrs() {
    // checking involves talking to the device which may take a while, so don't hold the lock while doing so
    std::vector<go::msdr::sptr> sdrs;
    {
        std::lock_guard guard(this->lock);
        sdrs = this->connected_sdrs;
    }

    for (const auto& msdr : sdrs) {
        if (!msdr->is_valid()) {
            continue;
        }

        bool healthy = false;
        try {
            healthy = msdr->health_check();
        } catch (...) { // driver exceptions must not take down the whole process
        }

        if (!healthy) {
            utils::perror("SDR failed healthcheck and was invalidated: " + msdr->get_params().get_find_args());
            msdr->invalidate();
        }
    }
}

mantis::errors::error_code mantis::device_manager::init(int num, params::msdr_params msdr_params) {
    std::lock_guard guard(this->lock);
    return mantis::device_manager::init_internal(num, this->connected_sdrs, msdr_params);
}

mantis::errors::error_code mantis::device_manager::init_all(params::msdr_params msdr_params) {
    return this->init(0, std::move(msdr_params));
}

mantis::errors::error_code mantis::device_manager::init_internal(int num, std::vector<go::msdr::sptr>& o_found_sdrs,
                                                                 const params::msdr_params& msdr_params) {
    using driver_impl::virtual_i::virtual_device_finder;

    if (num < 0) {
        return errors::error_code::INVALID_ARGUMENT;
    }

    try {
        (void)params::parse_use_dpdk(msdr_params.use_dpdk);
    } catch (const mantis::runtime_error& e) {
        utils::perror(e.what());
        return errors::error_code::INVALID_ARGUMENT;
    }

    size_t needed_sdrs = num; // 0 for as many as there are

    if (config::FORCE_VIRTUAL && config::ALLOW_VIRTUAL) {
        if (num == 0) { // virtual sdrs only exist once they are asked for, so there are no others to connect to
            return o_found_sdrs.empty() ? errors::error_code::NO_SDRS_FOUND : errors::error_code::SUCCESS;
        }
        return virtual_device_finder::init(needed_sdrs, o_found_sdrs, msdr_params);
    }

/**
 * TODO will have to also check for num of each channel type when initing
 */
#ifdef M_UHD
    using driver_impl::uhd_i::uhd_device_finder;

    const size_t available = uhd_device_finder::get_num_connected_unused(msdr_params);
    const size_t uhd_sdrs = (num == 0) ? available : std::min(available, needed_sdrs);

    // a radio that was asked for by its address isn't replaced by a virtual one
    if (available == 0 && driver_impl::uhd_i::is_dpdk_search(msdr_params)) {
        const auto status = driver_impl::uhd_i::get_dpdk_status();
        utils::perror(status.is_usable() ? "No SDR found at " + msdr_params.addr + " using DPDK"
                                         : "Can't use DPDK: " + status.problem);
        return status.is_usable() ? errors::error_code::NO_SDRS_FOUND : errors::error_code::DPDK_UNAVAILABLE;
    }

    // don't init some if we can't init all
    if (!config::ALLOW_VIRTUAL && uhd_sdrs < needed_sdrs) {
        return errors::error_code::INSUFFICIENT_SDRS_FOUND;
    }

    if (uhd_sdrs > 0) {
        // when all are requested init whatever is possible
        const auto err = uhd_device_finder::init(num == 0 ? 0 : uhd_sdrs, o_found_sdrs, msdr_params);
        if (!errors::succeeded(err)) { // sdr is there but can't be used, don't hide it by falling back to virtual
            return err;
        }
        if (num != 0) {
            needed_sdrs -= uhd_sdrs;
        }
    }
#endif

    if (num == 0) {
        return o_found_sdrs.empty() ? errors::error_code::NO_SDRS_FOUND : errors::error_code::SUCCESS;
    }

    if (needed_sdrs == 0) {
        return errors::error_code::SUCCESS;
    }

    // remainder goes to virtual
    if (!config::ALLOW_VIRTUAL) {
        return errors::error_code::INSUFFICIENT_SDRS_FOUND;
    }
    return virtual_device_finder::init(needed_sdrs, o_found_sdrs, msdr_params);
}

template <typename Func> auto mantis::device_manager::with_sdr(const params::msdr_params& msdr_params, Func func) {
    using result_t = decltype(func(std::declval<go::msdr&>()));

    std::lock_guard guard(this->lock);
    errors::error_code relevant_error =
        (this->connected_sdrs.empty()) ? errors::error_code::NO_SDRS_CONNECTED : errors::error_code::NO_MATCHING_SDR;

    for (const auto& msdr : this->connected_sdrs) {
        if (!params::msdr_params::compare(msdr_params, msdr->get_params())) {
            continue;
        }
        if (!msdr->is_valid()) {
            relevant_error = errors::error_code::INVALID_SDR;
            continue;
        }

        result_t result = func(*msdr);
        if (errors::succeeded(result.first)) {
            return result;
        }
        relevant_error = result.first; // update relevant error to most recent error
    }
    return result_t{relevant_error, {}};
}

std::pair<mantis::errors::error_code, mantis::go::mtx_channel::sptr>
mantis::device_manager::get_tx_channel(const params::msdr_params& msdr_params, size_t channel_num) {
    return this->with_sdr(msdr_params, [&](go::msdr& msdr) { return allocator::take_tx_channel(msdr, channel_num); });
}

std::pair<mantis::errors::error_code, mantis::go::mrx_channel::sptr>
mantis::device_manager::get_rx_channel(const params::msdr_params& msdr_params, size_t channel_num) {
    return this->with_sdr(msdr_params, [&](go::msdr& msdr) { return allocator::take_rx_channel(msdr, channel_num); });
}

std::pair<mantis::errors::error_code, mantis::go::mpipe::sptr>
mantis::device_manager::open_pipe(const params::pipe_init_params& init_params) {
    if (init_params.tx_chan_num == 0 && init_params.rx_chan_num == 0 && init_params.tx_channels.empty() &&
        init_params.rx_channels.empty()) {
        return {errors::error_code::INVALID_ARGUMENT, nullptr};
    }
    return this->with_sdr(init_params.source_params,
                          [&](go::msdr& msdr) { return allocator::open_pipe(msdr, init_params); });
}

std::pair<mantis::errors::error_code, mantis::sdr_usage>
mantis::device_manager::get_channel_usage(const params::msdr_params& msdr_params) {
    return this->with_sdr(msdr_params,
                          [](go::msdr& msdr) { return std::pair{errors::error_code::SUCCESS, msdr.get_usage()}; });
}

mantis::errors::error_code mantis::device_manager::release(const params::msdr_params& msdr_params) {
    std::lock_guard guard(this->lock);
    if (this->connected_sdrs.empty()) {
        return errors::error_code::NO_SDRS_CONNECTED;
    }

    const auto matches = [&](const go::msdr::sptr& msdr) {
        return params::msdr_params::compare(msdr_params, msdr->get_params());
    };
    const auto in_use = [](const auto& channel) { return channel->get_usage() != channel_usage::FREE; };

    std::vector<go::msdr::sptr> released;
    for (const auto& msdr : this->connected_sdrs) {
        if (!matches(msdr)) {
            continue;
        }
        if (std::ranges::any_of(msdr->get_tx_channels(), in_use) ||
            std::ranges::any_of(msdr->get_rx_channels(), in_use)) {
            return errors::error_code::CHANNEL_IN_USE;
        }
        released.emplace_back(msdr);
    }
    if (released.empty()) {
        return errors::error_code::NO_MATCHING_SDR;
    }

    std::erase_if(this->connected_sdrs, matches);

    // the monitoring thread may be in the middle of checking these. Wait for it, so that the devices are actually
    // closed when we return
    for (auto& msdr : released) {
        while (msdr.use_count() > 1) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        // same for whoever just released a channel
        const auto held = [](const auto& channel) { return channel.use_count() > 1; };
        while (std::ranges::any_of(msdr->get_tx_channels(), held) ||
               std::ranges::any_of(msdr->get_rx_channels(), held)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        msdr.reset();
    }
    return errors::error_code::SUCCESS;
}

std::vector<mantis::params::msdr_params> mantis::device_manager::find(params::msdr_params params) {
    std::lock_guard guard(this->lock);

    std::vector<params::msdr_params> found_devices{};
#ifdef M_UHD
    auto found_uhd_devices = driver_impl::uhd_i::uhd_device_finder::find_unused(params);
    found_devices.insert(found_devices.end(), found_uhd_devices.begin(), found_uhd_devices.end());
#endif
    return found_devices;
}

std::vector<mantis::params::msdr_params> mantis::device_manager::get_connected() {
    std::lock_guard guard(this->lock);

    std::vector<params::msdr_params> connected_devices{};
    connected_devices.reserve(this->connected_sdrs.size());

    for (const auto& msdr : this->connected_sdrs) {
        connected_devices.emplace_back(msdr->get_params());
    }
    return connected_devices;
}

void mantis::device_manager::configure() {
    const std::string config_file = config::get_path();
    std::ifstream mantis_config_json(config_file);
    if (!mantis_config_json.is_open()) {
        if (std::getenv("MANTIS_CONFIG_FILE") != nullptr) { // the user asked for this specific file
            throw mantis::runtime_error("Unable to open Json: " + config_file +
                                        ", given by the MANTIS_CONFIG_FILE env var");
        }
        utils::pwarn("No config file found at " + config_file +
                     ", using defaults. set MANTIS_CONFIG_FILE env var for custom location");
        return;
    }

    nlohmann::json data;
    try {
        data = nlohmann::json::parse(mantis_config_json);
    } catch (const nlohmann::json::exception& e) {
        throw mantis::runtime_error("Failed to parse " + config_file + ": " + e.what());
    }
    config::apply(data);

    if (config::ALLOW_VIRTUAL && config::USE_CONFIG_MSDRS) {
        if (!data.contains("VIRTUAL_MSDRS")) {
            mantis::utils::pwarn("USE_CONFIG_MSDRS enabled but none given");
            return;
        }
        for (const auto& msdr_json : data["VIRTUAL_MSDRS"]) {
            try {
                this->connected_sdrs.emplace_back(std::make_shared<go::msdr>(msdr_json));
            } catch (const std::exception& e) {
                throw mantis::runtime_error(std::string("Failed to create msdr from VIRTUAL_MSDRS: ") + e.what());
            }
        }
    }
}
