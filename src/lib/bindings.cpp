#include "mantis/lib/bindings.h"
#include "mantis/detail/device_manager/device_manager.h"

#ifdef M_UHD
#include "mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h"
#endif

#define GET_D_MAN auto& d_man = mantis::device_manager::get_instance()

mantis::errors::error_code MANTIS_API mantis::init(int num, params::msdr_params msdr_params) {
    GET_D_MAN;
    return d_man.init(num, msdr_params);
}

mantis::errors::error_code MANTIS_API mantis::init_all(params::msdr_params msdr_params) {
    GET_D_MAN;
    return d_man.init_all(msdr_params);
}

std::pair<mantis::errors::error_code, mantis::go::mtx_channel::sptr>
    MANTIS_API mantis::get_tx_channel(const params::msdr_params& msdr_params, size_t channel_num) {
    GET_D_MAN;
    return d_man.get_tx_channel(msdr_params, channel_num);
}

std::pair<mantis::errors::error_code, mantis::go::mrx_channel::sptr>
    MANTIS_API mantis::get_rx_channel(const params::msdr_params& msdr_params, size_t channel_num) {
    GET_D_MAN;
    return d_man.get_rx_channel(msdr_params, channel_num);
}

std::pair<mantis::errors::error_code, mantis::go::mpipe::sptr>
    MANTIS_API mantis::open_pipe(const params::pipe_init_params& init_params) {
    GET_D_MAN;
    return d_man.open_pipe(init_params);
}

std::pair<mantis::errors::error_code, mantis::sdr_usage>
    MANTIS_API mantis::get_channel_usage(const params::msdr_params& msdr_params) {
    GET_D_MAN;
    return d_man.get_channel_usage(msdr_params);
}

mantis::errors::error_code MANTIS_API mantis::release(const params::msdr_params& msdr_params) {
    GET_D_MAN;
    return d_man.release(msdr_params);
}

std::vector<mantis::params::msdr_params> MANTIS_API mantis::find(params::msdr_params params) {
    GET_D_MAN;
    return d_man.find(params);
}

std::vector<mantis::params::msdr_params> MANTIS_API mantis::get_connected() {
    GET_D_MAN;
    return d_man.get_connected();
}

mantis::dpdk_status MANTIS_API mantis::get_dpdk_status() {
    (void)device_manager::get_instance(); // loads the config
#ifdef M_UHD
    return driver_impl::uhd_i::get_dpdk_status();
#else
    return {.enabled = config::USE_DPDK, .problem = "mantis was built without UHD"};
#endif
}
