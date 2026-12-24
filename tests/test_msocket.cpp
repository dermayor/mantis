#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <mantis/detail/driver_impl/virtual/socket/net_utils/msocket.h>
#include <mantis/detail/utilities/exceptions.h>
#include <memory>
#include <netinet/tcp.h>
#include <numeric>
#include <thread>

using namespace mantis;
using ec = errors::error_code;

static params::msocket_params make_params(int type) {
    params::msocket_params params;
    params.host = "127.0.0.1";
    params.type = type;
    params.port = get_free_port(type);
    return params;
}

static std::vector<char> make_data(size_t size) {
    std::vector<char> data(size);
    std::iota(data.begin(), data.end(), 0);
    return data;
}

TEST_CASE("data goes through") {
    const int type = GENERATE(SOCK_STREAM, SOCK_DGRAM);
    const auto params = make_params(type);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);
    REQUIRE(client.connect(1) == ec::SUCCESS);

    const auto data = make_data(4096);
    CHECK(client.send(data.data(), data.size(), 8, 1) == net::msocket::io_result{ec::SUCCESS, data.size()});

    std::vector<char> received(data.size());
    CHECK(server.recv(received.data(), received.size(), 8, 1) == net::msocket::io_result{ec::SUCCESS, data.size()});
    CHECK(received == data);
}

TEST_CASE("large tcp transfers with partial sends") {
    // much larger than the socket buffers, so send can't succeed in one go
    const auto params = make_params(SOCK_STREAM);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    const auto data = make_data(32'000'000);
    std::vector<char> received(data.size());
    net::msocket::io_result result;
    std::thread receiver([&]() { result = server.recv(received.data(), received.size(), 16, 20); });
    const auto sent = client.send(data.data(), data.size(), 16, 20);
    receiver.join();

    CHECK(sent == net::msocket::io_result{ec::SUCCESS, data.size()});
    CHECK(result == net::msocket::io_result{ec::SUCCESS, data.size()});
    CHECK(received == data);
}

TEST_CASE("send times out when no one reads, and continues without losing data") {
    const auto params = make_params(SOCK_STREAM);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    const auto data = make_data(32'000'000);
    const auto [err, sent] = client.send(data.data(), data.size(), 16, 0.1);
    CHECK(err == ec::PARTIAL_SOCKET_SEND_FAILURE);
    CHECK(sent > 0);
    CHECK(sent < data.size());
    CHECK(sent % 16 == 0);

    std::vector<char> received(data.size());
    net::msocket::io_result result;
    std::thread receiver([&]() { result = server.recv(received.data(), received.size(), 16, 20); });
    CHECK(client.send(data.data() + sent, data.size() - sent, 16, 20).first == ec::SUCCESS);
    receiver.join();
    CHECK(result == net::msocket::io_result{ec::SUCCESS, data.size()});
    CHECK(received == data);
}

TEST_CASE("recv times out") {
    const int type = GENERATE(SOCK_STREAM, SOCK_DGRAM);
    const auto params = make_params(type);
    net::msocket server(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    char data[8];
    const auto start = std::chrono::steady_clock::now();
    CHECK(server.recv(data, sizeof(data), 8, 0.05) == net::msocket::io_result{ec::TIMEOUT, 0});
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(1));
}

TEST_CASE("partial samples are kept for the next recv") {
    const int type = GENERATE(SOCK_STREAM, SOCK_DGRAM);
    const auto params = make_params(type);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    const auto data = make_data(24);
    REQUIRE(client.send(data.data(), 12, 1, 1).first == ec::SUCCESS);
    std::vector<char> received(24);
    CHECK(server.recv(received.data(), 24, 8, 0.1) == net::msocket::io_result{ec::TIMEOUT, 8});
    REQUIRE(client.send(data.data() + 12, 12, 1, 1).first == ec::SUCCESS);
    CHECK(server.recv(received.data() + 8, 16, 8, 1) == net::msocket::io_result{ec::SUCCESS, 16});
    CHECK(received == data);
}

TEST_CASE("udp datagrams larger than the recv buffer aren't truncated") {
    const auto params = make_params(SOCK_DGRAM);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    const auto data = make_data(1024);
    REQUIRE(client.send(data.data(), data.size(), 8, 1).first == ec::SUCCESS);
    std::vector<char> received(data.size());
    for (size_t i = 0; i < data.size(); i += 64) {
        REQUIRE(server.recv(received.data() + i, 64, 8, 1) == net::msocket::io_result{ec::SUCCESS, 64});
    }
    CHECK(received == data);
}

TEST_CASE("small reads of several udp datagrams stay in order") {
    const auto params = make_params(SOCK_DGRAM);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    const auto data = make_data(30'000);
    for (size_t i = 0; i < data.size(); i += 10'000) {
        REQUIRE(client.send(data.data() + i, 10'000, 8, 1).first == ec::SUCCESS);
    }
    // neither divides a datagram, and 60 isn't made of whole samples, so parts are carried over in every way
    std::vector<char> received(data.size());
    size_t total = 0;
    for (size_t size = 60; total < data.size(); size = size == 60 ? 1016 : 60) {
        size = std::min(size, data.size() - total);
        const auto [err, bytes] = server.recv(received.data() + total, size, 8, 1);
        REQUIRE(err == ec::SUCCESS);
        REQUIRE(bytes == size - size % 8);
        total += bytes;
    }
    CHECK(received == data);
}

TEST_CASE("a udp recv larger than any datagram") {
    const auto params = make_params(SOCK_DGRAM);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    const auto data = make_data(100'000);
    std::vector<char> received(data.size());
    net::msocket::io_result result;
    std::thread receiver([&]() { result = server.recv(received.data(), received.size(), 8, 5); });
    for (size_t i = 0; i < data.size(); i += 5'000) {
        CHECK(client.send(data.data() + i, 5'000, 8, 1).first == ec::SUCCESS);
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); // or the socket buffer may overflow
    }
    receiver.join();
    CHECK(result == net::msocket::io_result{ec::SUCCESS, data.size()});
    CHECK(received == data);
}

TEST_CASE("small tcp blocks aren't held back") {
    const auto params = make_params(SOCK_STREAM);
    net::msocket server(params), client(params);
    REQUIRE(server.bind() == ec::SUCCESS);
    REQUIRE(client.connect(1) == ec::SUCCESS);

    // there is no delay to measure on loopback, so look for the socket and check its options
    bool found = false;
    for (int fd = 0; fd < 1024; fd++) {
        sockaddr_in peer{};
        socklen_t len = sizeof(peer);
        if (getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &len) != 0 || ntohs(peer.sin_port) != params.port) {
            continue;
        }
        found = true;
        int no_delay = 0;
        len = sizeof(no_delay);
        REQUIRE(getsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &no_delay, &len) == 0);
        CHECK(no_delay != 0);
    }
    CHECK(found);
}

TEST_CASE("connect to no one fails within the timeout") {
    net::msocket client(make_params(SOCK_STREAM));
    CHECK(client.connect(0.1) == ec::SOCKET_CONECTION_FAILURE);
    char data[8]{};
    CHECK(client.send(data, 8, 8, 0) == net::msocket::io_result{ec::SOCKET_CONECTION_FAILURE, 0});
}

TEST_CASE("client survives server restart") {
    const auto params = make_params(SOCK_STREAM);
    auto server = std::make_unique<net::msocket>(params);
    net::msocket client(params);
    REQUIRE(server->bind() == ec::SUCCESS);

    char data[8]{};
    REQUIRE(client.send(data, 8, 8, 1).first == ec::SUCCESS);
    REQUIRE(server->recv(data, 8, 8, 1).first == ec::SUCCESS);

    server = std::make_unique<net::msocket>(params); // disconnects. must not kill us with a SIGPIPE
    // tcp only notices once the reply to an earlier send arrives, which macOS doesn't do before send returns
    for (int i = 0; i < 1000 && client.is_connected(); i++) {
        client.send(data, 8, 8, 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE_FALSE(client.is_connected());
    client.send(data, 8, 8, 0); // no one to connect to
    REQUIRE(server->bind() == ec::SUCCESS);
    CHECK(client.send(data, 8, 8, 1).first == ec::SUCCESS);
    CHECK(server->recv(data, 8, 8, 1).first == ec::SUCCESS);
}

TEST_CASE("server accepts a new client after the first disconnects") {
    const auto params = make_params(SOCK_STREAM);
    net::msocket server(params);
    REQUIRE(server.bind() == ec::SUCCESS);

    for (char i = 0; i < 3; i++) {
        net::msocket client(params);
        const std::vector<char> data(8, i);
        REQUIRE(client.send(data.data(), 8, 8, 1).first == ec::SUCCESS);
        REQUIRE(client.send(data.data(), 3, 1, 1).first == ec::SUCCESS); // must not be mixed with the next client
        std::vector<char> received(8);
        REQUIRE(server.recv(received.data(), 8, 8, 1) == net::msocket::io_result{ec::SUCCESS, 8});
        CHECK(received == data);
    }
}

TEST_CASE("bad params") {
    auto params = make_params(SOCK_STREAM);
    params.port = 0;
    CHECK_THROWS_AS(net::msocket(params), mantis::runtime_error);

    params = make_params(SOCK_STREAM);
    params.host = "not an ip";
    net::msocket sock(params);
    CHECK_THROWS_AS(sock.connect(0), mantis::runtime_error);
    CHECK_THROWS_AS(sock.bind(), mantis::runtime_error);

    params = make_params(SOCK_STREAM);
    net::msocket first(params), second(params);
    CHECK(first.bind() == ec::SUCCESS);
    CHECK(second.bind() == ec::FAILED_TO_BIND);
}
