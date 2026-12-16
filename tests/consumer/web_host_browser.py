"""Open web-mirror on a PTY, type q in Chromium, and verify the program exits."""
import os
from pathlib import Path
import pty
import re
import select
import subprocess
import sys
import time



def patience():
    """How much longer than usual a wait may take on this machine now: 1 unless more work is ready to run than
    there are processors (the same rule as tools/gallery/chrome.mjs). It lengthens waits, never a measurement,
    and is 1 where the load cannot be read."""
    try:
        return min(max(os.getloadavg()[0] / (os.cpu_count() or 1), 1), 10)
    except (AttributeError, OSError):
        return 1


reader, writer = pty.openpty()
try:
    with os.fdopen(writer, "wb", buffering=0) as terminal, subprocess.Popen([sys.argv[1], "--web-only"], stdin=subprocess.DEVNULL, stdout=terminal,
                          start_new_session=True) as mirror:
        terminal.close()
        try:
            output = b""
            deadline = time.monotonic() + 30 * patience()
            while not (address := re.search(rb"open (http://127\.0\.0\.1:\d+/#t=[0-9a-f]{32}) in a browser", output)):
                remaining = deadline - time.monotonic()
                if remaining <= 0 or not select.select([reader], [], [], remaining)[0]:
                    raise RuntimeError("web-mirror did not display its address")
                chunk = os.read(reader, 4096)
                if not chunk:
                    raise RuntimeError("web-mirror closed its terminal before startup")
                output += chunk
            # The browser gets three starts of a minute each and the page a minute to draw, on a free machine.
            subprocess.run(["node", Path(__file__).with_suffix(".mjs")], input=address[1], timeout=300 * patience(), check=True)
            if mirror.wait(timeout=10 * patience()) != 0:
                raise RuntimeError("web-mirror failed after receiving q")
        finally:
            if mirror.poll() is None:
                mirror.kill()
finally:
    os.close(reader)
print("web_host_browser passed: Chromium displayed the first frame and q exited web-mirror")
