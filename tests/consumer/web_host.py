#!/usr/bin/env python3
"""Drive Argand's web host over real loopback sockets.

Run as `python3 -I web_host.py PROBE`. PROBE is argand_web_host_probe
(tests/consumer/web_host.c). This driver starts it, steps it over a command
pipe with a clock it controls, and talks HTTP and WebSocket to it with raw
sockets. It uses loopback TCP only (127.0.0.1 and ::1, system-chosen
ports) and never reaches another host.
"""

import glob
import json
import os
import pty
import re
import select
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import fcntl
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROBE = None
SECRETS = set()          # every secret and token seen, checked against logs at the end
RESPONSES = []           # every non-101 HTTP response received
LOGS = []                # the probes' captured stdout and stderr files
COOKIE = "probe-cookie-value-4f1c2a"
KEY_HEADER = "dGhlIHNhbXBsZSBub25jZQ=="
SECOND = 1000000
NAMED = {"escape": 0x110000, "enter": 0x110001, "tab": 0x110002}
KIND = {"key": 0, "text": 1, "paste": 2, "down": 3, "move": 4, "up": 5, "wheel": 6, "cancel": 7,
        "focus_gain": 8, "focus_loss": 9, "host_cancel": 10, "resize": 11}


# ---- the probe ---------------------------------------------------------

class Host:
    def __init__(self, *options, mode="serve", order=None, stdin=None, stdout=None):
        command_read, self.command_write = os.pipe()
        report_read, report_write = os.pipe()
        self.out = tempfile.TemporaryFile()
        self.err = tempfile.TemporaryFile()
        argv = [PROBE, mode, str(command_read), str(report_write)] + ([order] if order else []) + list(options)
        self.process = subprocess.Popen(argv, pass_fds=(command_read, report_write),
                                        stdin=stdin if stdin is not None else subprocess.DEVNULL,
                                        stdout=stdout if stdout is not None else self.out, stderr=self.err,
                                        start_new_session=mode == "mirror")
        os.close(command_read)
        os.close(report_write)
        self.commands = os.fdopen(self.command_write, "w")
        self.reports = os.fdopen(report_read, "r")
        self.port = self.read()["port"]
        self.now = 1000

    def read(self):
        ready, _, _ = select.select([self.reports], [], [], 60)
        assert ready, "the probe did not answer in 60 s"
        line = self.reports.readline()
        if not line:
            self.process.wait(timeout=5)
            self.err.seek(0)
            raise AssertionError("the probe exited: " + self.err.read().decode(errors="replace"))
        return json.loads(line)

    def call(self, command):
        self.commands.write(command + "\n")
        self.commands.flush()
        return self.read()

    def step(self, count=1, dt=1000):
        report = self.call(f"step {count} {dt}")
        self.now = report["now"]
        return report

    def url(self):
        report = self.call("url")
        match = re.search(r"#t=([0-9a-f]{32})$", report["url"])
        if match:
            SECRETS.add(match.group(1))
        return report["url"], match.group(1) if match else None

    def events(self):
        return self.call("events")

    def counters(self):
        return self.call("counters")

    def close(self):
        try:
            self.call("quit")
        except (AssertionError, BrokenPipeError):
            pass
        self.process.wait(timeout=30)
        self.commands.close()
        self.reports.close()
        for f in (self.out, self.err):
            f.seek(0)
            LOGS.append(f.read())
        assert self.process.returncode == 0, f"probe exit {self.process.returncode}: {LOGS[-1][-2000:]!r}"

    def __enter__(self):
        return self

    def __exit__(self, kind, *_):
        if kind:
            self.process.kill()
            self.process.wait()
        else:
            self.close()


# ---- a raw HTTP and WebSocket client -----------------------------------

def request_bytes(port, target="/", host=None, extra=(), upgrade=False, method="GET"):
    host = host if host is not None else f"127.0.0.1:{port}"
    lines = [f"{method} {target} HTTP/1.1"]
    if host is not False:
        lines.append(f"Host: {host}")
    if upgrade:
        lines += ["Upgrade: websocket", "Connection: Upgrade", f"Sec-WebSocket-Key: {KEY_HEADER}",
                  "Sec-WebSocket-Version: 13"]
    lines += list(extra)
    return ("\r\n".join(lines) + "\r\n\r\n").encode()


class Client:
    def __init__(self, host, family=socket.AF_INET, address="127.0.0.1", rcvbuf=None):
        self.host = host
        self.sock = socket.socket(family, socket.SOCK_STREAM)
        # As a browser's WebSocket: no Nagle. With it, Linux holds a small write behind an
        # unacknowledged one until a delayed ACK (up to 40 ms), longer than a few test steps.
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        if rcvbuf:
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
        self.sock.connect((address, host.port))
        self.sock.setblocking(False)
        self.buffer = b""
        self.messages = []
        self.closed = False
        self.close_code = None
        self.screen = None
        self.hellos, self.links, self.copies = [], [], []
        self.session = None     # (token, verifier) from this connection's S message

    def send(self, data):
        self.sock.setblocking(True)
        self.sock.sendall(data)
        self.sock.setblocking(False)

    def receive(self, limit=1 << 26):
        got = 0
        while got < limit and self.sock.fileno() >= 0:
            try:
                data = self.sock.recv(1 << 20)
            except BlockingIOError:
                return got
            except (ConnectionResetError, OSError):
                self.closed = True
                return got
            if not data:
                self.closed = True
                return got
            self.buffer += data
            got += len(data)
        return got

    def pump(self, until=None, steps=40, dt=1000, read=True):
        """Step until something is so, in at most this many steps of dt. A busy computer can take longer than that to
        carry bytes between the two sockets: then the host goes on with its clock standing still, so no limit of its
        own is stretched, for up to 10 s of real time."""
        end = None
        while steps > 0 or (until and time.monotonic() < end):
            self.host.step(1, dt if steps > 0 else 0)
            steps -= 1
            if steps <= 0 and end is None:
                end = time.monotonic() + 10
            if read or steps < 0:
                time.sleep(0.002)
            if read:
                self.receive()
                self.parse()
            if until and until():
                return True
        return bool(until and until())

    def closes(self, seconds=30):
        """Whether this end sees the connection closed, without another step of the host: it has closed it already."""
        end = time.monotonic() + seconds
        while not self.closed and time.monotonic() < end:
            self.receive()
            time.sleep(0.002)
        return self.closed

    def http(self, data, steps=20):
        """Send a request and read one HTTP response: (status, headers, body)."""
        self.send(data)
        self.pump(lambda: self.closed or self._response_ready(), steps=steps, read=False)
        for _ in range(steps):
            self.receive()
            if self.closed or self._response_ready():
                break
            self.host.step(1, 1000)
            time.sleep(0.002)
        return self.response()

    def _response_ready(self):
        self.receive()
        head, sep, rest = self.buffer.partition(b"\r\n\r\n")
        if not sep:
            return False
        status = int(head.split(b" ")[1])
        if status == 101:
            return True
        length = re.search(rb"(?i)content-length: (\d+)", head)
        return length is not None and len(rest) >= int(length.group(1))

    def response(self):
        head, sep, rest = self.buffer.partition(b"\r\n\r\n")
        assert sep, f"no response: {self.buffer[:200]!r}"
        lines = head.decode("latin-1").split("\r\n")
        status = int(lines[0].split(" ")[1])
        headers = {}
        for line in lines[1:]:
            name, _, value = line.partition(":")
            headers[name.strip().lower()] = value.strip()
        if status == 101:
            self.buffer = rest
            return status, headers, b""
        length = int(headers.get("content-length", "0"))
        body = rest[:length]
        self.buffer = rest[length:]
        RESPONSES.append(head + b"\r\n\r\n" + body)
        return status, headers, body

    def upgrade(self, query="", host=None, extra=(), steps=20):
        status, headers, _ = self.http(request_bytes(self.host.port, "/ws" + query, host=host, extra=extra, upgrade=True),
                                       steps=steps)
        self.parse()
        return status, headers

    # frames
    def frame(self, opcode, payload=b"", fin=True, mask=True, rsv=0, length=None):
        length = len(payload) if length is None else length
        first = (0x80 if fin else 0) | rsv | opcode
        if length < 126:
            head = struct.pack("!BB", first, (0x80 if mask else 0) | length)
        elif length < 65536:
            head = struct.pack("!BBH", first, (0x80 if mask else 0) | 126, length)
        else:
            head = struct.pack("!BBQ", first, (0x80 if mask else 0) | 127, length)
        if not mask:
            return head + payload
        key = os.urandom(4)
        masked = bytes(b ^ key[i % 4] for i, b in enumerate(payload)) if len(payload) < 4096 else _mask(payload, key)
        return head + key + masked

    def send_frame(self, opcode, payload=b"", **kw):
        self.send(self.frame(opcode, payload, **kw))

    def send_json(self, obj):
        self.send_frame(1, json.dumps(obj, ensure_ascii=False, separators=(",", ":")).encode())

    def parse(self):
        while len(self.buffer) >= 2:
            b0, b1 = self.buffer[0], self.buffer[1]
            length, at = b1 & 127, 2
            if length == 126:
                if len(self.buffer) < 4:
                    return
                length, at = struct.unpack("!H", self.buffer[2:4])[0], 4
            elif length == 127:
                if len(self.buffer) < 10:
                    return
                length, at = struct.unpack("!Q", self.buffer[2:10])[0], 10
            assert not b1 & 0x80, "server frames are never masked"
            if len(self.buffer) < at + length:
                return
            payload = self.buffer[at:at + length]
            self.buffer = self.buffer[at + length:]
            opcode = b0 & 15
            self.messages.append((opcode, payload))
            if opcode == 8:
                self.close_code = struct.unpack("!H", payload[:2])[0] if len(payload) >= 2 else 1005
            if opcode == 2:
                self.apply(payload)

    def apply(self, payload):
        if payload[:1] == b"S":
            assert payload[1] == 1 and len(payload) == 34 and not self.hellos, "S comes first, once"
            self.session = (payload[2:18].hex(), payload[18:34].hex())
            SECRETS.update(self.session)
        elif payload[:1] == b"H":
            self.hellos.append(decode_hello(payload))
            h = self.hellos[-1]
            self.screen = {"columns": h["columns"], "rows": h["rows"], "cells": {}, "letters": {}, "fulls": 0, "frames": 0}
        elif payload[:1] == b"L" and self.screen is not None:
            self.links.append(decode_links(payload))
        elif payload[:1] == b"C":
            self.copies.append(payload[1:])
        elif payload[:1] == b"F" and self.screen is not None:
            runs, covered = decode_frame(payload)
            self.screen["frames"] += 1
            self.screen["last_flags"] = payload[5]
            self.screen["last_covered"] = covered
            for x, y, records in runs:
                for glyph, columns, fg, bg, letters in records:
                    self.screen["cells"][(x, y)] = (glyph, columns, fg, bg)
                    self.screen["letters"][(x, y)] = letters
                    if columns == 2:
                        self.screen["cells"].pop((x + 1, y), None)
                    x += columns
            self.screen["last_runs"] = runs

    def wait_close(self, steps=20):
        self.pump(lambda: self.close_code is not None or self.closed, steps=steps)
        return self.close_code

    def shut(self):
        try:
            self.sock.close()
        except OSError:
            pass


def _mask(payload, key):
    whole = (key * (len(payload) // 4 + 1))[:len(payload)]
    return (int.from_bytes(payload, "big") ^ int.from_bytes(whole, "big")).to_bytes(len(payload), "big")


def decode_hello(p):
    columns, rows = struct.unpack("<HH", p[2:6])
    flags = p[9]
    at = 10
    length = struct.unpack("<H", p[at:at + 2])[0]
    return {"version": p[1], "columns": columns, "rows": rows, "matte": tuple(p[6:9]), "flags": flags,
            "title": p[at + 2:at + 2 + length].decode()}


def decode_links(p):
    links, at = [], 3
    for _ in range(struct.unpack("<H", p[1:3])[0]):
        x, y, columns, length = struct.unpack("<HHHH", p[at:at + 8])
        links.append((x, y, columns, p[at + 8:at + 8 + length].decode()))
        at += 8 + length
    assert at == len(p), (at, len(p))
    return links


def decode_frame(p):
    runs = []
    count = struct.unpack("<H", p[6:8])[0]
    at, covered = 8, 0
    for _ in range(count):
        x, y, n = struct.unpack("<HHH", p[at:at + 6])
        at += 6
        records = []
        for _ in range(n):
            length = p[at]
            glyph = p[at + 1:at + 1 + length]
            at += 1 + length
            columns, letters = p[at] & 15, p[at] >> 4
            fg = tuple(p[at + 1:at + 4])
            bg = tuple(p[at + 4:at + 7])
            at += 7
            records.append((glyph, columns, fg, bg, letters))
            covered += columns
        runs.append((x, y, records))
    assert at == len(p), "an F message has trailing bytes"
    return runs, covered


def settle(host, input=0, dropped=0, steps=20):
    """Step until the host has delivered and dropped the expected counts; returns the totals."""
    total = {"input": 0, "dropped": 0, "clients": 0, "result": 0}
    for _ in range(steps):
        time.sleep(0.003)
        report = host.step(1, 1000)
        total["input"] += report["input"]
        total["dropped"] += report["dropped"]
        total["clients"] = report["clients"]
        total["result"] = report["result"] or total["result"]
        if total["input"] >= input and total["dropped"] >= dropped:
            break
    report = host.step(1, 1000)
    total["input"] += report["input"]
    total["dropped"] += report["dropped"]
    total["clients"] = report["clients"]
    return total


def await_close(c, seconds=1.0):
    """Read until a close frame or the end of the stream, without stepping (the host may be closed)."""
    end = time.monotonic() + seconds
    while time.monotonic() < end and c.close_code is None and not c.closed:
        c.receive()
        c.parse()
        time.sleep(0.005)
    return c.close_code


def accepted(host, count=1, tries=100):
    """Step until the host holds count pending connections: connect() can return before the
    connection reaches the listen queue, so one step is not always enough."""
    for _ in range(tries):
        time.sleep(0.002)
        host.step(1, 1000)
        if host.counters()["pending"] >= count:
            return True
    return False


def connected(host, query=None, **kw):
    """An upgraded client holding a fresh URL secret, with its hello and full frame read."""
    c = Client(host, **kw)
    if query is None:
        _, secret = host.url()
        query = f"?t={secret}" if secret else ""
    status, _ = c.upgrade(query)
    assert status == 101, status
    c.pump(lambda: c.screen is not None and c.screen["frames"] >= 1)
    return c


def status_of(host, data, **kw):
    c = Client(host, **kw)
    status, headers, body = c.http(data)
    assert headers.get("connection") == "close" or status == 101, headers
    c.shut()
    return status, headers, body


# ---- checks --------------------------------------------------------------

CHECKS = []


def check(function):
    CHECKS.append(function)
    return function


@check
def page_and_headers():
    with Host("size=40x12") as host:
        page = open(os.path.join(ROOT, "src", "web_host_page.html"), "rb").read()
        for target in ("/", "/?stats=1", "/"):
            status, headers, body = status_of(host, request_bytes(host.port, target))
            assert status == 200 and body == page, (status, len(body))
            assert headers["content-type"] == "text/html; charset=utf-8"
            csp = headers["content-security-policy"]
            assert re.fullmatch(r"default-src 'none'; script-src 'sha256-[A-Za-z0-9+/]{43}='; style-src "
                                r"'sha256-[A-Za-z0-9+/]{43}='; connect-src 'self' ws://127\.0\.0\.1:%d; base-uri 'none'; "
                                r"form-action 'none'; frame-ancestors 'none'" % host.port, csp), csp
            assert "unsafe-inline" not in csp
            assert headers["x-content-type-options"] == "nosniff" and headers["referrer-policy"] == "no-referrer"
            assert headers["cache-control"] == "no-store" and headers["connection"] == "close"
        # The hashes are those of the page's one script and one style.
        import base64
        import hashlib
        text = page.decode()
        script = re.search(r"<script>(.*?)</script>", text, re.S).group(1)
        style = re.search(r"<style>(.*?)</style>", text, re.S).group(1)
        digest = lambda s: base64.b64encode(hashlib.sha256(s.encode()).digest()).decode()
        assert f"script-src 'sha256-{digest(script)}'" in csp and f"style-src 'sha256-{digest(style)}'" in csp
        status, headers, body = status_of(host, request_bytes(host.port, "/nope"))
        assert status == 403 and headers["content-security-policy"] == "default-src 'none'; frame-ancestors 'none'"
        assert body == b"forbidden\n"


@check
def page_header_that_does_not_fit():
    """A page response header longer than its buffer is refused, never sent cut short (test hook)."""
    with Host("size=40x12") as host:
        host.call("set header_limit 200")
        status, headers, body = status_of(host, request_bytes(host.port, "/"))
        assert status == 503 and body == b"service unavailable\n", (status, body[:60])
        host.call("set header_limit 0")
        assert status_of(host, request_bytes(host.port, "/"))[0] == 200


def expected_glyph(raw, columns, lead, alpha):
    """The wire glyph for a cell of the probe's frame, by section 4.3."""
    glyph = bytes.fromhex(raw)
    if not glyph or not alpha:
        return b""
    text = glyph.decode()
    if any(ord(ch) < 0x20 or 0x7f <= ord(ch) <= 0x9f for ch in text):
        return b" "
    if text == "́":
        return "◌́".encode()
    if len(glyph) > 32:
        return "�".encode()
    return glyph


@check
def hello_full_frame_and_glyphs():
    with Host("size=40x12") as host:
        c = connected(host)
        h = c.hellos[0]
        assert h["version"] == 1 and (h["columns"], h["rows"]) == (40, 12) and h["matte"] == (20, 24, 32)
        assert h["flags"] == 0 and c.session is not None and h["title"] == "Probe <b>&amp;</b>"
        assert c.screen["last_flags"] == 0
        grid = host.call("grid")
        assert (grid["columns"], grid["rows"]) == (40, 12)
        checked = 0
        for index, (raw, columns, fg, bg, lead, alpha) in enumerate(grid["cells"]):
            x, y = index % 40, index // 40
            if not lead:
                assert (x, y) not in c.screen["cells"], (x, y)
                continue
            glyph, wire_columns, wire_fg, wire_bg = c.screen["cells"][(x, y)]
            assert glyph == expected_glyph(raw, columns, lead, alpha), (x, y, raw, glyph)
            assert wire_columns == max(1, columns), (x, y)
            assert wire_fg == tuple(fg.to_bytes(3, "big")) and wire_bg == tuple(bg.to_bytes(3, "big")), (x, y)
            checked += 1
        cells = c.screen["cells"]
        assert cells[(0, 3)][:2] == ("漢".encode(), 2) and (1, 3) not in cells
        assert cells[(0, 4)][0] == "◌́".encode()
        assert cells[(2, 4)][0] == "�".encode()
        assert cells[(2, 5)][0] == b""                       # foreground alpha 0
        assert cells[(0, 5)][3] != (20, 24, 32)               # a translucent background is flattened
        assert cells[(1, 5)][3] == (20, 24, 32)               # a transparent one shows the matte
        assert cells[(0, 1)][0] == "┌".encode() and cells[(0, 2)][0] == "⠁".encode()
        print(f"  {checked} lead cells equal the tree's frame")
        c.shut()


@check
def frame_area_and_unchanged():
    with Host("size=1000x100", "max=1024x512") as host:
        c = connected(host)
        assert (c.hellos[0]["columns"], c.hellos[0]["rows"]) == (500, 100)
        c.shut()
    with Host("size=240x70") as host:
        c = connected(host)
        c.pump(steps=5)
        before = host.counters()
        report = host.step(100, 1000)
        assert report["bytes"] == 0 and not report["broadcast"], report
        # Steps that find the generation the clients have already take the grid as it was, without reading the frame.
        after = host.counters()
        assert after["grids_copied"] - before["grids_copied"] >= 1, (before, after)
        print("     grids copied", after["grids_copied"] - before["grids_copied"], "rows kept", after["rows_kept"])
        c.shut()


@check
def secrets_and_sessions():
    with Host("size=40x12", "clients=1") as host:
        bad = ["", "?t=", "?t=" + "0" * 31, "?t=" + "0" * 33, "?t=" + "A" * 32, "?x=" + "0" * 32]
        for query in bad:
            c = Client(host)
            assert c.upgrade(query)[0] == 403, query
            c.shut()
        _, secret = host.url()
        assert Client(host).upgrade(f"?s={secret}")[0] == 403          # a URL secret is not a session token
        assert Client(host).upgrade(f"?t={secret.upper()}")[0] == 403
        first = connected(host, f"?t={secret}")
        client_token, verifier = first.session
        assert Client(host).upgrade(f"?t={secret}")[0] == 403          # spent
        assert Client(host).upgrade(f"?t={client_token}")[0] == 403    # a token is not a URL secret
        assert Client(host).upgrade(f"?s={verifier}")[0] == 403        # the verifier is never accepted
        assert Client(host).upgrade(f"?s={client_token}")[0] == 403    # held by a live connection
        # A full pool answers 503 and does not spend the URL secret.
        _, second = host.url()
        assert Client(host).upgrade(f"?t={second}")[0] == 503
        first.shut()
        first.pump(lambda: host.step(1, 1000)["clients"] == 0, steps=50)
        again = connected(host, f"?t={second}")
        other_token, other_verifier = again.session
        assert other_token != client_token and other_verifier == verifier   # a token per admission, one verifier
        again.shut()
        again.pump(steps=3)
        # A reconnect (as after a reload) uses the tab's token; the page still loads without a secret.
        assert status_of(host, request_bytes(host.port, "/"))[0] == 200
        back = connected(host, f"?s={client_token}")
        assert back.session == (client_token, verifier)
        back.shut()
        back.pump(steps=3)
        back = connected(host, f"?s={other_token}")
        assert back.session == (other_token, verifier)
        back.shut()
        back.pump(steps=3)
        # At most four unspent URLs: a fifth retires the oldest.
        minted = [host.url()[1] for _ in range(5)]
        assert Client(host).upgrade(f"?t={minted[0]}")[0] == 403
        report = host.step(1, 1000)
        late = connected(host, f"?t={minted[4]}")
        assert host.step(1, 1000)["clients"] == 1
        late.shut()
        del report


@check
def session_tokens():
    """A token per admission; it admits one connection at a time; the 65th retires the oldest."""
    with Host("size=40x12", "clients=16") as host:
        holder = connected(host)
        token = holder.session[0]
        # The reviewer's maxc.py: while the tab holds its token, no second connection gets in.
        extra = [Client(host) for _ in range(8)]
        assert [c.upgrade(f"?s={token}")[0] for c in extra] == [403] * 8
        assert host.step(1, 1000)["clients"] == 1
        for c in extra:
            c.shut()
        # After a drop the tab reconnects with it, once.
        holder.shut()
        holder.pump(lambda: host.step(1, 1000)["clients"] == 0, steps=50)
        again = connected(host, f"?s={token}")
        assert again.session[0] == token and Client(host).upgrade(f"?s={token}")[0] == 403
        again.shut()
        again.pump(lambda: host.step(1, 1000)["clients"] == 0, steps=50)
        # 64 newer admissions retire it; a newer one still works.
        newest = None
        for _ in range(64):
            c = connected(host)
            newest = c.session[0]
            c.shut()
            c.pump(lambda: host.step(1, 1000)["clients"] == 0, steps=50)
        assert Client(host).upgrade(f"?s={token}")[0] == 403
        last = connected(host, f"?s={newest}")
        assert last.session[0] == newest
        last.shut()


@check
def nothing_before_the_101():
    """A control frame pipelined behind an upgrade is answered after the 101, never before it."""
    with Host("size=40x12") as host:
        for extra, code in ((Client.frame(None, 9, b"pp"), None), (Client.frame(None, 1, b"x", mask=False), 1002)):
            _, secret = host.url()
            c = Client(host)
            c.send(request_bytes(host.port, f"/ws?t={secret}", upgrade=True) + extra)
            for _ in range(10):
                time.sleep(0.003)
                host.step(1, 1000)
                c.receive()
            assert c.buffer.startswith(b"HTTP/1.1 101 "), c.buffer[:40]
            c.response()
            c.parse()
            if code is None:
                assert (10, b"pp") in c.messages, c.messages[:3]
            else:
                assert c.close_code == code, c.close_code
            c.shut()


@check
def grammar():
    with Host("size=40x12") as host:
        p = host.port
        _, s = host.url()
        good_host = f"127.0.0.1:{p}"
        cases = [
            (request_bytes(p, f"/ws?t={s}&x=1", upgrade=True), 403),
            (request_bytes(p, f"/ws?t={s}&t={s}", upgrade=True), 403),
            (request_bytes(p, "/ws?t=%30" + s[3:], upgrade=True), 403),
            (request_bytes(p, f"/ws?stats=1&t={s}", upgrade=True), 403),
            (f"GET http://{good_host}/ HTTP/1.1\r\nHost: {good_host}\r\n\r\n".encode(), 400),
            (f"GET * HTTP/1.1\r\nHost: {good_host}\r\n\r\n".encode(), 400),
            (f"GET / HTTP/1.1\nHost: {good_host}\n\n".encode(), 400),
            (f"GET / HTTP/1.1\r\nHost : {good_host}\r\n\r\n".encode(), 400),
            (f"GET / HTTP/1.1\r\nHost: {good_host}\r\nX-A: 1\r\n  folded\r\n\r\n".encode(), 400),
            (f"GET / HTTP/1.1\r\nHost: {good_host}\r\nContent-Length: 0\r\n\r\n".encode(), 400),
            (f"GET / HTTP/1.1\r\nHost: {good_host}\r\nTransfer-Encoding: chunked\r\n\r\n".encode(), 400),
            (f"GET / HTTP/1.1\r\nhOsT: {good_host}\r\nHOST: {good_host}\r\n\r\n".encode(), 400),
            (b"GET / HTTP/1.1\r\nX-A: 1\r\n\r\n", 400),
            (f"GET / HTTP/1.0\r\nHost: {good_host}\r\n\r\n".encode(), 400),
            (f"POST / HTTP/1.1\r\nHost: {good_host}\r\n\r\n".encode(), 405),
            (f"GET / HTTP/1.1\r\nhOsT: {good_host}\r\n\r\n".encode(), 200),
            (f"GET / HTTP/1.1\r\nHost:  {good_host} \t\r\n\r\n".encode(), 200),
            (f"GET / HTTP/1.1\r\nHost: {good_host}\r\nX-Bad: a\x01b\r\n\r\n".encode(), 400),
            (request_bytes(p, f"/ws?t={s}", extra=["Connection: keep-alive"], upgrade=False) , 400),
        ]
        for data, expected in cases:
            status = status_of(host, data)[0]
            assert status == expected, (data[:80], status, expected)
        # Connection: keep-alive, Upgrade upgrades; keep-alive alone does not; extensions are ignored.
        c = Client(host)
        raw = request_bytes(p, f"/ws?t={s}", extra=["Upgrade: websocket", "Connection: keep-alive, Upgrade",
                                                   f"Sec-WebSocket-Key: {KEY_HEADER}", "Sec-WebSocket-Version: 13",
                                                   "Sec-WebSocket-Extensions: permessage-deflate"])
        status, headers, _ = c.http(raw)
        assert status == 101 and "sec-websocket-extensions" not in headers and "sec-websocket-protocol" not in headers
        c.shut()
        _, s2 = host.url()
        raw = request_bytes(p, f"/ws?t={s2}", extra=["Upgrade: websocket", "Connection: keep-alive",
                                                    f"Sec-WebSocket-Key: {KEY_HEADER}", "Sec-WebSocket-Version: 13"])
        assert status_of(host, raw)[0] == 400
        for bad in (["Sec-WebSocket-Version: 8"], ["Sec-WebSocket-Key: c2hvcnQ="]):
            extra = ["Upgrade: websocket", "Connection: Upgrade"] + bad
            if not bad[0].startswith("Sec-WebSocket-Key"):
                extra.append(f"Sec-WebSocket-Key: {KEY_HEADER}")
            else:
                extra.append("Sec-WebSocket-Version: 13")
            assert status_of(host, request_bytes(p, f"/ws?t={s2}", extra=extra))[0] == 400
    with Host("size=40x12", "open") as host:
        p = host.port
        assert status_of(host, request_bytes(p, "/"))[0] == 200
        assert status_of(host, request_bytes(p, "/?stats=1"))[0] == 200
        assert status_of(host, request_bytes(p, "/ws?t=x", upgrade=True))[0] == 404
        assert status_of(host, request_bytes(p, "/other"))[0] == 404
        c = connected(host, "")
        assert c.session is None
        c.shut()


@check
def host_origin_and_precedence():
    with Host("size=40x12") as host:
        p = host.port
        _, s = host.url()
        for value in (f"localhost:{p}", f"evil.com:{p}", "127.0.0.1", f"127.0.0.1:{p + 1}", f"[::1]:{p}",
                      f"127.0.0.1.evil.com:{p}", f"LOCALHOST:{p}"):
            assert status_of(host, request_bytes(p, f"/ws?t={s}", host=value, upgrade=True))[0] == 403, value
            assert status_of(host, request_bytes(p, "/", host=value))[0] == 403, value
        for origin in ("http://evil.com", "null", f"http://127.0.0.1:{p + 1}", f"http://localhost:{p}",
                       f"https://127.0.0.1:{p}"):
            c = Client(host)
            assert c.upgrade(f"?t={s}", extra=[f"Origin: {origin}"])[0] == 403, origin
        c = Client(host)
        assert c.upgrade(f"?t={s}", extra=[f"Origin: http://127.0.0.1:{p}"])[0] == 101
        c.shut()
        _, s = host.url()
        assert status_of(host, request_bytes(p, "/nope", host=f"evil.com:{p}"))[0] == 403
        assert status_of(host, request_bytes(p, "/favicon.ico"))[0] == 403
        assert status_of(host, request_bytes(p, f"/?t={s}"))[0] == 404
        assert status_of(host, request_bytes(p, f"/nope?t={s}"))[0] == 404
    with Host("size=40x12", "v6") as host:
        p = host.port
        url, s = host.url()
        assert url.startswith(f"http://[::1]:{p}/#t=")
        status, headers, _ = status_of(host, request_bytes(p, "/", host=f"[::1]:{p}"), family=socket.AF_INET6, address="::1")
        # 'self' is what lets Chrome connect on [::1]; ws://[::1]:P alone was refused by its own policy.
        assert status == 200 and f"connect-src 'self' ws://[::1]:{p};" in headers["content-security-policy"], headers
        assert status_of(host, request_bytes(p, "/", host=f"127.0.0.1:{p}"), family=socket.AF_INET6, address="::1")[0] == 403
        c = Client(host, family=socket.AF_INET6, address="::1")
        assert c.upgrade(f"?t={s}", host=f"[::1]:{p}", extra=[f"Origin: http://[::1]:{p}"])[0] == 101
        c.shut()


@check
def head_deadlines_and_cookie():
    with Host("size=40x12") as host:
        silent = Client(host)
        drip = Client(host)
        drip.send(b"G")
        for i in range(4):
            host.step(1, 1 * SECOND)
            drip.send(b"E"[:1] if i == 0 else b"T"[:1])
            drip.receive()
            silent.receive()
        # Accepted at the first of those steps: 3 s have passed. One more second: still open.
        host.step(1, 1 * SECOND)
        time.sleep(0.01)
        silent.receive()
        drip.receive()
        assert not silent.closed and not drip.closed
        host.step(1, 1 * SECOND)
        assert silent.closes() and drip.closes(), "a connection without a complete head lives 5 s at most"
        status = status_of(host, b"GET / HTTP/1.1\r\nX: " + b"a" * 8200 + b"\r\n\r\n")[0]
        assert status == 431
        _, s = host.url()
        c = Client(host)
        status, _ = c.upgrade(f"?t={s}", extra=[f"Cookie: {COOKIE}; " + "k=" + "v" * 6000])
        assert status == 101
        c.shut()
    with Host("mirror") as host:
        # The polling API: an idle MIRROR host has no deadline; a silent connection gives 5 s.
        assert host.step(1, 1000)["result"] == 0 and host.call("deadline")["any"] == 0
        silent = Client(host)
        assert accepted(host)
        deadline = host.call("deadline")
        assert deadline["any"] and deadline["at"] == host.now + 5 * SECOND, deadline
        fds = host.call("fds")["fds"]
        assert fds[0] == [1, 0] and fds[1] == [1, 0]
        silent.send(request_bytes(host.port, "/"))
        host.step(1, 1000)
        assert host.call("fds")["fds"][1] in ([1, 0], [0, 1])   # draining after the page, or still sending it
        silent.shut()


@check
def connected_browser_limit():
    """The admitted-browser limit is independent of the pending HTTP pool."""
    with Host("size=40x12", "clients=2") as host:
        a, b = connected(host), connected(host)
        _, s = host.url()
        assert Client(host).upgrade(f"?t={s}")[0] == 503
        a.shut()
        b.shut()


@check
def connected_browser_limit_raised():
    """max_clients is a setting past the 16 it was held to: 20 browsers at once, and the 21st is refused."""
    with Host("size=40x12", "clients=20") as host:
        browsers = [connected(host) for _ in range(20)]
        _, s = host.url()
        assert Client(host).upgrade(f"?t={s}")[0] == 503
        for browser in browsers:
            browser.shut()


@check
def connection_burst():
    """100 connections made between two steps all reach the listen queue."""
    with Host("size=40x12") as host:
        socks, refused = [], 0
        for _ in range(100):
            s = socket.socket()
            s.settimeout(2)
            try:
                s.connect(("127.0.0.1", host.port))
                socks.append(s)
            except OSError:
                refused += 1
                s.close()
        assert refused == 0, f"{refused} of 100 connections were refused"
        for s in socks:
            s.close()
        host.step(10, 1000)
        assert status_of(host, request_bytes(host.port, "/"))[0] == 200


@check
def emfile():
    with Host("size=40x12") as host:
        assert host.call("hog")["hogged"] > 0
        c = Client(host)
        for _ in range(100):                          # until the queued connection meets the limit
            time.sleep(0.002)
            report = host.step(1, 1000)
            assert report["result"] == 0
            counters = host.counters()
            if counters["emfile_stops"]:
                break
        fds = host.call("fds")["fds"]
        host.call("unhog")
        assert counters["emfile_stops"] >= 1 and fds[0][0] == 0, (counters, fds)
        c.shut()
        host.step(1, 1000)
        assert status_of(host, request_bytes(host.port, "/"))[0] == 200     # accepting resumed


@check
def input_round_trips_and_normalisation():
    with Host("size=40x12", "capture") as host:
        c = connected(host)
        host.events()
        messages = [
            {"type": "key", "key": 65, "mods": 1},
            {"type": "text", "text": "héllo"},
            {"type": "paste", "text": "a\nbé"},
            {"type": "down", "x": 3, "y": 2, "button": 1},
            {"type": "move", "x": 4, "y": 2},
            {"type": "up", "x": 4, "y": 2, "button": 1},
            {"type": "wheel", "x": 1, "y": 1, "dx": 0, "dy": -3, "mods": 4},
        ]
        for m in messages:
            c.send_json(m)
        report = settle(host, input=7)
        assert report["input"] == 7 and report["dropped"] == 0, report
        events = [e for e in host.events()["events"] if e["kind"] != KIND["text"] or e["count"] != 1]
        kinds = [e["kind"] for e in events]
        assert kinds == [0, 1, 2, 3, 4, 5, 6], kinds
        key, text, paste, down, move, up, wheel = events
        assert key["key"] == 97 and key["mods"] == 1
        assert bytes.fromhex(text["text"]).decode() == "héllo" and bytes.fromhex(paste["text"]).decode() == "a\nbé"
        assert down["id"] == move["id"] == up["id"] and down["id"] != 0
        assert (down["pressed"], move["pressed"], up["pressed"], up["button"]) == (1, 1, 0, 1)
        assert (wheel["dy"], wheel["mods"]) == (-3, 4)
        drops = [
            {"type": "text", "text": "a\u001bb"},
            {"type": "key", "key": 97, "text": "\u0007"},
            {"type": "paste", "text": "a\u0000b"},
            {"type": "text", "text": "x" * 5000},
            {"type": "down", "x": 1.5, "y": 0, "button": 1},
            {"type": "key", "key": 1e100},
            {"type": "down", "x": 65536, "y": 0, "button": 1},
            {"type": "key", "key": 2 ** 53 + 1},
            {"type": "down", "x": 0, "y": 0, "button": 3},
            {"type": "down", "x": 0, "y": 0, "button": 128},
            {"type": "wheel", "x": 0, "y": 0, "dx": 0, "dy": 0},
            {"type": "wheel", "x": 0, "y": 0, "dx": 2000},
            {"type": "key", "key": 7},
            {"type": "key", "key": 0xD800},
            {"type": "key", "key": 97, "mods": 256},
            {"type": "key", "key": 97, "state": 3},
            {"type": "resize", "columns": 0, "rows": 5},
            {"type": "focus", "gained": 1},
        ]
        for m in drops:
            c.send_json(m)
        report = settle(host, dropped=len(drops))
        assert report["dropped"] == len(drops) and report["input"] == 0 and report["clients"] == 1, report
        assert host.events()["events"] == []
        c.send_json({"type": "move", "x": -0.0, "y": 0})
        report = settle(host, input=1)
        assert report["input"] == 1, (report, host.events())
        # A paste of 1 MiB of text in one message is delivered.
        big = "p" * ((1 << 20) - len('{"type":"paste","text":""}'))
        c.send_json({"type": "paste", "text": big})
        delivered = 0
        for _ in range(10):
            delivered += host.step(1, 1000)["input"]
            if delivered:
                break
        pastes = [e for e in host.events()["events"] if e["kind"] == KIND["paste"]]
        assert delivered == 1 and pastes and pastes[0]["count"] == len(big)
        c.shut()


@check
def framing():
    def fresh(host):
        return connected(host)

    cases = [
        ("unmasked", lambda c: c.send_frame(1, b"{}", mask=False), 1002),
        ("rsv1", lambda c: c.send_frame(1, b"{}", rsv=0x40), 1002),
        ("top bit length", lambda c: c.send(bytes([0x81, 0xff]) + (1 << 63).to_bytes(8, "big") + b"abcd"), 1002),
        ("binary", lambda c: c.send_frame(2, b"x"), 1003),
        ("invalid utf-8", lambda c: c.send_frame(1, b"\xff\xfe"), 1007),
        ("control fin 0", lambda c: c.send_frame(9, b"", fin=False), 1002),
        ("control 126", lambda c: c.send_frame(9, b"x" * 126), 1002),
        ("stray continuation", lambda c: c.send_frame(0, b"x"), 1002),
        ("text in message", lambda c: (c.send_frame(1, b"{", fin=False), c.send_frame(1, b"}")), 1002),
        ("opcode 3", lambda c: c.send_frame(3, b""), 1002),
        ("over 1 MiB", lambda c: c.send(c.frame(1, b"", length=(1 << 20) + 1)[:14]), 1009),
        ("two 600 KiB fragments", lambda c: (c.send_frame(1, b"a" * 614400, fin=False),
                                             c.send_frame(0, b"a" * 614400)), 1009),
        ("close length 1", lambda c: c.send_frame(8, b"\x03"), 1002),
        ("close 999", lambda c: c.send_frame(8, struct.pack("!H", 999)), 1002),
        ("close 1005", lambda c: c.send_frame(8, struct.pack("!H", 1005)), 1002),
        ("close 5000", lambda c: c.send_frame(8, struct.pack("!H", 5000)), 1002),
        ("close bad reason", lambda c: c.send_frame(8, struct.pack("!H", 1000) + b"\xff"), 1007),
        ("close 1000", lambda c: c.send_frame(8, struct.pack("!H", 1000) + b"bye"), 1000),
        ("close 4000", lambda c: c.send_frame(8, struct.pack("!H", 4000)), 4000),
        ("empty first text message", lambda c: c.send_frame(1, b""), 1008),
        ("malformed json", lambda c: c.send_frame(1, b"{\"type\":"), 1008),
        ("lone surrogate", lambda c: c.send_frame(1, b'{"type":"text","text":"\\ud800"}'), 1008),
        ("40 members", lambda c: c.send_json(dict({"type": "key", "key": 97}, **{f"m{i}": i for i in range(40)})), 1008),
        ("depth 4", lambda c: c.send_frame(1, b'{"type":"key","a":{"b":{"c":1}}}'), 1008),
        ("unknown type", lambda c: c.send_json({"type": "nope"}), 1008),
        ("no type", lambda c: c.send_json({"key": 97}), 1008),
        ("array", lambda c: c.send_frame(1, b"[1]"), 1008),
    ]
    with Host("size=40x12", "clients=16") as host:
        for name, act, code in cases:
            c = fresh(host)
            act(c)
            got = c.wait_close()
            assert got == code, (name, got, code)
            assert host.step(1, 1000)["clients"] == 0, (name, "the host lets go of the connection with its close frame")
            assert c.closes(), name
            c.shut()
        # An empty close is echoed empty (no code, 1005 to the client); input after a close is ignored.
        c = fresh(host)
        c.send_frame(8, b"")
        c.send_json({"type": "key", "key": 97})
        assert c.wait_close() == 1005
        assert host.step(1, 1000)["input"] == 0
        c.shut()
        # Pings are answered with the latest payload; one depth-3 object is fine.
        c = fresh(host)
        c.send_frame(9, b"hello")
        c.send_frame(1, b'{"type":"key","key":97,"extra":{"a":1}}')
        c.pump(lambda: any(op == 10 for op, _ in c.messages), steps=50)
        assert (10, b"hello") in c.messages and not c.closed
        c.shut()


@check
def fragments_with_pings():
    """1 MiB in 10,000 fragments with a ping after every 100 (N3)."""
    with Host("size=40x12") as host:
        c = connected(host)
        host.events()
        prefix, suffix = b'{"type":"paste","text":"', b'"}'
        body = b"f" * ((1 << 20) - len(prefix) - len(suffix))
        message = prefix + body + suffix
        size = len(message) // 10000 + 1
        pieces = [message[i:i + size] for i in range(0, len(message), size)]
        stream = bytearray()
        pings, last_ping = 0, None
        for i, piece in enumerate(pieces):
            stream += c.frame(1 if i == 0 else 0, piece, fin=i == len(pieces) - 1)
            if i % 100 == 99:
                last_ping = b"p%d" % i
                stream += c.frame(9, last_ping)
                pings += 1
        sender_done = False
        offset = 0
        for _ in range(400):
            if offset < len(stream):
                try:
                    offset += c.sock.send(bytes(stream[offset:offset + 262144]))
                except BlockingIOError:
                    pass
            host.step(1, 1000)
            c.receive()
            c.parse()
            sender_done = offset == len(stream)
            if sender_done and sum(1 for op, _ in c.messages if op == 10) >= 1:
                break
        for _ in range(20):
            host.step(1, 1000)
            c.receive()
            c.parse()
        events = host.events()["events"]
        pastes = [e for e in events if e["kind"] == KIND["paste"]]
        assert sender_done and len(pastes) == 1 and pastes[0]["count"] == len(body), (len(pastes), offset, len(stream))
        pongs = [p for op, p in c.messages if op == 10]
        assert pongs and pongs[-1] == last_ping, pongs[-3:]
        assert not c.closed and c.close_code is None
        print(f"  {len(pieces)} fragments, {pings} pings, {len(pongs)} pongs (the latest payload each time), paste delivered")
        c.shut()


@check
def fairness_and_budget():
    with Host("size=40x12", "clients=4") as host:
        a, b = connected(host), connected(host)
        host.events()
        late = []
        for i in range(100):
            for _ in range(80):
                a.send_json({"type": "key", "key": 120})
            b.send_json({"type": "move", "x": i % 40, "y": 0})
            # The rule is two steps from arrival: give loopback a moment to deliver
            # it, or a scheduling delay in the test is counted against the host.
            time.sleep(0.005)
            seen = False
            for k in range(2):
                host.step(1, 1000)
                moves = [e for e in host.events()["events"] if e["kind"] == KIND["move"] and e["x"] == i % 40]
                if moves:
                    seen = True
                    break
            if not seen:
                late.append(i)
            a.receive()
            b.receive()
        assert not late, late
        a.shut()
        b.shut()


@check
def queues_and_caps():
    # Torn grid: a client that stops reading for 600 animated steps (0.6 s of host time).
    with Host("size=100x50", "content=2", "clients=4") as host:
        slow = connected(host, rcvbuf=4096)
        quick = connected(host)
        for _ in range(600):
            host.step(1, 1000)
            quick.receive()
        quick.parse()
        counters = host.counters()
        assert counters["max_unstarted_frame_bytes"] <= (1 << 20) + 10, counters
        assert host.step(1, 1000)["clients"] == 2
        before = slow.screen["frames"]
        slow.pump(steps=60)
        host.call("set content 0")
        slow.pump(steps=10)
        quick.pump(steps=5)
        grid = host.call("grid")
        for screen in (slow.screen, quick.screen):
            for index, (raw, columns, fg, bg, lead, alpha) in enumerate(grid["cells"]):
                if lead:
                    x, y = index % 100, index // 100
                    assert screen["cells"][(x, y)][0] == expected_glyph(raw, columns, lead, alpha), (x, y)
                    assert screen["cells"][(x, y)][3] == tuple(bg.to_bytes(3, "big")), (x, y)
        print(f"  a stalled reader caught up after {slow.screen['frames'] - before} frames; "
              f"its unstarted frame bytes peaked at {counters['max_unstarted_frame_bytes']}")
        slow.shut()
        quick.shut()
    # Pong flood: 10,000 pings while not reading.
    with Host("size=40x12") as host:
        c = connected(host, rcvbuf=4096)
        burst = b"".join(c.frame(9, b"x" * 100) for _ in range(10000))
        c.sock.setblocking(False)
        sent = 0
        for _ in range(400):
            try:
                sent += c.sock.send(burst[sent:sent + 65536])
            except BlockingIOError:
                pass
            host.step(1, 1000)
            if sent == len(burst):
                break
        host.step(5, 1000)
        counters = host.counters()
        assert sent == len(burst) and counters["max_control_bytes"] <= 127, counters
        c.shut()
    # Host-wide cap (small caps hook): non-reading clients are dropped, the most backlogged first.
    with Host("size=100x50", "content=2", "clients=8") as host:
        host.call("set host_cap 300000")
        stalled = [connected(host, rcvbuf=2048) for _ in range(4)]
        reader = connected(host)
        dropped = 0
        for _ in range(200):
            report = host.step(1, 1000)
            dropped += report["dropped_clients"]
            reader.receive()
        counters = host.counters()
        assert counters["host_cap_drops"] >= 1 and dropped >= 1, (counters, dropped)
        reader.parse()
        assert not reader.closed and host.step(1, 1000)["clients"] >= 1
        assert counters["host_total"] <= 300000 + 70000
        print(f"  host cap: {counters['host_cap_drops']} drops, total {counters['host_total']} bytes after")
        for c in stalled + [reader]:
            c.shut()
    # Per-client cap (small caps hook).
    with Host("size=100x50", "content=2") as host:
        host.call("set client_cap 150000")   # above one full frame (about 45 KB), below a backlog
        c = connected(host, rcvbuf=2048)
        dropped = sum(host.step(1, 1000)["dropped_clients"] for _ in range(100))
        assert host.counters()["client_cap_drops"] >= 1 and dropped >= 1
        c.shut()
    # One unstarted hello per client under a flood of lead resizes.
    with Host("min=20x6") as host:
        lead = connected(host)
        stalled = connected(host, rcvbuf=2048)
        for i in range(600):
            lead.send_json({"type": "resize", "columns": 40 + i % 200, "rows": 10 + i % 50})
            host.step(1, 1000)
            lead.receive()
        assert host.counters()["max_unstarted_hellos"] <= 1
        lead.shut()
        stalled.shut()
    # Shared buffers: 16 identical stalled readers hold one copy.
    with Host("size=200x60", "clients=16") as host:
        clients = [connected(host, rcvbuf=2048) for _ in range(16)]
        host.call("set content 2")
        host.step(40, 1000)
        counters = host.counters()
        queued, total = counters["max_queued_sum"], counters["host_total_at_max"]
        assert queued > 4 << 20 and total * 8 < queued, counters
        print(f"  16 stalled readers: {queued} bytes queued across them, {total} bytes held by the host")
        for c in clients:
            c.shut()


@check
def hellos_survive_drops():
    """The reviewer's uaf_hello.py: a hello shared by followers stays valid when making room
    for the lead's hello drops one of them (needs a sanitizer to see the fault)."""
    with Host("clients=4") as host:
        a = connected(host)                          # slot 0, the lead
        b = connected(host)                          # slot 1
        a.shut()
        for _ in range(60):
            time.sleep(0.002)
            if host.step(1, 1000)["clients"] == 1:   # b leads now
                break
        c = connected(host)                          # slot 0 again: a follower below the lead
        d = connected(host)                          # slot 2: a follower after the lead
        for k in (b, c, d):
            k.pump(steps=5)
        b.send_json({"type": "resize", "columns": 50, "rows": 20})
        time.sleep(0.05)
        host.call("set host_cap 60")                 # room for one hello, not two
        for _ in range(5):
            assert host.step(1, 1000)["result"] in (0, 3)
            for k in (b, c, d):
                k.receive()
        host.call("set host_cap 0")
        assert host.counters()["host_cap_drops"] >= 1
        for k in (b, c, d):
            k.shut()


@check
def application_callbacks():
    """reserved_key runs for a reserved chord, after_input after each delivered event; failures are drops."""
    with Host("size=40x12", "callbacks") as host:
        c = connected(host)
        host.events()
        c.send_json({"type": "key", "key": 82, "mods": 5})          # Ctrl+Shift+R: not the reserved chord
        c.send_json({"type": "key", "key": 114, "mods": 4})         # Ctrl+R: reserved
        c.send_json({"type": "text", "text": "x"})
        report = settle(host, input=3)
        seen = host.events()
        assert report["input"] == 3 and report["dropped"] == 0, report
        assert seen["reserved_calls"] == 1 and seen["reserved_last"] == 114 and seen["after_calls"] == 3, seen
        host.call("set fail_reserved 1")
        c.send_json({"type": "key", "key": 114, "mods": 4})
        report = settle(host, input=1, dropped=1)
        assert report["dropped"] == 1 and report["clients"] == 1, report
        host.call("set fail_reserved 0")
        host.call("set fail_after 1")
        c.send_json({"type": "key", "key": 97})
        report = settle(host, input=1, dropped=1)
        assert report["dropped"] == 1 and report["clients"] == 1, report
        c.shut()


@check
def deadlines_with_connections():
    """argand_web_host_deadline with a client (its next ping, or now for a waiting message) and a pending connection."""
    with Host("mirror") as host:
        c = connected(host)
        admitted_at = host.now
        host.step(1, 1000)
        due = host.call("deadline")
        # Nothing is published in MIRROR here, so no hello is due: the next thing is the client's ping,
        # 15 s after it was admitted (somewhere in the steps connected() took), not "now".
        assert due["any"] and 1000 < due["at"] - 15 * SECOND <= admitted_at, (due, admitted_at)
        # 70 messages in one write: 64 are read in a step, a complete one waits, the deadline is now.
        c.send(b"".join(c.frame(1, b'{"type":"move","x":1,"y":1}') for _ in range(70)))
        for _ in range(50):
            time.sleep(0.003)
            host.step(1, 1000)
            due = host.call("deadline")
            if due["at"] == due["now"]:
                break
        assert due["any"] and due["at"] == due["now"], due
        pending = Client(host)
        assert accepted(host)
        due = host.call("deadline")
        assert due["any"] and due["at"] <= host.now + 5 * SECOND, due
        pending.shut()
        c.shut()


@check
def page_in_parts_and_its_deadline():
    """A page sent in parts arrives whole; a reader that trickles is cut off 15 s after accept."""
    page = open(os.path.join(ROOT, "src", "web_host_page.html"), "rb").read()
    with Host("mirror") as host:
        host.call("set pending_sndbuf 2048")
        c = Client(host, rcvbuf=1024)
        c.send(request_bytes(host.port, "/"))
        received = b""
        for _ in range(400):
            host.step(1, 1000)
            time.sleep(0.002)
            c.receive()
            if len(c.buffer) > len(received):
                received = c.buffer
            if received.endswith(page):
                break
        assert received.endswith(page), len(received)
        c.shut()
        # A slow link (the test hook lets a pending response send 512 bytes a step): the client
        # reads everything it gets, so it is never blocked, but the page cannot finish in 15 s.
        host.call("set pending_sndbuf 0")
        host.call("set pending_send_limit 512")
        slow = socket.socket()
        slow.connect(("127.0.0.1", host.port))
        slow.sendall(request_bytes(host.port, "/"))
        assert accepted(host)
        slow.setblocking(False)
        got, closed_at, ended = 0, None, False
        for second in range(1, 40):
            host.step(1, SECOND)
            time.sleep(0.005)
            try:
                got += len(slow.recv(65536))
            except BlockingIOError:
                pass
            if host.counters()["pending"] == 0:
                closed_at = second      # The host has let go of it. This end sees that when the bytes arrive.
                break
        slow.settimeout(30)
        try:
            while not ended:
                data = slow.recv(65536)
                got += len(data)
                ended = not data
        except ConnectionResetError:
            ended = True
        except TimeoutError:
            pass
        slow.close()
        host.call("set pending_send_limit 0")
        assert closed_at is not None and closed_at <= 17 and ended and got < len(page), (closed_at, ended, got)
        print(f"  a page sent in parts arrived whole; a trickling reader was cut off after {closed_at} s ({got} bytes)")


@check
def addresses_expire():
    """An unspent address works for 10 minutes of the caller's clock, then is refused."""
    with Host("size=40x12") as host:
        _, early = host.url()
        host.step(1, 599 * SECOND)
        c = connected(host, f"?t={early}")
        c.shut()
        c.pump(lambda: host.step(1, 1000)["clients"] == 0, steps=50)
        _, late = host.url()
        host.step(1, 601 * SECOND)
        assert Client(host).upgrade(f"?t={late}")[0] == 403
        # Renewal: an address made now works, and keeps working until its own ten minutes are up.
        _, renewed = host.url()
        host.step(1, 540 * SECOND)
        c = connected(host, f"?t={renewed}")
        assert c.session is not None
        c.shut()


@check
def blocked_and_gaps():
    with Host("size=100x50", "content=2") as host:
        # A reader that stops: the kernel takes bytes for a while, then none.
        c = connected(host, rcvbuf=2048)
        last_progress = dropped_at = None
        for _ in range(600):
            report = host.step(1, SECOND // 2)
            if report["dropped_clients"]:
                dropped_at = report["now"]
                break
            if report["bytes"]:
                last_progress = report["now"]
        assert dropped_at is not None and host.counters()["blocked_drops"] == 1
        quiet = dropped_at - last_progress
        assert 5 * SECOND <= quiet <= 5 * SECOND + SECOND // 2, quiet
        print(f"  a non-reader was dropped {quiet / SECOND:.1f} s after its last send progress")
        c.shut()
    with Host("size=40x12") as host:
        c = connected(host)
        report = host.step(1, 20 * SECOND)
        assert report["clients"] == 1 and report["dropped_clients"] == 0
        # A ping comes 15 s after the last one; an answer with its payload keeps the client.
        c.pump(lambda: any(op == 9 for op, _ in c.messages), steps=20, dt=SECOND)
        pings = [payload for op, payload in c.messages if op == 9]
        assert pings and len(pings[-1]) == 8
        c.send_frame(10, pings[-1])                  # the answer must carry the ping's payload
        assert c.pump(steps=10, dt=SECOND) is False and host.step(1, 1000)["clients"] == 1
        c.shut()
    with Host("size=40x12") as host:
        c = connected(host)
        c.pump(lambda: any(op == 9 for op, _ in c.messages), steps=20, dt=SECOND)
        dropped = 0
        for _ in range(8):
            dropped += host.step(1, SECOND)["dropped_clients"]
        assert dropped == 1 and host.counters()["pong_drops"] == 1
        c.shut()


@check
def pongs_do_not_keep_a_slot():
    """On a still screen, a client that never reads but sends pongs is pinged and dropped."""
    with Host("size=40x12") as host:
        c = connected(host, rcvbuf=1024)
        c.pump(steps=3)
        dropped_at = None
        for i in range(60):
            c.send_frame(10, b"")                    # an answer to no ping, every second
            report = host.step(1, SECOND)
            if report["dropped_clients"]:
                dropped_at = i + 1
                break
        assert dropped_at is not None and dropped_at <= 22, dropped_at
        assert host.counters()["pong_drops"] == 1
        print(f"  a client sending its own pongs was dropped after {dropped_at} s of step time")
        c.shut()


def kept_waiting(pid=None):
    """Seconds the threads of a process (this thread, with no pid) have been ready to run and kept waiting for a
    processor. None where the system does not tell (it is Linux's /proc that does)."""
    names = glob.glob(f"/proc/{pid}/task/*/schedstat") if pid else ["/proc/thread-self/schedstat"]
    total, read = 0, 0
    for name in names:
        try:
            with open(name) as stat:
                total += int(stat.read().split()[1])
            read += 1
        except (OSError, ValueError, IndexError):
            pass                                        # a thread that ended since the list was made
    return total / 1e9 if read else None


@check
def step_never_blocks():
    with Host("size=400x120", "content=2") as host:
        c = connected(host, rcvbuf=2048)
        started = time.monotonic()
        slowest = longest = 0
        # 60 batches of 10 steps is the design's 600; the default 12 keeps a Debug or sanitizer run short.
        for _ in range(int(os.environ.get("ARGAND_WEB_STEP_BATCHES", "12"))):
            t = time.monotonic()
            before = kept_waiting(host.process.pid), kept_waiting()
            host.step(10, 1000)
            wall = time.monotonic() - t
            after = kept_waiting(host.process.pid), kept_waiting()
            slowest = max(slowest, wall)
            # The limit is on what the ten steps take of the host's own doing: the time it ran (a host that spins
            # on a full connection in place of leaving it) and the time it was blocked (one that waits for the
            # non-reader). The time the host and this test were ready to run but had no processor is not theirs:
            # on a runner shared by seven jobs these ten steps took 12.7 s of wall time with nothing blocked. So
            # that time is taken off. Where the system does not tell, the wall time counts, as it did.
            own = wall if None in before + after else max(wall - (after[0] - before[0]) - (after[1] - before[1]), 0)
            longest = max(longest, own)
        elapsed = time.monotonic() - started
        assert longest < 10, (longest, slowest)
        print(f"  {int(os.environ.get('ARGAND_WEB_STEP_BATCHES', '12')) * 10} steps of a full 400x120 change with a non-reader: "
              f"{elapsed:.2f} s, slowest 10 in {slowest:.3f} s, {longest:.3f} s of it not kept waiting for a processor")
        c.shut()


@check
def lead_passed_and_view_only():
    with Host() as host:
        a, b, c = connected(host), connected(host), connected(host)
        assert a.hellos[0]["flags"] & 1 and not b.hellos[0]["flags"] & 1 and not c.hellos[0]["flags"] & 1
        a.send_json({"type": "resize", "columns": 100, "rows": 30})
        a.pump(lambda: a.hellos[-1]["columns"] == 100, steps=40)
        c.send_json({"type": "resize", "columns": 50, "rows": 20})
        report = host.step(2, 1000)
        assert report["size"] == [100, 30], report
        a.shut()
        b.pump(lambda: len(b.hellos) >= 3 and b.hellos[-1]["flags"] & 1, steps=10)
        assert b.hellos[-1]["flags"] & 1 and not any(h["flags"] & 1 for h in c.hellos)
        frames = b.screen["frames"]
        b.pump(lambda: b.screen["frames"] > frames, steps=50)
        b.shut()
        c.shut()
        report = host.step(3, 1000)
        assert report["clients"] == 0 and report["size"] == [100, 30]
    with Host("view-only", "capture") as host:
        c = connected(host)
        assert c.hellos[0]["flags"] & 2
        host.events()
        for m in ({"type": "key", "key": 97}, {"type": "text", "text": "x"}, {"type": "paste", "text": "y"},
                  {"type": "down", "x": 1, "y": 1, "button": 1}, {"type": "wheel", "x": 1, "y": 1, "dy": 1}):
            c.send_json(m)
        c.send_json({"type": "resize", "columns": 60, "rows": 20})
        time.sleep(0.01)
        report = host.step(3, 1000)
        assert report["input"] == 0 and report["size"] == [60, 20], report
        assert [e for e in host.events()["events"] if e["kind"] not in (KIND["resize"],)] == []
        c.shut()


@check
def letters_with_their_cells():
    BOLD, ITALIC, UNDERLINE, STRIKE = 1, 2, 4, 8
    with Host("size=12x3", "content=4") as host:
        c = connected(host)
        looks = lambda: [c.screen["letters"].get((x, 0)) for x in (0, 1, 2, 4, 5, 6)]
        assert looks() == [BOLD, ITALIC, UNDERLINE | STRIKE, UNDERLINE | STRIKE, 0, 0], c.screen["letters"]
        assert c.screen["cells"][(2, 0)][:2] == ("\u6f22".encode(), 2) and c.screen["cells"][(4, 0)][0] in (b" ", b""), c.screen["cells"]
        # Marks alone change: the four cells are sent again, and nothing else.
        for letters in (BOLD, 15, 0):
            frames = c.screen["frames"]
            host.call(f"set target {letters}")
            c.pump(lambda: c.screen["frames"] > frames, steps=20)
            assert [c.screen["letters"][(x, 1)] for x in range(4)] == [letters] * 4 and c.screen["last_covered"] == 4, c.screen
        host.step(5)
        frames = c.screen["frames"]
        c.pump(steps=3)
        assert c.screen["frames"] == frames, "letters that did not change are not sent again"
        host.call("set target 6")
        c.pump(lambda: c.screen["frames"] > frames, steps=20)
        late = connected(host)
        assert late.screen["letters"] == c.screen["letters"], (late.screen["letters"], c.screen["letters"])
        c.shut()
        late.shut()


@check
def a_wide_letter_cut_at_the_edge_is_a_plain_space():
    """A mirrored frame of more than 50,000 cells is cropped: 500x101 is sent as 495x101, and column 494 is its last."""
    BOLD = 1
    with Host("mirror", "content=5") as host:
        host.call("set target 494")
        assert host.call("publish 500 101")["result"] == 0
        c = connected(host)
        assert (c.screen["columns"], c.screen["rows"]) == (495, 101), (c.screen["columns"], c.screen["rows"])
        assert c.screen["cells"][(492, 0)][:2] == ("\u6f22".encode(), 2) and c.screen["letters"][(492, 0)] == BOLD
        assert c.screen["cells"][(494, 0)][:2] == (b" ", 1), c.screen["cells"][(494, 0)]
        assert c.screen["letters"][(494, 0)] == 0, "a letter that is not shown leaves no bold space"
        c.shut()


@check
def links_beside_the_frame():
    A, B, LAST = "https://example.org/a", "https://example.org/b", "https://example.org/1"
    steady = [(3, 0, 3, A), (6, 0, 3, B), (0, 1, 2, A)]
    with Host("size=40x12", "links", "content=3") as host:
        c = connected(host)
        assert c.links == [steady], c.links
        # A new address on the same letters: the links go out again, and the frame does not.
        frames, sequence = c.screen["frames"], len(c.messages)
        host.call("set target 1")
        c.pump(lambda: len(c.links) > 1, steps=20)
        assert c.links[-1] == steady + [(1, 3, 4, LAST)] and c.screen["frames"] == frames, c.links
        host.call("set target 1")
        host.step(5)
        c.pump(steps=3)
        assert len(c.links) == 2 and len(c.messages) == sequence + 1, "links that did not change are not sent again"
        late = connected(host)
        assert late.links == [c.links[-1]], late.links
        host.call("set content 1")
        c.pump(lambda: len(c.links) > 2, steps=20)
        assert c.links[-1] == [], c.links
        c.shut()
        late.shut()
    # Nothing about links unless asked for, and nothing where the program has none.
    for options in (("content=3",), ("links",)):
        with Host("size=40x12", *options) as host:
            c = connected(host)
            c.pump(steps=5)
            assert not c.links and not any(p[:1] == b"L" for _, p in c.messages), options
            c.shut()
    # One address is longer than allowed, or not all of them fit: what does not is plain text.
    with Host("size=40x12", "links", "content=3", "link-bytes=20") as host:
        c = connected(host)
        assert not c.links, c.links
        c.shut()
    with Host("size=40x12", "links", "content=3", "page-link-bytes=62") as host:
        c = connected(host)
        assert c.links == [steady[:2]], c.links
        host.call("set target 1")
        host.step(5)
        assert c.links == [steady[:2]], c.links
        c.shut()


@check
def copies_go_to_the_browser_that_copied():
    NONE, SENT, TOO_LONG = 0, 1, 4
    with Host("size=40x12", "clipboard", "copy-bytes=200000", "callbacks") as host:
        a, b = connected(host), connected(host)
        assert a.hellos[0]["flags"] & 4 and b.hellos[0]["flags"] & 4
        def ask(client, message, answers):
            client.send_json(message)
            seen, status = len(client.copies), NONE
            for _ in range(200):
                status = host.step()["copied"] or status
                client.receive()
                client.parse()
                if len(client.copies) > seen:
                    break
                time.sleep(0.002)
            assert len(client.copies) == seen + answers, client.copies
            return client.copies[-1] if answers else None, status
        # Nothing is selected: the browser that asked hears so.
        assert ask(a, {"type": "clipboard", "act": "copy"}, 1) == (b"", NONE)
        host.call("set copies 3")
        assert ask(a, {"type": "clipboard", "act": "copy"}, 1) == (b"ccc", SENT)
        assert ask(a, {"type": "clipboard", "act": "cut"}, 1) == (b"xxx", SENT)
        # From its key it is the key first: the program sees Ctrl+C, does not use it, and is then asked to copy.
        host.events()
        assert ask(a, {"type": "clipboard", "act": "copy", "keyed": True}, 1) == (b"ccc", SENT)
        assert [(e["kind"], e["key"], e["mods"]) for e in host.events()["events"]] == [(KIND["key"], 99, 4)]
        # Ctrl+C sent as a key by a browser that has no event for it copies too.
        assert ask(b, {"type": "key", "key": 99, "mods": 4}, 1) == (b"ccc", SENT)
        assert len(a.copies) == 4, "only the browser that copied gets the text"
        host.call("set copies 200000")
        assert ask(a, {"type": "clipboard", "act": "copy"}, 1) == (b"c" * 200000, SENT)
        host.call("set copies 200001")
        assert ask(a, {"type": "clipboard", "act": "copy"}, 1) == (b"", TOO_LONG)
        # A copy that the program makes itself, from its callback after an input or between inputs.
        host.call("set copies 0")
        host.call("set copies_after 1")
        assert ask(b, {"type": "key", "key": 122}, 1) == (b"after", SENT)
        host.call("set copies_after 0")
        before = len(a.copies)
        host.call("set copy_now 1")
        b.pump(lambda: b.copies[-1] == b"now", steps=20)
        assert b.copies[-1] == b"now" and len(a.copies) == before, "the browser last used gets it"
        for wrong in ({"type": "clipboard"}, {"type": "clipboard", "act": "paste"}, {"type": "clipboard", "act": 1}):
            a.send_json(wrong)
            time.sleep(0.01)
            assert host.step(3)["dropped"] == 1, wrong
        a.shut()
        b.shut()
    # Not asked for, and in a page that only shows.
    for options, dropped in ((("callbacks",), 1), (("clipboard", "view-only"), 0)):
        with Host("size=40x12", *options) as host:
            c = connected(host)
            host.call("set copies 3")
            assert not c.hellos[0]["flags"] & 4
            c.send_json({"type": "clipboard", "act": "copy"})
            c.send_json({"type": "key", "key": 99, "mods": 4})
            time.sleep(0.01)
            report = host.step(3)
            c.pump(steps=5)
            assert report["dropped"] == dropped and not c.copies, (options, report, c.copies)
            c.shut()


@check
def keys_come_up_and_a_browser_that_leaves_lets_go():
    W, D, SHIFT_W = 119, 100, 87
    def keys(host):
        return [(e["key"], e["state"], e["place"], e["down"]) for e in host.events()["events"] if e["kind"] == KIND["key"]]
    with Host("size=40x12", "key-release") as host:
        a, b = connected(host), connected(host)
        assert a.hellos[0]["flags"] & 8 and b.hellos[0]["flags"] & 8
        a.send_json({"type": "key", "key": W, "place": W})
        settle(host, input=1)
        a.send_json({"type": "key", "key": W, "place": W, "state": 1})
        a.send_json({"type": "key", "key": D, "place": D})
        settle(host, input=2)
        b.send_json({"type": "key", "key": 0x110000, "place": 0x110000})
        settle(host, input=1)
        assert keys(host) == [(W, 0, W, 1), (W, 1, W, 1), (D, 0, D, 2), (0x110000, 0, 0x110000, 3)]
        a.send_json({"type": "key", "key": W, "place": W, "state": 2})
        settle(host, input=1)
        assert keys(host) == [(W, 2, W, 2)]
        # The window of the first browser loses the keyboard: only its own key is let go, and only once.
        for _ in range(2):
            a.send_json({"type": "focus", "gained": False})
            settle(host)
        assert keys(host) == [(D, 2, D, 1)]
        # A key without a place, and one whose letter changed with Shift, are found again by what is known of them.
        a.send_json({"type": "key", "key": 0xE4})
        a.send_json({"type": "key", "key": W, "place": W})
        settle(host, input=2)
        a.send_json({"type": "key", "key": 0xE4, "state": 2})
        a.send_json({"type": "key", "key": SHIFT_W, "mods": 1, "place": W, "state": 2})
        settle(host, input=2)
        assert [e[3] for e in keys(host)] == [2, 3, 2, 1]
        # A browser that goes away takes its keys with it, and more keys than anybody holds do no harm.
        b.send_json({"type": "key", "key": W, "place": W})
        settle(host, input=1)
        b.shut()
        for _ in range(100):
            time.sleep(0.002)
            if host.step(1, 1000)["clients"] == 1:
                break
        left = keys(host)
        assert left[0] == (W, 0, W, 2) and sorted(e[:3] for e in left[1:]) == [(W, 2, W), (0x110000, 2, 0x110000)], left
        assert left[-1][3] == 0, left
        for k in range(40):
            a.send_json({"type": "key", "key": 0x4E00 + k})
        settle(host, input=40)
        assert max(e[3] for e in keys(host)) == 32
        a.send_json({"type": "focus", "gained": False})
        settle(host)
        assert keys(host)[-1][3] == 0
        for wrong in (7, 0xD800, -1, 1.5, "w", 2 ** 32):
            a.send_json({"type": "key", "key": W, "place": wrong})
        report = settle(host, dropped=6)
        assert report["dropped"] == 6 and report["input"] == 0 and keys(host) == [], report
        a.shut()
    # Not asked for: the page is not told to send releases, and no key counts as down.
    for options in ((), ("key-release", "view-only")):
        with Host("size=40x12", *options) as host:
            c = connected(host)
            assert not c.hellos[0]["flags"] & 8
            c.send_json({"type": "key", "key": W, "place": W})
            settle(host)
            assert keys(host) == ([] if options else [(W, 0, W, 0)])
            c.shut()


@check
def errors_and_reentrancy():
    with Host("size=40x12") as host:
        a, b = connected(host), connected(host)
        host.call("set fail_key 98")
        a.send_json({"type": "key", "key": 98})
        report = settle(host, dropped=1)
        assert report["dropped"] == 1 and report["clients"] == 2 and report["result"] == 0, report
        host.call("set fail_update 1")
        host.call("set content 1")
        report = host.step(1, 1000)
        assert report["result"] == 9 and report["clients"] == 2
        host.call("set fail_update 0")
        report = host.step(2, 1000)
        assert report["result"] == 0
        frames = b.screen["frames"]
        b.pump(lambda: b.screen["frames"] > frames, steps=50)
        for mode, expected in ((1, 6), (2, 6)):
            host.call(f"set reenter {mode}")
            a.send_json({"type": "key", "key": 113})
            assert settle(host, input=1)["result"] == 0
            assert host.events()["reentered"] == expected
        host.call("set reenter 3")
        a.send_json({"type": "key", "key": 113})
        assert settle(host, input=1)["clients"] == 2   # destroy from a callback was ignored
        host.call("set reenter 0")
        assert host.step(1, 1000)["result"] == 0
        a.shut()
        b.shut()


@check
def each_finger_is_a_pointer():
    def pointers(host):
        return [e for e in host.events()["events"] if KIND["down"] <= e["kind"] <= KIND["up"] or e["kind"] == KIND["cancel"]]
    down = {"type": "down", "button": 1, "device": 2}
    with Host("size=40x12", "capture", "fingers") as host:
        a, b = connected(host), connected(host)
        assert a.hellos[0]["flags"] & 16
        host.events()
        a.send_json({**down, "x": 1, "y": 1, "finger": 1, "pressure": 250})
        a.send_json({**down, "x": 9, "y": 1, "finger": 2})
        settle(host, input=2)
        b.send_json({**down, "x": 5, "y": 5, "finger": 1})
        settle(host, input=1)
        one, two, other = pointers(host)
        assert len({one["id"], two["id"], other["id"]}) == 3
        assert (one["device"], one["pressure"], one["pressed"], two["pressure"]) == (2, 250, 1, 0)
        # Each moves by itself, by parts of a cell too, and one that goes up leaves the other down.
        a.send_json({"type": "move", "x": 1, "y": 1, "finger": 1, "device": 2, "dx": 250, "dy": -500})
        a.send_json({"type": "up", "x": 1, "y": 1, "button": 1, "finger": 1, "device": 2})
        a.send_json({"type": "move", "x": 8, "y": 1, "finger": 2, "device": 2, "dx": -1000})
        settle(host, input=3)
        move, up, still = pointers(host)
        assert (move["id"], move["dx"], move["dy"], move["pressed"]) == (one["id"], 250, -500, 1)
        assert (up["id"], up["pressed"]) == (one["id"], 0)
        assert (still["id"], still["dx"], still["pressed"]) == (two["id"], -1000, 1)
        # A finger that is up is nobody: its moves and a second release are dropped, and the next press is a new pointer.
        a.send_json({"type": "move", "x": 2, "y": 1, "finger": 1})
        a.send_json({"type": "up", "x": 2, "y": 1, "button": 1, "finger": 1})
        assert settle(host, dropped=2)["dropped"] == 2 and pointers(host) == []
        a.send_json({**down, "x": 1, "y": 1, "finger": 1})
        settle(host, input=1)
        new = pointers(host)[0]
        assert new["id"] not in (one["id"], two["id"], other["id"])
        # One the browser took away is cancelled alone, once; one nobody knows is no harm.
        for finger in (2, 2, 77):
            a.send_json({"type": "gone", "finger": finger})
        settle(host)
        assert [(e["kind"], e["id"]) for e in pointers(host)] == [(KIND["cancel"], two["id"])]
        # The mouse is there beside them, and the browser that goes away takes all of its own and none of the other's.
        a.send_json({"type": "down", "x": 3, "y": 3, "button": 1, "device": 1})
        settle(host, input=1)
        mouse = pointers(host)[0]
        a.shut()
        for _ in range(100):
            time.sleep(0.002)
            if host.step(1, 1000)["clients"] == 1:
                break
        assert sorted((e["kind"], e["id"]) for e in pointers(host)) == sorted((KIND["cancel"], e["id"]) for e in (new, mouse))
        b.send_json({"type": "up", "x": 5, "y": 5, "button": 1, "finger": 1})
        settle(host, input=1)
        assert [(e["kind"], e["id"]) for e in pointers(host)] == [(KIND["up"], other["id"])]
        # More than anybody has, and what is no finger.
        for finger in range(1, 15):
            b.send_json({**down, "x": 1, "y": 1, "finger": finger})
        report = settle(host, input=10, dropped=4)
        assert (report["input"], report["dropped"]) == (10, 4), report
        b.send_json({"type": "focus", "gained": False})
        settle(host)
        assert sum(e["kind"] == KIND["cancel"] for e in pointers(host)) == 10
        for wrong in ({"finger": -1}, {"finger": 1.5}, {"device": 4}, {"pressure": 1001}, {"dx": 65536001}, {"dy": "a"}):
            b.send_json({**down, "x": 1, "y": 1, **wrong})
        b.send_json({"type": "gone"})
        report = settle(host, dropped=7)
        assert (report["input"], report["dropped"]) == (0, 7) and pointers(host) == [], report
        b.shut()
    # Not asked for: a browser is one pointer, whatever it says of fingers.
    with Host("size=40x12", "capture") as host:
        c = connected(host)
        assert not c.hellos[0]["flags"] & 16
        host.events()
        c.send_json({**down, "x": 1, "y": 1, "finger": 1, "pressure": 500})
        c.send_json({"type": "move", "x": 2, "y": 1, "finger": 2, "dx": 100})
        settle(host, input=2)
        first, second = pointers(host)
        assert first["id"] == second["id"] and (first["device"], first["pressure"], second["dx"]) == (0, 0, 0)
        c.shut()
    with Host("size=40x12", "fingers", "view-only") as host:
        c = connected(host)
        assert not c.hellos[0]["flags"] & 16
        c.shut()


@check
def pointer_cancel_rules():
    with Host("size=40x12", "capture") as host:
        c = connected(host)
        host.events()
        c.send_json({"type": "down", "x": 1, "y": 1, "button": 1})
        settle(host, input=1)
        c.shut()
        for _ in range(100):                          # until the host has seen the end of the stream
            time.sleep(0.002)
            if host.step(1, 1000)["clients"] == 0:
                break
        events = host.events()["events"]
        cancels = [e for e in events if e["kind"] == KIND["cancel"]]
        down = [e for e in events if e["kind"] == KIND["down"]][0]
        assert len(cancels) == 1 and cancels[0]["id"] == down["id"] and cancels[0]["reason"] == 0, events
        c = connected(host)
        c.send_json({"type": "down", "x": 1, "y": 1, "button": 1})
        c.send_json({"type": "focus", "gained": False})
        report = settle(host, input=1)
        events = host.events()["events"]
        cancels = [e for e in events if e["kind"] == KIND["cancel"]]
        assert len(cancels) == 1 and cancels[0]["reason"] == 3 and report["clients"] == 1
        c.send_json({"type": "focus", "gained": True})
        settle(host)
        assert not [e for e in host.events()["events"] if e["kind"] in (KIND["cancel"], KIND["focus_gain"], KIND["focus_loss"])]
        # A cancel from elsewhere (a terminal's focus loss) releases the capture; the next move has no press.
        c.send_json({"type": "down", "x": 1, "y": 1, "button": 1})
        settle(host, input=1)
        host.call("cancel")
        c.send_json({"type": "move", "x": 2, "y": 1})
        settle(host, input=1)
        moves = [e for e in host.events()["events"] if e["kind"] == KIND["move"]]
        assert moves and moves[-1]["pressed"] == 0, moves
        c.shut()
    with Host("size=40x12") as host:
        # Without capture the press is still tracked through move and up.
        c = connected(host)
        host.events()
        for m in ({"type": "down", "x": 1, "y": 1, "button": 4}, {"type": "move", "x": 2, "y": 1},
                  {"type": "up", "x": 2, "y": 1, "button": 4}):
            c.send_json(m)
            settle(host, input=1)
        events = [e for e in host.events()["events"] if e["kind"] in (KIND["down"], KIND["move"], KIND["up"])]
        assert [e["pressed"] for e in events] == [4, 4, 0], events
        # Pointer ids are never reused across reconnects and never 0.
        ids = []
        for _ in range(3):
            d = connected(host)
            d.send_json({"type": "move", "x": 0, "y": 0})
            settle(host, input=1)
            ids += [e["id"] for e in host.events()["events"] if e["kind"] == KIND["move"]]
            d.shut()
            host.step(1, 1000)
        assert len(set(ids)) == 3 and 0 not in ids, ids
        c.shut()


@check
def pre_authentication_bytes():
    with Host("size=40x12") as host:
        c = Client(host)
        key = Client.frame(c, 1, b'{"type":"key","key":97}')
        c.send(request_bytes(host.port, "/ws?t=" + "0" * 32, upgrade=True) + b"garbage" + key)
        report = host.step(3, 1000)
        assert report["input"] == 0 and report["dropped"] == 0
        assert host.events()["events"] == [] or all(e["kind"] == KIND["resize"] for e in host.events()["events"])
        c.shut()
        _, s = host.url()
        c = Client(host)
        c.send(request_bytes(host.port, f"/ws?t={s}", upgrade=True) + key)
        report = settle(host, input=1)
        keys = [e for e in host.events()["events"] if e["kind"] == KIND["key"]]
        assert report["input"] == 1 and len(keys) == 1
        c.shut()


@check
def close_and_signals():
    with Host("size=40x12") as host:
        c = connected(host)
        assert host.call("signals")["sigpipe_default"] == 1
        host.events()
        assert host.call("close")["result"] == 0
        assert await_close(c) == 1001, c.close_code
        assert any(e["kind"] == KIND["focus_loss"] for e in host.events()["events"])   # DRIVE close cancels the host
        assert host.call("signals")["sigpipe_default"] == 1
        c.shut()
    with Host("mirror", "capture") as host:
        report = host.step(1, 1000)
        assert report["clients"] == 0 and report["size"] == [0, 0]   # nothing published, nothing sent
        host.events()
        assert host.call("close")["result"] == 0
        assert not [e for e in host.events()["events"] if e["kind"] in (KIND["focus_loss"], KIND["host_cancel"])]


# ---- MIRROR with a real POSIX host on a pty -------------------------------

class PtyReader:
    """Drain the terminal side continuously, so the POSIX host never blocks on a full pty."""

    def __init__(self, master):
        import threading
        self.master, self.data, self.lock, self.done = master, bytearray(), threading.Lock(), False
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def run(self):
        while not self.done:
            ready, _, _ = select.select([self.master], [], [], 0.05)
            if ready:
                try:
                    chunk = os.read(self.master, 65536)
                except OSError:
                    return
                if not chunk:
                    return
                with self.lock:
                    self.data += chunk

    def take(self, wait=0.2):
        time.sleep(wait)
        with self.lock:
            out = bytes(self.data)
            self.data.clear()
        return out

    def stop(self):
        self.done = True
        self.thread.join(timeout=2)


@check
def mirror_with_a_terminal():
    for order in ("web-first", "posix-first"):
        master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
        # The same terminal on every machine: xterm-256color and no COLORTERM, so the
        # POSIX host takes the indexed-colour path (which needs the palette the probe passes).
        saved = {name: os.environ.get(name) for name in ("TERM", "COLORTERM")}
        os.environ["TERM"] = "xterm-256color"
        os.environ.pop("COLORTERM", None)
        try:
            host = Host(mode="mirror", order=order, stdin=slave, stdout=slave)
        finally:
            for name, value in saved.items():
                if value is None:
                    os.environ.pop(name, None)
                else:
                    os.environ[name] = value
        reader = PtyReader(master)
        try:
            enable = reader.take(0.5)
            assert b"\x1b[?1049h" in enable and b"\x1b[?1004h" not in enable, enable[:120]
            c = connected(host)
            assert (c.hellos[0]["columns"], c.hellos[0]["rows"]) == (80, 24) and not c.hellos[0]["flags"] & 1
            host.events()
            # A browser key reaches the tree and shows on the terminal.
            # (K with Shift is normalised to k plus Shift, as the terminal decoder gives it.)
            c.send_json({"type": "key", "key": 75, "mods": 1})
            settle(host, input=1)
            host.step(3, 20000)
            assert b"k" in reader.take(0.3)
            # A terminal key reaches the tree and shows in the browser.
            os.write(master, b"z")
            c.pump(lambda: c.screen["cells"].get((0, 7), (b"",))[0] == b"z", steps=10, dt=20000)
            assert c.screen["cells"][(0, 7)][0] == b"z"
            # The browser's grid equals the terminal's frame one step later.
            c.pump(steps=2, dt=20000)
            grid = host.call("grid")
            for index, (raw, columns, fg, bg, lead, alpha) in enumerate(grid["cells"]):
                if lead and index // 80 != 8:   # row 8 is the animated counter
                    x, y = index % 80, index // 80
                    assert c.screen["cells"][(x, y)][0] == expected_glyph(raw, columns, lead, alpha), (order, x, y)
            # The web host never ticks: updates track the POSIX host's steps alone.
            before = host.events()["updates"]
            report = host.step(10, 20000)
            after = host.events()["updates"]
            assert report["posix_steps"] == 10 and after - before <= 10, (before, after)
            # A terminal not asked for focus reports that sends a focus loss anyway
            # (ESC [ O): the POSIX host ignores it, so the browser's press and the
            # tree's focus survive and browser keys keep arriving.
            c.send_json({"type": "down", "x": 1, "y": 1, "button": 1})
            settle(host, input=1)
            os.write(master, b"\x1b[O")
            host.step(2, 20000)
            c.send_json({"type": "move", "x": 2, "y": 1})
            c.send_json({"type": "key", "key": 107})
            settle(host, input=2)
            events = host.events()["events"]
            moves = [e for e in events if e["kind"] == KIND["move"] and e["id"]]
            keys = [e for e in events if e["kind"] == KIND["key"] and e["key"] == 107]
            assert not [e for e in events if e["kind"] in (KIND["focus_loss"], KIND["host_cancel"], KIND["cancel"])], \
                "an unsolicited focus report reached the tree"
            assert moves and moves[-1]["pressed"] == 1 and keys and host.step(1, 20000)["clients"] == 1
            c.send_json({"type": "up", "x": 2, "y": 1, "button": 1})
            settle(host, input=1)
            # Web close in MIRROR dispatches no host cancel; the browser is told 1001.
            assert host.call("close")["result"] == 0
            assert await_close(c) == 1001
            assert not [e for e in host.events()["events"] if e["kind"] in (KIND["focus_loss"], KIND["host_cancel"])]
            c.shut()
            print(f"  {order}: keys both ways, equal grids, no extra ticks, an unsolicited focus loss ignored")
        finally:
            host.close()
            reader.stop()
            os.close(slave)
            os.close(master)


# ---- secrets in logs -------------------------------------------------------

def secrets_absent():
    haystacks = LOGS + RESPONSES
    for secret in SECRETS:
        for blob in haystacks:
            assert secret.encode() not in blob, "a secret appeared in a log or response"
    for blob in haystacks:
        assert COOKIE.encode() not in blob
    print(f"  {len(SECRETS)} secrets and tokens absent from {len(LOGS)} captured logs and {len(RESPONSES)} responses")


def main():
    global PROBE
    PROBE = os.path.abspath(sys.argv[1])
    only = sys.argv[2:]
    passed = 0
    chosen = [c for c in CHECKS if not only or c.__name__ in only]
    for function in chosen:
        started = time.monotonic()
        function()
        passed += 1
        print(f"ok {function.__name__} ({time.monotonic() - started:.1f} s)")
    secrets_absent()
    print(f"{passed} of {len(chosen)} web host checks passed")


if __name__ == "__main__":
    main()
