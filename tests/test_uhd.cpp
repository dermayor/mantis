//! the uhd driver, on the fake usrp. See fake_uhd/fake_usrp.h for what this does and doesn't prove
#include "fake_uhd/fake_usrp.h"
#include "test_utils.h"
#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/mantis.h>
#include <thread>

using namespace mantis;
using fake::sample;
using ec = errors::error_code;
using nums = std::vector<size_t>;
using rx_code = metadata_errors::mrx_metadata_error_codes;
using tx_code = metadata_errors::async_mtx_metadata_error_codes;

//! find and init a fake device. Virtual SDRs aren't allowed, so that nothing falls back to one
static std::shared_ptr<fake::usrp> init_fake(const temp_dir& dir, const char* type, const std::string& mcr = "") {
    use_config(dir, R"({"ALLOW_VIRTUAL": false})");
    setenv("MANTIS_FAKE_USRP", type, 1);
    REQUIRE(find({}).size() == 1);
    params::msdr_params params;
    params.master_clock_rate = mcr;
    REQUIRE(init(1, params) == ec::SUCCESS);
    CHECK(find({}).empty());
    return fake::usrp::get();
}

static std::pair<ec, go::mpipe::sptr> open(size_t tx, size_t rx) {
    params::pipe_init_params params;
    params.tx_chan_num = tx;
    params.rx_chan_num = rx;
    return open_pipe(params);
}

//! seconds between the end of one receive and the start of the next
static double measure_gap(const go::mrx_channel::sptr& channel) {
    std::vector<sample> buff(1000);
    go::mrx_metadata md;
    REQUIRE(channel->receive(buff.data(), buff.size(), md) == buff.size());
    const auto end = md.time_spec + time_tag(0, static_cast<double>(buff.size()) / channel->get_rate());
    std::this_thread::sleep_for(std::chrono::milliseconds(2)); // busy with the samples
    md.has_time_spec = false;
    REQUIRE(channel->receive(buff.data(), buff.size(), md) == buff.size());
    return (md.time_spec - end).get_real_secs();
}

TEST_CASE("uhd no device") {
    temp_dir dir;
    use_config(dir, R"({"ALLOW_VIRTUAL": false})");
    CHECK(find({}).empty());
    CHECK_FALSE(init(1, {}) == ec::SUCCESS);
}

TEST_CASE("uhd streams are only created for channels that are taken") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "x300");
    CHECK(get_connected()[0].tx_channel_num == 2);
    CHECK(usrp->count_active() == 0);

    auto rx = get_rx_channel({}, 0).second;
    REQUIRE(rx != nullptr);
    REQUIRE(rx->start() == ec::SUCCESS);
    {
        const auto pipe = open(1, 1).second;
        REQUIRE(pipe != nullptr);
        CHECK(pipe->get_rx_channels()[0]->get_channel_num() == 1);
        CHECK(usrp->count_active() == 3);
        CHECK(usrp->streaming == 1); // rx 0 is still going
    }
    CHECK(usrp->count_active() == 1);
    CHECK(usrp->streaming == 1);
    CHECK(release({}) == ec::CHANNEL_IN_USE);
    rx.reset();
    CHECK(usrp->streaming == 0);
    CHECK(usrp->count_active() == 0);
    CHECK(open(2, 2).first == ec::SUCCESS);
}

TEST_CASE("uhd release closes the device") {
    temp_dir dir;
    {
        const std::weak_ptr<fake::usrp> usrp = init_fake(dir, "b200");
        (void)get_rx_channel({}, 0);
        CHECK(release({}) == ec::SUCCESS);
        CHECK(usrp.expired());
    }
    CHECK(find({}).size() == 1);
}

TEST_CASE("uhd continuous receive has no gaps") {
    temp_dir dir;
    init_fake(dir, "x300");
    const auto rx = get_rx_channel({}, 1).second;
    REQUIRE(rx != nullptr);
    CHECK(measure_gap(rx) > 1e-3);
    REQUIRE(rx->start() == ec::SUCCESS);
    CHECK(rx->start() == ec::ALREADY_STREAMING);
    CHECK(std::abs(measure_gap(rx)) < 1e-7);
    rx->stop();
    CHECK(measure_gap(rx) > 1e-3);
}

TEST_CASE("uhd start in the past") {
    temp_dir dir;
    init_fake(dir, "x300");
    const auto rx = get_rx_channel({}, 0).second;
    REQUIRE(rx != nullptr);
    std::vector<sample> buff(100);
    go::mrx_metadata md;
    REQUIRE(rx->start(time_tag(1)) == ec::SUCCESS);
    CHECK(rx->receive(buff.data(), buff.size(), md) == 0);
    CHECK(md.code == rx_code::LATE);
    rx->stop();
    REQUIRE(rx->start() == ec::SUCCESS);
    CHECK(rx->receive(buff.data(), buff.size(), md) == buff.size());
}

TEST_CASE("uhd stop isn't delayed by a thread that receives in a loop") {
    temp_dir dir;
    init_fake(dir, "x300");
    const auto rx = get_rx_channel({}, 0).second;
    REQUIRE(rx != nullptr);

    // whether the other thread lets go of the lock is random, so a single try may be lucky
    std::chrono::duration<double> slowest{0};
    for (size_t i = 0; i < 15; i++) {
        REQUIRE(rx->start() == ec::SUCCESS);
        std::atomic<bool> done{false};
        std::thread thread([&]() {
            std::vector<sample> buff(1000);
            go::mrx_metadata md;
            while (!done) {
                md.has_time_spec = false;
                rx->receive(buff.data(), buff.size(), md);
            }
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const auto begin = std::chrono::steady_clock::now();
        rx->stop();
        slowest = std::max<std::chrono::duration<double>>(slowest, std::chrono::steady_clock::now() - begin);
        done = true;
        thread.join();
        if (slowest.count() > 0.5) {
            break;
        }
    }
    CHECK(slowest.count() < 0.5); // takes 0.05
}

TEST_CASE("uhd pipe keeps the order of its channels") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "x300");
    params::pipe_init_params params;
    params.rx_channels = {1, 0};
    params.tx_channels = {1};
    auto pipe = open_pipe(params).second;
    REQUIRE(pipe != nullptr);

    std::vector<sample> first(100), second(100);
    go::mrx_metadata md;
    const auto check = [&]() {
        md.has_time_spec = false;
        REQUIRE(pipe->receive<sample>({first.data(), second.data()}, 100, md) == 100);
        CHECK(first[0].imag() == 1);
        CHECK(second[0].imag() == 0);
        CHECK(first[99].real() == second[99].real()); // same time
    };
    md.timeout = 0.01; // the delay needed for an aligned start isn't at the user's expense
    check();
    REQUIRE(pipe->start() == ec::SUCCESS);
    check();
    check();

    // messages have the number of the channel, and not its index in the stream
    go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = true};
    CHECK(pipe->send<sample>({first.data()}, 100, tx_md) == 100);
    go::async_mtx_metadata message;
    REQUIRE(pipe->recv_async_message(message, 1) == ec::SUCCESS);
    CHECK(message.channel == 1);

    CHECK_THROWS_AS(pipe->get_rx_channels()[0]->receive(first.data(), 100, md), mantis::runtime_error);

    // a channel keeps the whole pipe open
    auto channel = pipe->get_rx_channels()[0];
    pipe.reset();
    CHECK(usrp->streaming == 1);
    channel.reset();
    CHECK(usrp->streaming == 0);
}

TEST_CASE("uhd b210 layouts") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "b200");
    for (size_t tx = 0; tx <= 2; tx++) {
        for (size_t rx = 0; rx <= 2; rx++) {
            if (tx + rx == 0) {
                continue;
            }
            CAPTURE(tx, rx);
            const auto [err, pipe] = open(tx, rx);
            REQUIRE(err == ec::SUCCESS);
            CHECK(usrp->count_active() == (tx + rx == 3 ? 4 : tx + rx));
            CHECK(pipe->get_dead_tx_channels() == (tx == 1 && rx == 2 ? nums{1} : nums{}));
            CHECK(pipe->get_dead_rx_channels() == (tx == 2 && rx == 1 ? nums{1} : nums{}));
        }
    }
    CHECK(usrp->count_active() == 0);

    // the same, one at a time
    auto pipe = open(0, 2).second;
    REQUIRE(pipe != nullptr);
    const auto tx = get_tx_channel({}, 0).second;
    REQUIRE(tx != nullptr);
    CHECK(usrp->count_active() == 4);
    pipe.reset();
    CHECK(get_rx_channel({}, 1).first == ec::SUCCESS);
}

TEST_CASE("uhd dead tx channel") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "b200");
    usrp->tx[1].gain = 50;
    auto pipe = open(1, 2).second;
    REQUIRE(pipe != nullptr);
    CHECK(usrp->tx[1].gain == -10); // the minimum
    pipe->set_tx_rate(5e6);

    const std::vector<sample> data(100, {1, 1});
    go::mtx_metadata md{.start_of_burst = true};
    const auto send = [&](size_t samples) {
        CHECK(pipe->send<sample>({data.data()}, samples, md) == samples);
        return usrp->get_last_tx()->last;
    };
    auto sent = send(100);
    CHECK(sent.samples[0] == data);
    CHECK(sent.samples[1] == std::vector<sample>(100)); // zeros
    CHECK(sent.metadata.has_time_spec);                 // otherwise the channels won't be aligned
    CHECK(usrp->tx[1].rate == 5e6);                     // has to match
    CHECK_FALSE(send(100).metadata.has_time_spec);      // same burst
    md.end_of_burst = true;
    CHECK(send(0).metadata.end_of_burst);
    md.end_of_burst = false;
    CHECK(send(100).metadata.has_time_spec); // new burst

    go::async_mtx_metadata message;
    REQUIRE(pipe->recv_async_message(message, 1) == ec::SUCCESS);
    CHECK(message.code == tx_code::BURST_ACK);
    CHECK(message.channel == 0);
    CHECK(pipe->recv_async_message(message, 0) == ec::TIMEOUT); // nothing from the dead one

    pipe.reset();
    CHECK(usrp->tx[1].gain == 50); // as it was
}

TEST_CASE("uhd dead rx channel") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "b200");
    const auto pipe = open(2, 1).second;
    REQUIRE(pipe != nullptr);
    pipe->set_rx_rate(2e6);
    std::vector<sample> buff(500);
    go::mrx_metadata md;
    REQUIRE(pipe->start() == ec::SUCCESS);
    CHECK(pipe->receive<sample>({buff.data()}, 500, md) == 500);
    CHECK(buff[499].imag() == 0);
    CHECK(usrp->rx[1].rate == 2e6);
}

TEST_CASE("uhd b210 pipe after a fast channel") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "b200");
    get_rx_channel({}, 0).second->set_rate(20e6);
    CHECK(open(0, 2).first == ec::SUCCESS);
    CHECK(usrp->rx[0].rate == 20e6); // slow enough, so left alone
    get_tx_channel({}, 1).second->set_rate(50e6);
    CHECK(open(0, 2).first == ec::SUCCESS);
}

TEST_CASE("uhd b210 master clock rate") {
    temp_dir dir;
    init_fake(dir, "b200", "40e6");
    CHECK(open(1, 1).first == ec::SUCCESS);
    CHECK(open(0, 2).first == ec::INVALID_MCR);
}

TEST_CASE("uhd failure to create a stream doesn't take the channel") {
    temp_dir dir;
    const auto usrp = init_fake(dir, "x300");
    uhd::stream_args_t args("fc32", "sc16");
    args.channels = {0};
    auto stolen = usrp->get_rx_stream(args); // behind the back of mantis
    CHECK(get_rx_channel({}, 0).first == ec::STREAM_FAILURE);
    CHECK(get_channel_usage({}).second.rx[0] == channel_usage::FREE);
    stolen.reset();
    CHECK(get_rx_channel({}, 0).first == ec::SUCCESS);
}
