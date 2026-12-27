#!/usr/bin/env python3
"""Pictures through the terminal host, with this file as the terminal: it is asked what it can do and answers as a real one
would, reads what the program writes, and compares the pixels of every cell with those the program says it should show.
What arrives is read with nothing of the SDK."""

import base64
import fcntl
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
import zlib

COLUMNS, ROWS, WIDE, HIGH = 24, 9, 7, 15          # cells, and the pixels of one
CHARACTERS, ASK, KITTY, ITERM, SIXEL = 0, 1, 2, 3, 4
MATTE = (0, 0, 0)                                  # what the program puts beneath everything
ST = b"\x1b\\"
HOLDER = "\U0010eeee"


def unpack_png(data):
    """The rows of an 8-bit PNG as RGBA."""
    assert data[:8] == b"\x89PNG\r\n\x1a\n", data[:8]
    at, packed = 8, b""
    while at < len(data):
        size, tag = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        assert struct.unpack(">I", data[at + 8 + size:at + 12 + size])[0] == zlib.crc32(tag + body)
        if tag == b"IHDR":
            width, height, depth, kind, *rest = struct.unpack(">IIBBBBB", body)
            assert depth == 8 and kind in (2, 6) and rest == [0, 0, 0]
        packed += body if tag == b"IDAT" else b""
        at += 12 + size
    raw, step = zlib.decompress(packed), 4 if kind == 6 else 3
    line, before, rows = width * step, bytearray(width * step), []
    assert len(raw) == height * (line + 1)
    for y in range(height):
        how, row = raw[y * (line + 1)], bytearray(raw[y * (line + 1) + 1:(y + 1) * (line + 1)])
        for i in range(line):
            left, up, corner = row[i - step] if i >= step else 0, before[i], before[i - step] if i >= step else 0
            if how == 4:
                guess = left + up - corner
                a, b, c = abs(guess - left), abs(guess - up), abs(guess - corner)
                add = left if a <= b and a <= c else up if b <= c else corner
            else:
                add = (0, left, up, (left + up) // 2)[how]
            row[i] = (row[i] + add) & 255
        before = row
        rows.append([tuple(row[i:i + step]) + (() if step == 4 else (255,)) for i in range(0, line, step)])
    return width, height, rows


def unpack_sixels(data):
    """The rows of an image of sixels as RGBA, clear where nothing is drawn, and how many colors it has."""
    head = re.match(rb'0;1;0q"1;1;(\d+);(\d+)', data)
    width, height = map(int, head.groups())
    rows, colors, x, y, color = [[(0, 0, 0, 0)] * width for _ in range(height)], {}, 0, 0, None
    at = head.end()
    while at < len(data):
        m = re.compile(rb"#(\d+);2;(\d+);(\d+);(\d+)|#(\d+)|(?:!(\d+))?([?-~])|\$|-").match(data, at)
        assert m, data[at:at + 20]
        at = m.end()
        number, red, green, blue, again, run, bits = m.groups()
        if number:
            color = int(number)
            colors[color] = tuple(round(int(v) * 255 / 100) for v in (red, green, blue)) + (255,)
        elif again:
            color = int(again)
        elif not bits:
            x, y = 0, y + 6 * (m.group() == b"-")
        else:
            for _ in range(int(run or 1)):
                for k in range(6):
                    if bits[0] - 63 >> k & 1:
                        assert x < width and y + k < height and not rows[y + k][x][3]
                        rows[y + k][x] = colors[color]
                x += 1
    return width, height, rows, len(colors)


class Screen:
    """The cells: ("text", ...), ("tile", background, rows of pixels) for a picture that is kept, or ("image", rows of pixels)
    for one that is only painted."""

    def __init__(self, marks):
        self.cells, self.x, self.y, self.ink, self.paper = {}, 0, 0, None, None
        self.stored, self.coming, self.pieces, self.marks = {}, None, b"", marks
        self.asked, self.pictures = [], 0
        self.wide, self.high = WIDE, HIGH
        self.colors, self.largest = 0, (0, 0)       # of an image of sixels
        self.raw = False                            # the program has the terminal, and what is typed is for it
        self.left, self.held = None, 0              # the cells when it gave the screen back, and the pictures before it took back the last

    def feed(self, data):
        at = 0
        while at < len(data):
            m = re.compile(rb"\x1b\[([?>]?)([\d;]*)([a-zA-Z])").match(data, at)
            if m:
                self.sequence(*m.groups())
            elif data[at:at + 2] in (b"\x1b_", b"\x1bP", b"\x1b]"):
                end = data.index(ST, at)
                self.string(data[at + 1:at + 2], data[at + 2:end])
                at = end + 2
                continue
            elif data[at:at + 1] in b"\r\n":
                self.x, self.y = (0, self.y) if data[at:at + 1] == b"\r" else (self.x, self.y + 1)
                at += 1
                continue
            else:
                assert data[at] >= 32, data[at:at + 20]
                text = data[at:at + 16].decode("utf-8", "ignore")
                marks = 0
                while text[0] == HOLDER and marks < 2 and marks + 1 < len(text) and ord(text[marks + 1]) in self.marks:
                    marks += 1
                text = text[:1 + marks]
                self.put(text)
                at += len(text.encode())
                continue
            at = m.end()

    def put(self, text):
        assert 0 <= self.x < COLUMNS and 0 <= self.y < ROWS, (self.x, self.y)
        if text[0] == HOLDER:
            columns, rows, width, height, pixels = self.stored[self.ink]
            row, column = self.marks.index(ord(text[1])), self.marks.index(ord(text[2]))
            assert width == columns * WIDE and height == rows * HIGH
            tile = [line[column * WIDE:(column + 1) * WIDE] for line in pixels[row * HIGH:(row + 1) * HIGH]]
            self.cells[self.x, self.y] = ("tile", self.paper, tile)
        else:
            self.cells[self.x, self.y] = ("text", self.paper, text)
        self.x += 1

    def sequence(self, own, numbers, final):
        n = [int(v or 0) for v in numbers.split(b";")]
        if final == b"H":
            self.y, self.x = max(n[0], 1) - 1, max(n[1] if len(n) > 1 else 1, 1) - 1
        elif final == b"C":
            self.x += max(n[0], 1)
        elif final == b"m":
            while n:
                kind = n.pop(0)
                if kind in (38, 48):
                    assert n.pop(0) == 2
                    value, n = n[0] << 16 | n[1] << 8 | n[2], n[3:]
                    self.ink, self.paper = (value, self.paper) if kind == 38 else (self.ink, value)
                else:
                    assert kind == 0
                    self.ink = self.paper = None
        elif (own, final) == (b">", b"q") or (final in b"tc" and not own) or (own, final) == (b"?", b"S"):
            self.asked.append(own + numbers + final)
        else:
            assert own == b"?" and final in b"hl", (own, numbers, final)
            if numbers == b"1049":
                self.raw = final == b"h"
                self.left = None if self.raw else dict(self.cells)

    def string(self, kind, body):
        if kind == b"]" and body in (FEATURES, POINTS):
            self.asked.append(body)
        elif kind == b"_" and re.match(rb"G(.*,)?a=q", body):
            self.asked.append(body.split(b";")[0])
        elif kind == b"]":
            self.image(body)
        elif kind == b"P":
            width, height, rows, colors = unpack_sixels(body)
            self.colors, self.largest = max(colors, self.colors), (max(width, self.largest[0]), max(height, self.largest[1]))
            assert self.x + width // self.wide <= COLUMNS and self.y + height // self.high < ROWS
            self.paint(width // self.wide, height // self.high, width, height, rows)
        else:
            assert kind == b"_" and body[:1] == b"G", body[:40]
            keys, _, data = body[1:].partition(b";")
            keys = dict(k.split(b"=") for k in keys.split(b","))
            if keys.get(b"a") == b"d":
                if self.coming and self.coming[b"i"] == keys[b"i"]:
                    self.coming, self.pieces = None, b""        # taken back before it was whole
                    return
                self.held = len(self.stored)
                del self.stored[int(keys[b"i"])]
                return
            if self.coming is None:
                assert (keys[b"a"], keys[b"U"], keys[b"f"]) == (b"T", b"1", b"100")
                self.coming = keys
            self.pieces += data
            if keys[b"m"] == b"0":
                self.stored[int(self.coming[b"i"])] = (int(self.coming[b"c"]), int(self.coming[b"r"]), *unpack_png(base64.b64decode(self.pieces, validate=True)))
                self.coming, self.pieces = None, b""
                self.pictures += 1

    def image(self, body):
        """An image of iTerm2, at the cursor."""
        m = re.fullmatch(rb"1337;File=inline=1;size=(\d+);width=(\d+);height=(\d+);preserveAspectRatio=0:([A-Za-z0-9+/=]+)", body)
        assert m and len(body) + 4 <= 1048576, body[:80]
        size, columns, rows = map(int, m.groups()[:3])
        data = base64.b64decode(m.group(4), validate=True)
        assert len(data) == size and self.x + columns <= COLUMNS and self.y + rows < ROWS
        self.paint(columns, rows, *unpack_png(data))

    def paint(self, columns, rows, width, height, pixels):
        wide, high = self.wide, self.high
        assert (width, height) == (columns * wide, rows * high), (width, height, columns, rows)
        for y in range(rows):
            for x in range(columns):
                tile = [line[x * wide:(x + 1) * wide] for line in pixels[y * high:(y + 1) * high]]
                at = self.x + x, self.y + y
                if any(not p[3] for line in tile for p in line):
                    # Where nothing is drawn, the cell is seen, which is blank.
                    kind, paper, text = self.cells[at]
                    assert kind == "text" and text == " ", self.cells[at]
                    tile = [[p if p[3] else (*paper.to_bytes(3, "big"), 255) for p in line] for line in tile]
                self.cells[at] = ("image", tile)
        self.pictures += 1
        self.x = self.y = -10000                    # Nobody knows where the cursor is afterwards.


class Kitty:
    """For a test of something else: the terminal knows kitty's graphics, and says so to a program that asks. Give it all
    that the program wrote so far."""
    REPLIES = {rb"\x1b\[>q": b"\x1bP>|kitty(0.40.0)" + ST, rb"\x1b\[16t": b"\x1b[6;20;10t", rb"\x1b\[c": b"\x1b[?62;52c",
               rb"\x1b_Gi=31,": b"\x1b_Gi=31;OK" + ST, rb"\x1b_Ga=q,i=32,": b"\x1b_Gi=32;OK" + ST}

    def __init__(self):
        self.read = 0

    def answer(self, data):
        said = b""
        for m in re.compile(b"|".join(self.REPLIES)).finditer(data, self.read):
            said += next(reply for question, reply in self.REPLIES.items() if re.fullmatch(question, m.group()))
            self.read = m.end()
        return said

    @staticmethod
    def verdict(data):
        """What is wrong with the pictures of a program that has left, or nothing."""
        given, taken = set(), set()
        for head in re.findall(rb"\x1b_G([^;\x1b]*)", data):
            keys = dict(key.split(b"=") for key in head.split(b","))
            if keys.get(b"a") in (b"T", b"d"):
                (given if keys[b"a"] == b"T" else taken).add(keys[b"i"])
        left = data.rfind(b"\x1b[?1049l")
        if not given or HOLDER.encode() not in data:
            return "the terminal said that it has pixels, and was given none"
        if given != taken or data.rfind(b"\x1b_G") > left:
            return f"of the pictures {sorted(given)} it was told to forget {sorted(taken)}"
        return None


def small_png(color=(200, 60, 40)):
    """A picture of twenty by twenty pixels, as a file."""
    def part(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))
    rows = b"".join(b"\0" + bytes(color) * 20 for _ in range(20))
    return b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", 20, 20, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b"")


class Run:
    def __init__(self, program, way, marks, answers, pixels=True, border=0):
        self.report = tempfile.NamedTemporaryFile(suffix=".txt")
        self.master, slave = pty.openpty()
        self.resize(WIDE if pixels else 0, HIGH if pixels else 0, border)
        env = {k: v for k, v in os.environ.items() if k not in ("NO_COLOR", "TMUX")} | {"TERM": "xterm-256color", "COLORTERM": "truecolor", "LC_ALL": "C.UTF-8"}
        self.process = subprocess.Popen([program, str(way), self.report.name], stdin=slave, stdout=slave, stderr=subprocess.PIPE, env=env, start_new_session=True)
        os.close(slave)
        self.screen, self.answers, self.pending = Screen(marks), dict(answers), b""
        self.silent = False                         # it does not answer yet

    def resize(self, wide, high, border=0):
        """Say how many pixels the terminal has: those of its cells, and perhaps a border."""
        fcntl.ioctl(self.master, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLUMNS, COLUMNS * wide + border, ROWS * high + border))

    def read(self, wait):
        """What came, as far as it is whole, and an answer to each question."""
        if not select.select([self.master], [], [], wait)[0]:
            return False
        try:
            came = os.read(self.master, 65536)
        except OSError:
            return False
        if not came:
            return False
        self.pending += came
        # Stop before a sequence, a string or a letter that has not come whole.
        cut = len(self.pending)
        last = self.pending.rfind(b"\x1b")
        if last >= 0 and self.pending[last:last + 2] == ST:
            pass
        elif last >= 0 and not re.match(rb"\x1b\[[?>]?[\d;]*[a-zA-Z]", self.pending[last:]):
            cut = last
        starts = [m.start() for m in re.finditer(rb"\x1b[_P\]]", self.pending[:cut])]
        if starts and ST not in self.pending[starts[-1]:cut]:
            cut = starts[-1]
        tail = self.pending[:cut][-16:]
        placeholder = tail.rfind(HOLDER.encode())
        if cut and placeholder >= 0 and len(tail[placeholder:].decode("utf-8", "ignore")) < 3:
            cut -= len(tail) - placeholder
        elif cut:
            for back in range(1, 4):
                byte = self.pending[cut - back] if back <= cut else 0
                if byte >= 0xc0:
                    cut -= back if back < (2 if byte < 0xe0 else 3 if byte < 0xf0 else 4) else 0
                if byte < 0x80 or byte >= 0xc0:
                    break
        self.screen.feed(self.pending[:cut])
        self.pending = self.pending[cut:]
        for question in [] if self.silent else self.screen.asked[:]:
            self.screen.asked.remove(question)
            answer = self.answers.get(question)
            assert answer is not None, question
            os.write(self.master, answer)
        return True

    def until(self, ready, seconds=60):
        """Read until this is so. The time is for a machine that has much else to do."""
        end = time.monotonic() + seconds
        while not ready(self.screen):
            assert time.monotonic() < end, "it did not come to this in time"
            self.read(0.1)

    def finish(self, signal_number=None):
        """End it: a program that was typed a q first sends what is on its way."""
        if signal_number:
            self.process.send_signal(signal_number)
        else:
            self.until(lambda screen: screen.raw)
            os.write(self.master, b"q")
        end = time.monotonic() + 60
        while self.process.poll() is None or self.read(0.1):
            assert time.monotonic() < end, "it does not end"
            self.read(0.1)
        assert self.process.returncode == 0, self.process.stderr.read().decode()
        self.process.stderr.close()
        os.close(self.master)
        return read_report(self.report.name) if not signal_number else None


def read_report(name):
    """The way the program says it showed pictures, and what each of their cells should show."""
    lines, cells = open(name).read().split("\n"), {}
    for line in lines[1:-1]:
        x, y, wide, high, ground, pixels = line.split()
        data = [tuple(bytes.fromhex(pixels[i:i + 8])) for i in range(0, len(pixels), 8)]
        cells[int(x), int(y)] = (bytes.fromhex(ground), [data[i:i + int(wide)] for i in range(0, len(data), int(wide))])
    return int(lines[0].split()[1]), cells


def compare(cells, wanted):
    """Every cell of the picture shows its pixels over what is beneath, and no other cell shows any."""
    assert wanted and {at for at, cell in cells.items() if cell[0] == "tile"} == set(wanted), len(wanted)
    for at, (ground, pixels) in wanted.items():
        _, paper, tile = cells[at]
        assert (len(pixels[0]), len(pixels)) == (WIDE, HIGH), (at, len(pixels[0]), len(pixels))
        assert not ground[3] or paper == int.from_bytes(ground[:3], "big"), (at, hex(paper), ground)
        for row, line in zip(tile, pixels):
            for a, b in zip(row, line):
                assert abs(a[3] - b[3]) <= 1 and (b[3] < 2 or all(abs(p - q) <= 1 for p, q in zip(a, b))), (at, a, b)


def linear(v):
    v /= 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def encoded(v):
    return round(255 * (12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055))


def compare_images(cells, wanted, chosen=False):
    """Every cell of the picture but those in the last row shows its pixels, mixed with what is beneath, in light. With
    `chosen`, in the nearest of a few colors."""
    places = {at for at in wanted if at[1] + 1 < ROWS}
    assert places and {at for at, cell in cells.items() if cell[0] == "image"} == places, len(wanted)
    for at in places:
        ground, pixels = wanted[at]
        below = ground[:3] if ground[3] == 255 else MATTE
        assert ground[3] in (0, 255)
        assert (len(pixels), len(pixels[0])) == (len(cells[at][1]), len(cells[at][1][0])), at
        for row, line in zip(cells[at][1], pixels):
            for a, b in zip(row, line):
                share = b[3] / 255
                mixed = [encoded(share * linear(p) + (1 - share) * linear(q)) for p, q in zip(b, below)]
                apart = [p - q for p, q in zip(a, mixed)]
                # Of the few, one is no farther than 48, with green counted most and blue least; the grain and the mixing add 21.
                near = sum(k * v * v for k, v in zip((3, 4, 2), apart)) <= 69 * 69 if chosen else all(abs(v) <= 2 for v in apart)
                assert a[3] == 255 and near, (at, a, b, mixed)


def read_marks(table):
    """The marks that count rows and columns, from the list the tests in C use."""
    marks = [int(v, 16) for v in re.findall(r"0x([0-9a-f]{4,5})\b", re.search(r"counting_marks\[.*?\{(.*?)\}", open(table).read(), re.S).group(1))]
    assert len(marks) == 297
    return marks


NAME, CELL, ATTRIBUTES = b">q", b"16t", b"c"
ONE, HOLDERS, FEATURES = b"Gi=31,s=1,v=1,a=q,t=d,f=24", b"Ga=q,i=32,e=T,U=1", b"1337;Capabilities"
POINTS = b"1337;ReportCellSize"
COLORS, LARGEST = b"?1;1;0S", b"?2;4;0S"
SIZE = b"\x1b[6;%d;%dt" % (HIGH, WIDE)


def main(program, table):
    marks = read_marks(table)
    # A terminal that knows the protocol: asked twice, then the picture itself, and nothing of it stays.
    kitty = {NAME: b"\x1bP>|kitty(0.52.1)" + ST, CELL: SIZE, ATTRIBUTES: b"\x1b[?62;52c", ONE: b"\x1b_Gi=31;OK" + ST, HOLDERS: b"\x1b_Gi=32,e=T,U=1;OK" + ST, FEATURES: b"", POINTS: b"", COLORS: b"", LARGEST: b""}
    # Or named by the program: nothing is asked, and the size of a cell is the one the terminal reports with its own.
    for way, answers, pixels in ((ASK, kitty, True), (ASK, kitty, False), (KITTY, {}, True)):
        run = Run(program, way, marks, answers, pixels)
        said, wanted = run.finish()
        assert said == KITTY and run.screen.pictures in ((1, 2) if answers else (1,))
        assert run.screen.held == 1 and not run.screen.stored
        compare(run.screen.left, wanted)
    # iTerm2, which says its cell in points and how many pixels one has. It keeps nothing, so there is nothing to take back.
    iterm = {NAME: b"\x1bP>|iTerm2 3.5.10" + ST, CELL: b"\x1b[6;7;3t", ATTRIBUTES: b"\x1b[?62;4c", ONE: b"", HOLDERS: b"",
             FEATURES: b"\x1b]1337;Capabilities=T3CwLrMSc7UUw9Ts3BFGsGoSyHNoSxF" + ST, POINTS: b"\x1b]1337;ReportCellSize=7.50;3.50;2.0" + ST, COLORS: b"", LARGEST: b""}
    for way, answers in ((ASK, iterm), (ITERM, {})):
        run = Run(program, way, marks, answers)
        said, wanted = run.finish()
        assert said == ITERM and run.screen.pictures and not run.screen.held
        compare_images(run.screen.left, wanted)
    # Sixels, for which a cell must be known exactly: the terminal says it, or its size is one of whole cells.
    sixel = {NAME: b"\x1bP>|foot(1.16.2)" + ST, CELL: SIZE, ATTRIBUTES: b"\x1b[?62;4;22c", ONE: b"", HOLDERS: b"", FEATURES: b"", POINTS: b"",
             COLORS: b"\x1b[?1;0;1024S", LARGEST: b"\x1b[?2;0;10000;10000S"}
    unsaid = sixel | {CELL: b""}
    for way, answers, border, shown in ((ASK, sixel, 5, True), (SIXEL, sixel, 5, True), (ASK, unsaid, 0, True), (ASK, unsaid, 5, False), (SIXEL, unsaid, 5, False),
                                        (ASK, sixel | {NAME: b""}, 0, True)):
        run = Run(program, way, marks, answers, border=border)
        said, wanted = run.finish()
        assert said == (SIXEL if shown else CHARACTERS) and bool(run.screen.pictures) == shown and not run.screen.held, (way, border, said)
        if shown:
            compare_images(run.screen.left, wanted, True)
        else:
            assert all(cell[0] == "text" for cell in run.screen.left.values())
    # One with few colors and room for small images only.
    run = Run(program, ASK, marks, sixel | {COLORS: b"\x1b[?1;0;16S", LARGEST: b"\x1b[?2;0;40;50S"})
    said, wanted = run.finish()
    assert said == SIXEL and 2 < run.screen.colors <= 16 and run.screen.largest == (35, 45), (run.screen.colors, run.screen.largest)
    assert {at for at, cell in run.screen.left.items() if cell[0] == "image"} == {at for at in wanted if at[1] + 1 < ROWS}
    # Another font while it runs: the terminal is asked again, and every pixel is another.
    for answers, chosen in ((sixel, True), (iterm, False)):
        run = Run(program, ASK, marks, answers)
        run.until(lambda screen: sum(cell[0] == "image" for cell in screen.cells.values()) > 100)
        run.screen.wide, run.screen.high = 9, 20
        run.screen.cells = {at: cell for at, cell in run.screen.cells.items() if cell[0] == "text"}
        run.answers |= {CELL: b"\x1b[6;20;9t"} | ({} if chosen else {POINTS: b"\x1b]1337;ReportCellSize=10.0;4.5;2.0" + ST})
        run.resize(9, 20)
        run.until(lambda screen: sum(cell[0] == "image" for cell in screen.cells.values()) > 100)
        said, wanted = run.finish()
        assert said == (SIXEL if chosen else ITERM)
        compare_images(run.screen.left, wanted, chosen)
    # And before the first answer has come, which is then about cells that are no more.
    run = Run(program, ASK, marks, sixel)
    run.silent = True
    run.until(lambda screen: screen.cells)
    run.screen.wide, run.screen.high = 9, 20
    run.resize(9, 20)
    os.write(run.master, sixel[NAME] + SIZE + sixel[ATTRIBUTES])
    run.screen.asked.clear()
    run.answers[CELL], run.silent = b"\x1b[6;20;9t", False
    said, wanted = run.finish()
    assert said == SIXEL
    compare_images(run.screen.left, wanted, True)
    # One whose answers take longer than the program waits for them, as over a slow connection: characters until it has
    # said how. One of sixels says that at first, and only its limits come later: its picture is then sent again within them.
    for answers, shown in ((kitty, "tile"), (sixel | {COLORS: b"\x1b[?1;0;16S", LARGEST: b"\x1b[?2;0;40;50S"}, "image")):
        run = Run(program, ASK, marks, answers)
        run.silent = True
        for question in ATTRIBUTES, LARGEST:
            run.until(lambda screen: question in screen.asked and ATTRIBUTES in screen.asked and screen.cells)
            late = time.monotonic() + 1.3
            run.until(lambda screen: time.monotonic() > late)
            known = question == LARGEST and shown == "image"
            assert bool(run.screen.pictures) == known == any(cell[0] != "text" for cell in run.screen.cells.values()), (shown, question)
            assert not known or (run.screen.colors > 16 and run.screen.largest > (40, 50)), (run.screen.colors, run.screen.largest)
            run.screen.colors, run.screen.largest = 0, (0, 0)
            os.write(run.master, b"".join(answers[asked] for asked in run.screen.asked))
            run.screen.asked.clear()
        run.until(lambda screen: any(cell[0] == shown for cell in screen.cells.values()) and (shown == "tile" or screen.colors))
        said, wanted = run.finish()
        assert said == (KITTY if shown == "tile" else SIXEL)
        if shown == "tile":
            compare(run.screen.left, wanted)
        else:
            assert 2 < run.screen.colors <= 16 and run.screen.largest == (35, 45), (run.screen.colors, run.screen.largest)
            assert {at for at, cell in run.screen.left.items() if cell[0] == "image"} == {at for at in wanted if at[1] + 1 < ROWS}
    # tmux, a terminal that says nothing, and one that is not asked: characters.
    tmux = {NAME: b"\x1bP>|tmux 3.8a" + ST, CELL: SIZE, ATTRIBUTES: b"\x1b[?1;2;4c"}
    for way, answers in ((ASK, tmux), (ASK, {NAME: b"", CELL: b"", ATTRIBUTES: b""}), (CHARACTERS, {})):
        run = Run(program, way, marks, answers)
        said, wanted = run.finish()
        assert said == CHARACTERS and not run.screen.pictures
        assert run.screen.left and all(cell[0] == "text" for cell in run.screen.left.values())
    # Ended by a signal: the picture is taken back all the same.
    run = Run(program, KITTY, marks, {})
    run.until(lambda screen: screen.stored)
    run.finish(signal.SIGTERM)
    assert run.screen.held == 1 and not run.screen.stored
    print("pictures_terminal passed")


if __name__ == "__main__":
    main(*sys.argv[1:])
