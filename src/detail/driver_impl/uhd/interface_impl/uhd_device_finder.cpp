//
// Created by Jon Kler on 4/14/25.
//

#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_device_finder.h"
#include "mantis/detail/driver_impl/uhd/supported_device_types/b200.h"
#include "mantis/detail/driver_impl/uhd/supported_device_types/unknown.h"
#include "mantis/detail/driver_impl/uhd/supported_device_types/x300.h"
#include "mantis/detail/driver_impl/uhd/supported_device_types/x400.h"

#include "mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h"
#include "mantis/detail/utilities/prints.h"

#include <uhd/usrp/multi_usrp.hpp>

template <typename T> using device = mantis::interfaces::i_uhd_supported_device<T>;

const std::unordered_map<std::string, uhd_builder_function_t> mantis::driver_impl::uhd_i::uhd_device_finder::builders =
    {{"x300", device<supported_devices::x300>::make},
     {"b200", device<supported_devices::b200>::make},
     {"x400", device<supported_devices::x400>::make},
     {"unknown", device<supported_devices::unknown>::make}};

std::unordered_map<std::string, std::weak_ptr<mantis::go::msdr>>
    mantis::driver_impl::uhd_i::uhd_device_finder::initialized_devices = {};

std::vector<uhd::device_addr_t>
mantis::driver_impl::uhd_i::uhd_device_finder::find_unused_addresses(const params::msdr_params& params) {
    uhd::device_addr_t hint(params.get_find_args());
    if (!params.mgmt_addr.empty()) {
        hint["mgmt_addr"] = params.mgmt_addr;
    }
    // if it can't be used, look for the device as usual. init() reports the problem
    if (is_dpdk_search(params) && get_dpdk_status().is_usable()) {
        set_dpdk_started();
        hint["use_dpdk"] = "1";
        if (!params.second_addr.empty()) {
            hint["second_addr"] = params.second_addr;
        }
    }
    auto addresses = uhd::device::find(hint);
    std::erase_if(addresses, [](const auto& address) {
        const auto it = initialized_devices.find(address.to_string());
        return it != initialized_devices.end() && !it->second.expired();
    });
    return addresses;
}

mantis::errors::error_code
mantis::driver_impl::uhd_i::uhd_device_finder::init(unsigned int required_num,
                                                    std::vector<mantis::go::msdr::sptr>& o_initialized_sdrs,
                                                    const params::msdr_params& params) {

    const auto found_devices = find_unused_addresses(params);

    if (found_devices.empty()) {
        return errors::error_code::NO_SDRS_FOUND;
    }

    if (found_devices.size() < required_num) {
        return errors::error_code::INSUFFICIENT_SDRS_FOUND;
    }

    const size_t needed = (required_num == 0) ? found_devices.size() : required_num;
    auto last_error = errors::error_code::SUCCESS;
    std::vector<std::pair<std::string, go::msdr::sptr>> new_sdrs;

    for (const auto& address : found_devices) {
        if (new_sdrs.size() == needed) {
            break;
        }

        const std::string device_type = address.get("type", "unknown");
        const auto build_func = builders.contains(device_type) ? builders.at(device_type) : builders.at("unknown");

        params::msdr_params device_params = params::msdr_params::from_uhd_device_addr(address, params);

        device_params.uses_dpdk = is_dpdk_requested(params) && supports_dpdk(address);
        if (device_params.uses_dpdk) {
            if (const auto status = get_dpdk_status(); !status.is_usable()) {
                utils::perror("Can't use DPDK: " + status.problem);
                last_error = errors::error_code::DPDK_UNAVAILABLE;
                continue;
            }
        }

        try {
            const auto [err, sdr_ptr] = build_func(address, device_params);
            if (sdr_ptr != nullptr) {
                new_sdrs.emplace_back(address.to_string(), sdr_ptr);
                continue;
            }
            last_error = err;
        } catch (const std::exception& e) { // driver errors
            utils::perror(e.what());
            last_error = errors::error_code::SDR_INIT_FAILURE;
        }
        utils::pwarn("Could not init " + address.to_string() + ": " + errors::mantis_errno(last_error));
    }

    // all or nothing, unless the user asked for everything, in which case anything will do
    if (new_sdrs.empty() || (required_num != 0 && new_sdrs.size() < needed)) {
        return last_error;
    }

    for (const auto& [address, sdr_ptr] : new_sdrs) {
        o_initialized_sdrs.emplace_back(sdr_ptr);
        initialized_devices[address] = sdr_ptr;
    }

    return errors::error_code::SUCCESS;
}

std::vector<mantis::params::msdr_params>
mantis::driver_impl::uhd_i::uhd_device_finder::find_unused(const params::msdr_params& params) {
    std::vector<params::msdr_params> found;
    for (const auto& address : find_unused_addresses(params)) {
        found.emplace_back(params::msdr_params::from_uhd_device_addr(address, params));
        found.back().uses_dpdk = is_dpdk_requested(params) && supports_dpdk(address);
    }
    return found;
}

size_t mantis::driver_impl::uhd_i::uhd_device_finder::get_num_connected_unused(const params::msdr_params& params) {
    return find_unused_addresses(params).size();
}
