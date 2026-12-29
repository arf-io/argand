# Argand in egui

An egui window is all smooth corners and anti-aliased buttons. Put a sunset in
the middle of it, in letters. `argand-egui` is a widget that shows a tree or a
scene in an egui program: it takes the room you give it, hands on the keys, the
mouse, the wheel and the clipboard, and costs nothing while the picture stands
still.

```rust
let mut panel = argand_egui::Panel::new(tree, argand_egui::Options::default());
// and in every egui frame, wherever it should be:
panel.show(ui);
```

That is all of it. The panel runs the tree's clock, asks egui for the next
frame only when something will have changed by then, and tells the tree how many
cells there are when the room changes.

## The crate and the header

| What | What it gives you |
|---|---|
| [`bindings/rust/egui`](../../bindings/rust/egui/README.md) | `Panel` (`new`, `show`, `source`, `source_mut`, `take_error`), `Options`, and `Source` for something of your own between the panel and the tree |
| [`<argand/cell_shape.h>`](../../include/argand/cell_shape.h) | `argand_cell_shape`: blocks, sextants, octants, wedges, Braille and box drawing as coverage for a cell of any size, so that neighbouring cells meet without a seam. For every program that draws cells itself |

## How it draws

Letters come from the fonts of your egui program. Everything that is a shape
comes from `argand_cell_shape`, at whole pixels of the screen. The picture is an
egui texture, and only the rectangle that changed is sent again. egui's own
painter puts it on the screen, so the panel is the same with wgpu, with glow and
with a painter of your own, and the crate depends on none of them.

## Options

`panel.options` can change while the program runs; it is read at every frame.

| Option | Default | What it does |
|---|---|---|
| `font`, `cell` | monospace 14, as large as its letters | The letters, or a cell in pixels of the screen |
| `size` | as many cells as fit | A fixed number of cells |
| `matte` | black | What is behind everything |
| `tab` | on | Tab goes through what the panel draws and on to egui's next widget; off, the panel is one step |
| `clipboard` | on | Copy, cut, paste and select all |
| `links` | on | Ctrl or the command key and a click opens a link: http, https and mailto |
| `key_release` | off | The tree also hears when a key is let go, and knows [which keys are down](keys.md) |
| `wheel_scale` | 1 | Rows for a notch of the wheel |
| `finger` | 44 | How large each hint of a key, such as "n next", is for a finger, in points, however small it is drawn; 0 is as drawn |
| `reduced_motion` | off | Movement is shown as its last picture |
| `view_only` | off | Only look: no keys, no mouse |
| `name` | "Argand" | What a screen reader calls it |

## Run the example

A slider of egui moves the tide in the scene, and a button in the scene counts
bottles in egui:

```sh
export ARGAND_SDK_PREFIX="$PWD/install" CARGO_TARGET_DIR="$PWD/build-egui"
cargo run --release --manifest-path bindings/rust/egui/example/Cargo.toml
cargo run --release --manifest-path bindings/rust/egui/example/Cargo.toml -- apps/exhibits/signal/scene.json
```

`--no-default-features --features glow` draws egui's window with OpenGL
instead, and `-- --picture FILE.png` takes a picture and closes.

## Tests

`cargo test --manifest-path bindings/rust/egui/Cargo.toml` runs whole egui
frames without a window: what a partial update leaves is compared with the whole
picture, a quiet panel asks for no frame, and keys, Tab, mouse, wheel, copy and
paste, links and the clock each have theirs. `tests/consumer/cell_shape.c`
covers the shapes.

The example is run too, with a real window on a screen that nobody sees: it takes
its own picture, and `bindings/rust/egui/example/test/picture.py` looks whether the
bay is in it.
