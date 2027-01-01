import gc
import os
import socket
import tempfile
import threading
import time
import unittest

# must be set before mantis is used
_dir = tempfile.TemporaryDirectory()
os.environ["MANTIS_CONFIG_FILE"] = os.path.join(_dir.name, "config.json")
with open(os.environ["MANTIS_CONFIG_FILE"], "w") as f:
    f.write(
        '{"ALLOW_VIRTUAL": true, "FORCE_VIRTUAL": true, "SOCKET_TYPE": 1, "DEFAULT_VIRTUAL_HOST": "127.0.0.1",'
        ' "BASE_FILENAME": "%s"}' % os.path.join(_dir.name, "base")
    )

import mantis
from array import array

SUCCESS = mantis.errors.error_code.SUCCESS


def make_params(name, **kwargs):
    params = mantis.msdr_params()
    params.name = name
    for key, value in kwargs.items():
        setattr(params, key, value)
    return params


class TestMantis(unittest.TestCase):
    def test_version(self):
        self.assertTrue(mantis.__version__)

    def test_file_roundtrip(self):
        path = os.path.join(_dir.name, "data")
        params = make_params("roundtrip", filename=path)
        self.assertEqual(mantis.init(1, params), SUCCESS)
        err, tx = mantis.get_tx_channel(params, 0)
        self.assertEqual(err, SUCCESS)
        err, rx = mantis.get_rx_channel(params, 0)
        self.assertEqual(err, SUCCESS)

        data = array("d", range(16))
        tx_md = mantis.mtx_metadata()
        tx_md.end_of_burst = True
        self.assertEqual(tx.send(data, tx_md), 16)

        received = array("d", [0] * 16)
        self.assertEqual(rx.receive(received, mantis.mrx_metadata()), 16)
        self.assertEqual(data, received)

        message = mantis.async_mtx_metadata()
        self.assertEqual(tx.recv_async_message(message, 0.1), SUCCESS)
        self.assertEqual(message.code, mantis.metadata_errors.async_mtx_metadata_error_codes.BURST_ACK)
        self.assertEqual(tx.recv_async_message(message, 0.0), mantis.errors.error_code.TIMEOUT)
        self.assertEqual(tx.recv_async_message(message), mantis.errors.error_code.TIMEOUT)

    def test_timeout_is_optional(self):
        for metadata in (mantis.mrx_metadata(), mantis.mtx_metadata()):
            self.assertIsNone(metadata.timeout)
            metadata.timeout = 2
            self.assertEqual(metadata.timeout, 2.0)
            metadata.timeout = None
            self.assertIsNone(metadata.timeout)

    def test_buffer_checks(self):
        params = make_params("buffers")
        self.assertEqual(mantis.init(1, params), SUCCESS)
        _, rx = mantis.get_rx_channel(params, 0)
        _, tx = mantis.get_tx_channel(params, 0)
        with self.assertRaises(Exception):
            rx.receive(bytes(8), mantis.mrx_metadata())  # read only
        with self.assertRaises(ValueError):
            tx.send(memoryview(bytearray(16))[::2], mantis.mtx_metadata())

    def test_gil_is_released(self):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        params = make_params("gil", tx_channel_count=0)
        params.socket_params.port = port
        self.assertEqual(mantis.init(1, params), SUCCESS)
        _, rx = mantis.get_rx_channel(params, 0)

        ticks = []
        done = threading.Event()

        def tick():
            while not done.is_set():
                ticks.append(1)
                time.sleep(0.01)

        thread = threading.Thread(target=tick)
        thread.start()
        md = mantis.mrx_metadata()
        md.timeout = 0.5
        before = len(ticks)
        self.assertEqual(rx.receive(bytearray(8), md), 0)
        after = len(ticks)
        done.set()
        thread.join()
        self.assertGreater(after - before, 10)
        self.assertEqual(md.code, mantis.metadata_errors.mrx_metadata_error_codes.TIMEOUT)

    def test_eov_positions_are_not_shared(self):
        a, b = mantis.mtx_metadata(), mantis.mtx_metadata()
        a.eov_positions = [1, 2, 3]
        b.eov_positions = [4] * 1000
        gc.collect()
        self.assertEqual(a.eov_positions, [1, 2, 3])
        self.assertEqual(b.eov_positions, [4] * 1000)

    def test_sigint_is_left_to_python(self):
        import signal

        mantis.get_connected()
        self.assertIs(signal.getsignal(signal.SIGINT), signal.default_int_handler)

    def test_time_tag(self):
        self.assertEqual(mantis.time_tag(1, 1.5), mantis.time_tag(2, 0.5))
        self.assertLess(mantis.time_tag(1), mantis.time_tag(2))

    def test_pipe(self):
        params = make_params("pipe")
        self.assertEqual(mantis.init(1, params), SUCCESS)
        pipe_params = mantis.pipe_init_params()
        pipe_params.tx_chan_num = 1
        pipe_params.rx_chan_num = 1
        pipe_params.source_params = params
        err, pipe = mantis.open_pipe(pipe_params)
        self.assertEqual(err, SUCCESS)
        self.assertEqual(len(pipe.get_tx_channels()), 1)
        self.assertTrue(pipe.is_valid())

    def test_gpio(self):
        errors = mantis.errors.error_code
        params = make_params("gpio", filename=os.path.join(_dir.name, "gpio"), gpio_pin_num=4)
        self.assertEqual(mantis.init(1, params), SUCCESS)
        err, tx = mantis.get_tx_channel(params, 0)
        self.assertEqual(err, SUCCESS)
        self.assertTrue(tx.has_gpio())
        control = tx.get_control()
        self.assertEqual(control.get_gpio_pins(), [0, 1, 2, 3])

        err, pin = control.get_gpio(2)
        self.assertEqual(err, SUCCESS)
        self.assertEqual(pin.write(True), errors.GPIO_NOT_OUTPUT)
        self.assertEqual(pin.set_output(False), SUCCESS)
        self.assertEqual(pin.write(True), SUCCESS)
        self.assertEqual(pin.read(), (SUCCESS, True))
        self.assertEqual(control.get_gpio(2), (errors.GPIO_IN_USE, None))
        self.assertEqual(mantis.get_channel_usage(params)[1].gpio, [2])
        del pin
        gc.collect()

        err, group = control.get_gpio_group([3, 2])
        self.assertEqual(err, SUCCESS)
        self.assertEqual(group.get_pins(), [3, 2])
        self.assertEqual(group.set_output_all(False), SUCCESS)
        self.assertEqual(group.write_levels([True, False]), SUCCESS)
        self.assertEqual(group.read_all(), (SUCCESS, [True, False]))
        self.assertEqual(group.write(2, True), SUCCESS)

        del tx
        gc.collect()
        self.assertFalse(group.is_valid())
        self.assertEqual(group.write_all(False), errors.CHANNEL_CLOSED)

    def test_multi_channel_pipe(self):
        params = make_params(
            "multi", type="b200", filename=os.path.join(_dir.name, "multi"), tx_channel_count=2, rx_channel_count=2
        )
        self.assertEqual(mantis.init(1, params), SUCCESS)
        for i in range(2):
            with open(os.path.join(_dir.name, "multi_rx_channel_%d" % i), "wb") as f:
                f.write(array("d", [i + 1.0] * 20).tobytes())

        pipe_params = mantis.pipe_init_params()
        pipe_params.tx_channels = [1]
        pipe_params.rx_chan_num = 2
        pipe_params.source_params = params
        err, pipe = mantis.open_pipe(pipe_params)
        self.assertEqual(err, SUCCESS)
        self.assertEqual(pipe.get_dead_tx_channels(), [0])
        self.assertEqual(pipe.get_dead_rx_channels(), [])

        usage = mantis.channel_usage
        err, ports = mantis.get_channel_usage(params)
        self.assertEqual(ports.tx, [usage.DEAD, usage.PIPE])
        self.assertEqual(ports.rx, [usage.PIPE, usage.PIPE])

        buff = memoryview(bytearray(2 * 10 * 8)).cast("d", (2, 10))
        md = mantis.mrx_metadata()
        self.assertEqual(pipe.start(), SUCCESS)
        self.assertEqual(pipe.start(), mantis.errors.error_code.ALREADY_STREAMING)
        self.assertEqual(pipe.receive(buff, md), 10)
        self.assertEqual(buff.tolist(), [[1.0] * 10, [2.0] * 10])
        pipe.stop()
        self.assertEqual(pipe.set_rx_gain(5), [5, 5])

        self.assertEqual(pipe.send(array("d", [7.0] * 4), mantis.mtx_metadata()), 4)  # single channel, so 1d is fine
        with open(os.path.join(_dir.name, "multi_tx_channel_1"), "rb") as f:
            self.assertEqual(f.read(), array("d", [7.0] * 4).tobytes())

        with self.assertRaises(ValueError):  # wrong number of channels
            pipe.receive(memoryview(bytearray(3 * 8)).cast("d", (3, 1)), md)
        with self.assertRaises(RuntimeError):  # only the pipe may stream
            pipe.get_rx_channels()[0].receive(array("d", [0.0]), md)

        del pipe
        gc.collect()
        self.assertEqual(mantis.get_channel_usage(params)[1].tx, [usage.FREE, usage.FREE])


if __name__ == "__main__":
    unittest.main()
