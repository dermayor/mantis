//
// Created by jonkler on 4/20/26.
//

#include <boost/program_options.hpp>
#include <format>
#include <fstream>
#include <mantis/mantis.h>

static constexpr size_t TX_BUFF_SIZE = 1e5;
static constexpr double threshold = 1e-6;

bool passes_threshold(double a, double b) {
    return std::abs(a - b) < threshold;
}

namespace po = boost::program_options;

std::jthread dispatch_transmit_thread(std::shared_ptr<mantis::go::mtx_channel> channel,
                                      std::ifstream file,
                                      int sample_size,
                                      size_t reps,
                                      bool repeat,
                                      const std::atomic_bool& start,
                                      size_t thread_num);

int main(int argc, char** argv) {
    std::vector<double> freqs;
    double lo_raw;
    std::vector<double> rates;
    std::vector<double> gains;
    std::vector<std::string> filenames;
    mantis::params::msdr_params params{};
    std::string args;
    size_t num_channels;
    std::vector<size_t> reps;
    std::vector<bool> repeat;

    po::options_description description("Allowed options");
    po::variables_map vm;

    description.add_options()("help,h", "Show help message")(
        "freqs",
        po::value<std::vector<double> >(&freqs)->multitoken()->default_value(
            std::vector<double>{100e6, 100e6},
            "100e6 100e6"),
        "Tx freq [Hz]")(
        "lo",
        po::value<double>(&lo_raw),
        "Lo offset freq [Hz] By default will allow SDR lib to choose most fitting lo")(
        "rates",
        po::value<std::vector<double> >(&rates)->multitoken()->default_value(
            std::vector<double>{10e6, 10e6},
            "10e6, 10e6"),
        "Tx rate [Hz]")("gains",
                        po::value<std::vector<double> >(&gains)->multitoken()->default_value(
                            std::vector<double>{0, 0},
                            "0, 0"),
                        "Tx gain [dB]")(
        "filenames",
        po::value<std::vector<std::string> >(&filenames)->multitoken()->required(),
        "Full path of the files to read from")(
        "mcr",
        po::value<std::string>(&params.master_clock_rate),
        "master clock rate (can also be passed in args as master_clock_rate, --mcr takes "
        "precedence)")("args", po::value<std::string>(&args), "device args")(
        "num_channels",
        po::value<size_t>(&num_channels)->default_value(2),
        "number of transmitting channels")(
        "reps",
        po::value<std::vector<size_t> >(&reps)->multitoken()->default_value(
            std::vector<size_t>{1, 1},
            "1, 1"),
        "file reps")("repeat",
                     po::value<std::vector<bool> >(&repeat)->multitoken()->default_value(
                         std::vector<bool>{false, false},
                         "false, false"),
                     "repeat for infinity");

    /// Parse args from user
    try {
        po::store(po::parse_command_line(argc, argv, description), vm);

        if (vm.count("help")) {
            std::cout << description << std::endl;
            return 0;
        }

        po::notify(vm);
    } catch (const po::error& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        std::cerr << description << std::endl;
        return EXIT_FAILURE;
    }


    // get device manager
    auto& d_manager = mantis::device_manager::get_instance();

    /// acquire sdr
    if (vm.count("args") &&
        !mantis::errors::succeeded(mantis::params::msdr_params::from_str(args, params))) {
        throw mantis::runtime_error(std::format("Could not parse arg string: {}", args));
    }

    if (!mantis::errors::succeeded(d_manager.init(1, params))) {
        throw mantis::runtime_error("Could not init relevant SDR");
    }

    std::optional<double> lo;
    if (vm.count("lo")) {
        lo = lo_raw;
    }


    if (filenames.size() != num_channels) {
        mantis::utils::perror(std::format(
            "Mismatched file num and channel num. filenames given: {}, channels requested: {}",
            filenames.size(),
            num_channels));
        return EXIT_FAILURE;
    }

    int sample_size;
    if (mantis::config::CPU_SAMPLE_FORMAT == "fc32") {
        sample_size = 8;
    } else if (mantis::config::CPU_SAMPLE_FORMAT == "fc64") {
        // should also not be mantis api, consider compiling with diff library
        // target for these
        sample_size = 16;
    } else if (mantis::config::CPU_SAMPLE_FORMAT == "sc16") {
        sample_size = 4;
    } else {
        mantis::utils::perror("Unknown sample formant");
        return EXIT_FAILURE;
    }

    std::atomic_bool start_tx;

    std::vector<std::jthread> tx_threads;
    tx_threads.reserve(num_channels);

    /// try to acquire channels
    for (size_t num = 0; num < num_channels; num++) {
        auto [err, tx_channel] = d_manager.get_tx_channel(params, num);
        if (!mantis::errors::succeeded(err)) {
            mantis::utils::perror("Failed to Acquire Channel: " +
                                  mantis::errors::mantis_errno(err));
        }

        // configure channel

        double ac_freq = tx_channel->set_freq(freqs.at(num), lo);
        if (!passes_threshold(ac_freq, freqs.at(num))) {
            mantis::utils::pwarn(
                std::format("Couldn't set channel: {} freq to: {:g} MHz. Actual freq: {:g} MHz",
                            num,
                            freqs.at(num) / 1e6,
                            ac_freq / 1e6));
        }

        double ac_gain = tx_channel->set_gain(gains.at(num));
        if (!passes_threshold(ac_gain, gains.at(num))) {
            mantis::utils::pwarn(
                std::format("Couldn't set channel: {} gain to: {:g}. Actual gain: {:g} dB",
                            num,
                            gains.at(num),
                            ac_gain));
        }

        double ac_rate = tx_channel->set_rate(rates.at(num));
        if (!passes_threshold(ac_rate, rates.at(num))) {
            mantis::utils::pwarn(
                std::format("Couldn't set channel: {} rate to: {:g} MHz. Actual rate: {:g} MHz",
                            num,
                            rates.at(num) / 1e6,
                            ac_rate / 1e6));
        }

        std::ifstream file(filenames.at(num), std::ios::binary);
        if (!file.is_open()) {
            mantis::utils::perror("Failed to open file: " + filenames.at(num));
            return EXIT_FAILURE;
        }

        tx_threads.emplace_back(dispatch_transmit_thread(tx_channel,
                                                         std::move(file),
                                                         sample_size,
                                                         reps.at(num),
                                                         repeat.at(num),
                                                         start_tx,
                                                         num));
    }

    start_tx.store(true);

    bool delete_thread = false;

    while (!tx_threads.empty()) {
        for (auto& thread : tx_threads) {
            if (thread.joinable()) {
                thread.join();
                std::swap(thread, tx_threads.back()); // swap to back of vec then pop later to avoid iterating over it again
                delete_thread = true;
                break;
            }
        }

        // ideally I'd put this in the loop but im worried about popping items from the vec im
        // currently iterating over even with the break
        if (delete_thread) {
            tx_threads.pop_back();
        }
    }

    return EXIT_SUCCESS;
}

std::jthread dispatch_transmit_thread(std::shared_ptr<mantis::go::mtx_channel> channel,
                                      std::ifstream file,
                                      int sample_size,
                                      size_t reps,
                                      bool repeat,
                                      const std::atomic_bool& start,
                                      size_t thread_num) {
    std::jthread thread([channel,
                         file_s = std::move(file),
                         sample_size_s = sample_size,
                         reps_s = reps,
                         repeat_s = repeat,
                         &start,
                         thread_num_s = thread_num]() mutable {
        char tx_buff[TX_BUFF_SIZE];  // NOSONAR(S5945)

        mantis::go::mtx_metadata tx_md{.start_of_burst = true, .end_of_burst = false};

        while (!start.load()) {
            // wait till we start
        }

        mantis::utils::pinfo(std::format("++++++ Starting TX thread: {}  +++++", thread_num_s));

        while (repeat_s || reps_s) {
            while (file_s.read(tx_buff, TX_BUFF_SIZE) || file_s.gcount() > 0) {
                if (!channel->is_valid()) [[unlikely]] {
                    mantis::utils::perror("SDR healthcheck Failed, channel invalid");
                    throw mantis::runtime_error("Invalid Channel");
                }
                channel->send(tx_buff, sample_size_s, TX_BUFF_SIZE / sample_size_s, tx_md);
            }
            file_s.clear();
            file_s.seekg(0, std::ios::beg);

            reps_s--;
        }

        mantis::utils::pinfo(std::format("Thread {} Done", thread_num_s));
    });

    return thread;
}
