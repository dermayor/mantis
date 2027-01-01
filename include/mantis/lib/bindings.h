#pragma once

#include <mantis/config.h>
#include <mantis/lib/classes/mpipe/mpipe.h>
#include <mantis/lib/classes/msdr/dpdk_status.h>
#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <mantis/lib/errors/error_codes.h>
#include <utility>
#include <vector>

namespace mantis {

    /**
     * @brief connect and initialize a requested number of SDRs.
     * @param num number of SDRs to connect and initialize, 0 to init all. Alternatively call init_all
     * @param msdr_params parameters to use for finding and initializing the
     * SDRs
     * @note the function will initialize the first SDRs matching the given
     * msdr_params. Users should be as specific as possible if a specific SDR is
     * desired.
     * @return error_code::SUCCESS if the operation succeeded
     * @return error_code::INVALID_ARGUMENT if num is negative
     * @return error_code::INSUFFICIENT_SDRS_FOUND / NO_SDRS_FOUND if there aren't enough available SDRs
     * @return error_code::INVALID_MCR if the master clock rate isn't supported by the SDR
     * @return error_code::SDR_INIT_FAILURE if the SDR was found but could not be initialized
     * @return error_code::DPDK_UNAVAILABLE if the SDR should use DPDK but it isn't usable, see get_dpdk_status
     */
    mantis::errors::error_code MANTIS_API init(int num, params::msdr_params msdr_params);

    /**
     * @brief init and initialize all supported SDRs connected to the system.
     * @param msdr_params parameters to use for finding and initializing the
     * SDRs.
     * @note never creates virtual SDRs, as there is no telling how many. Use init for those
     * @return error_code::SUCCESS if the operation was successful
     * @return error_code::NO_SDRS_FOUND if there are none, and none were connected before
     */
    mantis::errors::error_code MANTIS_API init_all(params::msdr_params msdr_params);

    /**
     * @brief get a mtx_channel matching the given msdr_params and channel_num.
     * @param msdr_params parameters used to init the relevant SDR
     * @param channel_num the desired tx channel number of the relevant SDR
     * @note the function will attempt to get a tx channel from the FIRST SDR
     * matching the given parameters. It is recommended users pass as many
     * details as possible in the msdr_params
     * @return error_code::SUCCESS and a mtx_channel::sptr if the operation was
     * successful
     * @return error_code::NO_SDRS_CONNECTED and a nullptr if no SDRs are
     * connected
     * @return error_code::INVALID_SDR and a nullptr if the requested SDR was
     * found but invalidated for some reason (disconnected, failed healthcheck,
     * etc...)
     * @return error_code::NO_MATCHING_SDR and a nullptr if no matching SDR was
     * found
     * @return error_code::NO_TX_CHANNELS and a nullptr if the matching SDR has
     * no tx channels available
     * @return error_code::INSUFFICIENT_TX_CHANNELS and a nullptr if the
     * matching SDR has insufficient tx channels available (total channels <
     * channel_num + 1)
     * @return error_code::CHANNEL_IN_USE and a nullptr if the channel is already taken
     * @return error_code::SHARED_LO_IN_USE and a nullptr if a channel sharing its LO is in use, i.e. the other channel
     * of a b210. These can only be used together, see open_pipe
     * @return error_code::UNSUPPORTED_CHANNEL_LAYOUT / STREAM_FAILURE and a nullptr if the SDR can't stream it
     */
    std::pair<errors::error_code, go::mtx_channel::sptr>
        MANTIS_API get_tx_channel(const params::msdr_params& msdr_params, size_t channel_num);

    /**
     * @brief get a mrx_channel matching the given msdr_params and channel_num.
     * @param msdr_params parameters used to init the relevant SDR
     * @param channel_num the desired rx channel number of the relevant SDR
     * @note the function will attempt to get a rx channel from the FIRST SDR
     * matching the given parameters. It is recommended users pass as many
     * details as possible in the msdr_params
     * @return error_code::SUCCESS and a mrx_channel::sptr if the operation was successful
     * @return error_code::NO_SDRS_CONNECTED and a nullptr if no SDRs are
     * connected
     * @return error_code::INVALID_SDR and a nullptr if the requested SDR was
     * found but invalidated for some reason (disconnected, failed healthcheck,
     * etc...)
     * @return error_code::NO_MATCHING_SDR and a nullptr if no matching SDR was found
     * @return error_code::INSUFFICIENT_RX_CHANNELS and a nullptr if the
     * requested channel number is greater than the number of rx channels
     * available on the SDR
     * @return error_code::NO_RX_CHANNELS and a nullptr if the matching SDR has
     * no rx channels available
     * @return error_code::INSUFFICIENT_RX_CHANNELS and a nullptr if the
     * matching SDR has insufficient rx channels available (total rx channels <
     * channel_num + 1)
     * @return error_code::CHANNEL_IN_USE and a nullptr if the channel is already taken
     * @return error_code::SHARED_LO_IN_USE and a nullptr if a channel sharing its LO is in use, i.e. the other channel
     * of a b210. These can only be used together, see open_pipe
     * @return error_code::UNSUPPORTED_CHANNEL_LAYOUT / STREAM_FAILURE and a nullptr if the SDR can't stream it
     */
    std::pair<errors::error_code, go::mrx_channel::sptr>
        MANTIS_API get_rx_channel(const params::msdr_params& msdr_params, size_t channel_num);

    /**
     * @brief open a pipe: a group of tx and rx channels of the same SDR which are streamed together. See go::mpipe
     * @param init_params number of tx/rx channels required, and params of the SDR to take them from
     * @return SUCCESS and a valid mpipe, or an error code (see go::mpipe::open_pipe) and a nullptr
     */
    std::pair<errors::error_code, go::mpipe::sptr> MANTIS_API open_pipe(const params::pipe_init_params& init_params);

    /**
     * @brief find out what every channel of an SDR is used for. Channels which aren't used by anyone but have to be on
     * are marked as DEAD
     * @param msdr_params params of the SDR, the first match is used
     * @return SUCCESS and the usage, or NO_SDRS_CONNECTED / NO_MATCHING_SDR / INVALID_SDR
     */
    std::pair<errors::error_code, sdr_usage> MANTIS_API get_channel_usage(const params::msdr_params& msdr_params);

    /**
     * @brief stop managing all SDRs matching the params, closing their devices so that they can be found again
     * @return SUCCESS if anything was released
     * @return NO_SDRS_CONNECTED / NO_MATCHING_SDR if there is nothing to release
     * @return CHANNEL_IN_USE if a matching SDR has a channel which is still held by someone. Nothing is released
     */
    errors::error_code MANTIS_API release(const params::msdr_params& msdr_params);

    /**
     * @brief return vector of params of devices connected to the machine NOT managed by mantis
     * @param params parameters to search by
     */
    std::vector<params::msdr_params> MANTIS_API find(params::msdr_params params);

    /**
     * @brief return vector of params of devices being managed by mantis
     */
    std::vector<params::msdr_params> MANTIS_API get_connected();

    /**
     * @brief find out whether DPDK is enabled and can be used, and what is missing if not. Doesn't start DPDK
     */
    dpdk_status MANTIS_API get_dpdk_status();

} // namespace mantis
