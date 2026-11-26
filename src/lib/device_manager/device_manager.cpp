//
// Created by Jon Kler on 3/23/25.
//

#include "mantis/lib/device_manager/device_manager.h"

#include <fstream>
#include <mantis/lib/utilities/prints.h>
#include <mutex>
#include <nlohmann/json.hpp>
#include <utility>

#ifdef __pymantis

#    include <csignal>

#endif

#ifdef __uhd

#    include "mantis/driver_impl/uhd/interface_impl/uhd_device_finder.h"

#endif

#include "mantis/driver_impl/virtual/interface_impl/virtual_device_finder.h"


mantis::device_manager& mantis::device_manager::get_instance() {
    static device_manager s_device_manager;  // NOSONAR(S6018)
    return s_device_manager;
}

mantis::device_manager::device_manager() {
#ifdef __pymantis
    std::signal(SIGINT, [](int sig) {
        std::exit(128 + sig);
    });  // needed this because otherwise pybind11 may not exit a while(true) cpp loop
#endif

    this->configure();
    this->running.store(true);  // monitor running
    errors::succeeded(this->dispatch_monitoring_thread());  // TODO fail behavior?
    // TODO(SCORPION-679): add a thread that reconnects devices
}

mantis::device_manager::~device_manager() {
    if (this->running.load()) {
        this->running.store(false);
    }

    if (this->monitoring_thread.joinable()) {
        this->monitoring_thread.join();
    }
}

mantis::errors::error_code mantis::device_manager::dispatch_monitoring_thread() {
    this->monitoring_thread = std::jthread([this]() {
        while (this->running) {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(config::MONITOR_THREAD_SLEEP_TIME));
            this->lock.lock();
            for (const auto& msdr : this->connected_sdrs) {
                if (!msdr->health_check()) {
                    msdr->invalidate();
                }
            }
            this->lock.unlock();
        }
    });
    return errors::error_code::SUCCESS;
}

mantis::errors::error_code mantis::device_manager::init(int num,
                                                        const params::msdr_params& msdr_params) {
    this->lock.lock();
    const mantis::errors::error_code result =
        mantis::device_manager::init_internal(num, this->connected_sdrs, msdr_params);
    this->lock.unlock();
    return result;
}

mantis::errors::error_code
mantis::device_manager::init_internal(int num,
                                      std::vector<go::msdr::sptr>& o_found_sdrs,
                                      const params::msdr_params& msdr_params) {
    if (config::FORCE_VIRTUAL && config::ALLOW_VIRTUAL) {
        if (auto err =
                driver_impl::virtual_i::virtual_device_finder::init(num, o_found_sdrs, msdr_params);
            !errors::succeeded(err)) {
            return err;
        }
        return errors::error_code::SUCCESS;
    }

    int needed_sdrs{num};
    // before we init we need the total number of found devices
#ifdef __uhd
    auto uhd_sdrs = static_cast<int>(
        driver_impl::uhd_i::uhd_device_finder::get_num_connected_unused(msdr_params));

    if (uhd_sdrs > needed_sdrs) {
        // only init what we need
        uhd_sdrs = needed_sdrs;
        needed_sdrs = 0;
    } else {
        needed_sdrs -= uhd_sdrs;
    }

#endif

    if (!config::ALLOW_VIRTUAL && needed_sdrs > 0) {
        return errors::error_code::INSUFFICIENT_SDRS_FOUND;
    }

#ifdef __uhd
    if (!config::FORCE_VIRTUAL) {
        auto err = driver_impl::uhd_i::uhd_device_finder::init(uhd_sdrs, o_found_sdrs, msdr_params);
        if (!errors::succeeded(err) && !config::ALLOW_VIRTUAL) {
            return err;
        }
    }
#endif

    // remainder goes to virtual
    if (config::ALLOW_VIRTUAL) {
        auto err = driver_impl::virtual_i::virtual_device_finder::init(needed_sdrs,
                                                                       o_found_sdrs,
                                                                       msdr_params);
        if (!errors::succeeded(err)) {
            return err;
        }
    }

    return errors::error_code::SUCCESS;
}

mantis::errors::error_code
mantis::device_manager::init_all(const params::msdr_params& msdr_params) {
    const std::scoped_lock lk(this->lock);
#ifdef __uhd
    if (auto err =
            driver_impl::uhd_i::uhd_device_finder::init(0, this->connected_sdrs, msdr_params);
        !errors::succeeded<errors::error_code::NO_SDRS_CONNECTED>(err)) {
        return err;
    }
#endif
    return errors::error_code::SUCCESS;
}


std::pair<mantis::errors::error_code, mantis::go::mtx_channel::sptr>
mantis::device_manager::get_tx_channel(const params::msdr_params& msdr_params, size_t channel_num) {
    const std::scoped_lock lk(this->lock);

    errors::error_code relevant_error = (this->connected_sdrs.empty()) ?
                                            errors::error_code::NO_SDRS_CONNECTED :
                                            errors::error_code::NO_MATCHING_SDR;

    for (const auto& msdr : this->connected_sdrs) {
        if (!params::msdr_params::compare(msdr_params, msdr->get_params())) {
            continue;
        }

        if (!msdr->is_valid()) {
            relevant_error = errors::error_code::INVALID_SDR;
            continue;
        }

        auto [error_code, tx_channel] = msdr->get_tx_channel(channel_num);

        if (!errors::succeeded(error_code)) {
            relevant_error = error_code;  // update relevant error to most recent perror
            continue;
        }

        if (tx_channel.use_count() > 2) {
            relevant_error = errors::error_code::CHANNEL_IN_USE;
            continue;
        }

        return {errors::error_code::SUCCESS, tx_channel};
    }

    if (errors::succeeded_as_long_as_not<errors::error_code::INVALID_SDR>(relevant_error) &&
        config::ALLOW_VIRTUAL) {
        auto virtual_msdr = std::make_shared<go::msdr>(msdr_params, channel_num + 1, 0);

        this->connected_sdrs.emplace_back(virtual_msdr);

        auto [error_code, tx_channel] = virtual_msdr->get_tx_channel(channel_num);
        if (!errors::succeeded(error_code)) {
            return {error_code, nullptr};
        }

        return {errors::error_code::SUCCESS, tx_channel};
    }

    return {relevant_error, nullptr};
}

std::pair<mantis::errors::error_code, mantis::go::mrx_channel::sptr>
mantis::device_manager::get_rx_channel(const params::msdr_params& msdr_params, size_t channel_num) {
    const std::scoped_lock lk(this->lock);

    errors::error_code relevant_error = (this->connected_sdrs.empty()) ?
                                            errors::error_code::NO_SDRS_CONNECTED :
                                            errors::error_code::NO_MATCHING_SDR;
    for (const auto& msdr : this->connected_sdrs) {
        if (!params::msdr_params::compare(msdr_params, msdr->get_params())) {
            continue;
        }

        if (!msdr->is_valid()) {
            relevant_error = errors::error_code::INVALID_SDR;
            continue;
        }

        auto [error_code, rx_channel] = msdr->get_rx_channel(channel_num);

        if (!errors::succeeded(error_code)) {
            relevant_error = error_code;  // update relevant error to most recent perror
            continue;
        }

        if (rx_channel.use_count() > 2) {
            relevant_error = errors::error_code::CHANNEL_IN_USE;
            continue;
        }

        return {errors::error_code::SUCCESS, rx_channel};
    }


    if (errors::succeeded_as_long_as_not<errors::error_code::INVALID_SDR>(relevant_error) &&
        config::ALLOW_VIRTUAL) {
        auto virtual_msdr = std::make_shared<go::msdr>(msdr_params, 0, channel_num + 1);

        this->connected_sdrs.emplace_back(virtual_msdr);

        auto [error_code, rx_channel] = virtual_msdr->get_rx_channel(channel_num);
        if (!errors::succeeded(error_code)) {
            return {error_code, nullptr};
        }

        return {errors::error_code::SUCCESS, rx_channel};
    }

    return {relevant_error, nullptr};
}

std::vector<mantis::params::msdr_params>
mantis::device_manager::find(const params::msdr_params& params) {
    std::vector<params::msdr_params> found_devices{};

#ifdef __uhd
    const std::string args_str = params.get_find_args();
    auto found_uhd_devices = uhd::device::find(args_str);
    for (const auto& device : found_uhd_devices) {
        params::msdr_params curr_params;
        params::msdr_params::from_str(device.to_string(), curr_params, ",");
        found_devices.emplace_back(curr_params);
    }
#endif
    return found_devices;
}

void mantis::device_manager::configure() {
    static constexpr auto mantis_config_file_env_key = "MANTIS_CONFIG_FILE";
    static constexpr auto default_mantis_config_file_name = "mantis-config.json";
    static constexpr auto default_mantis_config_file_path = "/usr/local/share/mantis";

    std::string config_file;
    std::vector<std::filesystem::path> candidates;

    // 1. From env variable
    if (const char* config_file_env = std::getenv(mantis_config_file_env_key);
        config_file_env != nullptr) {
        candidates.emplace_back(config_file_env);
    }

    // 2. In CWD
    candidates.emplace_back(std::filesystem::current_path() / default_mantis_config_file_name);

    // 3. In parent of CWD
    candidates.emplace_back(std::filesystem::current_path().parent_path() /
                            default_mantis_config_file_name);

    // 4. In ~/.config/mantis/mantis-config.json
    const char* home = std::getenv("HOME");
    if (home != nullptr) {
        candidates.emplace_back(std::filesystem::path(home) / ".config" / "mantis" /
                                default_mantis_config_file_name);
    }

    // 5. In /usr/local/share/mantis/mantis-config.json
    candidates.emplace_back(std::filesystem::path(default_mantis_config_file_path) /
                            default_mantis_config_file_name);

    // Looking which candidate exists
    for (const auto& candidate : candidates) {
        utils::pdebug(
            std::format("Looking for mantis configuration file in {}", candidate.string()));
        if (std::filesystem::exists(candidate)) {
            utils::pdebug(std::format("Using configuration file: {}", candidate.string()));
            config_file = candidate;
            break;
        }
    }

    std::ifstream mantis_config_json(config_file);
    if (!mantis_config_json.is_open()) {
        throw std::runtime_error(std::format("Unable to open configuration file: {}, "
                                             "set {} env var for custom location",
                                             default_mantis_config_file_name,
                                             mantis_config_file_env_key));
    }
    nlohmann::json data = nlohmann::json::parse(mantis_config_json);

    // add warnings when null
#define CONFIG_VAR(name, type, default_val)                               \
    try {                                                                 \
        if (data.contains(#name))                                         \
            config::name = data[#name].get<type>();                       \
    } catch (...) {                                                       \
        throw mantis::runtime_error("Failed parsing json field: " #name); \
    }
    MANTIS_CONFIG_VARS
#undef CONFIG_VAR

    if (config::ALLOW_VIRTUAL && config::USE_CONFIG_MSDRS) {
        if (!data.contains("VIRTUAL_MSDRS")) {
            mantis::utils::pwarn("USE_CONFIG_MSDRS enabled but none given");
            return;
        }
        for (auto& msdr_json : data["VIRTUAL_MSDRS"]) {
            this->connected_sdrs.emplace_back(std::make_shared<go::msdr>(msdr_json));
        }
    }
}

std::vector<mantis::params::msdr_params> mantis::device_manager::get_connected() const {
    const std::scoped_lock lk(this->lock);
    std::vector<params::msdr_params> connected_devices{};
    connected_devices.reserve(this->connected_sdrs.size());

    for (const auto& msdr : this->connected_sdrs) {
        connected_devices.emplace_back(msdr->get_params());
    }
    return connected_devices;
}

namespace mantis {
/**
 * @brief friend function to print device_manager to ostream
 */
std::ostream& operator<<(std::ostream& stream, const mantis::device_manager& d_manager) {
    mantis::utils::pinfo("Connected devices: ");

    const std::scoped_lock lk(d_manager.lock);
    if (d_manager.connected_sdrs.empty()) {
        stream << "No devices connected\n";
        return stream;
    }

    int i = 0;
    for (const auto& msdr : d_manager.connected_sdrs) {
        stream << "=================================\n";
        stream << "Mantis Device " << std::to_string(i) << "\n";
        stream << "=================================\n";
        stream << msdr->get_params() << std::endl;
        stream << "\n\n";

        i++;
    }
    return stream;
}
}  // namespace mantis
