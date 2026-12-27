#!/usr/bin/env python3
"""A picture through a real tmux: the program runs in tmux, tmux runs in the terminal of pictures_terminal.py, and that one
says what it holds and shows. Needs tmux 3.3, which has the option allow-passthrough; without it the test is skipped."""

import fcntl
import os
from pathlib import Path
import pty
import re
import select
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import termios
import time

import pictures_terminal as terminal

SKIPPED = 77


class Outer(terminal.Screen):
    """The terminal around tmux. It takes what tmux says of its own accord too; what makes no mark on the cells it leaves."""

    def feed(self, data):
        data = re.sub(rb"\x1b\[[?>=]?[\d;]*[ $!'\"][a-zA-Z]|\x1b\[=[\d;]*[a-zA-Z]|\x1b[()][0B]|\x1b[=>78M]|[\x0e\x0f]", b"", data)
        data = data.replace(b"\b", b"\x1b[D")
        super().feed(re.sub(rb"\x1b\]([^\x07\x1b]*)\x07", lambda m: b"\x1b]" + m.group(1) + terminal.ST, data))

    def sequence(self, own, numbers, final):
        n = [int(v or 0) for v in numbers.split(b";")]
        if own or final not in b"HCmABDGdJK":
            return
        if final == b"H":
            super().sequence(own, numbers or b"1;1", final)
        elif final == b"m":
            while n:
                kind = n.pop(0)
                if kind in (38, 48) and n and n[0] == 2:
                    value, n = n[1] << 16 | n[2] << 8 | n[3], n[4:]
                    self.ink, self.paper = (value, self.paper) if kind == 38 else (self.ink, value)
                elif kind in (38, 48):
                    n = n[2:]
                else:
                    self.ink = None if kind in (0, 39) else self.ink
                    self.paper = None if kind in (0, 49) else self.paper
        elif final in b"JK":
            self.cells = {at: cell for at, cell in self.cells.items() if final == b"K" and at[1] != self.y}
        else:
            count = max(n[0], 1)
            self.x = count - 1 if final == b"G" else self.x + count * (final == b"C") - count * (final == b"D")
            self.y = count - 1 if final == b"d" else self.y + count * (final == b"B") - count * (final == b"A")

    def put(self, text):
        """Before 3.4, tmux writes a cell again for each mark that comes to it, so for a moment some are missing."""
        if text[0] != terminal.HOLDER or len(text) == 3:
            return super().put(text)
        self.cells[self.x, self.y] = ("part", self.paper, text)
        self.x += 1

    def string(self, kind, body):
        if kind == b"_":
            super().string(kind, body)


def show(tmux, program, marks, places, directory):
    """Run the program in a tmux of its own, and end it when all of these places show a part of the picture."""
    server = [tmux, "-u", "-S", str(directory / "server"), "-f", str(directory / "conf")]
    (directory / "conf").write_text('set -g allow-passthrough on\nset -g status off\nset -as terminal-features ",*:RGB"\n')
    report = directory / "report"
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", terminal.ROWS, terminal.COLUMNS, terminal.COLUMNS * terminal.WIDE, terminal.ROWS * terminal.HIGH))
    env = {k: v for k, v in os.environ.items() if k not in ("NO_COLOR", "TMUX")} | {"TERM": "xterm-256color", "COLORTERM": "truecolor", "LC_ALL": "C.UTF-8"}
    command = shlex.join(["env", "COLORTERM=truecolor", program, str(terminal.KITTY), str(report), "tmux"])
    process = subprocess.Popen(server + ["new-session", command], stdin=slave, stdout=slave, stderr=slave, env=env, start_new_session=True)
    os.close(slave)
    came, seen, typed, why, end = bytearray(), None, False, None, time.monotonic() + 60
    try:
        while process.poll() is None or select.select([master], [], [], 0)[0]:
            assert time.monotonic() < end, (typed, why, bytes(came[-200:]))
            if not select.select([master], [], [], 0.1)[0]:
                if typed:
                    continue
                screen = Outer(marks)
                try:
                    screen.feed(bytes(came))
                except (AssertionError, IndexError, KeyError, ValueError) as error:
                    why = repr(error)    # It may have stopped within something. Later there is more of it.
                    continue
                if places == {at for at, cell in screen.cells.items() if cell[0] == "tile"}:
                    os.write(master, b"q")
                    typed, seen = True, screen
                continue
            try:
                data = os.read(master, 65536)
            except OSError:
                break
            if not data:
                break
            came += data
        process.wait(timeout=10)
    finally:
        subprocess.run(server + ["kill-server"], stderr=subprocess.DEVNULL, env=env)
        os.close(master)
    after = Outer(marks)
    after.feed(bytes(came))
    return seen, after, terminal.read_report(report)


def main(program, table, tmux=None):
    tmux = tmux or shutil.which("tmux")
    said = subprocess.run([tmux, "-V"], capture_output=True, text=True).stdout.strip() if tmux else "none"
    version = re.search(r"(\d+)\.(\d+)", said)
    if not version or tuple(map(int, version.groups())) < (3, 3):
        print(f"SKIP pictures_tmux: needs tmux 3.3 or later, found: {said}")
        return SKIPPED
    marks = terminal.read_marks(table)
    places = set(terminal.Run(program, terminal.KITTY, marks, {}).finish()[1])
    with tempfile.TemporaryDirectory(prefix="argand-", dir="/tmp") as directory:
        seen, after, (way, wanted) = show(tmux, program, marks, places, Path(directory))
    assert way == terminal.KITTY and seen.pictures == 1 and len(seen.stored) == 1
    terminal.compare(seen.cells, wanted)
    assert not after.stored, "tmux passed the picture on, and not that it was taken back"
    print(f"pictures_tmux passed: {len(wanted)} cells through {said}")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
