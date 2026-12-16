# Examples for hosts

Two scene documents for testing a host. Both use only the stock vocabulary
(`argand_scene_register_stock`), so any host that registers it can load them.
Commands are written from the root of a checkout with `build-scene/`
built as in [LLMs.md](https://github.com/arf-io/argand/blob/main/LLMs.md).

| Document | What it tests |
|---|---|
| [screen.json](screen.json) | a reserved status screen that fills any size: a title, a rule, wrapped text, a growing gap, a progress bar with eighth-cell steps, and a spinner that changes every 120 ms. Use it to check that a host follows resizes, presents only changed cells, and restores the terminal (`q` is the quit key its footer names; the host must implement it). |
| [drawing-card.json](drawing-card.json) | the glyphs a drawing host most often gets wrong: a box-drawing frame whose corners must meet, braille digits, an eighths progress bar, an accented letter and a two-column CJK glyph. Use it to check a page, window or picture renderer. |

Render them headless and look:

```sh
build-scene/scene_json skills/argand-hosts/examples/screen.json --time 0 --dump screen.cells
build-scene/scene_json skills/argand-hosts/examples/screen.json --size 120x36 --time 360 --dump screen-120.cells
build-scene/scene_json skills/argand-hosts/examples/drawing-card.json --dump-style lead --time 0 --dump card.cells
python3 tools/render/cells2png.py screen.cells screen.png
python3 tools/render/cells2png.py card.cells card.png --scale 2
```

At one size, dumps of `screen.json` at `--time 0` and `--time 360`
differ: the spinner moved. A host that shows no change over time is not
advancing its clock.

To check a host of your own, give it a headless mode that writes the
`scene_json` dump format for a document at a time and size (`YOUR_HOST`
below stands for that program), and compare:

```sh
build-scene/scene_json skills/argand-hosts/examples/drawing-card.json --size 80x24 --time 0 --dump ref.cells
YOUR_HOST skills/argand-hosts/examples/drawing-card.json --size 80x24 --time 0 --dump mine.cells
cmp ref.cells mine.cells && echo identical
```

To see what a 16-colour terminal would make of `screen.json`, add a
reduction inside its footer row and render again (see
[fallbacks.md](../references/fallbacks.md)):

```json
{"op": "color-reduction", "id": "sixteen", "parent": "foot", "reduction": "ansi16"}
```

## Two small hosts in C

Both build against an installed SDK and were compiled with
`-Wall -Wextra -Wpedantic -Werror`.

| Program | What it is |
|---|---|
| [terminal-host/](terminal-host/host.c) | a scene document on the POSIX terminal host: raw mode, the alternate screen, resize, key and pointer input passed to the scene, and the terminal restored on `q`, Ctrl+C and a termination signal. It has a headless mode whose dump equals `scene_json`'s byte for byte. |
| [draw-cells/](draw-cells/draw_cells.c) | the drawing half of a window host with no window: a frame read cell by cell through the public frame API and written as an SVG, with braille, block elements and box drawing drawn as shapes so neighbouring cells meet. |

```sh
cmake -S skills/argand-hosts/examples/terminal-host -B build-host -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-host
build-host/terminal_host skills/argand-hosts/examples/screen.json                      # in a terminal; q quits
build-host/terminal_host skills/argand-hosts/examples/screen.json --dump host.cells --time 360 --size 80x24
build-scene/scene_json skills/argand-hosts/examples/screen.json --size 80x24 --time 360 --dump ref.cells
cmp host.cells ref.cells && echo identical

cmake -S skills/argand-hosts/examples/draw-cells -B build-draw -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-draw
build-draw/draw_cells skills/argand-hosts/examples/drawing-card.json card.svg card.cells --size 80x24 --time 0
```

Open `card.svg` in a browser and look at the frame's corners and the
wide glyph. `apps/players/c/argand_app.h` is the fuller model of a C
terminal host: it runs a document's `steps` with a feed.
