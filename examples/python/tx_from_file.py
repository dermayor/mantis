import mantis
from mantis import errors as me
import argparse
import time
import numpy as np

mu = mantis.detail.utils

THRESHOLD = 1e-6
TX_BUFF_SIZE = 1600000


def passes_threshold(val_1, val_2):
    return abs(val_1 - val_2) < THRESHOLD


def send_all(tx_channel, buff, tx_md):
    """send may time out before sending everything. returns False if the channel is invalid"""
    while len(buff) > 0:
        if not tx_channel.is_valid():
            mu.perror("SDR healthcheck failed, channel is no longer valid. shutting down...")
            return False
        sent = tx_channel.send(buff, tx_md)
        if sent == 0:
            time.sleep(0.01)
        buff = buff[sent:]
    return True


def end_burst(tx_channel, buff, tx_md):
    """let the sdr know that we're done on purpose, otherwise it's an underflow"""
    tx_md.end_of_burst = True
    tx_channel.send(buff[:0], tx_md)


def main():
    parser = argparse.ArgumentParser(description="Tx from file")
    parser.add_argument(
        "-a",
        "--args",
        type=str,
        default="",
        help="device args str. Leave empty to find all",
    )
    parser.add_argument(
        "-f",
        "--filename",
        type=str,
        default=None,
        help="absolute path of the file to transmit",
    )

    parser.add_argument("-n", "--reps", type=int, default=1, help="number of file tx repetitions")
    parser.add_argument("-R", "--repeat", action="store_true", help="repeat until stopped, overrides reps")

    parser.add_argument("--freq", type=float, default=100e6, help="frequency in [Hz]")
    parser.add_argument("--gain", type=float, default=0, help="gain in [dB]")
    parser.add_argument("--rate", type=float, default=10e6, help="Tx rate in [Sps]")
    parser.add_argument(
        "--lo",
        type=float,
        default=None,
        help="absolute lo freq [Hz]. By default will allow SDR lib to choose most fitting lo",
    )
    parser.add_argument("-c", "--channel_num", type=int, default=0, help="channel num")
    parser.add_argument(
        "-mcr",
        "--master_clock_rate",
        type=str,
        default=None,
        help="master clock rate; can also be passed in args as master_clock_rate. This argument takes precedence",
    )

    args = parser.parse_args()

    if args.filename is None:
        mu.perror("Please provide a filename to transmit")
        return

    err, params = mantis.msdr_params.from_str(args.args)
    if err != me.error_code.SUCCESS:
        mu.perror(
            "Failed to parse msdr_params from args string: {} -- {}".format(
                args.args, me.mantis_errno(err)
            )
        )
        return

    if args.master_clock_rate is not None:
        params.master_clock_rate = args.master_clock_rate

    freq = args.freq
    gain = args.gain
    rate = args.rate
    channel_num = args.channel_num
    lo = args.lo
    reps = args.reps
    repeat = args.repeat

    # init sdr
    err = mantis.init(1, params)
    if err != me.error_code.SUCCESS:
        mu.perror("Could not init relevant SDR: " + me.mantis_errno(err))
        return

    # acquire channel
    err, tx_channel = mantis.get_tx_channel(params, channel_num)
    if err != me.error_code.SUCCESS:
        mu.perror("Failed to acquire TX channel: " + me.mantis_errno(err))
        return

    # configure channel
    ac_freq = tx_channel.set_freq(freq, lo)
    if not passes_threshold(ac_freq, freq):
        mu.pwarn(
            "Couldn't set freq to: "
            + str(freq)
            + ". Actual freq: "
            + str(ac_freq)
            + " Hz"
        )

    ac_gain = tx_channel.set_gain(gain)
    if not passes_threshold(ac_gain, gain):
        mu.pwarn(
            "Couldn't set gain to: "
            + str(gain)
            + ". Actual gain: "
            + str(ac_gain)
            + " dB"
        )
    ac_rate = tx_channel.set_rate(rate)
    if not passes_threshold(ac_rate, rate):
        mu.pwarn(
            "Couldn't set rate to: "
            + str(rate)
            + ". Actual rate: "
            + str(ac_rate)
            + " Sps"
        )

    sample_size = mu.get_sample_size()

    num_samples = TX_BUFF_SIZE // sample_size

    buff = np.zeros(num_samples, dtype=np.complex64 if sample_size == 8 else np.complex128)
    mv_buff = memoryview(buff).cast("B")

    tx_md = mantis.mtx_metadata()
    tx_md.start_of_burst = True
    tx_md.end_of_burst = False

    mu.pinfo("Starting Tx From file")
    try:
        with open(args.filename, "rb") as f:
            while repeat or reps > 0:
                reps -= 1
                total_samples = 0
                while bytes_read := f.readinto(mv_buff):
                    # last read is usually smaller than the buffer
                    samples_read = bytes_read // sample_size
                    total_samples += samples_read
                    if not send_all(tx_channel, buff[:samples_read], tx_md):
                        return
                if total_samples == 0:
                    mu.perror("No samples in file")
                    return
                f.seek(0)
    except KeyboardInterrupt:
        pass
    end_burst(tx_channel, buff, tx_md)


if __name__ == "__main__":
    main()
