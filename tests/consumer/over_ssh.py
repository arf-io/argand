#!/usr/bin/env python3
"""A program at the far end of a real SSH connection: a server of this test's own on the loopback address, with a key and a
home made for it, a client in a pseudoterminal, and between them a line that this test makes as slow as it likes.

What it proves: which colours the program finds, that it learns of a new size while it runs, that keys, the pointer and a
paste reach it, that the terminal is left as it was, however it ends, and that on a slow line pictures are left out and
none is shown late.

    python3 over_ssh.py PROGRAM ["a slow line" ...]
"""

from collections import namedtuple
import fcntl
import getpass
import os
from pathlib import Path
import pty
import queue
import re
import select
import shlex
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import threading
import time

SKIP = 77
STAMP = re.compile(rb"\[n=(\d+) t=(\d+) size=(\d+)x(\d+) color=(\d) did=([^\]]*)\]")
PICTURE = re.compile(rb"\x1b\[\?2026h(.*?)\x1b\[\?2026l", re.S)
QUESTION = b"\x1b[5n"
Seen = namedtuple("Seen", "at late picture columns rows color did")


class Line:
    """A line that carries so many bytes a second towards the client and takes so many seconds each way."""

    def __init__(self, port, rate=0, delay=0.0):
        self.port, self.rate, self.delay = port, rate, delay
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.address = self.listener.getsockname()[1]
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            try:
                near, _ = self.listener.accept()
            except OSError:
                return
            far = socket.socket()
            if self.rate:
                far.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 8192)
                near.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 8192)
            far.connect(("127.0.0.1", self.port))
            for s in (near, far):
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            for source, target, rate in ((near, far, 0), (far, near, self.rate)):
                under_way = queue.Queue(64)
                threading.Thread(target=self.take, args=(source, under_way, rate, self.delay), daemon=True).start()
                threading.Thread(target=self.give, args=(target, under_way), daemon=True).start()

    @staticmethod
    def take(source, under_way, rate, delay):
        free = time.monotonic()
        try:
            while data := source.recv(2048 if rate else 65536):
                if rate:
                    free = max(free, time.monotonic()) + len(data) / rate
                    time.sleep(max(0, free - time.monotonic()))
                under_way.put((time.monotonic() + delay, data))
        except OSError:
            pass
        under_way.put((0, b""))

    @staticmethod
    def give(target, under_way):
        try:
            while (item := under_way.get())[1]:
                time.sleep(max(0, item[0] - time.monotonic()))
                target.sendall(item[1])
        except OSError:
            pass
        try:
            target.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass


class Server:
    def __init__(self, home):
        self.home = home
        sshd = next((p for p in (shutil.which("sshd"), "/usr/sbin/sshd", "/usr/local/sbin/sshd", "/opt/homebrew/sbin/sshd") if p and os.access(p, os.X_OK)), None)
        if not sshd or not shutil.which("ssh") or not shutil.which("ssh-keygen"):
            print("over_ssh: skipped, no SSH server or client here")
            sys.exit(SKIP)
        for name in ("host", "key"):
            subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "test", "-f", home / name], check=True, env=self.env())
        shutil.copy(home / "key.pub", home / "allowed")
        with socket.create_server(("127.0.0.1", 0)) as s:
            self.port = s.getsockname()[1]
        (home / "config").write_text(f"""ListenAddress 127.0.0.1:{self.port}
HostKey {home}/host
PidFile none
AuthorizedKeysFile {home}/allowed
StrictModes no
UsePAM no
PasswordAuthentication no
KbdInteractiveAuthentication no
PermitUserRC no
PrintMotd no
PrintLastLog no
AcceptEnv COLORTERM ARGAND_COLORS LANG LC_*
SetEnv HOME={home}
LogLevel ERROR
""")
        self.process = subprocess.Popen([sshd, "-D", "-e", "-f", home / "config"], env=self.env(), stdin=subprocess.DEVNULL, stderr=(home / "log").open("wb"), start_new_session=True)
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", self.port), 1).close()
                return
            except OSError:
                if self.process.poll() is not None:
                    break
                time.sleep(0.05)
        print(f"over_ssh: skipped, the server does not start here: {(home / 'log').read_text()[-400:]}")
        sys.exit(SKIP)

    def env(self, **more):
        return {"HOME": str(self.home), "PATH": os.environ["PATH"], "TMPDIR": str(self.home), **more}

    def stop(self):
        if self.process.poll() is None:
            self.process.terminate()
            self.process.wait(timeout=5)


def settings(terminal):
    """Its settings, without the kernel's own mark that typed bytes are to be read again: macOS puts it on whenever a program
    goes back from raw to lines, and takes it off at the next read."""
    now = termios.tcgetattr(terminal)
    now[3] &= ~getattr(termios, "PENDIN", 0)
    return now


class Terminal:
    """The near side: a pseudoterminal with the client in it, read as fast as the bytes come."""

    def __init__(self, server, line, command, columns=80, rows=24, send=(), answers=True, **env):
        self.master, self.slave = pty.openpty()
        self.process = None
        self.size(columns, rows)
        self.before = settings(self.slave)
        self.bytes, self.seen, self.answers = bytearray(), [], answers
        home = server.home
        arguments = ["ssh", "-tt", "-F", "/dev/null", "-p", str(line.address), "-i", home / "key", "-o", "IdentitiesOnly=yes", "-o", "IdentityAgent=none",
                     "-o", f"UserKnownHostsFile={home}/known", "-o", "GlobalKnownHostsFile=/dev/null", "-o", "StrictHostKeyChecking=accept-new", "-o", "LogLevel=ERROR",
                     "-o", "EscapeChar=none", *(x for name in send for x in ("-o", f"SendEnv={name}")), f"{getpass.getuser()}@127.0.0.1", command]
        self.process = subprocess.Popen(arguments, stdin=self.slave, stdout=self.slave, stderr=self.slave, env=server.env(**env), start_new_session=True)
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def size(self, columns, rows):
        fcntl.ioctl(self.master, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))
        if self.process:
            self.process.send_signal(signal.SIGWINCH)       # it is no terminal of the client's session: that would close it when the client ends

    def read(self):
        picture = question = 0
        while True:
            ready, _, _ = select.select([self.master], [], [], 0.2)
            if not ready:
                if self.process.poll() is not None:
                    return
                continue
            try:
                self.bytes += os.read(self.master, 65536)
            except OSError:
                return
            now = time.time() * 1000
            # A picture has been seen when the last of it is here, and not when its first row is.
            for match in PICTURE.finditer(self.bytes, picture):
                picture = match.end()
                if said := STAMP.search(match[1]):
                    number, clock, columns, rows, color = map(int, said.groups()[:5])
                    self.seen.append(Seen(now, now - clock, number, columns, rows, color, said[6].decode()))
            while (at := self.bytes.find(QUESTION, question)) >= 0:
                question = at + len(QUESTION)
                if self.answers:
                    os.write(self.master, b"\x1b[0n")

    def wait(self, what, seconds=15):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if self.seen and what(self.seen[-1]):
                return self.seen[-1]
            time.sleep(0.01)
        return None

    def type(self, data):
        os.write(self.master, data)

    def close(self, seconds=15):
        """What the client ended with, all that was shown, and whether the terminal's settings are the old ones."""
        try:
            code = self.process.wait(timeout=seconds)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            code = None
        self.reader.join(timeout=2)
        same = settings(self.slave) == self.before
        os.close(self.slave)
        os.close(self.master)
        return code, bytes(self.bytes), same


failed = []


def check(what, ok, found=""):
    print(f"  {'ok  ' if ok else 'FAIL'} {what}{'' if ok else f'  {found}'}", flush=True)
    if not ok:
        failed.append(what)


UTF8 = {"LC_ALL": "C.UTF-8"}
SEND = ("COLORTERM", "LC_ALL")


def colours(server, line, program):
    for what, env, send, color in (("true colour, where COLORTERM is sent along", {"TERM": "xterm-256color", "COLORTERM": "truecolor"}, SEND, 2),
                                   ("true colour too, where it is not", {"TERM": "xterm-256color", "COLORTERM": "truecolor"}, ("LC_ALL",), 2),
                                   ("256 colours, where the far end is told so", {"TERM": "xterm-256color", "ARGAND_COLORS": "256"}, ("LC_ALL", "ARGAND_COLORS"), 1),
                                   ("no colour in a terminal that has none", {"TERM": "vt100"}, SEND, 0)):
        t = Terminal(server, line, f"exec {program}", send=send, **UTF8, **env)
        seen = t.wait(lambda s: True)
        t.type(b"q")
        code, shown, _ = t.close()
        check(what, seen and seen.color == color and code == 0, f"{seen} {code} {shown[-200:]}")
        coded = {2: b"[38;2;", 1: b"[38;5;"}
        check("  and that is how it is drawn", all((mark in shown) == (color == is_) for is_, mark in coded.items()))
        if color == 2:
            check("  in characters that are not ASCII", "\u2580".encode() in shown)


FULL = {"TERM": "xterm-256color", "COLORTERM": "truecolor", **UTF8}


def by_hand(server, line, program):
    t = Terminal(server, line, f"exec {program} keep-up small", send=SEND, **FULL)
    check("it runs", t.wait(lambda s: (s.columns, s.rows) == (80, 24)), bytes(t.bytes[-300:]))
    t.size(100, 31)
    check("a new size reaches it", t.wait(lambda s: (s.columns, s.rows) == (100, 31)), t.seen[-1:])
    for what, data, did in (("a key", b"a", "key 61"), ("an arrow", b"\x1b[A", None), ("a press of the pointer", b"\x1b[<0;10;5M\x1b[<0;10;5m", "down 9 4"),
                            ("the wheel", b"\x1b[<65;10;5M", "wheel"), ("a paste", b"\x1b[200~hello\x1b[201~", "paste 5")):
        before = t.seen[-1].did
        t.type(data)
        check(f"{what} reaches it", t.wait(lambda s: s.did == did if did else s.did.startswith("key ") and s.did != before), t.seen[-1:])
    t.type(b"q")
    check("and q ends it", t.close()[0] == 0)


LEAVE = """settings() { stty -a | sed 's/-*pendin//'; }
before=$(settings)
old=$(stty -g)
"$@"
echo "code=$?"
[ "$before" = "$(settings)" ] && echo settings=same
stty raw -echo min 0 time 8
typed=$(dd bs=64 count=1 2>/dev/null | od -An -tx1)
stty "$old"
echo "typed=[$typed]"
"""


def leaving(server, line, slow, program):
    (server.home / "leave.sh").write_text(LEAVE)
    for what, way, leaves, code in (("q", line, lambda t: t.type(b"q"), 0), ("q on a slow line", slow, lambda t: t.type(b"q"), 0),
                                    ("a signal", line, lambda t: os.kill(int((server.home / "pid").read_text()), signal.SIGTERM), 143)):
        inner = shlex.quote(f"echo $$ > {server.home}/pid; exec {program} keep-up")
        t = Terminal(server, way, f"/bin/sh {server.home}/leave.sh /bin/sh -c {inner}", send=SEND, **FULL)
        t.wait(lambda s: s.picture > 5)
        leaves(t)
        _, shown, same = t.close(30)
        after = shown[shown.rfind(b"\x1b[?1049l"):]
        check(f"left by {what}: the far terminal has its settings again", f"code={code}".encode() in after and b"settings=same" in after, after[-200:])
        on, off = ({m[1]: m.start() for m in re.finditer(rb"\x1b\[\?(\d+)" + letter, shown)} for letter in (b"h", b"l"))
        on[b"25"], off[b"25"] = off.get(b"25", 0), on.get(b"25", -1)                    # the cursor: hidden is the mode that is off
        check("  every mode that was put on is off", on and all(off.get(mode, -1) > at for mode, at in on.items()), (on, off))
        check("  no answer of the terminal is typed into the shell", b"typed=[]" in after, after[-200:])
        check("  and the near terminal is as it was", same)

    t = Terminal(server, line, f"/bin/sh -c {shlex.quote(f'echo $$ > {server.home}/pid; exec {program} keep-up')}", send=SEND, **FULL)
    t.wait(lambda s: s.picture > 5)
    pid = int((server.home / "pid").read_text())
    t.process.kill()
    t.close()
    end = time.monotonic() + 10
    while time.monotonic() < end and is_there(pid):
        time.sleep(0.05)
    check("a connection that breaks ends the program", not is_there(pid))


def is_there(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    return True


def slow_line(server, line, program):
    rate = line.rate
    t = Terminal(server, line, f"exec {program} keep-up", send=SEND, **FULL)
    t.wait(lambda s: False, 9)
    seen = list(t.seen)
    size = len(t.bytes) / max(1, len(seen))                             # what a picture is, in bytes
    takes = size / rate * 1000
    print(f"    {len(seen)} of {seen[-1].picture if seen else 0} pictures, {size / 1000:.0f} KB each, late by {[int(s.late) for s in seen]} ms")
    check("a slow line shows pictures", len(seen) >= 4, len(seen))
    check("  none is later than three of them take to come", seen and max(s.late for s in seen) < 3 * takes + 300, takes)
    check("  and the last is no later than the first ones", len(seen) > 3 and seen[-1].late < seen[1].late + takes + 300)
    check("  because others were left out", len(seen) > 1 and (seen[-1].picture - seen[0].picture) / (len(seen) - 1) > 5)
    began = time.monotonic()
    t.type(b"q")
    code = t.close(30)[0]
    took = time.monotonic() - began
    check("  q ends it within the time of five pictures", code == 0 and took < 5 * takes / 1000 + 1, took)

    # Changed while it runs: every picture is sent, however late it is seen; and then they are left out again.
    t = Terminal(server, line, f"exec {program} keep-up", send=SEND, **FULL)
    t.wait(lambda s: s.picture > 5)
    t.type(b"s")
    t.wait(lambda s: False, 6)
    sent = list(t.seen)
    check("told to send every picture, it does, and they are late", sent[-1].late > sent[1].late + 1000, [int(s.late) for s in sent])
    t.type(b"s")
    caught_up = t.wait(lambda s: s.late < 3 * takes + 300 and s.at > sent[-1].at + 500, 60)
    check("told to leave them out again, it catches up", caught_up, [int(s.late) for s in t.seen[-5:]])
    t.type(b"q")
    check("  and q ends it", t.close(30)[0] == 0)

    # Turned on for the first time when the terminal is far behind already, and nothing is known of it.
    t = Terminal(server, line, f"exec {program}", send=SEND, **FULL)
    t.wait(lambda s: s.late > 4000, 30)
    t.type(b"s")
    before = t.seen[-1].at if t.seen else 0
    check("turned on for the first time while it is behind, it catches up", t.wait(lambda s: s.at > before + 500 and s.late < 3 * takes + 300 and s.did == "key 73", 90), [int(s.late) for s in t.seen[-5:]])
    t.type(b"q")
    check("  and q ends it", t.close(60)[0] == 0)


def far_line(server, line, program):
    t = Terminal(server, line, f"exec {program} keep-up small", send=SEND, **FULL)
    t.wait(lambda s: False, 2)
    first = len(t.seen)
    t.wait(lambda s: False, 4)
    seen = t.seen[first:]
    print(f"    {len(seen) / 4:.0f} pictures a second, late by {[int(s.late) for s in seen[-4:]]} ms")
    check("a line that is long and not slow shows more than one picture for each way there and back", len(seen) / 4 > 20, len(seen))
    check("  each as late as the way is long", seen and max(s.late for s in seen[-20:]) < 1000 * line.delay + 120)
    t.type(b"q")
    check("  and q ends it", t.close()[0] == 0)


def silent(server, line, program):
    t = Terminal(server, line, f"exec {program} keep-up small", send=SEND, answers=False, **FULL)
    t.wait(lambda s: False, 4)
    seen = list(t.seen)
    late = [b.at - a.at for a, b in zip(seen, seen[1:])]
    check("a terminal that never answers waits once, a second at the most, and is then sent everything", len(seen) > 40 and sum(gap > 500 for gap in late) <= 1 and max(late) < 1500, (len(seen), late[:5]))
    check("  and is asked no more", bytes(t.bytes).count(QUESTION) <= 34, bytes(t.bytes).count(QUESTION))
    t.type(b"q")
    check("  and q ends it", t.close()[0] == 0)


def main():
    program = shlex.quote(os.path.abspath(sys.argv[1]))
    wanted = sys.argv[2:]
    with tempfile.TemporaryDirectory() as folder:
        server = Server(Path(folder))
        try:
            line, slow, far = Line(server.port), Line(server.port, 60000), Line(server.port, 2000000, 0.06)
            for name, run in (("colours", lambda: colours(server, line, program)), ("by hand", lambda: by_hand(server, line, program)),
                              ("leaving", lambda: leaving(server, line, slow, program)), ("a slow line", lambda: slow_line(server, slow, program)),
                              ("a long line", lambda: far_line(server, far, program)), ("a silent terminal", lambda: silent(server, line, program))):
                if not wanted or name in wanted:
                    print(name, flush=True)
                    run()
        finally:
            server.stop()
    print(f"over_ssh: {len(failed)} FAIL" if failed else "over_ssh: all right")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
