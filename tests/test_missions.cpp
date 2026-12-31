#include "../engine/missions.h"
#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/mantis.h>
#include <nlohmann/json.hpp>

using namespace mantis;
using namespace mantis::engine;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using state = stream_stats::state;

#define CHECK_FAILS(expression, text)                                                                                  \
    CHECK_THROWS_MATCHES(expression, mantis::runtime_error, MessageMatches(ContainsSubstring(text)))

static constexpr const char* EXAMPLE = R"({
  "version": 1,
  "sdrs": [
    {"name": "files", "virtual": true, "type": "b200", "tx_channels": 2, "rx_channels": 2, "filename": "/tmp/a.fc32"},
    {"name": "socket", "virtual": true, "host": "127.0.0.1", "port": 1234, "udp": true}
  ],
  "missions": [
    {"name": "both", "sdr": "files",
     "rx": {"channels": [0, 1], "freq": 100e6, "rate": 2e6, "gain": 30, "file": "/tmp/b.fc32", "max_size": 10e9},
     "tx": {"channels": [1], "freq": 2.4e9, "rate": 1e6, "gain": -3.5, "source": "file", "file": "/tmp/c", "repeat": true}},
    {"name": "cw", "sdr": "socket", "tx": {"channels": [0], "freq": 1, "rate": 1, "gain": 0, "source": "cw"}},
    {"name": "endless", "sdr": "socket",
     "rx": {"channels": [0], "freq": 1, "rate": 1, "gain": 0, "file": "x", "max_size": null}}
  ]
})";

//! an SDR which reads and writes dir/sdr, with this many channels in each direction
static virtual_sdr make_sdr(const temp_dir& dir, int channels, const std::string& name = "sdr") {
    return {.name = name, .tx_channels = channels, .rx_channels = channels, .filename = dir / name};
}

static mission make_rx(const std::string& name, size_t channel, const std::string& file) {
    mission mission{.name = name, .sdr = "sdr", .rx = {}, .tx = {}};
    mission.rx = {.channels = {channel}, .filename = file, .max_bytes = {}};
    return mission;
}

static mission make_cw(const std::string& name, size_t channel) {
    mission mission{.name = name, .sdr = "sdr", .rx = {}, .tx = {}};
    mission.tx = {.channels = {channel}, .filename = "", .cw = true};
    return mission;
}

static void wait_for_end(const mission_manager& manager) {
    REQUIRE(wait_until([&]() { return !manager.is_any_active(); }));
}

TEST_CASE("missions are read and written") {
    const auto data = parse_missions(EXAMPLE);
    REQUIRE(data.sdrs.size() == 2);
    CHECK(data.sdrs[0] ==
          virtual_sdr{.name = "files", .type = "b200", .tx_channels = 2, .rx_channels = 2, .filename = "/tmp/a.fc32"});
    CHECK(data.sdrs[1] == virtual_sdr{.name = "socket", .port = 1234, .udp = true});
    REQUIRE(data.missions.size() == 3);
    const auto& both = data.missions[0];
    CHECK(both.rx->channels == std::vector<size_t>{0, 1});
    CHECK(both.rx->max_bytes == 10'000'000'000);
    CHECK(both.tx->gain == -3.5);
    CHECK(both.tx->repeat);
    CHECK_FALSE(both.tx->cw);
    CHECK(data.missions[1].tx->cw);
    CHECK_FALSE(data.missions[1].rx.has_value());
    CHECK_FALSE(data.missions[2].rx->max_bytes.has_value());

    const auto saved = dump_missions(data);
    CHECK(dump_missions(parse_missions(saved)) == saved);
    CHECK(nlohmann::json::parse(saved)["sdrs"][0]["virtual"] == true);
}

TEST_CASE("invalid missions are rejected") {
    using json = nlohmann::json;
    const auto change = [](const std::string& pointer, const json& value) {
        auto data = json::parse(EXAMPLE);
        data[json::json_pointer(pointer)] = value;
        return data.dump();
    };
    CHECK_NOTHROW(parse_missions(change("/missions/0/name", "other")));

    CHECK_FAILS(parse_missions("{broken"), "json");
    CHECK_FAILS(parse_missions("[]"), "object");
    CHECK_FAILS(parse_missions(R"({"sdrs": []})"), "version");
    CHECK_FAILS(parse_missions(change("/version", 2)), "version 2");
    CHECK_FAILS(parse_missions(change("/sdrs/0/virtual", false)), "real one");
    CHECK_FAILS(parse_missions(change("/sdrs/0/type", "x300")), "unknown type");
    CHECK_FAILS(parse_missions(change("/sdrs/0/rx_channels", 3)), "more than 2");
    CHECK_FAILS(parse_missions(change("/sdrs/1/port", 0)), "address and a port");
    CHECK_FAILS(parse_missions(change("/sdrs/1/port", "1234")), "invalid port");
    CHECK_FAILS(parse_missions(change("/sdrs/1/port", 70000)), "invalid port");
    CHECK_FAILS(parse_missions(change("/sdrs/1/name", "files")), "already is");
    CHECK_FAILS(parse_missions(change("/missions/1/name", "both")), "already is");
    CHECK_FAILS(parse_missions(change("/missions/1/name", " ")), "needs a name");
    CHECK_FAILS(parse_missions(change("/missions/1/sdr", "gone")), "doesn't exist");
    CHECK_FAILS(parse_missions(change("/missions/1/tx", nullptr)), "receive or transmit");
    CHECK_FAILS(parse_missions(change("/missions/0/typo", 1)), "typo");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/channels", json::array({0, 0}))), "twice");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/channels", json::array({2}))), "SDR has 2");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/channels", json::array({-1}))), "invalid channels");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/channels", json::array())), "at least one");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/file", "")), "file to receive");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/max_size", 5)), "too small");
    CHECK_FAILS(parse_missions(change("/missions/0/rx/max_size", -5)), "max_size");
    CHECK_FAILS(parse_missions(change("/missions/0/tx/source", "noise")), "source");
    CHECK_FAILS(parse_missions(change("/missions/0/tx/rate", 0)), "rate");
    CHECK_FAILS(parse_missions(change("/missions/0/tx/repeat", 1)), "repeat");
}

TEST_CASE("missions path") {
    unsetenv("MANTIS_MISSIONS_FILE");
    setenv("HOME", "/home/test", 1);
#ifdef __APPLE__
    CHECK(get_missions_path() == "/home/test/Library/Application Support/mantis/missions.json");
#else
    unsetenv("XDG_DATA_HOME");
    CHECK(get_missions_path() == "/home/test/.local/share/mantis/missions.json");
    setenv("XDG_DATA_HOME", "relative", 1);
    CHECK(get_missions_path() == "/home/test/.local/share/mantis/missions.json");
    setenv("XDG_DATA_HOME", "/data", 1);
    CHECK(get_missions_path() == "/data/mantis/missions.json");
#endif
    setenv("MANTIS_MISSIONS_FILE", "/tmp/m.json", 1);
    CHECK(get_missions_path() == "/tmp/m.json");
}

TEST_CASE("missions are edited and saved") {
    temp_dir dir;
    use_virtual(dir);
    const std::string path = dir / "new/missions.json";
    mission_manager manager(path);
    CHECK(manager.get_missions().empty());
    CHECK_FALSE(std::filesystem::exists(path)); // only created by a change

    manager.set_sdr("", make_sdr(dir, 1));
    manager.set_mission("", make_rx("a", 0, dir / "a"));
    manager.set_mission("", make_rx("b", 0, dir / "b"));
    CHECK_FAILS(manager.set_mission("", make_rx("a", 0, dir / "c")), "already is");
    CHECK_FAILS(manager.set_mission("b", make_rx("a", 0, dir / "c")), "already is");
    CHECK_FAILS(manager.set_mission("gone", make_rx("c", 0, dir / "c")), "no mission");
    CHECK_FAILS(manager.set_mission("b", make_rx("b", 1, dir / "c")), "channel 1");
    CHECK_FAILS(manager.remove_sdr("sdr"), "uses this SDR");
    CHECK(manager.find_mission("b")->rx->filename == dir / "b");

    // the missions follow a renamed SDR, and stay valid
    auto sdr = make_sdr(dir, 2);
    sdr.name = "renamed";
    manager.set_sdr("sdr", sdr);
    CHECK(manager.find_mission("a")->sdr == "renamed");
    auto renamed = *manager.find_mission("b");
    renamed.name = "c";
    renamed.rx->channels = {1};
    manager.set_mission("b", renamed);
    sdr.rx_channels = 1;
    CHECK_FAILS(manager.set_sdr("renamed", sdr), "channel 1");
    manager.remove_mission("a");

    const mission_manager loaded(path);
    REQUIRE(loaded.get_missions().size() == 1);
    CHECK(loaded.get_missions()[0].name == "c");
    CHECK(loaded.get_sdrs() == manager.get_sdrs());
}

TEST_CASE("a damaged missions file is left alone") {
    temp_dir dir;
    use_virtual(dir);
    for (const std::string content : {"{broken", R"({"version": 99, "future": true})", ""}) {
        write_file(dir / "missions.json", content);
        CHECK_FAILS(mission_manager(dir / "missions.json"), "missions.json");
        CHECK(read_file(dir / "missions.json") == content);
    }
}

TEST_CASE("missions run at the same time") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));
    mission_manager manager(dir / "missions.json");
    manager.set_sdr("", make_sdr(dir, 2));
    manager.set_mission("", make_rx("first", 0, dir / "a"));
    manager.set_mission("", make_rx("second", 1, dir / "b"));
    manager.set_mission("", make_cw("beacon", 1));
    manager.set_mission("", make_rx("same channel", 0, dir / "c"));
    manager.set_mission("", make_cw("free", 0));
    auto pipe = make_rx("pipe", 0, dir / "d");
    pipe.rx->channels = {0, 1};
    manager.set_mission("", pipe);

    for (const char* name : {"first", "second", "beacon"}) {
        manager.start(name);
    }
    REQUIRE(wait_until([&]() {
        return manager.get_stats("first").rx->samples > 0 && manager.get_stats("second").rx->samples > 0 &&
               manager.get_stats("beacon").tx->samples > 0;
    }));
    CHECK(get_connected().size() == 1);

    CHECK_FAILS(manager.start("first"), "already running");
    CHECK_FAILS(manager.start("same channel"), "RX 0 of \"sdr\" is used by \"first\"");
    CHECK_FAILS(manager.start("pipe"), "is used by");
    CHECK_FAILS(manager.start("gone"), "no mission");

    // nothing may change below a running mission
    CHECK_FAILS(manager.set_mission("first", make_rx("first", 0, dir / "x")), "Stop");
    CHECK_FAILS(manager.remove_mission("first"), "Stop");
    CHECK_FAILS(manager.set_sdr("sdr", make_sdr(dir, 3)), "Stop");

    manager.stop("first");
    REQUIRE(wait_until([&]() { return !manager.is_active("first"); }));
    CHECK(manager.is_active("second"));
    CHECK_NOTHROW(manager.start("same channel"));
    REQUIRE(wait_until([&]() { return manager.get_stats("same channel").rx->samples > 0; }));
    manager.stop_all();
    wait_for_end(manager);
    for (const char* name : {"first", "second", "beacon", "same channel"}) {
        CHECK(manager.get_stats(name).error.empty());
    }
    CHECK(get_connected().empty());
}

TEST_CASE("missions don't write to the same file") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));
    mission_manager manager(dir / "missions.json");
    manager.set_sdr("", make_sdr(dir, 2));
    manager.set_mission("", make_rx("first", 0, dir / "a"));
    manager.set_mission("", make_rx("second", 1, dir / "./a"));
    manager.set_mission("", make_cw("beacon", 1));
    manager.set_mission("", make_rx("third", 1, dir / "sdr_tx_channel_1"));

    manager.start("first");
    CHECK_FAILS(manager.start("second"), "already writes to");
    manager.start("beacon"); // the file of the virtual SDR counts as well
    CHECK_FAILS(manager.start("third"), "already writes to");
}

TEST_CASE("starting a mission tells which files it overwrites") {
    temp_dir dir;
    use_virtual(dir);
    mission_manager manager(dir / "missions.json");
    manager.set_sdr("", make_sdr(dir, 2));
    auto mission = make_cw("a", 1);
    mission.rx = {.channels = {0, 1}, .filename = dir / "out.fc32", .max_bytes = 800};
    manager.set_mission("", mission);
    CHECK(manager.get_overwritten_files("a").empty());

    write_file(dir / "out_ch1.fc32", "old");
    write_file(dir / "sdr_tx_channel_1", "old");
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a')); // only read
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'a'));
    CHECK(manager.get_overwritten_files("a").size() == 2);

    manager.start("a");
    REQUIRE(wait_until([&]() {
        const auto stats = manager.get_stats("a");
        return stats.rx->finished && stats.tx->samples > 0;
    }));
    manager.stop("a");
    wait_for_end(manager);
    CHECK(read_file(dir / "sdr_tx_channel_1").size() > 3); // so we do know the name that the SDR uses
    CHECK(manager.get_overwritten_files("a").empty());     // ours by now
    CHECK(mission_manager(dir / "missions.json").get_overwritten_files("a").size() == 3);
}

TEST_CASE("missions of a b200 follow its rules") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));
    mission_manager manager(dir / "missions.json");
    auto sdr = make_sdr(dir, 2);
    sdr.type = "b200";
    manager.set_sdr("", sdr);
    manager.set_mission("", make_rx("first", 0, dir / "a"));
    manager.set_mission("", make_rx("second", 1, dir / "b"));
    manager.set_mission("", make_cw("beacon", 0));

    manager.start("first");
    REQUIRE(wait_until([&]() { return manager.get_stats("first").rx->samples > 0; }));
    manager.start("beacon"); // 1 tx + 1 rx are independent
    manager.start("second"); // shares its LO with the first
    REQUIRE(wait_until([&]() { return !manager.is_active("second"); }));
    CHECK_THAT(manager.get_stats("second").error, ContainsSubstring("LO"));
    REQUIRE(wait_until([&]() { return manager.get_stats("beacon").tx->samples > 0; }));
    CHECK(manager.is_active("first"));
}

TEST_CASE("missions can loop back through a socket") {
    temp_dir dir;
    use_virtual(dir);
    std::string content;
    for (int i = 0; i < 8000; i++) {
        content += static_cast<char>(i % 251);
    }
    write_file(dir / "send", content);
    mission_manager manager(dir / "missions.json");
    manager.set_sdr("", {.name = "sdr", .port = get_free_port()});
    auto mission = make_rx("loop", 0, dir / "received");
    mission.rx->max_bytes = content.size();
    mission.tx = {.filename = dir / "send"};
    manager.set_mission("", mission);
    manager.start("loop");
    wait_for_end(manager); // by itself, as both directions finish
    CHECK(manager.get_stats("loop").error.empty());
    CHECK(read_file(dir / "received") == content);
}
