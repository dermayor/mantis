//
// Created by Jon Kler on 4/7/25.
//

#include "mantis/lib/classes/msdr/msdr_params.h"

#include <mantis/lib/utilities/prints.h>

#define APPEND_PARAM_TO_ARGS_IF_NOT_NULL(param)                \
    if (!this->param.empty()) {                                \
        args += std::string(#param) + "=" + this->param + ","; \
    }

// set bool to false if unequal, but allow empty.
#define INVALIDATE_IF_UNEQUAL_ALLOW_NULL(flag, param)                 \
    if (specific.param != generic.param && !specific.param.empty()) { \
        (flag) = false;                                               \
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

/// this map stores all possible arguments that we can have, and that way we can tell if we can
/// change that param
const std::unordered_map<std::string, std::string> possible_args = {
#define PARAM(param, default_val) {#param, default_val},
    MSDR_SEARCH_PARAMS MSDR_CONFIG_PARAMS
#undef PARAM
};

mantis::errors::error_code mantis::params::msdr_params::from_str(std::string_view args,
                                                                 params::msdr_params& new_params,
                                                                 std::string_view delimiter) {
    std::vector<std::string> tokens;
    auto i_start = args.begin();  // NOLINT(readability-qualified-auto)
    size_t next_idex = 0;
    while (i_start != args.end()) {
        const std::string curr_sub_str{i_start, args.end()};
        next_idex = curr_sub_str.find(delimiter);
        if (next_idex == std::string::npos) {
            tokens.emplace_back(curr_sub_str);
            break;
        }

        tokens.emplace_back(i_start, i_start + next_idex);
        i_start += next_idex + 1;  // slip to start of next token
    }

    /// split to key '=' val
    for (const auto& str : tokens) {
        static constexpr const char* param_delimiter = "=";
        const size_t idex = str.find(param_delimiter);
        if (idex == std::string::npos) {
            utils::perror("Missing Value for arg: " + str);
            return errors::error_code::INVALID_ARGUMENT;
        }

        const std::string name = str.substr(0, idex);
        const std::string val = str.substr(idex + 1, str.size());

/// if the argument given is one of the msdr params, set it
#define PARAM(param, default_val) \
    if (#param == name) {         \
        new_params.param = val;   \
        continue;                 \
    }
        MSDR_SEARCH_PARAMS
        MSDR_CONFIG_PARAMS
#undef PARAM
    }
    return errors::error_code::SUCCESS;
}

void mantis::params::from_json(const nlohmann::json& j, msdr_params& params)
{
    if (!j.is_string())
    {
        throw std::runtime_error{"Invalid value for msdr params in initialization from json"};
    }
    auto sdr_string = j.get<std::string>();
    auto error_code = msdr_params::from_str(sdr_string, params);
    if (!errors::succeeded(error_code))
    {
        utils::perror(
            std::format("failed initialization of msdr_params from json: {}",
                        std::to_string(std::to_underlying(error_code))));
    }
}

#ifdef __uhd

mantis::params::msdr_params
mantis::params::msdr_params::from_uhd_device_addr(uhd::device_addr_t address,
                                                  const msdr_params& original) {
    msdr_params updated = original;

    // Only update basic UHD parameters, preserve DPDK and other custom params
    if (address.has_key("type")) {
        updated.type = address["type"];
    }
    if (address.has_key("serial")) {
        updated.serial = address["serial"];
    }
    if (address.has_key("name")) {
        updated.name = address["name"];
    }
    if (address.has_key("product")) {
        updated.product = address["product"];
    }
    if (address.has_key("addr")) {
        updated.addr = address["addr"];
    }
    if (address.has_key("fpga")) {
        updated.fpga = address["fpga"];
    }

    // Preserve all DPDK and custom parameters from original
    // (transport, use_dpdk, dpdk_corelist, dpdk_pci_whitelist, dpdk_file_prefix, channels)

    return updated;
}

#endif

namespace mantis::params {
std::ostream& operator<<(std::ostream& stream, const mantis::params::msdr_params& params) {
    std::cout << "Device Info: \n";
#define PARAM(param, default_val) stream << "\t" << #param << ": " << params.param << "\n";
    MSDR_SEARCH_PARAMS
#undef PARAM

#define PARAM(param, default_val) stream << "\t" << #param << ": " << params.param << "\n";
    MSDR_CONFIG_PARAMS
#undef PARAM
    return stream;
}
}  // namespace mantis::params