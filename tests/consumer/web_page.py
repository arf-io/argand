"""Links and copying in the page the web host serves, in a Chromium without a window.

    python3 -I tests/consumer/web_page.py build/argand_web_host_probe

Not part of ctest, because it needs a browser. It never touches the computer's clipboard: the page's calls to it are
replaced, and what they would have been given is checked."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import web_host as wire


def main():
    wire.PROBE = os.path.abspath(sys.argv[1])
    with wire.Host("links", "clipboard", "content=3", "size=40x12") as host:
        for command in ("set target 1", "set copies 5"):
            host.call(command)
        address, _ = host.url()
        page = subprocess.Popen(["node", Path(__file__).with_suffix(".mjs")], stdin=subprocess.PIPE)
        page.stdin.write(address.encode())
        page.stdin.close()
        end = time.monotonic() + 600
        while page.poll() is None:
            assert time.monotonic() < end, "the page's checks took more than ten minutes"
            host.step(1, 4000)
            time.sleep(0.004)
        assert page.returncode == 0, page.returncode


if __name__ == "__main__":
    main()
