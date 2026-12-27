# The Python player

The Gallery, with Python at the controls. `argand_play.py` plays one exhibit of
`apps/exhibits` with the SDK's Python binding. It loads the exhibit's `scene.json`, runs its `feed.py` and shows the
result in a terminal, or writes a frame as cells so it can be compared with the
reference player ([apps/players/c](../c/main.c)) cell for cell.

## Prerequisites

- Python 3.10 or newer with `venv` and `pip`, a C compiler and CMake (they build the wheel).
- The Argand C SDK installed with its POSIX host, from the repository root:

  ```sh
  cmake -S . -B build && cmake --build build
  cmake --install build --prefix "$PWD/install"
  ```

- Nothing from PyPI but `cffi`, the wheel's one dependency, which `pip` installs.
  The build itself needs `setuptools` and `wheel`, which `pip wheel` fetches for it.

## Build the wheel and a virtual environment

Run from the repository root. `VENV` is wherever you want the environment (keep it
out of the checkout).

```sh
VENV=$HOME/.venvs/argand-play
export ARGAND_SDK_PREFIX=$PWD/install
export ARGAND_PYTHON_COMPONENTS=posix_host,graph,spatial,simulation
python3 -m venv "$VENV"
"$VENV/bin/python" -m pip wheel ./bindings/python --no-deps --wheel-dir "$VENV/wheels"
"$VENV/bin/python" -m pip install "$VENV"/wheels/argand-*.whl
```

`posix_host` is the terminal host; `graph`, `spatial` and `simulation` are the scene
vocabularies the exhibits use (the Gallery registers the same ones).

## Run

From the repository root (`--exhibits` defaults to `apps/exhibits` relative to the
current directory):

```sh
"$VENV/bin/python" apps/players/python/argand_play.py --list
"$VENV/bin/python" apps/players/python/argand_play.py signal          # in a terminal
python3 apps/players/copy_test.py --exhibits "$VENV/bin/python" apps/players/python/argand_play.py    # copying and links
```

In the terminal: keys, text, paste, the pointer (with hover) and the wheel go to the
exhibit, the window follows the terminal's size, Ctrl+C copies what is selected, and
Ctrl+Q quits, as Ctrl+C does with nothing selected. The
terminal is restored on every way out, including exceptions, SIGINT and SIGTERM.
`ARGAND_KIT_PROFILE=1` prints the achieved frame rate on exit; `ARGAND_KIT_TRACE=1` prints refused
commands.

Headless, giving any of `--dump`, `--seconds`:

```sh
"$VENV/bin/python" apps/players/python/argand_play.py signal --size 120x36 --fps 60 --seconds 2 --dump out.cells
```

Frame k is fed, advanced and rendered at exactly `k * 1000000 / fps` microseconds
(k = 0, 1, ... while that time is within `--seconds`), and the last frame is written
one line per cell: `x y scalar foreground background lead`. Compare it with the
reference player's (`cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH=$PWD/install && cmake --build build-apps`):

```sh
build-apps/gallery/argand-play signal --size 120x36 --fps 60 --seconds 2 --dump ref.cells
cmp out.cells ref.cells
```

Options: `--exhibits DIR`, `--size CxR`, `--fps N`, `--seconds S`, `--dump PATH`,
`--reduced` (reduced motion), `--list`.

## Add a feed to an exhibit

One file, `apps/exhibits/<id>/feed.py`. An exhibit without one still plays, with its
document alone, and says so on stderr. The module defines

```python
def open(scene): ...            # optional: before the document loads; return the state
def feed(scene, now_us, state): ...   # every frame, with the scene's own time
def close(state): ...           # optional
```

`scene` is an `argand.scene.Scene`: send commands with `scene.command(text)` and
register callbacks and ops with `scene.register_callback` / `scene.register_op` in
`open`. Throttle in the feed (see [signal/feed.py](../../exhibits/signal/feed.py)),
use `argand.numeric` instead of `math` for results that must match in every language,
and `from kit import argand_kit_noise, argand_kit_hash, argand_kit_smooth, argand_kit_clamp` for the kit's helpers
([kit.py](kit.py), exact ports of `apps/kit/kit_color.c`). Build the JSON text the way the
C feed builds it, `%.3f` and all, so the commands are byte for byte the same.
