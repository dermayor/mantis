//
// Created by bar on 3/29/26.
//

#pragma once

#include <mantis/lib/classes/msdr/msdr_params.h>

namespace mantis::utils {
/**
 * @brief Generates a unique identifier for an SDR (Software Defined Radio) channel
 * @param sdr_params Reference to the SDR parameters containing type and serial information
 * @param channel_num channel_num The channel number to include in the identifier
 * @return A string identifier in the format: "type-serial-channel_num"
 * @note The identifier follows the pattern: <sdr_type>-<sdr_serial>-<channel_number>
 */
std::string get_sdr_identifier(const mantis::params::msdr_params& sdr_params, size_t channel_num);

/**
 * @param params Mantis params of the SDR
 * @param channel_num The number of the channel of the SDR
 * @return Full parameter string of the SDR
 */
std::string get_full_sdr_identifier(const mantis::params::msdr_params& params,
                                    std::optional<size_t> channel_num = std::nullopt);
}  // namespace mantis::utils