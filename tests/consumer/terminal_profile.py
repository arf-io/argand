#!/usr/bin/env python3
"""Verify an installed consumer's suggested settings and rendered fallbacks."""

import errno
import fcntl
import os
from pathlib import Path
import pty
import re
import select
import shlex
import struct
import subprocess
import sys
import tempfile
import termios
import time
import unicodedata


UNICODE = "café 界 ⠿ ▀|"
ASCII = "caf? ?? ? ?|"
BASIC_UNICODE = "café 界 ? ?|"
CSI = re.compile(r"\x1b\[(\??)([0-9;]*)([A-Za-z])")
RGB = b"38;2;95;175;215"
INDEX = b"38;5;74"
SIXTEEN = re.compile(rb"\x1b\[(?:3[0-7]|9[0-7]);(?:4[0-7]|10[0-7])m")


def environment(term="xterm-256color", color="", locale="C.UTF-8", no_color="", colors="", program="", version=""):
    return dict(os.environ, TERM=term, COLORTERM=color, LC_ALL=locale, LC_CTYPE="",
                LANG="C.UTF-8", NO_COLOR=no_color, ARGAND_COLORS=colors, TERM_PROGRAM=program,
                TERM_PROGRAM_VERSION=version)


def pty_capture(executable, env, *args, input_tty=True):
    master, slave = pty.openpty()
    try:
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 3, 24, 0, 0))
        completed = subprocess.run([executable, *args], env=env, stdout=slave,
                                   stdin=slave if input_tty else subprocess.DEVNULL,
                                   stderr=subprocess.PIPE, timeout=8, check=True)
        display = bytearray()
        while select.select([master], [], [], 0)[0]:
            try:
                chunk = os.read(master, 65536)
            except OSError as failure:
                if failure.errno != errno.EIO:
                    raise
                break
            if not chunk:
                break
            display.extend(chunk)
        return bytes(display), completed.stderr
    finally:
        os.close(master)
        os.close(slave)


# The marks of letters the probe names for a kind of terminal: bold 1, italic 2, underline 4, strike 8.
LETTERS = {"xterm-256color": 15, "xterm-kitty": 15, "xterm-ghostty": 15, "alacritty": 15, "xterm": 15, "vt100": 5, "dumb": 0, "linux": 1, "custom-256color": 5}


def check_report(raw, expected, letters=0):
    report = tuple(map(int, raw.split()))
    assert report == expected + (letters,), (expected, letters, report)


def check_rows(raw, expected, *, active=False):
    rows = [line.rstrip() for line in raw.decode().splitlines() if line.strip()]
    assert rows == ["Queue active" if active else "Queue ready", expected], rows


def replay(raw, columns=24, rows=3):
    """The visible rows after a terminal of this size received raw: CUP, CUF, CR, LF, ED and modes."""
    screen = [[" "] * columns for _ in range(rows)]
    x = y = 0
    text = raw.decode("utf-8")
    i = 0
    while i < len(text):
        if text[i] == "\x1b":
            match = CSI.match(text, i)
            assert match, text[i:i + 16]
            private, parameters, final = match.groups()
            values = [int(value) if value else 0 for value in parameters.split(";")] if parameters else []
            if private:
                assert final in "hl", match.group()
            elif final == "H":
                y = max(values[0], 1) - 1 if values else 0
                x = max(values[1], 1) - 1 if len(values) > 1 else 0
            elif final == "C":
                x += max(values[0], 1) if values else 1
            elif final == "J":
                assert values in ([], [0], [2]), match.group()
                for row in range(rows):
                    for column in range(columns):
                        if values == [2] or row > y or (row == y and column >= x):
                            screen[row][column] = " "
            else:
                assert final == "m", match.group()
            i = match.end()
            continue
        character = text[i]
        if character == "\r":
            x = 0
        elif character == "\n":
            y += 1
        elif unicodedata.combining(character):
            screen[y][x - 1] += character
        else:
            screen[y][x] = character
            if unicodedata.east_asian_width(character) in "WF":
                screen[y][x + 1] = ""
                x += 1
            x += 1
        i += 1
    return "\n".join("".join(row) for row in screen).encode()


def check_paint(raw, mode, glyphs, *, active=False, hosted=False):
    if mode == "plain":
        assert b"\x1b" not in raw, raw
        check_rows(raw, glyphs, active=active)
        return
    if hosted:
        # The host presents differentially in a synchronized frame: no clear.
        assert b"\x1b[2J" not in raw and b"\x1b[?2026h" in raw and b"\x1b[?2026l" in raw, raw
    else:
        assert b"\x1b[2J" in raw, raw
    if mode == "truecolor":
        assert RGB in raw and INDEX not in raw, raw
    elif mode == "indexed":
        assert INDEX in raw and RGB not in raw, raw
    elif mode == "sixteen":
        assert SIXTEEN.search(raw) and b"38;" not in raw and b"48;" not in raw, raw
    else:
        assert b"38;" not in raw and b"48;" not in raw, raw
    check_rows(replay(raw), glyphs, active=active)


def capture_profiles(executable):
    cases = (
        ("truecolor", environment(color="truecolor"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        # A name that ends in 256color is all that arrives over SSH, from nearly every terminal that shows every color.
        ("truecolor", environment(), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("indexed", environment(colors="256"), (1,1,1,1,1,1,1,1,1,1), UNICODE, (), True),
        ("sixteen", environment(colors="16"), (1,1,1,1,3,1,1,1,1,1), UNICODE, (), True),
        ("mono", environment(color="truecolor", colors="none"), (1,1,1,1,0,1,1,1,1,1), UNICODE, (), True),
        ("truecolor", environment(colors="truecolor", no_color="1"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("truecolor", environment(colors="as you like"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("indexed", environment(program="Apple_Terminal", version="455.1"), (1,1,1,1,1,1,1,1,1,1), UNICODE, (), True),
        ("truecolor", environment(program="Apple_Terminal", version="488.9"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("sixteen", environment(term="linux"), (1,1,1,1,3,1,0,0,0,0), BASIC_UNICODE, (), True),
        # As over SSH, which passes on TERM and not COLORTERM.
        ("truecolor", environment(term="xterm-kitty"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("truecolor", environment(term="xterm-ghostty"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("truecolor", environment(term="alacritty"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("mono", environment(term="alacritty", no_color="1"), (1,1,1,1,0,1,1,1,1,1), UNICODE, (), True),
        ("truecolor", environment(term="xterm"), (1,1,1,1,2,1,1,1,1,1), UNICODE, (), True),
        ("mono", environment(color="truecolor", no_color="0"), (1,1,1,1,0,1,1,1,1,1), UNICODE, (), True),
        ("mono", environment(term="vt100", locale="C"), (1,1,1,1,0,0,0,0,0,0), ASCII, ("full",), True),
        ("mono", environment(term="vt100", locale="C@variant.UTF-8"), (1,1,1,1,0,0,0,0,0,0), ASCII, (), True),
        ("mono", environment(term="vt100"), (1,1,1,1,0,1,0,0,0,0), BASIC_UNICODE, (), True),
        ("plain", environment(term="dumb"), (1,1,0,0,0,1,1,1,0,0), UNICODE, (), True),
        # A name that nobody told this program of is a terminal, with the plain controls and every color.
        ("truecolor", environment(term="custom-256color"), (1,1,1,1,2,1,0,0,0,0), BASIC_UNICODE, (), True),
        ("truecolor", environment(term="dumb", locale="C", no_color="1"), (1,1,1,1,2,1,1,1,1,1),
         UNICODE, ("hints",), True),
        ("truecolor", environment(), (0,1,0,1,2,1,1,1,0,0), UNICODE, (), False),
    )
    for mode, env, report, glyphs, args, input_tty in cases:
        output, diagnostics = pty_capture(executable, env, *args, input_tty=input_tty)
        # Explicit hints say xterm whatever the environment says; where output is not driven as a terminal, no marks.
        check_report(diagnostics, report, LETTERS["xterm-256color" if args == ("hints",) else env["TERM"]] if report[3] else 0)
        check_paint(output, mode, glyphs, active=args == ("full",), hosted=bool(report[2]))
        print(f"PASS PTY {mode} TERM={env['TERM']} arguments={args} input_tty={input_tty} {glyphs}")

    pipe = subprocess.run([executable], env=environment(color="truecolor"), stdin=subprocess.DEVNULL,
                          capture_output=True, timeout=8, check=True)
    check_report(pipe.stderr, (0,0,0,0,0,1,1,1,0,0))
    check_paint(pipe.stdout, "plain", UNICODE)
    print("PASS redirected pipe: readable Unicode rows without terminal controls")


def tmux_profiles(executable, tmux):
    with tempfile.TemporaryDirectory(prefix="argand-m5-terminal-", dir="/tmp") as temporary:
        directory = Path(temporary)
        server = (tmux, "-u", "-S", str(directory / "server"), "-f", "/dev/null")
        env = dict(os.environ)
        env.pop("TMUX", None)
        env.pop("TMUX_PANE", None)

        def run(*arguments):
            return subprocess.run([*server, *arguments], env=env, capture_output=True,
                                  timeout=8, check=True).stdout

        try:
            for name, color, no_color, colors, sample in (("truecolor", "", "", "", RGB),
                                                          ("indexed", "", "", "256", INDEX),
                                                          ("mono", "", "1", "", None)):
                result, report = directory / f"{name}.exit", directory / f"{name}.report"
                options = shlex.join(["env", "TERM=tmux-256color", f"COLORTERM={color}",
                                      f"NO_COLOR={no_color}", f"ARGAND_COLORS={colors}", "LC_ALL=C.UTF-8", executable])
                command = (f"{options} 2>{shlex.quote(str(report))}; "
                           f"printf '%s' \"$?\" >{shlex.quote(str(result))}; read -r unused")
                run("new-session", "-d", "-x", "24", "-y", "5", "-s", name, "/bin/sh", "-c", command)
                deadline = time.monotonic() + 8
                while not result.exists() or not result.stat().st_size:
                    if time.monotonic() >= deadline:
                        raise TimeoutError(f"tmux {name} consumer did not report its exit")
                    time.sleep(0.025)
                assert result.read_text() == "0", report.read_bytes()
                plain = run("capture-pane", "-t", name + ":0.0", "-p")
                check_rows(plain, UNICODE)
                styles = run("capture-pane", "-t", name + ":0.0", "-e", "-p")
                if sample:
                    assert sample in styles, styles
                else:
                    assert b"38;" not in styles and b"48;" not in styles, styles
                print(f"PASS tmux {name} visible cells:\n{plain.decode().rstrip()}\nstyle={sample!r}")
        finally:
            subprocess.run([*server, "kill-server"], env=env, capture_output=True, timeout=8, check=False)


if __name__ == "__main__":
    executable = str(Path(sys.argv[1]).resolve())
    if len(sys.argv) == 3:
        tmux_profiles(executable, sys.argv[2])
    else:
        capture_profiles(executable)
