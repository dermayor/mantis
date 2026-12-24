/**
 * @file
 * @brief checks multi channel support on a real SDR with at least 2 rx channels, using the timestamps of the samples to
 * find out if any were lost. Takes about 20 seconds.
 *
 * Only receives, unless --tx is passed, in which case zeros are transmitted with minimum gain.
 */
#include <boost/program_options.hpp>
#include <chrono>
#include <cmath>
#include <iostream>
#include <mantis/detail/utilities/general.h>
#include <mantis/mantis.h>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace po = boost::program_options;
using namespace std::chrono_literals;
using mantis::errors;
using rx_code = mantis::metadata_errors::mrx_metadata_error_codes;

static constexpr size_t BLOCK = 4096; // samples per receive
static constexpr auto STEP_TIME = 3s;

static int failures = 0;

static void report(const std::string& name, bool passed, const std::string& details = "") {
    std::cout << (passed ? "[ OK ] " : "[FAIL] ") << name << (details.empty() ? "" : ": " + details) << std::endl;
    failures += !passed;
}

struct rx_result {
    size_t samples = 0;
    double lost_ms = 0; // time between the end of a block and the start of the next one
    size_t errors = 0;  // overflows, timeouts, etc...

    [[nodiscard]] bool is_clean() const { return this->samples > 0 && this->errors == 0 && this->lost_ms < 1e-3; }
    [[nodiscard]] std::string to_string() const {
        return std::to_string(this->samples) + " samples, " + std::to_string(this->lost_ms) + " ms lost, " +
               std::to_string(this->errors) + " errors";
    }
};

/**
 * @brief receive for a while, comparing the time of each block to when the last one ended
 * @param receive called with the metadata, returns number of samples received
 */
template <typename Func>
static rx_result measure(double rate, std::chrono::steady_clock::duration duration, Func receive) {
    rx_result result;
    mantis::go::mrx_metadata metadata{.timeout = 1};
    std::optional<mantis::time_tag> expected;
    const auto end = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < end) {
        metadata.has_time_spec = false; // otherwise one shot receives are scheduled for the time of the last one
        const size_t received = receive(metadata);
        result.samples += received;
        if (metadata.code != rx_code::NO_ERROR) {
            result.errors++;
        }
        if (received == 0 || !metadata.has_time_spec) {
            continue;
        }
        if (expected.has_value()) {
            // timestamps are rounded, so differences smaller than a sample mean nothing
            const double gap = (metadata.time_spec - *expected).get_real_secs();
            result.lost_ms += gap * rate > 0.5 ? gap * 1e3 : 0;
        }
        expected = metadata.time_spec + mantis::time_tag(0, static_cast<double>(received) / rate);
    }
    return result;
}

static void print_ports(const mantis::params::msdr_params& params) {
    const auto usage = mantis::get_channel_usage(params).second;
    std::cout << "       ports:";
    for (size_t i = 0; i < usage.tx.size(); i++) {
        std::cout << " TX" << i << "=" << mantis::to_string(usage.tx[i]);
    }
    for (size_t i = 0; i < usage.rx.size(); i++) {
        std::cout << " RX" << i << "=" << mantis::to_string(usage.rx[i]);
    }
    std::cout << std::endl;
}

//! open a pipe, returns nullptr if it failed
static mantis::go::mpipe::sptr open(const std::string& name, const mantis::params::msdr_params& params, size_t tx,
                                    size_t rx) {
    mantis::params::pipe_init_params pipe_params;
    pipe_params.source_params = params;
    pipe_params.tx_chan_num = tx;
    pipe_params.rx_chan_num = rx;
    const auto [err, pipe] = mantis::open_pipe(pipe_params);
    report("open " + name, errors::succeeded(err), errors::mantis_errno(err));
    if (pipe != nullptr) {
        print_ports(params);
    }
    return pipe;
}

static rx_result measure_pipe(mantis::go::mpipe& pipe, double rate, size_t sample_size) {
    std::vector<std::vector<char>> data(pipe.get_rx_channels().size(), std::vector<char>(BLOCK * sample_size));
    std::vector<char*> buffs;
    for (auto& buff : data) {
        buffs.push_back(buff.data());
    }
    const double actual = pipe.set_rx_rate(rate).front();
    if (const auto err = pipe.start(); !errors::succeeded(err)) {
        return {.errors = 1};
    }
    const auto result =
        measure(actual, STEP_TIME, [&](auto& metadata) { return pipe.receive(buffs, sample_size, BLOCK, metadata); });
    pipe.stop();
    return result;
}

//! transmit zeros for a while, on all tx channels of the pipe
static void check_tx(const std::string& name, mantis::go::mpipe& pipe, double rate, size_t sample_size) {
    pipe.set_tx_rate(rate);
    pipe.set_tx_gain(0);
    const std::vector<char> zeros(BLOCK * sample_size);
    const std::vector<const char*> buffs(pipe.get_tx_channels().size(), zeros.data());
    mantis::go::mtx_metadata metadata{.start_of_burst = true, .end_of_burst = false};
    metadata.timeout = 1;
    size_t sent = 0;
    const auto end = std::chrono::steady_clock::now() + STEP_TIME;
    while (std::chrono::steady_clock::now() < end) {
        sent += pipe.send(buffs, sample_size, BLOCK, metadata);
    }
    metadata.end_of_burst = true;
    pipe.send(buffs, sample_size, 0, metadata);

    size_t problems = 0;
    mantis::go::async_mtx_metadata message;
    while (errors::succeeded(pipe.recv_async_message(message, 0.2))) {
        problems += message.code != mantis::metadata_errors::async_mtx_metadata_error_codes::BURST_ACK;
    }
    report(name, sent > 0 && problems == 0,
           std::to_string(sent) + " samples, " + std::to_string(problems) + " underflows/errors");
}

int main(int argc, char** argv) {
    std::string args;
    double rate = 0;
    bool tx = false;
    po::options_description desc("Check multi channel support on a real SDR");
    auto add = desc.add_options();
    add("help,h", "produce help message");
    add("args,a", po::value(&args)->default_value(""), "device args, key=val pairs separated by ';'");
    add("rate", po::value(&rate)->default_value(1e6, "1e6"), "sample rate [Sps]. Lower it if there are overflows");
    add("tx", po::bool_switch(&tx), "also check tx. Transmits zeros with 0 gain, terminate the tx ports");
    po::variables_map vm;
    try {
        po::store(po::parse_command_line(argc, argv, desc), vm);
        po::notify(vm);
    } catch (const po::error& e) {
        std::cerr << e.what() << "\n";
        return EXIT_FAILURE;
    }
    if (vm.count("help") > 0) {
        std::cout << desc;
        return EXIT_SUCCESS;
    }

    mantis::params::msdr_params params;
    if (!errors::succeeded(mantis::params::msdr_params::from_str(args, params))) {
        std::cerr << "Invalid args\n";
        return EXIT_FAILURE;
    }
    if (const auto err = mantis::init(1, params); !errors::succeeded(err)) {
        std::cerr << "Could not init SDR: " << errors::mantis_errno(err) << "\n";
        return EXIT_FAILURE;
    }
    const auto sdr = mantis::get_connected().front();
    if (sdr.is_virtual) {
        std::cerr << "This is a virtual SDR, a real one is needed\n";
        return EXIT_FAILURE;
    }
    std::cout << "Checking " << sdr.type << " " << sdr.serial << ", " << sdr.tx_channel_num << " tx and "
              << sdr.rx_channel_num << " rx channels\n";
    if (sdr.rx_channel_num < 2) {
        std::cerr << "At least 2 rx channels are needed\n";
        return EXIT_FAILURE;
    }
    const size_t sample_size = mantis::utils::get_sample_size();

    { // single channel, first with a request for every block and then continuously
        const auto [err, channel] = mantis::get_rx_channel(params, 0);
        report("take rx 0", errors::succeeded(err), errors::mantis_errno(err));
        if (channel == nullptr) {
            return EXIT_FAILURE;
        }
        const double actual = channel->set_rate(rate);
        std::vector<char> buff(BLOCK * sample_size);
        const auto receive = [&](auto& metadata) {
            return channel->receive(buff.data(), sample_size, BLOCK, metadata);
        };
        std::cout << "[INFO] without start(), samples are expected to be lost: "
                  << measure(actual, 1s, receive).to_string() << std::endl;

        report("start", errors::succeeded(channel->start()));
        const auto continuous = measure(actual, STEP_TIME, receive);
        report("continuous rx", continuous.is_clean(), continuous.to_string());

        // taking other channels must not disturb this one. On a b200 the other rx channel can't be taken
        const bool shared_lo = sdr.type == "b200";
        rx_result result;
        std::thread thread([&]() { result = measure(actual, STEP_TIME, receive); });
        std::this_thread::sleep_for(500ms);
        {
            const auto [other_err, other] = mantis::get_rx_channel(params, 1);
            report(shared_lo ? "rx 1 is refused, as it shares an lo" : "take rx 1 while rx 0 is streaming",
                   other_err == (shared_lo ? errors::error_code::SHARED_LO_IN_USE : errors::error_code::SUCCESS),
                   errors::mantis_errno(other_err));
            if (sdr.tx_channel_num > 0) {
                const auto pipe = open("1 tx pipe while rx 0 is streaming", params, 1, 0);
                std::this_thread::sleep_for(500ms);
            }
        }
        thread.join();
        report("rx 0 wasn't disturbed", result.is_clean(), result.to_string());
        channel->stop();
    }

    if (const auto pipe = open("2 rx pipe", params, 0, 2)) {
        const auto result = measure_pipe(*pipe, rate, sample_size);
        report("continuous rx from 2 channels", result.is_clean(), result.to_string());
    }
    if (sdr.tx_channel_num > 0) {
        if (const auto pipe = open("1 tx + 2 rx pipe", params, 1, 2)) {
            const auto result = measure_pipe(*pipe, rate, sample_size);
            report("continuous rx from 2 channels, with tx open", result.is_clean(), result.to_string());
            if (tx) {
                check_tx("tx zeros, 1 channel", *pipe, rate, sample_size);
            }
        }
    }
    if (sdr.tx_channel_num > 1) {
        if (const auto pipe = open("2 tx + 1 rx pipe", params, 2, 1)) {
            const auto result = measure_pipe(*pipe, rate, sample_size);
            report("continuous rx from 1 channel, with 2 tx open", result.is_clean(), result.to_string());
            if (tx) {
                check_tx("tx zeros, 2 channels", *pipe, rate, sample_size);
            }
        }
    }

    std::cout << (failures == 0 ? "Everything passed" : std::to_string(failures) + " checks failed") << std::endl;
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
