#include "mantis/lib/classes/msdr/msdr.h"
#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_gpio.h"
#include "mantis/detail/driver_impl/virtual/interface_impl/virtual_streams.h"
#include "mantis/detail/driver_impl/virtual/utilities/virtual_utils.h"
#include "mantis/detail/gpio/gpio_bank.h"
#include "mantis/detail/utilities/exceptions.h"
#include <algorithm>
#include <cctype>

//! used to give every msdr its own default filenames
static std::atomic<size_t> sdr_init_num{0};

//! get field from json as string. Field names are capitalized in the json. Numbers are fine too
static std::string get_field(const nlohmann::json& msdr_json, std::string field, const std::string& default_val) {
    std::transform(field.begin(), field.end(), field.begin(), [](unsigned char c) { return std::toupper(c); });

    const auto it = msdr_json.find(field);
    if (it == msdr_json.end() || it->is_null()) {
        return default_val;
    }
    if (it->is_string()) {
        const auto value = it->get<std::string>();
        return value.empty() ? default_val : value;
    }
    if (it->is_number()) {
        return it->dump();
    }
    throw mantis::runtime_error("Invalid value for msdr field " + field + ": " + it->dump());
}

//! nullptr if there are no pins
static mantis::interfaces::i_gpio::uptr make_virtual_gpio(size_t pin_num) {
    if (pin_num > mantis::interfaces::i_gpio::MAX_PINS) {
        throw mantis::runtime_error("A virtual SDR can have up to " +
                                    std::to_string(mantis::interfaces::i_gpio::MAX_PINS) + " GPIO pins, not " +
                                    std::to_string(pin_num));
    }
    return pin_num == 0 ? nullptr : std::make_unique<mantis::driver_impl::virtual_i::virtual_gpio>(pin_num);
}

mantis::go::msdr::msdr() { this->set_gpio(nullptr); }

mantis::go::msdr::~msdr() { this->gpio_bank->close(); }

mantis::go::msdr::msdr(params::msdr_params _params) : sdr_params(std::move(_params)) {
    sdr_init_num++;
    this->set_gpio(nullptr);
}

mantis::go::msdr::msdr(const nlohmann::json& msdr_json) {
    const size_t curr_init = sdr_init_num++;
    this->sdr_params.is_virtual = true;
    this->stream_factory = std::make_shared<driver_impl::virtual_i::virtual_stream_factory>();

#define PARAM(field, def_val) this->sdr_params.field = get_field(msdr_json, #field, def_val);
    MSDR_CONFIG_PARAMS
    MSDR_SEARCH_PARAMS
#undef PARAM

    if (this->sdr_params.type.empty()) {
        this->sdr_params.type = "virtual";
    }

    size_t gpio_pin_num = 0;
    if (const auto it = msdr_json.find("GPIO_PIN_NUM"); it != msdr_json.end() && !it->is_null()) {
        if (!it->is_number_unsigned()) {
            throw mantis::runtime_error("Invalid value for msdr field GPIO_PIN_NUM: " + it->dump());
        }
        gpio_pin_num = it->get<size_t>();
    }
    this->set_gpio(make_virtual_gpio(gpio_pin_num));

    static const nlohmann::json no_channels = nlohmann::json::array();
    const auto get_channels = [&](const char* name) -> const nlohmann::json& {
        return msdr_json.contains(name) ? msdr_json.at(name) : no_channels;
    };

    for (const auto& channel_data : get_channels("TX_CHANNELS")) {
        this->tx_channels.emplace_back(driver_impl::virtual_i::virtual_mtx_channel_from_json(
            channel_data, this->sdr_params, this->tx_channels.size(), curr_init));
    }

    for (const auto& channel_data : get_channels("RX_CHANNELS")) {
        this->rx_channels.emplace_back(driver_impl::virtual_i::virtual_mrx_channel_from_json(
            channel_data, this->sdr_params, this->rx_channels.size(), curr_init));
    }

    this->update_channel_counts();
}

mantis::go::msdr::msdr(params::msdr_params _params, size_t _tx_channel_count, size_t _rx_channel_count)
    : msdr(std::move(_params), _tx_channel_count, _rx_channel_count, 0) {}

mantis::go::msdr::msdr(params::msdr_params _params, size_t _tx_channel_count, size_t _rx_channel_count,
                       size_t _gpio_pin_num)
    : sdr_params(std::move(_params)) {
    const size_t curr_init = sdr_init_num++;
    this->sdr_params.is_virtual = true;
    this->stream_factory = std::make_shared<driver_impl::virtual_i::virtual_stream_factory>();

    this->set_gpio(make_virtual_gpio(_gpio_pin_num));

    // channel creation depends on the total amount of channels
    this->sdr_params.tx_channel_count = static_cast<int>(_tx_channel_count);
    this->sdr_params.rx_channel_count = static_cast<int>(_rx_channel_count);

    for (size_t curr_chann = 0; curr_chann < _tx_channel_count; curr_chann++) {
        this->tx_channels.emplace_back(
            driver_impl::virtual_i::make_virtual_mtx_channel(this->sdr_params, curr_chann, curr_init));
    }

    for (size_t curr_chann = 0; curr_chann < _rx_channel_count; curr_chann++) {
        this->rx_channels.emplace_back(
            driver_impl::virtual_i::make_virtual_mrx_channel(this->sdr_params, curr_chann, curr_init));
    }

    this->update_channel_counts();
}

bool mantis::go::msdr::health_check() {
    const auto is_healthy = [](const auto& channel) { return channel->healthcheck(); };
    return std::all_of(this->tx_channels.begin(), this->tx_channels.end(), is_healthy) &&
           std::all_of(this->rx_channels.begin(), this->rx_channels.end(), is_healthy);
}

void mantis::go::msdr::invalidate() {
    this->valid = false;
    this->gpio_bank->invalidate();
    for (auto& tx_channel : this->tx_channels) {
        tx_channel->invalidate();
    }
    for (auto& rx_channel : this->rx_channels) {
        rx_channel->invalidate();
    }
}

bool mantis::go::msdr::is_valid() const { return this->valid; }

void mantis::go::msdr::update_channel_counts() {
    this->sdr_params.tx_channel_count = static_cast<int>(this->tx_channels.size());
    this->sdr_params.rx_channel_count = static_cast<int>(this->rx_channels.size());
    this->sdr_params.tx_channel_num = this->tx_channels.size();
    this->sdr_params.rx_channel_num = this->rx_channels.size();
}

mantis::params::msdr_params mantis::go::msdr::get_params() const { return this->sdr_params; }

std::vector<mantis::go::mtx_channel::sptr>& mantis::go::msdr::get_tx_channels() { return this->tx_channels; }

std::vector<mantis::go::mrx_channel::sptr>& mantis::go::msdr::get_rx_channels() { return this->rx_channels; }

mantis::sdr_usage mantis::go::msdr::get_usage() const {
    sdr_usage usage;
    for (const auto& channel : this->tx_channels) {
        usage.tx.emplace_back(channel->get_usage());
    }
    for (const auto& channel : this->rx_channels) {
        usage.rx.emplace_back(channel->get_usage());
    }
    usage.gpio = this->gpio_bank->get_taken();
    return usage;
}

void mantis::go::msdr::set_gpio(interfaces::i_gpio::uptr driver) {
    this->gpio_bank = std::make_shared<gpio::gpio_bank>(std::move(driver));
    this->sdr_params.gpio_pin_num = this->gpio_bank->get_pins().size();
    this->sdr_params.is_gpio_capable = this->sdr_params.gpio_pin_num > 0;
}

const std::shared_ptr<mantis::gpio::gpio_bank>& mantis::go::msdr::get_gpio_bank() const { return this->gpio_bank; }

void mantis::go::msdr::set_stream_factory(std::shared_ptr<interfaces::i_stream_factory> factory) {
    this->stream_factory = std::move(factory);
}

const std::shared_ptr<mantis::interfaces::i_stream_factory>& mantis::go::msdr::get_stream_factory() const {
    return this->stream_factory;
}

std::shared_ptr<std::mutex> mantis::go::msdr::get_stream_lock() const { return this->stream_lock; }
