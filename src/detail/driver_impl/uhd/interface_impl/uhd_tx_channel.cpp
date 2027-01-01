#include "mantis/detail/driver_impl/uhd/interface_impl/uhd_tx_channel.h"
#include "mantis/detail/driver_impl/uhd/utilities/uhd_utils.h"

size_t mantis::driver_impl::uhd_i::uhd_tx_channel::send(const char* data, size_t sample_size, size_t num_samples,
                                                        go::mtx_metadata& tx_metadata) {
    // same as in uhd_rx_channel
    thread_local std::vector<const char*> buffs(1);
    buffs.front() = data;
    return this->require(this->stream)->send(buffs, sample_size, num_samples, tx_metadata);
}

double mantis::driver_impl::uhd_i::uhd_tx_channel::set_rate(double rate) {
    this->get_source()->set_tx_rate(rate, this->get_channel_num());
    return this->get_rate();
}

double mantis::driver_impl::uhd_i::uhd_tx_channel::set_freq(double freq, std::optional<double> lo) {
    uhd::tune_request_t tune_req = {freq};
    if (lo.has_value()) {
        tune_req = {freq, lo.value() - freq};
    }
    this->get_source()->set_tx_freq(tune_req, this->get_channel_num());

    return this->get_freq();
}

double mantis::driver_impl::uhd_i::uhd_tx_channel::set_gain(double gain) {
    this->get_source()->set_tx_gain(gain, this->get_channel_num());
    return this->get_gain();
}

std::pair<double, mantis::errors::error_code>
mantis::driver_impl::uhd_i::uhd_tx_channel::set_power_ref(double power_dbm) {
    if (!this->can_set_power_ref()) {
        return {0, errors::error_code::POWER_REF_UNAVAILABLE};
    }
    this->get_source()->set_tx_power_reference(power_dbm, this->get_channel_num());
    return this->get_power_ref();
}

double mantis::driver_impl::uhd_i::uhd_tx_channel::get_rate() {
    return this->get_source()->get_tx_rate(this->get_channel_num());
}

double mantis::driver_impl::uhd_i::uhd_tx_channel::get_freq() {
    return this->get_source()->get_tx_freq(this->get_channel_num());
}

double mantis::driver_impl::uhd_i::uhd_tx_channel::get_gain() {
    return this->get_source()->get_tx_gain(this->get_channel_num());
}

std::pair<double, mantis::errors::error_code> mantis::driver_impl::uhd_i::uhd_tx_channel::get_power_ref() {
    if (!this->can_set_power_ref()) {
        return {0, errors::error_code::POWER_REF_UNAVAILABLE};
    }
    return {this->get_source()->get_tx_power_reference(this->get_channel_num()), errors::error_code::SUCCESS};
}

bool mantis::driver_impl::uhd_i::uhd_tx_channel::can_set_power_ref() {
    return this->get_source()->has_tx_power_reference(this->get_channel_num());
}

std::vector<double> mantis::driver_impl::uhd_i::uhd_tx_channel::get_valid_sample_rates() {
    return uhd_i::get_rates(this->get_source()->get_tx_rates(this->get_channel_num()));
}

mantis::errors::error_code
mantis::driver_impl::uhd_i::uhd_tx_channel::recv_async_message(go::async_mtx_metadata& message, double timeout) {
    return this->require(this->stream)->recv_async_message(message, timeout);
}
