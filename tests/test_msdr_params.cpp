#include <catch2/catch_test_macros.hpp>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <sstream>

using namespace mantis;
using params::msdr_params;

TEST_CASE("from_str parses args") {
    msdr_params params;
    REQUIRE(errors::succeeded(msdr_params::from_str("type=b200; name = JonKler;;clock_source=external;", params)));
    CHECK(params.type == "b200");
    CHECK(params.name == "JonKler");
    CHECK(params.clock_source == "external");
}

TEST_CASE("from_str supports custom delimiters") {
    msdr_params params;
    REQUIRE(errors::succeeded(msdr_params::from_str("type=b200::serial=123", params, "::")));
    CHECK(params.type == "b200");
    CHECK(params.serial == "123");
    CHECK(msdr_params::from_str("type=b200", params, "") == errors::error_code::INVALID_ARGUMENT);
}

TEST_CASE("from_str parses virtual params") {
    msdr_params params;
    REQUIRE(errors::succeeded(
        msdr_params::from_str("filename=/tmp/a=b;host=127.0.0.1;port=1234;socket_type=2;tx_channel_count=3", params)));
    CHECK(params.filename == "/tmp/a=b");
    CHECK(params.socket_params.host == "127.0.0.1");
    CHECK(params.socket_params.port == 1234);
    CHECK(params.socket_params.type == SOCK_DGRAM);
    CHECK(params.tx_channel_count == 3);
}

TEST_CASE("from_str rejects malformed args without changing params") {
    for (const char* args : {"type=b200;serial", "type=b200;port=abc", "type=b200;port=70000", "type=b200;port=1x"}) {
        INFO(args);
        msdr_params params;
        CHECK(msdr_params::from_str(args, params) == errors::error_code::INVALID_ARGUMENT);
        CHECK(params.type.empty());
    }
}

TEST_CASE("compare treats empty as wildcard only in specific") {
    msdr_params specific, generic;
    generic.product = "X310";
    CHECK(msdr_params::compare(specific, generic));
    specific.product = "X310";
    CHECK(msdr_params::compare(specific, generic));
    generic.product = "";
    CHECK_FALSE(msdr_params::compare(specific, generic));
}

TEST_CASE("socket compare does not depend on when params were made") {
    params::msocket_params specific, generic;
    generic.port = 7777;
    CHECK(params::msocket_params::compare(specific, generic));
    specific.port = 7778;
    CHECK_FALSE(params::msocket_params::compare(specific, generic));
}

TEST_CASE("params are printed to the given stream") {
    std::ostringstream stream;
    stream << msdr_params{};
    CHECK(stream.str().starts_with("Device Info"));
}
