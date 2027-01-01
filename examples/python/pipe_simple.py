"""
The basics of a pipe: open one with 2 tx and 2 rx channels, send a block on both, and receive a block from both.

Uses a virtual SDR by default, which receives what it sends, so it works without a radio. That needs ALLOW_VIRTUAL in
the config. To use a real one pass its args, i.e. pipe_simple.py "type=b200". It then TRANSMITS for a moment, with
minimum gain, and receives whatever is in the air. See pipe_scheduled.py for how to do both at the same time
"""

import sys

import mantis
import numpy as np
from mantis import errors as me

VIRTUAL_ARGS = (
    "name=pipe_simple;tx_channel_count=2;rx_channel_count=2;host=127.0.0.1;port=7820;socket_type=1"
)


def main():
    err, params = mantis.msdr_params.from_str(sys.argv[1] if len(sys.argv) > 1 else VIRTUAL_ARGS)
    if err != me.error_code.SUCCESS:
        sys.exit("Invalid args: " + me.mantis_errno(err))
    err = mantis.init(1, params)
    if err != me.error_code.SUCCESS:
        sys.exit("Could not init the SDR: " + me.mantis_errno(err))

    # ask for a number of channels. For specific ones use tx_channels and rx_channels, i.e. [0, 1]
    pipe_params = mantis.pipe_init_params()
    pipe_params.source_params = params
    pipe_params.tx_chan_num = 2
    pipe_params.rx_chan_num = 2
    err, pipe = mantis.open_pipe(pipe_params)
    if err != me.error_code.SUCCESS:
        sys.exit("Could not open a pipe: " + me.mantis_errno(err))

    # these set all channels of the pipe
    pipe.set_tx_rate(1e6)
    pipe.set_rx_rate(1e6)
    pipe.set_tx_freq(100e6)
    pipe.set_rx_freq(100e6)
    pipe.set_tx_gain(0)
    pipe.set_rx_gain(0)

    # a row for each channel. complex64 has to match CPU_SAMPLE_FORMAT of the config
    tx_data = np.empty((2, 1000), dtype=np.complex64)
    tx_data[0] = 0.25
    tx_data[1] = 0.5
    tx_metadata = mantis.mtx_metadata()
    tx_metadata.start_of_burst = True
    tx_metadata.end_of_burst = True
    print(f"Sent {pipe.send(tx_data, tx_metadata)} samples on each channel")

    rx_data = np.empty((2, 1000), dtype=np.complex64)
    received = pipe.receive(rx_data, mantis.mrx_metadata())
    print(f"Received {received} samples from each channel")
    if received == 0:
        sys.exit(1)
    print(f"First sample of channel 0: {rx_data[0, 0]}, of channel 1: {rx_data[1, 0]}")


if __name__ == "__main__":
    main()
