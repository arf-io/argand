#!/usr/bin/env python3
"""Drive an installed POSIX host consumer through a real pseudoterminal."""

import fcntl
import json
import os
from pathlib import Path
import pty
import re
import select
import signal
import struct
import subprocess
import sys
import termios
import time


ENABLE = b"\x1b[?1049h\x1b[?25l\x1b[?1004h\x1b[?2004h\x1b[?1002h\x1b[?1006h"
DISABLE = b"\x1b[0m\x1b[?1006l\x1b[?1002l\x1b[?2004l\x1b[?1004l\x1b[?25h\x1b[?1049l"
# Any-motion tracking takes the place of button tracking in the restore order.
HOVER_DISABLE = b"\x1b[0m\x1b[?1006l\x1b[?1003l\x1b[?2004l\x1b[?1004l\x1b[?25h\x1b[?1049l"
# Where links are on, the last frame may have broken off inside one, and what the shell prints would belong to it.
LINK_DISABLE = DISABLE.replace(b"\x1b[0m", b"\x1b[0m\x1b]8;;\x1b\\", 1)
SYNC_BEGIN, SYNC_END = b"\x1b[?2026h", b"\x1b[?2026l"
PRESS = b"\x1b[<0;2;2M"


class Terminal:
    def __init__(self, executable, *options):
        self.shared_output = "alias-output" not in options
        self.master, self.slave = pty.openpty()
        self.set_size(10, 4)
        self.original_termios = termios.tcgetattr(self.slave)
        # Some kernels record whether the open description has written data.
        assert os.write(self.slave, b".") == 1 and os.read(self.master, 1) == b"."
        self.original_flags = fcntl.fcntl(self.slave, fcntl.F_GETFL)
        command_fd, self.commands = os.pipe()
        try:
            self.process = subprocess.Popen(
                [executable, str(command_fd), *options], stdin=self.slave, stdout=self.slave,
                stderr=subprocess.PIPE, pass_fds=(command_fd,), start_new_session=True,
            )
        finally:
            os.close(command_fd)
        self.control = bytearray()
        self.display = bytearray()

    def __enter__(self):
        try:
            assert self.read_line() == b"READY"
            self.drain_display()
            assert self.display == ENABLE, self.display
            raw = termios.tcgetattr(self.slave)
            assert not raw[3] & (termios.ICANON | termios.ECHO | termios.ISIG)
            assert not raw[1] & termios.OPOST
            flags = fcntl.fcntl(self.slave, fcntl.F_GETFL)
            assert bool(flags & os.O_NONBLOCK) == self.shared_output
            return self
        except BaseException:
            self.__exit__(*sys.exc_info())
            raise

    def __exit__(self, *_):
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait(timeout=3)
        self.process.stderr.close()
        os.close(self.commands)
        os.close(self.slave)
        if self.master is not None:
            os.close(self.master)

    def set_size(self, columns, rows):
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))

    def read_line(self):
        deadline = time.monotonic() + 5
        error = self.process.stderr.fileno()
        while b"\n" not in self.control:
            sources = [error] if self.master is None else [error, self.master]
            ready, _, _ = select.select(sources, [], [], max(0, deadline - time.monotonic()))
            if not ready or time.monotonic() >= deadline:
                raise TimeoutError(f"Consumer report deadline expired. Last display bytes: {self.display[-100:]!r}")
            if self.master in ready:
                self.display.extend(os.read(self.master, 65536))
            if error in ready:
                chunk = os.read(error, 65536)
                if not chunk:
                    raise RuntimeError(f"Consumer exited {self.process.poll()}. Report: {self.control!r}")
                self.control.extend(chunk)
        line, _, extra = self.control.partition(b"\n")
        self.control = extra
        return bytes(line)

    def drain_display(self):
        while self.master is not None and select.select([self.master], [], [], 0)[0]:
            data = os.read(self.master, 65536)
            if not data:
                break
            self.display.extend(data)

    def send_input(self, data):
        assert os.write(self.master, data) == len(data)
        assert select.select([self.slave], [], [], 2)[0], f"TTY did not make input {data!r} readable"

    def mark(self):
        self.drain_display()
        return len(self.display)

    def output_since(self, mark):
        self.drain_display()
        return bytes(self.display[mark:])

    def tune(self, present_mode=0, unsynchronized=0, any_motion=0, tolerance=0, keep_up=0, **expected):
        os.write(self.commands, f"t {present_mode} {unsynchronized} {any_motion} {tolerance} {keep_up}\n".encode())
        return self.expect(**({"result": 0} | expected))

    def step(self, now, data=b"", **expected):
        if data:
            self.send_input(data)
        os.write(self.commands, f"s {now}\n".encode())
        return self.expect(**({"result": 0} | expected))

    def expect(self, **expected):
        line = self.read_line()
        try:
            report = json.loads(line)
        except ValueError as exc:
            raise RuntimeError(f"Unexpected consumer report {line!r}") from exc
        for field, value in expected.items():
            assert report[field] == value, (field, value, report)
        return report

    def finish(self, restore=None, controlling=False, disable=DISABLE):
        if restore is None:
            restore = self.master is not None
        if restore:
            self.drain_display()
            assert self.display.endswith(disable), self.display[-100:]
            # Darwin sets PENDIN on return to canonical mode. A byte-count
            # query lets the line discipline reprocess its queue without consuming it.
            fcntl.ioctl(self.slave, termios.FIONREAD, struct.pack("i", 0))
            restored = termios.tcgetattr(self.slave)
            assert restored == self.original_termios, (self.original_termios, restored)
        flags = fcntl.fcntl(self.slave, fcntl.F_GETFL)
        assert flags == self.original_flags, (self.original_flags, flags)
        if controlling:
            os.write(self.commands, b"d")
        assert self.process.wait(timeout=3) == 0
        assert self.process.stderr.read() == b""
        assert not self.control, self.control

    def initialize(self):
        # The first frame writes every cell: 10 x 4.
        self.step(10, events=0, resized=1, presented=1, columns=10, rows=4, updates=1, resize_events=1,
                  frames=1, last_cells=40)


def normal(executable):
    with Terminal(executable) as tty:
        tty.initialize()
        tty.step(11, b"\xc3", events=0, presented=0, keys=0, frames=1)
        tty.step(12, b"\xa9", events=1, keys=1, last_key=0xe9, texts=1)
        tty.step(13, b"\x1b[200~a\0\xc3", events=0, pastes=0)
        tty.step(14, b"\xa9\n\x1b[201~", events=1, pastes=1)
        tty.step(15, b"x", events=1, reserved=1, keys=1, texts=1)
        tty.step(16, b"\x1b[8;20;20t", events=0, resized=0, columns=10, rows=4)
        tty.step(17, PRESS, downs=1, capture=1)
        malformed = b"\x1b[<0;0;2M\x1b[?999J\xc0\xaf\x1b[200~\xc0\xaf\x1b[201~"
        tty.step(17, malformed, events=0, keys=1, texts=1, pastes=1, downs=1, capture=1)
        tty.step(18, b"\x1b[<32;100;50M", moves=1, capture=1)
        tty.step(19, b"\x1b[<65;2;2M", wheels=1, capture=1)
        tty.step(20, b"\x1b[<0;100;50m", ups=1, capture=0, cancels=0)
        tty.step(21, b"\x03", signal=0, events=1, reserved=2, keys=1, texts=1)
        tty.step(40, b"\x1b", keys=1, deadline=65)
        tty.step(64, keys=1, deadline=65)
        tty.step(65, keys=2, last_key=0x110000, deadline=0)
        tty.set_size(12, 6)
        mark = tty.mark()
        # A resize forgets the screen: every cell is rewritten in place, without clearing.
        tty.step(66, resized=1, presented=1, columns=12, rows=6, resize_events=2, updates=1, last_cells=72)
        resized = tty.output_since(mark)
        assert resized.startswith(SYNC_BEGIN + b"\x1b[1H\x1b[0m") and resized.endswith(SYNC_END), resized
        assert b"\x1b[2J" not in resized, resized
        mark = tty.mark()
        # The clocked repaint changes one glyph: one cell, addressed, in the colours it needs. The spaces after the
        # first letter were sent without a foreground, so the letter's is still set.
        tty.step(100010, resized=0, presented=1, updates=2, last_cells=1, last_bytes=36)
        assert tty.output_since(mark) == SYNC_BEGIN + b"\x1b[1H\x1b[48;2;15;10;8mB" + SYNC_END
        tty.step(100011, PRESS, downs=2, capture=1)
        os.write(tty.commands, b"q\n")
        tty.expect(result=0, capture=0, cancels=1, focus_losses=1)
        tty.finish()
        color = b"\x1b[38;2;125;220;80;48;2;15;10;8m"
        assert color + b"A" in tty.display
        assert tty.display.count(b"\x1b[2J") == 0
        print("PASS normal: fragmented UTF-8, paste, exact shortcut reservation, malformed input during capture, "
              "drag and wheel, Escape deadline, ioctl resize with in-place repaint, one-cell differential "
              "repaint in a synchronized frame and reverse restoration")


def full_presentation(executable):
    with Terminal(executable) as tty:
        tty.tune(1, 0, 0, frames=0)
        mark = tty.mark()
        tty.initialize()
        first = tty.output_since(mark)
        assert first.startswith(SYNC_BEGIN + b"\x1b[0m\x1b[2J\x1b[1;1H"), first
        assert first.endswith(b"\x1b[0m" + SYNC_END) and first.count(b"\x1b[2J") == 1, first
        tty.tune(1, 1, 0)
        mark = tty.mark()
        tty.step(100010, presented=1, updates=2, frames=2, last_cells=40)
        second = tty.output_since(mark)
        assert second.startswith(b"\x1b[0m\x1b[2J") and b"B" in second and b"\x1b[?2026" not in second, second
        os.write(tty.commands, b"q\n")
        tty.expect(result=0, frames=2)
        tty.finish()
        print("PASS full presentation: cleared repaint per frame in one write, synchronized or not on request")


def tune_repaint(executable):
    with Terminal(executable) as tty:
        tty.initialize()
        # Tuning forgets the screen, so the next frame rewrites every cell rather than one.
        tty.tune(0, 0, 0)
        mark = tty.mark()
        tty.step(100010, presented=1, updates=2, frames=2, last_cells=40)
        repaint = tty.output_since(mark)
        assert repaint.startswith(SYNC_BEGIN + b"\x1b[1H\x1b[0m") and b"\x1b[2J" not in repaint, repaint
        os.write(tty.commands, b"q\n")
        tty.expect(result=0)
        tty.finish()
        print("PASS tune: the next frame after tuning is a full in-place repaint")


def color_tolerance(executable):
    """A color that moves by one level is let be, and put right once the picture has rested a quarter of a second."""
    for tolerance in (0, 1):
        with Terminal(executable, "fades") as tty:
            tty.tune(0, 0, 0, tolerance)
            tty.initialize()
            mark = tty.mark()
            tty.step(100010, presented=1, updates=2, frames=2, last_cells=0 if tolerance else 1)
            written = tty.output_since(mark)
            assert (written == b"") if tolerance else (b"38;2;126;220;80" in written), written
            mark = tty.mark()
            tty.step(350009, presented=0, frames=2)
            assert tty.output_since(mark) == b""
            if tolerance:
                tty.step(350010, presented=1, updates=2, frames=3, last_cells=1)
                assert b"38;2;126;220;80" in tty.output_since(mark)
            mark = tty.mark()
            tty.step(900000, presented=0)
            assert tty.output_since(mark) == b""
            os.write(tty.commands, b"q\n")
            tty.expect(result=0)
            tty.finish()
    print("PASS color tolerance: a step of one level is not written while the picture moves, and is once it rests")


def keep_up(executable):
    """While the terminal is behind no picture is made, and the next one shows how things are then."""
    question, answer = b"\x1b[5n", b"\x1b[0n"
    with Terminal(executable) as tty:
        mark = tty.mark()
        tty.tune(keep_up=1, frames=0)
        assert tty.output_since(mark) == question
        now = 10
        for columns in range(10, 41):                                       # 31 more, each with a question: 32 are open
            tty.set_size(columns, 4)
            mark = tty.mark()
            tty.step(now := now + 1, presented=1, resized=1)
            assert tty.output_since(mark).endswith(SYNC_END + question)
        mark = tty.mark()
        for columns in (41, 42, 43):
            tty.set_size(columns, 4)
            tty.step(now := now + 1, presented=0, resized=1, frames=31)
        assert tty.output_since(mark) == b""
        mark = tty.mark()
        tty.step(now := now + 1, answer, presented=1, resized=0, events=0, frames=32, last_cells=43 * 4)
        assert tty.output_since(mark).count(question) == 1
        tty.step(now := now + 1, answer * 31, presented=0, events=0)
        tty.step(now := now + 1, answer, presented=0, events=0)
        # A terminal that has answered may stand still for ten seconds, and a picture after that begins anew.
        tty.set_size(44, 4)
        tty.step(now := now + 1, presented=1)
        tty.step(now := now + 10_000_000)
        tty.set_size(45, 4)
        mark = tty.mark()
        tty.step(now := now + 1, presented=1)
        assert tty.output_since(mark).endswith(question)
        # Off again: no question, and nothing is held back.
        tty.tune()
        for columns in range(46, 90):
            tty.set_size(columns, 4)
            mark = tty.mark()
            tty.step(now := now + 1, presented=1)
            assert question not in tty.output_since(mark)
        os.write(tty.commands, b"q\n")
        tty.expect(result=0)
        tty.finish()
    with Terminal(executable) as tty:                                       # never an answer: asked no more after a second
        tty.tune(keep_up=1)
        tty.step(10, presented=1)
        tty.step(1_000_020)
        for columns in range(11, 60):
            tty.set_size(columns, 4)
            mark = tty.mark()
            tty.step(1_000_020 + columns, presented=1)
            assert question not in tty.output_since(mark)
        os.write(tty.commands, b"q\n")
        tty.expect(result=0)
        tty.finish()
    print("PASS keep up: 32 pictures ahead at the most, then one with the latest state, no question typed as a key, "
          "changed while it runs, and a terminal that never answers is sent everything")


def hover(executable):
    with Terminal(executable) as tty:
        tty.initialize()
        mark = tty.mark()
        tty.tune(0, 0, 1, hover=0, hovers=0)
        assert tty.output_since(mark) == b"\x1b[?1002l\x1b[?1003h"
        # Motion with no button held: SGR button code 35.
        tty.step(11, b"\x1b[<35;3;2M", events=1, hovers=1, hover=1, hover_x=2, hover_y=1, moves=0, capture=0)
        tty.step(12, b"\x1b[<35;4;3M", events=1, hovers=2, hover=1, hover_x=3, hover_y=2, capture=0)
        mark = tty.mark()
        tty.tune(0, 0, 0)
        assert tty.output_since(mark) == b"\x1b[?1003l\x1b[?1002h"
        mark = tty.mark()
        tty.tune(0, 0, 1)
        tty.tune(0, 0, 1)
        assert tty.output_since(mark) == b"\x1b[?1002l\x1b[?1003h"
        os.write(tty.commands, b"q\n")
        tty.expect(result=0, hovers=2)
        tty.finish(disable=HOVER_DISABLE)
        print("PASS hover: any-motion tracking on request, button-less motion updates the tree's hover node, "
              "toggling restores button tracking, close disables any-motion tracking in its place")


def links(executable):
    with Terminal(executable, "links") as tty:
        tty.initialize()
        frame = bytes(tty.display)
        opened = re.findall(rb"\x1b\]8;id=[0-9a-f]{8};([^\x1b]*)\x1b\\(.*?)\x1b\]8;;\x1b\\", frame, re.S)
        assert len(opened) == 1 and opened[0][0] == b"https://example.org/" and opened[0][1].endswith(b"A"), frame
        os.write(tty.commands, b"q\n")
        tty.expect(result=0)
        tty.finish(disable=LINK_DISABLE)
    with Terminal(executable, "links-off") as tty:
        tty.initialize()
        os.write(tty.commands, b"q\n")
        tty.expect(result=0)
        tty.finish()
        assert b"\x1b]8" not in tty.display, bytes(tty.display)
        print("PASS links: one link around its letter, closed again when the terminal is given back, and none unless asked for")


def callback_failure(executable):
    with Terminal(executable) as tty:
        tty.initialize()
        tty.step(11, PRESS, downs=1, capture=1)
        tty.step(12, b"!", result=2, cleanup=0, capture=0, cancels=1, focus_losses=1,
                 input_callbacks=1)
        tty.finish()
        print("PASS callback failure: preserved processing error and restored terminal and signals")


def input_completion(executable):
    with Terminal(executable, "after-input-failure") as tty:
        tty.initialize()
        tty.step(11, "éxé".encode(), events=3, keys=2, texts=2, reserved=1,
                 input_callbacks=3, reserved_callbacks=1)
        tty.step(12, "éé".encode(), result=2, cleanup=0, events=1, keys=3, texts=3,
                 input_callbacks=4, focus_losses=1)
        tty.finish()
        print("PASS input completion: per-event tree access and policy ordering; failure stops the batch and restores tty")

def resize_completion(executable):
    with Terminal(executable, "after-resize-failure") as tty:
        tty.initialize()
        tty.set_size(12, 6)
        tty.step(11, "é".encode(), result=2, cleanup=0, resized=1, columns=12, rows=6,
                 presented=0, resize_events=2, events=0, keys=0, input_callbacks=0, focus_losses=1)
        tty.finish()
        print("PASS resize completion: committed geometry and resize event precede policy, callback failure skips input and restores tty")

def controlling_alias(executable, direction):
    with Terminal(executable, f"alias-{direction}") as tty:
        tty.initialize()
        tty.step(11, "é".encode(), keys=1, texts=1)
        os.write(tty.commands, b"q\n")
        tty.expect(result=0, focus_losses=1)
        tty.finish(controlling=True)
        print(f"PASS controlling tty alias: /dev/tty {direction} and direct slave share ownership")


def signal_exit(executable, number):
    with Terminal(executable) as tty:
        tty.initialize()
        tty.step(11, PRESS, downs=1, capture=1)
        tty.process.send_signal(number)
        tty.step(12, signal=number, cleanup=0, capture=0, cancels=1, focus_losses=1)
        tty.finish()
        print(f"PASS {number.name}: signal observed by explicit step and terminal restored")


def hangup(executable):
    with Terminal(executable) as tty:
        tty.initialize()
        tty.step(11, PRESS, downs=1, capture=1)
        os.close(tty.master)
        tty.master = None
        tty.step(12, result=8, cleanup=8, capture=0, cancels=1, focus_losses=1)
        tty.finish()
        print("PASS transport hangup: terminal I/O failure closed the host and cancelled interaction")


if __name__ == "__main__":
    executable = str(Path(sys.argv[1]).resolve())
    normal(executable)
    full_presentation(executable)
    tune_repaint(executable)
    color_tolerance(executable)
    keep_up(executable)
    hover(executable)
    links(executable)
    controlling_alias(executable, "input")
    controlling_alias(executable, "output")
    callback_failure(executable)
    input_completion(executable)
    resize_completion(executable)
    for number in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP, signal.SIGQUIT):
        signal_exit(executable, number)
    hangup(executable)
