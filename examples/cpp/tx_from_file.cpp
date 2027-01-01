#include <atomic>
#include <boost/program_options.hpp>
#include <chrono>
#include <cmath>
#include <complex>
#include <csignal>
#include <fstream>
#include <iostream>
#include <mantis/mantis.h>
#include <thread>
#include <vector>

#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/general.h>
#include <mantis/detail/utilities/prints.h> // This should NOT be included by third party users

namespace po = boost::program_options;

static constexpr size_t TX_BUFF_SIZE = 96000; // should be divisible by both 8 and 16
static constexpr double threshold = 1e-6;

//! set on Ctrl-C
static std::atomic<bool> stop{false};

static std::string program_description = "Transmit samples from file at specified TX params.";

#define PASSES_THRESHOLD(a, b) (std::abs((a) - (b)) < threshold)

//! send may time out before sending everything. returns false if the channel is invalid
static bool send_all(const mantis::go::mtx_channel::sptr& channel, const char* data, size_t sample_size,
                     size_t num_samples, mantis::go::mtx_metadata& metadata) {
    while (num_samples > 0 && !stop) {
        if (!channel->is_valid()) [[unlikely]] {
            mantis::utils::perror("SDR healthcheck Failed, channel invalid. Shutting Down...");
            return false;
        }
        const size_t sent = channel->send(data, sample_size, num_samples, metadata);
        if (sent == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        data += sent * sample_size;
        num_samples -= sent;
    }
    return true;
}

//! let the sdr know that we're done on purpose, otherwise it's an underflow
static void end_burst(const mantis::go::mtx_channel::sptr& channel, size_t sample_size,
                      mantis::go::mtx_metadata& metadata) {
    const std::complex<double> nothing{};
    metadata.end_of_burst = true;
    channel->send(reinterpret_cast<const char*>(&nothing), sample_size, 0, metadata);
}

int main(int argc, char** argv) {
    po::options_description desc(program_description + "\nOptions");
    desc.add_options()("help,h", "produce help message")("filename", po::value<std::string>()->required(),
                                                         "REQUIRED. Full path of the file to transmit from")(
        "args", po::value<std::string>(), "device args str")("freq", po::value<double>()->default_value(100e6, "100e6"),
                                                             "Tx freq [Hz], will default to 100MHz")(
        "lo", po::value<double>(), "absolute lo freq [Hz]. By default will allow SDR lib to choose most fitting lo")(
        "rate", po::value<double>()->default_value(10e6, "10e6"), "Tx rate [Sps], will default to 10 MSps")(
        "gain", po::value<double>()->default_value(0.0), "Tx gain")(
        "master_clock_rate,mcr", po::value<std::string>(),
        "master clock rate; can also be passed in args as master_clock_rate. This argument takes precedence")(
        "channel", po::value<size_t>()->default_value(0), "channel num")(
        "reps", po::value<size_t>()->default_value(1), "file reps - default 1")("repeat",
                                                                                "repeat for infinity, overrides reps");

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
    std::ifstream file(vm["filename"].as<std::string>(), std::ios::in | std::ios::binary);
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
    auto [err, tx_channel] = mantis::get_tx_channel(params, channel);
    if (!mantis::errors::succeeded(err)) {
        mantis::utils::perror("Failed to Acquire Channel: " + mantis::errors::mantis_errno(err));
        return EXIT_FAILURE;
    }

    /// configure channel
    double ac_freq = tx_channel->set_freq(freq, lo);
    if (!PASSES_THRESHOLD(ac_freq, freq)) {
        mantis::utils::pwarn("Couldn't set freq to: " + std::to_string(freq) +
                             ". Actual freq: " + std::to_string(ac_freq) + " Hz");
    }

    double ac_gain = tx_channel->set_gain(gain);
    if (!PASSES_THRESHOLD(ac_gain, gain)) {
        mantis::utils::pwarn("Couldn't set gain to: " + std::to_string(gain) +
                             ". Actual gain: " + std::to_string(ac_gain) + " dB");
    }

    double ac_rate = tx_channel->set_rate(rate);
    if (!PASSES_THRESHOLD(ac_rate, rate)) {
        mantis::utils::pwarn("Couldn't set rate to: " + std::to_string(rate) +
                             ". Actual rate: " + std::to_string(ac_rate) + " Hz");
    }

    std::vector<char> tx_buff(TX_BUFF_SIZE);

    const size_t sample_size = mantis::utils::get_sample_size();

    mantis::go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = false};

    size_t reps = vm["reps"].as<size_t>();

    mantis::utils::pinfo("++++++Begin TX+++++");
    bool repeat = vm.count("repeat");
    while (!stop && (repeat || reps-- > 0)) {
        size_t total_samples = 0;
        while (!stop &&
               (file.read(tx_buff.data(), static_cast<std::streamsize>(tx_buff.size())) || file.gcount() > 0)) {
            const size_t sample_num = file.gcount() / sample_size; // last read is usually smaller than the buffer
            total_samples += sample_num;
            if (!send_all(tx_channel, tx_buff.data(), sample_size, sample_num, tx_md)) {
                return EXIT_FAILURE;
            }
        }
        if (total_samples == 0 && !stop) {
            mantis::utils::perror("No samples in file");
            return EXIT_FAILURE;
        }
        std::cout << "+" << std::flush;
        file.clear();
        file.seekg(0, std::ios::beg);
    }
    end_burst(tx_channel, sample_size, tx_md);
    std::cout << "\n";

    mantis::utils::pinfo("Done");
    return EXIT_SUCCESS;
}
