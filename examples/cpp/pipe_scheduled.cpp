/**
 * @file
 * @brief send and receive on 2 channels at the same time, starting at a set time. Each channel sends a tone of its own,
 * and the frequency of what every channel received is printed
 *
 * Shows settings of a single channel, scheduled starts, continuous receive, what to do if only some of the samples were
 * moved, and how to find out whether everything was sent.
 *
 * Uses a virtual SDR by default, which receives what it sends, so it works without a radio. That needs ALLOW_VIRTUAL in
 * the config. To use a real one pass its args, i.e. pipe_scheduled "type=b200". It then TRANSMITS for a second, with
 * minimum gain: connect tx to rx using a cable and an attenuator, or terminate tx
 */
#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdlib>
#include <functional>
#include <future>
#include <iostream>
#include <mantis/mantis.h>
#include <numbers>
#include <string>
#include <vector>

using mantis::errors;
using rx_code = mantis::metadata_errors::mrx_metadata_error_codes;
using tx_code = mantis::metadata_errors::async_mtx_metadata_error_codes;
using sample = std::complex<float>;                       // has to match CPU_SAMPLE_FORMAT of the config
using channel_samples = std::vector<std::vector<sample>>; // the samples of each channel

static constexpr double RATE = 1e6;
static constexpr size_t TOTAL = 1'000'000; // samples of each channel
static constexpr size_t BLOCK = 10'000;    // samples per send or receive
static const std::vector<double> TONES{50e3, 100e3};

//! a tone with an amplitude of 0.5
static std::vector<sample> make_tone(double freq, double rate) {
    std::vector<sample> tone(TOTAL);
    for (size_t i = 0; i < TOTAL; i++) {
        tone[i] = std::complex<float>(std::polar(0.5, 2 * std::numbers::pi * freq * static_cast<double>(i) / rate));
    }
    return tone;
}

//! the average change of the phase between samples gives the frequency, if there is only a single one
static double measure_freq(const std::vector<sample>& samples, size_t count, double rate) {
    std::complex<double> sum;
    for (size_t i = 1; i < count; i++) {
        sum += std::complex<double>(samples[i] * std::conj(samples[i - 1]));
    }
    return std::arg(sum) / (2 * std::numbers::pi) * rate;
}

//! @return number of samples sent by each channel
static size_t send_all(mantis::go::mpipe& pipe, const channel_samples& data, mantis::time_tag start) {
    mantis::go::mtx_metadata metadata{.start_of_burst = true};
    metadata.timeout = 1;
    metadata.set_time_spec(start); // only used by the first send, the rest follow it
    size_t total = 0;
    while (total < TOTAL && pipe.is_valid()) {
        const size_t count = std::min(BLOCK, TOTAL - total);
        metadata.end_of_burst = total + count == TOTAL;
        // may be less than what was asked for, so always continue from there
        const size_t sent = pipe.send<sample>({&data[0][total], &data[1][total]}, count, metadata);
        if (sent == 0) {
            break;
        }
        total += sent;
    }
    return total;
}

//! @return number of samples received by each channel. The pipe must have been started
static size_t receive_all(mantis::go::mpipe& pipe, channel_samples& data) {
    mantis::go::mrx_metadata metadata;
    metadata.timeout = 1; // the first receive waits for the start, and only then is this counted
    size_t total = 0;
    while (total < TOTAL && pipe.is_valid()) {
        const size_t count = std::min(BLOCK, TOTAL - total);
        const size_t received = pipe.receive<sample>({&data[0][total], &data[1][total]}, count, metadata);
        total += received;
        if (metadata.code == rx_code::BUFFER_OVERFLOW) { // we were too slow and lost some, but it goes on
            std::cerr << "Overflow\n";
        } else if (received == 0) {
            std::cerr << "Nothing received: " << mantis::metadata_errors::mantis_errno(metadata.code) << "\n";
            break;
        }
    }
    return total;
}

int main(int argc, char** argv) {
    const std::string args = argc > 1 ? argv[1]
                                      : "name=pipe_scheduled;tx_channel_count=2;rx_channel_count=2;"
                                        "host=127.0.0.1;port=7810;socket_type=1";
    mantis::params::msdr_params params;
    if (!errors::succeeded(mantis::params::msdr_params::from_str(args, params))) {
        return EXIT_FAILURE;
    }
    if (const auto err = mantis::init(1, params); !errors::succeeded(err)) {
        std::cerr << "Could not init the SDR: " << errors::mantis_errno(err) << "\n";
        return EXIT_FAILURE;
    }
    mantis::params::pipe_init_params pipe_params;
    pipe_params.source_params = params;
    pipe_params.tx_channels = {0, 1}; // specific ones, in the order of the buffers
    pipe_params.rx_channels = {0, 1};
    const auto [pipe_err, pipe] = mantis::open_pipe(pipe_params);
    if (!errors::succeeded(pipe_err)) {
        std::cerr << "Could not open a pipe: " << errors::mantis_errno(pipe_err) << "\n";
        return EXIT_FAILURE;
    }

    // an SDR can't do every rate, so use what it actually set
    const double tx_rate = pipe->set_tx_rate(RATE).front();
    const double rx_rate = pipe->set_rx_rate(RATE).front();
    pipe->set_tx_freq(100e6);
    pipe->set_rx_freq(100e6);
    pipe->set_tx_gain(0);
    // channels can also be set one by one, only streaming has to go through the pipe
    pipe->get_rx_channels()[0]->set_gain(10);
    pipe->get_rx_channels()[1]->set_gain(20);

    const channel_samples tx_data{make_tone(TONES[0], tx_rate), make_tone(TONES[1], tx_rate)};
    channel_samples rx_data(2, std::vector<sample>(TOTAL));

    // both start at the same time, which is far enough away to get everything ready
    const auto start = pipe->get_rx_channels()[0]->get_time_now() + std::chrono::milliseconds(200);
    if (const auto err = pipe->start(start); !errors::succeeded(err)) { // no samples are lost between receives
        std::cerr << "Could not start: " << errors::mantis_errno(err) << "\n";
        return EXIT_FAILURE;
    }
    auto sender = std::async(std::launch::async, send_all, std::ref(*pipe), std::cref(tx_data), start);
    const size_t received = receive_all(*pipe, rx_data);
    pipe->stop();
    const size_t sent = sender.get();

    // sending is done once the samples have left the SDR, each channel then has a BURST_ACK. Closing the pipe before
    // that may cut off the end
    size_t done = 0;
    mantis::go::async_mtx_metadata message;
    while (done < 2 && errors::succeeded(pipe->recv_async_message(message, 1))) {
        if (message.code == tx_code::BURST_ACK) {
            done++;
        } else { // LATE, UNDERFLOW...
            std::cerr << "Channel " << message.channel << ": " << mantis::metadata_errors::mantis_errno(message.code)
                      << "\n";
        }
    }

    std::cout << "Sent " << sent << " and received " << received << " samples on each channel\n";
    for (size_t i = 0; i < 2; i++) {
        std::cout << "Channel " << i << " sent " << TONES[i] / 1e3 << " kHz, and received "
                  << measure_freq(rx_data[i], received, rx_rate) / 1e3 << " kHz\n";
    }
    return sent == TOTAL && received == TOTAL && done == 2 ? EXIT_SUCCESS : EXIT_FAILURE;
}
