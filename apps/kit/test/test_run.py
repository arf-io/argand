#!/usr/bin/env python3
"""The run session's checks on a pseudoterminal: kit-probe with a pty as its terminal.

    test_run.py PROBE

Each case starts the probe with a pty as its terminal, reads everything it
writes to the terminal, waits for it to exit and reads its log. The window
cases are in window.py.
"""
import base64
import fcntl
import os
import pty
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

PROBE = os.path.abspath(sys.argv[1])
failures = []
AVAILABLE = subprocess.run([PROBE, "--available"], capture_output=True, text=True).stdout.split()


def run(args, timeout=30, tty=True, keys=b"", key_after=0.5, key_gap=0, answers=False):
    """Run the probe; return (exit status, terminal bytes, log text). The keys are typed at once, or so many seconds
    apart, from a moment after the program first writes: what is typed before it has the terminal is lost. Of a list each
    is typed whole: an escape that waits for the rest of its key is a key of its own. With answers the terminal says that
    it has come so far, as terminals do; without, it is one that never does."""
    with tempfile.TemporaryDirectory() as tmp:
        log = os.path.join(tmp, "probe.log")
        env = dict(os.environ, TERM="xterm-256color", LC_ALL="C.UTF-8", LANG="C.UTF-8")
        env.pop("DISPLAY", None)
        env.pop("WAYLAND_DISPLAY", None)
        argv = [PROBE, "--log", log, *args]
        if not tty:
            proc = subprocess.run(argv, capture_output=True, env=env, timeout=timeout, cwd=tmp, stdin=subprocess.DEVNULL,
                                  start_new_session=True)
            text = open(log).read() if os.path.exists(log) else ""
            return proc.returncode, proc.stdout + proc.stderr, text
        master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
        proc = subprocess.Popen(argv, stdin=slave, stdout=slave, stderr=slave, env=env, cwd=tmp, start_new_session=True)
        os.close(slave)
        out = bytearray()
        start = time.monotonic()
        sent = told = 0
        opened = None
        while True:
            if out and opened is None:
                opened = time.monotonic()
            since = time.monotonic() - opened - key_after if opened is not None else -1
            due = len(keys) if not key_gap else min(int(since / key_gap) + 1, len(keys))
            if since > 0 and due > sent:
                os.write(master, keys[sent:due] if isinstance(keys, bytes) else b"".join(keys[sent:due]))
                sent = due
            ready, _, _ = select.select([master], [], [], key_gap or 0.05)
            if ready:
                try:
                    chunk = os.read(master, 65536)
                except OSError:
                    chunk = b""
                if chunk:
                    out += chunk
                    if answers:
                        asked = out.count(b"\x1b[5n")
                        os.write(master, b"\x1b[0n" * (asked - told))
                        told = asked
                    continue
            if proc.poll() is not None:
                break
            if time.monotonic() - start > timeout:
                proc.kill()
                proc.wait()
                break
        os.close(master)
        text = open(log).read() if os.path.exists(log) else ""
        return proc.returncode, bytes(out), text


def check(name, condition, detail=""):
    print(("PASS " if condition else "FAIL ") + name + ("" if condition else "  " + detail))
    if not condition:
        failures.append(name)


def summary(text):
    for line in text.splitlines():
        if line.startswith("steps="):
            return dict(item.split("=") for item in line.split())
    return {}


print("harnesses this build can open: " + " ".join(AVAILABLE))

# One tick and one publish per step, the terminal driving, where every picture is sent.
status, out, log = run(["--tui", "--steps", "600", "--behind", "send"], timeout=60)
s = summary(log)
check("terminal: 600 steps, 600 ticks, 600 publishes", status == 0 and s.get("steps") == "600" and s.get("ticks") == "600"
      and s.get("publishes") == "600", repr(s) + " status=%s" % status)
check("terminal run leaves signal dispositions as found", s.get("signals") == "unchanged", repr(s))
check("terminal run attaches and detaches the terminal once", log.count("attach tui") == 1 and log.count("detach tui") == 1, log)
check("the terminal reports focus when nothing mirrors it", b"\x1b[?1004h" in out, repr(out[:200]))

# Pictures that move keep their beat whatever is typed: 180 of them take three seconds, and each key gets there. A busy
# machine takes longer, never less.
status, out, log = run(["--tui", "--steps", "180"], timeout=60, keys=b"a" * 300, key_gap=0.005)
s = summary(log)
check("pictures come no closer together for what is typed", status == 0 and int(s.get("span_us", 0)) >= 2950000, repr(s))
check("every key typed meanwhile arrives", log.count("event text=a") == 300, str(log.count("event text=a")))

# No flag: the terminal, as before.
status, out, log = run(["--steps", "30"])
check("no flag opens the terminal", status == 0 and "attach tui" in log and "attach gui" not in log, log)

# Reserved keys and typed text from the terminal reach the hooks with the terminal as origin.
status, out, log = run(["--tui", "--steps", "100000"], timeout=20, keys=b"axq")
check("typed text reaches the focused component from the terminal", "event key=97" in log and "event text=a" in log
      and "after from=tui" in log, log)
check("reserved keys arrive with origin tui, q quits", "key 120 from=tui" in log and "key 113 from=tui" in log and status == 0, log)

# Clipboard: OSC 52 with the text in base64 reaches the terminal.
status, out, log = run(["--tui", "--steps", "30", "--copy", "attach -t yard:1"])
osc = b"\x1b]52;c;" + base64.b64encode(b"attach -t yard:1") + b"\x07"
check("copy from the terminal writes OSC 52", "copy=0" in log and osc in out, log)

# Open URL: only http and https; a terminal has nowhere to open one.
status, out, log = run(["--tui", "--steps", "30", "--url", "javascript:alert(1)"])
check("javascript: URL refused (INVALID_ARGUMENT=1)", "url-tui=1" in log and "url-headless=1" in log, log)
status, out, log = run(["--tui", "--steps", "30", "--url", "https://example.org/"])
check("https URL from the terminal: unsupported, not opened", "url-tui=0" not in log and "url-tui=" in log, log)

# Lending the terminal: the child gets it, exits 7, the terminal comes back.
status, out, log = run(["--tui", "--steps", "40", "--lend", "printf 'child has the terminal'; exit 7"], timeout=30)
check("lend from tui accepted", "lend from=tui result=0" in log, log)
check("child ran on the terminal", b"child has the terminal" in out, repr(out[-300:]))
check("child's exit status reaches done, terminal reattached", "lend-done" in log and "exit=7" in log and "attached=1" in log, log)
check("terminal detached and attached again around the child", log.count("detach tui") == 2 and log.count("attach tui") == 2, log)
s = summary(log)
check("one tick and publish per step across lending", s.get("steps") == s.get("ticks") == s.get("publishes"), repr(s))
check("signal dispositions as found after lending", s.get("signals") == "unchanged", repr(s))

# A headless origin may not take the terminal.
status, out, log = run(["--tui", "--steps", "30", "--lend", "exit 0", "--lend-from", "headless"])
check("lend from a headless origin refused", "lend from=headless result=" in log and "result=0" not in log, log)

# Headless: one tick and publish per step on the run's own clock, and no terminal touched.
status, out, log = run(["--seconds", "2", "--fps", "30", "--dump", "last.cells"], tty=False)
s = summary(log)
check("headless: ticks and publishes equal steps", status == 0 and s.get("steps") == s.get("ticks") == s.get("publishes")
      and int(s.get("steps", 0)) > 50, repr(s))

# Over a slow connection pictures are left out, for which the terminal is asked how far it is; or every one is sent, unasked.
for how, asks in (([], True), (["--behind", "skip"], True), (["--behind", "send"], False)):
    status, out, log = run(["--tui", "--steps", "30", *how])
    check(" ".join(how or ["without --behind"]) + (": the terminal is asked how far it is" if asks else ": nothing is asked"),
          status == 0 and (b"\x1b[5n" in out) == asks, f"status {status}, {out.count(bytes([27]) + b'[5n')} times")

# Every colour, unless the person says otherwise; and F8 changes it while the program runs.
TRUE, SOME = b"38;2;", b"38;5;"
for how, true, some in ((["--color", "auto"], True, False), ([], True, False), (["--color", "truecolor"], True, False), (["--color", "256"], False, True),
                        (["--color", "indexed"], False, True), (["--color", "16"], False, False), (["--color", "none"], False, False), (["--color", "mono"], False, False)):
    status, out, log = run(["--tui", "--steps", "30", "--behind", "send", *how])
    painted = out.replace(b"\x1b[38;2;1;2;3m\x1bP$qm", b"")      # The question, whether it shows them all.
    check(" ".join(how or ["without --color"]) + ": as many colours as that", status == 0 and (TRUE in painted, SOME in painted) == (true, some), f"status {status} {painted[-200:]}")
status, out, log = run(["--tui", "--steps", "400", "--behind", "send"], keys=[b"\x1b[19~"] * 5, key_after=0.3, key_gap=0.05, timeout=60)
last = [out.rfind(mark) for mark in (TRUE, SOME)]
check("F8 goes from every colour through 256, 16 and none and back", status == 0 and SOME in out and last[0] > last[1] and "unknown" not in log, f"status {status} {last}")

# Refusals, each with a message.
if "gui" in AVAILABLE:
    for flag in ("--serve", "--web-only"):
        status, out, log = run(["--gui", flag], tty=False)
        check("--gui with " + flag + " refused with exit status 2", status == 2 and b"cannot be combined" in out, repr(out))
else:
    status, out, log = run(["--gui"], tty=False)
    check("--gui refused in a build without the window harness", status == 1 and b"--gui is not available" in out
          and b"GTK 4 was not found" in out, repr(out))
    status, out, log = run(["--tui", "--gui"])
    check("--tui --gui refused too, before the terminal is touched", status == 1 and b"--gui is not available" in out
          and b"\x1b[?1049h" not in out, repr(out))
status, out, log = run(["--tui", "--web-only"], tty=False)
check("--tui with --web-only refused with exit status 2", status == 2 and b"--serve shows both" in out, repr(out))
status, out, log = run(["--pictures", "crayon"], tty=False)
check("an unknown --pictures refused with exit status 2", status == 2 and b"--pictures ask, characters, kitty, iterm or sixel" in out, repr(out))
# A terminal that never answers is waited for once, for half a second. After that it has every picture.
status, out, log = run(["--tui", "--steps", "300"], timeout=60)
s = summary(log)
check("a terminal that does not answer has its pictures after half a second", status == 0 and s.get("ticks") == "300"
      and 260 <= int(s.get("publishes", 0)) < 300, repr(s))
status, out, log = run(["--tui", "--steps", "300"], timeout=60, answers=True)
s = summary(log)
check("one that answers has them from the start", status == 0 and int(s.get("publishes", 0)) > 150 and out.count(b"\x1b[5n") > 150, repr(s))

status, out, log = run(["--behind", "wait"], tty=False)
check("an unknown --behind refused with exit status 2", status == 2 and b"--behind skip or send" in out, repr(out))
status, out, log = run(["--color", "sepia"], tty=False)
check("an unknown --color refused with exit status 2", status == 2 and b"--color auto, truecolor, 256, 16 or none" in out, repr(out))

# No terminal and no window: a clear message.
status, out, log = run([], tty=False)
alternatives = b"(or --gui, or --web-only, or --dump PATH)" if "gui" in AVAILABLE else b"(or --web-only, or --dump PATH)"
check("no terminal: message names the alternatives", status == 1 and b"needs a terminal" in out and alternatives in out, repr(out))

print("%d failed" % len(failures) if failures else "all passed")
sys.exit(1 if failures else 0)
