#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <mantis/lib/classes/time_tag.h>

using Catch::Approx;
using mantis::time_tag;
using namespace std::chrono_literals;

TEST_CASE("time_tag defaults to zero") {
    time_tag tag;
    CHECK(tag.get_full_secs() == 0);
    CHECK(tag.get_frac_secs() == 0.0);
}

TEST_CASE("time_tag normalizes fractions") {
    CHECK(time_tag(1, 1.5) == time_tag(2, 0.5));
    CHECK(time_tag(1, -0.25) == time_tag(0, 0.75));
    CHECK(time_tag(0, -1.0) == time_tag(-1));
    CHECK(time_tag(0, -1e-20).get_frac_secs() < 1.0);
}

TEST_CASE("time_tag arithmetic carries") {
    CHECK(time_tag(1, 0.75) + time_tag(2, 0.5) == time_tag(4, 0.25));
    CHECK(time_tag(3, 0.25) - time_tag(1, 0.75) == time_tag(1, 0.5));
    CHECK((time_tag(1) - time_tag(1, 0.5)).get_real_secs() == Approx(-0.5));

    time_tag tag(1, 0.75);
    tag += 500ms;
    CHECK(tag == time_tag(2, 0.25));
    tag -= 500ms;
    CHECK(tag == time_tag(1, 0.75));
}

TEST_CASE("time_tag from chrono") {
    CHECK(time_tag(1500ms) == time_tag(1, 0.5));
    CHECK(time_tag(-500ms) == time_tag(-1, 0.5));
    CHECK(time_tag(2h) == time_tag(7200));
}

TEST_CASE("time_tag comparison") {
    CHECK(time_tag(1, 0.5) < time_tag(2, 0.25));
    CHECK(time_tag(1, 0.5) > time_tag(1, 0.25));
    CHECK(time_tag(1, 0.5) != time_tag(1, 0.25));
}
