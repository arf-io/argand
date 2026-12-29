#!/usr/bin/env python3
"""scene_json --watch on a real pseudoterminal: saves, broken saves, what stays, and the way out. scene_watch.py RUNNER

The test reads the terminal the way a terminal does, into a screen of its own, so it checks what a person sees."""
import fcntl
import json
import os
import pty
import re
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time
import unicodedata

RUNNER = os.path.abspath(sys.argv[1])
WHITE = '#ffffff'
SEQUENCE = re.compile(rb'\x1b\[([?0-9;:<=>]*)([ -/]*)([@-~])|\x1b\][^\x07\x1b]*(?:\x07|\x1b\\)|\x1b[P_^][^\x1b]*\x1b\\|\x1b[()][A-Z0-9]|\x1b[=>78cDEHMNOZ]')


class Screen:
    """What a terminal shows of the bytes it was sent: moves, erases and text."""

    def __init__(self, columns, rows):
        self.rest, self.x, self.y = b'', 0, 0
        self.size(columns, rows)

    def size(self, columns, rows):
        self.columns, self.rows = columns, rows
        self.cells = [[' '] * columns for _ in range(rows)]

    def feed(self, data):
        data, at = self.rest + data, 0
        self.rest = b''
        while at < len(data):
            if data[at] == 0x1b:
                found = SEQUENCE.match(data, at)
                if not found:
                    if len(data) - at > 1 << 20:
                        raise AssertionError(f'no sequence: {data[at:at + 40]!r}')
                    self.rest = data[at:]
                    return
                at = found.end()
                self.sequence(found)
                continue
            end = at
            while end < len(data) and data[end] >= 0x20:
                end += 1
            if end == at:
                if data[at] == 0x0d:
                    self.x = 0
                elif data[at] == 0x0a:
                    self.y = min(self.y + 1, self.rows - 1)
                at += 1
                continue
            piece = data[at:end]
            if end == len(data):
                while piece and (piece[-1] & 0xc0) == 0x80 or piece and piece[-1] >= 0xc0:      # a glyph may be cut
                    try:
                        piece.decode()
                        break
                    except UnicodeDecodeError:
                        self.rest = piece[-1:] + self.rest
                        piece = piece[:-1]
            for glyph in piece.decode():
                self.write(glyph)
            if self.rest:
                return
            at = end

    def write(self, glyph):
        wide = 2 if unicodedata.east_asian_width(glyph) in 'WF' else 1
        if self.y < self.rows and self.x < self.columns:
            self.cells[self.y][self.x] = glyph
            if wide == 2 and self.x + 1 < self.columns:
                self.cells[self.y][self.x + 1] = ''
        self.x += wide

    def sequence(self, found):
        numbers = [int(n) if n.isdigit() else 0 for n in (found.group(1) or b'').split(b';')]
        kind = found.group(3)
        if kind == b'H':
            self.y, self.x = max(numbers[0], 1) - 1, max(numbers[1] if len(numbers) > 1 else 1, 1) - 1
        elif kind == b'C':
            self.x += max(numbers[0], 1)
        elif kind == b'G':
            self.x = max(numbers[0], 1) - 1
        elif kind == b'd':
            self.y = max(numbers[0], 1) - 1
        elif kind == b'J' and numbers[0] == 2:
            self.size(self.columns, self.rows)
        elif kind == b'K':
            self.cells[self.y][self.x:] = [' '] * (self.columns - self.x)

    def text(self):
        return '\n'.join(''.join(row) for row in self.cells)


class Watch:
    def __init__(self, *arguments, columns=70, rows=14):
        self.master, self.slave = pty.openpty()
        self.screen = Screen(columns, rows)
        self.set_size(columns, rows)
        self.before = termios.tcgetattr(self.slave)
        environment = {k: v for k, v in os.environ.items() if k not in ('NO_COLOR', 'TMUX')}
        environment.update(TERM='xterm-256color', COLORTERM='truecolor')
        self.sent = bytearray()
        self.process = subprocess.Popen([RUNNER, '--watch', *arguments], stdin=self.slave, stdout=self.slave, stderr=subprocess.PIPE, start_new_session=True, env=environment)

    def set_size(self, columns, rows):
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack('HHHH', rows, columns, 0, 0))

    def pump(self, seconds):
        ready, _, _ = select.select([self.master], [], [], seconds)
        if not ready:
            return False
        try:
            data = os.read(self.master, 1 << 16)
        except OSError:
            return False
        self.sent.extend(data)
        self.screen.feed(data)
        return True

    def until(self, condition, what, seconds=30):
        """Wait for something on the screen; what was there is told when it does not come."""
        deadline = time.monotonic() + seconds
        while not condition(self.screen.text()):
            if self.process.poll() is not None and not self.pump(0):
                raise AssertionError(f'{what}: the runner ended with {self.process.returncode}: {self.process.stderr.read().decode()}\n{self.screen.text()}')
            if time.monotonic() > deadline:
                raise AssertionError(f'{what}: not within {seconds} s\n{self.screen.text()}')
            self.pump(0.1)

    def sees(self, *words):
        self.until(lambda text: all(word in text for word in words), f'waited for {words}')

    def misses(self, *words):
        self.until(lambda text: not any(word in text for word in words), f'waited for {words} to go')

    def rest(self, seconds):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.pump(0.05)

    def last_row(self):
        return ''.join(self.screen.cells[-1])

    def press(self, keys):
        os.write(self.master, keys)

    def click(self, x, y):
        self.press(b'\x1b[<0;%d;%dM\x1b[<0;%d;%dm' % (x + 1, y + 1, x + 1, y + 1))

    def end(self, keys=b'\x11', code=0):
        if keys:
            self.press(keys)
        deadline = time.monotonic() + 30
        while self.process.poll() is None and time.monotonic() < deadline:
            self.pump(0.05)
        while self.pump(0):
            pass
        error = self.process.stderr.read().decode()
        if self.process.poll() is None:
            self.process.kill()
            raise AssertionError('the runner did not end')
        assert self.process.returncode == code, (self.process.returncode, code, error)
        fcntl.ioctl(self.slave, termios.FIONREAD, struct.pack('i', 0))      # Darwin's PENDIN goes with a query (posix_host.py)
        now = termios.tcgetattr(self.slave)
        assert now == self.before, f'the terminal is not as it was: {now[:6]}, before {self.before[:6]}'
        assert self.sent.endswith(b'\x1b[?25h\x1b[?1049l') and b'\x1b[?1049h' in self.sent, self.sent[-60:]
        os.close(self.master)
        os.close(self.slave)
        self.process.stderr.close()
        return error


def label(name, text, parent='page', **more):
    return {'op': 'label', 'id': name, 'parent': parent, 'text': text, 'foreground': WHITE, **more}


def form(title, status='not saved', more=()):
    return [{'op': 'define', 'path': '/count', 'value': 0},
            [{'op': 'box', 'id': 'page', 'kind': 'column', 'item': {'growColumns': True}}, label('title', title),
             {'op': 'editor', 'id': 'name', 'parent': 'page', 'lines': 'single-line'}, {'op': 'button', 'id': 'save', 'parent': 'page', 'label': 'Save'}, label('status', status)],
            {'op': 'trigger', 'id': 1, 'event': '/element/save/activated', 'source': '/count', 'threshold': -1, 'target': '/count', 'action': 'increment', 'value': 1,
             'commands': [{'op': 'label', 'id': 'status', 'text': 'pressed by hand'}]}, *more]


def save(path, document, text=None):
    with open(path, 'w') as file:
        file.write(text if text is not None else json.dumps(document, indent=1))


def saves(folder):
    """A form is filled in, and its file is saved, broken, mended, replaced, taken away and brought back."""
    path = os.path.join(folder, 'form.json')
    save(path, form('Settings'))
    watch = Watch(path)
    watch.sees('Settings', '[Save', 'not saved', 'form.json   waits for a save', 'Ctrl+R afresh   Ctrl+Q leave')
    watch.click(3, 2)
    watch.sees('pressed by hand')
    watch.click(3, 1)
    watch.press(b'Ada')
    watch.sees('Ada')
    save(path, form('Options'))
    watch.sees('Options', 'Ada', 'pressed by hand', 'taken again 1 time')
    watch.press(b' L')          # the focus stayed too
    watch.sees('Ada L')
    # Broken: the screen stays and works, and the last row says where.
    good = json.dumps(form('Preferences'), indent=1)
    save(path, None, good.replace('"text": "not saved"', '"text": not saved', 1))
    watch.sees('form.json:', 'Options', 'Ada L')
    line = good[:good.index('"text": "not saved"')].count('\n') + 1
    assert re.match(rf' form\.json:{line}:\d+: ', watch.last_row()), watch.last_row()
    watch.press(b'ovelace')
    watch.sees('Ada Lovelace')
    # A step the scene refuses is no better.
    save(path, form('Preferences', more=[{'op': 'label', 'id': 'title', 'color': 'red'}]))
    watch.sees('$.color', 'Options', 'Ada Lovelace')
    # Mended by putting another file in its place, as many editors do.
    save(path + '.new', form('Preferences', status='nothing to save'))
    os.replace(path + '.new', path)
    watch.sees('Preferences', 'Ada Lovelace', 'nothing to save', 'form.json   taken again 2 times')     # the broken ones do not count
    watch.misses('pressed by hand', '$.color')
    # Away for a while, and back.
    os.replace(path, path + '.away')
    watch.sees('form.json is gone', 'Preferences', 'Ada Lovelace')
    assert re.search('… +Ctrl\\+Q leave $', watch.last_row()), watch.last_row()      # cut, and the way out is there
    os.replace(path + '.away', path)
    watch.misses('is gone')
    watch.sees('Preferences', 'Ada Lovelace', 'form.json   taken again')
    # Another size of the terminal.
    watch.set_size(50, 9)
    os.kill(watch.process.pid, signal.SIGWINCH)
    watch.screen.size(50, 9)
    watch.until(lambda text: 'Preferences' in text and 'form.json' in watch.last_row() and '[Save' in text, 'the smaller screen')
    # From the start, without what was done by hand.
    watch.press(b'\x12')
    watch.misses('Ada')
    watch.sees('Preferences')
    watch.end()


def time_goes_on(folder):
    """Steps of the future come when they are due, one that is refused then says so, and --time stands still."""
    path = os.path.join(folder, 'clock.json')
    # The second step stands for more than two seconds: a busy machine shows it too.
    steps = [{'op': 'box', 'id': 'page', 'kind': 'column'}, label('a', 'at first'), {'advance': 700000}, {'op': 'label', 'id': 'a', 'text': 'later on'}]
    save(path, steps + [{'advance': 3000000}, {'op': 'label', 'id': 'a', 'text': 5}, {'op': 'label', 'id': 'a', 'text': 'in the end'}])
    watch = Watch(path)
    watch.sees('in the end', 'clock.json:', '$.text')
    assert b'at first' in watch.sent and b'later on' in watch.sent
    # Taken again it is at the same moment, so nothing begins anew.
    save(path, steps + [{'advance': 3000000}, {'op': 'label', 'id': 'a', 'text': 'the very end'}])
    watch.sees('the very end', 'taken again 1 time')
    assert 'at first' not in watch.screen.text()
    watch.end()
    watch = Watch(path, '--time', '800', '--dump', os.path.join(folder, 'last.cells'))
    watch.sees('later on')
    watch.rest(0.6)
    watch.sees('later on')
    watch.end()
    with open(os.path.join(folder, 'last.cells')) as file:
        cells = [line.split('\t') for line in file]
    assert len(cells) == 70 * 14 and ''.join(chr(int(c[2])) for c in cells[:8]) == 'later on'


def dropped(folder):
    """A command for later that has nothing to do by then is told of, and the scene goes on; the file is no worse for it."""
    path = os.path.join(folder, 'late.json')
    steps = [{'op': 'box', 'id': 'page', 'kind': 'column'}, label('a', 'here'), {'op': 'schedule', 'id': 7, 'atUs': 100000, 'command': {'op': 'label', 'id': 'a', 'text': 'late'}},
             {'op': 'remove', 'id': 'a'}, {'op': 'editor', 'id': 'a', 'parent': 'page'}, label('b', 'still here')]
    for more in ([], [{'advance': 300000}]):
        save(path, steps + more)
        watch = Watch(path)
        watch.sees('still here', 'late.json', 'schedule 7')
        save(path, steps + more + [label('c', 'and this')])
        watch.sees('still here', 'and this', 'schedule 7')
        watch.end()


def half_empty(folder):
    """A part that is there and not seen is named in the last row, until it is seen. --check names it without a terminal."""
    path = os.path.join(folder, 'half.json')
    ghost = {'op': 'label', 'id': 'ghost', 'parent': 'page', 'text': 'boo', 'foreground': '#00000000'}
    save(path, form('Settings') + [ghost])
    watch = Watch(path)
    watch.sees('Settings', 'half.json: "ghost" (label) draws nothing at [0, 4], ', 'Ctrl+Q leave')
    checked = subprocess.run([RUNNER, path, '--check'], capture_output=True, timeout=60)
    assert checked.returncode == 1 and checked.stdout.decode() == f'{path}: "ghost" (label) draws nothing at [0, 4], 80x1\n', checked
    save(path, form('Settings') + [{**ghost, 'foreground': WHITE}])
    watch.sees('boo', 'half.json   taken again 1 time')
    watch.end()
    checked = subprocess.run([RUNNER, path, '--check', '--size', '30x9'], capture_output=True, timeout=60)
    assert checked.returncode == 0 and checked.stdout.decode() == f'{path}: every part is seen at 30x9\n', checked
    checked = subprocess.run([RUNNER, path, '--check', '--size', '30x3'], capture_output=True, timeout=60)
    assert checked.returncode == 1 and '"title" (label) got no room' in checked.stdout.decode(), checked


def with_tests(folder):
    """The tests run at the start and after each save, of the scene or of a test."""
    path, test = os.path.join(folder, 'tested.json'), os.path.join(folder, 'tested.test.json')
    save(path, form('Settings'))
    save(test, {'scene': 'tested.json', 'size': [40, 8], 'steps': [{'see': 'Settings'}, {'click': 'save'}, {'see': 'pressed by hand'}, {'value': '/count', 'is': 1}]})
    watch = Watch(path, '--test', test)
    watch.sees('Settings', '3 expectations hold')
    save(path, form('Options'))
    watch.sees('Options', 'tested.test.json:', 'expected to see "Settings"')
    save(test, {'scene': 'tested.json', 'steps': [{'see': 'Options'}]})
    watch.sees('1 expectation holds')
    watch.end()


def a_pack(folder):
    """A component pack beside the document is followed as well: what it draws changes with it."""
    path, pack = os.path.join(folder, 'packed.json'), os.path.join(folder, 'pack.json')

    def packed(text):
        return {'format': 'argand.pack.v2', 'name': 'mine', 'title': 'Mine', 'version': '1.0.0', 'description': 'One sign.', 'components': [
            {'name': 'sign', 'title': 'Sign', 'description': 'A sign.', 'size': [20, 1], 'params': {}, 'commands': [{'op': 'label', 'id': '$id', 'text': text, 'foreground': WHITE}]}]}
    save(pack, packed('from the pack'))
    save(path, [{'op': 'place', 'id': 'sign', 'pack': 'mine', 'component': 'sign'}])
    watch = Watch(path, '--pack', pack)
    watch.sees('from the pack')
    save(pack, packed('another sign'))
    watch.sees('another sign', 'taken again 1 time')
    watch.end()
    # A sign that is put up later is the one of the pack as it is then.
    save(pack, packed('from the pack'))
    save(path, [{'op': 'box', 'id': 'page', 'kind': 'column'}, label('first', 'nothing yet'), {'advance': 3000000}, {'op': 'place', 'id': 'sign', 'parent': 'page', 'pack': 'mine', 'component': 'sign'}])
    watch = Watch(path, '--pack', pack)
    watch.sees('nothing yet')
    save(pack, packed('another sign'))
    watch.sees('nothing yet', 'another sign')
    assert b'from the pack' not in watch.sent
    watch.end()


def broken_at_first(folder):
    path = os.path.join(folder, 'first.json')
    save(path, None, '[\n  {"op": "label" "id": "a"}]')
    watch = Watch(path)
    watch.sees('first.json:2:', 'comma')
    save(path, [{'op': 'label', 'id': 'a', 'text': 'here it is', 'foreground': WHITE}])
    watch.sees('here it is', 'taken again 1 time')
    watch.end(None if watch.process.send_signal(signal.SIGTERM) else None, 128 + signal.SIGTERM)


def small_terminals(folder):
    """There is no size it falls over at, and it comes back from the smallest."""
    path = os.path.join(folder, 'small.json')
    save(path, form('Settings'))
    watch = Watch(path)
    watch.sees('Settings')
    for columns, rows in ((12, 3), (3, 2), (20, 1), (1, 1), (70, 14)):
        watch.set_size(columns, rows)
        os.kill(watch.process.pid, signal.SIGWINCH)
        watch.screen.size(columns, rows)
        watch.rest(0.3)
        watch.press(b'x\t')
        watch.click(0, 0)
    watch.sees('Settings', 'small.json   waits for a save')
    watch.end()


def the_terminal_goes(folder):
    """A window that is closed takes the runner with it: it ends by itself, and soon."""
    path = os.path.join(folder, 'gone.json')
    save(path, form('Settings'))
    watch = Watch(path)
    watch.sees('Settings')
    os.close(watch.slave)
    os.close(watch.master)
    assert watch.process.wait(30) in (1, 128 + signal.SIGHUP, -signal.SIGHUP), watch.process.returncode
    watch.process.stderr.close()


def refusals(folder):
    path = os.path.join(folder, 'form.json')
    for arguments, code, words in ((['--watch', path], 2, 'draws on a terminal'), (['--watch'], 2, 'usage:'), (['--watch', path, path], 2, 'usage:'), (['--watch', path, '--log', 'x'], 2, '--log means nothing with --watch'),
                                   (['--test', path, '--dump', 'x'], 2, '--dump means nothing with --test'), ([path, '--keep'], 2, 'usage:'), (['--test', path, '--watch', path], 2, 'usage:')):
        ran = subprocess.run([RUNNER, *arguments], capture_output=True, stdin=subprocess.DEVNULL, timeout=60)
        assert ran.returncode == code and words in ran.stderr.decode(), (arguments, ran.returncode, ran.stderr)
    assert 'cannot read' in Watch(os.path.join(folder, 'no-such.json')).process.communicate(timeout=60)[1].decode()


with tempfile.TemporaryDirectory(prefix='argand scene watch ') as top:
    for scenario in (saves, time_goes_on, dropped, half_empty, with_tests, a_pack, broken_at_first, small_terminals, the_terminal_goes, refusals):
        began = time.monotonic()
        scenario(top)
        print(f'{scenario.__name__}: {time.monotonic() - began:.1f} s')
