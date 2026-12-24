#pragma once

#include <mantis/config.h>
#include <string>
#include <sys/socket.h>

namespace mantis::params {
    /**
     * @brief struct to hold params relevant for socket
     * @note UNSET fields are resolved from the mantis config when the channel is created, and not when this struct is
     * constructed (the config file might not have been loaded by then)
     */
    struct MANTIS_API msocket_params {
        //! marks a field as "use the config value"
        static constexpr int UNSET = 0;

        //! hostname i.e 0.0.0.0
        std::string host;
        //! ipv4/v6\n @note only ipv4 is supported atm
        int domain = AF_INET; // default to IPv4
        //! tcp(SOCK_STREAM)/ udp(SOCK_DGRAM). defaults to config::SOCKET_TYPE
        int type = UNSET;
        //! protocol
        int protocol = 0; // auto determine
        //! port. defaults to config::DEFAULT_VIRTUAL_PORT, incremented after every use
        int port = UNSET;
        //! socket flags, passed on to send/recv
        int flags = 0;

        /**
         * @brief compare params in a similar fashion to msdr_params and virtual_msdr_params.
         * Will find a match for specific. General may contain more but not less info
         */
        static bool compare(const msocket_params& specific, const msocket_params& general);
    };
} // namespace mantis::params
