/**
 * @file
 * @brief the basics of a pipe: open one with 2 tx and 2 rx channels, send a block on both, and receive a block from
 * both
 *
 * Uses a virtual SDR by default, which receives what it sends, so it works without a radio. That needs ALLOW_VIRTUAL in
 * the config. To use a real one pass its args, i.e. pipe_simple "type=b200". It then TRANSMITS for a moment, with
 * minimum gain, and receives whatever is in the air. See pipe_scheduled.cpp for how to do both at the same time
 */
#include <complex>
#include <cstdlib>
#include <iostream>
#include <mantis/mantis.h>
#include <string>
#include <vector>

using mantis::errors;
using sample = std::complex<float>; // has to match CPU_SAMPLE_FORMAT of the config

int main(int argc, char** argv) {
    const std::string args = argc > 1 ? argv[1]
                                      : "name=pipe_simple;tx_channel_count=2;rx_channel_count=2;"
                                        "host=127.0.0.1;port=7800;socket_type=1";
    mantis::params::msdr_params params;
    if (!errors::succeeded(mantis::params::msdr_params::from_str(args, params))) {
        return EXIT_FAILURE;
    }
    if (const auto err = mantis::init(1, params); !errors::succeeded(err)) {
        std::cerr << "Could not init the SDR: " << errors::mantis_errno(err) << "\n";
        return EXIT_FAILURE;
    }

    // ask for a number of channels. For specific ones use tx_channels and rx_channels, i.e. {0, 1}
    mantis::params::pipe_init_params pipe_params;
    pipe_params.source_params = params;
    pipe_params.tx_chan_num = 2;
    pipe_params.rx_chan_num = 2;
    const auto [err, pipe] = mantis::open_pipe(pipe_params);
    if (!errors::succeeded(err)) {
        std::cerr << "Could not open a pipe: " << errors::mantis_errno(err) << "\n";
        return EXIT_FAILURE;
    }

    // these set all channels of the pipe
    pipe->set_tx_rate(1e6);
    pipe->set_rx_rate(1e6);
    pipe->set_tx_freq(100e6);
    pipe->set_rx_freq(100e6);
    pipe->set_tx_gain(0);
    pipe->set_rx_gain(0);

    // one buffer for each channel, all of the same size
    const std::vector<sample> tx_0(1000, {0.25, 0});
    const std::vector<sample> tx_1(1000, {0.5, 0});
    mantis::go::mtx_metadata tx_metadata{.start_of_burst = true, .end_of_burst = true};
    const size_t sent = pipe->send<sample>({tx_0.data(), tx_1.data()}, tx_0.size(), tx_metadata);
    std::cout << "Sent " << sent << " samples on each channel\n";

    std::vector<sample> rx_0(1000);
    std::vector<sample> rx_1(1000);
    mantis::go::mrx_metadata rx_metadata;
    const size_t received = pipe->receive<sample>({rx_0.data(), rx_1.data()}, rx_0.size(), rx_metadata);
    std::cout << "Received " << received << " samples from each channel\n";
    if (received == 0) {
        return EXIT_FAILURE;
    }
    std::cout << "First sample of channel 0: " << rx_0[0] << ", of channel 1: " << rx_1[0] << "\n";
    return EXIT_SUCCESS;
} // the channels are free again once the pipe is gone
