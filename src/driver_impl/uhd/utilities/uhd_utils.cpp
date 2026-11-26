//
// Created by Jon Kler on 4/15/25.
//

#include "mantis/driver_impl/uhd/utilities/uhd_utils.h"

#include "mantis/driver_impl/uhd/interface_impl/uhd_rx_channel.h"
#include "mantis/driver_impl/uhd/interface_impl/uhd_tx_channel.h"

#include <mantis/lib/utilities/prints.h>

bool mantis::driver_impl::uhd_i::healthcheck(uhd::usrp::multi_usrp::sptr sdr_ptr) {
    try {
        sdr_ptr->get_time_now();
    } catch (const std::runtime_error& err) {
        return false;
    }
    return true;
}

void mantis::driver_impl::uhd_i::initialize_tx_channels_independent(
    const params::msdr_params& params,
    const uhd::usrp::multi_usrp::sptr& sdr_ptr,
    std::vector<mantis::go::mtx_channel::sptr>& tx_channels,
    const uhd::device_addr_t& device_address) {
    uhd::stream_args_t stream_args{config::CPU_SAMPLE_FORMAT, config::OTW_SDR_FORMAT};

    // TODO consider the init function for this, id the address in the msdr params enough? might be (as in init by channel not sdr)
    size_t total_tx_channels = sdr_ptr->get_tx_num_channels();
    for (size_t curr_channel = 0; curr_channel < total_tx_channels; curr_channel++) {
        stream_args.channels = {curr_channel};
        tx_channels.emplace_back(
            std::make_shared<uhd_tx_channel>(params,
                                             params::mchannel_params{.channel_num = curr_channel},
                                             sdr_ptr,
                                             sdr_ptr->get_tx_stream(stream_args),
                                             device_address));
    }
}

void mantis::driver_impl::uhd_i::initialize_rx_channels_independent(
    const params::msdr_params params,
    const uhd::usrp::multi_usrp::sptr& sdr_ptr,
    std::vector<mantis::go::mrx_channel::sptr>& rx_channels,
    const uhd::device_addr_t device_address) {
    uhd::stream_args_t stream_args{config::CPU_SAMPLE_FORMAT, config::OTW_SDR_FORMAT};

    // TODO consider the init function for this, id the address in the msdr params enough? might be (as in init by channel not sdr)
    size_t total_rx_channels = sdr_ptr->get_rx_num_channels();
    for (size_t curr_channel = 0; curr_channel < total_rx_channels; curr_channel++) {
        stream_args.channels = {curr_channel};
        rx_channels.emplace_back(
            std::make_shared<uhd_rx_channel>(params,
                                             params::mchannel_params{.channel_num = curr_channel},
                                             sdr_ptr,
                                             sdr_ptr->get_rx_stream(stream_args),
                                             device_address));
    }
}


void mantis::driver_impl::uhd_i::initialize_single_tx_channel(
    const params::msdr_params params,
    const uhd::usrp::multi_usrp::sptr& sdr_ptr,
    std::vector<mantis::go::mtx_channel::sptr>& tx_channels,
    const uhd::device_addr_t device_address,
    size_t channel_num) {
    uhd::stream_args_t stream_args{config::CPU_SAMPLE_FORMAT, config::OTW_SDR_FORMAT};
    stream_args.channels = {channel_num};

    tx_channels.emplace_back(
        std::make_shared<uhd_tx_channel>(params,
                                         params::mchannel_params{.channel_num = channel_num},
                                         sdr_ptr,
                                         sdr_ptr->get_tx_stream(stream_args),
                                         device_address));
}

void mantis::driver_impl::uhd_i::initialize_single_rx_channel(
    const params::msdr_params params,
    const uhd::usrp::multi_usrp::sptr& sdr_ptr,
    std::vector<mantis::go::mrx_channel::sptr>& rx_channels,
    const uhd::device_addr_t device_address,
    size_t channel_num) {
    uhd::stream_args_t stream_args{config::CPU_SAMPLE_FORMAT, config::OTW_SDR_FORMAT};
    stream_args.channels = {channel_num};

    rx_channels.emplace_back(
        std::make_shared<uhd_rx_channel>(params,
                                         params::mchannel_params{.channel_num = 0},
                                         sdr_ptr,
                                         sdr_ptr->get_rx_stream(stream_args),
                                         device_address));
}

uhd::usrp::multi_usrp::sptr mantis::driver_impl::uhd_i::init(uhd::device_addr_t address,
                                                             params::msdr_params& params) {
    // TODO: when we actually have the device we should check if just doing the old method (XMACRO) also works

    mantis::utils::pdebug("UHD Init: Starting UHD initialization...");
    mantis::utils::pdebug("UHD Init: Input address: " + address.to_string());
    mantis::utils::pdebug("UHD Init: Config args: " + params.get_config_args());
    mantis::utils::pdebug("UHD Init: Find args (including DPDK): " + params.get_find_args());

    // Use only user-provided parameters, filter out UHD-discovered parameters
    mantis::utils::pdebug("UHD Init: Building user parameters string...");
    std::string user_params;

    if (!params.transport.empty())
    {
        user_params += "transport=" + params.transport + ",";
        mantis::utils::pdebug("UHD Init: Added transport=" + params.transport);
    }
    if (!params.use_dpdk.empty())
    {
        user_params += "use_dpdk=" + params.use_dpdk + ",";
        mantis::utils::pdebug("UHD Init: Added use_dpdk=" + params.use_dpdk);
    }
    if (!params.dpdk_corelist.empty())
    {
        user_params += "dpdk_corelist=" + params.dpdk_corelist + ",";
        mantis::utils::pdebug("UHD Init: Added dpdk_corelist=" + params.dpdk_corelist);
    }
    if (!params.dpdk_pci_whitelist.empty())
    {
        user_params += "dpdk_pci_whitelist=" + params.dpdk_pci_whitelist + ",";
        mantis::utils::pdebug("UHD Init: Added dpdk_pci_whitelist=" + params.dpdk_pci_whitelist);
    }
    if (!params.dpdk_file_prefix.empty())
    {
        user_params += "dpdk_file_prefix=" + params.dpdk_file_prefix + ",";
        mantis::utils::pdebug("UHD Init: Added dpdk_file_prefix=" + params.dpdk_file_prefix);
    }
    if (!params.dst_macs.empty())
    {
        user_params += "dst_macs=" + params.dst_macs + ",";
        mantis::utils::pdebug("UHD Init: Added dst_macs=" + params.dst_macs);
    }
    if (!params.channels.empty())
    {
        user_params += "channels=" + params.channels + ",";
        mantis::utils::pdebug("UHD Init: Added channels=" + params.channels);
    }
    if (!params.name.empty())
    {
        user_params += "name=" + params.name + ",";
        mantis::utils::pdebug("UHD Init: Added name=" + params.name);
    }
    if (!params.addr.empty())
    {
        user_params += "addr=" + params.addr + ",";
        mantis::utils::pdebug("UHD Init: Added addr=" + params.addr);
    }

    mantis::utils::pdebug("UHD Init: Complete user params string: " + user_params);
    uhd::device_addr_t final_make_address(user_params);
    mantis::utils::pdebug("UHD Init: Final make address: " + final_make_address.to_string());

    try
    {
        mantis::utils::pdebug("UHD Init: Calling uhd::usrp::multi_usrp::make()...");
        auto usrp = uhd::usrp::multi_usrp::make(final_make_address);
        mantis::utils::pdebug("UHD Init: USRP created successfully");

        mantis::utils::pdebug("UHD Init: Setting clock source to: " + params.clock_source);
        usrp->set_clock_source(params.clock_source);

        mantis::utils::pdebug("UHD Init: Setting time source to: " + params.time_source);
        usrp->set_time_source(params.time_source);

        mantis::utils::pdebug("UHD Init: Updating params from device address...");
        params = mantis::params::msdr_params::from_uhd_device_addr(address, params);

        mantis::utils::pdebug("UHD Init: Initialization completed successfully");
        return usrp;
    }
    catch (const std::exception& e)
    {
        mantis::utils::perror("UHD Init: Exception during USRP creation: " + std::string(e.what()));
        throw;
    }
}

uhd::stream_cmd_t::stream_mode_t mantis::driver_impl::uhd_i::mantis_rx_mode_to_uhd_mode(
    go::receive_mode mode) {
    switch (mode) {
        case go::receive_mode::CONTINUOUS:
            return uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS;
        case go::receive_mode::STOP_CONTINUOUS:
            return uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS;
        case go::receive_mode::NUM_SAMPS_DONE:
            return uhd::stream_cmd_t::STREAM_MODE_NUM_SAMPS_AND_DONE;
        case go::receive_mode::NUM_SAMPS_MORE:
            return uhd::stream_cmd_t::STREAM_MODE_NUM_SAMPS_AND_MORE;
        default:
            utils::perror(errors::mantis_errno(errors::error_code::FAILED_RX_MODE_CONVERSION));
            throw;
    }
}

uhd::rx_metadata_t::error_code_t mantis::driver_impl::uhd_i::mantis_error_code_to_uhd_code(
    metadata_errors::mrx_metadata_error_codes code)
{
    switch (code)
    {
    case metadata_errors::mrx_metadata_error_codes::ALIGNMENT:
        return uhd::rx_metadata_t::error_code_t::ERROR_CODE_ALIGNMENT;

    case metadata_errors::mrx_metadata_error_codes::BAD_PACKET:
        return uhd::rx_metadata_t::error_code_t::ERROR_CODE_BAD_PACKET;

    case metadata_errors::mrx_metadata_error_codes::BROKEN_CHAIN:
        return uhd::rx_metadata_t::error_code_t::ERROR_CODE_BROKEN_CHAIN;

    case metadata_errors::mrx_metadata_error_codes::LATE:
        return uhd::rx_metadata_t::error_code_t::ERROR_CODE_LATE_COMMAND;

    case metadata_errors::mrx_metadata_error_codes::NO_ERROR:
        return uhd::rx_metadata_t::ERROR_CODE_NONE;

    case metadata_errors::mrx_metadata_error_codes::OVERFLOW:
        return uhd::rx_metadata_t::ERROR_CODE_OVERFLOW;

    case metadata_errors::mrx_metadata_error_codes::TIMEOUT:
        return uhd::rx_metadata_t::ERROR_CODE_TIMEOUT;
    }
    return uhd::rx_metadata_t::error_code_t::ERROR_CODE_NONE;
}