# Headless: dumps, pictures, scripts, recordings

The fourth host: no terminal, no page, no window. A fixed clock, a fixed
size, input from a script, and the frame written to a file. Every command
here was run on macOS arm64 at this commit, from a checkout with the
builds the SDK's documents describe (`build/`, `install/`, `build-scene/`,
`build-apps/`).

Contents:

- Why every host keeps a headless mode
- Two dump formats
- scene_json: one document, one time
- Pictures: cells2png.py
- Applications: --dump, --script, --record
- Recordings: record.py
- Rules for a headless mode of your own

## Why every host keeps a headless mode

- **Tests and CI.** A dump is text; `cmp` decides. The Gallery's tests
  compare every catalogue entry in the browser module, the terminal Gallery
  and the native runner cell for cell.
- **Comparison across hosts and languages.** The same document at the same
  time and size must give the same cells in C, Rust, Go, Python and
  WebAssembly ([bindings.md](bindings.md)).
- **An agent's eyes.** An agent cannot watch a terminal. It can render a
  dump to PNG and look at it, at several sizes and times.
- **Reproductions.** A bug report with a document, a time, a size and a
  dump can be run by anyone.

## Two dump formats

| Written by | Line | Colours | Wide glyphs |
|---|---|---|---|
| `scene_json --dump` | `x<TAB>y<TAB>scalar<TAB>fg<TAB>bg`, and `<TAB>lead<TAB>marks` where letters are bold, italic, underlined or struck | as stored, alpha dropped | the glyph's scalar in both columns; `--dump-style lead` writes the second column as a space in the background colour |
| the app kit and the players (`argand_kit_dump_frame`) | `x y scalar fg bg lead`, and the marks of the letters where there are any | flattened over the program's matte | scalar 32 and `lead` 0 in the second column |

Both are one cell per line in row order, decimal values. The catalogue's
terminal Gallery (`gallery/native`) writes that line too, without the marks, per
`gallery/README.md`. Compare dumps of the same format only.

## scene_json: one document, one time

```sh
build-scene/scene_json screen.json --time 2000 --dump out.cells          # the document's own size
build-scene/scene_json screen.json --size 120x36 --time 2000 --dump out.cells
build-scene/scene_json screen.json --dump-style lead --time 0 --dump out.cells
build-scene/scene_json screen.json --help-doc help.json                  # every op and field
```

The runner advances the scene once to `--time` and renders. Input can be
part of the document (steps such as `{"key": ...}`, `{"text": ...}`,
`{"click": [x, y]}` and `{"advance": us}`; see `examples/scene-json/main.c`).
Without `--dump` it writes the frame as plain rows through
`ArgandAnsiPresenter`.

## Pictures: cells2png.py

```sh
python3 tools/render/cells2png.py out.cells out.png                      # needs Pillow
python3 tools/render/cells2png.py out.cells out.png --cell 10x20 --scale 2
python3 tools/render/cells2png.py a.cells b.cells sheet.png --columns 2
```

It reads the first five fields of either format. Braille, block elements
and sextants are drawn as shapes; other glyphs, box drawing included, come
from the first font it finds (SF Mono, Menlo, DejaVu Sans Mono, then a few
fallbacks), so box lines can show gaps and a CJK glyph showed here as an
empty box. Render a `scene_json` dump with wide glyphs using
`--dump-style lead`, or the glyph is drawn in both of its cells. Look at
the picture; a document the runner accepts can still draw nothing.

## Applications: --dump, --script, --record

Programs on the app kit (`apps/kit/kit_app.c`: the Gallery, Argand Stage, the
front page and the C player) take the same flags:

```sh
build-apps/gallery/argand-play signal --size 120x36 --fps 60 --seconds 2 --dump out.cells
build-apps/gallery/argand-gallery --exhibit signal --inside --size 120x36 --script steps.txt
build-apps/gallery/argand-play signal --reduced --seconds 1 --dump reduced.cells
```

`--dump`, `--script` or `--record DIR` selects headless mode. Frame k runs
at exactly `k * 1000000 / fps` microseconds (30 fps and 4 s by default).
A script is one step per line: `wait MS`, `key NAME [ctrl] [shift] [alt]`,
`text WORDS`, `move X Y`, `down X Y`, `up X Y`, `click X Y`, `drag X0 Y0 X1
Y1 [MS]`, `wheel X Y DY`, `scroll WINDOWS` (what a page does to a program that
is longer than its window; `+` or `-` in front goes on from where it is),
`size C R`, `dump PATH`, and `click-on TEXT` / `drag-on @by=DX,DY TEXT`, which
find where text is drawn and fail when it is not. `dump-whole PATH` after a
`dump` writes the same moment with every node painted again; the two files
differ where a node changed its paint and no
invalidation named it. `ARGAND_KIT_PROFILE=1` prints the time spent per frame.

Two programs are called `argand-gallery`: the one above
(`apps/gallery`, the exhibits, text scripts) and the catalogue browser
built by `node tools/gallery/build.mjs native` into
`build-terminal/argand-gallery` (`gallery/native`), whose `--script`
takes a JSON array of steps and whose `--report PATH` writes its state.

`apps/players/c/argand_app.h` has its own check mode:
`ARGAND_APP_CHECK=SECONDS` runs the program without a terminal, sends
keys and presses along the way, and exits 1 with the scene's error if a
command or a frame failed.

## Recordings: record.py

```sh
python3 tools/render/record.py build-apps/gallery/argand-play 100x30 steps.txt out.webp --every 200 -- signal
```

It splits every `wait` in the script so that a frame is dumped each
`--every` milliseconds, runs the program with `--size` and `--script`,
renders each dump with `cells2png.py` and writes an animated WebP. Here it
wrote 5 frames at 800x480 for a one-second script. Its work directory comes
from Python's `tempfile`, so set `TMPDIR` to keep it somewhere specific.

## Rules for a headless mode of your own

- Same code path as the live host: the same tree, the same feed, the same
  dispatch. Only the clock, the size and the output change.
- Time from a frame counter, never from a clock. Write the rule down
  (frame k at `k * 1000000 / fps`) so other languages can match it.
- Size from a flag, with the document's size as the default.
- Write one of the two dump formats above, so `cells2png.py` and `cmp` work
  on it.
- Input from a script whose steps are the same events the live host
  dispatches.
- Exit non-zero when a command or a frame fails, and print why.
