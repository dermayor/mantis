//! what mantis tells UHD about DPDK, on the fake usrp. Nothing here starts DPDK, or proves that it works on a real one
#include "fake_uhd/fake_usrp.h"
#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/mantis.h>

using namespace mantis;
using namespace mantis::driver_impl::uhd_i;
using ec = errors::error_code;

//! a config file, a fake device, and everything that DPDK needs unless it is taken away
static void set_up(const temp_dir& dir, const char* type, const std::string& config = "") {
    use_config(dir, R"({"ALLOW_VIRTUAL": true)" + config + "}");
    setenv("MANTIS_FAKE_USRP", type, 1);
    setenv("MANTIS_FAKE_DPDK", "1", 1);
    hugepages_dir = dir / "hugepages";
    for (const auto* size : {"hugepages-2048kB", "hugepages-1048576kB"}) {
        std::filesystem::create_directories(hugepages_dir + "/" + size);
        for (const auto* file : {"/nr_hugepages", "/free_hugepages"}) {
            write_file(hugepages_dir + "/" + size + file, size[10] == '2' ? "512\n" : "0\n");
        }
    }
}

static params::msdr_params make_params(const std::string& args) {
    params::msdr_params params;
    REQUIRE(params::msdr_params::from_str(args, params) == ec::SUCCESS);
    return params;
}

static constexpr const char* ENABLED = R"(, "USE_DPDK": true)";

TEST_CASE("dpdk is off by default") {
    temp_dir dir;
    set_up(dir, "x300");
    CHECK_FALSE(mantis::get_dpdk_status().enabled);
    CHECK_FALSE(find(make_params("addr=192.168.40.2")).at(0).uses_dpdk);
    // UHD would turn it on for any value
    CHECK_FALSE(fake::last_find.has_key("use_dpdk"));
    REQUIRE(init(1, {}) == ec::SUCCESS);
    CHECK_FALSE(fake::usrp::get()->address.has_key("use_dpdk"));
    CHECK_FALSE(get_connected().at(0).uses_dpdk);
}

TEST_CASE("dpdk can be turned off for a single sdr") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    REQUIRE(init(1, make_params("addr=192.168.40.2;use_dpdk=0")) == ec::SUCCESS);
    CHECK_FALSE(fake::last_find.has_key("use_dpdk"));
    CHECK_FALSE(fake::usrp::get()->address.has_key("use_dpdk"));
}

TEST_CASE("dpdk is ignored by usb devices") {
    temp_dir dir;
    set_up(dir, "b200", ENABLED);
    hugepages_dir = dir / "missing"; // not even needed
    CHECK_FALSE(find({}).at(0).uses_dpdk);
    REQUIRE(init(1, make_params("use_dpdk=1")) == ec::SUCCESS);
    CHECK_FALSE(fake::usrp::get()->address.has_key("use_dpdk"));
    CHECK(get_tx_channel(make_params("use_dpdk=1"), 0).first == ec::SUCCESS); // doesn't affect which sdr it is
}

TEST_CASE("dpdk status") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    auto status = mantis::get_dpdk_status();
    CHECK(status.enabled);
    CHECK(status.uhd_supported);
    CHECK(status.hugepages_mb == 1024);
    CHECK(status.built == !status.version.empty());
    CHECK(status.is_usable() == status.built);

    hugepages_dir = dir / "missing";
    unsetenv("MANTIS_FAKE_DPDK");
    status = mantis::get_dpdk_status();
    CHECK(status.hugepages_mb == 0);
    CHECK_FALSE(status.uhd_supported);
    CHECK_FALSE(status.is_usable());
}

//! whatever is missing, init must fail instead of using normal networking or a virtual SDR
static void check_unavailable() {
    CHECK(init(1, {}) == ec::DPDK_UNAVAILABLE);
    CHECK(init(1, make_params("addr=192.168.40.2")) == ec::DPDK_UNAVAILABLE);
    CHECK(init(1, make_params("addr=192.168.40.9")) == ec::DPDK_UNAVAILABLE);
    CHECK(get_connected().empty());
    CHECK(init(1, make_params("use_dpdk=0")) == ec::SUCCESS);
}

TEST_CASE("dpdk without hugepages is an error") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    hugepages_dir = dir / "missing";
    check_unavailable();
}

TEST_CASE("dpdk without free hugepages is an error") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    write_file(hugepages_dir + "/hugepages-2048kB/free_hugepages", "0\n"); // starting it anyway may never return
    check_unavailable();
}

TEST_CASE("uhd without dpdk is an error") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    unsetenv("MANTIS_FAKE_DPDK");
    check_unavailable();
}

TEST_CASE("invalid use_dpdk") {
    temp_dir dir;
    set_up(dir, "x300");
    params::msdr_params params;
    CHECK(params::msdr_params::from_str("use_dpdk=yes", params) == ec::INVALID_ARGUMENT);
    params.use_dpdk = "yes";
    CHECK(init(1, params) == ec::INVALID_ARGUMENT);
    CHECK_THROWS_AS(find(params), mantis::runtime_error);
}

TEST_CASE("which devices support dpdk") {
    const auto check = [](const std::string& address) { return supports_dpdk(uhd::device_addr_t(address)); };
    for (const auto* address :
         {"type=x300", "type=x4xx,product=x410", "type=n3xx,product=n310", "type=e3xx,product=e320"}) {
        INFO(address);
        CHECK(check(address));
    }
    for (const auto* address :
         {"type=b200", "type=x300,resource=RIO0", "type=e3xx,product=e310_sg3", "type=usrp2", ""}) {
        INFO(address);
        CHECK_FALSE(check(address));
    }
}

#ifdef MANTIS_TEST_DPDK

TEST_CASE("dpdk is passed on to uhd") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    const auto params = make_params("addr=192.168.40.2;second_addr=192.168.30.2;mgmt_addr=10.0.0.2");
    CHECK(find(params).at(0).uses_dpdk);
    CHECK(fake::last_find["use_dpdk"] == "1");
    CHECK(fake::last_find["mgmt_addr"] == "10.0.0.2");
    REQUIRE(init(1, params) == ec::SUCCESS);
    const auto address = fake::usrp::get()->address;
    CHECK(address["use_dpdk"] == "1");
    CHECK(address["addr"] == "192.168.40.2");
    CHECK(address["second_addr"] == "192.168.30.2");
    CHECK(address["mgmt_addr"] == "10.0.0.2");
    CHECK(get_connected().at(0).uses_dpdk);
    CHECK(get_rx_channel(params, 0).first == ec::SUCCESS);

    // now it is us who use them
    write_file(hugepages_dir + "/hugepages-2048kB/free_hugepages", "0\n");
    CHECK(mantis::get_dpdk_status().is_usable());
}

TEST_CASE("dpdk doesn't search without an address") {
    temp_dir dir;
    set_up(dir, "x300");
    CHECK(find(make_params("use_dpdk=1")).at(0).uses_dpdk);
    CHECK_FALSE(fake::last_find.has_key("use_dpdk"));
    REQUIRE(init(1, make_params("use_dpdk=1")) == ec::SUCCESS);
    CHECK(fake::usrp::get()->address["use_dpdk"] == "1");
}

TEST_CASE("no virtual sdr instead of one that doesn't answer over dpdk") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    CHECK(init(1, make_params("addr=192.168.40.9")) == ec::NO_SDRS_FOUND);
    CHECK(init(1, make_params("addr=192.168.40.9;use_dpdk=0")) == ec::SUCCESS); // virtual, as always
}

#else

TEST_CASE("dpdk needs a build with dpdk") {
    temp_dir dir;
    set_up(dir, "x300", ENABLED);
    CHECK(init(1, {}) == ec::DPDK_UNAVAILABLE);
}

#endif
