# argand-egui

[Argand](../../../README.md) in an [egui](https://github.com/emilk/egui)
program: charts, shaders, 3D models and whole interfaces drawn in characters,
in a corner of your window or all over it.

```rust
let mut tree = argand::Tree::new()?;
// ... mount what you like in it ...
let mut panel = argand_egui::Panel::new(tree, argand_egui::Options::default());

// and in every egui frame, wherever it should be:
panel.show(ui);
```

A JSON scene goes in the same way: `Panel::new(scene, ..)`.

It takes keys, text, mouse, wheel and clipboard, goes through what can be
clicked with Tab and on to egui's next widget, and asks for a frame only when
the picture will have changed. It works with egui 0.38, with wgpu, glow or a
painter of your own, and needs no feature for any of them.

It builds against an installed Argand C SDK of its own version, as the
[`argand`](../README.md) crate does: set `ARGAND_SDK_PREFIX` to where that is.

All options, how it draws, and the example are on the page
[Argand in egui](../../../docs/areas/egui.md). Apache-2.0, like Argand.
