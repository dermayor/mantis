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
    for (const char* json : {"{", "[]", R"({"ALLOW_VIRTUAL": "yes"})", R"({"CPU_SAMPLE_FORMAT": "32fc"})",
                             R"({"SOCKET_TYPE": 3})", R"({"MONITOR_THREAD_SLEEP_TIME": 0})",
                             R"({"DEFAULT_VIRTUAL_TX_MODE": "file"})", R"({"DEFAULT_VIRTUAL_PORT": 0})"}) {
        INFO(json);
        use_config(dir, json);
        CHECK_THROWS_AS(get_connected(), mantis::runtime_error);
        CHECK(config::SOCKET_TYPE == 2); // nothing is applied if anything is invalid
        CHECK(config::CPU_SAMPLE_FORMAT == "fc32");
    }
}
