#include "mantis/lib/classes/msdr/msdr_params.h"
#include <algorithm>
#include <charconv>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/prints.h>
#include <mantis/lib/driver_specific/interfaces/i_gpio.h>
#include <ostream>
#include <vector>

static constexpr int MAX_VIRTUAL_CHANNELS = 1024;

#define APPEND_PARAM_TO_ARGS_IF_NOT_NULL(param)                                                                        \
    if (!this->param.empty()) {                                                                                        \
        args += std::string(#param) + "=" + this->param + ",";                                                         \
    }

// set bool to false if unequal, but allow empty.
#define INVALIDATE_IF_UNEQUAL_ALLOW_NULL(flag, param)                                                                  \
    if (specific.param != generic.param && !specific.param.empty())                                                    \
        flag = false;

std::optional<bool> mantis::params::parse_use_dpdk(const std::string& value) {
    if (value.empty()) {
        return std::nullopt;
    }
    if (value == "1" || value == "true") {
        return true;
    }
    if (value == "0" || value == "false") {
        return false;
    }
    throw mantis::runtime_error("use_dpdk must be 0, 1, true or false, not " + value);
}

std::string mantis::params::msdr_params::get_find_args() const {
    std::string args;
// if param isn't empty, append it to args
#define PARAM(param, default_val) APPEND_PARAM_TO_ARGS_IF_NOT_NULL(param)
    MSDR_SEARCH_PARAMS
#undef PARAM
    return args;
}

std::string mantis::params::msdr_params::get_config_args() const {
    std::string args;
#define PARAM(param, default_val) APPEND_PARAM_TO_ARGS_IF_NOT_NULL(param)
    MSDR_CONFIG_PARAMS
#undef PARAM
    return args;
}

bool mantis::params::msdr_params::compare(const msdr_params& specific, const msdr_params& generic) {
    bool valid = true;
#define PARAM(param, default_val) INVALIDATE_IF_UNEQUAL_ALLOW_NULL(valid, param)
    MSDR_SEARCH_PARAMS
#undef PARAM
#define PARAM(param, default_val) INVALIDATE_IF_UNEQUAL_ALLOW_NULL(valid, param)
    MSDR_CONFIG_PARAMS
#undef PARAM

    if (config::ALLOW_VIRTUAL && !virtual_msdr_params::compare(specific, generic)) {
        valid = false;
    }

    return valid;
}

namespace {
    std::string trim(const std::string& str) {
        static constexpr const char* whitespace = " \t\r\n";
        const size_t start = str.find_first_not_of(whitespace);
        if (start == std::string::npos) {
            return "";
        }
        return str.substr(start, str.find_last_not_of(whitespace) - start + 1);
    }

    //! split by delimiter, ignoring empty tokens
    std::vector<std::string> split(const std::string& str, const std::string& delimiter) {
        std::vector<std::string> tokens;
        size_t start = 0;
        while (start <= str.size()) {
            const size_t end = std::min(str.find(delimiter, start), str.size());
            if (auto token = trim(str.substr(start, end - start)); !token.empty()) {
                tokens.emplace_back(std::move(token));
            }
            start = end + delimiter.size();
        }
        return tokens;
    }

    bool parse_int(const std::string& str, int min, int max, int& o_value) {
        int value{};
        const auto [ptr, err] = std::from_chars(str.data(), str.data() + str.size(), value);
        if (err != std::errc{} || ptr != str.data() + str.size() || value < min || value > max) {
            return false;
        }
        o_value = value;
        return true;
    }
} // namespace

mantis::errors::error_code mantis::params::msdr_params::from_str(const std::string& args,
                                                                 params::msdr_params& new_params,
                                                                 const std::string& delimiter) {
    if (delimiter.empty()) {
        utils::perror("Args delimiter can't be empty");
        return errors::error_code::INVALID_ARGUMENT;
    }

    msdr_params parsed = new_params; // only update new_params if everything is valid

    for (const auto& token : split(args, delimiter)) {
        const size_t idex = token.find('=');
        if (idex == std::string::npos) {
            utils::perror("Missing Value for arg: " + token);
            return errors::error_code::INVALID_ARGUMENT;
        }

        const std::string name = trim(token.substr(0, idex));
        const std::string val = trim(token.substr(idex + 1));

/// if the argument given is one of the msdr params, set it
#define PARAM(param, default_val)                                                                                      \
    if (#param == name) {                                                                                              \
        parsed.param = val;                                                                                            \
        continue;                                                                                                      \
    }
        MSDR_SEARCH_PARAMS
        MSDR_CONFIG_PARAMS
#undef PARAM

        bool valid = true;
        if (name == "use_dpdk") {
            valid = val == "0" || val == "1" || val == "true" || val == "false";
            parsed.use_dpdk = val;
        } else if (name == "filename") {
            parsed.filename = val;
        } else if (name == "host") {
            parsed.socket_params.host = val;
        } else if (name == "port") {
            valid = parse_int(val, 1, 65535, parsed.socket_params.port);
        } else if (name == "socket_type") {
            valid = parse_int(val, SOCK_STREAM, SOCK_DGRAM, parsed.socket_params.type);
        } else if (name == "tx_channel_count") {
            valid = parse_int(val, 0, MAX_VIRTUAL_CHANNELS, parsed.tx_channel_count);
        } else if (name == "rx_channel_count") {
            valid = parse_int(val, 0, MAX_VIRTUAL_CHANNELS, parsed.rx_channel_count);
        } else if (name == "gpio_pin_num") {
            int pin_num = 0;
            valid = parse_int(val, 0, interfaces::i_gpio::MAX_PINS, pin_num);
            parsed.gpio_pin_num = pin_num;
        } else {
            utils::pwarn("Ignoring unknown arg: " + name);
        }

        if (!valid) {
            utils::perror("Invalid value for arg " + name + ": " + val);
            return errors::error_code::INVALID_ARGUMENT;
        }
    }

    new_params = parsed;
    return errors::error_code::SUCCESS;
}

#ifdef M_UHD

mantis::params::msdr_params mantis::params::msdr_params::from_uhd_device_addr(uhd::device_addr_t address,
                                                                              const msdr_params& original) {
    msdr_params updated{};

#define PARAM(param, default_val) updated.param = address.get(#param, "");
    MSDR_SEARCH_PARAMS
#undef PARAM

#define PARAM(param, default_val) updated.param = original.param;
    MSDR_CONFIG_PARAMS
#undef PARAM
    updated.use_dpdk = original.use_dpdk;

    return updated;
}

#endif

namespace mantis::params {
    std::ostream& operator<<(std::ostream& stream, const mantis::params::msdr_params& params) {
        stream << "Device Info: \n";
#define PARAM(param, default_val) stream << "\t" << #param << ": " << params.param << "\n";
        MSDR_SEARCH_PARAMS
#undef PARAM

#define PARAM(param, default_val) stream << "\t" << #param << ": " << params.param << "\n";
        MSDR_CONFIG_PARAMS
#undef PARAM
        stream << "\tuses_dpdk: " << (params.uses_dpdk ? "yes" : "no") << "\n";
        return stream;
    }
} // namespace mantis::params
