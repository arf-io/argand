#!/usr/bin/env python3
"""Run argand-gallery on a real pseudoterminal through the SDK's POSIX host.

usage: terminal_pty.py PROGRAM

Sends Down (the next entry opens), an SGR mouse press and release on the
scene view (it takes focus), a resize of the terminal, a key to the scene,
then Ctrl+Q, and checks the program's exit report and that the terminal
modes were set and restored.
"""

import fcntl
import json
import os
import re
import pty
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

ENABLE = b"\x1b[?1049h"
DISABLE = b"\x1b[?1049l"


class Terminal:
    def __init__(self, program, report, columns, rows, said):
        self.master, self.slave = pty.openpty()
        self.set_size(columns, rows)
        # The test sends xterm keys and SGR mouse sequences to this PTY. What the terminal says of its colours is
        # the test's, not the machine's: an xterm-256color terminal of which nothing more is known gets every colour.
        env = {k: v for k, v in os.environ.items() if k not in ("COLORTERM", "NO_COLOR", "ARGAND_COLORS", "TERM_PROGRAM")}
        env["TERM"] = "xterm-256color"
        env.update(said)
        self.process = subprocess.Popen([program, "--report", report], stdin=self.slave, stdout=self.slave,
                                        stderr=subprocess.PIPE, start_new_session=True, env=env)
        self.display = bytearray()

    def set_size(self, columns, rows):
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))

    def read_until(self, needle, seconds=60):
        """Read display bytes until needle appears after the current end."""
        start = len(self.display)
        deadline = time.monotonic() + seconds
        while needle not in self.display[start:]:
            left = deadline - time.monotonic()
            status = self.process.poll()
            if status is not None:
                error = self.process.stderr.read().decode(errors="replace").strip()
                raise RuntimeError(f"the Gallery exited {status} before displaying {needle!r}: {error}")
            if left <= 0:
                raise TimeoutError(f"no {needle!r} on the display; last bytes {bytes(self.display[-200:])!r}")
            ready, _, _ = select.select([self.master], [], [], min(left, 0.5))
            if ready:
                try:
                    self.display.extend(os.read(self.master, 1 << 16))
                except OSError:
                    break

    def drain(self, seconds=0.5):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            ready, _, _ = select.select([self.master], [], [], 0.05)
            if ready:
                try:
                    self.display.extend(os.read(self.master, 1 << 16))
                except OSError:
                    return

    def send(self, data):
        os.write(self.master, data)

    def finish(self, seconds=30):
        deadline = time.monotonic() + seconds
        while self.process.poll() is None and time.monotonic() < deadline:
            self.drain(0.1)
        self.drain(0.2)
        if self.process.poll() is None:
            self.process.kill()
            raise TimeoutError("the program did not exit after Ctrl+Q")
        err = self.process.stderr.read().decode()
        os.close(self.slave)
        os.close(self.master)
        return self.process.returncode, err


def main(program):
    run(program, {}, rb"38;2;\d", rb"38;5;\d")                          # 24-bit colours only
    run(program, {"ARGAND_COLORS": "256"}, rb"38;5;\d", rb"38;2;\d")    # 256 colours: indexed foregrounds only


def run(program, said, wanted, unwanted):
    colours = " ".join(f"{name}={value}" for name, value in said.items()) or "TERM alone"
    with tempfile.TemporaryDirectory() as scratch:
        report_path = os.path.join(scratch, "report.json")
        tty = Terminal(program, report_path, 210, 62, said)
        tty.read_until(b"Argand Gallery")
        assert ENABLE in tty.display, "the alternate screen was entered"
        assert b"\x1b[?1006h" in tty.display, "SGR mouse reporting was enabled"
        assert re.search(wanted, tty.display) and not re.search(unwanted, tty.display), \
            f"{colours}: the colours are written as {wanted!r} and never as {unwanted!r}"
        print(f"PASS with {colours} the Gallery drew its first frame on the terminal, in its colours, with SGR mouse reporting on")

        tty.send(b"\x1b[B")                       # Down: the second entry opens
        tty.read_until("Text, active".encode())
        print("PASS Down opened the next entry")

        tty.send(b"\x1b[<0;60;12M\x1b[<0;60;12m")  # press and release on the scene view
        tty.drain(1.0)
        tty.set_size(180, 50)
        tty.drain(1.5)
        tty.send(b"\x1b[C")                       # a key to the focused scene
        tty.drain(0.5)
        tty.send(b"\x11")                         # Ctrl+Q
        code, err = tty.finish()
        assert code == 0, f"exit {code}: {err}"
        assert tty.display.rfind(DISABLE) > tty.display.rfind(ENABLE), "the terminal was restored"
        report = json.load(open(report_path))
        assert report["entry"] == "widget-text-active", report
        assert report["focus"] == "scene", report
        assert report["size"] == [180, 50], report
        print(f"PASS with {colours} a click focused the scene, the resize reached {report['size'][0]}x{report['size'][1]}, "
              f"Ctrl+Q exited 0 and restored the terminal ({len(tty.display)} display bytes)")


if __name__ == "__main__":
    main(os.path.abspath(sys.argv[1]))
