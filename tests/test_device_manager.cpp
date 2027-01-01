#include "test_utils.h"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <mantis/mantis.h>
#include <thread>

using namespace mantis;
using ec = errors::error_code;

TEST_CASE("init creates usable virtual sdrs") {
    temp_dir dir;
    use_virtual(dir);

    params::msdr_params params;
    params.name = "a";
    REQUIRE(init(1, params) == ec::SUCCESS);

    const auto connected = get_connected();
    REQUIRE(connected.size() == 1);
    CHECK(connected[0].type == "virtual");
    CHECK(connected[0].tx_channel_num == 1);
    CHECK(connected[0].rx_channel_num == 1);

    auto [tx_err, tx] = get_tx_channel(params, 0);
    REQUIRE(tx_err == ec::SUCCESS);
    auto [rx_err, rx] = get_rx_channel(params, 0);
    REQUIRE(rx_err == ec::SUCCESS);
    CHECK(rx->get_params().name == "a");

    go::mtx_metadata tx_md;
    CHECK(tx->send("01234567", 8, 1, tx_md) == 1);
    CHECK(read_file(tx->get_params().filename) == "01234567");
}

TEST_CASE("channel acquisition errors") {
    temp_dir dir;
    use_virtual(dir);
    CHECK(get_tx_channel({}, 0).first == ec::NO_SDRS_CONNECTED);

    params::msdr_params params;
    params.name = "a";
    params.rx_channel_count = 0;
    REQUIRE(init(1, params) == ec::SUCCESS);

    CHECK(get_rx_channel(params, 0).first == ec::NO_RX_CHANNELS);
    CHECK(get_tx_channel(params, 1).first == ec::INSUFFICIENT_TX_CHANNELS);
    params::msdr_params other;
    other.name = "b";
    CHECK(get_tx_channel(other, 0).first == ec::NO_MATCHING_SDR);

    {
        const auto held = get_tx_channel(params, 0);
        CHECK(held.first == ec::SUCCESS);
        CHECK(get_tx_channel(params, 0).first == ec::CHANNEL_IN_USE);
    }
    auto [err, channel] = get_tx_channel(params, 0);
    CHECK(err == ec::SUCCESS);
}

TEST_CASE("init errors") {
    temp_dir dir;
    use_virtual(dir);
    CHECK(init(-1, {}) == ec::INVALID_ARGUMENT);

    params::msdr_params params;
    params.socket_params.host = "bad host";
    CHECK(init(1, params) == ec::SDR_INIT_FAILURE);
    CHECK(get_connected().empty());

    // must not stay locked after a failure
    CHECK(init(1, {}) == ec::SUCCESS);
}

TEST_CASE("without virtual, there is nothing to init") {
    temp_dir dir;
    use_config(dir, R"({"ALLOW_VIRTUAL": false})");
    params::msdr_params params;
    params.type = "no_such_type"; // in case a device is actually connected
    CHECK(init(1, params) == ec::INSUFFICIENT_SDRS_FOUND);
    CHECK(init_all(params) == ec::NO_SDRS_FOUND);
    CHECK(find(params).empty());
}

TEST_CASE("init_all doesn't succeed without any sdr") {
    temp_dir dir;
    use_virtual(dir);
    CHECK(init_all({}) == ec::NO_SDRS_FOUND); // there is no amount of virtual sdrs that could be meant
    CHECK(get_connected().empty());

    REQUIRE(init(1, {}) == ec::SUCCESS);
    CHECK(init_all({}) == ec::SUCCESS); // same as with real ones: all that there are, are connected
    CHECK(get_connected().size() == 1);
}

TEST_CASE("channels of the same sdr don't share files or ports") {
    temp_dir dir;
    use_virtual(dir);

    params::msdr_params params;
    params.filename = dir / "data.bin";
    params.tx_channel_count = 2;
    params.rx_channel_count = 1;
    REQUIRE(init(1, params) == ec::SUCCESS);
    CHECK(get_tx_channel(params, 0).second->get_params().filename == dir / "data_tx_channel_0.bin");
    CHECK(get_tx_channel(params, 1).second->get_params().filename == dir / "data_tx_channel_1.bin");
    CHECK(get_rx_channel(params, 0).second->get_params().filename == dir / "data.bin");

    params::msdr_params socket_params;
    socket_params.name = "sock";
    socket_params.socket_params.port = 20000 + getpid() % 10000;
    socket_params.tx_channel_count = 2;
    socket_params.rx_channel_count = 0;
    REQUIRE(init(1, socket_params) == ec::SUCCESS);
    CHECK(get_tx_channel(socket_params, 1).second->get_params().socket_params.port ==
          socket_params.socket_params.port + 1);
    CHECK(get_tx_channel(socket_params, 1).second->get_params().socket_params.host == "127.0.0.1");
}

TEST_CASE("default ports, with params made before the config was loaded") {
    const int port = get_free_port();
    params::msdr_params before;
    temp_dir dir;
    use_virtual(dir, R"(, "DEFAULT_VIRTUAL_TX_MODE": "SOCKET", "SOCKET_TYPE": 1, "DEFAULT_VIRTUAL_PORT": )" +
                         std::to_string(port));
    before.rx_channel_count = 0;
    before.name = "a";
    REQUIRE(init(1, before) == ec::SUCCESS);
    auto second = before;
    second.name = "b";
    REQUIRE(init(1, second) == ec::SUCCESS);

    auto [err_a, a] = get_tx_channel(before, 0);
    REQUIRE(err_a == ec::SUCCESS);
    CHECK(a->get_params().socket_params.port == port);
    CHECK(a->get_params().socket_params.type == SOCK_STREAM);
    auto [err_b, b] = get_tx_channel(second, 0);
    REQUIRE(err_b == ec::SUCCESS);
    CHECK(b->get_params().socket_params.port == port + 1);
}

TEST_CASE("sdrs from config") {
    temp_dir dir;
    use_virtual(dir, R"(, "USE_CONFIG_MSDRS": true, "VIRTUAL_MSDRS": [
        {"NAME": "mock", "MASTER_CLOCK_RATE": 200000000, "TX_CHANNELS": [{"MODE": "FILE"}, {}]},
        {"NAME": "empty"}])");
    const auto connected = get_connected();
    REQUIRE(connected.size() == 2);
    CHECK(connected[0].master_clock_rate == "200000000");
    CHECK(connected[0].tx_channel_count == 2);
    CHECK(connected[0].rx_channel_count == 0);

    params::msdr_params params;
    params.name = "mock";
    auto [err, channel] = get_tx_channel(params, 1);
    REQUIRE(err == ec::SUCCESS);
    CHECK(channel->get_params().name == "mock");
    params.name = "empty";
    CHECK(get_tx_channel(params, 0).first == ec::NO_TX_CHANNELS);
}

TEST_CASE("pipes") {
    temp_dir dir;
    use_virtual(dir);
    params::pipe_init_params pipe_params;
    CHECK(open_pipe(pipe_params).first == ec::INVALID_ARGUMENT);
    pipe_params.tx_chan_num = 1;
    pipe_params.rx_chan_num = 2;
    CHECK(open_pipe(pipe_params).first == ec::NO_SDRS_CONNECTED);

    params::msdr_params params;
    params.tx_channel_count = 2;
    params.rx_channel_count = 2;
    REQUIRE(init(1, params) == ec::SUCCESS);

    {
        auto [err, pipe] = go::mpipe::open_pipe(pipe_params);
        REQUIRE(err == ec::SUCCESS);
        CHECK(pipe->get_tx_channels().size() == 1);
        CHECK(pipe->get_rx_channels().size() == 2);
        CHECK(pipe->is_valid());

        CHECK(open_pipe(pipe_params).first == ec::INSUFFICIENT_FREE_CHANNELS);
        CHECK(get_rx_channel(params, 1).first == ec::CHANNEL_IN_USE);
        CHECK(get_tx_channel(params, 1).first == ec::SUCCESS); // not part of the pipe

        pipe->get_rx_channels()[0]->invalidate();
        CHECK_FALSE(pipe->is_valid());
    }
    CHECK(open_pipe(pipe_params).first == ec::SUCCESS); // released

    pipe_params.tx_chan_num = 3;
    CHECK(open_pipe(pipe_params).first == ec::INSUFFICIENT_TX_CHANNELS);
}

TEST_CASE("a channel is only ever given to a single thread") {
    temp_dir dir;
    use_virtual(dir);
    params::msdr_params params;
    params.name = "contended";
    REQUIRE(init(1, params) == ec::SUCCESS);

    std::atomic<int> holders{0};
    std::atomic<bool> shared{false};
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; i++) {
        threads.emplace_back([&]() {
            for (int j = 0; j < 2000; j++) {
                auto [err, channel] = get_tx_channel(params, 0);
                if (err == ec::SUCCESS) {
                    if (++holders > 1) {
                        shared = true;
                    }
                    --holders;
                }
                if (j % 100 == 0) {
                    params::msdr_params other;
                    other.name = "other";
                    (void)init(1, other);
                    (void)get_connected();
                }
            }
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    CHECK_FALSE(shared);
}

TEST_CASE("released sdrs are closed") {
    temp_dir dir;
    use_virtual(dir);
    CHECK(release({}) == ec::NO_SDRS_CONNECTED);

    params::msdr_params params;
    params.name = "a";
    params.socket_params.port = get_free_port();
    params.socket_params.type = SOCK_STREAM;
    params.tx_channel_count = 0;
    params::msdr_params other;
    other.name = "b";
    REQUIRE(init(1, other) == ec::SUCCESS);

    for (int i = 0; i < 20; i++) { // fails if the port is still bound
        REQUIRE(init(1, params) == ec::SUCCESS);
        CHECK(get_connected().size() == 2);
        {
            const auto held = get_rx_channel(params, 0);
            CHECK(held.second->get_params().is_virtual);
            CHECK(release(params) == ec::CHANNEL_IN_USE);
        }
        REQUIRE(release(params) == ec::SUCCESS);
    }
    CHECK(release(params) == ec::NO_MATCHING_SDR);
    REQUIRE(get_connected().size() == 1);
    CHECK(get_connected()[0].name == "b");
    CHECK(get_connected()[0].is_virtual);
}
