//
// Created by bar on 3/29/26.
//

#include "mantis/lib/utilities/identifier.h"

std::string mantis::utils::get_sdr_identifier(const mantis::params::msdr_params& sdr_params,
                                                     size_t channel_num) {
    std::string identifier = sdr_params.type + "-" + sdr_params.serial + "-";
    identifier += std::to_string(channel_num);
    return identifier;
}

std::string mantis::utils::get_full_sdr_identifier(const mantis::params::msdr_params& params,
                                                          std::optional<size_t> channel_num) {
    std::stringstream sstream;

    sstream << params.get_find_args();
    sstream << params.get_config_args();

    if (channel_num.has_value()) {
        sstream << ";" << channel_num.value();
    }

    return sstream.str();
}