#!/usr/bin/env python3
"""A terminal that is asked whether it shows every colour, and one that is told by its person how many to be sent. This test
is the terminal: it answers as terminals do, in one piece or in many, late or never, and with keys between.

    python3 color_terminal.py PROGRAM
"""

import fcntl
import os
import pty
import re
import select
import struct
import subprocess
import sys
import termios
import time

QUESTION = b"\x1b[38;2;1;2;3m\x1bP$qm\x1b\\\x1b[0m\x1b[>c"
TRUE, SOME, FEW, NONE = b"\x1b[38;2;95;175;215;48;2;8;8;8m", b"\x1b[38;5;74;48;5;232m", re.compile(rb"\x1b\[(3[0-7]|9[0-7]);(4[0-7]|10[0-7])m"), b"38;"
CODES = {2: "true", 1: "256", 3: "16", 0: "none"}
XTERM = b"\x1b[>41;390;0c"
failed = []


def check(what, ok, found=""):
    print(f"  {'ok  ' if ok else 'FAIL'} {what}{'' if ok else f'  {found}'}", flush=True)
    if not ok:
        failed.append(what)


class Terminal:
    def __init__(self, *arguments, **env):
        self.master, self.slave = pty.openpty()
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack("HHHH", 3, 60, 0, 0))
        clean = {k: v for k, v in os.environ.items() if k not in ("COLORTERM", "NO_COLOR", "ARGAND_COLORS", "TERM_PROGRAM", "TERM_PROGRAM_VERSION", "TMUX", "TMUX_PANE")}
        self.program = subprocess.Popen(arguments, env={**clean, "TERM": "xterm-256color", "LC_ALL": "C.UTF-8", **env}, stdin=self.slave, stdout=self.slave, stderr=subprocess.PIPE)
        self.shown = b""

    def read(self, seconds):
        if select.select([self.master], [], [], seconds)[0]:
            self.shown += os.read(self.master, 65536)

    def wait(self, true, seconds=5.0):
        """Whether it came to be true."""
        end = time.monotonic() + seconds
        while not true() and time.monotonic() < end:
            self.read(0.02)
        return bool(true())

    def says(self, color, why, typed=""):
        """What it says of itself, in the picture that stands. It is written anew only where it changed, so it is read as cells."""
        return self.wait(lambda: self.row().startswith(f"[{color} {why} {typed}]"))

    def begins(self):
        """The question went out and the first picture stands: before that nothing in the program has the focus for keys."""
        return self.wait(lambda: QUESTION in self.shown and self.row()[0] == "[")

    def row(self):
        cells, x, y = [" "] * 60, 0, 0
        for own, numbers, final, text in re.findall(rb"\x1b\[([?>]?)([\d;]*)([A-Za-z])|(?:\x1bP[^\x1b]*\x1b\\)|([^\x1b])", self.shown):
            n = [int(v or 0) for v in numbers.split(b";")]
            if text == b"\r":
                x = 0
            elif text == b"\n":
                y += 1
            elif text:
                if y == 0 and x < 60:
                    cells[x] = text.decode("latin-1")
                x += 1
            elif own:
                continue
            elif final == b"H":
                y, x = max(n[0], 1) - 1, (max(n[1], 1) if len(n) > 1 else 1) - 1
            elif final == b"C":
                x += max(n[0], 1)
            elif final == b"J":
                cells = [" "] * 60
        return "".join(cells)

    def send(self, *pieces, gap=0.0):
        for piece in pieces:
            os.write(self.master, piece)
            if gap:
                self.read(gap)

    def leave(self, key=True):
        """What it left with, how long that took, and how many bytes nobody took."""
        if key:
            self.send(b"q")
        began = time.monotonic()
        self.wait(lambda: self.program.poll() is not None)
        took = time.monotonic() - began
        waiting = struct.unpack("i", fcntl.ioctl(self.slave, termios.FIONREAD, b"\0" * 4))[0]
        errors = self.program.stderr.read()
        self.program.stderr.close()
        os.close(self.slave)
        os.close(self.master)
        return self.program.returncode, took, waiting, errors


def answers(program):
    for what, answer, color, why in (
            ("silence lowers nothing", b"", 2, "assumed"),
            ("the same colour lowers nothing", b"\x1bP1$r0;38;2;1;2;3m\x1b\\" + XTERM, 2, "assumed"),
            ("nor does it with colons", b"\x1bP1$r0;38:2::1:2:3m\x1b\\" + XTERM, 2, "assumed"),
            ("a terminal that sets no colour in its answer", b"\x1bP1$r0m\x1b\\" + XTERM, 2, "assumed"),
            ("tmux 3.8 does not know the question", b"\x1bP0$r\x1b\\\x1b[>84;0;0c", 2, "assumed"),
            ("another colour, by its number, is a no", b"\x1bP1$r0;38;5;16m\x1b\\" + XTERM, 1, "answered"),
            ("and with colons", b"\x1bP1$r0;1;38:5:16m\x1b\\" + XTERM, 1, "answered"),
            ("and one of the first sixteen", b"\x1bP1$r0;30m\x1b\\" + XTERM, 1, "answered"),
            ("GNU screen 4.0 is known by its number", b"\x1b[>83;40003;0c", 1, "answered"),
            ("GNU screen 5 is another", b"\x1b[>83;50000;0c", 2, "assumed"),
            ("an answer that is no answer", b"\x1bP1$rx;;38m\x1b\\\x1b[>c", 2, "assumed")):
        t = Terminal(program)
        t.begins()
        first = t.says(2, "assumed")
        t.send(answer) if answer else t.read(0.1)
        said = t.says(color, why)
        code, _, waiting, errors = t.leave()
        check(what, first and said and not code and not waiting, f"{first} {t.row()!r} {code} {waiting} {errors}")
        check("  and that is how it is drawn", TRUE in t.shown and (SOME in t.shown) == (color == 1), t.shown[-300:])


def split(program):
    answer = b"\x1bP1$r0;38;5;16m\x1b\\"
    t = Terminal(program)
    t.begins()
    t.send(b"x", *(bytes([b]) for b in answer), b"y", *(bytes([b]) for b in XTERM), b"z", gap=0.004)
    said = t.says(1, "answered", "xyz")
    check("an answer in many pieces, and every key that was typed between", said, t.row())
    code, _, waiting, _ = t.leave()
    check("  and it leaves well", not code and not waiting, f"{code} {waiting}")

    t = Terminal(program)
    t.begins()
    t.send(b"x" + answer + b"y" + XTERM + b"z")
    check("all of it in one read", t.says(1, "answered", "xyz"), t.row())
    t.leave()

    t = Terminal(program, "pictures")
    t.begins()
    t.wait(lambda: b"\x1b[c" in t.shown)
    t.send(b"x" + answer + XTERM + b"y\x1bP>|Plain 1\x1b\\\x1b[?62;22cz")
    check("while it is asked about pictures too", t.says(1, "answered", "xyz"), t.row())
    t.leave()


def leaving(program):
    t = Terminal(program)
    t.begins()
    t.send(b"q")
    t.read(0.08)
    t.send(b"\x1bP1$r0;38;2;1;2;3m\x1b\\" + XTERM)
    code, took, waiting, _ = t.leave(key=False)
    check("an answer that comes while it closes is not left for the shell", not code and not waiting, f"{code} {waiting}")
    t = Terminal(program)
    t.begins()
    code, took, waiting, _ = t.leave()
    check("and a silent terminal is not waited for long", not code and took < 1, f"{code} {took}")


def asked(program):
    for what, env, color, why in (("a terminal known by its name is not asked", {"TERM": "xterm-kitty"}, 2, "TERM"),
                                  ("nor one that shows none", {"TERM": "vt100"}, 0, "TERM"),
                                  ("nor where the person chose", {"ARGAND_COLORS": "truecolor"}, 2, "chosen"),
                                  ("nor with NO_COLOR", {"NO_COLOR": "1", "COLORTERM": "truecolor"}, 0, "NO_COLOR")):
        t = Terminal(program, **env)
        said = t.says(color, why)
        code = t.leave()[0]
        check(what, said and QUESTION not in t.shown and not code, f"{t.row()!r} {code}")
    t = Terminal(program, COLORTERM="truecolor")
    t.begins()
    t.says(2, "COLORTERM")
    t.send(b"\x1b[>83;40003;0c")
    check("COLORTERM that a GNU screen has from outside does not count against its answer", t.says(1, "answered"), t.row())
    t.leave()


def drawn(t, color):
    return {2: TRUE in t.shown, 1: SOME in t.shown, 3: bool(FEW.search(t.shown)) and NONE not in t.shown, 0: NONE not in t.shown and not FEW.search(t.shown)}[color]


def changing(program):
    for start, answer, auto in (({}, b"\x1bP1$r0;38;5;16m\x1b\\" + XTERM, (1, "answered")), ({}, XTERM, (2, "assumed")), ({"TERM": "linux"}, b"", (3, "TERM")), ({"NO_COLOR": "1"}, b"", (0, "NO_COLOR"))):
        t = Terminal(program, **start)
        t.says(2, "assumed") if not start else None
        t.send(answer) if answer else None
        check(f"at first {CODES[auto[0]]}, {auto[1]}", t.says(*auto), t.row())
        typed = ""
        for key, color in (("t", 2), ("6", 3), ("2", 1), ("n", 0), ("t", 2), ("a", auto[0]), ("6", 3), ("a", auto[0])):
            t.wait(lambda: False, 0.03)
            before, was = t.shown, t.row()[1]
            typed += key
            t.send(key.encode())
            said = t.says(color, auto[1] if key == "a" else "chosen", typed)
            late = Terminal.__new__(Terminal)
            late.shown = t.shown[len(before):]
            check(f"  then {CODES[color]}", said and (was == str(color) or drawn(late, color)), f"{t.row()!r} {late.shown[-200:]}")
        code = t.leave()[0]
        check("  and it leaves well", not code, code)


if __name__ == "__main__":
    program = os.path.abspath(sys.argv[1])
    for part in (answers, split, leaving, asked, changing):
        print(part.__name__)
        part(program)
    print(f"color_terminal: {len(failed)} FAIL" if failed else "color_terminal: all right")
    sys.exit(bool(failed))
