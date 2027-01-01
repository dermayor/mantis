#include "test_utils.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <complex>
#include <mantis/detail/driver_impl/virtual/file/virtual_rx_channel_file.h>
#include <mantis/detail/driver_impl/virtual/file/virtual_tx_channel_file.h>
#include <mantis/detail/driver_impl/virtual/socket/virtual_rx_channel_socket.h>
#include <mantis/detail/driver_impl/virtual/socket/virtual_tx_channel_socket.h>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/lib/classes/mchannel/mrx_channel.h>
#include <mantis/lib/classes/mchannel/mtx_channel.h>

using namespace mantis;
using namespace mantis::driver_impl::virtual_i;
using namespace std::chrono_literals;
using rx_code = metadata_errors::mrx_metadata_error_codes;
using tx_code = metadata_errors::async_mtx_metadata_error_codes;

static params::msdr_params file_params(const std::string& filename) {
    params::msdr_params params;
    params.filename = filename;
    return params;
}

TEST_CASE("rx file loops, dropping partial samples") {
    temp_dir dir;
    write_file(dir / "in", "0123456789"); // 2 samples of 4 bytes + 2 extra
    go::mrx_channel::sptr channel =
        std::make_shared<virtual_rx_channel_file>(file_params(dir / "in"), params::mchannel_params{});
    go::mrx_metadata md;
    std::string buff(20, '\0');
    CHECK(channel->receive(buff.data(), 4, 5, md) == 5);
    CHECK(buff == "01234567012345670123");
    CHECK(md.code == rx_code::NO_ERROR);

    buff.resize(8);
    CHECK(channel->receive(buff.data(), 4, 2, md) == 2);
    CHECK(buff == "45670123");
}

TEST_CASE("rx from empty, missing, and too small files returns") {
    temp_dir dir;
    write_file(dir / "empty", "");
    write_file(dir / "small", "012");
    for (const char* name : {"empty", "small", "missing"}) {
        INFO(name);
        virtual_rx_channel_file channel(file_params(dir / name), {});
        go::mrx_metadata md;
        char buff[8];
        CHECK(channel.receive(buff, 4, 2, md) == 0);
        CHECK(md.code == rx_code::TIMEOUT);
    }
}

TEST_CASE("rx file may be created after the channel") {
    temp_dir dir;
    virtual_rx_channel_file channel(file_params(dir / "in"), {});
    write_file(dir / "in", "01234567");
    go::mrx_metadata md;
    std::string buff(8, '\0');
    CHECK(channel.receive(buff.data(), 4, 2, md) == 2);
    CHECK(buff == "01234567");
}

TEST_CASE("unscheduled rx is neither late nor waits") {
    temp_dir dir;
    write_file(dir / "in", "01234567");
    virtual_rx_channel_file channel(file_params(dir / "in"), {});
    go::mrx_metadata md;
    char buff[8];
    CHECK(channel.receive(buff, 4, 2, md) == 2);
    CHECK(md.code == rx_code::NO_ERROR);
}

TEST_CASE("scheduled rx") {
    temp_dir dir;
    write_file(dir / "in", "01234567");
    virtual_rx_channel_file channel(file_params(dir / "in"), {});
    char buff[8];

    go::mrx_metadata md;
    md.timeout = 5; // has to be long enough to get there
    const auto target = channel.get_time_now() + 200ms;
    md.set_time_spec(target);
    channel.receive(buff, 4, 2, md);
    CHECK(channel.get_time_now() >= target);
    CHECK(md.code == rx_code::NO_ERROR);
    CHECK_FALSE(md.has_time_spec);
    CHECK(md.time_spec >= target);

    md.set_time_spec(channel.get_time_now() - 1s);
    CHECK(channel.receive(buff, 4, 2, md) == 2);
    CHECK(md.code == rx_code::LATE);
}

TEST_CASE("virtual time is unix time") {
    temp_dir dir;
    virtual_tx_channel_file channel(file_params(dir / "out"), {});
    const double expected = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    CHECK(channel.get_time_now().get_real_secs() == Catch::Approx(expected).margin(0.1).epsilon(0));
}

TEST_CASE("tx file is only overwritten when used") {
    temp_dir dir;
    write_file(dir / "out", "previous");
    { virtual_tx_channel_file channel(file_params(dir / "out"), {}); }
    CHECK(read_file(dir / "out") == "previous");

    go::mtx_channel::sptr channel =
        std::make_shared<virtual_tx_channel_file>(file_params(dir / "out"), params::mchannel_params{});
    go::mtx_metadata md{.start_of_burst = true};
    CHECK(channel->send("01234567", 4, 2, md) == 2);
    CHECK_FALSE(md.start_of_burst);
    CHECK(read_file(dir / "out") == "01234567");
    CHECK(channel->send("89ab", 4, 1, md) == 1);
    CHECK(read_file(dir / "out") == "0123456789ab");

    CHECK_THROWS_AS(virtual_tx_channel_file(file_params(dir / "nope/out"), {}), mantis::runtime_error);
}

TEST_CASE("async messages") {
    temp_dir dir;
    virtual_tx_channel_file channel(file_params(dir / "out"), params::mchannel_params{.channel_num = 3});
    go::async_mtx_metadata message;
    CHECK(channel.recv_async_message(message, 0.01) == errors::error_code::TIMEOUT);

    go::mtx_metadata md{.end_of_burst = true};
    md.set_time_spec(channel.get_time_now() - 1s);
    CHECK(channel.send("0123", 4, 1, md) == 1);

    REQUIRE(channel.recv_async_message(message, 0.01) == errors::error_code::SUCCESS);
    CHECK(message.code == tx_code::LATE);
    CHECK(message.channel == 3);
    REQUIRE(channel.recv_async_message(message, 0.01) == errors::error_code::SUCCESS);
    CHECK(message.code == tx_code::BURST_ACK);
    CHECK(channel.recv_async_message(message, 0) == errors::error_code::TIMEOUT);
}

TEST_CASE("socket channels, templated api") {
    params::msdr_params params;
    params.socket_params.host = "127.0.0.1";
    params.socket_params.port = get_free_port();
    params.socket_params.type = SOCK_STREAM;

    // tx first, so there is no one to connect to yet
    go::mtx_channel::sptr tx = std::make_shared<virtual_tx_channel_socket>(params, params::mchannel_params{});
    go::mrx_channel::sptr rx = std::make_shared<virtual_rx_channel_socket>(params, params::mchannel_params{});

    const std::vector<std::complex<float>> data(100, {1, 2});
    std::vector<std::complex<float>> received(200);
    go::mtx_metadata tx_md{.timeout = 1};
    go::mrx_metadata rx_md{.timeout = 0.2};
    CHECK(tx->send(data.data(), data.size(), tx_md) == 100);
    CHECK(rx->receive(received.data(), received.size(), rx_md) == 100);
    CHECK(rx_md.code == rx_code::TIMEOUT);
    CHECK(received[99] == data[99]);
}

TEST_CASE("channel settings") {
    temp_dir dir;
    virtual_tx_channel_file channel(file_params(dir / "out"), {});
    CHECK(channel.set_freq(1e9, 1.1e9) == 1e9);
    CHECK(channel.get_properties().lo == 1.1e9);
    CHECK(channel.set_rate(1e6) == 1e6);
    CHECK(channel.get_rate() == 1e6);
    CHECK(channel.is_valid());
    channel.invalidate();
    CHECK_FALSE(channel.is_valid());
}
