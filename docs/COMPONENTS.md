# Argand component catalog

Here is the whole cupboard: everything in the library, one row for each piece,
with the header to include and a program that uses it. To see the pieces move,
go to the [components' pages](https://argand.dev/docs/components/). The same list is
kept as data in [component-contracts.json](component-contracts.json), which
adds each piece's headers, who owns what, and its operations. In that file,
`contract` paths start from the source checkout or from `share/argand` in a
release archive, and `public_headers` from the `include` directory beside it.
An installed SDK can have fewer pieces than this:
`Argand_INSTALLED_COMPONENTS`, or `BUILD-INFO.json` in an archive, says
which.
[Installation and compatibility](COMPATIBILITY.md)

| Component | Module | Status |
| --- | --- | --- |
| `animation-samplers` | `motion` | implemented |
| `playback` | `motion` | implemented |
| `typed-property-bindings` | `bindings-and-styles` | implemented |
| `event-rules-and-typed-intents` | `bindings-and-styles` | implemented |
| `scheduled-property-batches` | `bindings-and-styles` | implemented |
| `versioned-property-snapshots` | `bindings-and-styles` | implemented |
| `stylesheets` | `bindings-and-styles` | implemented |
| `plot-geometry-and-charts` | `data-views` | implemented |
| `sortable-table` | `data-views` | implemented |
| `row-source` | `data-views` | implemented |
| `lanes-over-time` | `data-views` | implemented |
| `text-difference` | `data-views` | implemented |
| `difference-view` | `data-views` | implemented |
| `terminal-screen` | `data-views` | implemented |
| `terminal-view` | `data-views` | implemented |
| `fixed-point-digits` | `data-views` | implemented |
| `graph-layout-and-view` | `graph` | implemented |
| `window-workspace-and-content` | `data-views` | implemented |
| `notification-and-status` | `data-views` | implemented |
| `particle-emission-and-trails` | `visual-effects` | implemented |
| `deposits` | `visual-effects` | implemented |
| `particle-effect-recipes` | `visual-effects` | implemented |
| `visual-branches` | `visual-effects` | implemented |
| `optical-and-wave-fields` | `visual-effects` | implemented |
| `stock-weather` | `visual-effects` | implemented |
| `stock-sky` | `visual-effects` | implemented |
| `stage-backgrounds` | `visual-effects` | implemented |
| `retargetable-spring` | `motion` | implemented |
| `track-modifiers` | `motion` | implemented |
| `timeline` | `motion` | implemented |
| `path-2d` | `motion` | implemented |
| `spatial-vectors-and-transforms` | `spatial` | implemented |
| `spatial-path` | `spatial` | implemented |
| `spatial-camera` | `spatial` | implemented |
| `spatial-projection` | `spatial` | implemented |
| `spatial-picking` | `spatial` | implemented |
| `spatial-mesh-and-model` | `spatial` | implemented |
| `labels-in-space` | `spatial` | implemented |
| `spatial-raster` | `spatial` | implemented |
| `spatial-surface-pose` | `spatial` | implemented |
| `spatial-swept-contact` | `spatial` | implemented |
| `analytic-water-waves` | `simulation` | implemented |
| `channel-flow` | `simulation` | implemented |
| `volume-accounted-spray` | `simulation` | implemented |
| `surface-water-foam-and-heat` | `simulation` | implemented |
| `floating-hulls-and-buoyancy` | `simulation` | implemented |
| `fluid-exchange-and-body-steps` | `simulation` | implemented |
| `unicode-segmentation` | `text` | implemented |
| `owned-text` | `text` | implemented |
| `terminal-glyph-width` | `text` | implemented |
| `unicode-text-analysis` | `text` | implemented |
| `text-layout` | `text` | implemented |
| `cell-frame` | `cells` | implemented |
| `color-conversion` | `paint` | implemented |
| `paint-sampling` | `paint` | implemented |
| `offscreen-surfaces` | `paint` | implemented |
| `panel-transforms` | `transitions` | implemented |
| `panel-meshes` | `transitions` | implemented |
| `window-transitions` | `transitions` | implemented |
| `window-backgrounds` | `paint` | implemented |
| `prompt-materials` | `paint` | implemented |
| `stock-materials` | `paint` | implemented |
| `color-reduction` | `paint` | implemented |
| `stage-looks` | `paint` | implemented |
| `widget-looks` | `paint` | implemented |
| `cell-shades` | `paint` | implemented |
| `modal-stack` | `data-views` | implemented |
| `placement` | `controls` | implemented |
| `menu` | `controls` | implemented |
| `tabs` | `controls` | implemented |
| `slider` | `controls` | implemented |
| `split` | `controls` | implemented |
| `tooltip` | `controls` | implemented |
| `popover` | `controls` | implemented |
| `accordion` | `controls` | implemented |
| `breadcrumb` | `controls` | implemented |
| `pages` | `controls` | implemented |
| `toasts` | `controls` | implemented |
| `palette-command` | `controls` | implemented |
| `code` | `controls` | implemented |
| `markdown` | `controls` | implemented |
| `window-chrome` | `data-views` | implemented |
| `color-compositing` | `paint` | implemented |
| `subcell-canvas` | `paint` | implemented |
| `styled-text-paint` | `paint` | implemented |
| `animated-text` | `paint` | implemented |
| `text-transitions` | `paint` | implemented |
| `gradient-fill-and-text` | `paint` | implemented |
| `cells-over-cells-and-glass` | `paint` | implemented |
| `consumer-content` | `paint` | implemented |
| `frame-sink` | `paint` | implemented |
| `posix-terminal-host` | `terminal-host` | implemented |
| `editor-buffer` | `controls` | implemented |
| `editor-history-and-input` | `controls` | implemented |
| `component-protocol` | `components` | implemented |
| `box-layout` | `components` | implemented |
| `viewport` | `components` | implemented |
| `stock-widgets` | `components` | implemented |
| `press-controls` | `controls` | implemented |
| `choice-controls` | `controls` | implemented |
| `indicators-and-scrollbar` | `controls` | implemented |
| `editor-view` | `controls` | implemented |
| `input-decoder` | `input` | implemented |
| `event-router` | `input` | implemented |

## Public API reference

Use this index for public API families without a component record. Header
names below are relative to `include/argand`. The target column uses the
exported CMake target that supplies each API.

| Family | Public headers | CMake target | Guide or fixture |
| --- | --- | --- | --- |
| ABI version and base types | `abi.h`, `base.h` | `Argand::argand` | [ABI guide](ABI.md) and [ABI conformance](../tests/consumer/abi_conformance.c) |
| Glyphs, borders, ramps and patterns | `skin.h` | `Argand::argand` | [Control reference](CONTROL-REFERENCE.md#change-how-a-stock-component-looks) and [skin fixture](../tests/consumer/skin.c) |
| Math policies and seeded numeric helpers | `numeric.h` | `Argand::argand` | [Numeric fixture](../tests/consumer/numeric.c) |
| Cell mixing, glyph coverage and layers | `mix.h`, `cell_layer.h` | `Argand::argand` | [Mix fixture](../tests/consumer/mix.c) and [cell layers](../tests/consumer/cell_layer.c) |
| Mixed paint, materials and mounted paint views | `paint_mix.h`, `material.h`, `paint_view.h` | `Argand::argand` | [Mixed paint and views](../tests/consumer/paint_mix.c) and [material hooks](../tests/consumer/material.c) |
| Cell art, palettes and font rendering | `cell_art.h`, `palette.h`, `tdf.h`, `outline_font.h` | `Argand::argand` | [Cell art](../tests/consumer/cell_art.c), [palettes](../tests/consumer/palette.c), [TheDraw fonts](../tests/consumer/tdf.c) and [outline fonts](../tests/consumer/outline_font.c) |
| Gradients on a surface, as a component and on text; one cell fitted | `gradient_fill.h`, `cell_fit.h` | `Argand::argand` | [Gradients](areas/gradients.md), [gradient fixture](../tests/consumer/gradient_fill.c), [views](../tests/consumer/gradient_view.c) and [cell fit](../tests/consumer/cell_fit.c) |
| Cells laid over cells, and glass on a surface and as a panel | `cell_blend.h`, `glass.h` | `Argand::argand` | [Glass](areas/gradients.md#glass), [one cell](../tests/consumer/cell_blend.c), [surfaces and layers](../tests/consumer/cell_blend_surface.c) and [glass](../tests/consumer/glass_panel.c) |
| Pictures, their view, and how a terminal is asked for pixels | `picture.h`, `picture_view.h`, `picture_ask.h` | `Argand::argand` | [Pictures](areas/pictures.md), [reading and drawing](../tests/consumer/picture.c) and [the view](../tests/consumer/picture_view.c) |
| Prompt and modal editor | `prompt.h`, `modal_edit.h` | `Argand::argand` | [Prompt fixture](../tests/consumer/prompt.c) and [modal editing](../tests/consumer/modal_edit.c) |
| Stock materials and the pattern material | `pattern_material.h` | `Argand::argand` | [Stock materials](CONTRACTS.md#stock-materials-and-the-pattern-material) and [pattern material fixture](../tests/consumer/pattern_material.c) |
| The screen as text, in reading order | `reading.h` | `Argand::argand` | [What the screen says](areas/reading.md), [reading a tree](../tests/consumer/reading.c) and [every stock component](../tests/consumer/scene_reading.c) |
| Widget looks | `widget_look.h` | `Argand::argand` | [Widget looks](CONTRACTS.md#widget-looks) and [widget look fixture](../tests/consumer/widget_look.c) |
| Stage inks and the stage digit face | `stage_look.h` | `Argand::argand` | [Stage inks](CONTRACTS.md#stage-inks-and-the-stage-digit-face) and [stage look fixture](../tests/consumer/stage_look.c) |
| Colour reductions | `color_reduction.h` | `Argand::argand` | [Colour reductions](CONTRACTS.md#colour-reductions) and [colour reduction fixture](../tests/consumer/color_reduction.c) |
| Stock prompt materials and the prompt surface | `prompt_material.h` | `Argand::argand` | [Prompt materials](CONTRACTS.md#stock-prompt-materials-and-the-prompt-surface) and [prompt look fixture](../tests/consumer/prompt_look.c) |
| JSON scene commands, values and rules | `json.h`, `expression.h`, `scene.h` | `Argand::argand` | [Scene guide](SCENE.md), [JSON fixture](../tests/consumer/json.c) and [expressions](../tests/consumer/expression.c) |
| Graph scene vocabulary | `scene_graph.h` | `Argand::graph` | [Register vocabulary](SCENE.md#adding-vocabulary) and [graph scene fixture](../tests/consumer/scene_graph.c) |
| Camera rigs, flight and backdrops | `camera_rig.h`, `backdrop.h` | `Argand::spatial` | [Camera rig fixture](../tests/consumer/camera_rig.c) and [mounted backdrops](../tests/consumer/backdrop_view.c) |
| Stock skies | `sky.h` | `Argand::spatial` | [Sky contract](CONTRACTS.md#stock-skies) and [sky fixture](../tests/consumer/sky.c) |
| Stage backgrounds | `stage_background.h` | `Argand::spatial` | [Stage backgrounds](CONTRACTS.md#stage-backgrounds) and [stage background fixture](../tests/consumer/stage_background.c) |
| Spatial layers, models, graphs and ribbons | `layer_raster.h`, `layer_view.h`, `model_view.h`, `pins.h`, `graph_spatial.h`, `spatial_ribbon.h` | `Argand::spatial` | [Raster layers](../tests/consumer/layer_raster.c), [model view](../tests/consumer/model_view.c), [pins](../tests/consumer/pins.c), [spatial graph](../tests/consumer/graph_scene.c) and [ribbons](../tests/consumer/spatial_ribbon.c) |
| Spatial scene vocabulary | `scene_spatial.h` | `Argand::spatial` | [Register vocabulary](SCENE.md#adding-vocabulary) and [vocabulary fixture](../tests/consumer/scene_vocabulary.c) |
| Mounted simulations and simulation scene vocabulary | `simulation_view.h`, `scene_simulation.h` | `Argand::simulation` | [Simulation view](../tests/consumer/simulation_view.c) and [vocabulary fixture](../tests/consumer/scene_vocabulary.c) |
| Win32 console host | `windows_host.h` | `Argand::windows_host` | [Windows host contract](WINDOWS-HOST.md) and [consumer fixture](../tests/consumer/windows_host.c) |
