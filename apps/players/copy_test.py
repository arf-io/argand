#!/usr/bin/env python3
"""Copying, links and a picture in a player, on a terminal of its own.

    copy_test.py argand-play                                  a player that takes a document
    copy_test.py --exhibits argand-play-go                    one that takes the folder of its exhibits
    copy_test.py --exhibits python3 argand_play.py

The document has a linked label and a prompt that holds the focus. All of the prompt is selected and copied: the
terminal gets the text once, and the player goes on. The paste key brings it back. Ctrl+C with nothing selected leaves
with status 0, and no link is left open behind it. The terminal says that it has pixels: it is given those of the
picture, and told to forget them at the end. The test ends with status 1 when something is not so."""
import base64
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
import fcntl
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tests", "consumer"))
import pictures_terminal  # noqa: E402

LINK = "https://example.org/docs"
DOCUMENT = {"steps": [{"op": "image", "id": "seal", "base64": base64.b64encode(pictures_terminal.small_png()).decode()},
                      {"op": "box", "kind": "column", "id": "root"},
                      {"op": "label", "id": "l", "parent": "root", "text": "docs", "foreground": "#ffffff", "link": LINK},
                      {"op": "prompt", "id": "p", "parent": "root", "text": "inner", "focusable": True},
                      {"op": "image-view", "id": "s", "parent": "root", "image": "seal", "preferred": {"columns": 4, "rows": 2}},
                      {"op": "focus", "id": "p"}]}
PATIENCE = float(os.environ.get("ARGAND_TEST_PATIENCE", "1")) * 30


def copied(text):
    return b"\x1b]52;c;" + base64.b64encode(text.encode()) + b"\x07"


def copies(data):
    """How many copies have come whole. A read can end in the middle of one: its beginning alone is not a copy yet."""
    return len(re.findall(rb"\x1b\]52;[^\x07\x1b]*\x07", data))


def play(command):
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 5, 40, 0, 0))
    env = {k: v for k, v in os.environ.items() if k not in ("TMUX", "NO_COLOR", "TERM_PROGRAM")}
    env.update(TERM="xterm-256color", COLORTERM="truecolor", LC_ALL="C.UTF-8")
    process = subprocess.Popen(command, env=env, stdin=slave, stdout=slave, stderr=subprocess.PIPE, start_new_session=True)
    os.close(slave)
    data = bytearray()
    kitty = pictures_terminal.Kitty()

    def fail(why):
        said = process.stderr.read().decode("utf-8", "replace")[-600:] if process.poll() is not None else ""
        sys.exit(f"copy_test: {why}; status {process.poll()}, the last bytes are {bytes(data[-300:])!r}\n{said}")

    def until(ready, why):
        end = time.monotonic() + PATIENCE
        while not ready():
            if time.monotonic() > end or (process.poll() is not None and not select.select([master], [], [], 0)[0]):
                fail(why)
            if select.select([master], [], [], 0.05)[0]:
                try:
                    data.extend(os.read(master, 65536))
                except OSError:             # Linux, when the last program on the terminal has left
                    pass
                answer = kitty.answer(bytes(data))
                if answer:
                    os.write(master, answer)

    try:
        until(lambda: re.search(rb"\x1b\]8;id=[0-9a-f]+;" + re.escape(LINK.encode()) + rb"\x1b\\(\x1b\[[0-9;]*m)*docs", data),
              "the terminal is not told where the link leads")
        until(lambda: pictures_terminal.HOLDER.encode() in data, "the picture never got its pixels")
        os.write(master, b"\x01\x03")                                 # Ctrl+A, Ctrl+C
        until(lambda: copies(data) > 0, "Ctrl+C with a selection copied nothing")
        os.write(master, b"\x16\x16")                                 # over the selection, and once more behind it
        os.write(master, b"\x01\x18")                                 # Ctrl+A, Ctrl+X
        until(lambda: copies(data) > 1, "Ctrl+X copied nothing")
        if data.count(copied("inner")) != 1 or data.count(copied("innerinner")) != 1 or data.count(b"\x1b]52;") != 2:
            fail("the terminal was not given \"inner\" once and \"innerinner\" once")
        os.write(master, b"\x03")
        until(lambda: process.poll() is not None, "Ctrl+C with nothing selected did not leave")
        while select.select([master], [], [], 0.2)[0]:
            try:
                more = os.read(master, 65536)
            except OSError:
                break
            if not more:
                break
            data.extend(more)
        if process.returncode:
            fail("it did not leave well")
        if not data.rpartition(b"\x1b]8;")[2].startswith(b";"):
            fail("a link is left open")
        wrong = kitty.verdict(bytes(data))
        if wrong:
            fail(wrong)
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
        process.wait()
        process.stderr.close()
        os.close(master)


def main():
    arguments = sys.argv[1:]
    exhibits = arguments[:1] == ["--exhibits"]
    command = arguments[1:] if exhibits else arguments
    if not command:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory(prefix="argand-copy-") as folder:
        os.mkdir(os.path.join(folder, "desk"))
        path = os.path.join(folder, "desk", "scene.json")
        with open(path, "w", encoding="utf-8") as out:
            json.dump(DOCUMENT, out)
        play(command + (["desk", "--exhibits", folder] if exhibits else [path]))
    print("copied once, cut once, pasted twice, left with nothing selected, and the link was told and closed, and the picture had its pixels")


if __name__ == "__main__":
    main()
