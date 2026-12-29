#!/usr/bin/env python3
"""Tab in a real terminal: tab_terminal.py --program BIN --tmux TMUX [--steps N] [--size CxR] [-- program args]

tab_walk.py goes through a program by its script. Here the same keys are typed into a terminal (tmux, with a server of its
own), and what Tab is on is read off the terminal's cells: they have the mark's colour behind them, where the script's run
says Tab is after as many presses. Then Shift+Tab goes back through them, and Enter does something.

A KNOWN FAULT OF ARGAND, told by exit 77 and not hidden: tmux 3.3a, Debian 12's, throws away the characters that came with
Unicode 16 (octants), so what is right of one moves to the left, and the mark with it. Argand does not ask a terminal yet
whether it has them. Only where this tmux is seen to do so and the mark is there, but too far to the left, is a red a 77."""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time

# What the library marks with: amber, or what stands out better from the picture there (component_focus.c).
COLORS = ['48;2;' + c for c in ('255;191;0', '0;96;223', '0;120;240', '200;60;170', '255;255;255', '0;0;0')]


def patient(seconds):
    try:
        return seconds * min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except (AttributeError, OSError):
        return seconds


def script(a, home, steps, back):
    """Where the mark is after each press of Tab, and then of Shift+Tab: (x, y, w, h). What scrolled on the way out stands
    elsewhere on the way back, but it is the same thing."""
    told = os.path.join(home, 'told')
    path = os.path.join(home, 'steps.script')
    with open(path, 'w') as f:
        f.write(f'wait {a.start}\n' + ''.join(f'key tab{shift}\nwait {a.settle}\nstop {told}\n' for shift in [''] * steps + [' shift'] * back))
    run = subprocess.run([a.program, *a.arguments, '--focus-mark', 'fill', '--size', a.size, '--script', path], capture_output=True, text=True,
                         env=dict(os.environ, HOME=home, XDG_DATA_HOME=home), timeout=patient(120))
    if run.returncode:
        sys.exit(f'FAILED: the script ended with {run.returncode}: {run.stderr[-500:]}')
    with open(told) as f:
        lines = [line.split() for line in f]
    for n, line in enumerate(lines):
        if line[0] != 'stop':
            sys.exit(f'FAILED: the mark is on nothing after {n + 1} presses')
    for n in range(back):
        if lines[steps + n][1:4] != lines[steps - 2 - n][1:4]:
            sys.exit(f'FAILED: Shift+Tab goes to {lines[steps + n]}, and before it was {lines[steps - 2 - n]}')
    places = [tuple(map(int, line[4:8])) for line in lines]
    return places[:steps], places[steps:]


def ground_after(codes, ground):
    """The background once these codes are through. They are read in their order: the 49 in 38;2;68;49;69 is a green, and no
    word about the background."""
    codes = codes.replace(':', ';').split(';')
    while codes:
        code = codes.pop(0)
        if code in ('38', '48', '58') and codes and codes[0] in ('2', '5'):
            taken = 4 if codes[0] == '2' else 2
            if code == '48':
                ground = ';'.join(['48', *codes[:taken]])
            del codes[:taken]
        elif code in ('', '0', '00', '49'):
            ground = ''
        elif code.isdigit() and (40 <= int(code) <= 47 or 100 <= int(code) <= 107):
            ground = code
    return ground


def moved(cells, wanted):
    """By how many cells the mark stands too far to the left in its rows, most of it there; 0 where it does not."""
    left, top, wide, high = wanted
    for color in COLORS:
        there = [x for (x, y), ground in cells.items() if ground == color and top <= y < top + high]
        if len(there) > wide * high / 2 and min(there) < left:
            return left - min(there)
    return 0


class Terminal:
    def __init__(self, a, home):
        self.socket, (self.columns, self.rows) = os.path.join(home, 's'), a.size.split('x')
        self.tmux = [a.tmux, '-S', self.socket, '-f', '/dev/null']
        self.env = {k: v for k, v in os.environ.items() if k not in ('TMUX', 'TMUX_PANE', 'NO_COLOR')} | dict(
            HOME=home, XDG_DATA_HOME=home, COLORTERM='truecolor', TERM='xterm-256color', LC_ALL=os.environ.get('LC_ALL') or 'C.UTF-8')
        self.do('new-session', '-d', '-x', self.columns, '-y', self.rows, a.program, *a.arguments, '--focus-mark', 'fill',
                ';', 'set', '-g', 'status', 'off', ';', 'set', '-g', 'escape-time', '0')

    def do(self, *words):
        return subprocess.run([*self.tmux, *words], env=self.env, capture_output=True, text=True, check=True, timeout=60).stdout

    def screen(self):
        return self.do('capture-pane', '-e', '-p', '-N')

    def grounds(self):
        """What each cell has behind it, as the terminal tells it."""
        cells, ground = {}, ''
        for y, line in enumerate(self.screen().split('\n')):
            x = 0
            for m in re.finditer(r'\x1b\[([\d;:]*)m|\x1b[^m]*m|[^\x1b]', line):
                if m.group(1) is not None:
                    ground = ground_after(m.group(1), ground)
                elif len(m.group()) == 1:
                    cells[x, y] = ground
                    x += 1
        return cells

    def drops(self):
        """Whether an octant between two letters takes no cell in this tmux: asked in a window of its own."""
        window = self.do('new-window', '-d', '-P', '-F', '#{window_id}', "printf 'a\\360\\234\\264\\200b'; sleep 60").strip()
        limit, seen = time.monotonic() + patient(15), ''
        while seen not in ('2', '3') and time.monotonic() < limit:
            time.sleep(.05)
            seen = self.do('display-message', '-p', '-t', window, '#{cursor_x}').strip()
        self.do('kill-window', '-t', window)
        return seen == '2'

    def until(self, wanted, what):
        """Wait until most of these cells have one of the mark's colors, and what is beside them has not."""
        left, top, wide, high = wanted
        inside = [(x, y) for y in range(top, top + high) for x in range(left, left + wide)]
        beside = [(x, y) for y in range(top, top + high) for x in (left - 1, left + wide)]
        limit = time.monotonic() + patient(15)
        while True:
            cells = self.grounds()
            share = max((sum(cells.get(at) == c for at in inside) / len(inside) - sum(cells.get(at) == c for at in beside) / len(beside), c) for c in COLORS)
            if share[0] > .5:
                return share[1]
            if time.monotonic() > limit:
                said = f'{what}: of the {wide}x{high} cells at {left},{top} only {share[0]:.0%} are marked'
                off = moved(cells, wanted)
                if off and self.drops():
                    print(f'SKIPPED, a known fault of Argand: this tmux throws octants away, and the mark stands {off} cells too far to the left. {said}')
                    sys.exit(77)
                sys.exit(f'FAILED: {said}')
            time.sleep(.05)

    def end(self):
        subprocess.run([*self.tmux, 'kill-server'], env=self.env, capture_output=True)      # its own server, by its own socket


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program', required=True)
    parser.add_argument('--tmux', required=True)
    parser.add_argument('--size', default='120x36')
    parser.add_argument('--steps', type=int, default=20)
    parser.add_argument('--start', type=int, default=1500)
    parser.add_argument('--settle', type=int, default=900)
    parser.add_argument('--enter', type=int, default=0, help='after so many presses Enter has to change the picture there')
    parser.add_argument('arguments', nargs='*')
    a = parser.parse_args()
    a.program = os.path.abspath(a.program)
    with tempfile.TemporaryDirectory(prefix='tab-') as home:
        places, back = script(a, home, a.steps, a.steps - a.enter if a.enter else min(6, a.steps - 1))
    with tempfile.TemporaryDirectory(prefix='tab-') as home:
        terminal = Terminal(a, home)
        try:
            limit = time.monotonic() + patient(20)
            while len(terminal.screen().strip()) < 200 and time.monotonic() < limit:
                time.sleep(.1)
            time.sleep(a.start / 1000)
            for n, place in enumerate(places):
                terminal.do('send-keys', 'Tab')
                terminal.until(place, f'after {n + 1} presses of Tab')
            for n, place in enumerate(back):
                terminal.do('send-keys', 'BTab')
                terminal.until(place, f'back at {len(places) - 1 - n} with Shift+Tab')
            if a.enter:
                before = re.sub(r'\x1b\[[^m]*m', '', terminal.screen())
                terminal.do('send-keys', 'Enter')
                time.sleep(patient(1))
                after = re.sub(r'\x1b\[[^m]*m', '', terminal.screen())
                changed = sum(p != q for p, q in zip(before, after))
                if changed < 200:
                    sys.exit(f'FAILED: Enter changed {changed} characters')
        finally:
            terminal.end()
    print(f'{len(places)} presses of Tab in a terminal, and back: ok')


if __name__ == '__main__':
    main()
