//
// Created by Jon Kler on 5/6/25.
//

#pragma once

#include <cstddef>
#include <mantis/config.h>
#include <mantis/lib/classes/time_tag.h>
#include <mantis/lib/errors/mrx_metadata_errors.h>

#ifdef __uhd

#    include <uhd/usrp/multi_usrp.hpp>

#endif

namespace mantis::go {
/**
 * @brief Enum that indicates desired receiving mode.
 */
enum class receive_mode {
    CONTINUOUS, /**< Streams data continuously until stopped, giving the user however many samples
            it could receive during the given timeout. */
    NUM_SAMPS_DONE, /**< Streams a fixed number of samples, then stops. */
    NUM_SAMPS_MORE, /**< Streams a fixed number of samples, then waits for another stream command.
                     */
    STOP_CONTINUOUS /**< Stops streaming data continuously. */
};

/**
 * @brief Metadata for mrx_channels. Contains several fields for rx control.
 * In uhd for example recv() function gets a uhd::rx_metadata_t to fill metadata of the first packet
 * of the burst. This struct is the generic mantis equivalent for this (plus some additional data
 * regarding rx modes).
 */
struct MANTIS_API mrx_metadata {
    size_t eov_positions_size = 0;
    size_t eov_positions_count{0};
    size_t fragment_offset{0};

    /**
     * @brief unix time in microseconds to recv samples at.\n
     * It is recommended you set the timespec relative to the channel's current
     * time. After calling receive it will be overwritten with the samples actual rx time
     * @note Users should use set_time_spec() to set this value and not modify
     * it directly.
     */
    time_tag time_spec{0};
    double timeout{0.1};

    size_t* eov_positions = nullptr;

    bool start_of_burst{false};
    bool end_of_burst{false};

    /**
     * @brief Indicates if the time spec is set.
     * This is used to determine if the time spec should be sent with the
     * samples.
     * @note Users should use set_time_spec() to set this value and not modify
     * it directly.
     */
    bool has_time_spec{false};
    bool more_fragments = false;
    bool out_of_sequence{false};
    bool one_packet{false};

    /**
     * @brief Helper to set time spec and has time spec
     * @param _time_spec: time tag to begin rx. After the receive call, the timespec will contain
     * the actual time samples were received.\n It is recommended you set the timespec relative to
     * the channel's current time
     */
    void set_time_spec(time_tag _time_spec);

    /**
     * Error returned. NO_ERROR (0) on success
     */
    metadata_errors::mrx_metadata_error_codes code;
    receive_mode rx_mode{go::receive_mode::NUM_SAMPS_DONE};
    bool first_continuous_request{true};
    /**< In case of a continuous receive request, a stream command needs to be issued only the first
     * time the receive() function is called. */
    bool& should_tag;
    /**< Boolean value that indicates if received samples chunk should be tagged with a time tag.
     * (If error in md) */
    size_t samples_received{0};
    /**< receive() operation performs a single receive. the metadata structure is the actual number of samples that was received in each receive oepration*/

#ifdef __uhd

    [[nodiscard]] uhd::rx_metadata_t to_uhd_md_rx() const;

    static void from_uhd_md_rx(mantis::go::mrx_metadata& params, uhd::rx_metadata_t md);
#endif
};
}  // namespace mantis::go
