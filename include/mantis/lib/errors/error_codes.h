//
// Created by Jon Kler on 3/23/25.
//

#ifndef MANTIS_ERROR_CODES_H
#define MANTIS_ERROR_CODES_H

#include <mantis/config.h>
#include <map>
#include <string>
#include <unordered_map>

namespace mantis {
    /**
     * @brief class containing common mantis error functionality --  codes, errno, success checks
     */
    class MANTIS_API errors {
      public:
        //! general mantis error codes
        enum class error_code {
            //! general success
            SUCCESS,
            //! no sdrs connected to system
            NO_SDRS_CONNECTED,
            //! no sdrs found matching params
            NO_SDRS_FOUND,
            //! couldn't init matching sdr num
            INSUFFICIENT_SDRS_FOUND,
            //! couldn't init matching sdr
            NO_MATCHING_SDR,
            //! invalid sdr
            INVALID_SDR,
            //! invalid master clock rate
            INVALID_MCR,
            //! invalid argument
            INVALID_ARGUMENT,
            //! no tx channels detected in msdr
            NO_TX_CHANNELS,
            //! no rx channels detected in msdr
            NO_RX_CHANNELS,
            //! insufficient tx channels detected in msdr.
            INSUFFICIENT_TX_CHANNELS,
            //! insufficient rx channels detected in msdr.
            INSUFFICIENT_RX_CHANNELS,
            //! power ref unavailable (no cal data, not available, etc...)
            POWER_REF_UNAVAILABLE,
            //! failed to connect to socket
            SOCKET_CONECTION_FAILURE,
            //! failed to send data over socket
            TOTAL_SOCKET_SEND_FAILURE,
            //! failed to recv data over socket
            TOTAL_SOCKET_RECV_FAILURE,
            //! failed to send data over socket
            PARTIAL_SOCKET_SEND_FAILURE,
            //! failed to recv some data over socket
            PARTIAL_SOCKET_RECV_FAILURE,
            //! failed to accept client
            FAILED_TO_ACCEPT_CLIENT,
            //! failed to get socket fd
            FAILED_TO_GET_SOCKET_FD,
            //! failed to bind socket
            FAILED_TO_BIND,
            //! failed to listen on socket
            FAILED_TO_LISTEN,
            //! Channel already issued and not returned
            CHANNEL_IN_USE,
            //! operation timed out
            TIMEOUT,
            //! could not init relevant time_sync
            INVALID_TIME_SOURCE,
            //! an SDR was found/requested but could not be initialized (driver error, could not bind socket, etc...)
            SDR_INIT_FAILURE,
            //! not enough free channels to open the requested pipe
            INSUFFICIENT_FREE_CHANNELS,
            //! a channel which shares its LO with the requested one is in use. They can only be used together, in a
            //! pipe
            SHARED_LO_IN_USE,
            //! the SDR can't stream the requested channels along with those that are already in use
            UNSUPPORTED_CHANNEL_LAYOUT,
            //! the driver failed to create a stream
            STREAM_FAILURE,
            //! continuous receive was already started
            ALREADY_STREAMING,
            //! DPDK was requested but can't be used, see get_dpdk_status()
            DPDK_UNAVAILABLE,
            //! the SDR has no GPIO pins
            GPIO_UNAVAILABLE,
            //! the SDR (or the group) has no GPIO pin with this number
            INVALID_GPIO,
            //! someone else has the GPIO pin
            GPIO_IN_USE,
            //! the GPIO pin is an input, so its level can't be changed
            GPIO_NOT_OUTPUT,
            //! the driver failed to use a GPIO pin
            GPIO_FAILURE,
            //! the channel or pipe that this belongs to was closed
            CHANNEL_CLOSED,
        };

        //! get detailed error string for mantis error code
        [[maybe_unused]] static std::string mantis_errno(error_code code);

        //! returns true as long as SUCCEEDED or template arguments (other error codes)
        template <error_code... AdditionalAllowedCodes> [[maybe_unused]] static bool succeeded(error_code result) {
            return result == error_code::SUCCESS || ((result == AdditionalAllowedCodes) || ...);
        }

        //! returns true as long error code is NOT one of the template arguments
        template <error_code... NotAllowedCodes>
        [[maybe_unused]] static bool succeeded_as_long_as_not(error_code result) {
            return ((result != NotAllowedCodes) && ...);
        }

      private:
        static const std::unordered_map<mantis::errors::error_code, const std::string>& get_error_map();
    };
} // namespace mantis

#endif // MANTIS_ERROR_CODES_H
