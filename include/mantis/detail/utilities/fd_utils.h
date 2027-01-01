#pragma once

#include <mantis/config.h>

/**
 * @file
 * @brief linux can create file descriptors with flags already set (SOCK_CLOEXEC, accept4, pipe2, ...), macOS can't.
 * These do the same in two steps, which works everywhere.
 */
namespace mantis::utils {
    /**
     * @brief make sure that fd isn't inherited by processes that we start
     * @return false on failure, see errno
     */
    bool MANTIS_API set_cloexec(int fd);

    /**
     * @brief make a new socket non blocking, close it on exec, and never raise SIGPIPE because of it where that is a
     * property of the socket (macOS). Elsewhere MSG_NOSIGNAL has to be passed to every send
     * @return false on failure, see errno
     */
    bool MANTIS_API configure_socket(int fd);
} // namespace mantis::utils
