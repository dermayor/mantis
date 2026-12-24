#pragma once

#include "msocket_params.h"
#include <arpa/inet.h>
#include <chrono>
#include <mantis/config.h>
#include <mantis/lib/errors/error_codes.h>
#include <utility>
#include <vector>

namespace mantis::net {
    /**
     * @brief standard socket wrapper tailored for mantis. A socket is used either as a client (connect/send) or as a
     * server (bind/recv), never both. No call blocks for longer than the timeout given to it.
     */
    class MANTIS_API msocket {
      public:
        //! outcome of an operation, and the number of bytes which were transferred regardless of said outcome
        using io_result = std::pair<errors::error_code, size_t>;

        explicit msocket(params::msocket_params _sock_params);

        ~msocket();

        // owns file descriptors
        msocket(const msocket&) = delete;
        msocket& operator=(const msocket&) = delete;

        /**
         * @brief Abstraction of the standard socket connect function. May be called repeatedly.
         * @param timeout time to wait for the connection, in seconds
         * @return SOCKET_CONECTION_FAILURE failure if couldn't connect
         * @return SUCCESS if succeeded (or already connected)
         * @throw mantis::runtime_error if invalid host used
         */
        errors::error_code connect(double timeout);

        /**
         * @brief send data to the connected server, (re)connecting first if needed.
         * @param data data to send
         * @param size size of data in bytes
         * @param granularity size of a single sample. Only whole samples are ever reported as sent. If a timeout
         * occurred mid-sample, the rest of it is saved and sent before anything else by the next call
         * @param timeout total time to wait, in seconds
         * @return SUCCESS if everything was sent
         * @return SOCKET_CONECTION_FAILURE if there is no one to send to
         * @return TOTAL_SOCKET_SEND_FAILURE if no bytes sent
         * @return PARTIAL_SOCKET_SEND_FAILURE if some bytes sent
         */
        io_result send(const char* data, size_t size, size_t granularity, double timeout);

        /**
         * @brief Binds the socket, and if relevant (tcp) starts listening. Clients are only accepted by recv()
         * @return SUCCESS on success
         * @return FAILED_TO_GET_SOCKET_FD if could not create socket
         * @return FAILED_TO_BIND if could not bind
         * @return FAILED_TO_LISTEN if could not listen
         * @throw mantis::runtime_error if given bad socket params and cant convert to valid net address
         */
        errors::error_code bind();

        /**
         * @brief receive data, accepting a (new) client first if needed.
         * @param data buffer to receive into
         * @param size buffer size in bytes
         * @param granularity size of a single sample. Only whole samples are returned, leftovers are saved for the next
         * call
         * @param timeout total time to wait, in seconds
         * @return SUCCESS if the buffer was filled
         * @return TIMEOUT if the time is up, some bytes may have been received
         * @return TOTAL_SOCKET_RECV_FAILURE / PARTIAL_SOCKET_RECV_FAILURE on socket errors
         * @return FAILED_TO_ACCEPT_CLIENT if a client could not be accepted
         */
        io_result recv(char* data, size_t size, size_t granularity, double timeout);

        //! true if currently connected to a server, or have a connected client. A bound udp socket is always connected
        [[nodiscard]] bool is_connected() const { return this->connected; }

      private:
        using clock = std::chrono::steady_clock;

        errors::error_code open_socket();
        errors::error_code accept(clock::time_point deadline);
        sockaddr_in get_address() const;
        [[nodiscard]] bool is_stream() const { return this->sock_params.type == SOCK_STREAM; }
        bool send_all(const char* data, size_t size, size_t& sent, clock::time_point deadline);
        void disconnect();

        int sockfd{-1};
        int client_fd{-1};
        bool connected{false};
        //! rx: part of a sample whose rest has yet to arrive, or didn't fit in the buffer of the user. tx: rest of a
        //! sample which was cut in the middle
        std::vector<char> pending;
        /**
         * @brief last udp datagram, of which [datagram_pos, datagram_end) was not yet given to the user. Comes after
         * pending. Reading only moves the position, as moving the data on every small recv is slow
         */
        std::vector<char> datagram;
        size_t datagram_pos{0};
        size_t datagram_end{0};
        params::msocket_params sock_params;
    };
} // namespace mantis::net
