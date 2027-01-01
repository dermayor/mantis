"""
Runs the pipe examples on a virtual SDR, and checks that every channel received what it sent.

usage: test_examples.py <examples...>, where each one is an executable or a python file. Python ones are skipped if
there is no numpy.
"""

import importlib.util
import os
import random
import socket
import subprocess
import sys
import tempfile

SKIPPED = 77  # exit code, known to ctest

EXPECTED = {
    "pipe_simple": ("Received 1000 samples", "channel 0: (0.25", "channel 1: (0.5"),
    "pipe_scheduled": (
        "Sent 1000000 and received 1000000",
        "sent 50 kHz, and received 50 kHz",
        "sent 100 kHz, and received 100 kHz",
    ),
}


def is_free(port):
    with socket.socket() as s:
        try:
            s.bind(("127.0.0.1", port))
        except OSError:
            return False
    return True


def find_ports():
    """the first of two free ports, one for each channel"""
    while True:
        port = random.randrange(20000, 30000)
        if is_free(port) and is_free(port + 1):
            return port


def main():
    with tempfile.TemporaryDirectory() as directory:
        config = os.path.join(directory, "config.json")
        with open(config, "w") as f:
            f.write('{"ALLOW_VIRTUAL": true, "FORCE_VIRTUAL": true}')  # never touch a real device

        for example in sys.argv[1:]:
            name, extension = os.path.splitext(os.path.basename(example))
            command = [example]
            if extension == ".py":
                if importlib.util.find_spec("numpy") is None:
                    print(f"SKIPPED {example}: no numpy")
                    sys.exit(SKIPPED)
                command.insert(0, sys.executable)
            args = f"name=test;tx_channel_count=2;rx_channel_count=2;host=127.0.0.1;port={find_ports()};socket_type=1"
            result = subprocess.run(
                [*command, args], env={**os.environ, "MANTIS_CONFIG_FILE": config}, capture_output=True, text=True,
                timeout=60,
            )  # fmt: skip
            print(example, result.stdout, result.stderr, sep="\n")
            assert result.returncode == 0, example
            for text in EXPECTED[name]:
                assert text in result.stdout, f"{example}: '{text}' is missing"


if __name__ == "__main__":
    main()
