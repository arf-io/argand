# Web pages

What `main` ships for putting a tree in a browser, how it is put together,
how to build it, and what a page host has to get right. From
`apps/kit/kit_web.c`, `site/src/js/host.mjs`, `gallery/web/`,
`gallery/README.md`, `site/README.md`, `tools/wasi/` and
`bindings/typescript/README.md` at this commit. The builds and tests
listed under "Build" were run on macOS arm64.

Contents:

- What exists, and what does not
- The shape: the page is the host
- How a frame gets to the canvas
- How time and input get in
- Build
- Things a page host must get right
- Writing a page host of your own

## What exists, and what does not

`main` has a native web host: `<argand/web_host.h>` and the
`Argand::web_host` target (`ARGAND_BUILD_WEB_HOST`, on by default
where the POSIX host builds and Python 3 is found), described in
`docs/areas/web-host.md`. It serves a tree's frames to browsers on a
loopback address over HTTP and WebSocket and takes keyboard, text, paste,
pointer and wheel input back. The app kit's `--serve` and `--web-only`
flags use it: `build-apps/gallery/argand-play signal --web-only`, run in
a terminal, printed a loopback address with a token (observed).

What does exist puts the SDK itself in the page, compiled to WebAssembly
(wasm32-wasi), with JavaScript as the host:

| What | C side | Page side | Built by |
|---|---|---|---|
| The applications (front page, Gallery, Argand Stage, exhibit player) | the same programs as the terminal builds, with `apps/kit/kit_web.c` as their run loop | `site/src/js/host.mjs` | `node site/build.mjs` into `dist-site/` |
| The Gallery and Workshop single-file pages | `gallery/wasm/gallery.c`: a reactor exporting `gw_*` over an `ArgandScene` and the `scene_json` runner | `gallery/web/` (`argand.mjs`, `canvas.mjs`, `glyphs.mjs`, `stage.mjs`, `loop.mjs`) | `node tools/gallery/build.mjs` into `dist/` |
| The TypeScript package `@arf-io/argand` | the SDK as a wasm32-wasi reactor | your JavaScript: "The JavaScript host owns terminal I/O" (`docs/BINDINGS.md`) | `npm run build` in `bindings/typescript` |

## The shape: the page is the host

`kit_web.c` replaces the kit's terminal loop. `main()` builds its tree as it
would for a terminal, then `argand_kit_app_run` stores the options and calls the
page's `park` import, which throws in JavaScript, unwinds `_start`, and
leaves the program's state in place. From then on the page drives:

- `argand_kit_web_frame(now_us, columns, rows)` once per animation frame: the
  application's frame callback, `argand_tree_tick`, `argand_tree_publish`, then a
  copy of the frame into a buffer the page reads;
- `argand_kit_web_key`, `argand_kit_web_text`, `argand_kit_web_pointer`, `argand_kit_web_wheel` for input, each one
  `argand_tree_dispatch` at the time of the last frame. A key carries its place
  (`gallery/web/keys.mjs`); its release, and `argand_kit_web_let_go_keys` when the page
  loses the keyboard, are sent where `argand_kit_web_key_release()` says that the
  program asked for them (`ArgandKitAppOptions.key_release`);
- `argand_kit_web_finger` for the same with each finger as a pointer of its own, where
  `argand_kit_web_fingers()` says that the program asked for them (`ArgandKitAppOptions.fingers`);
  `gallery/web/pointers.mjs` numbers them, and `docs/areas/fingers.md` says what they mean together;
- `argand_kit_web_reduced(1)` for reduced motion; `argand_kit_web_running()` to see whether the
  program quit.

Nothing else in an application knows which host runs it. The Gallery
module (`gw_create`, `gw_command`, `gw_advance`, `gw_render`, `gw_cells`,
`gw_key`, `gw_text`, `gw_pointer`, `gw_wheel`, `gw_focus`, `gw_snapshot`,
`gw_restore`...) is the same idea around a scene instead of a tree.

## How a frame gets to the canvas

`argand_kit_web_frame` and `gw_render` write four 32-bit words per cell into wasm
memory: the first scalar of the glyph; the foreground and the background
as `0xRRGGBB`, already flattened over the matte; and flags (bit 0 the cell
has a glyph, bit 1 it is not the glyph's lead column, bit 2 the glyph is
more than one scalar, bits 8 to 15 its columns). The page copies that
array out of `memory.buffer`, and for a cell with bit 2 asks `argand_kit_web_glyph(x,
y)` (or `gw_glyph`) for the whole cluster.

`gallery/web/canvas.mjs` (`CellCanvas`) draws it on a 2D canvas: runs of
equal backgrounds as rectangles, then each lead glyph. Braille, block
elements, box drawing (light, heavy, double, dashed, arcs, diagonals) and
sextants are drawn as shapes by `glyphs.mjs`, so edges meet whatever fonts
the machine has; everything else is `fillText` in a monospace stack,
centred across the glyph's columns. When fewer than about a third of the
cells changed, only those cells are redrawn.

## How time and input get in

Time (`Stage.tick` in `host.mjs`): `requestAnimationFrame`, capped at a
chosen rate (60 by default), with the application's clock counted from its
first shown frame. The clock stops while the canvas is off screen
(`IntersectionObserver`) or the tab is hidden, so a program does not jump
ahead when it comes back. `gallery/web/loop.mjs` does the same for scenes
and caps a single step at 200 ms of scene time.

Input (`Stage.listen`):

- pointer events become cell coordinates (`cellAt`) with SDK button masks;
  a press captures the pointer, and focuses the canvas when the stage takes
  keys on focus;
- the wheel is accumulated to whole steps (30 pixels each, at most 6 per
  event);
- `keydown` becomes a named key or a scalar with SDK modifiers and, for a
  typing key, its text; Tab is left to the page unless the stage takes it;
  Cmd shortcuts are left to the browser; composition is ignored here and
  handled in `gallery/web/stage.mjs`, which takes keys, composed text and
  paste through a `textarea` laid over the canvas;
- paste becomes `ARGAND_EVENT_PASTE`.

## Build

Requirements: zig for the wasm32-wasi compiler and libc
(`tools/wasi/toolchain.cmake` calls `zig cc --target=wasm32-wasi`; any WASI
toolchain file works in its place), CMake, Node, and a C compiler for the
native side. `site/README.md` asks for Node 22 or newer and
`gallery/README.md` for Node 24.2 or later. Both builds write into the
checkout (`build/`, `install/`, `build-scene/`, `build-catalog/`,
`build-terminal/`, `build-gallery/`, `build-site/`, `dist/`, `dist-site/`).

```sh
node tools/gallery/build.mjs native wasm pages   # native SDK and runners, the module, the two pages
node site/build.mjs                              # the SDK for wasm32-wasi, apps/ as .wasm, the site
python3 -m http.server -d dist-site              # then open http://localhost:8000/
CHROME=/path/to/chrome node --test gallery/test/*.test.mjs # parity with the native runner, browser runs
```

Observed here (zig 0.15.2, Node 26.13.1, CMake 4.5.1; `ARGAND_JOBS=6`,
`ZIG_GLOBAL_CACHE_DIR` set to a private directory, as the TypeScript README
advises when builds share a machine):

- the gallery build took 74 s and wrote `dist/Argand-Gallery.html`
  (4.57 MiB) and `dist/Argand-Workshop.html` (4.67 MiB);
- the site build wrote `dist-site/` (105 files) with `front.wasm`,
  `gallery.wasm`, `play.wasm` and `studio.wasm`; served on a private port,
  headless Chrome showed the Gallery drawing an exhibit;
- `node --test gallery/test/*.test.mjs`: 3 tests are skipped (the
  Python, Go and Rust exports need their packages named in the
  environment) and 1 fails: the terminal Gallery on a pseudo-terminal, which
  is a terminal defect, not a web one (it opens the POSIX host with indexed
  colour and no palette; see [terminal.md](terminal.md)). The browser test
  reported "218 entries, 302 renders, 1082300 cells equal to the native
  runner".

The TypeScript package was not built here: `npm ci` fetches packages from
the registry. Its README gives the build: `ARGAND_SDK_PREFIX` pointing at
a wasm32-wasi install, `ARGAND_WASI_TOOLCHAIN`, and
`ARGAND_WASI_NOTICE_DIR` for the runtime notices.

## Things a page host must get right

- **Cell metrics.** Pick a cell width in CSS pixels, make rows twice as
  tall, and round both to whole device pixels (`CellCanvas.layout` uses
  `devicePixelRatio`), or neighbouring cells overlap and leave seams.
  Recompute the grid when the element's size changes and pass the new
  columns and rows to the next frame: that is the page's resize.
- **Draw the geometric glyphs yourself.** A font's braille and box drawing
  rarely fill the cell exactly. Copy `glyphs.mjs`.
- **Fonts.** Everything that is not drawn as a shape depends on the fonts
  present. Centre a glyph across its `glyph_columns`; never measure text
  in the browser to place cells, the frame already says where each glyph
  goes.
- **Frame pacing.** Drive frames from `requestAnimationFrame`, stop when
  hidden, and do not replay a long gap (a frame budget, as in `loop.mjs`).
- **Keyboard focus.** Decide whether the canvas takes keys only while
  focused (`keys: 'focus'`) or the whole page's keys, and whether Tab
  leaves the stage. A page that swallows every key is unusable.
- **Clipboard and links.** The browser's own copy, cut and paste events reach
  the program (`gallery/web/clipboard.mjs`), and what it copies goes to the
  browser's clipboard. A browser takes a copy only during a person's key or
  click. `gallery/web/links.mjs` says where a cell leads; the page opens
  `http`, `https` and `mailto` and nothing else.
- **Pictures.** An `image-view` is characters on a page. The page draws
  block, sextant, octant and braille glyphs itself, whatever its font has, so
  `"sampling": "finest"` is safe there.
- **Files.** `host.mjs` gives the module an in-memory WASI file system;
  Argand Stage's library is kept in `localStorage`, and a file the program
  writes can be handed to the visitor as a download.
- **No machine data in a page.** A module in a browser has no machine to
  read, and must not pretend to. Tidewatch reads processors, memory and
  disks only on macOS and Linux builds (`TIDEWATCH_PLATFORM` in
  `apps/exhibits/tidewatch/feed.c`); elsewhere, the page included, it shows
  "a made-up machine" with "made-up readings" on screen. Do the same: label
  generated data as generated.
- **Accessibility.** A canvas is opaque to a screen reader.
  `gallery/web/stage.mjs` hides the canvas from the accessibility tree and
  keeps a text description (the focused element, its text, the values,
  from the scene's info and snapshot) on the input that has keyboard focus.
- **No network.** The Gallery pages' Content-Security-Policy forbids
  connections, and the tests check the page makes no requests.

## Writing a page host of your own

For a scene document, start from `gallery/web/argand.mjs` (`Scene`) and
`canvas.mjs`. For a C program built on the kit, add it to `apps/` and let
`kit_web.c` and `host.mjs` host it. For a TypeScript application, use the
package's tree or `sdk.createScene` and read cells one at a time; the same
four rules apply: your clock, your grid size, your input mapping, your
drawing.
