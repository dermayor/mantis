#include "../engine/stream.h"
#include "../tui/dpdk.h"
#include "../tui/settings.h"
#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/mantis.h>
#include <nlohmann/json.hpp>

using namespace mantis;
using namespace mantis::engine;
using namespace mantis::tui;
using state = stream_stats::state;

static constexpr const char* CONFIG = R"({"ALLOW_VIRTUAL": true, "FORCE_VIRTUAL": true, "CUSTOM": {"b": 1, "a": 2}})";

enum class direction { RX, TX };

//! options for a virtual SDR, in a single direction. The user's file is dir/file, the one of the SDR is virtual_file
static stream_options make_options(const temp_dir& dir, direction dir_, const std::string& virtual_file) {
    stream_options options{.device = scan(virtual_mode::VIRTUAL_ONLY).back(), .rx = {}, .tx = {}};
    options.device.params.filename = virtual_file;
    if (dir_ == direction::RX) {
        options.rx.emplace().filename = dir / "file";
    } else {
        options.tx.emplace().filename = dir / "file";
    }
    return options;
}

//! wait for the stream to end by itself
static stream_stats finish(stream& stream) {
    REQUIRE(wait_until([&]() { return stream.get_stats().current == state::IDLE; }));
    return stream.get_stats();
}

TEST_CASE("tui numbers") {
    CHECK(parse_number("2.4G") == 2.4e9);
    CHECK(parse_number(" 100 k") == 100e3);
    CHECK(parse_number("10M") == 10e6);
    CHECK(parse_number("1e6") == 1e6);
    CHECK(parse_number("0") == 0.0);
    for (const char* bad : {"", "M", "-1", "1x", "nan", "inf", "1 2 x", "1MM"}) {
        CHECK_FALSE(parse_number(bad).has_value());
    }
}

TEST_CASE("tui tx from file") {
    temp_dir dir;
    use_config(dir, CONFIG);
    const std::string content(80000, 'a');
    write_file(dir / "file", content + "abc"); // partial sample is dropped

    stream stream;
    for (int i = 0; i < 3; i++) { // device is released every time
        auto options = make_options(dir, direction::TX, dir / "sdr");
        const auto begin = std::chrono::steady_clock::now();
        options.tx->rate = 100e3;
        REQUIRE(stream.start(options));
        CHECK_FALSE(stream.start(options));
        const auto stats = finish(stream);
        CHECK(stats.error.empty());
        CHECK(stats.is_virtual);
        CHECK(stats.tx->samples == 10000);
        CHECK(stats.tx->progress > 0.99);
        CHECK(std::chrono::steady_clock::now() - begin >= std::chrono::milliseconds(95)); // paced
        CHECK(read_file(dir / "sdr") == content);
        CHECK(get_connected().empty());
    }
}

TEST_CASE("tui rx to file") {
    temp_dir dir;
    use_config(dir, CONFIG);
    write_file(dir / "sdr", std::string(8000, 'a'));

    stream stream;
    auto options = make_options(dir, direction::RX, dir / "sdr");
    options.rx->rate = 100e3;
    REQUIRE(stream.start(options));
    REQUIRE(wait_until([&]() { return stream.get_stats().rx->samples > 10000; }));
    stream.request_stop();
    const auto stats = finish(stream);
    CHECK(stats.error.empty());
    CHECK(read_file(dir / "file").size() == stats.rx->bytes);
    CHECK(stats.rx->samples < 100000);
}

TEST_CASE("tui repeats, and stops while waiting for a peer") {
    temp_dir dir;
    use_config(dir, CONFIG);
    write_file(dir / "file", std::string(800, 'a'));

    stream stream;
    auto options = make_options(dir, direction::TX, dir / "sdr");
    options.tx->repeat = true;
    REQUIRE(stream.start(options));
    REQUIRE(wait_until([&]() { return stream.get_stats().tx->samples > 1000; }));
    stream.request_stop();
    CHECK(finish(stream).error.empty());

    options.device.params.filename = "";
    config::DEFAULT_VIRTUAL_TX_MODE = "SOCKET";
    config::SOCKET_TYPE = SOCK_STREAM;
    config::DEFAULT_VIRTUAL_HOST = "127.0.0.1";
    config::DEFAULT_VIRTUAL_PORT = get_free_port();
    REQUIRE(stream.start(options));
    REQUIRE(wait_until([&]() { return stream.get_stats().current == state::RUNNING; }));
    stream.request_stop();
    CHECK(finish(stream).tx->samples == 0);
}

TEST_CASE("tui stream failures") {
    temp_dir dir;
    use_config(dir, CONFIG);
    stream stream;
    const auto get_error = [&](const stream_options& options) {
        REQUIRE(stream.start(options));
        const auto error = finish(stream).error;
        CHECK(get_connected().empty());
        return error;
    };
    auto options = make_options(dir, direction::TX, dir / "sdr");
    CHECK_FALSE(get_error(options).empty()); // no such file
    write_file(options.tx->filename, "abc");
    CHECK_FALSE(get_error(options).empty()); // no samples

    // would overwrite the user's file with itself
    write_file(options.tx->filename, std::string(800, 'a'));
    options.device.params.filename = dir / "./file";
    CHECK_FALSE(get_error(options).empty());
    options = make_options(dir, direction::RX, dir / "./file");
    CHECK_FALSE(get_error(options).empty());
    CHECK(read_file(options.rx->filename).size() == 800);

    options.rx->filename = dir / "missing/file";
    CHECK_FALSE(get_error(options).empty());
}

TEST_CASE("tui never replaces hardware with virtual") {
    temp_dir dir;
    use_config(dir, CONFIG);
    write_file(dir / "file", std::string(800, 'a'));

    stream stream;
    stream_options options{.device = {}, .rx = {}, .tx = tx_options{.filename = dir / "file"}};
    options.device.params.serial = "no such device";
    REQUIRE(stream.start(options));
    CHECK_FALSE(finish(stream).error.empty());
    CHECK(get_connected().empty());
    CHECK(config::ALLOW_VIRTUAL); // restored
    CHECK(config::FORCE_VIRTUAL);
}

TEST_CASE("tui settings") {
    temp_dir dir;
    use_config(dir, CONFIG);
    const std::string path = dir / "config.json";
    auto values = load_settings(path);
    const auto get = [&](const std::string& name) -> setting& {
        for (auto& value : values) {
            if (value.name == name) {
                return value;
            }
        }
        throw std::runtime_error(name);
    };
    CHECK(get("ALLOW_VIRTUAL").flag);
    CHECK(get("SOCKET_TYPE").text == "2");

    CHECK(get("DEFAULT_TIMEOUT").text == "0.1");

    get("DEFAULT_TIMEOUT").text = "0.25";
    get("SOCKET_TYPE").text = "1";
    get("BASE_FILENAME").text = "base \"quoted\"";
    save_settings(values, path);
    CHECK(config::SOCKET_TYPE == 1);
    CHECK(config::DEFAULT_TIMEOUT == 0.25);
    const auto saved = nlohmann::ordered_json::parse(read_file(path));
    CHECK(saved["BASE_FILENAME"] == "base \"quoted\"");
    CHECK(saved["CUSTOM"].dump() == R"({"b":1,"a":2})"); // unknown fields are kept
    CHECK(saved.begin().key() == "ALLOW_VIRTUAL");

    const auto before = read_file(path);
    for (const char* bad : {"", "x", "1.5", "7"}) {
        get("SOCKET_TYPE").text = bad;
        CHECK_THROWS_AS(save_settings(values, path), mantis::runtime_error);
    }
    get("SOCKET_TYPE").text = "1";
    for (const char* bad : {"", "x", "0", "-1", "inf", "nan", "0.1s", "true"}) {
        get("DEFAULT_TIMEOUT").text = bad;
        CHECK_THROWS_AS(save_settings(values, path), mantis::runtime_error);
    }
    get("DEFAULT_TIMEOUT").text = "2"; // doesn't need a decimal point
    CHECK(read_file(path) == before);
    CHECK(config::DEFAULT_TIMEOUT == 0.25);
    CHECK(config::SOCKET_TYPE == 1);

    get("SOCKET_TYPE").text = "2";
    save_settings(values, dir / "new/config.json"); // doesn't have to exist
    CHECK(load_settings(dir / "new/config.json").size() == values.size());

    write_file(path, "{broken");
    CHECK_THROWS_AS(save_settings(values, path), mantis::runtime_error); // don't destroy it
    CHECK(read_file(path) == "{broken");
}

TEST_CASE("tui dpdk") {
    const auto cards = parse_cards("0000:01:00.0\tenp1s0\tixgbe\tfree\tcan be used\n"
                                   "0000:02:00.0\t\tvfio-pci\tready\tused by DPDK\nsome error\n");
    REQUIRE(cards.size() == 2);
    CHECK(cards[0].interface == "enp1s0");
    CHECK(cards[1].interface.empty());
    CHECK(cards[1].state == "ready");

    // whatever is typed in the ui must reach the script as is, instead of being run
    temp_dir dir;
    write_file(dir / "a script.sh", "printf '%s|' \"$@\"; echo problem >&2");
    const std::string evil = "1.2.3.4'; touch " + (dir / "evil") + " #$(touch " + (dir / "evil") + ")";
    auto command = make_command(dir / "a script.sh", {"--ip", evil});
    if (command.starts_with("sudo ")) {
        command.erase(0, 5);
    }
    REQUIRE(std::system(("{ " + command + "; } > " + (dir / "out")).c_str()) == 0);
    CHECK(read_file(dir / "out") == "--ip|" + evil + "|problem\n");
    CHECK_FALSE(std::filesystem::exists(dir / "evil"));
#ifdef __linux__
    CHECK(find_script("configure_dpdk.sh").has_value());
#endif
    CHECK_FALSE(find_script("missing.sh").has_value());
}

TEST_CASE("tui channels") {
    CHECK(parse_channels("0") == std::vector<size_t>{0});
    CHECK(parse_channels("1, 0") == std::vector<size_t>{1, 0});
    for (const char* bad : {"", ",", "0,", "0,0", "-1", "0.5", "a"}) {
        CHECK_FALSE(parse_channels(bad).has_value());
    }
    CHECK(get_rx_files("/a/b.fc32", {3}) == std::vector<std::string>{"/a/b.fc32"});
    CHECK(get_rx_files("/a/b.fc32", {0, 1}) == std::vector<std::string>{"/a/b_ch0.fc32", "/a/b_ch1.fc32"});
}

TEST_CASE("tui rx from several channels") {
    temp_dir dir;
    use_config(dir, CONFIG);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));

    stream stream;
    auto options = make_options(dir, direction::RX, dir / "sdr");
    options.rx->channels = {0, 1};
    REQUIRE(stream.start(options));
    REQUIRE(wait_until([&]() { return stream.get_stats().rx->samples > 0; }));
    CHECK(stream.get_stats().ports.rx == std::vector{channel_usage::PIPE, channel_usage::PIPE});
    stream.request_stop();
    const auto stats = finish(stream);
    CHECK(stats.error.empty());
    CHECK(stats.rx->bytes == stats.rx->samples * 16);
    CHECK(read_file(dir / "file_ch0") == std::string(stats.rx->samples * 8, 'a'));
    CHECK(read_file(dir / "file_ch1") == std::string(stats.rx->samples * 8, 'b'));
}

TEST_CASE("tui tx on several channels") {
    temp_dir dir;
    use_config(dir, CONFIG);
    const std::string content(8000, 'a');
    write_file(dir / "file", content);

    stream stream;
    auto options = make_options(dir, direction::TX, dir / "sdr");
    options.tx->channels = {0, 1};
    REQUIRE(stream.start(options));
    CHECK(finish(stream).error.empty());
    CHECK(read_file(dir / "sdr_tx_channel_0") == content);
    CHECK(read_file(dir / "sdr_tx_channel_1") == content);
}
