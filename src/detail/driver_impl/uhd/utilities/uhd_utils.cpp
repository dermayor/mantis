//
// Created by Jon Kler on 4/15/25.
//

#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"
#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_gpio.h"
#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_rx_channel.h"
#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_streams.h"
#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_tx_channel.h"
#include "mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/detail/utilities/general.h"
#include <algorithm>
#include <cmath>

bool mantis::driver_impl::uhd_i::healthcheck(uhd::usrp::multi_usrp::sptr sdr_ptr) {
    try {
        sdr_ptr->get_time_now();
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

void mantis::driver_impl::uhd_i::validate_sample_size(size_t sample_size, size_t expected) {
    if (sample_size != expected) {
        throw mantis::runtime_error("Sample size of " + std::to_string(sample_size) +
                                    " bytes does not match the CPU_SAMPLE_FORMAT that the stream was opened with (" +
                                    std::to_string(expected) + " bytes)");
    }
}

std::vector<double> mantis::driver_impl::uhd_i::get_rates(const uhd::meta_range_t& ranges) {
    std::vector<double> rates;
    rates.reserve(ranges.size());

    for (const auto& range : ranges) {
        rates.emplace_back(range.start());
        if (range.stop() != range.start()) {
            rates.emplace_back(range.stop());
        }
    }
    return rates;
}

std::optional<double> mantis::driver_impl::uhd_i::parse_mcr(const params::msdr_params& params, double default_rate) {
    if (params.master_clock_rate.empty()) {
        return default_rate;
    }
    try {
        size_t parsed = 0;
        const double mcr = std::stod(params.master_clock_rate, &parsed);
        if (parsed != params.master_clock_rate.size() || !std::isfinite(mcr)) {
            return std::nullopt;
        }
        return mcr;
    } catch (const std::exception&) { // not a number, or out of range
        return std::nullopt;
    }
}

mantis::go::msdr::sptr mantis::driver_impl::uhd_i::make_msdr(const uhd::usrp::multi_usrp::sptr& sdr_ptr,
                                                             const uhd::device_addr_t& address,
                                                             const params::msdr_params& params, size_t max_channels) {
    auto msdr = std::make_shared<go::msdr>(params);
    msdr->set_stream_factory(std::make_shared<uhd_stream_factory>(sdr_ptr));
    msdr->set_gpio(uhd_gpio::make(sdr_ptr, params));
    const auto msdr_params = msdr->get_params(); // now with GPIO

    for (size_t num = 0; num < std::min(sdr_ptr->get_tx_num_channels(), max_channels); num++) {
        msdr->get_tx_channels().emplace_back(std::make_shared<uhd_tx_channel>(
            msdr_params, params::mchannel_params{.channel_num = num}, sdr_ptr, address));
    }
    for (size_t num = 0; num < std::min(sdr_ptr->get_rx_num_channels(), max_channels); num++) {
        msdr->get_rx_channels().emplace_back(std::make_shared<uhd_rx_channel>(
            msdr_params, params::mchannel_params{.channel_num = num}, sdr_ptr, address));
    }

    msdr->update_channel_counts();
    return msdr;
}

uhd::usrp::multi_usrp::sptr mantis::driver_impl::uhd_i::init(uhd::device_addr_t address, params::msdr_params& params) {
    uhd::device_addr_t final_make_address(address.to_string());
    const uhd::device_addr_t config_args(params.get_config_args());
    for (const auto& key : config_args.keys()) {
        final_make_address[key] = config_args[key]; // may already be in the address, i.e. mgmt_addr
    }
    if (params.uses_dpdk) { // leave it out otherwise, UHD enables DPDK for use_dpdk=0 as well
        set_dpdk_started();
        final_make_address["use_dpdk"] = "1";
    }
    auto usrp = uhd::usrp::multi_usrp::make(final_make_address);

    if (!params.clock_source.empty()) {
        usrp->set_clock_source(params.clock_source);
    }
    if (!params.time_source.empty()) {
        usrp->set_time_source(params.time_source);
    }

    const bool uses_dpdk = params.uses_dpdk;
    params = mantis::params::msdr_params::from_uhd_device_addr(address, params);
    params.uses_dpdk = uses_dpdk;

    return usrp;
}
