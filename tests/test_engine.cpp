#include "../engine/stream.h"
#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <complex>
#include <cstring>
#include <mantis/mantis.h>

using namespace mantis;
using namespace mantis::engine;
using state = stream_stats::state;

//! a virtual SDR which uses a file, with this many channels in each direction
static device make_device(const std::string& filename, int channels, const std::string& type = "virtual") {
    device device{.params = {}, .is_virtual = true};
    device.params.name = "test";
    device.params.type = type;
    device.params.filename = filename;
    device.params.tx_channel_count = channels;
    device.params.rx_channel_count = channels;
    return device;
}

//! wait for the stream to end by itself
static stream_stats finish(stream& stream) {
    REQUIRE(wait_until([&]() { return stream.get_stats().current == state::IDLE; }));
    return stream.get_stats();
}

static stream_stats stop(stream& stream) {
    stream.request_stop();
    return finish(stream);
}

TEST_CASE("engine formats numbers the way it reads them") {
    CHECK(format_number(2.4e9) == "2.4G");
    CHECK(format_number(100e3) == "100k");
    CHECK(format_number(0) == "0");
    CHECK(format_number(-12.5) == "-12.5");
    for (const double value : {1.0, 999.0, 1e3, 433.92e6, 30.72e6, 1234567.0, 10e9}) {
        CHECK(parse_number(format_number(value)) == value);
    }
}

TEST_CASE("engine receives and transmits in one pipe") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));
    const std::string content(80000, 'c');
    write_file(dir / "send", content);

    stream stream;
    stream_options options{.device = make_device(dir / "sdr", 2), .rx = {}, .tx = {}};
    options.rx = {.channels = {0, 1}, .rate = 200e3, .filename = dir / "received", .max_bytes = {}};
    options.tx = {.channels = {1}, .rate = 100e3, .filename = dir / "send"};
    REQUIRE(stream.start(options));

    // tx is done by itself, while rx goes on
    REQUIRE(wait_until([&]() { return stream.get_stats().tx->finished; }));
    CHECK(stream.get_stats().current == state::RUNNING);
    CHECK(stream.get_stats().ports.rx == std::vector{channel_usage::PIPE, channel_usage::PIPE});
    CHECK(stream.get_stats().ports.tx == std::vector{channel_usage::FREE, channel_usage::PIPE});
    const auto stats = stop(stream);
    CHECK(stats.error.empty());
    CHECK_FALSE(stats.rx->finished);
    CHECK(stats.rx->rate == 200e3);
    CHECK(stats.tx->rate == 100e3);
    CHECK(stats.tx->samples == 10000);
    CHECK(read_file(dir / "sdr_tx_channel_1") == content);
    CHECK(read_file(dir / "received_ch0") == std::string(stats.rx->samples * 8, 'a'));
    CHECK(read_file(dir / "received_ch1") == std::string(stats.rx->samples * 8, 'b'));
    CHECK(get_connected().empty());
}

TEST_CASE("engine stops at the size limit") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));

    stream stream;
    stream_options options{.device = make_device(dir / "sdr", 2), .rx = {}, .tx = {}};
    options.rx = {.channels = {0, 1}, .rate = 1e6, .filename = dir / "received", .max_bytes = 100007};
    REQUIRE(stream.start(options));
    const auto stats = finish(stream);
    CHECK(stats.error.empty());
    CHECK(stats.rx->finished);
    CHECK(stats.rx->progress == 1.0);
    CHECK(stats.rx->bytes == 100000); // of both files together, whole samples only
    CHECK(read_file(dir / "received_ch0").size() == 50000);
    CHECK(read_file(dir / "received_ch1").size() == 50000);
}

TEST_CASE("engine transmits cw until stopped") {
    temp_dir dir;
    use_virtual(dir);
    stream stream;
    stream_options options{.device = make_device(dir / "sdr", 1), .rx = {}, .tx = {}};
    options.tx = {.rate = 100e3, .filename = "", .cw = true};
    REQUIRE(stream.start(options));
    REQUIRE(wait_until([&]() { return stream.get_stats().tx->samples > 10000; }));
    const auto stats = stop(stream);
    CHECK(stats.error.empty());
    CHECK(stats.tx->level == 0);
    CHECK_FALSE(stats.tx->finished);

    const auto sent = read_file(dir / "sdr");
    REQUIRE(sent.size() == stats.tx->bytes);
    std::complex<float> last;
    std::memcpy(&last, sent.data() + sent.size() - sizeof(last), sizeof(last));
    CHECK(last == std::complex<float>{1, 0});
}

TEST_CASE("engine streams share an SDR") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1", std::string(8000, 'b'));
    const auto device = make_device(dir / "sdr", 2);
    const auto receive = [&](size_t channel) {
        stream_options options{.device = device, .rx = {}, .tx = {}};
        options.rx = {.channels = {channel}, .filename = dir / ("received" + std::to_string(channel)), .max_bytes = {}};
        return options;
    };

    stream first, second, third;
    REQUIRE(first.start(receive(0)));
    REQUIRE(second.start(receive(1)));
    REQUIRE(wait_until([&]() { return first.get_stats().rx->samples > 0 && second.get_stats().rx->samples > 0; }));
    CHECK(get_connected().size() == 1);

    // a failure doesn't disturb the others
    REQUIRE(third.start(receive(0)));
    CHECK(finish(third).error.find("already issued") != std::string::npos);

    // and neither does the end of the one that opened the SDR
    CHECK(stop(first).error.empty());
    const auto before = second.get_stats().rx->samples;
    CHECK(wait_until([&]() { return second.get_stats().rx->samples > before; }));
    CHECK(get_connected().size() == 1);

    REQUIRE(first.start(receive(0))); // the channel is free again
    REQUIRE(wait_until([&]() { return first.get_stats().rx->samples > 0; }));
    CHECK(stop(second).error.empty());
    CHECK(stop(first).error.empty());
    CHECK(get_connected().empty());
}

TEST_CASE("engine opens and closes a shared SDR from many threads") {
    temp_dir dir;
    use_virtual(dir);
    for (int channel = 0; channel < 4; channel++) {
        write_file(dir / ("sdr_rx_channel_" + std::to_string(channel)), std::string(8000, 'a'));
    }
    std::vector<std::unique_ptr<stream>> streams;
    for (int i = 0; i < 4; i++) {
        streams.push_back(std::make_unique<stream>());
    }
    for (int round = 0; round < 25; round++) {
        for (size_t i = 0; i < streams.size(); i++) {
            stream_options options{.device = make_device(dir / "sdr", 4), .rx = {}, .tx = {}};
            options.rx = {.channels = {i}, .filename = dir / ("out" + std::to_string(i)), .max_bytes = 8};
            REQUIRE(streams[i]->start(options));
        }
        for (auto& stream : streams) {
            const auto stats = finish(*stream);
            CHECK(stats.error.empty());
            CHECK(stats.rx->finished);
        }
        CHECK(get_connected().empty());
    }
}

TEST_CASE("engine failures end both directions") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0", std::string(8000, 'a'));
    write_file(dir / "received", "precious");

    stream stream;
    stream_options options{.device = make_device(dir / "sdr", 2), .rx = {}, .tx = {}};
    options.rx = {.filename = dir / "received", .max_bytes = {}};
    options.tx = {.filename = dir / "missing"};
    REQUIRE(stream.start(options));
    CHECK(finish(stream).error.find("missing") != std::string::npos);
    CHECK(read_file(dir / "received") == "precious"); // nothing is overwritten if tx can't work

    options.tx->filename = options.rx->filename;
    REQUIRE(stream.start(options));
    CHECK_FALSE(finish(stream).error.empty());
    CHECK(read_file(dir / "received") == "precious");

    write_file(dir / "tiny", "abc");
    options.tx->filename = dir / "tiny";
    REQUIRE(stream.start(options));
    CHECK(finish(stream).error.find("No samples") != std::string::npos);
    CHECK(get_connected().empty());

    REQUIRE(stream.start({.device = make_device(dir / "sdr", 2), .rx = {}, .tx = {}}));
    CHECK_FALSE(finish(stream).error.empty());
}

TEST_CASE("engine tells which channels of a b200 are dead") {
    temp_dir dir;
    use_virtual(dir);
    stream stream;
    stream_options options{.device = make_device(dir / "sdr", 2, "b200"), .rx = {}, .tx = {}};
    options.rx = {.channels = {0, 1}, .filename = dir / "received", .max_bytes = {}};
    options.tx = {.channels = {0}, .filename = "", .cw = true};
    REQUIRE(stream.start(options));
    REQUIRE(wait_until([&]() { return stream.get_stats().current == state::RUNNING; }));
    const auto stats = stop(stream);
    CHECK(stats.error.empty());
    CHECK(stats.dead_tx == std::vector<size_t>{1});
    CHECK(stats.dead_rx.empty());
}
