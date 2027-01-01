"""
Send and receive on 2 channels at the same time, starting at a set time. Each channel sends a tone of its own, and the
frequency of what every channel received is printed.

Shows settings of a single channel, scheduled starts, continuous receive, what to do if only some of the samples were
moved, and how to find out whether everything was sent.

Uses a virtual SDR by default, which receives what it sends, so it works without a radio. That needs ALLOW_VIRTUAL in
the config. To use a real one pass its args, i.e. pipe_scheduled.py "type=b200". It then TRANSMITS for a second, with
minimum gain: connect tx to rx using a cable and an attenuator, or terminate tx
"""

import sys
from concurrent.futures import ThreadPoolExecutor

import mantis
import numpy as np
from mantis import errors as me

tx_code = mantis.metadata_errors.async_mtx_metadata_error_codes
rx_code = mantis.metadata_errors.mrx_metadata_error_codes

VIRTUAL_ARGS = (
    "name=pipe_scheduled;tx_channel_count=2;rx_channel_count=2;host=127.0.0.1;port=7830;socket_type=1"
)
RATE = 1e6
TOTAL = 1_000_000  # samples of each channel
BLOCK = 10_000  # samples per send or receive
TONES = (50e3, 100e3)


def measure_freq(samples, rate):
    """the average change of the phase between samples gives the frequency, if there is only a single one"""
    return np.angle(np.sum(samples[1:] * np.conj(samples[:-1]))) / (2 * np.pi) * rate


def send_all(pipe, data, start):
    """returns number of samples sent by each channel"""
    metadata = mantis.mtx_metadata()
    metadata.start_of_burst = True
    metadata.timeout = 1
    metadata.set_time_spec(start)  # only used by the first send, the rest follow it
    total = 0
    while total < TOTAL and pipe.is_valid():
        # a part of a 2d array isn't contiguous, which send needs
        block = np.ascontiguousarray(data[:, total : total + BLOCK])
        metadata.end_of_burst = total + block.shape[1] == TOTAL
        sent = pipe.send(block, metadata)
        if sent == 0:
            break
        total += sent  # may be less than the block, so always continue from there
    return total


def receive_all(pipe, data):
    """returns number of samples received by each channel. The pipe must have been started"""
    metadata = mantis.mrx_metadata()
    metadata.timeout = 1  # the first receive waits for the start, and only then is this counted
    block = np.empty((2, BLOCK), dtype=np.complex64)
    total = 0
    while total < TOTAL and pipe.is_valid():
        received = min(pipe.receive(block, metadata), TOTAL - total)
        data[:, total : total + received] = block[:, :received]
        total += received
        if metadata.code == rx_code.OVERFLOW:  # we were too slow and lost some, but it goes on
            print("Overflow", file=sys.stderr)
        elif received == 0:
            print(f"Nothing received: {metadata.code}", file=sys.stderr)
            break
    return total


def main():
    err, params = mantis.msdr_params.from_str(sys.argv[1] if len(sys.argv) > 1 else VIRTUAL_ARGS)
    if err != me.error_code.SUCCESS:
        sys.exit("Invalid args: " + me.mantis_errno(err))
    err = mantis.init(1, params)
    if err != me.error_code.SUCCESS:
        sys.exit("Could not init the SDR: " + me.mantis_errno(err))
    pipe_params = mantis.pipe_init_params()
    pipe_params.source_params = params
    pipe_params.tx_channels = [0, 1]  # specific ones, in the order of the rows
    pipe_params.rx_channels = [0, 1]
    err, pipe = mantis.open_pipe(pipe_params)
    if err != me.error_code.SUCCESS:
        sys.exit("Could not open a pipe: " + me.mantis_errno(err))

    # an SDR can't do every rate, so use what it actually set
    tx_rate = pipe.set_tx_rate(RATE)[0]
    rx_rate = pipe.set_rx_rate(RATE)[0]
    pipe.set_tx_freq(100e6)
    pipe.set_rx_freq(100e6)
    pipe.set_tx_gain(0)
    # channels can also be set one by one, only streaming has to go through the pipe
    pipe.get_rx_channels()[0].set_gain(10)
    pipe.get_rx_channels()[1].set_gain(20)

    times = np.arange(TOTAL) / tx_rate
    tx_data = np.array([0.5 * np.exp(2j * np.pi * tone * times) for tone in TONES], dtype=np.complex64)
    rx_data = np.empty((2, TOTAL), dtype=np.complex64)

    # both start at the same time, which is far enough away to get everything ready
    start = pipe.get_rx_channels()[0].get_time_now() + mantis.time_tag(0, 0.2)
    err = pipe.start(start)  # no samples are lost between receives
    if err != me.error_code.SUCCESS:
        sys.exit("Could not start: " + me.mantis_errno(err))
    with ThreadPoolExecutor() as executor:
        sender = executor.submit(send_all, pipe, tx_data, start)
        received = receive_all(pipe, rx_data)
        pipe.stop()
        sent = sender.result()

    # sending is done once the samples have left the SDR, each channel then has a BURST_ACK. Closing the pipe before
    # that may cut off the end
    done = 0
    message = mantis.async_mtx_metadata()
    while done < 2 and pipe.recv_async_message(message, 1) == me.error_code.SUCCESS:
        if message.code == tx_code.BURST_ACK:
            done += 1
        else:  # LATE, UNDERFLOW...
            print(f"Channel {message.channel}: {message.code}", file=sys.stderr)

    print(f"Sent {sent} and received {received} samples on each channel")
    for i, tone in enumerate(TONES):
        freq = measure_freq(rx_data[i, :received], rx_rate)
        print(f"Channel {i} sent {tone / 1e3:g} kHz, and received {freq / 1e3:g} kHz")
    if sent < TOTAL or received < TOTAL or done < 2:
        sys.exit(1)


if __name__ == "__main__":
    main()
