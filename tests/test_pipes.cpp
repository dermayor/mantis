#include "test_utils.h"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <complex>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/mantis.h>
#include <thread>

using namespace mantis;
using ec = errors::error_code;
using rx_code = metadata_errors::mrx_metadata_error_codes;
using usage = channel_usage;
using usages = std::vector<channel_usage>;

//! a virtual SDR using the files <dir>/sdr_<rx/tx>_channel_<num>. type b200 has the same rules as a real one
static params::msdr_params init_sdr(const temp_dir& dir, const std::string& type, int tx = 2, int rx = 2) {
    params::msdr_params params;
    params.name = "sdr";
    params.type = type;
    params.filename = dir / "sdr";
    params.tx_channel_count = tx;
    params.rx_channel_count = rx;
    REQUIRE(init(1, params) == ec::SUCCESS);
    return params;
}

static std::pair<ec, go::mpipe::sptr> open(const params::msdr_params& params, size_t tx, size_t rx) {
    params::pipe_init_params pipe_params;
    pipe_params.tx_chan_num = tx;
    pipe_params.rx_chan_num = rx;
    pipe_params.source_params = params;
    return open_pipe(pipe_params);
}

static void check_usage(const params::msdr_params& params, const usages& tx, const usages& rx) {
    const auto [err, current] = get_channel_usage(params);
    REQUIRE(err == ec::SUCCESS);
    CHECK(current.tx == tx);
    CHECK(current.rx == rx);
}

TEST_CASE("pipes use whatever is free, without affecting channels in use") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "x300");
    write_file(dir / "sdr_rx_channel_0", std::string(80, 'a'));

    auto rx = get_rx_channel(params, 0).second;
    REQUIRE(rx != nullptr);
    REQUIRE(rx->start() == ec::SUCCESS);
    check_usage(params, {usage::FREE, usage::FREE}, {usage::SINGLE, usage::FREE});
    {
        const auto [err, pipe] = open(params, 1, 1);
        REQUIRE(err == ec::SUCCESS);
        CHECK(pipe->get_rx_channels()[0]->get_channel_num() == 1);
        CHECK(pipe->get_dead_tx_channels().empty());
        check_usage(params, {usage::PIPE, usage::FREE}, {usage::SINGLE, usage::PIPE});
        CHECK(open(params, 0, 2).first == ec::INSUFFICIENT_FREE_CHANNELS);

        CHECK(rx->start() == ec::ALREADY_STREAMING); // wasn't touched
        std::string data(8, 0);
        go::mrx_metadata md;
        CHECK(rx->receive(data.data(), 8, 1, md) == 1);
        CHECK(data == "aaaaaaaa");
    }
    rx.reset();
    check_usage(params, {usage::FREE, usage::FREE}, {usage::FREE, usage::FREE});
    CHECK(open(params, 2, 2).first == ec::SUCCESS);
    CHECK(get_rx_channel(params, 0).second->start() == ec::SUCCESS); // next user starts over
}

TEST_CASE("pipes of specific channels") {
    temp_dir dir;
    use_virtual(dir);
    params::pipe_init_params pipe_params;
    pipe_params.source_params = init_sdr(dir, "x300");
    const auto open_channels = [&](std::vector<size_t> rx, size_t count = 0) {
        pipe_params.rx_channels = std::move(rx);
        pipe_params.rx_chan_num = count;
        return open_pipe(pipe_params);
    };

    const auto [err, pipe] = open_channels({1, 0}, 2);
    REQUIRE(err == ec::SUCCESS);
    CHECK(pipe->get_rx_channels()[0]->get_channel_num() == 1);
    CHECK(pipe->get_rx_channels()[1]->get_channel_num() == 0);
    CHECK(open_channels({1}).first == ec::CHANNEL_IN_USE);
    CHECK(open_channels({1, 1}).first == ec::INVALID_ARGUMENT);
    CHECK(open_channels({1}, 2).first == ec::INVALID_ARGUMENT);
    CHECK(open_channels({2}).first == ec::INSUFFICIENT_RX_CHANNELS);
}

TEST_CASE("b200 channels which share an lo can only be used in a pipe") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "b200");

    const auto rx = get_rx_channel(params, 0).second;
    REQUIRE(rx != nullptr);
    CHECK(get_rx_channel(params, 1).first == ec::SHARED_LO_IN_USE);
    CHECK(open(params, 0, 1).first == ec::SHARED_LO_IN_USE);
    CHECK(open(params, 1, 1).first == ec::SHARED_LO_IN_USE);

    // 2 tx would make it 3, and the 4th belongs to a stream which is already running
    CHECK(open(params, 2, 0).first == ec::UNSUPPORTED_CHANNEL_LAYOUT);
    check_usage(params, {usage::FREE, usage::FREE}, {usage::SINGLE, usage::FREE}); // failures don't take anything

    const auto tx = get_tx_channel(params, 1).second; // other direction, so other lo
    REQUIRE(tx != nullptr);
    check_usage(params, {usage::FREE, usage::SINGLE}, {usage::SINGLE, usage::FREE});
}

TEST_CASE("b200 dead channels") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "b200");
    using nums = std::vector<size_t>;
    {
        const auto [err, pipe] = open(params, 1, 2);
        REQUIRE(err == ec::SUCCESS);
        CHECK(pipe->get_tx_channels().size() == 1);
        CHECK(pipe->get_dead_tx_channels() == nums{1});
        CHECK(pipe->get_dead_rx_channels().empty());
        check_usage(params, {usage::PIPE, usage::DEAD}, {usage::PIPE, usage::PIPE});
        CHECK(get_tx_channel(params, 1).first == ec::CHANNEL_IN_USE);
        CHECK(release(params) == ec::CHANNEL_IN_USE);
    }
    {
        const auto [err, pipe] = open(params, 2, 1);
        REQUIRE(err == ec::SUCCESS);
        CHECK(pipe->get_dead_rx_channels() == nums{1});
        check_usage(params, {usage::PIPE, usage::PIPE}, {usage::PIPE, usage::DEAD});
    }
    {
        const auto [err, pipe] = open(params, 2, 2);
        REQUIRE(err == ec::SUCCESS);
        CHECK(pipe->get_dead_tx_channels().empty());
        CHECK(pipe->get_dead_rx_channels().empty());
    }
    {
        // the 3rd channel may also come later, on its own
        const auto pipe = open(params, 0, 2).second;
        REQUIRE(pipe != nullptr);
        const auto tx = get_tx_channel(params, 0).second;
        REQUIRE(tx != nullptr);
        check_usage(params, {usage::SINGLE, usage::DEAD}, {usage::PIPE, usage::PIPE});
    }
    check_usage(params, {usage::FREE, usage::FREE}, {usage::FREE, usage::FREE});
    CHECK(release(params) == ec::SUCCESS);
}

TEST_CASE("b200 master clock limit for 2 channels") {
    temp_dir dir;
    use_virtual(dir);
    params::msdr_params params;
    params.type = "b200";
    params.master_clock_rate = "61.44e6";
    params.tx_channel_count = params.rx_channel_count = 2;
    REQUIRE(init(1, params) == ec::SUCCESS);
    CHECK(open(params, 1, 1).first == ec::SUCCESS);
    CHECK(open(params, 0, 2).first == ec::INVALID_MCR);
}

TEST_CASE("b200 pipe can be opened after a channel was used with a high rate") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "b200");
    get_rx_channel(params, 0).second->set_rate(20e6);
    CHECK(open(params, 0, 2).second->get_rx_channels()[0]->get_rate() == 20e6); // slow enough
    get_tx_channel(params, 1).second->set_rate(50e6);
    CHECK(open(params, 0, 2).first == ec::SUCCESS);
    CHECK(get_tx_channel(params, 1).second->get_rate() <= 30.72e6);
}

TEST_CASE("pipe streams all channels together") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "x300");
    write_file(dir / "sdr_rx_channel_0", std::string(80, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(80, 'b'));
    const auto pipe = open(params, 2, 2).second;
    REQUIRE(pipe != nullptr);

    std::vector<std::complex<float>> a(10), b(10);
    go::mrx_metadata rx_md;
    CHECK(pipe->receive<std::complex<float>>({a.data(), b.data()}, 10, rx_md) == 10);
    CHECK(rx_md.code == metadata_errors::mrx_metadata_error_codes::NO_ERROR);
    CHECK(std::string(reinterpret_cast<char*>(a.data()), 80) == std::string(80, 'a'));
    CHECK(std::string(reinterpret_cast<char*>(b.data()), 80) == std::string(80, 'b'));

    go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = true};
    CHECK(pipe->send<std::complex<float>>({b.data(), a.data()}, 10, tx_md) == 10);
    CHECK(read_file(dir / "sdr_tx_channel_0") == std::string(80, 'b'));
    CHECK(read_file(dir / "sdr_tx_channel_1") == std::string(80, 'a'));
    go::async_mtx_metadata message;
    for (size_t channel = 0; channel < 2; channel++) { // every channel reports for itself
        REQUIRE(pipe->recv_async_message(message, 0) == ec::SUCCESS);
        CHECK(message.channel == channel);
        CHECK(message.code == metadata_errors::async_mtx_metadata_error_codes::BURST_ACK);
    }
    CHECK(pipe->recv_async_message(message, 0) == ec::TIMEOUT);

    CHECK(pipe->set_rx_rate(5e6) == std::vector<double>{5e6, 5e6});
    CHECK(pipe->get_rx_channels()[1]->get_rate() == 5e6);
    pipe->get_rx_channels()[1]->set_gain(3); // one by one is fine as well
    CHECK(pipe->get_rx_channels()[0]->get_gain() != 3);

    // misuse, which would otherwise break alignment or go out of bounds
    char byte{};
    CHECK_THROWS_AS(pipe->receive({&byte}, 8, 0, rx_md), mantis::runtime_error);
    CHECK_THROWS_AS(pipe->get_rx_channels()[0]->receive(&byte, 8, 0, rx_md), mantis::runtime_error);
    CHECK_THROWS_AS(pipe->get_rx_channels()[0]->start(), mantis::runtime_error);
    CHECK_THROWS_AS(pipe->get_tx_channels()[0]->send(&byte, 8, 0, tx_md), mantis::runtime_error);
}

TEST_CASE("pipe without channels in one direction") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "x300");
    const auto tx_only = open(params, 1, 0).second;
    REQUIRE(tx_only != nullptr);
    go::mrx_metadata md;
    CHECK(tx_only->start() == ec::NO_RX_CHANNELS);
    tx_only->stop();
    CHECK_THROWS_AS(tx_only->receive(std::vector<char*>{}, 8, 1, md), mantis::runtime_error);

    const auto rx_only = open(params, 0, 1).second;
    REQUIRE(rx_only != nullptr);
    go::async_mtx_metadata message;
    CHECK(rx_only->recv_async_message(message, 0) == ec::NO_TX_CHANNELS);
}

TEST_CASE("pipe channels stay aligned when one of them is slower") {
    temp_dir dir;
    use_virtual(dir);
    // channel 1 has no one to talk to, until its file appears
    params::pipe_init_params pipe_params;
    pipe_params.source_params = init_sdr(dir, "x300");
    pipe_params.rx_chan_num = 2;
    const auto pipe = open_pipe(pipe_params).second;
    REQUIRE(pipe != nullptr);
    write_file(dir / "sdr_rx_channel_0", "00000000111111112222222233333333");

    std::string a(16, 0), b(16, 0);
    go::mrx_metadata md{.timeout = 0};
    CHECK(pipe->receive({a.data(), b.data()}, 8, 2, md) == 0);
    CHECK(md.code == metadata_errors::mrx_metadata_error_codes::TIMEOUT);
    write_file(dir / "sdr_rx_channel_1", "aaaaaaaabbbbbbbbccccccccdddddddd");
    REQUIRE(pipe->receive({a.data(), b.data()}, 8, 2, md) == 2);
    CHECK(a == "0000000011111111"); // not skipped
    CHECK(b == "aaaaaaaabbbbbbbb");
    REQUIRE(pipe->receive({a.data(), b.data()}, 8, 2, md) == 2);
    CHECK(a == "2222222233333333");
    CHECK(b == "ccccccccdddddddd");
}

TEST_CASE("pipe doesn't resend when one tx channel is slower") {
    temp_dir dir;
    use_virtual(dir);
    std::filesystem::create_directory(dir / "sdr_tx_channel_1"); // can't be written to for now
    const auto pipe = open(init_sdr(dir, "x300"), 2, 0).second;
    REQUIRE(pipe != nullptr);

    const std::string data = "0000000011111111";
    go::mtx_metadata md;
    CHECK(pipe->send({data.data(), data.data()}, 8, 2, md) == 0);
    std::filesystem::remove(dir / "sdr_tx_channel_1");
    CHECK(pipe->send({data.data(), data.data()}, 8, 2, md) == 2);
    CHECK(read_file(dir / "sdr_tx_channel_0") == data);
    CHECK(read_file(dir / "sdr_tx_channel_1") == data);
}

TEST_CASE("continuous receive starts on time") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "x300");
    write_file(dir / "sdr_rx_channel_0", std::string(80, 'a'));
    const auto rx = get_rx_channel(params, 0).second;
    REQUIRE(rx != nullptr);

    const auto start = rx->get_time_now() + std::chrono::milliseconds(100);
    REQUIRE(rx->start(start) == ec::SUCCESS);
    char data[8];
    go::mrx_metadata md;
    CHECK(rx->receive(data, 8, 1, md) == 1);
    CHECK(rx->get_time_now() >= start);
    md.set_time_spec(rx->get_time_now() + std::chrono::hours(1)); // ignored
    CHECK(rx->receive(data, 8, 1, md) == 1);
    rx->stop();
    rx->stop();
    CHECK(rx->start() == ec::SUCCESS);
}

TEST_CASE("the timeout of a scheduled receive counts from its start") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "x300"); // its files don't exist yet, so there is nothing to receive
    char data[2][8]{};

    // the same has to work for channels and pipes
    const auto check = [&](auto& rx, const auto& now, const auto& receive) {
        const auto seconds_since = [&](time_tag time) { return (now() - time).get_real_secs(); };
        auto start = now() + std::chrono::milliseconds(400);
        go::mrx_metadata md;
        md.timeout = 0.05;
        md.set_time_spec(start);
        CHECK(receive(md) == 0);
        CHECK(md.code == rx_code::TIMEOUT);
        CHECK(seconds_since(start) >= 0.05);

        // stop doesn't have to wait for a start which is far away
        REQUIRE(rx.start(now() + std::chrono::seconds(20)) == ec::SUCCESS);
        const auto before = now();
        std::thread stopper([&]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            rx.stop();
        });
        md = {};
        CHECK(receive(md) == 0);
        CHECK(md.code == rx_code::TIMEOUT);
        stopper.join();
        CHECK(seconds_since(before) < 10);

        // with the default timeout, which is shorter than the time until the start
        write_file(dir / "sdr_rx_channel_0", std::string(80, 'a'));
        write_file(dir / "sdr_rx_channel_1", std::string(80, 'b'));
        start = now() + std::chrono::milliseconds(400);
        md = {};
        md.set_time_spec(start);
        CHECK(receive(md) == 1);
        CHECK(md.code == rx_code::NO_ERROR);
        CHECK(seconds_since(start) >= 0);

        start = now() + std::chrono::milliseconds(400);
        REQUIRE(rx.start(start) == ec::SUCCESS);
        md = {};
        CHECK(receive(md) == 1);
        CHECK(md.code == rx_code::NO_ERROR);
        CHECK(seconds_since(start) >= 0);
        rx.stop();
    };

    SECTION("channel") {
        const auto rx = get_rx_channel(params, 0).second;
        REQUIRE(rx != nullptr);
        check(*rx, [&]() { return rx->get_time_now(); }, [&](auto& md) { return rx->receive(data[0], 8, 1, md); });
    }
    SECTION("pipe") {
        params::pipe_init_params pipe_params;
        pipe_params.source_params = params;
        pipe_params.rx_chan_num = 2;
        const auto pipe = open_pipe(pipe_params).second;
        REQUIRE(pipe != nullptr);
        check(
            *pipe, [&]() { return pipe->get_rx_channels().front()->get_time_now(); },
            [&](auto& md) { return pipe->receive({data[0], data[1]}, 8, 1, md); });
    }
}

TEST_CASE("channels are taken and released from many threads") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, "b200");
    std::atomic<int> users{0};
    std::atomic<bool> shared{false};
    std::atomic<int> successes{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; i++) {
        threads.emplace_back([&, i]() {
            for (int j = 0; j < 200; j++) {
                // every one of these needs an rx channel, and they all share an lo
                const auto pipe = i % 2 == 0 ? open(params, i / 2, 2).second : nullptr;
                const auto rx = i % 2 == 1 ? get_rx_channel(params, i / 2).second : nullptr;
                if (pipe != nullptr || rx != nullptr) {
                    shared = shared || users++ > 0;
                    successes++;
                    users--;
                }
            }
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    CHECK_FALSE(shared);
    CHECK(successes > 0);
    check_usage(params, {usage::FREE, usage::FREE}, {usage::FREE, usage::FREE});
}
