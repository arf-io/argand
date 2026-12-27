#!/usr/bin/env python3
"""Copy in one terminal and paste in another, with the keys and the mouse of a person.

The program is tests/consumer/clipboard_terminal.c on a pseudoterminal. This script is the terminal: it keeps
the clipboard that OSC 52 writes, answers the device attributes question, and pastes as terminals do."""

import base64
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
import tty

COPY = re.compile(rb"\x1b\]52;c;([A-Za-z0-9+/=]*)\x07")
ASK = b"\x1b[c"
SHARES, SAYS_NOTHING = b"\x1b[?62;22;52c", b"\x1b[?62;22c"
CTRL_A, CTRL_C, CTRL_V, CTRL_X = b"\x01", b"\x03", b"\x16", b"\x18"


class Terminal:
    def __init__(self, program, mode="", answer=SHARES):
        self.master, self.slave = pty.openpty()
        fcntl.ioctl(self.slave, termios.TIOCSWINSZ, struct.pack("HHHH", 6, 80, 0, 0))
        self.process = subprocess.Popen([program, mode], stdin=self.slave, stdout=self.slave, stderr=subprocess.PIPE,
                                        start_new_session=True)
        self.answer, self.seen, self.clipboard, self.asked = answer, b"", [], 0
        assert self.process.stderr.readline() == b"READY\n"
        self.read()

    def read(self, quiet=0.15):
        """Take what the program writes until it has been quiet for a while; answer it as a terminal does."""
        while select.select([self.master], [], [], quiet)[0]:
            try:
                self.seen += os.read(self.master, 65536)
            except OSError:
                break
            self.clipboard = [base64.b64decode(text) for text in COPY.findall(self.seen)]
            while self.seen.count(ASK) > self.asked:
                self.asked += 1
                if self.answer:
                    os.write(self.master, self.answer)

    def wait(self, wanted, seconds=30):
        """Read until wanted() is true: a busy machine takes its time."""
        end = time.monotonic() + seconds
        while not wanted() and time.monotonic() < end:
            self.read()
        return wanted()

    def send(self, data):
        os.write(self.master, data)
        self.read()

    def paste(self, data):
        self.send(b"\x1b[200~" + data + b"\x1b[201~")

    def drag(self, begin, end, row=0):
        self.send(b"\x1b[<0;%d;%dM" % (begin + 1, row + 1))
        self.send(b"\x1b[<32;%d;%dM" % (end + 1, row + 1))
        self.send(b"\x1b[<0;%d;%dm" % (end + 1, row + 1))

    def running(self):
        return self.process.poll() is None

    def end(self, late=None):
        """Ctrl+C with nothing selected ends the program; its document comes back, and self.told is what it was
        told about its copies. `late` is what the terminal still answers after that Ctrl+C."""
        if self.running():
            os.write(self.master, b"\x1b[F" + CTRL_C)     # End: whatever was selected no longer is.
            if late:
                time.sleep(0.05)
                os.write(self.master, late)
            self.read()
        text = bytes.fromhex(self.process.stderr.readline().decode())
        self.told = self.process.stderr.readline().decode().split()
        assert self.process.wait(timeout=5) == 0
        tty.setraw(self.slave, termios.TCSANOW)     # now: a flush would throw away what is looked for
        self.left = os.read(self.slave, 4096) if select.select([self.slave], [], [], 0.05)[0] else b""
        os.close(self.slave)
        os.close(self.master)
        assert b"\x1b]52;c;?" not in self.seen, "the program asked for the clipboard's contents"
        return text


def main():
    program = sys.argv[1]

    # Typed, selected with Shift and the keys, copied: the terminal has it, and the program runs on.
    one = Terminal(program)
    one.send("héllo wörld".encode())
    one.send(b"\x1b[1;2H")                       # Shift+Home
    one.send(CTRL_C)
    assert one.wait(lambda: one.clipboard) and one.running() and one.clipboard == ["héllo wörld".encode()], one.clipboard
    assert one.asked == 1
    # Dragged with the mouse, cut with Ctrl+X, and put back with Ctrl+V from the program's own copy.
    one.drag(6, 11)
    one.send(CTRL_X)
    assert one.wait(lambda: one.clipboard[-1] == "wörld".encode()) and one.asked == 1, one.clipboard
    one.send(CTRL_V)
    one.send(CTRL_V)
    # Select all, and the older keys: Ctrl+Insert copies, Shift+Delete cuts.
    one.send(CTRL_A)
    one.send(b"\x1b[2;5~")
    assert one.wait(lambda: one.clipboard[-1] == "héllo wörldwörld".encode()), one.clipboard
    one.send(b"\x1b[3;2~")
    assert one.wait(lambda: len(one.clipboard) == 4), one.clipboard
    clipboard = one.clipboard[-1]
    assert one.end() == b""
    # Told once that it takes copied text, and from then on with each copy.
    assert one.told == ["sent", "taken", "taken", "taken", "taken"], one.told
    assert one.left == b"", one.left

    # The other program, in the other terminal: the terminal pastes what the first one copied.
    two = Terminal(program)
    two.paste(clipboard)
    assert two.end() == clipboard

    # What a paste holds is text: an arrow, Ctrl+C and a clipboard query in it do nothing.
    two = Terminal(program)
    two.paste(b"a\x1b[Db\x03c\x1b]52;c;?\x07d\r\ne")
    assert two.running()
    assert two.end() == b"a[Dbc]52;c;?d\ne"

    # A terminal that does not say it shares: the program is told, and still has the text.
    two = Terminal(program, answer=SAYS_NOTHING)
    two.send(b"kept" + CTRL_A + CTRL_C)
    assert two.wait(lambda: two.clipboard) and two.asked == 1
    two.send(b"\x1b[F" + CTRL_V)
    assert two.end() == b"keptkept" and two.told == ["sent", "unsure"], two.told

    # One that never answers: told after a second.
    two = Terminal(program, answer=None)
    begun = time.monotonic()
    two.send(b"kept" + CTRL_A + CTRL_C)
    time.sleep(1.2)
    assert two.end() == b"kept" and two.told == ["sent", "unsure"], two.told

    # A program that ends before the answer is there takes it along: the shell does not get it.
    two = Terminal(program, answer=None)
    two.send(b"kept" + CTRL_A + CTRL_C)
    assert two.end(late=SHARES) == b"kept" and two.told == ["sent"] and two.left == b"", (two.told, two.left)
    # With no answer at all it does not wait long.
    two = Terminal(program, answer=None)
    two.send(b"kept" + CTRL_A + CTRL_C)
    begun = time.monotonic()
    assert two.end() == b"kept" and two.told == ["sent"] and time.monotonic() - begun < 5

    # A program that asks for nothing: no sequence, no question, and Ctrl+C on a selection ends it as it always did.
    two = Terminal(program, "unasked")
    two.send(b"kept" + CTRL_A + b"\x1b[1;2H" + CTRL_V)
    assert two.running()
    os.write(two.master, CTRL_C)
    two.read()
    assert two.end() == b"kept" and not two.told and not two.clipboard and not two.asked

    # One that asks only for its own: the keys work, and the terminal gets nothing.
    two = Terminal(program, "inside")
    two.send(b"kept" + CTRL_A + CTRL_C + b"\x1b[F" + CTRL_V)
    assert not two.clipboard and not two.asked
    assert two.end() == b"keptkept" and not two.told

    # A private document gives nothing, and Ctrl+C on a selection in it does not end the program.
    two = Terminal(program, "private")
    two.send(b"secret" + CTRL_A + CTRL_C + CTRL_X)
    assert two.running() and not two.clipboard
    assert two.end() == b"secret"

    # What the program copies for itself goes the same way.
    two = Terminal(program, "button")
    two.send(CTRL_V)
    assert two.wait(lambda: two.clipboard) and two.clipboard == [b"from a button"] and two.asked == 1, two.clipboard
    assert two.end() == b"from a button" and two.told == ["sent", "taken"], two.told

    # A program that reserves Ctrl+C to end: it copies what is selected first, and ends with nothing selected.
    two = Terminal(program, "reserved")
    two.send(b"text" + CTRL_A + CTRL_C)
    assert two.wait(lambda: two.clipboard) and two.running() and two.clipboard == [b"text"], two.clipboard
    assert two.end() == b"text"

    # Too long for a terminal: told, not sent, and here to paste. The limit is the program's to set.
    for mode, length in ("", 75000), ("short", 5):
        two = Terminal(program, mode)
        two.paste(b"x" * length)
        two.send(CTRL_A + CTRL_C)
        assert not two.clipboard and not two.asked
        assert len(two.end()) == length and two.told == ["long"], two.told
    two = Terminal(program, "short")
    two.send(b"four" + CTRL_A + CTRL_C)
    assert two.wait(lambda: two.clipboard) and two.clipboard == [b"four"]
    two.end()
    print("clipboard terminal: copied in one, pasted in the other, told what became of it, nothing asked for")


if __name__ == "__main__":
    main()
