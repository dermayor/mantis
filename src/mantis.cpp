#include <boost/program_options.hpp>
#include <fstream>
#include <iostream>
#include <mantis/mantis.h>
#include <thread>
#include <vector>

static constexpr double BUFF_SIZE = 1e5;
static constexpr double threshold = 1e-6;

#define PASSES_THRESHOLD(a, b) (std::abs(a - b) < threshold)

namespace po = boost::program_options;

static constexpr const char* PROGRAM_DESCRIPTION = "mantis-cli. Use --help/-h for options.";

static std::vector<std::string> split_csv(std::string_view s) {
    std::vector<std::string> result;
    size_t start = 0;
    size_t end;
    while ((end = s.find(',', start)) != std::string::npos) {
        result.emplace_back(s.substr(start, end - start));
        start = end + 1;
    }
    result.emplace_back(s.substr(start));
    return result;
}

static std::vector<double> parse_csv_doubles(std::string_view s, double default_val) {
    auto parts = split_csv(s);
    std::vector<double> result;
    for (const auto& p : parts) {
        if (p.empty()) {
            result.push_back(default_val);
        } else {
            result.push_back(std::stod(p));
        }
    }
    return result;
}

static std::vector<size_t> parse_csv_sizes(std::string_view s, size_t default_val) {
    auto parts = split_csv(s);
    std::vector<size_t> result;
    for (const auto& p : parts) {
        if (p.empty()) {
            result.push_back(default_val);
        } else {
            result.push_back(std::stoul(p));
        }
    }
    return result;
}

static void tx_thread_func(std::shared_ptr<mantis::go::mtx_channel> channel,
                           std::ifstream file, int sample_size, size_t reps, bool repeat) {
    std::array<char, static_cast<size_t>(BUFF_SIZE)> buff{};
    mantis::go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = false};

    while (repeat || reps--) {  // NOSONAR(S912)
        while (file.read(buff.data(), static_cast<std::streamsize>(BUFF_SIZE)) || file.gcount() > 0) {
            if (!channel->is_valid()) [[unlikely]] {
                mantis::utils::perror("SDR healthcheck Failed, channel invalid");
                return;
            }
            channel->send(buff.data(), sample_size, static_cast<size_t>(BUFF_SIZE) / sample_size, tx_md);
        }
        file.clear();
        file.seekg(0, std::ios::beg);
    }
}

int main(int argc, char** argv) {
    std::string args;
    std::string filename;
    std::string channels_str;
    std::string channel_files_str;
    std::string channel_freqs_str;
    std::string channel_rates_str;
    std::string channel_gains_str;
    std::string channel_reps_str;

    size_t channel_num;
    size_t reps;
    double gain;
    double rate;
    double freq;
    double mcr;

    bool find;
    bool tx_from_file;
    bool rx_to_file;
    bool cw;
    bool version;
    bool repeat;
    bool drivers_list;

    po::options_description desc(PROGRAM_DESCRIPTION + std::string("\nOptions"));
    auto opts = desc.add_options();

    opts("help,h", "produce help message");
    opts("find,f", po::bool_switch(&find)->default_value(false),
         "find connected devices. may be used with the 'args' option to find specific devices");
    opts("version,v", po::bool_switch(&version)->default_value(false), "print mantis version");
    opts("tx_from_file,t", po::bool_switch(&tx_from_file)->default_value(false), "transmit from file");
    opts("rx_to_file,r", po::bool_switch(&rx_to_file)->default_value(false), "receive to file");
    opts("cw,w", po::bool_switch(&cw)->default_value(false), "transmit a continuous wave");
    opts("drivers_list,d", po::bool_switch(&drivers_list)->default_value(false),
         "list available drivers with current build");

    opts("args,a", po::value<std::string>(&args)->default_value(""),
         "device args str. Leave empty to find all");
    opts("filename,F", po::value<std::string>(&filename)->default_value(""),
         "absolute path of file to transmit/receive from (single-channel mode)");
    opts("channel_num,c", po::value<size_t>(&channel_num)->default_value(0),
         "channel number for tx/rx. default 0 (single-channel mode)");
    opts("reps,n", po::value<size_t>(&reps)->default_value(1),
         "Number of repetitions for tx_from_file. default 1. Alternatively, use --repeat/-R to repeat indefinitely");
    opts("repeat,R", po::bool_switch(&repeat)->default_value(false),
         "used with tx_from_file/t, repeat tx indefinitely. Alternatively, use --reps/-n to specify repetitions");
    opts("freq", po::value<double>(&freq)->default_value(100e6, "100e6"),
         "Freq [Hz], will default to 100MHz");
    opts("lo", po::value<double>(), "lo offset freq [Hz]");
    opts("rate", po::value<double>(&rate)->default_value(10e6, "10e6"),
         "Rate [Sps], will default to 10 MSps");
    opts("gain", po::value<double>(&gain)->default_value(0.0, "0.0"),
         "Gain [dB], will default to 0 dB");
    opts("master_clock_rate,mcr", po::value<double>(&mcr),
         "master clock rate; can also be passed in args as master_clock_rate. This argument takes precedence");

    // multi-channel options (generalized multi-channel support)
    opts("channels", po::value<std::string>(&channels_str)->default_value(""),
         "comma-separated channel numbers for multi-channel tx (e.g. 0,1,2). "
         "When set, --channel_files, --channel_freqs, --channel_rates, --channel_gains, --channel_reps "
         "can be used for per-channel configuration. Falls back to --channel_num / single values if empty");
    opts("channel_files", po::value<std::string>(&channel_files_str)->default_value(""),
         "comma-separated file paths for multi-channel tx. One per channel");
    opts("channel_freqs", po::value<std::string>(&channel_freqs_str)->default_value(""),
         "comma-separated frequencies per channel");
    opts("channel_rates", po::value<std::string>(&channel_rates_str)->default_value(""),
         "comma-separated rates per channel");
    opts("channel_gains", po::value<std::string>(&channel_gains_str)->default_value(""),
         "comma-separated gains per channel");
    opts("channel_reps", po::value<std::string>(&channel_reps_str)->default_value(""),
         "comma-separated repetitions per channel");

    po::variables_map vm;
    try {
        po::store(po::parse_command_line(argc, argv, desc), vm);
    } catch (const po::error& e) {
        std::cerr << "Error parsing command line: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    po::store(po::parse_command_line(argc, argv, desc), vm);

    if (vm.count("help")) {
        std::cout << desc << "\n";
        return EXIT_SUCCESS;
    }

    po::notify(vm);

    if (version) {
        std::cout << MANTIS_VERSION << std::endl;
        return EXIT_SUCCESS;
    }

    if (drivers_list) {
        std::cout << (std::string(MANTIS_ACTIVE_DRIVERS).empty() ? "Virtual Only" : MANTIS_ACTIVE_DRIVERS) << std::endl;
        return EXIT_SUCCESS;
    }

    auto& d_manager = mantis::device_manager::get_instance();

    mantis::params::msdr_params params{};
    if (!args.empty() && !mantis::errors::succeeded(mantis::params::msdr_params::from_str(args, params))) {
        throw mantis::runtime_error("Could not parse arg string: " + args);
    }

    if (vm.count("master_clock_rate") || vm.count("mcr")) {
        params.master_clock_rate = std::to_string(mcr);
    }

    auto found_devices = mantis::device_manager::find(params);

    if (find) {
        if (found_devices.empty()) {
            std::cout << "No Devices Found\n";
            return EXIT_SUCCESS;
        }

        static int i = 0;
        for (const auto& device_params : found_devices) {
            std::cout << "=================================\n";
            std::cout << "Mantis Device " << std::to_string(i) << "\n";
            std::cout << "=================================\n";
            std::cout << device_params << std::endl;
            std::cout << "\n\n";

            i++;
        }

        return EXIT_SUCCESS;
    }

    if (tx_from_file + rx_to_file + cw > 1) {  // NOSONAR(S872)
        mantis::utils::perror("Cannot use --tx_from_file/-t, --rx_to_file/-r, or --cw/-w at the same time");
        return EXIT_FAILURE;
    }

    int sample_size;
    try {
        sample_size = mantis::utils::get_sample_size();
    } catch (mantis::runtime_error& e) {
        mantis::utils::perror(e.what());
        return EXIT_FAILURE;
    }

    std::optional<double> lo = (vm.count("lo") ? std::optional<double>{vm["lo"].as<double>()} : std::nullopt);

    // Check if multi-channel mode is requested
    bool multi_channel = vm.count("channels") && !channels_str.empty();
    std::vector<size_t> channels;

    if (multi_channel) {
        channels = parse_csv_sizes(channels_str, 0);
    }

    // tx_from_file (including multi-channel)
    if (tx_from_file) {
        if (!multi_channel) {
            // single-channel mode
            if (filename.empty()) {
                mantis::utils::perror("File path must be provided with --filename/-F when using --tx_from-file/-t");
                return EXIT_FAILURE;
            }

            if (!mantis::errors::succeeded(d_manager.init(1, params))) {
                mantis::utils::perror("Could not init relevant SDR");
                return EXIT_FAILURE;
            }

            auto [err, tx_channel] = d_manager.get_tx_channel(params, channel_num);
            if (!mantis::errors::succeeded(err)) {
                mantis::utils::perror(std::format("Failed to Acquire Channel: {}", mantis::errors::mantis_errno(err)));
                return EXIT_FAILURE;
            }

            double ac_freq = tx_channel->set_freq(freq, lo);
            if (!PASSES_THRESHOLD(ac_freq, freq)) {
                mantis::utils::pwarn(std::format("Couldn't set freq to: {}. Actual freq: {} Hz", freq, ac_freq));
            }

            double ac_gain = tx_channel->set_gain(gain);
            if (!PASSES_THRESHOLD(ac_gain, gain)) {
                mantis::utils::pwarn(std::format("Couldn't set gain to: {}. Actual gain: {} dB", gain, ac_gain));
            }

            double ac_rate = tx_channel->set_rate(rate);
            if (!PASSES_THRESHOLD(ac_rate, rate)) {
                mantis::utils::pwarn(std::format("Couldn't set rate to: {}. Actual rate: {} Hz", rate, ac_rate));
            }

            std::ifstream file(filename, std::ios::in | std::ios::binary);
            if (!file.is_open()) {
                mantis::utils::perror(std::format("Failed to open file: {}", filename));
                return EXIT_FAILURE;
            }

            mantis::utils::pinfo(std::format("Starting Tx from File: {}", filename));
            std::array<char, static_cast<size_t>(BUFF_SIZE) * sizeof(char)> buff{};

            mantis::go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = false};

            while (repeat || reps--) { // NOSONAR(S912, S134)
                while (file.read(buff.data(), static_cast<std::streamsize>(BUFF_SIZE)) || file.gcount() > 0) {  // NOSONAR(S134)
                    if (!tx_channel->is_valid()) [[unlikely]] {
                        mantis::utils::perror("SDR healthcheck Failed, channel invalid");
                        return EXIT_FAILURE;
                    }
                    tx_channel->send(buff.data(), sample_size, static_cast<size_t>(BUFF_SIZE) / sample_size, tx_md);
                }
                file.clear();
                file.seekg(0, std::ios::beg);
            }

            mantis::utils::pinfo("Done");
            return EXIT_SUCCESS;
        }

        // multi-channel mode
        auto channel_files = channel_files_str.empty()
            ? std::vector<std::string>(channels.size(), filename)
            : split_csv(channel_files_str);
        auto channel_freqs = channel_freqs_str.empty()
            ? std::vector<double>(channels.size(), freq)
            : parse_csv_doubles(channel_freqs_str, freq);
        auto channel_rates = channel_rates_str.empty()
            ? std::vector<double>(channels.size(), rate)
            : parse_csv_doubles(channel_rates_str, rate);
        auto channel_gains = channel_gains_str.empty()
            ? std::vector<double>(channels.size(), gain)
            : parse_csv_doubles(channel_gains_str, gain);
        auto channel_reps = channel_reps_str.empty()
            ? std::vector<size_t>(channels.size(), reps)
            : parse_csv_sizes(channel_reps_str, reps);

        if (channel_files.size() != channels.size()) {
            mantis::utils::perror("Mismatched channel and channel_files count");
            return EXIT_FAILURE;
        }

        if (!mantis::errors::succeeded(d_manager.init(static_cast<int>(channels.size()), params))) {
            mantis::utils::perror("Could not init relevant SDR");
            return EXIT_FAILURE;
        }

        std::vector<std::jthread> tx_threads;
        tx_threads.reserve(channels.size());

        for (size_t i = 0; i < channels.size(); i++) {
            auto [err, tx_channel] = d_manager.get_tx_channel(params, channels[i]);
            if (!mantis::errors::succeeded(err)) {
                mantis::utils::perror(std::format("Failed to Acquire Channel {}: {}", std::to_string(channels[i]), mantis::errors::mantis_errno(err)));
                return EXIT_FAILURE;
            }

            double ac_freq = tx_channel->set_freq(channel_freqs[i], lo);
            if (!PASSES_THRESHOLD(ac_freq, channel_freqs[i])) {
                mantis::utils::pwarn(std::format("Couldn't set channel {} freq to {}. Actual freq: {} Hz",
                    std::to_string(channels[i]), channel_freqs[i], ac_freq));
            }

            double ac_gain = tx_channel->set_gain(channel_gains[i]);
            if (!PASSES_THRESHOLD(ac_gain, channel_gains[i])) {
                mantis::utils::pwarn(std::format("Couldn't set channel {} gain to {}. Actual gain: {} dB",
                    std::to_string(channels[i]), channel_gains[i], ac_gain));
            }

            double ac_rate = tx_channel->set_rate(channel_rates[i]);
            if (!PASSES_THRESHOLD(ac_rate, channel_rates[i])) {
                mantis::utils::pwarn(std::format("Couldn't set channel {} rate to {}. Actual rate: {} Hz",
                    std::to_string(channels[i]), channel_rates[i], ac_rate));
            }

            std::ifstream file(channel_files[i], std::ios::in | std::ios::binary);
            if (!file.is_open()) {
                mantis::utils::perror(std::format("Failed to open file: {}", channel_files[i]));
                return EXIT_FAILURE;
            }

            tx_threads.emplace_back(tx_thread_func, tx_channel, std::move(file),
                                    sample_size, channel_reps[i], repeat);
        }

        mantis::utils::pinfo("Starting multi-channel Tx");
        for (auto& t : tx_threads) {
            if (t.joinable()) t.join();
        }
        mantis::utils::pinfo("Done");
        return EXIT_SUCCESS;
    }

    // cw
    if (cw) {
        if (!mantis::errors::succeeded(d_manager.init(1, params))) {
            mantis::utils::perror("Could not init relevant SDR");
            return EXIT_FAILURE;
        }

        auto [err, tx_channel] = d_manager.get_tx_channel(params, channel_num);
        if (!mantis::errors::succeeded(err)) {
            mantis::utils::perror(std::format("Failed to Acquire Channel: {}", mantis::errors::mantis_errno(err)));
            return EXIT_FAILURE;
        }

        double ac_freq = tx_channel->set_freq(freq, lo);
        if (!PASSES_THRESHOLD(ac_freq, freq)) {
            mantis::utils::pwarn(std::format("Couldn't set freq to: {}. Actual freq: {} Hz", freq, ac_freq));
        }

        double ac_gain = tx_channel->set_gain(gain);
        if (!PASSES_THRESHOLD(ac_gain, gain)) {
            mantis::utils::pwarn(std::format("Couldn't set gain to: {}. Actual gain: {} dB", gain, ac_gain));
        }

        double ac_rate = tx_channel->set_rate(rate);
        if (!PASSES_THRESHOLD(ac_rate, rate)) {
            mantis::utils::pwarn(std::format("Couldn't set rate to: {}. Actual rate: {} Hz", rate, ac_rate));
        }

        std::array<char, static_cast<size_t>(BUFF_SIZE) * sizeof(char)> buff{};

        if (sample_size == 4) {
            auto data_ptr = reinterpret_cast<std::complex<short>*>(buff.data());  // NOSONAR(S3630)
            std::complex<short> sample = {1, 0};
            for (size_t i = 0; i < static_cast<size_t>(BUFF_SIZE) / sample_size; i++) {
                data_ptr[i] = sample;
            }
        } else if (sample_size == 8) {
            auto data_ptr = reinterpret_cast<std::complex<float>*>(buff.data());  // NOSONAR(S3630)
            std::complex<float> sample = {1, 0};
            for (size_t i = 0; i < static_cast<size_t>(BUFF_SIZE) / sample_size; i++) {
                data_ptr[i] = sample;
            }
        } else {
            auto* data_ptr = reinterpret_cast<std::complex<double>*>(buff.data());  // NOSONAR(S3630)
            std::complex<double> sample = {1, 0};
            for (size_t i = 0; i < static_cast<size_t>(BUFF_SIZE) / sample_size; i++) {
                data_ptr[i] = sample;
            }
        }

        mantis::go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = false};

        mantis::utils::pinfo("Starting CW Tx, will continue until stopped");
        while (true) {
            if (!tx_channel->is_valid()) [[unlikely]] {
                mantis::utils::perror("SDR healthcheck Failed, channel invalid");
                return EXIT_FAILURE;
            }
            tx_channel->send(buff.data(), sample_size, static_cast<size_t>(BUFF_SIZE) / sample_size, tx_md);
        }
    }

    // rx_to_file
    if (rx_to_file) {
        if (filename.empty()) {
            mantis::utils::perror("File path must be provided with --filename/-F when using --rx_to-file/-r");
            return EXIT_FAILURE;
        }

        std::ofstream file(filename, std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            mantis::utils::perror(std::format("Failed to open file: {}", filename));
            return EXIT_FAILURE;
        }

        if (!mantis::errors::succeeded(d_manager.init(1, params))) {
            mantis::utils::perror("Could not init relevant SDR");
            return EXIT_FAILURE;
        }

        auto [err, rx_channel] = d_manager.get_rx_channel(params, channel_num);
        if (!mantis::errors::succeeded(err)) {
            mantis::utils::perror(std::format("Failed to Acquire Rx Channel: {}", mantis::errors::mantis_errno(err)));
            return EXIT_FAILURE;
        }

        double ac_freq = rx_channel->set_freq(freq, lo);
        if (!PASSES_THRESHOLD(ac_freq, freq)) {
            mantis::utils::pwarn(std::format("Couldn't set freq to: {}. Actual freq: {} Hz", freq, ac_freq));
        }

        double ac_gain = rx_channel->set_gain(gain);
        if (!PASSES_THRESHOLD(ac_gain, gain)) {
            mantis::utils::pwarn(std::format("Couldn't set gain to: {}. Actual gain: {} dB", gain, ac_gain));
        }

        double ac_rate = rx_channel->set_rate(rate);
        if (!PASSES_THRESHOLD(ac_rate, rate)) {
            mantis::utils::pwarn(std::format("Couldn't set rate to: {}. Actual rate: {} Hz", rate, ac_rate));
        }

        std::array<char, static_cast<size_t>(BUFF_SIZE) * sizeof(char)> buff{};

        bool should_tag = true;
        mantis::go::mrx_metadata rx_md{.start_of_burst = true, .should_tag = should_tag};

        mantis::utils::pinfo("Starting Rx to File: " + filename + ", will run until stopped");

        while (true) {
            if (!rx_channel->is_valid()) [[unlikely]] {
                mantis::utils::perror("SDR healthcheck Failed, channel invalid");
                return EXIT_FAILURE;
            }

            rx_channel->receive(buff.data(), sample_size, static_cast<size_t>(BUFF_SIZE) / sample_size, rx_md);
            rx_md.has_time_spec = false;
            file.write(buff.data(), static_cast<size_t>(BUFF_SIZE));
        }
    }

    return EXIT_SUCCESS;
}
