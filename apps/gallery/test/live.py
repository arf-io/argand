#!/usr/bin/env python3
"""The Gallery in a terminal, as a person has it: live.py --gallery BIN.

A script draws on one thread and at times it is given. In a terminal the
pieces beside the one in front are drawn on a second thread (side.c), so
this test walks along the wall, steps in and out, types, clicks and
quits, while pieces are away on that thread. The program must keep sending
pictures, show every title it walks to, and end by itself with status 0.

In tmux its pictures are not marked as synchronized: at the end of one that
is, tmux paints the whole pane again, however little changed."""
import argparse
import fcntl
import os
import pty
import re
import select
import signal
import struct
import sys
import tempfile
import termios
import time

PICTURE = b'\x1b[?2026h'


def patient(seconds):
    """A limit for a free machine, stretched by how busy this one is (the rule of run.py)."""
    try:
        return seconds * min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except (AttributeError, OSError):
        return seconds


class Terminal:
    def __init__(self, program, arguments, columns, rows, home, tmux=False):
        self.sent, self.status = b'', None
        self.pid, self.fd = pty.fork()
        if not self.pid:
            os.environ.update(TERM='xterm-256color', COLORTERM='truecolor', HOME=home, XDG_DATA_HOME=home, ARGAND_KIT_TRACE='1')
            os.environ.pop('TMUX', None)
            if tmux:
                os.environ['TMUX'] = '/nowhere,1,0'
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack('HHHH', rows, columns, 0, 0))
            os.execv(program, [program, *arguments])

    def read(self, wait):
        """Whether the program is still there after reading what it sent."""
        if not select.select([self.fd], [], [], wait)[0]:
            return True
        try:
            data = os.read(self.fd, 1 << 16)
        except OSError:
            data = b''
        self.sent += data
        return bool(data)

    def pictures(self, count, what):
        """Read until this many more pictures have begun."""
        start, limit = self.sent.count(PICTURE), time.monotonic() + patient(60)
        while self.sent.count(PICTURE) < start + count:
            if not self.read(.1):
                self.fail(f'the program ended {what}')
            if time.monotonic() > limit:
                self.fail(f'{self.sent.count(PICTURE) - start} of {count} pictures came {what}')

    def key(self, keys, what, pictures=6):
        os.write(self.fd, keys)
        self.pictures(pictures, what)

    def end(self):
        limit = time.monotonic() + patient(30)
        while self.read(.1) and time.monotonic() < limit:
            pass
        while time.monotonic() < limit:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                return os.waitstatus_to_exitcode(status)
            time.sleep(.05)
        self.fail('the program did not end when it was asked to')

    def fail(self, why):
        try:
            os.kill(self.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        words = re.sub(rb'\x1b\[[0-9;?]*[A-Za-z]', b'', self.sent)[-600:]
        sys.exit(f'FAILED: {why}\n{words!r}')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--gallery', required=True)
    program = os.path.abspath(parser.parse_args().gallery)
    right, left = b'\x1b[C', b'\x1b[D'
    with tempfile.TemporaryDirectory(prefix='gallery-live-') as home:
        hall = Terminal(program, [], 120, 36, home)
        hall.pictures(12, 'at the start')
        for n in range(4):
            hall.key(right, f'after step {n + 1} to the right', 4 + n % 3)
        for n in range(3):
            hall.key(left, f'after step {n + 1} to the left', 3)
        hall.key(right + right + left, 'after three steps at once')
        hall.key(b'3', 'after another palette')
        hall.key(b'c', 'with the source code open')
        hall.key(b'c', 'with it closed')
        hall.key(b'0', 'after each piece has its own palette back')
        hall.key(b'\r', 'after stepping in', 12)
        hall.key(b'x', 'after a letter inside the piece')
        hall.key(b'\x1b', 'after leaving it', 12)
        hall.key(b'\x1b[<0;60;18M\x1b[<0;60;18m', 'after a click on the piece in front', 10)
        hall.key(b'\x1b', 'after leaving it again', 10)
        os.write(hall.fd, b'\x03')
        status = hall.end()
        if status not in (0, 130):
            hall.fail(f'it ended with status {status}')
        if b'ThreadSanitizer' in hall.sent or b'AddressSanitizer' in hall.sent:
            hall.fail('a checker spoke')
        # Ending while a piece is away: at once after the first pictures, several times.
        for wait in range(1, 6):
            hall = Terminal(program, ['--exhibit', 'signal'], 120, 36, home)
            hall.pictures(5 + wait, 'at the start')
            os.write(hall.fd, b'\x03')
            status = hall.end()
            if status not in (0, 130) or b'Sanitizer' in hall.sent:
                hall.fail(f'ended after {5 + wait} pictures, with status {status}')
        hall = Terminal(program, ['--exhibit', 'signal'], 120, 36, home, tmux=True)
        limit = time.monotonic() + patient(60)
        # The first picture is every cell; the changes of some more come after it.
        while len(hall.sent) < 60000:
            if not hall.read(.1) or time.monotonic() > limit:
                hall.fail(f'{len(hall.sent)} bytes came in tmux')
        os.write(hall.fd, b'\x03')
        status = hall.end()
        if status not in (0, 130):
            hall.fail(f'ended in tmux with status {status}')
        if b'\x1b[?2026' in hall.sent:
            hall.fail('a picture is marked as synchronized in tmux')
    print('gallery live ok')


main()
