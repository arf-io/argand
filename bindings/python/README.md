# Argand for Python

Python is a lovely language for trying things out, and a screen of moving parts is
a lovely thing to try. You build the wheel yourself, once, and it carries the C
library inside it. Beside it your programs need only `cffi`, which `pip`
installs.

Build the 0.6.0 wheel with an installed Argand C SDK of the same version, CMake and a C compiler.
`ARGAND_SDK_PREFIX` says where that SDK is, and
`ARGAND_PYTHON_COMPONENTS` which optional parts to take along: any of
`posix_host`, `gpu`, `graph`, `spatial` and `simulation`, with commas between them.
Empty means the core only, and simulation brings spatial with it. The
declarations are generated from the SDK's own headers (ABI version 3). On
Windows, build from an x64 Visual Studio developer
shell with the Windows SDK available and use a C SDK built for the same
toolchain. Select `graph,spatial,simulation` for the portable optional
modules.

```sh
export ARGAND_SDK_PREFIX=/path/to/argand-install
export ARGAND_PYTHON_COMPONENTS=graph,spatial,simulation
python3 -m venv .venv && . .venv/bin/activate
python -m pip wheel ./bindings/python --no-deps --wheel-dir ./wheels
python -m pip install ./wheels/argand-*.whl
```

The wheel is for the system you built it on. It includes the SDK's Apache License 2.0 and NOTICE files and the Unicode
license for the tables embedded in its native extension.

Run the tests against the installed wheel. Set `ARGAND_SDK_PREFIX` too
and the raw inventory test checks that every function, type, enumerator and
macro of the installed headers is reachable through `argand.raw`.

```sh
python -m unittest discover -s bindings/python/tests
```

In the environment made above, run
`python bindings/python/examples/signal_meter.py` and enter `+` or `-`
to change the level, or `q` to quit. The example uses the same installed
package as any other application.
`python bindings/python/examples/widget_looks.py` draws stock widgets
dressed by their skins and options (a progress meter, the hued rule, segment
digits, a donut) and a model view of an OBJ string; see its docstring for
the kinds, `--dump PATH` and `--obj FILE`. Its dumps and the Signal frames
equal the C examples cell for cell. This builds the C ones and compares:

```sh
for example in widget-sheet model-view signal-c; do
    cmake -S examples/$example -B build-$example -DCMAKE_PREFIX_PATH="$ARGAND_SDK_PREFIX" && cmake --build build-$example
done
python bindings/python/tests/compare_with_c.py --widget-sheet build-widget-sheet/widget_sheet \
    --model-view build-model-view/model_view --signal build-signal-c/argand_signal
```

`argand.available_components()` reports the native components linked into
the wheel. `argand.raw` exposes their native CFFI types and functions;
floating macros such as `ARGAND_DATA_NUMBER_LIMIT` are module attributes of
`argand.raw`.

## Core wrappers

Use `Text` as a context manager for owned, counted UTF-8. Its cluster spans
use native byte offsets. The text value can contain embedded zero bytes.

Use `Tree` as a context manager for an owned native tree. Mount a
`Component` beneath an ordinary layout or as the root. Supply a clock
to `tick`, publish an explicit frame size, and dispatch normalized `Input`
values. `DispatchError.delivery` describes an admitted event through any
callback failure. A `Frame` checks that its native publication is still
current. Reading a cell copies only the requested grapheme. The `Text`
and `Tree` objects serialize their own native operations. Mount and update
the stock label with `mount_label` and `set_label`; mount configurable boxes
with `mount_box`. For controls without a typed wrapper, `mount_native` and
`call_native` scope access to native operations under the same tree lock and
retain the native component in the Python tree.

Callback contexts expire when their callback returns. Python exceptions
from callbacks arrive in `CallError` after the native call. A focus
notification can fail after focus has committed, so the error carries
the Python cause and an empty native result. Closing the tree disposes
its mounted components and reports any failure from teardown.

## Typed wrappers

Each capability is a submodule, imported on use. Options are frozen
dataclasses that mirror the C records; colors are `(r, g, b, a)` tuples or
`0xRRGGBB`, styles are `(foreground, background)` pairs, and vectors are
tuples. The `Tree` methods `mount_*` return a `Node`, `set_*` replace every
option and the getters read state back.

| Module | What it wraps |
| --- | --- |
| `skin` | glyph, ramp, pattern, border glyphs and control marks; `ControlStyle` |
| `controls` | progress, scrollbar, cursor, wait, rule, panel (with a background shade), button, item, checkbox, list, radio and select |
| `paint`, `shade`, `mix` | paint hooks (glyph, fill, before, after, replace, cadence, blend) with Python callbacks, per-cell shades, mix and flatten rules |
| `picture` | `Picture` from a PNG, JPEG or GIF file, still or moving; `Tree.mount_picture`, `picture` on a paint, a surface and a frame, and `Tree.set_cell_pixels` so that it keeps its shape |
| `surface` | owned `OffscreenFrame`, `Surface` views with `SurfaceTap`, `Tree.set_post_process` |
| `plot` | charts and digits, with ink, turn and cell-face callbacks |
| `canvas`, `blend` | canvas, sampler options, depth plane and fragments, composite options |
| `spatial` | transforms, cameras, projection, owned `Mesh` (colors, OBJ options), lines, points, light, `rasterize`, mounted model view and hit |
| `gpu` | `Gpu`: a graphics processor without a window. `Scene.set_shader_painter` draws a scene's shaders and 3D models with it, shown in characters |
| `scene` | `Scene`: JSON commands, advance, render, dispatch, info, snapshot, Python ops and named callbacks, resources; `SceneProject`: a program of several screens from one document |
| `strict_json` | strict bounded reader and writer |
| `text_effect`, `window`, `status`, `prompt`, `editor` | text transitions, window chrome and the modal stack, status areas, the prompt (with fill, selection and ink paints, ink stepping by cluster, fill bands by row, stars beneath the text and bare marks), the editor and its stock key map |
| `particle`, `deposit`, `cell_layer` | emitters with stepped programs, the deposit store, cell layers |
| `twinkle` | `Twinkle` and `twinkle_level`, stock twinkling `CellStars` and their `sample` |
| `camera`, `backdrop`, `graph3d`, `simulation_view` | camera rigs and `FlightPlan` (steps, cruise, orbit) with `flight_pose`; backdrop field layers, data-only `StarLayer` (`StarStyle`, `StarDrift`), `CellStarsLayer`, a view that flies a plan with an exposure, and `backdrop_animates`; 3D graph layout; the simulation scene |
| `palettes` | `PagePalette` (the SDK's pages, and one made of any colors), `shipped_palettes`, `ColorMap` with `Tree.set_color_map`, `GlyphStyle` with `Tree.set_glyph_style` |
| `color_picker` | the color picker and its pieces, its words and its events; `color` has `SpaceColor`, `parse_color` and `color_channels` |
| `assets`, `material`, `numeric`, `color` | palettes, TheDraw and outline fonts, cell art, materials (index steps, ink and fill composites, ink and fill effects), deterministic math, color conversion and `ColorEffect` lists (`apply_effects`, `color_effects_valid`, `parse_color_effect`) |

Python callbacks run synchronously inside the native call. Their records are
plain mutable values (change a field to change what is drawn), failures
arrive as `CallError` carrying each `CallbackFailure`, and the objects the
native side borrows are kept by the tree until the node is removed, its
options are set again or the tree closes. An owned `Mesh` or `Editor` that a
mounted node borrows refuses to close until then. Buffers a callback hands to
C (a replacement glyph) are kept until the outermost native call returns.

A wheel built without `spatial` or `simulation` still imports; the modules
that need them raise `ImportError` on import and their tests skip.
