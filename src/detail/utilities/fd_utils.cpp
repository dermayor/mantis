#include "mantis/detail/utilities/fd_utils.h"
#include <fcntl.h>
#include <sys/socket.h>

bool mantis::utils::set_cloexec(int fd) {
    const int flags = ::fcntl(fd, F_GETFD);
    return flags >= 0 && ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
}

bool mantis::utils::configure_socket(int fd) {
#ifdef SO_NOSIGPIPE
    const int enable = 1;
    // fails if the other side is already gone, in which case there is no one to send to anyway
    (void)::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enable, sizeof(enable));
#endif
    const int flags = ::fcntl(fd, F_GETFL);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 && set_cloexec(fd);
}
