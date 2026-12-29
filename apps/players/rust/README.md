# argand-play-rust

The Gallery, with Rust at the controls. This plays an exhibit in your whole
terminal. It loads the same
`apps/exhibits/<id>/scene.json` as every other player, runs the exhibit's feed
(ported to Rust) and must produce the same cells as the reference player
(`apps/players/c`): `--dump` writes a frame you can `cmp`.

The player is built on the SDK's Rust binding (`bindings/rust`): the scene is
the binding's `Scene`, the feed's sine is the binding's `math::sin`. The
terminal is the SDK's POSIX host, reached through the binding's `raw`
declarations (see "How it works").

## Prerequisites

- Rust 1.82 or newer (`cargo`, `rustc`).
- CMake and libclang (the binding generates its `raw` declarations from the
  installed headers; set `LIBCLANG_PATH` if libclang is not found).
- The installed Argand C SDK with the `graph`, `spatial`, `simulation` and
  `posix_host` components, for example `./install` in this repository.

## Build

From the repository root:

```sh
export ARGAND_SDK_PREFIX=$PWD/install
cargo build --release --manifest-path apps/players/rust/Cargo.toml
```

The binary is `apps/players/rust/target/release/argand-play-rust`. Set
`CARGO_TARGET_DIR` to build somewhere else. `cargo clippy --release` is clean.

## Run

```sh
P=apps/players/rust/target/release/argand-play-rust
$P --list                              # the exhibits in ORDER, and which have a Rust feed
$P signal                              # in a terminal; Ctrl+C copies, Ctrl+Q quits
$P signal --exhibits apps/exhibits     # the exhibits directory (default: apps/exhibits, relative to the current directory)
$P signal --size 120x36 --fps 60 --seconds 2 --dump out.cells    # headless
python3 apps/players/copy_test.py --exhibits $P    # copying and links, on a terminal of its own
```

`--size CxR` is the first frame's size in headless mode (default 120x36; in a
terminal the terminal's own size wins after the first frame). `--fps N`
(default 60) and `--seconds S` (default 4) only matter headless. Giving
`--dump` or `--seconds` selects headless mode. `--reduced` asks for reduced
motion. `ARGAND_KIT_TRACE=1` prints commands the scene refuses.

An exhibit without a Rust feed plays its document only, and the player says so
on stderr.

### Headless time and the dump

Frame k (k = 0, 1, ...) runs the feed, advances the scene and renders at
exactly `round(k * 1e6 / fps)` microseconds while that time is at most
`seconds * 1e6`; the last frame is written. Each line of the dump is
`x y scalar fg bg lead`: decimal, colours flattened over an opaque black
matte, scalar 32 for a cell with no visible glyph, lead 0 for the continuation
of a wide glyph. A cell whose letters are bold, italic, underlined or struck
has a seventh number: 1, 2, 4 and 8, added together.

The Rust player matches the C player byte for byte:

```sh
build-apps/gallery/argand-play signal --size 120x36 --fps 60 --seconds 2 --dump c.cells
$P signal --size 120x36 --fps 60 --seconds 2 --dump rust.cells
cmp c.cells rust.cells && echo identical
```

## Adding an exhibit's feed

One file and one registry line.

1. Write `apps/exhibits/<id>/feed.rs` next to the exhibit's `scene.json`. It
   defines `pub fn feed() -> Box<dyn Feed>` and implements the trait from
   `src/feeds.rs`: `feed(scene, now_us)` runs before every frame with the
   exhibit's own time and sends commands with `scene.command(json)`; `open`
   (before the document loads: register callbacks, allocate state) and `close`
   are optional. Use `crate::kit` for `noise`, `hash`, `smooth` and `clamp`
   (the C kit's, exactly) and `argand::math::sin` for sines, never
   `f64::sin`. [signal/feed.rs](../../exhibits/signal/feed.rs) is the model.
2. Add one line to the `registry!` block in `src/feeds.rs`:

   ```rust
   registry! {
       signal => "../../../exhibits/signal/feed.rs",
       tidewatch => "../../../exhibits/tidewatch/feed.rs",
   }
   ```

   The id is the directory name. The path is relative to `src/`.

Rebuild, then compare its dump with the C player's for the same arguments.

## How it works

- `src/main.rs`: arguments, headless loop, exit status.
- `src/exhibit.rs`: the scene (stock, graph, spatial and simulation
  vocabularies), the feed, and the per-frame order feed, advance, render.
- `src/stage.rs`: the player's tree with one stage component that lays the
  scene's frame down whole, links and pictures with it, and forwards keys, text, paste, pointer and wheel to the
  scene's dispatch.
- `src/terminal.rs`: the interactive loop on the SDK's POSIX host. The host
  does the raw mode, alternate screen, hidden cursor, bracketed paste, SGR
  mouse with motion (1003 and 1006), focus reports, input decoding (the SDK's
  decoder), resize, and presentation: one write per frame, bracketed by
  synchronized output (`ESC[?2026h`/`l`; not in tmux, which paints its whole
  pane again at the end of such a frame), of only the cells that changed. It
  restores the terminal when closed; the player closes it on every way out,
  including panics (the message is printed after the restore) and SIGINT or
  SIGTERM (exit status 128 plus the signal). It also asks the terminal how it
  shows pictures, and one that has pixels gets them.
- `src/feeds.rs`, `src/kit.rs`, `src/dump.rs`: the feed trait and registry,
  the shared helpers, and the dump.

The binding has no typed POSIX host, and `Tree` keeps its native pointer to
itself, so the tree, the stage and the host calls use `argand::raw` directly; the scene, input values, dispatch policy and math
are the binding's.
