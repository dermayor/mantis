#include <catch2/catch_test_macros.hpp>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/lib/classes/metadata/async_mtx_metadata.h>
#include <mantis/lib/classes/metadata/mrx_metadata.h>
#include <mantis/lib/errors/async_mtx_metadata_errors.h>
#include <mantis/lib/errors/error_codes.h>
#include <mantis/lib/errors/mrx_metadata_errors.h>

using namespace mantis;
using metadata_errors::async_mtx_metadata_error_codes;
using metadata_errors::mrx_metadata_error_codes;

TEST_CASE("every error code has a message") {
    const int last = static_cast<int>(errors::error_code::ALREADY_STREAMING);
    for (int code = 0; code <= last; code++) {
        INFO(code);
        CHECK(errors::mantis_errno(static_cast<errors::error_code>(code)).find("Unknown") == std::string::npos);
    }
}

TEST_CASE("unknown codes don't throw") {
    CHECK_NOTHROW(errors::mantis_errno(static_cast<errors::error_code>(9999)));
    CHECK_NOTHROW(metadata_errors::mantis_errno(static_cast<mrx_metadata_error_codes>(0x1234)));
    CHECK_NOTHROW(metadata_errors::mantis_errno(static_cast<async_mtx_metadata_error_codes>(0x1000)));
    CHECK_NOTHROW(metadata_errors::mantis_errno(static_cast<async_mtx_metadata_error_codes>(0)));
}

TEST_CASE("masked async codes are split") {
    const auto message = metadata_errors::mantis_errno(static_cast<async_mtx_metadata_error_codes>(0x2 | 0x8));
    CHECK(message.find("Underflow") != std::string::npos);
    CHECK(message.find("Late") != std::string::npos);
}

TEST_CASE("metadata is initialized") {
    CHECK(go::mrx_metadata{}.code == mrx_metadata_error_codes::NO_ERROR);
    CHECK(go::async_mtx_metadata{}.channel == 0);
    CHECK_FALSE(go::async_mtx_metadata{}.has_time_spec);
}

TEST_CASE("mantis::runtime_error is a std::runtime_error") {
    try {
        throw mantis::runtime_error("message");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()) == "message");
    }
}
