#!/usr/bin/env python3
"""Record what programs write to a terminal, and what tmux shows of it.

    python3 tests/fixtures/terminal/record.py [NAME ...]

For each session NAME.bytes is what a program wrote to a pseudoterminal while keys were pressed, and NAME.screens is
what tmux, given the same bytes, had on its screen and above it at several places: a line "@ OFFSET COLUMN ROW LINES",
the cursor and the count of lines, and then those lines as `tmux capture-pane -p -e -N` writes them. The test
terminal_sessions reads both. It needs neither tmux nor the programs: they are needed only here, to record anew.

The recorded files hold only text made here. Recording fails when a name of this machine or of its user gets in.
"""
import fcntl
import getpass
import os
import pty
import random
import select
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TMUX = shutil.which("tmux")

PROGRAM = """#include <stdio.h>

/* Counts down, and says so. */
static int count(int from)
{
\tfor (int i = from; i > 0; --i)
\t\tprintf("%d \\u2026 caf\u00e9 \u6f22\u5b57\\n", i);
\treturn 0;
}

int main(void)
{
\tconst char *name = "a string that is long enough to go over the end of a line of eighty columns, and then some more";
\tif (!name) return 1;   // never
\treturn count(10);
}
""" + "".join(f"int value_{i} = {i} * 0x{i:x};\n" for i in range(60))

PROSE = "".join(f"{i:3} \x1b[1mbold {i}\x1b[0m, \x1b[4munderlined\x1b[24m and \x1b[38;5;{i + 16}mcoloured\x1b[0m " + "word " * (i % 23) + "\n" for i in range(90))

CTRL = lambda letter: chr(ord(letter) & 31).encode()

SESSIONS = {
    "vim": (80, 24, ["vim", "-u", "NONE", "-i", "NONE", "-n", "-N", "--cmd", "set t_RV= t_u7= t_RF= t_RB=", "-c", "syntax on | set number nomore hlsearch incsearch", "count.c"],
            [b"\x04", b"\x04", b"gg", b"/count\r", b"nn", b"5dd", b"Oint added; /* \xe6\xbc\xa2 */\x1b", b"u", b":split\r", b"\x05\x05\x05", b"\x17\x17G", b":set nowrap list\r", b":%s/value/VALUE/g\r", b":qa!\r"]),
    "less": (60, 16, ["less", "-R", "prose.txt"],
             [b" ", b" ", b"b", b"j", b"j", b"k", b"/coloured\r", b"n", b"G", b"g", b"q"]),
    "nvim": (90, 30, ["nvim", "--clean", "-n", "-i", "NONE", "count.c"],
             [b"\x04", b"\x06", b"gg", b"ihello \x1b", b":vsplit\r", b"\x05\x05", b"yyP", b":set cursorline\r", b"jjj", b":qa!\r"]),
    "fzf": (70, 20, ["fzf", "--no-mouse", "--height=12", "--border", "--multi"],
            [b"wo", b"r", b"\x1b[A", b"\t", b"\t", b"\x7f\x7f\x7f", b"2", b"\r"]),
    "panes": (80, 24, [TMUX, "-L", "argand-inner", "-f", "tmux.conf", "new-session", "sh"],
              [b"cat prose.txt\r", CTRL("b") + b'"', b"cat count.c\r", CTRL("b") + b"%", b"seq 40\r", CTRL("b") + b"o", b"seq 9\r", CTRL("b") + b"z", CTRL("b") + b"z",
               b"clear\r", CTRL("b") + b"[", b"\x1b[5~", b"q", CTRL("b") + b":kill-server\r"]),
    "shell": (50, 12, ["sh"], [b"cat prose.txt\r", b"printf '\\033[1;5r\\033[5;1H'; seq 7; printf '\\033[r\\033[12;1H'\r", b"seq 1 30\r", b"echo one two three four five six seven eight nine ten eleven twelve\r",
                               b"\x1b[D\x1b[D", b"clear\r", b"echo done\r", b"exit\r"]),
}


def environment(folder):
    return {"PATH": os.environ["PATH"], "HOME": folder, "TMPDIR": folder, "TERM": "xterm-256color", "LANG": "en_US.UTF-8", "LC_ALL": "en_US.UTF-8",
            "PS1": "$ ", "SHELL": "/bin/sh", "LESSHISTFILE": "-", "COLORTERM": "truecolor", "FZF_DEFAULT_COMMAND": "cat words.txt"}


def quiet(descriptor, wait):
    out = b""
    while select.select([descriptor], [], [], wait)[0]:
        try:
            piece = os.read(descriptor, 65536)
        except OSError:
            break
        if not piece:
            break
        out += piece
        wait = min(wait, 0.5)
    return out


def play(columns, rows, command, keys):
    """The bytes of the program, and the places between the keys."""
    folder = tempfile.mkdtemp(prefix="argand-record-")
    for name, text in (("count.c", PROGRAM), ("prose.txt", PROSE), ("words.txt", "".join(f"word {i} of many\n" for i in range(50))),
                       ("tmux.conf", "set -g status-right ''\nset -g status-left 'inner '\nset -g default-terminal xterm-256color\nset -g window-status-current-format x\nset -g escape-time 0\nset -g display-time 1\nset -g default-command sh\n")):
        with open(os.path.join(folder, name), "w", encoding="utf-8") as file:
            file.write(text)
    process, descriptor = pty.fork()
    if not process:
        os.chdir(folder)
        time.sleep(0.2)
        os.execvpe(command[0], command, environment(folder))
    fcntl.ioctl(descriptor, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))
    out = quiet(descriptor, 2.5)
    places = [len(out)]
    for key in keys:
        os.write(descriptor, key)
        out += quiet(descriptor, 0.8)
        places.append(len(out))
    os.close(descriptor)
    try:
        os.kill(process, 9)
    except ProcessLookupError:
        pass
    os.waitpid(process, 0)
    shutil.rmtree(folder, ignore_errors=True)
    return out, sorted(set(places))


def noise(seed, columns, rows, count):
    """Sequences whose meaning is not in doubt, in no order: an even seed on the alternate screen, an odd one on the main
    screen with regions that begin at its top, because tmux keeps also what scrolls out of others. No tabs: tmux writes
    them out as tabs, and what they passed over is lost. No wide glyphs, of which tmux keeps the half that was not
    written over. Where tmux and xterm part, the terminal goes with xterm: a wrapped line that scrolls brings in the
    ground of the pen, lines are inserted and deleted only with the cursor in the region and take it to the first
    column, a backspace stays in its line, a line up, an insertion and an erasure with the last column full count in
    that column, and what wraps is inserted there too."""
    dice = random.Random(seed)
    out = b"" if seed % 2 else b"\x1b[?1049h"
    places = []
    for i in range(count):
        n, m = dice.randint(1, 9), dice.randint(1, 9)
        row, column = dice.randint(1, rows + 1), dice.randint(1, columns + 1)
        out += dice.choice([
            lambda: b"\x1b[49m" + bytes(dice.choice(b"abcdefghijklmnopqrstuvwxyz .-") for _ in range(dice.randint(1, columns * 2))),
            lambda: b"\x1b[49m" + "\u00e9e\u0301x\u2502".encode() * dice.randint(1, 3),
            lambda: f"\x1b[{row};{column}H".encode(),
            lambda: f"\x1b[{n}{dice.choice('ABCDEFG')}".encode(),
            lambda: f"\x1b[{row}d".encode(),
            lambda: b"\r\n" * n,
            lambda: b"\n",
            lambda: b"\r" + b"\x1bM" * dice.randint(1, 3),
            lambda: f"\x1b[{column}G\x1b[{n}{dice.choice('PX')}".encode(),
            lambda: f"\x1b[1;{min(rows, row + 1)}r\x1b[{row};{column}H\x1b[{n}{dice.choice('LM')}\r".encode(),
            lambda: f"\x1b[{column}G\x1b[{dice.randint(0, 2)}{dice.choice('JK')}".encode(),
            lambda: f"\x1b[{1 if seed % 2 else min(row, rows - 1)};{min(rows, row + m)}r".encode(),
            lambda: b"\x1b[r",
            lambda: f"\x1b[{dice.choice([0, 1, 2, 3, 4, 7, 9, 22, 23, 24, 27, 29, 31, 32, 39, 42, 45, 49, 93, 104])}m".encode(),
            lambda: f"\x1b[38;5;{dice.randint(16, 255)};48;2;{n};{m};{n * m}m".encode(),
            lambda: f"\x1b[{n + m}G".encode() + b"\b" * n,
            lambda: f"\x1b[{dice.randint(1, columns - 6)}G\x1b[{m // 4 + 1}@\x1b[4h{dice.choice(['ab', 'c', 'def'])}\x1b[4l".encode(),
            lambda: b"\r",
            lambda: dice.choice([b"\x1b7", b"\x1b8"]),
            lambda: b"\x1b[49m\x1b(0qxlk\x1b(B",
        ])()
        if i % 40 == 39:
            places.append(len(out))
    return out, places


def shown(columns, rows, data):
    """Cursor and lines of tmux after these bytes."""
    folder = tempfile.mkdtemp(prefix="argand-replay-")
    path = os.path.join(folder, "bytes")
    with open(path, "wb") as file:
        file.write(data)
    with open(os.path.join(folder, "conf"), "w", encoding="utf-8") as file:
        file.write("set -g status off\nset -g history-limit 50000\nset -g default-terminal tmux-256color\nset -g remain-on-exit on\nset -s escape-time 0\n"
                   "set -g window-size manual\nsetw -g scroll-on-clear off\nsetw -g allow-passthrough off\nsetw -g automatic-rename off\nset -s set-clipboard off\n")
    tmux = [TMUX, "-L", "argand-replay", "-f", os.path.join(folder, "conf")]
    try:
        subprocess.run([*tmux, "new-session", "-d", "-x", str(columns), "-y", str(rows), f"stty raw -echo; cat '{path}'; touch '{folder}/done'; exec sleep 100"],
                       check=True, env=environment(folder))
        for _ in range(500):
            if os.path.exists(os.path.join(folder, "done")):
                break
            time.sleep(0.01)
        time.sleep(0.15)
        place = subprocess.run([*tmux, "display-message", "-p", "#{cursor_x} #{cursor_y}"], check=True, capture_output=True, env=environment(folder)).stdout.decode().split()
        lines = subprocess.run([*tmux, "capture-pane", "-p", "-e", "-N", "-S", "-"], check=True, capture_output=True, env=environment(folder)).stdout
    finally:
        subprocess.run([*tmux, "kill-server"], check=False, capture_output=True, env=environment(folder))
        shutil.rmtree(folder, ignore_errors=True)
    return min(int(place[0]), columns - 1), int(place[1]), lines


def make(name):
    if name.startswith("noise-"):
        seed = int(name[6:])
        columns, rows = 12 + seed % 31, 5 + seed % 11
        return columns, rows, *noise(seed, columns, rows, 400)
    columns, rows, command, keys = SESSIONS[name]
    return columns, rows, *play(columns, rows, command, keys)


def record(name, columns, rows, data, places):
    for secret in (getpass.getuser(), socket.gethostname().split(".")[0], os.path.expanduser("~")):
        if secret.encode() in data:
            sys.exit(f"record: {name} names this machine or its user")
    screens = f"{columns} {rows}\n".encode()
    for place in places:
        x, y, lines = shown(columns, rows, data[:place])
        screens += f"@ {place} {x} {y} {lines.count(10)}\n".encode() + lines
    with open(os.path.join(HERE, name + ".bytes"), "wb") as file:
        file.write(data)
    with open(os.path.join(HERE, name + ".screens"), "wb") as file:
        file.write(screens)
    print(f"{name}: {len(data)} bytes, {len(places)} screens in {len(screens)} bytes")


def main():
    wanted = sys.argv[1:] or [*SESSIONS, "noise-1", "noise-2"]
    for name in wanted:
        record(name, *make(name))


main()
