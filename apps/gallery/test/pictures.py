#!/usr/bin/env python3
"""The postcard in the Gallery, with this file as the terminal: it is asked what it can do, answers as one with kitty's
graphics, with iTerm2's or with sixels would, or says nothing, and counts the cells whose pixels it was given."""

import argparse
import fcntl
import os
import pty
import re
import struct
import subprocess
import sys
import tempfile
import termios
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "tests", "consumer"))
import pictures_terminal as terminal  # noqa: E402

COLUMNS, ROWS, WIDE, HIGH = 100, 30, 9, 21       # a cell that is not twice as high as it is wide
ST = terminal.ST
CREAM = (244, 236, 220)                          # the edge of the stamp
ATTRIBUTES, ONE, HOLDERS = terminal.ATTRIBUTES, terminal.ONE, terminal.HOLDERS
SILENT = {name: b"" for name in (terminal.NAME, terminal.CELL, ATTRIBUTES, ONE, HOLDERS, terminal.FEATURES, terminal.POINTS, terminal.COLORS, terminal.LARGEST)}
SIZE = SILENT | {terminal.CELL: b"\x1b[6;%d;%dt" % (HIGH, WIDE)}
TERMINALS = {
    "kitty": SIZE | {terminal.NAME: b"\x1bP>|kitty(0.52.1)" + ST, ATTRIBUTES: b"\x1b[?62;52c", ONE: b"\x1b_Gi=31;OK" + ST, HOLDERS: b"\x1b_Gi=32,e=T,U=1;OK" + ST},
    "iterm": SIZE | {terminal.NAME: b"\x1bP>|iTerm2 3.5.10" + ST, ATTRIBUTES: b"\x1b[?62;4c",
                     terminal.FEATURES: b"\x1b]1337;Capabilities=T3CwLrMSc7UUw9Ts3BFGsGoSyHNoSxF" + ST, terminal.POINTS: b"\x1b]1337;ReportCellSize=21.0;9.0;1.0" + ST},
    "sixel": SIZE | {terminal.NAME: b"\x1bP>|foot(1.16.2)" + ST, ATTRIBUTES: b"\x1b[?62;4;22c", terminal.COLORS: b"\x1b[?1;0;1024S", terminal.LARGEST: b"\x1b[?2;0;10000;10000S"},
    "silent": SILENT,
}


class Screen(terminal.Screen):
    """The Gallery sends more than pictures. What does not change a cell is let by."""

    def sequence(self, own, numbers, final):
        if final in b"mHC" and not own or (own, final) in ((b">", b"q"), (b"?", b"S")) or (final in b"tc" and not own) or numbers == b"1049":
            super().sequence(own, numbers, final)
        elif (own, final) == (b"", b"J"):
            self.cells = {}

    def string(self, kind, body):
        # Neither a title nor the question how it shows colours (DECRQSS) is a picture.
        if (kind != b"]" or body.startswith(b"1337;")) and (kind, body[:2]) != (b"P", b"$q"):
            super().string(kind, body)

    def drawn(self):
        return {at: cell[-1] for at, cell in self.cells.items() if cell[0] != "text"}


class InTmux(Screen):
    """Behind tmux: what is wrapped for it is passed on without the wrapping, and a picture that is not is thrown away."""

    WRAPPED = re.compile(rb"\x1bPtmux;((?:[^\x1b]|\x1b\x1b)*)\x1b\\")
    rest = b""      # The begin of a string whose end has not come yet.

    def feed(self, data):
        data, self.rest, at = self.rest + data, b"", 0
        while at < len(data):
            begin = min(i for i in (data.find(b"\x1bPtmux;", at), data.find(b"\x1b_", at), len(data)) if i >= 0)
            super().feed(data[at:begin])
            if begin == len(data):
                return
            wrapped, end = self.WRAPPED.match(data, begin), data.find(ST, begin)
            if data[begin:begin + 2] == b"\x1b_":
                at = end + 2 if end >= 0 else None
            else:
                at = wrapped.end() if wrapped else None
            if at is None:
                self.rest = data[begin:]
                return
            if wrapped:
                super().feed(wrapped.group(1).replace(b"\x1b\x1b", b"\x1b"))


# What tmux says when it is asked whether it passes pictures on and which terminals it is in, and whether pictures come
# of it. The last ones: it fails, and it does not answer.
IN_TMUX = [
    ("on\nghostty 1.4.0\n", True), ("all\nkitty(0.28.1)\nghostty 1.4.0\n", True),
    ("off\nghostty 1.4.0\n", False), ("on\nkitty(0.27.1)\n", False), ("on\nghostty 1.4.0\nXTerm(390)\n", False), ("on\n\n", False),
    ("on\n", False), ("ghostty 1.4.0\n", False), ("on\nghostty 1.4.0\n; exit 1", False), ("on\nghostty 1.4.0\n; exec sleep 600", False),
    ("on\nghostty 1.4.0\n; exec sleep 600 >&-", False),
]
ASKED = "show-options -Apv -t %7 allow-passthrough ; list-clients -t %7 -F #{client_termtype}"


def stand_in(folder, said):
    """A tmux that is asked and answers this."""
    text, _, then = said.partition("; ")
    with open(os.path.join(folder, "tmux"), "w") as f:
        f.write(f"#!/bin/sh\necho $$ >> '{folder}/asked'\n[ \"$*\" = '{ASKED}' ] || exit 2\nprintf '%s' '{text}'\n{then}\n")
    os.chmod(f.name, 0o755)
    return {"TMUX": "/tmp/none,1,0", "TMUX_PANE": "%7", "PATH": folder + os.pathsep + os.environ["PATH"]}


def in_tmux(gallery, marks, said, pictures, more=(), asked=True, **without):
    with tempfile.TemporaryDirectory() as folder:
        run = Run(gallery, marks, SILENT, ["--inside", *more], InTmux, **stand_in(folder, said) | without)
        if pictures:
            run.until(lambda screen: len(screen.drawn()) > 1000)
        else:
            run.until(lambda screen: any(cell[0] == "text" and cell[2] == "▌" for cell in screen.cells.values()))
            for _ in range(10):
                run.read(0.1)
            assert not run.screen.pictures and not run.screen.drawn(), said
        run.end()
        assert os.path.exists(os.path.join(folder, "asked")) == asked, said
        for process in open(os.path.join(folder, "asked")).read().split() if asked else []:
            try:
                os.kill(int(process), 0)
            except ProcessLookupError:
                continue
            raise AssertionError("tmux was left running: " + said)


class Run(terminal.Run):
    def __init__(self, gallery, marks, answers, more, screen=Screen, **said):
        self.report = tempfile.TemporaryDirectory()
        self.master, slave = pty.openpty()
        fcntl.ioctl(self.master, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLUMNS, COLUMNS * WIDE, ROWS * HIGH))
        env = {k: v for k, v in os.environ.items() if k not in ("NO_COLOR", "TMUX", "TERM_PROGRAM")}
        env |= {"TERM": "xterm-256color", "COLORTERM": "truecolor", "LC_ALL": "C.UTF-8", "ARGAND_KIT_ANONYMOUS": "1", "XDG_DATA_HOME": self.report.name, "HOME": self.report.name} | said
        self.process = subprocess.Popen([gallery, "--exhibit", "postcard", *more], stdin=slave, stdout=slave, stderr=subprocess.PIPE, env=env, start_new_session=True)
        os.close(slave)
        self.screen, self.answers, self.pending, self.silent = screen(marks), answers, b"", False

    def type(self, keys):
        os.write(self.master, keys)

    def settle(self):
        """Read until nothing comes any more: what is shown stands still."""
        end = time.monotonic() + 60
        while self.read(0.6):
            assert time.monotonic() < end, "it does not come to rest"

    def end(self):
        self.type(b"\x11")
        while self.process.poll() is None or self.read(0.1):
            self.read(0.1)
        self.process.stderr.close()
        os.close(self.master)
        assert self.process.returncode == 0 and not self.screen.stored, "a picture was left in the terminal"
        self.report.cleanup()


def stamp_shape(tiles):
    """How wide and how high the stamp is that fills most of the card, by the pixels of its edge."""
    left = [at for at in tiles if at[0] < COLUMNS * 7 // 10]
    found = [(x * WIDE + i, y * HIGH + j) for x, y in left for j, line in enumerate(tiles[x, y]) for i, p in enumerate(line)
             if max(abs(p[k] - CREAM[k]) for k in range(3)) < 16]
    return (max(x for x, _ in found) - min(x for x, _ in found) + 1, max(y for _, y in found) - min(y for _, y in found) + 1) if found else (0, 1)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--gallery", required=True)
    parser.add_argument("--marks", required=True)
    args = parser.parse_args()
    marks = terminal.read_marks(args.marks)
    terminal.COLUMNS, terminal.ROWS, terminal.WIDE, terminal.HIGH = COLUMNS, ROWS, WIDE, HIGH
    for name, answers in TERMINALS.items():
        run = Run(args.gallery, marks, answers, ["--inside"])
        if name == "silent":
            run.until(lambda screen: any(cell[0] == "text" and cell[2] == "▌" for cell in screen.cells.values()))
            run.type(b"  ")
            for _ in range(30):
                run.read(0.1)
            assert not run.screen.pictures and not run.screen.drawn()
        else:
            # The photograph and the stamp beside it; then the film; then the stamp alone, as wide to its height as it is.
            run.until(lambda screen: len(screen.drawn()) > 1000)
            shown = run.screen.pictures
            run.type(b" ")
            run.until(lambda screen: screen.pictures > shown + 8)
            run.type(b" ")
            run.settle()
            wide, high = stamp_shape(run.screen.drawn())
            assert wide > 200 and abs(wide / high - 22 / 26) < .02, (wide, high)
        run.end()
        print(name, "passed")
    # tmux answers for itself, and is asked what it is in. A way named by hand is taken without asking.
    for said, pictures in IN_TMUX:
        in_tmux(args.gallery, marks, said, pictures)
    in_tmux(args.gallery, marks, "off\n", True, ["--pictures", "kitty"], asked=False)
    in_tmux(args.gallery, marks, "on\nghostty 1.4.0\n", False, ["--pictures", "characters"], asked=False)
    in_tmux(args.gallery, marks, "on\nghostty 1.4.0\n", True, ["--pictures", "ask"])
    in_tmux(args.gallery, marks, "on\nghostty 1.4.0\n", False, asked=False, TMUX_PANE="")
    print("tmux passed")
    # In the hall the piece is a card among others, some of which are drawn on another thread.
    run = Run(args.gallery, marks, TERMINALS["kitty"], [])
    run.until(lambda screen: len(screen.drawn()) > 150)
    run.type(b"\x1b[D")
    for _ in range(20):
        run.read(0.1)
    run.type(b"\x1b[C")
    run.until(lambda screen: len(screen.drawn()) > 150)
    run.end()
    print("hall passed")


if __name__ == "__main__":
    main()
