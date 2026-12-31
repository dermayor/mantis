#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_device_finder.h"
#include "mantis/detail/utilities/prints.h"

static constexpr int DEFAULT_CHANNEL_COUNT = 1;

mantis::errors::error_code
mantis::driver_impl::virtual_i::virtual_device_finder::init(unsigned int required_num,
                                                            std::vector<mantis::go::msdr::sptr>& o_initialized_sdrs,
                                                            const params::msdr_params& params) {
    params::msdr_params virtual_params = params;
    if (virtual_params.type.empty()) {
        virtual_params.type = "virtual";
    }
    if (virtual_params.tx_channel_count < 0) {
        virtual_params.tx_channel_count = DEFAULT_CHANNEL_COUNT;
    }
    if (virtual_params.rx_channel_count < 0) {
        virtual_params.rx_channel_count = DEFAULT_CHANNEL_COUNT;
    }

    std::vector<go::msdr::sptr> new_sdrs; // all or nothing
    try {
        for (unsigned int i = 0; i < required_num; ++i) {
            new_sdrs.emplace_back(std::make_shared<go::msdr>(virtual_params, virtual_params.tx_channel_count,
                                                             virtual_params.rx_channel_count,
                                                             virtual_params.gpio_pin_num));
        }
    } catch (const std::exception& e) { // bad host, port already in use, etc...
        utils::perror(std::string("Failed to create virtual SDR: ") + e.what());
        return errors::error_code::SDR_INIT_FAILURE;
    }

    o_initialized_sdrs.insert(o_initialized_sdrs.end(), new_sdrs.begin(), new_sdrs.end());
    return errors::error_code::SUCCESS;
}

std::vector<mantis::params::msdr_params>
mantis::driver_impl::virtual_i::virtual_device_finder::find_unused(const params::msdr_params&) {
    return {};
}

size_t mantis::driver_impl::virtual_i::virtual_device_finder::get_num_connected_unused(const params::msdr_params&) {
    return 0;
}
