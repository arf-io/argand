#!/usr/bin/env python3
"""--serve and --web-only on the app kit, with the real Gallery and Argand Stage.

    python3 -I serve.py GALLERY STUDIO

Each program runs once with --serve in a pseudoterminal and once with
--web-only and no terminal at all. A browser is played by a raw WebSocket
client. Loopback TCP only: nothing here reaches another host.
"""
import json
import os
import pty
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import fcntl
import termios
import threading
import time

ADDRESS = re.compile(rb"open (http://127\.0\.0\.1:(\d+)/#t=([0-9a-f]{32})) in a browser")


class Drain(threading.Thread):
    def __init__(self, fd):
        super().__init__(daemon=True)
        self.fd, self.data, self.lock, self.done = fd, bytearray(), threading.Lock(), False
        self.start()

    def run(self):
        while not self.done:
            ready, _, _ = select.select([self.fd], [], [], 0.05)
            if not ready:
                continue
            try:
                chunk = os.read(self.fd, 65536)
            except OSError:
                return
            if not chunk:
                return
            with self.lock:
                self.data += chunk

    def close(self):
        # Finish the outstanding select/read before the next PTY can reuse this fd.
        self.done = True
        self.join()
        os.close(self.fd)

    def wait_for(self, pattern, seconds=20):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            with self.lock:
                found = re.search(pattern, bytes(self.data))
                if found:
                    return found, bytes(self.data)
            time.sleep(0.05)
        with self.lock:
            raise AssertionError(f"waited for {pattern!r}; got {bytes(self.data)[-300:]!r}")


def browser(port, secret, seconds=20):
    """Upgrade, then return the socket and the first hello and frame."""
    sock = socket.create_connection(("127.0.0.1", port), timeout=seconds)
    sock.sendall((f"GET /ws?t={secret} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nOrigin: http://127.0.0.1:{port}\r\n"
                  "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                  "Sec-WebSocket-Version: 13\r\n\r\n").encode())
    data = b""
    while b"\r\n\r\n" not in data:
        data += sock.recv(4096)
    head, _, rest = data.partition(b"\r\n\r\n")
    assert head.startswith(b"HTTP/1.1 101"), head
    messages = []
    end = time.monotonic() + seconds
    while time.monotonic() < end and len([m for m in messages if m[:1] == b"F"]) < 1:
        while len(rest) >= 2:
            length, at = rest[1] & 127, 2
            if length == 126:
                length, at = struct.unpack("!H", rest[2:4])[0], 4
            elif length == 127:
                length, at = struct.unpack("!Q", rest[2:10])[0], 10
            if len(rest) < at + length:
                break
            messages.append(rest[at:at + length])
            rest = rest[at + length:]
        if not [m for m in messages if m[:1] == b"F"]:
            rest += sock.recv(1 << 20)
    hello = next(m for m in messages if m[:1] == b"H")
    return sock, struct.unpack("<HH", hello[2:6]), hello[9]


def send_json(sock, obj):
    payload = json.dumps(obj, separators=(",", ":")).encode()
    mask = os.urandom(4)
    sock.sendall(bytes([0x81, 0x80 | len(payload)]) + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))


def serve_in_a_terminal(program):
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
    env = dict(os.environ, TERM="xterm-256color", COLORTERM="truecolor", LC_ALL="en_US.UTF-8")
    process = subprocess.Popen([program, "--serve"], stdin=slave, stdout=slave, stderr=subprocess.PIPE,
                               env=env, start_new_session=True)
    os.close(slave)
    out = Drain(master)
    try:
        found, _ = out.wait_for(rb"Press Enter to start\.")
        assert ADDRESS.search(found.string), found.string[-300:]
        os.write(master, b"\r")
        _, shown = out.wait_for(re.escape(b"\x1b[?1049h"))
        assert shown.index(b"#t=") < shown.index(b"\x1b[?1049h"), "the address comes before the alternate screen"
        assert b"\x1b[?1004h" not in shown, "a mirrored terminal does not report focus"
        address = ADDRESS.search(shown)
        sock, size, flags = browser(int(address.group(2)), address.group(3).decode())
        assert size == (100, 30) and not flags & 1, (size, flags)    # MIRROR shows the terminal's size
        send_json(sock, {"type": "move", "x": 5, "y": 5})
        time.sleep(0.3)
        assert process.poll() is None, "the application is still running"
        sock.close()
        os.killpg(process.pid, signal.SIGTERM)
        process.wait(timeout=10)
        error = process.stderr.read()
        assert process.returncode == 0, (process.returncode, error)
        assert error == b"", error
        print(f"  {os.path.basename(program)} --serve: address before the alternate screen, no focus reports, "
              f"a browser sees {size[0]}x{size[1]}")
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
        out.close()


def web_only(program):
    # stdout is a terminal (a pty) but there is no terminal host: a browser only.
    read, write = pty.openpty()
    process = subprocess.Popen([program, "--web-only"], stdin=subprocess.DEVNULL, stdout=write,
                               stderr=subprocess.PIPE, start_new_session=True)
    os.close(write)
    out = Drain(read)
    try:
        found, _ = out.wait_for(ADDRESS)
        sock, size, flags = browser(int(found.group(2)), found.group(3).decode())
        assert flags & 1 and size == (80, 24), (size, flags)        # the first browser leads and sizes the frame
        send_json(sock, {"type": "resize", "columns": 120, "rows": 36})
        data = b""
        end = time.monotonic() + 10
        while time.monotonic() < end and b"H\x01x\x00$\x00" not in data:
            data += sock.recv(1 << 20)
        assert b"H\x01x\x00$\x00" in data, "a new hello at 120x36"
        # The spent address is replaced on the terminal for the next browser.
        out.wait_for(rb"previous address has been used")
        sock.close()
        os.killpg(process.pid, signal.SIGTERM)
        process.wait(timeout=10)
        assert process.stderr.read() == b""
        print(f"  {os.path.basename(program)} --web-only: frames without a terminal, resized by the browser")
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
        out.close()


RENEWED = re.compile(rb"no browser came; the earlier address expires unused\. Open (http://127\.0\.0\.1:(\d+)/#t=([0-9a-f]{32})) instead \(it works once, within 10 minutes\)")


def renewal(program):
    """With no browser, the kit shows a fresh address before the unused one expires (9 minutes;
    the test build shortens it to 1.5 s), and not while a browser is connected."""
    read, write = pty.openpty()
    process = subprocess.Popen([program, "--web-only"], stdin=subprocess.DEVNULL, stdout=write, stderr=subprocess.PIPE,
                               env=dict(os.environ, ARGAND_KIT_TEST_RENEW_MS="1500"), start_new_session=True)
    os.close(write)
    out = Drain(read)
    try:
        first, _ = out.wait_for(ADDRESS)
        assert b"works once, within 10 minutes" in first.string
        found, _ = out.wait_for(RENEWED, seconds=10)
        assert found.group(3) != first.group(3)
        sock, size, flags = browser(int(found.group(2)), found.group(3).decode())
        out.wait_for(rb"previous address has been used")
        with out.lock:
            renewed_while_connected = len(RENEWED.findall(bytes(out.data)))
        time.sleep(3)                       # twice the interval, with a browser connected
        with out.lock:
            assert len(RENEWED.findall(bytes(out.data))) == renewed_while_connected, "no renewal with a browser"
        sock.close()
        os.killpg(process.pid, signal.SIGTERM)
        process.wait(timeout=10)
        assert process.stderr.read() == b""
        print("  kit renewal: a fresh address after the interval with no browser, none while one is connected")
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
        out.close()


def refusals(program):
    # Without a controlling terminal (a new session) and with stdout a pipe.
    for port, message in (("65616", b"1 to 65535"), ("abc", b"1 to 65535"), ("0", b"1 to 65535"),
                          (None, b"--web-only needs a terminal to show its address")):
        done = subprocess.run([program, "--web-only"] + ([port] if port else []), stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=20, start_new_session=True)
        assert done.returncode == 2 and message in done.stderr and b"#t=" not in done.stdout, (port, done)
    # Port 80 is refused by the library; on a terminal so it gets that far.
    read, write = pty.openpty()
    done = subprocess.run([program, "--web-only", "80"], stdin=subprocess.DEVNULL, stdout=write,
                          stderr=subprocess.PIPE, timeout=20, start_new_session=True)
    os.close(write)
    shown = b""
    while select.select([read], [], [], 0.2)[0]:
        try:
            chunk = os.read(read, 4096)
        except OSError:
            break
        if not chunk:
            break
        shown += chunk
    os.close(read)
    assert done.returncode == 1 and b"80 is refused" in done.stderr and b"#t=" not in shown, done


def main():
    gallery, studio = sys.argv[1], sys.argv[2]
    refusals(gallery)
    for program in (gallery, studio):
        serve_in_a_terminal(program)
        web_only(program)
    checks = 5
    if len(sys.argv) > 3:
        renewal(sys.argv[3])
        checks += 1
    print(f"kit serve: {checks} of {checks} checks passed (refusals, --serve and --web-only for two programs"
          f"{', renewal' if checks > 5 else ''})")


if __name__ == "__main__":
    main()
