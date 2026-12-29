# Argand

Argand turns a terminal into a place for interfaces, charts, 3D models,
weather and shaders, and it draws all of them in characters. It is a C library
with bindings for Rust, Go, Python and TypeScript, and the program you write
with it runs in a terminal, over SSH, in a window and in a web page.

| Where | What puts it there |
|---|---|
| A terminal on Linux or macOS | [`posix_host`](docs/CONTRACTS.md#posix-terminal-host) |
| A terminal over SSH: `ssh -t host yourprogram` | The same host. Only text travels, so whoever looks at it [has nothing to install](docs/OVER-SSH.md) |
| A web page | [`web_host`](docs/areas/web-host.md) serves a running program, and [WebAssembly](site/README.md) runs it in the page |
| A window with GTK 4 | [`gtk_host`](docs/areas/gtk-host.md) |
| A Windows console, from C | [`windows_host`](docs/WINDOWS-HOST.md) |

It's fun, seriously. You can fold a window away like origami, let it snow
behind a progress bar, or give an input line a nebula that drifts behind the
words. It's seriously fun, too: Argand lays out emoji, double-width and
right-to-left text, moves everything on a clock that your program controls, and
sends the terminal only the cells that changed.

A whole bar chart looks like this:

```json
{"steps": [
  {"op": "plot", "id": "bars", "kind": "bars", "autoY": true,
   "sampling": "half-block", "sampleColors": true, "data": [
     {"y": 3, "color": "#ff8b3d"},
     {"y": 7, "color": "#ff5c9e"},
     {"y": 5, "color": "#c465f5"}]}
]}
```

Save it as `bars.json`, [build Argand](#build-it), and look at it with
`build-apps/gallery/argand-play bars.json`. Then change `bars` to `donut`, or
`half-block` to `braille`, and look again. Ctrl+Q leaves it, as it does every
program here.

Version 0.6.0 uses native ABI 3, and there are bindings for Go, Rust,
TypeScript and Python.

Until 1.0 a minor release may still change the C interface, and
[the change notes](docs/ABI-3-CHANGES.md) say how. From 1.0 it holds through
the 1.x releases: a minor release adds functions, and adds members only at the
end of a record, where zero keeps what the record did before. A program written
for 1.0 will build against every later 1.x ([C ABI](docs/ABI.md),
[compatibility](docs/COMPATIBILITY.md)).

[Try it in your browser](https://argand.dev/) · [Quickstart](docs/QUICKSTART.md) · [Install and compatibility](docs/COMPATIBILITY.md) · [Language bindings](docs/BINDINGS.md)

## See it running

You can play with all of this before you install anything.
**[argand.dev](https://argand.dev/)** runs the same C programs that you build
here, compiled to WebAssembly. Its front page is a terminal program
([apps/front](apps/front)) that flies over a desert at night while you scroll,
and every part of it is drawn in characters, the sun included. Press V there
and the whole page is drawn again in another set of them.

[Every component](https://argand.dev/docs/components/) has a page where it
runs, with its looks, its settings and the code that draws it in JSON, C, Rust,
Go, Python and TypeScript, so you can change a thing and watch what happens
before you decide to use it.

The [Gallery](https://argand.dev/gallery/) is a hall with fifteen finished
programs in it ([apps/gallery](apps/gallery)). Walk along it with the arrow
keys and press Enter to step into one.

<!-- live: gallery -->

Each program in the hall is an exhibit: a JSON document for the screen, and a
little code that gives it its data ([apps/exhibits](apps/exhibits/README.md)).
All of them are there to be taken apart. In the hall the digits 1 to 9 redraw
every one in one of the SDK's page palettes, and 0 gives each its own colours
again.

| Exhibit | What it is |
|---|---|
| Signal Desk | A control desk for a network that does not exist. Sixty times a second its program sends five short commands in one batch, and a wave, six bars, a latency and a load all move with them. |
| Fashionably Late | Twelve 3D models that arrive one after another, eleven of them with an excuse. Turn them with the arrow keys, see them solid, in wire or in points, and press N for the next. With `ARGAND_OBJ=your.obj` your own model comes first. |
| Departures | A station board on your own clock, for towns that you will not find on a map. Each departure flips into place letter by letter. |
| Starwrite | A journal under a night sky. What you write is kept in one plain text file a day, which any editor can open. |
| Prompt Materials | Sixteen looks for an input line, from a field of stars to a nebula. Choose one and type in it. The settings behind it are beside it, with the one scene command that asks for it. |
| Oblique Sky | Stars that stream at a slant over a coloured haze. Nine settings change it while it runs: heading, slant, speed, streak, density, twinkle, haze depth, hue turn and camera roam. |
| Page Palettes | One small screen in nine sets of colours, with the job that each colour does. |
| Palettes | Forty-eight palettes, each as swatches, a ramp, a field of plasma and a chart. |
| Night Radio | Eight tunes that a small sequencer writes while it plays them. You see the notes and there is no sound, so it will not wake anybody. Each tune has a background of its own and a way for its title to arrive. |
| Writing Room | Write a draft, then set it in type. The text arrives by one of ten transitions. |
| Tidewatch | Your computer's processors, memory, load, network and disk, read twice a second. The arrow keys and the wheel go back through past readings. A web page cannot read your computer, so there the readings are made up, and it says so. |
| Logbook | A log that you can search while it grows. In a browser it reads the console. |
| The Night Collection | An after-hours register of 100,000 accessions, from borrowed lenses to shelved compasses. Sort it, or press End to meet the last one. |
| Wish You Were Here | Three postcards from the harbour: a photograph, a film and a stamp. In a terminal that shows pixels they are pixels, and everywhere else they are characters. Space turns the card. |
| Dictation | Three letters in Markdown arrive a few characters at a time, and are laid out while they are still coming: lists, tables, code in color. |

The data of Signal Desk can come from C, Rust, Go, Python or TypeScript.
[apps/players](apps/players) plays it from the first four, and the frames they
write are the same byte for byte. The other exhibits play in the C player.

The [Argand Stage](https://argand.dev/stage/) is for making a screen by
hand ([apps/studio](apps/studio)).

<!-- live: studio -->

You place parts, set their values, move them on a timeline, and export the
screen with a program that plays it in C, Rust, Go, Python or TypeScript. It
also opens a program in any of those languages that sends scene commands, by
reading it, not running it: `argand-stage --import FILE`
([Importing a program](docs/SCENE.md#importing-a-program)).

[site/](site/README.md) builds the web pages.

All of this runs in a terminal as well. The programs are `argand-gallery`, `argand-stage` and
`argand-front`:

```sh
./build-argand-now                                # builds the SDK and all three
./build-apps/gallery/argand-gallery
./build-apps/gallery/argand-gallery --gui         # in a window, with GTK 4
./build-apps/gallery/argand-gallery --tui --gui   # in both at once
```

## Examples to run

The [Catalogue and Workshop](gallery/README.md) are two web pages, one HTML
file each, with the whole SDK inside them as WebAssembly. The Catalogue plays
every component and effect with its settings beside it, and in the Workshop you
put them together and export a program. `node tools/gallery/build.mjs` writes
both pages to `dist/`, and they work without a server.

### You decide how it looks

No component insists on a look. Its glyphs, palettes, colour formulas and
presets are values that you pass in, as options, skins, paint hooks and
callbacks, and the stock looks are made in the same way. A picture from your
own palette with your own glyphs is as close at hand as any of ours. These
examples each build a whole look with nothing but the public API, and they make
good places to start stealing from.

<!-- live: look model/turning-knot, look background/palette-field, look weather/starburst, look window-opening/portal -->

| Example | What it draws |
|---|---|
| [widget-sheet](examples/widget-sheet/README.md) | 19 kinds of widget, each dressed by its options and a paint hook |
| [mixed-materials](examples/mixed-materials/README.md) | A 160 × 52 screen of donuts in three samplings, a progress bar, a braille line and text over a wave background |
| [stage-sheet](examples/stage-sheet/README.md) | 14 stage node kinds, status areas, the SDK's stage backgrounds and 16- or 256-colour reductions |
| [scenic-art](examples/scenic-art/README.md) | Five landscapes from world-space art, drawn into the depth canvas or the SDK's own 3D raster |
| [model-view](examples/model-view/README.md) | Any OBJ model, as faces, lines, both or points |
| [text-transitions](examples/text-transitions/main.c) | The SDK's 52 stock text transitions, every parameter on the command line |
| [window-catalog](examples/window-catalog/main.c) | The SDK's 43 stock window transitions in three scenes, its 15 window backgrounds, title-bar chrome and a modal layer |
| [weather-catalog](examples/weather-catalog/main.c) | The SDK's 28 stock weathers, 4 surface fields and electrical arcs |
| [camera-sky](examples/camera-sky/README.md) | Camera rigs, flight plans, and skies composed from the SDK's 7 sky fields, 2 starfields and 15 window backgrounds |
| [prompt-catalog](examples/prompt-catalog/main.c) | Prompt presentations, caret styles, typing effects, status areas, vim-style editing and the SDK's 16 stock prompt materials |
| [surface-flow-float](examples/surface-flow-float/README.md) | Waves, flowing water, foam, deposits and things that float |
| [graph-3d](examples/graph-3d/README.md) | A work graph laid out and drawn in 3D with cards, an inspector and stars |
| [asset-lab](examples/asset-lab/main.c) | TheDraw and TrueType lettering, cell art, palettes and the SDK's 24 stock materials |
| [scene-json](examples/scene-json/main.c) | 22 of the example screens and 38 widget states as JSON documents |

Then there is the question of which characters a picture is drawn with, and it
is a single setting. Whole cells give you the chunky look of an old computer,
half blocks give you nearly square pixels, braille gives you eight dots in a
cell, and `shapes` compares the picture with the forms that a font can draw and
takes the closest. The setting is `ArgandGlyphStyle` (`<argand/base.h>`), the
same values wherever a picture becomes cells (canvases, backdrops, skies, stage
grids, window backgrounds and shading), and the same names in a scene:
`cell`, `half-block`, `half-columns`, `quadrant`, `sextant`, `octant`, `wedge`,
`braille`, `finest`, `shapes`, `shapes-sextants`, `shades`, `glow`, `samples`,
`dither`, `hybrid` and `as-drawn`. Open the page of this donut and try them:

<!-- live: look donut-chart -->

Where to set it:

- [`<argand/skin.h>`](include/argand/skin.h) holds the glyphs a
  component draws with: bar ramps, rule patterns, border sets, cursor and
  scrollbar glyphs, and the marks beside buttons, items and choices.
- `argand_tree_set_paint_hook` changes, adds to or replaces what any part paints,
  yours or ours: every glyph and every fill, including the text of labels,
  buttons and editors.
- `argand_tree_set_post_process` rewrites the finished frame.
- `argand_cell_sample_with` and [`<argand/mix.h>`](include/argand/mix.h)
  choose how subcell colours are averaged and mixed.
- [`<argand/scene.h>`](docs/SCENE.md) builds and changes all of it from
  JSON commands, with values, expressions, triggers and schedules.

The [reference by area](docs/areas/README.md) has a page for each part of the
library, with its headers, options, example and tests.

The [scene-gallery example](examples/scene-gallery/README.md) runs Flight
Deck, Tidal Console, Signal Desk and an agent workspace with streamed text
and file diffs.

## Build it

You need a C99 compiler, CMake 3.20 or newer, and make or Ninja. The library
itself needs only the C and math libraries.

```sh
./build-argand-now
```

It first says which of those tools it found. For one that is missing it names
the download, its size and its SHA-256, and asks. The file comes from the
tool's own makers, is checked before it is unpacked, and stays in
`build/tools`. The list is
[tools/build-argand-now/needs.txt](tools/build-argand-now/needs.txt).

Then it compares this source with the latest release on GitHub, by the
SHA-256 of every file. If they differ it says so, and can show you the files
and their lines, side by side or one above the other. `./build-argand-now
--diff` does only that, and `--no-check` leaves it out. The check finds a
source that was changed or damaged on its way to you. It cannot protect you
from a copy whose `build-argand-now` was changed too.

This sets up, builds and installs the SDK, builds the Gallery and Argand Stage
with it, and shows all of that on a screen drawn with the SDK it is building.
Run it again after a change: it does only what is left. `--test` builds and
runs the tests too, `--plain` writes lines, and `--help` lists the rest. The
screen is a small program to read: [tools/build-argand-now](tools/build-argand-now).

To build the library by itself:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/argand_disk
```

The last line runs [examples/disk.c](examples/disk.c), a small program that
does something useful. It tells you how full the disk is:

```text
disk  █████▋                                        14.6 of 16.8 GB left
```

Here is all of it. The screen is four commands in JSON: a row, and in it a
label, a bar that takes the room that is left, and another label. The bar grows
in eighths of a character, so it can show a difference that a row of `#` signs
would round away.

```c
/* How full is the disk? Prints one line and leaves: argand_disk [DIRECTORY] */
#define _XOPEN_SOURCE 700
#include <argand/abi.h>
#include <argand/present.h>
#include <argand/scene.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>

static ArgandResult print(void *file, ArgandByteView text)
{
    return fwrite(text.data, 1, text.count, file) == text.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

int main(int count, char **words)
{
    struct statvfs disk;
    if (statvfs(count > 1 ? words[1] : ".", &disk)) { perror("argand_disk"); return 1; }
    if (!disk.f_blocks) { fputs("argand_disk: that is not on a disk\n", stderr); return 1; }
    const double size = (double)disk.f_blocks * (double)disk.f_frsize, left = (double)disk.f_bavail * (double)disk.f_frsize;

    /* The screen: a bar that takes the room the two labels leave. */
    char screen[640];
    snprintf(screen, sizeof screen,
        "[{\"op\": \"box\", \"id\": \"line\", \"kind\": \"row\", \"gap\": 2, \"items\": [{}, {\"growColumns\": true}, {}]},"
        " {\"op\": \"label\", \"id\": \"name\", \"parent\": \"line\", \"text\": \"disk\", \"foreground\": \"#ffffff\"},"
        " {\"op\": \"progress\", \"id\": \"bar\", \"parent\": \"line\", \"value\": %.0f, \"maximum\": 1000,"
        "  \"ramp\": {\"kind\": \"eighths-right\"}, \"filled\": {\"foreground\": \"#ffffff\"}},"
        " {\"op\": \"label\", \"id\": \"left\", \"parent\": \"line\", \"foreground\": \"#ffffff\","
        "  \"text\": \"%.1f of %.1f GB left\"}]",
        1000.0 * (1.0 - left / size), left / 1e9, size / 1e9);

    ArgandScene *scene = NULL;
    const ArgandFrame *frame;
    ArgandAnsiPresenter out = {.capabilities = {.utf8 = true, .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}},
                               .matte = {0, 0, 0, 255}, .write = print, .write_context = stdout};
    ArgandResult result = argand_scene_create(NULL, NULL, &scene);
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_stock(scene);
    if (result == ARGAND_RESULT_OK) result = argand_scene_command(scene, (ArgandByteView){screen, strlen(screen)});
    if (result == ARGAND_RESULT_OK) result = argand_scene_render(scene, (ArgandCellSize){72, 1}, &frame);
    if (result == ARGAND_RESULT_OK) result = argand_ansi_present(&out, frame, NULL, 0);
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "argand_disk: %s\n", argand_result_name((int32_t)result));
    argand_scene_destroy(scene);
    return result != ARGAND_RESULT_OK;
}
```

`./build/argand_motion --animate` shows movement: two labels on paths of
their own and a progress bar, for six seconds. Ctrl+C stops it and puts your
terminal back. Give it a number of milliseconds instead, and it prints the one
picture for that moment. Every animation in Argand can do that, because your
program hands over the time: you can stop it, step through it and test it.

## One program in five languages

Use the language you enjoy. The Signal meter is a component of its own, a row
of twelve cells under a label, which `+` and `-` raise and lower and `q` ends.
It is written once in each language, and given the same keys all five print the
same frames, byte for byte. The TypeScript and Python tests check theirs
against the C program's.

`./build-argand-now` has put the SDK into the folder `install`, and each line
below starts from there, in the folder of the README. Python makes a virtual
environment for itself, and Rust and Python fetch what they build with. On
Debian and Ubuntu, Rust also needs the package `libclang-dev` and Python needs
`python3-dev`.

| Language | Program | Run it |
|---|---|---|
| C | [examples/signal-c](examples/signal-c/signal.c) | `cmake -S examples/signal-c -B build-signal -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-signal && build-signal/argand_signal` |
| Rust | [bindings/rust/examples/signal.rs](bindings/rust/examples/signal.rs) | `ARGAND_SDK_PREFIX="$PWD/install" cargo run --manifest-path bindings/rust/Cargo.toml --example signal` |
| Go | [bindings/go/examples/signal](bindings/go/examples/signal/main.go) | `(cd bindings/go && eval "$(go run ./cmd/argand-config -prefix ../../install)" && go run -tags "$ARGAND_GO_TAGS" ./examples/signal)` |
| Python | [bindings/python/examples/signal_meter.py](bindings/python/examples/signal_meter.py) | `python3 -m venv build-python && ARGAND_SDK_PREFIX="$PWD/install" build-python/bin/pip install ./bindings/python && build-python/bin/python bindings/python/examples/signal_meter.py` |
| TypeScript | [bindings/typescript/examples/signal.mjs](bindings/typescript/examples/signal.mjs) | `node bindings/typescript/examples/signal.mjs` |

This is the Python one, all of it. A component says how big it wants to be,
paints itself, and answers keys; the tree does the rest.

```python
"""A keyboard-controlled signal meter built using the installed wheel."""

import sys

from argand import Component, Input, Tree
from argand.raw import lib


WIDTH = 12
INK = (100, 230, 190, 255)
BACKGROUND = (24, 32, 46, 255)


class SignalMeter(Component):
    def __init__(self):
        self.level = 4

    def measure(self, context, limits):
        return WIDTH, 1

    def paint(self, context, assigned):
        for column in range(min(WIDTH, assigned[0])):
            glyph = "#" if column < self.level else "."
            context.glyph((column, 0), glyph, 1, INK, BACKGROUND)

    def event(self, event):
        key = event.key
        if key is None or key[2] != lib.ARGAND_KEY_PRESS:
            return
        if key[0] == ord("+"):
            self.level = min(WIDTH, self.level + 1)
        elif key[0] == ord("-"):
            self.level = max(0, self.level - 1)
        else:
            return
        event.consume()
        event.invalidate()


def render(tree):
    tree.publish(WIDTH, 2)
    frame = tree.frame
    width, height = frame.size
    for row in range(height):
        column = 0
        line = []
        while column < width:
            cell = frame.cell((column, row))
            line.append(cell.glyph if cell.columns else " ")
            column += max(1, cell.columns)
        print("".join(line), flush=True)


def main():
    with Tree() as tree:
        root = tree.mount_box(kind=lib.ARGAND_BOX_LAYOUT_COLUMN)
        tree.mount_label("Signal level", parent=root, foreground=INK, background=BACKGROUND)
        meter = tree.mount(SignalMeter(), parent=root, focusable=True, hit_testable=False)
        now = 0
        tree.tick(now)
        render(tree)
        tree.set_focus(meter)
        for line in sys.stdin:
            key = line[:1]
            if key == "q":
                break
            if key in ("+", "-"):
                now += 50_000
                tree.tick(now)
                tree.dispatch(now, Input.key(key))
                render(tree)


if __name__ == "__main__":
    main()
```

## What is in it

Quite a lot, so this is a list to wander through. Each entry names the header
to include, then its contract, which says exactly how it behaves, and a program
in this repository that uses it. The [components' pages](https://argand.dev/docs/components/)
show most of it running.

### Time and movement

- `<argand/animation.h>` and `<argand/motion.h>`: tweens, keyframes,
  springs and paths. You pass in the time and choose what to move. A spring
  can be given a new goal half way and keeps its position and speed, or it
  can settle at once. With reduced motion it goes straight to its goal.
  [Springs](docs/CONTRACTS.md#springs-and-retargeting) ·
  [Example](tests/consumer/spring.c)
- `<argand/timeline.h>`: several tracks one after the other or side by
  side, sampled at any moment, with pauses, skips, limits on speed, stepped
  clocks, and random tracks and delays that come out the same every time.
  [Timelines](docs/CONTRACTS.md#timelines-and-track-modifiers) ·
  [Example](tests/consumer/timeline.c)

### Text

- `<argand/text_layout.h>`: measures and wraps text without a screen, and
  tells you where each character ends up and which bytes it came from. It
  knows double-width characters, tabs and right-to-left text. For cells you
  write yourself, there is `<argand/frame.h>`.
  [Layout and caret](docs/CONTRACTS.md#terminal-text-layout-and-caret-mapping)
- `<argand/text.h>`: checks UTF-8 and steps through it one visible
  character at a time, so that an emoji made of several code points, or a
  letter with its accent, stays in one piece.
- `<argand/text_effect.h>` and `<argand/text_transition.h>`: text that
  arrives, moves, changes and leaves, letter by letter, with 52 transitions
  to choose from by name.
  [Animated text](docs/CONTRACTS.md#animated-text-effects) ·
  [Recipes](docs/TEXT-RECIPES.md)
- `<argand/editor.h>`: the text behind an editor: selection, moving by
  character, replacing, undo, history, key maps and registers that
  editors can share. Typing and pasting work without any key map.
  [Editor](docs/CONTRACTS.md#editor-buffer-and-grapheme-selection) ·
  [Undo and history](docs/CONTRACTS.md#editor-undo-and-submitted-history) ·
  [Key maps and registers](docs/CONTRACTS.md#opt-in-editor-key-maps-and-registers) ·
  [Example](tests/consumer/editor.c)
- `<argand/tdf.h>` and `<argand/outline_font.h>`: big lettering, from
  TheDraw `.tdf` fonts (colour, block and outline) and from TrueType and CFF
  fonts. [Assets](docs/areas/assets.md)

TheDraw fonts are read by the layout
[tdfiglet](https://github.com/arf-io/tdfiglet) documents in its
`docs/TDF-CLASSIC.md`. tdfiglet is by the author of this SDK, and prints
text in these fonts from the command line; `-L` lists the fonts in a file.
Its repository has 1198 font files with 3711 fonts in them, in
[`fonts/`](https://github.com/arf-io/tdfiglet/tree/master/fonts) and
[`unused-fonts/`](https://github.com/arf-io/tdfiglet/tree/master/unused-fonts),
and `argand_tdf_decode` reads them all.

### Parts for a screen

- `<argand/widgets.h>` and `<argand/controls.h>`: labels, panels, rules,
  buttons, items, choices and indicators. What somebody does with them
  comes back to you as typed changes, read with `argand_control_event_decode`.
  An editor can sit in a panel as an input field, or be read-only as a page
  to scroll. [Controls](docs/CONTRACTS.md#basic-controls-and-typed-intents) ·
  [Example](tests/consumer/controls.c)
- `<argand/layout.h>` and `<argand/viewport.h>`: rows, columns, stacks,
  and views that scroll. [Example](tests/consumer/composition.c)
- `<argand/reading.h>`: what the screen says, as a list with roles, names and
  states, for a screen reader, a test or a search.
  [What the screen says](docs/areas/reading.md) ·
  [Example](tests/consumer/reading.c)
- `<argand/plot.h>`: bars, pies, donuts, scatter plots, lines, separate
  edges and large digits.
  [Plots](docs/CONTRACTS.md#plot-and-numeric-components) ·
  [Example](tests/consumer/plot.c)
- `<argand/graph.h>`, in `Argand::graph`: your nodes and edges laid out
  in layers, in rings or by force. Nodes can be pinned and selected.
  [Graphs](docs/CONTRACTS.md#graph-layout-and-mounted-graph-view) ·
  [Example](tests/consumer/graph_workflow.c)
- `<argand/window.h>`: windows that float, dock and move, holding
  components or content of your own. `<argand/window_transition.h>` has 43
  ways for one to open and close, and `<argand/window_background.h>` has 15
  moving backgrounds, a palette and glass.
  [Windows](docs/CONTRACTS.md#window-workspace-and-panel-content-providers)
- `<argand/notification.h>`: messages that go away by themselves, and
  status cards that stay.
  [Notifications](docs/CONTRACTS.md#notifications-and-persistent-status-cards)
- `<argand/prompt_material.h>`: 16 looks for a prompt by name, from a line
  under twinkling stars to a playground of menu, bars and a moving graph.
  Each can be any size, with its own cursor, around a line you can type in.
  [Prompt materials](docs/CONTRACTS.md#stock-prompt-materials-and-the-prompt-surface) ·
  [Example](tests/consumer/prompt_look.c)

- `<argand/markdown.h>` and `<argand/code.h>`: headings, lists, tables and
  code in color out of plain text, laid out while it is still arriving. Cut
  it anywhere; it is never seen half dressed. Ten languages, and yours is a
  few lists of words.
  [Code and Markdown](docs/areas/markdown.md) ·
  [Example](tests/consumer/markdown.c)

### Drawing and colour

- `<argand/text_paint.h>`, `<argand/content.h>` and
  `<argand/present.h>`: draw styled text on a clipped surface, bring your
  own cells and pictures, and send a frame to a terminal or a file.
- `<argand/picture.h>` and `<argand/picture_view.h>`: PNG, JPEG and GIF files
  on your screen, and a GIF plays. A terminal that speaks kitty's protocol,
  iTerm2's or sixels gets the real pixels, and any other gets characters.
  [Pictures](docs/areas/pictures.md) ·
  [Example](tests/consumer/picture_view.c)
- `<argand/gradient_fill.h>`: gradients behind your text, on its letters, or
  drawn inside the cells, where a terminal of 16 or 256 colours gets a mix of
  those it has.
  [Gradients](docs/areas/gradients.md) ·
  [Example](tests/consumer/gradient_view.c)
- `<argand/glass.h>` and `<argand/cell_blend.h>`: panes of glass over your
  screen, tinted, frosted or bending what is behind them, and cells laid over
  cells so that both shapes are seen.
  [Glass](docs/areas/gradients.md#glass) ·
  [Example](tests/consumer/glass_panel.c)
- `<argand/panel_transform.h>`: move, scale and turn a drawn panel, through
  clips and moving masks.
  [Panels](docs/CONTRACTS.md#panel-projection-and-transitions) ·
  [Recipes](docs/PANEL-RECIPES.md)
- `<argand/pattern_material.h>`: 24 materials by name for any part of a
  screen: colours that move in OKLCH, OKLab, HSL, HSV, RGB or CMYK, and 12
  patterns (plasma, aurora, moire, chevrons, rings and more), each with a
  palette of its own.
  [Materials](docs/CONTRACTS.md#stock-materials-and-the-pattern-material) ·
  [Example](tests/consumer/pattern_material.c)
- `<argand/widget_look.h>`: four looks for any widget: a hue that travels
  along a rule, a hue for each segment of a digit, bars that brighten as they
  grow, and a fill that breathes. Each can also be named in a scene.
  [Widget looks](docs/CONTRACTS.md#widget-looks) ·
  [Example](tests/consumer/widget_look.c)
- `<argand/color_reduction.h>`: shows a screen as a terminal with 16 or 256
  colours would, or in a palette of your own.
  [Colour reductions](docs/CONTRACTS.md#colour-reductions) ·
  [Example](tests/consumer/color_reduction.c)

### Skies, weather and backgrounds

This is where the snow globe lives. All of it is asked for by name, and it runs
behind your own screen or in a panel of it. Weather, skies and stage backgrounds
are in `Argand::spatial`.

- `<argand/particle.h>` and `<argand/particle_effect.h>`: particles with
  trails, and ready bursts, nova, glitter, rain, snow, embers, leaves, sparks,
  fireworks and branching lightning. The same seed and time give the same
  picture. [Particles](docs/CONTRACTS.md#seeded-particle-emission-motion-and-trails) ·
  [Effects](docs/CONTRACTS.md#visual-particle-recipes-and-branches) ·
  [Example](tests/consumer/particles.c),
  [another](tests/consumer/particle_effects.c)
- `<argand/field.h>`: ripples and waves, as numbers to move things by or as
  colour behind a screen.
  [Fields](docs/CONTRACTS.md#optical-fields-ripple-trains-and-analytic-waves) ·
  [Example](tests/consumer/fields.c)
- `<argand/deposit.h>`: what falls can pile up in cells and be thrown up
  again. The example is a survey screen with fields, particles, an editor, a
  graph and a plot. [Deposits](docs/CONTRACTS.md#deposits-tiles-and-re-emission) ·
  [Example](tests/consumer/visual_terminal.c)
- `<argand/weather.h>`: 28 kinds of weather by name, from embers, sparks and
  rain to snow that settles on a floor, with 4 moving surfaces and electrical
  arcs. [Weather](docs/CONTRACTS.md#stock-weathers-surface-fields-and-electrical-arcs) ·
  [Example](tests/consumer/weather.c)
- `<argand/sky.h>`: 7 skies by name, from a flat background to plasma, light
  through water, contours and haze, under twinkling stars or stars that streak
  past a moving camera. [Skies](docs/CONTRACTS.md#stock-skies) ·
  [Example](tests/consumer/sky.c)
- `<argand/stage_background.h>`: 12 backgrounds by name, one for each kind
  of pattern, with ripples, stars and novas, in half blocks, whole cells or
  braille. [Stage backgrounds](docs/CONTRACTS.md#stage-backgrounds) ·
  [Example](tests/consumer/stage_background.c)
- `<argand/stage_look.h>`: the moving text colours that go with them, and
  digits four cells by five.
  [Stage inks](docs/CONTRACTS.md#stage-inks-and-the-stage-digit-face)

### Sending only what changed

- `<argand/damage.h>`: every publish of a tree has a generation and its
  damage: up to eight rectangles (`ARGAND_DAMAGE_RECTS`) that hold every cell
  that changed, or the reason the whole frame was painted, such as a resize,
  a layout change or a post-process. The terminal differ
  (`argand_ansi_diff_present`) and the POSIX, GTK and web hosts read it and
  keep the rows it leaves alone, and a frame sink (`ArgandFrameSink`) is given
  it with each frame. A quiet screen sends nothing.
  [Example](tests/consumer/damage.c) ·
  [What changed in the interface since the first release](docs/ABI-3-CHANGES.md)

### Packs, and the colour picker

- [Component packs](docs/PACKS.md): finished pieces placed by name, such as a
  gauge, a prompt or a title that writes itself, each with its movement, its
  colours from a page palette, and what it does when somebody uses it. A pack
  is one JSON file, so it works in C, in the four bindings and in Argand Stage.
- `<argand/color_picker.h>`: one colour, chosen in any of seven colour spaces,
  on a field of two channels or a wheel, with a track for each channel, the
  colour typed as `#rrggbb` or in words, the colours that go with it, and
  palettes to take one from. It is a component
  (`argand_color_picker_view_mount`), an object for a program that paints its
  own pages, and a pack of ten entries (`packs/color_picker.json`) for a
  picker that should look or behave another way.

### Limits you choose

Every limit the library keeps is an option with a default, and a record of
zeroes gives the defaults. `ArgandSceneOptions` sets how many values,
triggers, schedules, elements and resources a scene holds, how deep and long
its JSON may be, and how long an id or an event path is (256 bytes when it
says nothing). `ArgandStoreOptions` sets the longest path in a value store
(1024 bytes when it says nothing).

### Keeping a screen up to date

- `<argand/scene.h>`: a whole screen from JSON commands, as in the program
  above. [Scenes](docs/SCENE.md)
- `<argand/binding.h>`: ties the properties of a component to values and to
  things worked out from them. Either every change is made or none is.
  [Bindings to values](docs/CONTRACTS.md#typed-properties-and-explicit-bindings) ·
  [Example](tests/consumer/binding.c)
- `<argand/style.h>`: style sheets. Rules choose parts by state, role, what
  they are inside, or the text in them.
  [Style sheets](docs/CONTRACTS.md#stylesheets-states-and-text-regions) ·
  [Example](tests/consumer/style.c)
- `<argand/event_rules.h>`: says which events a component answers, when, and
  what it tells your program.
  [Event rules](docs/CONTRACTS.md#event-rules-and-typed-intents) ·
  [Example](tests/consumer/event_rules.c)
- `<argand/property.h>`, `<argand/schedule.h>` and `<argand/state.h>`:
  set several properties at once, do it later, and save a screen's state and
  bring it back.
  [Scheduling](docs/CONTRACTS.md#scheduled-batches-and-scoped-subscriptions) ·
  [Snapshots](docs/CONTRACTS.md#versioned-property-snapshots) ·
  [Example](tests/consumer/state_update.c)

## Use it in your own project

```sh
cmake --install build --prefix "$PWD/install"
```

In your project's `CMakeLists.txt`:

```cmake
find_package(Argand 0.6 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE Argand::argand)
```

and configure it with `-DCMAKE_PREFIX_PATH=/absolute/path/to/install`. The
installed package has the headers, a static library, its CMake files, and the
licences of the SDK and of the Unicode data. It builds from this
checkout alone.

Two more parts are separate. For 3D (cameras, meshes, projection, picking, contact), ask for `spatial`:

```cmake
find_package(Argand 0.6 CONFIG REQUIRED COMPONENTS spatial)
target_link_libraries(my_app PRIVATE Argand::spatial)
```

[Spatial contract](docs/CONTRACTS.md#spatial-transforms-paths-and-cameras)
· [A mesh](tests/consumer/spatial_mesh.c)
· [Movement and contact](tests/consumer/spatial_surface.c)
· [Model Bench, in a terminal](examples/model-bench/README.md)

For waves, flowing water, spray, foam and heat, include
`<argand/simulation.h>`, ask for `simulation` and link
`Argand::simulation`. It needs `spatial`.
[Simulation contract](docs/CONTRACTS.md#water-waves-channel-flow-and-spray)
· [Flow](tests/consumer/surface_flow.c)
· [Transport](tests/consumer/surface_transport.c)

To build the SDK without them, configure it with
`-DARGAND_BUILD_SPATIAL=OFF` or `-DARGAND_BUILD_SIMULATION=OFF`.

These check a build: that a fresh C and a fresh C++ project can use the
installed package, that the movement example leaves a terminal as it found
it, and (with tmux) that what reaches a real terminal is what was drawn.

```sh
python3 tools/check_install.py build
python3 tools/check_terminal.py
python3 tools/check_presentation.py build
```

And this runs the tests with the address and undefined-behaviour sanitizers:

```sh
cmake -S . -B build-sanitize -DARGAND_SANITIZE=ON
cmake --build build-sanitize
ctest --test-dir build-sanitize --output-on-failure
```

## Components of your own

Sooner or later you will want something that is not in the library, and that is
where it becomes yours. A component is a few callbacks: how big it wants to be,
how to draw it, what to do with a key or a click, and when it next needs to
change. The ones in the library are made the same way, with
`<argand/component.h>`, so yours can do all that they can. Start with the
[custom component tutorial](docs/CUSTOM-COMPONENT.md); the rules are in the
[component contract](docs/CONTRACTS.md#component-tree-and-publication), and
[an animated one](tests/consumer/component.c) is in the tests.

## Where a program can run

You write the program once. What shows it is a host, and you can give it more
than one at the same time.

- **A terminal.** Link `Argand::posix_host` and include
  `<argand/posix_host.h>`. Open the host with what the terminal can do and
  the time, call `argand_posix_host_step` in your loop, and close it at the end.
  It looks after keys, the mouse, resizing and drawing.
  `argand_posix_terminal_probe` finds out what the terminal can do; when output
  goes to a file instead, `ArgandAnsiPresenter` writes plain text.
  [POSIX host contract](docs/CONTRACTS.md#posix-terminal-host) ·
  [Example of both](tests/consumer/terminal_profile.c)
  Over SSH it is the same host: [Over SSH](docs/OVER-SSH.md)
- **The Windows console.** [Windows host](docs/WINDOWS-HOST.md)
- **A browser.** Link `Argand::web_host` and include
  `<argand/web_host.h>`. It listens on 127.0.0.1 only, prints nothing, and
  lets in a browser that opens the address `argand_web_host_url` gives you. It can
  be the only place the program shows, or a second one beside a terminal.
  [Web host contract](docs/CONTRACTS.md#web-host) ·
  [Web host page](docs/areas/web-host.md)
- **A window.** Link `Argand::gtk_host`, which is built where GTK 4 is
  found, and include `<argand/gtk_host.h>`. Call `argand_gtk_host_step` in your
  loop. It can also sit beside a terminal or a browser.
  [GTK host contract](docs/CONTRACTS.md#gtk-host) ·
  [GTK host page](docs/areas/gtk-host.md)
- **A corner of an egui program.** `argand_egui::Panel::new(tree, ..)`, and
  `panel.show(ui)` wherever it should be. Keys, mouse, wheel, clipboard and Tab
  come along. [Argand in egui](docs/areas/egui.md)
- **A view in a Mac or iOS program.** `ArgandPanel(scene)` in SwiftUI,
  `ArgandView(source: scene)` in AppKit and UIKit. The Swift package compiles
  the library for you. [Argand in Swift](docs/areas/swift.md)
- **All of them from one program.** The app kit (`ArgandKit::kit`, built from
  `apps/kit`) adds `--tui`, `--gui`, both at once, `--serve`, `--web-only` and
  a headless mode to your program. It uses GTK itself, where `pkg-config`
  finds it, and not `Argand::gtk_host`.
  [Window harness page](docs/areas/window-harness.md)
- **Somewhere else.** The tree and the frames do not know what shows them. If
  your program already owns the terminal, or draws cells some other way, use
  them with a host of your own.

When you want to write a whole application, the
[quickstart](docs/QUICKSTART.md) builds Field Log, which has an input line, a
list, a progress bar, a page to scroll and a component of its own. The
[control reference](docs/CONTROL-REFERENCE.md) has the keys.

## Roadmap

- **0.5**, this release: screens that ask and screens that read. A form has
  fields with their rules, and shows each error under its field. Markdown and
  code are laid out for the width there is, also while the text is still
  arriving. Letters can be bold, italic, underlined and struck. And a screen
  written as a scene document is shown again whenever you save it (`--watch`).
- **0.4**: one name all the way down. The kit that Argand Stage,
  the Gallery and the exhibits are built with answers to the SDK's names now
  (`argand_kit_`, `ArgandKit`, `ARGAND_KIT_`), and Argand reads only its own
  names. Copied into a program's own `tools/` folder, `tools/name.py` rewrites
  that program's earlier names.
  [What changed](docs/ABI-3-CHANGES.md).
- **0.3**: Argand Stage, the drawing program that was called the
  Studio. What you place follows its component when that changes, the desk shows
  which component in a chain set each value, and your own components stand on
  the shelf beside the ones they are made from. Most limits are settings with a
  stock value. The exhibit with one model has twelve, each with an entrance and
  an excuse. And in tmux a screen sends only what changed.
  [What changed since the first release](docs/ABI-3-CHANGES.md).
- **0.x**: point releases on the way to 1.0, each bringing some of it, with its
  changes noted.
- **1.0**: all of the following, with the C interface settled for the 1.x
  releases.
  - Renderers: a tree drawn by the graphics processor through OpenGL, Vulkan,
    Metal and Direct3D 11, or by WebGPU and WebGL2 in a browser, and reduced to
    cells for a terminal. A program chooses its renderer; the CPU draws in 2D.
  - Shader programs written once for every renderer, and 3D worlds with sky,
    fog and shadow.
  - Gradients made of characters, a blend inside a cell, and new materials,
    stages and text animations.
  - The everyday parts screens keep asking for: tabs, trees, sliders, splits,
    menus, forms, dates, files, Markdown, code and messages, and tables, lanes,
    differences and a terminal inside a screen.
  - Projects with several screens; a program that takes SSH connections itself;
    a test host, an inspector and lines for
    screen readers; packages that need no compiler; several inputs at once.
- **A stretch goal**: a first-person 3D game and a world of blocks, drawn in
  cells at the speed a terminal can show them.

Report what you need at <https://github.com/arf-io/argand/issues>.

## Contributing

Come play with us! People and agents are both welcome, and we would love to see
what you make. A pull request needs tests that show the
change works and that it refuses bad input, at least 70% line coverage of
what changed, and checks that pass; [CONTRIBUTING.md](CONTRIBUTING.md) has
the details. [LLMs.md](LLMs.md) is a guide for language
models making screens, components and effects with the SDK.
[AGENTS.md](AGENTS.md), [CLAUDE.md](CLAUDE.md) and [GEMINI.md](GEMINI.md) are working instructions
for agents in this repository. [skills/](skills/README.md) holds the same
knowledge as agent skills, split by task and installed with the SDK. Report bugs at
<https://github.com/arf-io/argand/issues>. The licence is
[Apache License 2.0](LICENSE.md).

## Documentation

- [Installation and compatibility](docs/COMPATIBILITY.md)
- [Component catalog](docs/COMPONENTS.md)
- [JSON scene layer](docs/SCENE.md)
- [Projects: several screens in one document](docs/PROJECTS.md)
- [Component packs](docs/PACKS.md)
- [Changes to the C interface since the first release](docs/ABI-3-CHANGES.md)
- [Reference by area](docs/areas/README.md)
- [Public contracts](docs/CONTRACTS.md)
- [Language bindings](docs/BINDINGS.md)
- [Release builds and package contents](docs/RELEASES.md)
