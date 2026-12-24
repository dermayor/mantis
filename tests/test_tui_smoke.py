"""runs mantis-tui in a pseudo terminal. usage: test_tui_smoke.py <path to mantis-tui>"""
import fcntl
import json
import os
import pty
import select
import signal
import struct
import sys
import tempfile
import termios
import time

F5 = b"\x1b[15~"
F6 = b"\x1b[17~"
DOWN = b"\x1b[B"
RIGHT = b"\x1b[C"


class Tui:
    def __init__(self, directory, *args):
        self.output = b""
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.chdir(directory)
            os.environ.update(MANTIS_CONFIG_FILE=os.path.join(directory, "config.json"), TERM="xterm-256color")
            os.execv(sys.argv[1], [sys.argv[1], *args])
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 90, 0, 0))
        os.kill(self.pid, signal.SIGWINCH)

    def read(self, seconds):
        if select.select([self.fd], [], [], seconds)[0]:
            try:
                self.output += os.read(self.fd, 65536)
            except OSError:  # closed
                time.sleep(seconds)

    def expect(self, text):
        """wait for text, and forget everything that was printed until now"""
        deadline = time.time() + 15
        while text.encode() not in self.output:
            assert time.time() < deadline, f"no {text!r} in:\n{self.output.decode(errors='replace')}"
            self.read(0.1)
        self.output = b""

    def send(self, *keys):
        for key in keys:
            os.write(self.fd, key)
            self.read(0.2)

    def quit(self):
        self.send(b"\x03")
        deadline = time.time() + 15
        while True:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid != 0:
                assert os.waitstatus_to_exitcode(status) == 0, status
                return
            assert time.time() < deadline, "didn't exit"
            self.read(0.1)


with tempfile.TemporaryDirectory() as tmp:
    with open(os.path.join(tmp, "config.json"), "w") as config:
        config.write('{"ALLOW_VIRTUAL": true, "FORCE_VIRTUAL": true}')
    samples = bytes(range(256)) * 100
    with open(os.path.join(tmp, "in"), "wb") as file:
        file.write(samples)

    tui = Tui(tmp)
    tui.expect("NO RADIO IN USE")
    tui.send(DOWN, RIGHT, DOWN, b"in", DOWN, b"out", F5)
    tui.expect("Done")
    tui.quit()
    with open(os.path.join(tmp, "out"), "rb") as file:
        assert file.read() == samples

    tui = Tui(tmp)
    tui.expect("NO RADIO IN USE")
    tui.send(F6)
    tui.expect("Mantis built with DPDK")
    tui.send(b" ", DOWN, DOWN, b"\r")  # turn it on, and save
    tui.expect("Mantis built with DPDK")
    tui.quit()
    with open(os.path.join(tmp, "config.json")) as config:
        assert json.load(config)["USE_DPDK"] is True

    tui = Tui(tmp, "--no-virtual")
    tui.expect("HARDWARE ONLY (locked)")
    tui.quit()

print("PASSED")
