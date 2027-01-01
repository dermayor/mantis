#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/general.h>
#include <mantis/mantis.h>

using namespace mantis;

TEST_CASE("default sample format is usable") { CHECK(utils::get_sample_size() == 8); }

TEST_CASE("default config file is optional") {
    temp_dir dir;
    unsetenv("MANTIS_CONFIG_FILE");
    setenv("HOME", (dir / "").c_str(), 1);
    CHECK_NOTHROW(get_connected());
}

TEST_CASE("explicit config file is not") {
    temp_dir dir;
    setenv("MANTIS_CONFIG_FILE", (dir / "missing.json").c_str(), 1);
    CHECK_THROWS_AS(get_connected(), mantis::runtime_error);
}

TEST_CASE("bad configs are rejected") {
    temp_dir dir;
    for (const char* json :
         {"{", "[]", R"({"ALLOW_VIRTUAL": "yes"})", R"({"CPU_SAMPLE_FORMAT": "32fc"})", R"({"SOCKET_TYPE": 3})",
          R"({"MONITOR_THREAD_SLEEP_TIME": 0})", R"({"DEFAULT_VIRTUAL_TX_MODE": "file"})",
          R"({"DEFAULT_VIRTUAL_PORT": 0})", R"({"DEFAULT_TIMEOUT": 0})", R"({"DEFAULT_TIMEOUT": -1})",
          R"({"DEFAULT_TIMEOUT": "1"})", R"({"DEFAULT_TIMEOUT": true})", R"({"DEFAULT_TIMEOUT": 1e999})"}) {
        INFO(json);
        use_config(dir, json);
        CHECK_THROWS_AS(get_connected(), mantis::runtime_error);
        CHECK(config::SOCKET_TYPE == 2); // nothing is applied if anything is invalid
        CHECK(config::CPU_SAMPLE_FORMAT == "fc32");
        CHECK(config::DEFAULT_TIMEOUT == 0.1);
    }
}

//! check that receiving without any data takes expected seconds. extra is added to the config
static void check_default_timeout(const std::string& extra, double expected) {
    temp_dir dir;
    use_virtual(dir, R"(, "DEFAULT_VIRTUAL_RX_MODE": "SOCKET", "DEFAULT_VIRTUAL_HOST": "127.0.0.1")" + extra);
    params::msdr_params params;
    params.name = "sdr";
    params.rx_channel_count = 3;
    params.socket_params.port = get_free_port();
    REQUIRE(init(1, params) == errors::error_code::SUCCESS);
    const auto channel = get_rx_channel(params, 0).second;
    REQUIRE(channel != nullptr);
    params::pipe_init_params pipe_params;
    pipe_params.source_params = params;
    pipe_params.rx_chan_num = 2;
    const auto pipe = open_pipe(pipe_params).second;
    REQUIRE(pipe != nullptr);

    char data[2][8]{}; // no one sends anything, so receiving takes exactly the timeout
    const auto measure = [&](bool use_pipe, std::optional<double> timeout) {
        go::mrx_metadata md{.timeout = timeout};
        const auto begin = std::chrono::steady_clock::now();
        CHECK((use_pipe ? pipe->receive({data[0], data[1]}, 8, 1, md) : channel->receive(data[0], 8, 1, md)) == 0);
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    };
    for (const bool use_pipe : {false, true}) {
        CAPTURE(use_pipe);
        const double by_default = measure(use_pipe, std::nullopt);
        CHECK(by_default >= expected - 0.01);
        CHECK(by_default < expected + 0.25);
        CHECK(measure(use_pipe, 0.01) < 0.09); // the one of the call wins
    }
}

TEST_CASE("default timeout") { check_default_timeout("", 0.1); }

TEST_CASE("default timeout from the config") { check_default_timeout(R"(, "DEFAULT_TIMEOUT": 0.4)", 0.4); }
