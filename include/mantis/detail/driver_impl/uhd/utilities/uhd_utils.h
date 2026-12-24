//
// Created by Jon Kler on 4/15/25.
//

#pragma once

#include <limits>
#include <mantis/lib/classes/msdr/msdr.h>
#include <optional>
#include <uhd/usrp/multi_usrp.hpp>
#include <vector>

namespace mantis::driver_impl::uhd_i {
    /**
     * @brief healthcheck. Checks sdr time, which requires communication with device
     * @return true if healthy, false if not
     */
    bool healthcheck(uhd::usrp::multi_usrp::sptr sdr_ptr);

    /**
     * @brief uhd streamers write/read samples of the CPU_SAMPLE_FORMAT they were created with, regardless of the buffer
     * type, so a mismatch means going out of bounds of said buffer
     * @param sample_size size of the samples given by the user
     * @param expected size of the samples of the streamer
     * @throw mantis::runtime_error on mismatch
     */
    void validate_sample_size(size_t sample_size, size_t expected);

    //! all discrete rates, and the edges of every continuous range
    [[nodiscard]] std::vector<double> get_rates(const uhd::meta_range_t& ranges);

    /**
     * @brief parse master clock rate from params
     * @param default_rate rate to use if params have none
     * @return nullopt if it isn't a number
     */
    [[nodiscard]] std::optional<double> parse_mcr(const params::msdr_params& params, double default_rate);

    /**
     * @brief create an msdr with all channels of an open device. Their streams are only created once they are taken, as
     * that is when we find out which ones have to be streamed together
     * @param max_channels use at most this many channels in each direction
     */
    [[nodiscard]] go::msdr::sptr make_msdr(const uhd::usrp::multi_usrp::sptr& sdr_ptr,
                                           const uhd::device_addr_t& address, const params::msdr_params& params,
                                           size_t max_channels = std::numeric_limits<size_t>::max());

    /**
     * @brief inits sdr and return relevant multi_usrp object
     * @param address uhd device addr
     * @param params msdr_params to config by
     */
    [[nodiscard]] uhd::usrp::multi_usrp::sptr init(uhd::device_addr_t address, params::msdr_params& params);
} // namespace mantis::driver_impl::uhd_i