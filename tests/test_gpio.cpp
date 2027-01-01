//! gpio on virtual SDRs. See test_uhd.cpp for the uhd driver
#include "test_utils.h"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/mantis.h>
#include <thread>

using namespace mantis;
using ec = errors::error_code;
using nums = std::vector<size_t>;

static params::msdr_params init_sdr(const temp_dir& dir, size_t pin_num) {
    params::msdr_params params;
    params.name = "sdr";
    params.type = "x300";
    params.filename = dir / "sdr";
    params.tx_channel_count = 2;
    params.rx_channel_count = 2;
    params.gpio_pin_num = pin_num;
    REQUIRE(init(1, params) == ec::SUCCESS);
    return params;
}

static nums get_used(const params::msdr_params& params) { return get_channel_usage(params).second.gpio; }

TEST_CASE("gpio pin") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, 4);
    CHECK(get_connected()[0].is_gpio_capable);
    CHECK(get_connected()[0].gpio_pin_num == 4);

    const auto channel = get_tx_channel(params, 0).second;
    REQUIRE(channel != nullptr);
    CHECK(channel->get_params().gpio_pin_num == 4);
    REQUIRE(channel->has_gpio());
    const auto control = channel->get_control();
    CHECK(control->get_gpio_pins() == nums{0, 1, 2, 3});

    auto [err, pin] = control->get_gpio(3);
    REQUIRE(err == ec::SUCCESS);
    CHECK(pin->get_number() == 3);
    CHECK(pin->read() == std::pair{ec::SUCCESS, false});
    CHECK(pin->write(true) == ec::GPIO_NOT_OUTPUT);
    CHECK(pin->set_output(true) == ec::SUCCESS);
    CHECK(pin->read() == std::pair{ec::SUCCESS, true});
    CHECK(pin->write(false) == ec::SUCCESS);
    CHECK(pin->read() == std::pair{ec::SUCCESS, false});
    CHECK(pin->set_input() == ec::SUCCESS);
    CHECK(pin->write(true) == ec::GPIO_NOT_OUTPUT);

    CHECK(control->get_gpio(4) == std::pair{ec::INVALID_GPIO, go::gpio_pin::sptr{}});
    CHECK(control->get_gpio(1000).first == ec::INVALID_GPIO);
}

TEST_CASE("gpio pins have a single owner") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, 4);
    const auto tx = get_tx_channel(params, 0).second;
    const auto rx = get_rx_channel(params, 0).second;
    REQUIRE((tx != nullptr && rx != nullptr));

    auto pin = tx->get_control()->get_gpio(1).second;
    REQUIRE(pin != nullptr);
    REQUIRE(pin->set_output(true) == ec::SUCCESS);
    CHECK(get_used(params) == nums{1});
    CHECK(tx->get_control()->get_gpio(1).first == ec::GPIO_IN_USE);
    CHECK(rx->get_control()->get_gpio(1).first == ec::GPIO_IN_USE);
    CHECK(pin->read().second); // failing to take it changes nothing
    CHECK(rx->get_control()->get_gpio(2).first == ec::SUCCESS);

    auto copy = pin;
    pin.reset();
    CHECK(rx->get_control()->get_gpio(1).first == ec::GPIO_IN_USE);
    copy.reset();
    CHECK(get_used(params).empty());
    const auto [err, again] = rx->get_control()->get_gpio(1);
    REQUIRE(err == ec::SUCCESS);
    CHECK(again->write(true) == ec::GPIO_NOT_OUTPUT); // back to an input
    CHECK_FALSE(again->read().second);
}

TEST_CASE("gpio pins stop when their channel is closed") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, 4);
    auto tx = get_tx_channel(params, 0).second;
    const auto rx = get_rx_channel(params, 0).second;
    REQUIRE((tx != nullptr && rx != nullptr));

    const auto control = tx->get_control();
    auto pin = control->get_gpio(0).second;
    const auto group = control->get_gpio_group({1, 2}).second;
    const auto other = rx->get_control()->get_gpio(3).second;
    REQUIRE((pin != nullptr && group != nullptr && other != nullptr));
    REQUIRE(pin->set_output(true) == ec::SUCCESS);
    REQUIRE(group->set_output_all(true) == ec::SUCCESS);
    REQUIRE(other->set_output(true) == ec::SUCCESS);

    tx.reset();
    CHECK_FALSE(pin->is_valid());
    CHECK_FALSE(group->is_valid());
    CHECK(pin->write(false) == ec::CHANNEL_CLOSED);
    CHECK(pin->set_output(true) == ec::CHANNEL_CLOSED);
    CHECK(pin->read().first == ec::CHANNEL_CLOSED);
    CHECK(group->read_all().first == ec::CHANNEL_CLOSED);
    CHECK(control->get_gpio(1).first == ec::CHANNEL_CLOSED);
    CHECK(control->has_gpio()); // the SDR still does

    // those of others go on
    CHECK(other->is_valid());
    CHECK(other->read() == std::pair{ec::SUCCESS, true});
    CHECK(get_used(params) == nums{3});

    // letting go of the old one must not free it for whoever took it since
    const auto taken = rx->get_control()->get_gpio(0).second;
    REQUIRE(taken != nullptr);
    CHECK_FALSE(taken->read().second);
    REQUIRE(taken->set_output(true) == ec::SUCCESS);
    pin.reset();
    CHECK(get_used(params) == nums{0, 3});
    CHECK(taken->read() == std::pair{ec::SUCCESS, true});

    // the next user of the channel gets a control of its own
    const auto next = get_tx_channel(params, 0).second;
    REQUIRE(next != nullptr);
    CHECK(next->get_control() != control);
    CHECK(next->get_control()->get_gpio(1).first == ec::SUCCESS);
}

TEST_CASE("gpio of a pipe") {
    temp_dir dir;
    use_virtual(dir);
    params::pipe_init_params pipe_params;
    pipe_params.source_params = init_sdr(dir, 2);
    pipe_params.rx_chan_num = 2;
    auto pipe = open_pipe(pipe_params).second;
    REQUIRE(pipe != nullptr);
    CHECK(pipe->has_gpio());
    CHECK(pipe->get_control() == pipe->get_rx_channels()[1]->get_control());

    const auto pin = pipe->get_control()->get_gpio(1).second;
    REQUIRE(pin != nullptr);
    auto channel = pipe->get_rx_channels()[0];
    pipe.reset();
    CHECK(pin->set_output(true) == ec::SUCCESS); // the channel keeps the pipe open
    channel.reset();
    CHECK(pin->write(false) == ec::CHANNEL_CLOSED);
}

TEST_CASE("gpio group") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, 32);
    const auto channel = get_rx_channel(params, 0).second;
    REQUIRE(channel != nullptr);
    const auto control = channel->get_control();
    const auto single = control->get_gpio(5).second;
    REQUIRE(single != nullptr);

    using levels = std::vector<bool>;
    CHECK(control->get_gpio_group({}).first == ec::INVALID_ARGUMENT);
    CHECK(control->get_gpio_group({1, 2, 1}).first == ec::INVALID_ARGUMENT);
    CHECK(control->get_gpio_group({1, 32}).first == ec::INVALID_GPIO);
    CHECK(control->get_gpio_group({4, 5}).first == ec::GPIO_IN_USE);
    CHECK(get_used(params) == nums{5}); // all or nothing

    auto [err, group] = control->get_gpio_group({31, 0, 7});
    REQUIRE(err == ec::SUCCESS);
    CHECK(group->get_pins() == nums{31, 0, 7});
    CHECK(group->set_output(0, true) == ec::SUCCESS);
    CHECK(group->write_all(true) == ec::GPIO_NOT_OUTPUT);
    CHECK(group->read_all() == std::pair{ec::SUCCESS, levels{false, true, false}}); // unchanged
    CHECK(group->set_output_all(false) == ec::SUCCESS);
    CHECK(group->read_all() == std::pair{ec::SUCCESS, levels{false, false, false}});
    CHECK(group->write_levels({true, false, true}) == ec::SUCCESS);
    CHECK(group->read_all() == std::pair{ec::SUCCESS, levels{true, false, true}});
    CHECK(group->write_levels({true}) == ec::INVALID_ARGUMENT);
    CHECK(group->write(31, false) == ec::SUCCESS);
    CHECK(group->read(31) == std::pair{ec::SUCCESS, false});
    CHECK(group->read(7) == std::pair{ec::SUCCESS, true});
    CHECK(group->write(5, true) == ec::INVALID_GPIO); // belongs to someone else
    CHECK(group->write(1000, true) == ec::INVALID_GPIO);
    CHECK(group->set_input(7) == ec::SUCCESS);
    CHECK(group->write(7, true) == ec::GPIO_NOT_OUTPUT);
    CHECK(group->set_input_all() == ec::SUCCESS);
    CHECK_FALSE(single->read().second);

    group.reset();
    CHECK(get_used(params) == nums{5});
}

TEST_CASE("sdr without gpio") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, 0);
    CHECK_FALSE(get_connected()[0].is_gpio_capable);
    const auto channel = get_tx_channel(params, 0).second;
    REQUIRE(channel != nullptr);
    CHECK_FALSE(channel->has_gpio());
    CHECK(channel->get_control()->get_gpio_pins().empty());
    CHECK(channel->get_control()->get_gpio(0).first == ec::GPIO_UNAVAILABLE);
    CHECK(channel->get_control()->get_gpio_group({0}).first == ec::GPIO_UNAVAILABLE);
}

TEST_CASE("number of virtual gpio pins") {
    temp_dir dir;
    use_virtual(dir, R"(, "USE_CONFIG_MSDRS": true, "VIRTUAL_MSDRS": [{"NAME": "json", "GPIO_PIN_NUM": 3}])");

    params::msdr_params params;
    REQUIRE(params::msdr_params::from_str("name=str;gpio_pin_num=8", params) == ec::SUCCESS);
    CHECK(params.gpio_pin_num == 8);
    CHECK(params::msdr_params::from_str("gpio_pin_num=33", params) == ec::INVALID_ARGUMENT);
    CHECK(params::msdr_params::from_str("gpio_pin_num=-1", params) == ec::INVALID_ARGUMENT);

    REQUIRE(get_connected().size() == 1);
    CHECK(get_connected()[0].gpio_pin_num == 3);

    params.gpio_pin_num = 33;
    CHECK(init(1, params) == ec::SDR_INIT_FAILURE);
    CHECK_THROWS_AS(go::msdr(nlohmann::json::parse(R"({"GPIO_PIN_NUM": -1})")), mantis::runtime_error);
    CHECK(go::msdr(params, 1, 1, 5).get_params().gpio_pin_num == 5);
    CHECK_FALSE(go::msdr(params, 1, 1).get_params().is_gpio_capable);
}

TEST_CASE("gpio of a disconnected or released sdr") {
    params::msdr_params params;
    auto msdr = std::make_unique<go::msdr>(params, 1, 1, 4);
    go::msdr_control control(msdr->get_gpio_bank());
    const auto pin = control.get_gpio(0).second;
    REQUIRE(pin != nullptr);
    REQUIRE(pin->set_output(true) == ec::SUCCESS);

    SECTION("disconnected") {
        msdr->invalidate();
        CHECK_FALSE(pin->is_valid());
    }
    SECTION("released") { msdr.reset(); }
    CHECK(pin->write(false) == ec::INVALID_SDR);
    CHECK(pin->read().first == ec::INVALID_SDR);
}

TEST_CASE("gpio from many threads") {
    temp_dir dir;
    use_virtual(dir);
    const auto params = init_sdr(dir, 8);
    std::atomic<size_t> owners{0}, taken{0}, wrong{0};

    // everyone wants pin 0, and also has a pin of its own
    const auto work = [&](size_t num) {
        for (size_t i = 0; i < 300; i++) {
            const auto channel = num < 2 ? get_tx_channel(params, num).second->get_control()
                                         : get_rx_channel(params, num - 2).second->get_control();
            (void)channel; // closed right away, so nothing can be taken
            wrong += channel->get_gpio(num + 1).first != ec::CHANNEL_CLOSED;
        }
        const auto tx = num < 2 ? get_tx_channel(params, num).second : nullptr;
        const auto rx = num < 2 ? nullptr : get_rx_channel(params, num - 2).second;
        const auto control = tx != nullptr ? tx->get_control() : rx->get_control();
        const auto own = control->get_gpio(num + 1).second;
        wrong += own->set_output(false) != ec::SUCCESS;
        for (size_t i = 0; i < 2000; i++) {
            const bool level = i % 2 == 0;
            wrong += own->write(level) != ec::SUCCESS || own->read().second != level;
            if (const auto shared = control->get_gpio(0).second; shared != nullptr) {
                wrong += ++owners != 1;
                taken++;
                owners--;
            }
        }
    };
    std::vector<std::thread> threads;
    for (size_t num = 0; num < 4; num++) {
        threads.emplace_back(work, num);
    }
    for (auto& thread : threads) {
        thread.join();
    }
    CHECK(wrong == 0);
    CHECK(taken > 0);
    CHECK(get_used(params).empty());
}
