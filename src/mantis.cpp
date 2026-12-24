#include <algorithm>
#include <atomic>
#include <boost/program_options.hpp>
#include <chrono>
#include <cmath>
#include <complex>
#include <csignal>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/general.h>
#include <mantis/detail/utilities/prints.h>
#include <mantis/mantis.h>
#include <optional>
#include <thread>
#include <vector>

namespace po = boost::program_options;

static constexpr size_t BUFF_SIZE = 96000; // bytes. must be divisible by both 8 and 16
static constexpr double threshold = 1e-6;
static constexpr std::chrono::milliseconds NOTHING_SENT_SLEEP_TIME{10};

static std::string program_description = "Mantis Bin. Use --help/-h for options.";

//! set by SIGINT/SIGTERM, so that we can end the burst and flush files before exiting
static std::atomic<bool> stop{false};

struct options {
    std::string args;
    std::string filename;
    std::string mcr;
    std::optional<double> lo;

    size_t channel_num{};
    size_t reps{};
    size_t num_samples{};

    double gain{};
    double rate{};
    double freq{};

    bool find{};
    bool tx_from_file{};
    bool rx_to_file{};
    bool cw{};
    bool version{};
    bool repeat{};
    bool drivers_list{};
    bool dpdk_status{};
};

static void warn_if_different(const std::string& name, double requested, double actual, const std::string& unit) {
    if (std::abs(requested - actual) >= threshold) {
        mantis::utils::pwarn("Couldn't set " + name + " to: " + std::to_string(requested) + ". Actual " + name + ": " +
                             std::to_string(actual) + " " + unit);
    }
}

template <typename ChannelSptr> static void configure_channel(const ChannelSptr& channel, const options& opts) {
    warn_if_different("freq", opts.freq, channel->set_freq(opts.freq, opts.lo), "Hz");
    warn_if_different("gain", opts.gain, channel->set_gain(opts.gain), "dB");
    warn_if_different("rate", opts.rate, channel->set_rate(opts.rate), "Sps");
}

//! send everything, as send may time out before doing so. returns false if the channel is invalid
static bool send_all(const mantis::go::mtx_channel::sptr& channel, const char* data, size_t sample_size,
                     size_t num_samples, mantis::go::mtx_metadata& metadata) {
    while (num_samples > 0 && !stop) {
        if (!channel->is_valid()) [[unlikely]] {
            mantis::utils::perror("SDR healthcheck Failed, channel invalid");
            return false;
        }
        const size_t sent = channel->send(data, sample_size, num_samples, metadata);
        if (sent == 0) { // no one to send to, don't hog the cpu
            std::this_thread::sleep_for(NOTHING_SENT_SLEEP_TIME);
        }
        data += sent * sample_size;
        num_samples -= sent;
    }
    return true;
}

static bool transmit_cw(const mantis::go::mtx_channel::sptr& channel, size_t sample_size,
                        mantis::go::mtx_metadata& metadata) {
    std::vector<char> buff(BUFF_SIZE);
    const size_t samples_in_buff = buff.size() / sample_size;

    const auto fill = [&](auto sample) {
        for (size_t i = 0; i < samples_in_buff; i++) {
            std::memcpy(buff.data() + i * sizeof(sample), &sample, sizeof(sample));
        }
    };
    if (sample_size == sizeof(std::complex<float>)) {
        fill(std::complex<float>{1, 0});
    } else {
        fill(std::complex<double>{1, 0});
    }

    mantis::utils::pinfo("Starting CW Tx, will continue until stopped");
    while (!stop) {
        if (!send_all(channel, buff.data(), sample_size, samples_in_buff, metadata)) {
            return false;
        }
    }
    return true;
}

static bool transmit_file(const mantis::go::mtx_channel::sptr& channel, std::ifstream& file, size_t sample_size,
                          const options& opts, mantis::go::mtx_metadata& metadata) {
    std::vector<char> buff(BUFF_SIZE);

    mantis::utils::pinfo("Starting Tx from File: " + opts.filename);
    for (size_t rep = 0; (opts.repeat || rep < opts.reps) && !stop; rep++) {
        file.clear();
        file.seekg(0, std::ios::beg);

        size_t total_samples = 0;
        while (!stop && (file.read(buff.data(), static_cast<std::streamsize>(buff.size())) || file.gcount() > 0)) {
            const size_t samples = file.gcount() / sample_size; // last read is usually smaller than the buffer
            total_samples += samples;
            if (!send_all(channel, buff.data(), sample_size, samples, metadata)) {
                return false;
            }
        }

        if (total_samples == 0 && !stop) {
            mantis::utils::perror("No samples in file: " + opts.filename);
            return false;
        }
    }
    return true;
}

static int run_tx(const mantis::params::msdr_params& params, const options& opts) {
    std::ifstream file;
    if (opts.tx_from_file) {
        file.open(opts.filename, std::ios::in | std::ios::binary);
        if (!file.is_open()) {
            mantis::utils::perror("Failed to open file: " + opts.filename);
            return EXIT_FAILURE;
        }
    }

    const auto [err, channel] = mantis::get_tx_channel(params, opts.channel_num);
    if (!mantis::errors::succeeded(err)) {
        mantis::utils::perror("Failed to Acquire Tx Channel: " + mantis::errors::mantis_errno(err));
        return EXIT_FAILURE;
    }
    configure_channel(channel, opts);

    const size_t sample_size = mantis::utils::get_sample_size();
    mantis::go::mtx_metadata metadata{.start_of_burst = true, .end_of_burst = false};
    const bool succeeded = opts.cw ? transmit_cw(channel, sample_size, metadata)
                                   : transmit_file(channel, file, sample_size, opts, metadata);
    if (!succeeded) {
        return EXIT_FAILURE;
    }

    // let the sdr know that we're done on purpose, otherwise it's an underflow
    metadata.end_of_burst = true;
    const std::complex<double> nothing{};
    channel->send(reinterpret_cast<const char*>(&nothing), sample_size, 0, metadata);

    mantis::utils::pinfo("Done");
    return EXIT_SUCCESS;
}

static int run_rx(const mantis::params::msdr_params& params, const options& opts) {
    const auto [err, channel] = mantis::get_rx_channel(params, opts.channel_num);
    if (!mantis::errors::succeeded(err)) {
        mantis::utils::perror("Failed to Acquire Rx Channel: " + mantis::errors::mantis_errno(err));
        return EXIT_FAILURE;
    }
    configure_channel(channel, opts);

    // only open (and overwrite) the file once there is something to write to it
    std::ofstream file(opts.filename, std::ios::out | std::ios::binary);
    if (!file.is_open()) {
        mantis::utils::perror("Failed to open file: " + opts.filename);
        return EXIT_FAILURE;
    }

    const size_t sample_size = mantis::utils::get_sample_size();
    std::vector<char> buff(BUFF_SIZE);
    mantis::go::mrx_metadata metadata{.start_of_burst = true};

    mantis::utils::pinfo("Starting Rx to File: " + opts.filename +
                         (opts.num_samples == 0 ? ", will run until stopped" : ""));

    // continuous, so that the file has no gaps
    if (const auto start_err = channel->start(); !mantis::errors::succeeded(start_err)) {
        mantis::utils::perror("Failed to start receiving: " + mantis::errors::mantis_errno(start_err));
        return EXIT_FAILURE;
    }

    size_t overflows = 0;
    size_t samples_left = opts.num_samples;
    while (!stop && (opts.num_samples == 0 || samples_left > 0)) {
        if (!channel->is_valid()) [[unlikely]] {
            mantis::utils::perror("SDR healthcheck Failed, channel invalid");
            return EXIT_FAILURE;
        }

        size_t to_receive = buff.size() / sample_size;
        if (opts.num_samples != 0) {
            to_receive = std::min(to_receive, samples_left);
        }

        const size_t received = channel->receive(buff.data(), sample_size, to_receive, metadata);
        overflows += metadata.code == mantis::metadata_errors::mrx_metadata_error_codes::BUFFER_OVERFLOW;
        samples_left -= std::min(samples_left, received);

        if (!file.write(buff.data(), static_cast<std::streamsize>(received * sample_size))) {
            mantis::utils::perror("Failed to write to file: " + opts.filename);
            return EXIT_FAILURE;
        }
    }
    channel->stop();

    if (overflows > 0) {
        mantis::utils::pwarn("Samples are missing, as they arrived faster than they were written. Overflows: " +
                             std::to_string(overflows));
    }
    mantis::utils::pinfo("Done");
    return EXIT_SUCCESS;
}

//! what is needed for DPDK, and which part of it is missing
static int print_dpdk_status() {
    const auto status = mantis::get_dpdk_status();
    const auto yes_no = [](bool value) { return value ? "yes" : "no"; };
    std::cout << "Enabled (USE_DPDK): " << yes_no(status.enabled) << "\n"
              << "Mantis built with DPDK: " << (status.built ? status.version : "no") << "\n"
              << "UHD built with DPDK: " << yes_no(status.uhd_supported) << "\n"
              << "Hugepages: " << status.hugepages_mb << " MiB\n"
              << "Usable: " << (status.is_usable() ? "yes" : "no, " + status.problem) << std::endl;
    return EXIT_SUCCESS;
}

static int run_find(const mantis::params::msdr_params& params) {
    const auto found_devices = mantis::find(params);
    if (found_devices.empty()) {
        std::cout << "No Devices Found\n";
        return EXIT_SUCCESS;
    }

    size_t i = 0;
    for (const auto& device_params : found_devices) {
        std::cout << "=================================\n";
        std::cout << "Mantis Device " << i++ << "\n";
        std::cout << "=================================\n";
        std::cout << device_params << "\n\n\n";
    }
    return EXIT_SUCCESS;
}

static int run(int argc, char** argv) {
    /// TODO: consider using a per channel struct for these when writing up multichannel maybe parse as a json and take
    /// channel files? could add a mantis gen file option to create editable default json for users. perhaps a seperate
    /// bin for this?
    options opts;

    po::options_description desc(program_description + "\nOptions");
    auto add = desc.add_options();

    // program modes
    add("help,h", "produce help message");
    add("find,f", po::bool_switch(&opts.find),
        "find connected devices. may be used with the 'args' option to find specific devices");
    add("version,v", po::bool_switch(&opts.version), "print mantis version");
    add("tx_from_file,t", po::bool_switch(&opts.tx_from_file), "transmit from file");
    add("rx_to_file,r", po::bool_switch(&opts.rx_to_file), "receive to file");
    add("cw,w", po::bool_switch(&opts.cw), "transmit a continuous wave");
    add("dpdk_status", po::bool_switch(&opts.dpdk_status), "show whether DPDK can be used, and what is missing");
    add("drivers_list,d", po::bool_switch(&opts.drivers_list), "list available drivers with current build");

    // args
    add("args,a", po::value<std::string>(&opts.args)->default_value(""),
        "device args str, key=val pairs separated by ';'. Leave empty to find all");
    add("filename,F", po::value<std::string>(&opts.filename)->default_value(""),
        "path of file to transmit/receive from");
    add("channel_num,c", po::value<size_t>(&opts.channel_num)->default_value(0), "channel number for tx/rx. default 0");
    add("reps,n", po::value<size_t>(&opts.reps)->default_value(1),
        "Number of repetitions for tx_from_file. default 1. Alternatively, use --repeat/-R to repeat indefinitely");
    add("repeat,R", po::bool_switch(&opts.repeat),
        "used with tx_from_file/t, repeat tx indefinetly. Alternatively, use --reps/-n to specify a number of "
        "repetitions");
    add("num_samples,N", po::value<size_t>(&opts.num_samples)->default_value(0),
        "used with rx_to_file/r, number of samples to receive. default 0, receive until stopped");
    add("freq", po::value<double>(&opts.freq)->default_value(100e6, "100e6"), "Freq [Hz], will default to 100MHz");
    add("lo", po::value<double>(), "absolute lo freq [Hz]. Will allow SDR lib to choose most fitting lo if not passed");
    add("rate", po::value<double>(&opts.rate)->default_value(10e6, "10e6"), "Rate [Sps], will default to 10 MSps");
    add("gain", po::value<double>(&opts.gain)->default_value(0.0, "0.0"), "Gain [dB], will default to 0 dB");
    add("master_clock_rate,mcr", po::value<std::string>(&opts.mcr),
        "master clock rate; can also be passed in args as master_clock_rate. This argument takes precedence");

    po::variables_map vm;
    try {
        po::store(po::parse_command_line(argc, argv, desc), vm);
        po::notify(vm);
    } catch (const po::error& e) {
        std::cerr << "Error parsing command line: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }

    if (vm.count("help")) {
        std::cout << desc << "\n";
        return EXIT_SUCCESS;
    }

    if (opts.version) {
        std::cout << MANTIS_VERSION << std::endl;
        return EXIT_SUCCESS;
    }

    if (opts.drivers_list) {
        std::cout << (std::string(MANTIS_ACTIVE_DRIVERS).empty() ? "Virtual Only" : MANTIS_ACTIVE_DRIVERS) << std::endl;
        return EXIT_SUCCESS;
    }

    if (opts.dpdk_status) {
        return print_dpdk_status();
    }

    if (vm.count("lo")) {
        opts.lo = vm["lo"].as<double>();
    }

    mantis::params::msdr_params params{};
    if (!mantis::errors::succeeded(mantis::params::msdr_params::from_str(opts.args, params))) {
        mantis::utils::perror("Could not parse arg string: " + opts.args);
        return EXIT_FAILURE;
    }
    if (!opts.mcr.empty()) {
        params.master_clock_rate = opts.mcr;
    }

    if (opts.find) {
        return run_find(params);
    }

    const int modes = opts.tx_from_file + opts.rx_to_file + opts.cw;
    if (modes > 1) {
        mantis::utils::perror("Cannot use --tx_from_file/-t, --rx_to_file/-r, or --cw/-w at the same time");
        return EXIT_FAILURE;
    }
    if (modes == 0) {
        std::cout << desc << "\n";
        return EXIT_FAILURE;
    }

    if (opts.filename.empty() && (opts.tx_from_file || opts.rx_to_file)) {
        mantis::utils::perror(
            "File path must be provided with --filename/-F when using --tx_from_file/-t or --rx_to_file/-r");
        return EXIT_FAILURE;
    }

    const auto on_signal = [](int) { stop = true; };
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    // init sdr TODO: get rid of the init and init in get_x_channel?
    if (const auto err = mantis::init(1, params); !mantis::errors::succeeded(err)) {
        mantis::utils::perror("Could not init relevant SDR: " + mantis::errors::mantis_errno(err));
        return EXIT_FAILURE;
    }

    return opts.rx_to_file ? run_rx(params, opts) : run_tx(params, opts);
}

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        mantis::utils::perror(e.what());
        return EXIT_FAILURE;
    }
}
