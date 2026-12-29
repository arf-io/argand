# Catalogue and Workshop

Two web pages to get lost in, each one HTML file with the SDK inside it as
WebAssembly. Save
one and it works from your disk: it needs no server and connects to nothing
(its Content-Security-Policy forbids it). On the site they are the Catalogue
and the Workshop; as files, Gallery and Workshop. The Catalogue
runs in a terminal too ([below](#the-terminal-gallery)).

- **Catalogue** (`dist/Argand-Gallery.html`): every component and effect, to
  search, watch and change.
  - Each one runs, and you can pause it, drag through its time, loop it and
    see it with reduced motion.
  - Its settings are beside it. They are made from the scene registry's field
    tables, so none is missing.
  - You can copy the commands for one part or for the whole screen.
  - The Scene tab says in text what is on the screen: parts, labels, values and
    where the focus is.
- **Workshop** (`dist/Argand-Workshop.html`): put a screen together and take
  the code.
  - You can place any part the scene registry has, then select, drag, resize
    and reorder it. One that needs a resource or a parent brings it along.
  - Each field can be edited, with undo and redo.
  - Under Effects it lists every stock effect the SDK registers, by family:
    text and window transitions, window backgrounds, weather, surface
    fields, skies, stage backgrounds and inks, prompt looks, pattern
    materials and widget looks (193 on this build). The names come from the
    scene registry (`argand_scene_help`); `gallery/web/effects.mjs` says, per
    family, which field selects one and the element that shows it. Clicking
    a name places that element.
  - It imports and exports `argand.project.v2` JSON.
    `argand.project.v1` projects open unchanged in the catalog command
    vocabulary and export back as v1. See [PROJECT.md](PROJECT.md).
  - It exports runnable C, Python, Go and Rust programs for the installed
    Argand 3 SDK and bindings, and a TypeScript program with the Workshop
    module. Each generated README gives the build and run commands.

What you see on both pages is drawn by the SDK. The tests check that every
catalogue entry comes out of the WebAssembly module byte for byte as it does
from the native `scene_json` runner.

## Layout

| Path | What |
|---|---|
| `gallery/wasm/` | The module: `gallery.c` (the exported `gw_*` surface) and `CMakeLists.txt`. |
| `gallery/native/` | The terminal Gallery: `main.c` (the screen, input, script runs), `player.c` (an entry's scene, played as its runner plays it). |
| `gallery/web/` | Plain ES modules and the page template. See the module list below. |
| `gallery/catalogue.json` | The Gallery's manifest. |
| `gallery/test/` | Node tests: the module against the native runners, exports, and the headless Chrome run. |
| `tools/gallery/` | `build.mjs` (module and pages), `bundle.mjs`, `wasm-symbols.mjs`, `chrome.mjs` (a DevTools-protocol driver with no packages). |

The modules in `gallery/web/`:

- `argand.mjs`: the loader and `Scene`. It is shared by the pages, the tests and the TypeScript export.
- `player.mjs`: the runner's document semantics.
- `canvas.mjs`, `glyphs.mjs` and `glyph-geometry.mjs`: the cell canvas.
- `stage.mjs`: input and the text mirror.
- `fields.mjs`: the generated controls.
- `project.mjs`, `starters.mjs` and `codegen.mjs`: the Workshop model and the exports.

### The module

`gallery/wasm` builds one wasm32-wasi reactor. It contains:

- the SDK, built from an install of the SDK's wasm32-wasi build
  (`tools/wasi/toolchain.cmake`);
- the scene layer;
- the scene-json runner's vocabulary (`examples/scene-json/runner_streams.h`) and
  its rule for a cell (`screen.c`), so that what a stream registers is the
  runner's own
  (`rule-hue` and `segment-hue` are the SDK's stock widget looks);
- the named callbacks of every stream in `examples/scene-json/streams/`,
  compiled from where they are.

The runner's CMakeLists builds one runner per family of example sources,
because the families define the same helper names. The module build reads
each family's sources from those runner targets, so the source lists have
one owner. A new runner target is picked up automatically. Each family is
compiled twice:

1. Once to list the external symbols it defines (`wasm-symbols.mjs` reads
   the objects' symbol tables).
2. Once more with a generated header that prefixes those symbols.

All families then link into one module.

The exported surface:

| Area | Functions |
|---|---|
| Lifecycle | `gw_create(columns, rows)`, `gw_destroy` |
| Commands and time | `gw_command(json)` (0, or a result with `gw_error` text), `gw_advance(us, reduced)`, `gw_time` |
| Rendering | `gw_resize`, `gw_render` then `gw_cells` (four words per cell: scalar, fg, bg, flags), `gw_glyph(x, y)` |
| Input | `gw_key`, `gw_text(text, paste)`, `gw_pointer(kind, x, y, button, pressed, modifiers)`, `gw_wheel`, `gw_focus` |
| Descriptions | `gw_info`, `gw_help` (the op help and inventory document) |
| State | `gw_snapshot`, `gw_restore` |

`argand.mjs` wraps these surfaces and supplies a minimal WASI host. Each
`Scene.create` instantiates a fresh module instance. That keeps examples'
static state per scene, the way each runner process starts fresh. It also
matters because the float provider keeps one live scene.

## Build

The tools needed are zig (the wasm toolchain), CMake, Node 24.2 or later, and a C compiler for
the native side.

```sh
node tools/gallery/build.mjs native   # the SDK (build/, install/), the native runners (build-scene/, build-catalog/)
                                      # and the terminal Gallery (build-terminal/argand-gallery)
node tools/gallery/build.mjs          # the module (build-gallery/) and both pages (dist/)
```

`node tools/gallery/build.mjs wasm` rebuilds only the module. `node tools/gallery/build.mjs pages`
rebuilds only the pages, which is a quick step after editing `gallery/web/` or the
catalogue.

The wasm SDK builds from the SDK's own flags alone: the SDK makes no POSIX-only
calls (`CMAKE_C_FLAGS` is passed empty, so an older build tree drops any flag it
cached).

`ARGAND_JOBS=N` caps the parallel build jobs.

## The terminal Gallery

`build-terminal/argand-gallery` browses the same manifest in a terminal,
through the SDK's POSIX host. The screen is stock components on an `ArgandTree`:
a search editor, the entry list (a choice list), the parameters (a choice list
of the selected element's scalar fields and the scene's values, generated from
the registry's field tables, with a value editor), the entry's title, a view of
its scene and a transport row (play button, time, a progress bar as the scrub
bar). Each entry plays in its own `ArgandScene`, at its document's size, in its
runner's vocabulary (`player.c` takes the scene-json runner's vocabulary and
its steps of a document, and every stream family and the catalog vocabulary through
`catalog/cmake/families.cmake`); the view copies that scene's frame cell for
cell through a blend paint hook. Edits are scene commands sent to the live
scene: `{op, id, field: value}` for a field (a catalog command for a catalog record),
`{"op":"set"}` for a value. One scene lives at a time: example sources keep
process state.

| Action | Keys |
|---|---|
| Move focus | Tab, Shift+Tab |
| Choose an entry, a field | Up, Down, Home, End, or click |
| Search | Ctrl+F or `/`; Enter or Escape returns to the list |
| Play, pause | Ctrl+P, Space outside the scene, or the Play button |
| Step | Ctrl+Left, Ctrl+Right or `,` `.` (100 ms); `<` `>` (10 ms) |
| Go to a time | Ctrl+G, then the time in ms and Enter; Ctrl+R returns to the start |
| Seek | Click the scrub bar |
| Edit a field | Enter in the parameters (Enter applies, Escape cancels); `+` `-` step a number, toggle a boolean, cycle a choice; Page Up and Page Down choose the element |
| Use the scene | Click the scene or Tab to it: keys, text, paste, pointer and wheel go to it |
| Quit | Ctrl+Q |

`--entry ID --time MS` open an entry at a time; `--reduced` plays with reduced
motion. `--script FILE` runs headless: a JSON array of `{"key": name, "modifiers": bits}`,
`{"text"}`, `{"paste"}`, `{"bytes"}` (terminal input, read by the SDK's input
decoder), `{"click"|"press"|"release"|"move": [x, y]}`, `{"wheel": [x, y, dy]}`,
`{"wait": ms}` (the clock), `{"resize": [c, r]}` and `{"dump": PATH}` steps, at
`--size CxR` (default 200x60). `--dump PATH` writes the final frame as
`x y scalar fg bg lead`; `--report PATH` (also after a terminal run) writes the
entry, its time, the scene view's rectangle, the scene size, failures, focus
and the parameter rows.

## Run

Open `dist/Argand-Gallery.html` or `dist/Argand-Workshop.html` straight from
disk, or copy them anywhere.

Gallery:

| Action | How |
|---|---|
| Choose an entry | Arrow keys in the list, or a link to `#<entry-id>` |
| Send text to the scene | Click the stage; it then takes keyboard text, IME composition and paste |
| Send pointer and wheel input | Pointer and wheel events on the stage go to the scene |
| Leave the stage | Tab |

Workshop:

| Action | How |
|---|---|
| Select and move | Click, then drag; arrow keys move by a cell |
| Resize | Drag the corner handle, or Shift+arrows |
| Undo and redo | Ctrl/Cmd+Z, Ctrl/Cmd+Shift+Z |
| Reorder | `[` and `]` |
| Duplicate | Ctrl/Cmd+D |
| Delete | Delete |
| Use the scene's own input | **Interact** mode hands pointer and keys to the scene |

## Test

```sh
node --test gallery/test/*.test.mjs
```

- **`wasm-parity.test.mjs`.** Every catalogue entry is replayed in the
  module at each of its `check.samplesMs`, then compared on x, y, scalar, fg
  and bg with the native runner and dump style the entry names. An entry
  whose commands the catalogue refuses, or that draws nothing, has to say so
  in its description.
- **`export.test.mjs`.** Covers each project in `gallery/test/projects`: a
  v2 project, and two v1 projects translated to stock components, one in
  the v1 schema's `geometry`/`props` shape and one flat. The test builds the
  exported C program against `install/` and runs the exported TypeScript.
  Both outputs must equal the module's render at two times. The three v1
  presets (`catalog-*.v1.json`) open in the catalog vocabulary: they compile to
  `catalog/scenes/projects-*.json`'s command sequence, export back to the
  same v1 bytes, and their TypeScript export equals the module; the test
  prints what each draws today.
  An additional stock project checks a Unicode title, a combining cluster,
  an astral glyph, quotes and line breaks. With a complete installed binding,
  the Python, Go and Rust exports compare all cells at the default time and
  on both sides of a timeline event. They also render an empty project and
  reject an unavailable command before writing a dump.
- **`terminal.test.mjs`.** The terminal Gallery: one headless run reaches
  every checked catalogue entry by search and list, seeks each sample time
  with Ctrl+G, and compares the scene region with `scene_json` or
  `catalog_run`; a live run plays 500 ms on the clock; a live edit; and
  `terminal_pty.py` runs it on a real pty (a key, an SGR click, a resize,
  Ctrl+Q).
- **`workshop.test.mjs`.** Every element op placed from the palette by
  click and edited in the inspector, exported as TypeScript (all ops) and C
  (the ops that need no stream callback) and compared with the page; the
  three v1 projects imported through the file input, edited, exported as
  v1 and v2 and reimported.
- **`browser.test.mjs`.** Loads both pages from `dist/` in headless Chrome
  and checks:
  - Every Gallery entry, at every sample time, against the native runner,
    and that the page makes no requests.
  - A Workshop round trip with real input:
    1. Place from the palette.
    2. Drag with pointer events.
    3. Undo and redo from the keyboard.
    4. Edit a field in the generated inspector.
    5. Reorder with `]` in Edit mode, with no keystroke reaching a placed
       prompt.
    6. Export, start a new project, and re-import through the file input.
  - The page's own project exported as C: built against `install/`, it exits
    0 and matches the page's cells.
  - Live playback on the clock: the scripted input runs, and scene time
    tracks wall time.
  - Text and IME composition typed into the stage, a paste, scrubbing with
    the range input (compared with the native runner), and a Gallery value
    edited through its generated control.
  - Typing and Backspace in a prompt (Gallery) and an editor (Workshop,
    Interact mode), with the text mirror showing the edited text in place of
    the authored one.

  `CHROME` names the browser binary, and Playwright's headless shell is found by
  itself (never an application of macOS: it takes the keyboard). `node tools/gallery/chrome.mjs -- COMMAND` runs
  all of COMMAND in one browser. Without a browser these tests are skipped
  and say so. With `ARGAND_SCREENSHOTS=1` they also write
  `dist/pictures/gallery.png`, `workshop.png` and `entry-*.png`.

Paths can be overridden with environment variables:

| Variable | Default |
|---|---|
| `ARGAND_GALLERY_WASM` | `build-gallery/wasm/argand.wasm` |
| `SCENE_JSON_DIR` | `build-scene` |
| `ARGAND_INSTALL` | `install` |
| `ARGAND_GALLERY_DIST` | `dist` |
| `ARGAND_GALLERY_PYTHON` | Python interpreter in an environment with the complete Argand 3 wheel |
| `ARGAND_GALLERY_GO_PROXY` | Directory containing the Argand 3 Go offline module proxy |
| `ARGAND_GALLERY_RUST_CRATE` | Directory of the unpacked Argand 3 Rust crate |
| `ARGAND_GALLERY_CARGO` | Optional Cargo build wrapper for the Rust export test |

The export test reports a skip for each installed language whose path is
unset. Go and Rust use the complete native SDK at `ARGAND_INSTALL`.

## Add a catalogue entry

Add an object to `entries` in `gallery/catalogue.json`. Neither page needs a
code change.

```json
{"id": "scene-my-effect", "title": "My effect", "family": "Text",
 "description": "What it shows.",
 "document": "examples/scene-json/scenes/my-effect.json",
 "tags": ["scene", "text"],
 "timeline": {"startUs": 0, "endUs": 3000000, "defaultUs": 1200000, "loop": true},
 "check": {"runner": "core", "dumpStyle": "raw", "samplesMs": [600, 1200]}}
```

- **`document`.** A path to a scene document (`{size, timeUs, steps}` or a
  bare steps array, the runner's format). Alternatively, give `steps`
  (and `size`) inline. The build embeds documents into the page.
- **`family`.** Groups entries in the list. A new family also needs a name
  in `families` to set its place in the order.
- **`check`.** Optional. When present, the module and browser tests compare
  the entry with the native runner at each time in `samplesMs`:
  - `runner` is the runner family: the lowercase `SCENE_JSON_<NAME>` of its
    runner build.
  - `dumpStyle` is the runner's `--dump-style`.

Then run `node tools/gallery/build.mjs pages` and
`node --test gallery/test/*.test.mjs`.

## Add a callback

Callbacks live with the examples, never in the gallery.

1. Register the callback in a stream's glue in `examples/scene-json/streams/`,
   as the existing `register_*_stream` functions do.
2. Compile it into that stream's runner in `examples/scene-json/CMakeLists.txt`.
   The module takes every runner's sources, so the callback is in the next
   `node tools/gallery/build.mjs wasm`.
3. If the callback needs a new family, so that its sources cannot link with
   an existing one:
   - Add a runner build with its own `SCENE_JSON_<NAME>` definition
     (`scene_runner(...)`).
   - Add the matching `#ifdef` registration call in `register_streams` in
     `main.c`.

   The module discovers the new runner build. Nothing in `gallery/` changes.

The Gallery's parameter controls list a callback in a callback field's
choices once the registry knows it.
