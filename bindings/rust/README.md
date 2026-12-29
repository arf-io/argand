# Argand for Rust

The whole of Argand, from Rust. The crate has owned types for the common things,
so a tree cleans up after itself, and a `raw` module with every function of the C
headers for the rest.

It builds against an installed Argand C SDK of its own version, 0.6.0. Set
`ARGAND_SDK_PREFIX` to where that is. You also need CMake and libclang; if libclang is not where it
is usually looked for, set `LIBCLANG_PATH`. The library is linked in, and the
crate checks its ABI version when you create a tree or a text.

```toml
[dependencies]
argand = { version = "0.6.0", path = "/path/to/argand/bindings/rust" }
```

```sh
export ARGAND_SDK_PREFIX=/path/to/argand-install
cargo test --manifest-path bindings/rust/Cargo.toml --locked
```

| Cargo feature | Installed component |
| --- | --- |
| Default | `argand` |
| `posix-host` | `posix_host` |
| `gpu` | `gpu` |
| `graph` | `graph` |
| `spatial` | `spatial` |
| `simulation` | `simulation` and `spatial` |
| `kit` | the app kit's `ArgandKit` package, with `posix_host` and `spatial` |

The enabled features require their installed components at configure time.
The app kit is a package of its own, installed into the same prefix from
`apps/kit` ([window harness](../../docs/areas/window-harness.md)). With `kit`,
`raw` also declares `kit_run.h` and `kit_harness.h`, and the crate links the
kit with what it names, GTK 4 where it was built with its window harness;
`ARGAND_KIT_GTK` is `1` at compile time when it was. `kit` is the desktop
kit: it needs `posix_host` and `spatial` installed, as its terminal and
headless harnesses do, so a kit built for a web page alone is not one it
links. GTK 4 is linked as pkg-config names it: each library by its full path,
and the folders its package names; link options it adds are not carried.
The `raw` module accepts the same inputs and follows the same borrowing and
ownership contracts as the corresponding C headers. Every public function,
type and constant of the selected installed headers is declared there; the
`raw_coverage` test reads those headers and fails if one is missing. The
crate expects ABI version 3.

`Tree` owns its native handle and serializes operations through mutable Rust
access. A `Node` belongs to its original live tree. `Frame` and `Intent` borrow
committed native storage through an immutable tree borrow. Read individual
cells and counted payloads while those borrows are live. `Text` owns validated
UTF-8 and uses the SDK's byte spans and grapheme IDs.

Use `Tree::dispatch` for normalized keys, text, pointer input, wheel input,
resize and cancellation. The caller supplies the timestamp and any reserved
key chords or default focus navigation. `DispatchError::delivery` describes
an admitted event even if a callback failed. A pre-admission refusal has no
delivery report. Component callbacks can read keys, pointer input and local
coordinates from the current `Event`.

Mount a stock text label with `Tree::mount_label` and replace its options
with `Tree::set_label`. The native label owns copies of the supplied text.
`Tree::mount_native` and `Tree::call_native` let a Rust tree use SDK controls
and optional components directly through the installed C declarations.
These methods are unsafe because the caller supplies the native operation
and is responsible for its argument and ownership contracts.

Implement `Component` to participate in native measure, layout, update,
paint and event processing. A successful mount transfers the Rust value to
the tree. Removing the mount releases that value. A Rust panic in a callback
is captured with unwinding enabled and is reported after the originating C
operation in `CallError`. Its `native` field carries a native error when one
occurred. A committed focus notification can produce a callback failure with
`native` empty. `Tree::close` reports failures from teardown and releases the
tree. Dropping the tree also releases it.

`SceneProject` plays a program of several screens from one document
(`docs/PROJECTS.md`); every screen has the vocabularies of the features
you enable.

Use `SceneCallback::function` to register a closure with a signature a
stock scene field accepts. `SceneCallback::factory` realizes a fresh
instance per element realization. Its factory receives the raw JSON
in the callback reference's optional `params` member. Mounted nodes
can continue using an earlier registration after replacement or removal
from the registry, so the scene releases registered closure storage
when it is destroyed.

## Typed layer

The typed layer is safe Rust over `raw`. Plain records such as options and
styles are the raw records under idiomatic names, built with constructors
that validate (`Glyph::new`, `GlyphRamp::new`, `Mark::new`). Options that
carry pointers are typed structs that borrow text and arrays for the call, so
the native side never sees a dangling pointer. Owned native handles
(`Canvas`, `CellLayer`, `CellArt`, `Deposits`, `Editor`, `Scene`,
`SpatialMesh`, ...) free themselves in `Drop`.

Callbacks are Rust closures. A closure installed on a mounted node (a paint
hook, a panel background, digits or chart ink, a model view shade, a prompt
caret) is kept by the tree until the node is removed or the closure is
replaced, and is released only after the native tree is destroyed. A closure
that only has to live for one call (a canvas blend, a raster shade, a surface
or cell layer shade, a color map) can borrow local state. A panic in any
closure is caught at the FFI boundary. Tree operations report it in
`CallError::callbacks`; standalone calls resume the unwinding once native
code has returned.

| Capability | Typed entry |
| --- | --- |
| Skins | `Glyph`, `GlyphRamp`, `GlyphPattern`, `BorderGlyphs`, `Mark`, `ControlMarks`, `ControlStyle` |
| Stock widgets | `Tree::mount_progress`, `mount_scrollbar`, `mount_cursor`, `mount_wait`, `mount_rule`, `mount_panel`, `mount_button`, `mount_item`, `mount_checkbox`, `mount_choice`, `mount_plot`, `mount_digits` and their setters |
| Paint hooks and taps | `Tree::set_paint_hook` with `PaintHook`, `Tree::set_post_process`, `Surface` with `SurfaceTap`, `FrameMut::map_colors` |
| Pictures | `Picture::decode` for PNG, JPEG and GIF, `Tree::mount_picture`, `picture` on a paint, a surface and a frame, `set_cell_pixels`, and `Frame::copy` |
| Canvas | `Canvas` (depth plane, fragments, line rules), `sample_cell`, `fit_cell`, `CanvasRender` |
| Spatial (`spatial`) | `SpatialMesh`, `rasterize`, `Lines`, `Points`, `ModelView`, `CameraRig`, `FlightPlan`, `render_field`, `graph_spatial_layout` |
| Backdrops (`spatial`) | `BackdropOptions` of data-only `BackdropLayer`s (a `StarLayer` with `StarStyle` and `StarDrift`, or stock `CellStars`), flying a `FlightPlan` with `BackdropOptions::flying`; `render_backdrop`, `backdrop_animates`, `Tree::mount_backdrop` and `set_backdrop` |
| Graphics processor (feature `gpu`) | `Gpu`, for `Scene::set_shader_painter`: it draws the scene's shaders and 3D models, shown in characters |
| Scene | `Scene`, `SceneOp`, `SceneCallback`, `SceneFunction`, and per-element `Factory` callbacks |
| Text, window, prompt | `TextEffectView`, `ModalLayer`, `WindowChrome`, `mount_status_area`, `PromptOptions` (fill, selection and ink paints, `fill_index_rows`, `ink_index`, `paint_origin`, stars, `bare_marks`), `Editor` |
| Palettes | `PagePalette` (`page_palettes`, and `PagePalette::make` of any colors), `shipped_palettes`, `ColorMap` with `Tree::set_color_map`, `Tree::set_glyph_style` |
| Color picker | `Tree::mount_color_picker` with `ColorPickerOptions`, `Tree::picked_color`, `Intent::color_event`; `parse_color`, `Color::text`, `color_channels` |
| Assets | `PaletteSet`, `CellArt`, `TdfFontSet`, `OutlineFont`, `Material` (index steps, ink and fill composites and effect lists) |
| Other | `math`, `Color`, `ColorEffect` with `apply_effects`, `color_effects_valid` and `parse_color_effect`, `Twinkle` and `twinkle_level`, `CellStars` and its `sample`, `CellLayer`, `ParticleEmitter`, `Deposits` |
| Simulation (`simulation`) | `SimulationView` mounts, `SurfaceResponse`, `FoamCell`, `FloatSphere` |

Not typed, and reachable through `raw`: stepped particle emitters (the
birth, spawn, integrate and settle callbacks), backdrop starfields and cell
layers with callbacks, paint layers, a mounted field layer, a material's mix
rule, the mounted 3D graph scene, panel and mesh views, window workspace
mounts, flows and hulls outside a simulation view, the editor view, and
native paint samplers other than solid and gradient materials.

The [component test](tests/component.rs) mounts a component written in Rust
inside a native layout and exercises explicit time, counted intents,
graphemes, callback failures and disposal.

Run the [Signal example](examples/signal.rs) for a stock title and a custom
meter driven by normalized key input. Enter `+`, `-`, or `q` on separate
lines. The application renders a plain cell snapshot after each change.

```sh
cargo run --manifest-path bindings/rust/Cargo.toml --example signal
```

The [widget looks example](examples/widget_looks.rs) mounts stock
widgets dressed by skins and options (a progress bar with a braille ramp, the hued
rule through a paint hook, segment digits with ink, a donut) and a model view
of an OBJ string. Its `--dump` cells equal the C `examples/widget-sheet` and
`examples/model-view` dumps cell for cell; the compare script runs both.

```sh
cargo run --manifest-path bindings/rust/Cargo.toml --features spatial --example widget_looks -- donut active
ARGAND_SDK_PREFIX="$PWD/install" bindings/rust/examples/widget_looks_compare.sh
```

Run the whole suite with every feature, with the app kit installed beside the
SDK:

```sh
cmake -S apps/kit -B build-kit -DCMAKE_PREFIX_PATH="$ARGAND_SDK_PREFIX"
cmake --build build-kit && cmake --install build-kit --prefix "$ARGAND_SDK_PREFIX"
cargo test --manifest-path bindings/rust/Cargo.toml --all-features --locked
```
