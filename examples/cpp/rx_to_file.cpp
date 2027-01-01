#include <atomic>
#include <boost/program_options.hpp>
#include <chrono>
#include <cmath>
#include <csignal>
#include <fstream>
#include <iostream>
#include <mantis/mantis.h>
#include <vector>

#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/general.h>
#include <mantis/detail/utilities/prints.h> // This should NOT be included by third party users

namespace po = boost::program_options;

static constexpr size_t RX_BUFF_SIZE = 96000; // should be divisible by both 8 and 16
static constexpr double threshold = 1e-6;
static constexpr std::chrono::seconds INDICATOR_SLEEP_TIME{3};

//! set on Ctrl-C
static std::atomic<bool> stop{false};

static std::string program_description = "Receive samples at specified RX params and write to file.";

#define PASSES_THRESHOLD(a, b) (std::abs((a) - (b)) < threshold)

int main(int argc, char** argv) {
    po::options_description desc(program_description + "\nOptions");
    desc.add_options()("help,h", "produce help message")(
        "filename", po::value<std::string>()->required(),
        "REQUIRED. Full path of the file to write to. Opens in overwrite mode")(
        "args", po::value<std::string>(), "device args str")("freq", po::value<double>()->default_value(100e6, "100e6"),
                                                             "Rx freq [Hz], will default to 100MHz")(
        "lo", po::value<double>(), "absolute lo freq [Hz]. By default will allow SDR lib to choose most fitting lo")(
        "rate", po::value<double>()->default_value(10e6, "10e6"), "Rx rate [Sps], will default to 10 MSps")(
        "gain", po::value<double>()->default_value(0.0), "Rx gain")(
        "master_clock_rate,mcr", po::value<std::string>(),
        "master clock rate; can also be passed in args as master_clock_rate. This argument takes precedence")(
        "channel", po::value<size_t>()->default_value(0), "channel num");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);

    if (vm.count("help")) {
        std::cout << desc << "\n";
        return EXIT_SUCCESS;
    }

    po::notify(vm);

    std::signal(SIGINT, [](int) { stop = true; });

    mantis::utils::pversion();

    /// first, try to open file
    std::ofstream file(vm["filename"].as<std::string>(), std::ios::out | std::ios::binary);
    if (!file.is_open()) {
        mantis::utils::perror("Failed to open file: " + vm["filename"].as<std::string>());
        return EXIT_FAILURE;
    }

    /// acquire sdr
    mantis::params::msdr_params params{};
    if (vm.count("args")) {
        if (!mantis::errors::succeeded(mantis::params::msdr_params::from_str(vm["args"].as<std::string>(), params))) {
            throw mantis::runtime_error("Could not parse arg string: " + vm["args"].as<std::string>());
        }
    }

    if (vm.count("master_clock_rate")) {
        params.master_clock_rate = vm["master_clock_rate"].as<std::string>();
    }

    if (const auto init_err = mantis::init(1, params); !mantis::errors::succeeded(init_err)) {
        throw mantis::runtime_error("Could not init relevant SDR: " + mantis::errors::mantis_errno(init_err));
    }

    std::optional<double> lo = (vm.count("lo") ? std::optional<double>{vm["lo"].as<double>()} : std::nullopt);

    double freq = vm["freq"].as<double>();
    double rate = vm["rate"].as<double>();
    double gain = vm["gain"].as<double>();
    size_t channel = vm["channel"].as<size_t>();

    /// try to acquire channel
    auto [err, rx_channel] = mantis::get_rx_channel(params, channel);
    if (!mantis::errors::succeeded(err)) {
        mantis::utils::perror("Failed to Acquire Channel: " + mantis::errors::mantis_errno(err));
        return EXIT_FAILURE;
    }

    /// configure channel
    double ac_freq = rx_channel->set_freq(freq, lo);
    if (!PASSES_THRESHOLD(ac_freq, freq)) {
        mantis::utils::pwarn("Couldn't set freq to: " + std::to_string(freq) +
                             ". Actual freq: " + std::to_string(ac_freq) + " Hz");
    }

    double ac_gain = rx_channel->set_gain(gain);
    if (!PASSES_THRESHOLD(ac_gain, gain)) {
        mantis::utils::pwarn("Couldn't set gain to: " + std::to_string(gain) +
                             ". Actual gain: " + std::to_string(ac_gain) + " dB");
    }

    double ac_rate = rx_channel->set_rate(rate);
    if (!PASSES_THRESHOLD(ac_rate, rate)) {
        mantis::utils::pwarn("Couldn't set rate to: " + std::to_string(rate) +
                             ". Actual rate: " + std::to_string(ac_rate) + " Hz");
    }

    std::vector<char> rx_buff(RX_BUFF_SIZE);

    const size_t sample_size = mantis::utils::get_sample_size();

    mantis::go::mrx_metadata rx_md{.start_of_burst = true};

    mantis::utils::pinfo("++++++Begin RX+++++");
    mantis::utils::pinfo("Quit to stop");

    size_t sample_num = rx_buff.size() / sample_size;

    /// receive continuously, otherwise samples which arrive between calls to receive are lost
    if (const auto start_err = rx_channel->start(); !mantis::errors::succeeded(start_err)) {
        mantis::utils::perror("Failed to start receiving: " + mantis::errors::mantis_errno(start_err));
        return EXIT_FAILURE;
    }

    auto last_indication = std::chrono::steady_clock::now();
    while (!stop) {
        if (!rx_channel->is_valid()) [[unlikely]] {
            mantis::utils::perror("SDR healthcheck Failed, channel invalid. Shutting Down...");
            return EXIT_FAILURE;
        }

        const size_t received = rx_channel->receive(rx_buff.data(), sample_size, sample_num, rx_md);
        file.write(rx_buff.data(), static_cast<std::streamsize>(received * sample_size));

        if (const auto now = std::chrono::steady_clock::now(); now - last_indication >= INDICATOR_SLEEP_TIME) {
            std::cout << "+" << std::flush;
            last_indication = now;
        }
    }
    rx_channel->stop();
    return EXIT_SUCCESS;
}
