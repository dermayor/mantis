#include "mantis/detail/driver_impl/virtual/socket/net_utils/msocket.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/detail/utilities/fd_utils.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <thread>
#include <unistd.h>

namespace {
    constexpr int MAX_CONNECTIONS_IN_QUEUE = 1;
    //! must be a multiple of every sample size (8 and 16), so that a sample is never split between datagrams
#ifdef __APPLE__
    constexpr size_t MAX_UDP_SIZE = 9216; // the default limit of macOS (net.inet.udp.maxdgram)
#else
    constexpr size_t MAX_UDP_SIZE = 64000;
#endif
    //! largest datagram anyone could possibly send us
    constexpr size_t MAX_UDP_DATAGRAM = 65536;
    constexpr std::chrono::milliseconds CONNECT_RETRY_INTERVAL{20};
    constexpr std::chrono::milliseconds NO_BUFFERS_RETRY_INTERVAL{1};
    constexpr double MAX_TIMEOUT_S = 3600.0 * 24 * 365;

#ifdef MSG_NOSIGNAL
    constexpr int SEND_FLAGS = MSG_NOSIGNAL;
#else
    constexpr int SEND_FLAGS = 0; // macOS, configure_socket takes care of it
#endif

    using clock = std::chrono::steady_clock;
    using mantis::errors;

    clock::time_point get_deadline(double timeout) {
        const double clamped = std::isnan(timeout) ? 0.0 : std::clamp(timeout, 0.0, MAX_TIMEOUT_S);
        return clock::now() + std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(clamped));
    }

    //! wait for events on fd. returns false if the deadline passed. always polls at least once.
    bool wait_for(int fd, short events, clock::time_point deadline) {
        while (true) {
            const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - clock::now()).count();
            pollfd pfd{.fd = fd, .events = events, .revents = 0};
            const int result = ::poll(&pfd, 1, static_cast<int>(std::clamp<long>(left, 0, 1000)));
            if (result > 0) {
                return true; // errors/hangups are reported by the following send/recv
            }
            if (result < 0 && errno != EINTR) {
                return false;
            }
            if (clock::now() >= deadline) {
                return false;
            }
        }
    }

    bool would_block(int err) { return err == EAGAIN || err == EWOULDBLOCK || err == EINTR; }

    std::string errno_str() { return std::strerror(errno); }
} // namespace

mantis::net::msocket::msocket(params::msocket_params _sock_params) : sock_params(std::move(_sock_params)) {
    if (this->sock_params.type == params::msocket_params::UNSET) {
        this->sock_params.type = config::SOCKET_TYPE;
    }
    if (this->sock_params.domain != AF_INET) {
        throw mantis::runtime_error("Only ipv4 sockets are supported");
    }
    if (this->sock_params.type != SOCK_STREAM && this->sock_params.type != SOCK_DGRAM) {
        throw mantis::runtime_error("Unsupported socket type: " + std::to_string(this->sock_params.type));
    }
    if (this->sock_params.port <= 0 || this->sock_params.port > 65535) {
        throw mantis::runtime_error("Invalid port: " + std::to_string(this->sock_params.port));
    }
}

mantis::net::msocket::~msocket() { this->disconnect(); }

void mantis::net::msocket::disconnect() {
    if (this->client_fd >= 0) {
        ::close(this->client_fd);
        this->client_fd = -1;
    }
    if (this->sockfd >= 0) {
        ::close(this->sockfd);
        this->sockfd = -1;
    }
    this->connected = false;
    this->pending.clear(); // part of a sample is useless without its other half
    this->datagram_pos = this->datagram_end = 0;
}

sockaddr_in mantis::net::msocket::get_address() const {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(this->sock_params.port));

    if (inet_pton(AF_INET, this->sock_params.host.c_str(), &address.sin_addr) <= 0) {
        throw mantis::runtime_error("Failed to convert host: " + this->sock_params.host);
    }
    return address;
}

mantis::errors::error_code mantis::net::msocket::open_socket() {
    this->disconnect();
    this->sockfd = ::socket(this->sock_params.domain, this->sock_params.type, this->sock_params.protocol);
    if (this->sockfd < 0 || !utils::configure_socket(this->sockfd)) {
        utils::perror("Failed to create socket: " + errno_str());
        this->disconnect();
        return errors::error_code::FAILED_TO_GET_SOCKET_FD;
    }
    if (this->is_stream()) {
        // otherwise small blocks are held back until the other side confirmed the previous ones (nagle's algorithm).
        // It only affects latency, so carry on if it fails
        const int enable = 1;
        (void)::setsockopt(this->sockfd, IPPROTO_TCP, TCP_NODELAY, &enable, sizeof(enable));
    }
    return errors::error_code::SUCCESS;
}

mantis::errors::error_code mantis::net::msocket::connect(double timeout) {
    if (this->connected) {
        return errors::error_code::SUCCESS;
    }

    const auto deadline = get_deadline(timeout);
    const auto address = this->get_address();

    while (true) {
        // a socket which failed to connect is in an unspecified state, so start from scratch every time
        if (!errors::succeeded(this->open_socket())) {
            return errors::error_code::SOCKET_CONECTION_FAILURE;
        }

        int result = ::connect(this->sockfd, reinterpret_cast<const ::sockaddr*>(&address), sizeof(address));
        if (result < 0 && (errno == EINPROGRESS || errno == EINTR) && wait_for(this->sockfd, POLLOUT, deadline)) {
            int socket_error = 0;
            socklen_t len = sizeof(socket_error);
            ::getsockopt(this->sockfd, SOL_SOCKET, SO_ERROR, &socket_error, &len);
            result = (socket_error == 0) ? 0 : -1;
        }

        if (result == 0) {
            this->connected = true;
            return errors::error_code::SUCCESS;
        }

        this->disconnect();
        if (clock::now() + CONNECT_RETRY_INTERVAL >= deadline) {
            return errors::error_code::SOCKET_CONECTION_FAILURE;
        }
        std::this_thread::sleep_for(CONNECT_RETRY_INTERVAL);
    }
}

bool mantis::net::msocket::send_all(const char* data, size_t size, size_t& sent, clock::time_point deadline) {
    sent = 0;
    bool retried_refused = false;
    while (sent < size) {
        const size_t to_send = this->is_stream() ? size - sent : std::min(size - sent, MAX_UDP_SIZE);

        // NOSIGNAL, otherwise the whole process is killed when the other side disconnects
        const ssize_t result = ::send(this->sockfd, data + sent, to_send, this->sock_params.flags | SEND_FLAGS);
        if (result > 0) {
            sent += result;
            continue;
        }

        if (result < 0 && would_block(errno)) {
            if (!wait_for(this->sockfd, POLLOUT, deadline)) {
                return false;
            }
            continue;
        }

        // macOS doesn't block when a udp buffer is full, and poll doesn't wait for it either
        if (result < 0 && errno == ENOBUFS && clock::now() < deadline) {
            std::this_thread::sleep_for(NO_BUFFERS_RETRY_INTERVAL);
            continue;
        }

        // on udp this refers to a PREVIOUS datagram which had no receiver. reading it clears it.
        if (result < 0 && errno == ECONNREFUSED && !this->is_stream() && !retried_refused) {
            retried_refused = true;
            continue;
        }

        utils::pwarn("Socket send failed: " + errno_str());
        this->disconnect();
        return false;
    }
    return true;
}

mantis::net::msocket::io_result mantis::net::msocket::send(const char* data, size_t size, size_t granularity,
                                                           double timeout) {
    if (size == 0) {
        return {errors::error_code::SUCCESS, 0};
    }

    const auto deadline = get_deadline(timeout);
    if (!errors::succeeded(this->connect(timeout))) {
        return {errors::error_code::SOCKET_CONECTION_FAILURE, 0};
    }

    // finish up the sample that was cut by the last call
    if (!this->pending.empty()) {
        size_t sent = 0;
        const bool done = this->send_all(this->pending.data(), this->pending.size(), sent, deadline);
        if (this->connected) {
            this->pending.erase(this->pending.begin(), this->pending.begin() + static_cast<ssize_t>(sent));
        }
        if (!done) {
            return {errors::error_code::TOTAL_SOCKET_SEND_FAILURE, 0};
        }
    }

    size_t sent = 0;
    if (this->send_all(data, size, sent, deadline)) {
        return {errors::error_code::SUCCESS, size};
    }

    if (!this->connected) { // whoever is next doesn't need the rest of the cut sample
        sent -= sent % granularity;
    } else if (const size_t cut = sent % granularity; cut != 0) {
        const size_t rest = std::min(granularity - cut, size - sent);
        this->pending.assign(data + sent, data + sent + rest);
        sent += rest;
    }

    return {sent == 0 ? errors::error_code::TOTAL_SOCKET_SEND_FAILURE : errors::error_code::PARTIAL_SOCKET_SEND_FAILURE,
            sent};
}

mantis::errors::error_code mantis::net::msocket::bind() {
    const auto address = this->get_address();

    if (const auto err = this->open_socket(); !errors::succeeded(err)) {
        return err;
    }

    if (this->is_stream()) { // allow rebinding right after a restart
        const int enable = 1;
        ::setsockopt(this->sockfd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
    }

    if (::bind(this->sockfd, reinterpret_cast<const ::sockaddr*>(&address), sizeof(address)) < 0) {
        utils::perror("Failed to bind " + this->sock_params.host + ":" + std::to_string(this->sock_params.port) +
                      " - " + errno_str());
        this->disconnect();
        return errors::error_code::FAILED_TO_BIND;
    }

    if (this->is_stream()) {
        if (::listen(this->sockfd, MAX_CONNECTIONS_IN_QUEUE) < 0) {
            utils::perror("Failed to listen: " + errno_str());
            this->disconnect();
            return errors::error_code::FAILED_TO_LISTEN;
        }
    } else {
        this->connected = true; // no clients on udp
    }

    return errors::error_code::SUCCESS;
}

mantis::errors::error_code mantis::net::msocket::accept(clock::time_point deadline) {
    while (true) {
        if (!wait_for(this->sockfd, POLLIN, deadline)) {
            return errors::error_code::TIMEOUT;
        }

        sockaddr_in client_address{};
        socklen_t client_len = sizeof(client_address);
        this->client_fd = ::accept(this->sockfd, reinterpret_cast<::sockaddr*>(&client_address), &client_len);
        if (this->client_fd >= 0 && !utils::configure_socket(this->client_fd)) {
            utils::perror("Failed to configure client: " + errno_str());
            ::close(this->client_fd);
            this->client_fd = -1;
            return errors::error_code::FAILED_TO_ACCEPT_CLIENT;
        }
        if (this->client_fd >= 0) {
            char client_ip[INET_ADDRSTRLEN]{}; // TODO hardcoded to ipv4
            inet_ntop(AF_INET, &client_address.sin_addr, client_ip, sizeof(client_ip));
            utils::pinfo(std::string("Accepted Connection from ip: ") + client_ip);
            this->connected = true;
            return errors::error_code::SUCCESS;
        }

        // the client may be gone by the time we accept it
        if (would_block(errno) || errno == ECONNABORTED) {
            continue;
        }

        utils::perror("Accept failed: " + errno_str());
        return errors::error_code::FAILED_TO_ACCEPT_CLIENT;
    }
}

mantis::net::msocket::io_result mantis::net::msocket::recv(char* data, size_t size, size_t granularity,
                                                           double timeout) {
    if (size == 0) {
        return {errors::error_code::SUCCESS, 0};
    }

    const auto deadline = get_deadline(timeout);
    size_t received = 0;

    // give back only whole samples, save the rest for next time
    const auto finish = [&](errors::error_code code) -> io_result {
        if (const size_t cut = received % granularity; cut != 0) {
            received -= cut;
            this->pending.insert(this->pending.begin(), data + received, data + received + cut);
        }
        return {code, received};
    };

    const auto take_pending = [&]() {
        const size_t amount = std::min(this->pending.size(), size - received);
        std::memcpy(data + received, this->pending.data(), amount);
        this->pending.erase(this->pending.begin(), this->pending.begin() + static_cast<ssize_t>(amount));
        received += amount;
    };

    const auto take_datagram = [&]() {
        const size_t amount = std::min(this->datagram_end - this->datagram_pos, size - received);
        std::memcpy(data + received, this->datagram.data() + this->datagram_pos, amount);
        this->datagram_pos += amount;
        received += amount;
    };

    if (!this->pending.empty()) {
        take_pending();
    }
    if (this->datagram_pos < this->datagram_end) {
        take_datagram();
    }

    while (received < size) {
        if (!this->connected) {
            if (const auto err = this->accept(deadline); !errors::succeeded(err)) {
                return finish(err);
            }
        }

        const int fd = this->is_stream() ? this->client_fd : this->sockfd;
        ssize_t result;
        if (this->is_stream()) {
            result = ::recv(fd, data + received, size - received, this->sock_params.flags);
        } else {
            // anything that doesn't fit in the buffer given to udp recv is lost, so always give it enough space
            this->datagram.resize(MAX_UDP_DATAGRAM); // only allocates the first time
            result = ::recv(fd, this->datagram.data(), this->datagram.size(), this->sock_params.flags);
            this->datagram_pos = 0;
            this->datagram_end = result > 0 ? result : 0;
        }

        if (result > 0) {
            if (this->is_stream()) {
                received += result;
            } else {
                take_datagram();
            }
            continue;
        }

        if (result < 0 && would_block(errno)) {
            if (!wait_for(fd, POLLIN, deadline)) {
                return finish(errors::error_code::TIMEOUT);
            }
            continue;
        }

        if (!this->is_stream()) {
            if (result == 0) { // empty datagrams are valid
                continue;
            }
            utils::pwarn("Socket recv failed: " + errno_str());
            return finish(received ? errors::error_code::PARTIAL_SOCKET_RECV_FAILURE
                                   : errors::error_code::TOTAL_SOCKET_RECV_FAILURE);
        }

        // tcp client is gone, its partial sample will never be completed
        utils::pwarn("Client disconnected. Awaiting another client...");
        ::close(this->client_fd);
        this->client_fd = -1;
        this->connected = false;
        received -= received % granularity;
    }
    return finish(errors::error_code::SUCCESS);
}
