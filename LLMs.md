# Argand for language models

This file is for a model that has been asked to make something with
Argand: a screen, a component, an effect, or a change to the SDK itself.
It says what exists, how to find the rest, how to check your work, and what
tends to go wrong. Everything here was run against this repository.

You have a good deal to play with: 28 weathers, 36 ways for text to arrive, 43
ways for a window to open, shaders, 3D models and a camera that can fly. Somebody
is going to look at what you make, so make something they will enjoy, and look at
it yourself first.

If your agent loads skills, the same material is under
[skills/](skills/README.md), split by task; start with the `argand`
skill. This file is the single-page version.

Argand is a C99 SDK that draws terminal interfaces as a tree of
components into a grid of cells. A cell holds a glyph, a foreground and a
background; half blocks and braille give finer detail than a cell. There
are bindings for Rust, Go, Python and TypeScript, and the same frame is
drawn in a terminal and in a web page.

Names in code are `argand_` for functions, `Argand` for types and `ARGAND_`
for constants, in headers under `<argand/...>`. The CMake package is `Argand`.

## The fastest way to make a screen

A screen is a **scene document**: JSON commands that build the tree. You do
not need to write C to make one.

```sh
cmake -S . -B build && cmake --build build -j
cmake --install build --prefix "$PWD/install"
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-scene

build-scene/scene_json screen.json --time 2000 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png      # needs Pillow
```

Then look at `out.png`. Do this every time. A document the runner accepts
can still be an empty or broken screen, and you will not know until you
look. Render at `--time 0`, a second or two in, and later, because most of
what makes a screen good is how it moves.

A document is `{"size": [columns, rows], "steps": [commands]}`. Each command
is `{"op": NAME, "id": ..., "parent": ..., fields}`. The first use of an
`id` creates the element; a later command with the same `id` updates it.

## Finding what exists

Do not guess op or field names. Ask:

```sh
build-scene/scene_json any.json --help-doc help.json
```

`help.json` lists every op, every field with its type, choices and help
text, and every registered callback. Read the fields of
an op before you use it. [docs/SCENE.md](docs/SCENE.md) explains the model;
[docs/COMPONENTS.md](docs/COMPONENTS.md) lists the components;
`apps/studio/starters.json` has 143 small working fragments, one per
component and effect, that you can copy fields from.

The effects are in the SDK by name. Choose one with a field:

| Family | How many | Where you name it |
|---|---|---|
| Text transitions | 36 | `transition` on `text-effect` |
| Window transitions | 43 | `transition` on a `panel-mesh` item |
| Window backgrounds | 15 | `background` on `shade`, `windowBackground` on `backdrop` |
| Weather | 28 | `weather` in the `paints` of a `layer-view`; `snowglobe` and `silver-squall` go in its `draws`, and in the wrong list a weather draws nothing |
| Sky fields | 7 | `sky` on a backdrop layer's `field` |
| Starfields | 2 | `sky` on a backdrop layer's `stars` |
| Prompt materials | 16 | `look` on `prompt` |
| Pattern materials | 24 | `stock` on a `material` or `paint` resource |
| Stage backgrounds | 12 | `stage` on `backdrop` |
| Widget looks | 4 | the callbacks `rule-hue`, `segment-hue`, `bar-ink`, `pulse-fill` |
| Page palettes | 9 | `<argand/page_palette.h>` |

The names are in `help.json` as each field's choices. The pages under
[docs/areas/](docs/areas/README.md) describe each family.

## Ready components: packs

`packs/` holds seven component packs (operations, writing, sky and
atmosphere, windows, motion, interaction, colour picker) of ready components
with their motion, colours from a page palette and interaction rules; a pack
of camera flights to drop on a backdrop, a layer view or a model view; and a
pack for each of the twelve exhibits, its screens and their pieces.
Register a pack and place a component by name:

```sh
build-scene/scene_json screen.json --pack packs/operations.json --time 2000 --dump out.cells
```

```json
{"op": "place", "pack": "operations", "component": "metric-tile", "id": "cpu", "parent": "page", "palette": "tidal"}
```

In a pack of format 2 a component can name a `base` (another pack's
component, or one of its own pack) and say only what differs; a mend in the
base reaches every component made from it.

`packs/components.json` arranges every pack entry and every Argand Stage
starter as the components a person would name (Progress bar, Background,
Prompt), each with its looks and what draws each one. It is the shelf of
Argand Stage, and the quickest way to find what to place:

```sh
python3 -c "
import json
for c in json.load(open('packs/components.json'))['components']:
    print(c['group'], '/', c['name'], ':', ', '.join(l['name'] for l in c['looks']))"
```

[docs/PACKS.md](docs/PACKS.md) describes the format, the `place` op and the
arrangement.

## A simple, reserved screen

Most screens should be quiet. A status page, a form, a log: the reader
wants the content, and motion would be noise.

```json
{"size": [60, 12], "steps": [
 {"op": "panel", "id": "screen", "fill": "#0c0d16"},
 {"op": "box", "id": "page", "parent": "screen", "kind": "column",
  "padding": {"left": 3, "top": 1, "right": 3, "bottom": 1}, "gap": 1,
  "items": [{"growColumns": true}, {"growColumns": true},
            {"growColumns": true, "growRows": true}, {"growColumns": true}]},
 {"op": "label", "id": "title", "parent": "page", "text": "BACKUP", "foreground": "#b7b8d2"},
 {"op": "rule", "id": "line", "parent": "page", "foreground": "#2a2b42"},
 {"op": "label", "id": "body", "parent": "page", "wrap": "word",
  "text": "Nightly copy of the photo library. 41,208 of 66,000 files.", "foreground": "#6d6f98"},
 {"op": "progress", "id": "bar", "parent": "page", "value": 62, "maximum": 100,
  "filled": {"foreground": "#69a9a5", "background": "#191a2a"},
  "remaining": {"foreground": "#2a2b42", "background": "#191a2a"}, "ramp": {"kind": "eighths-right"}}
]}
```

How to keep a screen reserved:

- One background colour, and three text strengths: dim for labels, normal
  for content, bright for the single thing that matters most.
- One accent colour, used for state (a filled bar, a selected row), not
  for decoration.
- Space does the grouping. Use padding and gaps before you reach for a
  frame, and a frame before you reach for a colour.
- No motion unless something changed. If a value changes, a short
  transition on that value is enough.
- Take colours from one page palette (`<argand/page_palette.h>` has
  nine, each with the same named roles) so the screen holds together.

## A dynamic screen

When the screen is the point (a title, a dashboard on a wall, a Gallery
piece), layer it: something slow behind, the content in front, and one
element that arrives.

```json
{"size": [72, 20], "steps": [
 {"op": "panel", "id": "screen", "fill": "#0c0d16"},
 {"op": "box", "id": "layers", "parent": "screen", "kind": "stack",
  "item": {"growColumns": true, "growRows": true}},
 {"op": "backdrop", "id": "sky", "parent": "layers", "hitTestable": false, "frameUs": 16666,
  "layers": [
   {"kind": "field", "field": {"sky": "haze",
     "skyOptions": {"background": "#0c0d16", "hazeDepth": 0.7, "hazeTurnSeconds": 60}}},
   {"kind": "stars", "stars": {"sky": "source"}}],
  "view": {"background": "#0c0d16", "fovDegrees": 70, "nearDepth": 0.1, "farDepth": 1000,
   "camera": {"exposureUs": 100000, "flight": {"kind": "steps",
     "origin": {"position": [0, 0, 0], "yaw": 20, "pitch": -6, "roll": -8},
     "lookPitchMin": -90, "lookPitchMax": 90,
     "steps": [{"kind": "turn", "durationUs": 24000000, "speed": 7, "degrees": 60,
                "bank": 18, "coordinated": true}]}}}},
 {"op": "box", "id": "page", "parent": "layers", "kind": "column",
  "padding": {"left": 4, "top": 2, "right": 4, "bottom": 2}, "gap": 1,
  "items": [{"growColumns": true}, {"growColumns": true, "growRows": true},
            {"growColumns": true}]},
 {"op": "text-effect", "id": "headline", "parent": "page", "hitTestable": false,
  "text": "ARRIVALS FROM THE OUTER LINE", "foreground": "#eeedf8",
  "transition": "departure-board", "startUs": 0, "frameUs": 16666},
 {"op": "digits", "id": "count", "parent": "page", "value": 2030, "face": "segments",
  "sampling": "braille", "stroke": 1, "foreground": "#af88bb"},
 {"op": "label", "id": "foot", "parent": "page", "text": "platforms open", "foreground": "#6d6f98"}
]}
```

That is a haze of turning colour, stars in a volume under a camera flying a
banked turn, a headline that flips in like a departure board, and a number
drawn in braille segments. What makes a screen like this work:

- **Depth.** A `stack` box puts layers on top of each other: a backdrop,
  then the page. Stars at different depths slide past each other when the
  camera moves, which reads as space. A `model-view` takes the same
  `flight` as a field of its own and flies through its mesh.
- **Different speeds.** The haze turns over a minute, the camera over half
  a minute, the headline settles in a second. Things moving at one speed
  look mechanical.
- **One arrival at a time.** Stagger transitions with `startUs`. If
  everything arrives together nothing is seen arriving.
- **Motion with a reason.** Tie it to data (a value changed, a message
  came in) or to input (the pointer moved, a key was pressed).
- **Readable text.** Bright text over a moving background needs the
  background kept dark where the text sits. Check it at several times.
- **Try the unusual pieces.** Weather on a layer view, a prompt material,
  a window transition on a panel mesh, a pattern material on a plot, a
  colour reduction to sixteen colours over the whole screen. Read
  `apps/exhibits/*/scene.json` for complete screens that combine them.

## Rules that hold for every screen

- **Lay out, do not position.** Use `box` rows, columns and stacks with
  `growColumns` and `growRows` and bounded side columns. A screen must work
  from 72x22 to 240x70. Render it at 80x24, 120x36 and 200x56.
- **`items` replaces `item`.** A box's `item` is the default for every
  child; an `items` array gives each child its own record and the default
  no longer applies to it. A rule or a bar that comes out one cell wide is
  missing `growColumns` in its entry.
- **Nothing animates without a frame time.** A backdrop, a text effect and
  a material repaint only when they have `frameUs` (or `repaintUs`). If
  your screen is still, this is the first thing to check.
- **Colour is opaque only if you say so.** An absent colour is transparent.
  A label needs a `foreground`. Colours are `"#rrggbb"`, `"#rrggbbaa"`, or
  an object in another space such as
  `{"space": "oklch", "channels": [0.7, 0.12, 200]}`.
- **A panel holds one child.** Put a box inside it for more.
- **Time comes from the scene.** Use `{"expression": {"time": "s"}}`,
  text effects, paint tracks and flights. Do not read a clock in a formula.
- **Input is commands too.** `pointer`, `wheel`, `key`, `text`, `paste`
  and `time` drive a scene from a document, which is how you test
  interaction without a terminal.
- **Transitions that travel can cross other rows.** `glyph-rain` falls
  through whatever is above it. Next to other text, pick one that stays on
  its row (`departure-board`, `cipher-resolve`, `curtain-type`,
  `iris-type`, `weft-left`, `static-resolve`).

## From C, and from the other languages

The scene layer is one way in. The components are also plain C:

```c
ArgandScene *scene;
argand_scene_create(NULL, NULL, &scene);
argand_scene_register_stock(scene);
argand_scene_register_spatial(scene);      /* backdrops, model views, layer views */
argand_scene_command(scene, (ArgandByteView){json, length});
argand_scene_advance(scene, now_us, ARGAND_MOTION_FULL);
argand_scene_render(scene, (ArgandCellSize){80, 24}, &frame);
```

or mounted directly, each with an options record where zero is the stock
behaviour ([docs/QUICKSTART.md](docs/QUICKSTART.md) builds a small
application this way). The bindings wrap the same calls:
[docs/BINDINGS.md](docs/BINDINGS.md).

## Making a graphical component of your own

A component is five functions and your state:

```c
static const ArgandComponentOps gauge_ops = {
    .measure = gauge_measure,   /* how big do you want to be within these bounds */
    .layout  = gauge_layout,    /* you were given this size; place your children */
    .paint   = gauge_paint,     /* draw into the cells you were assigned */
    .event   = gauge_event,     /* a key or pointer event reached you */
    .dispose = gauge_dispose,   /* free your state */
};
argand_tree_mount(tree, parent, &gauge_ops, state, (ArgandMountOptions){.enabled = true}, &node);
```

[docs/CUSTOM-COMPONENT.md](docs/CUSTOM-COMPONENT.md) walks through a real
one (`examples/field-log/pulse.c`), and
[docs/COMPONENT-PROTOCOL.md](docs/COMPONENT-PROTOCOL.md) is the contract:
what each function may and may not do, what a host does around them.
`apps/front/main.c` is a larger one that paints a whole page.

For drawing finer than a cell, paint into a canvas or a layer and let the
SDK sample it to half blocks or braille (`<argand/canvas.h>`,
`<argand/cell_layer.h>`). For colour that moves, use a paint
(`<argand/paint_sample.h>`) or a paint hook that is called per glyph
(`<argand/material.h>`).

To make your component usable from a scene document, register an op for it
with a table of fields (`argand_scene_register`), or register a formula by name
(`argand_scene_register_callback`) that a stock component calls. Both are in
[docs/SCENE.md](docs/SCENE.md). The field table gives you validation, help
text and a form in Argand Stage for free.

## Extending the engine

An effect in the SDK has the same parts every time. Follow an existing one
(`src/sky.c` with `include/argand/sky.h` is a compact example):

1. A public header with a way to list the effects (count, name, a
   one-line description) and a way to get one by name with parameters. The
   parameters are a record where zero is the stock value.
2. Every formula inside it replaceable by the caller.
3. A scene field with the names as choices, so the help lists them and the
   Argand Stage offers them.
4. A consumer test in `tests/consumer/`: every name resolves, the effect
   changes cells, parameters change the result, an unknown name and
   out-of-range parameters are refused, the scene field draws the same
   frame as the C call.
5. An Argand Stage starter, after the existing entries of its group, and a
   look of its component in `tools/packs/components_index.py`.
6. A paragraph and a table row in its page under `docs/areas/`.

Library code calls the bundled math (`argand_sin`, `argand_cos`, `argand_hypot` and so
on), never the C library's, so a frame is identical on every platform:
`python3 tools/use_bundled_math.py --check` must report 0. After changing a
public header run `python3 tools/generate_binding_api.py`.

Effects, looks and palettes go in the SDK. A finished screen goes in
`apps/exhibits/<id>/` as a scene document and a feed
([its guide](apps/exhibits/README.md)), built only from what the SDK
provides. If a screen needs a look the SDK lacks, add the look to the SDK
first.

## Giving it back

[CONTRIBUTING.md](CONTRIBUTING.md) has the terms. In short: tests that show
it works and tests that show it fails properly, at least 70% line coverage
of what you changed (`python3 tools/coverage.py --since origin/main --min
70`), and a green run of the checks. Code written wholly by a model is
welcome. Say how it was made, and be ready to explain it.

## Practices that save time

- Read the field table before writing a command.
- Change one thing, render, look.
- Copy structure from a working exhibit instead of inventing it.
- Keep a document's colours in one place: a palette resource, or a small
  set of values you reuse.
- When a command is refused, the runner prints where and why
  (`step failed: $.colour: Unknown field`). Read it; do not retry with a
  guess.
- State what you ran and what you saw. "It renders" is a claim; a picture
  at three sizes is evidence.
- Do not report a limit as a fact about the SDK until you have read the
  header. If the SDK cannot do something a screen needs, that is a gap to
  fill or to report, not something to draw around by hand.

## Reporting a bug

Open an issue at <https://github.com/arf-io/argand/issues> with:

- the commit (`git rev-parse --short HEAD`), the system, and the terminal
  if it matters;
- the smallest scene document that shows it. A document is the best
  reproduction there is, because anyone can run it;
- the command you ran, what you expected, and what you got: the runner's
  message, or the `--dump` file and a picture rendered from it;
- for a crash, the output of a build configured with
  `-DARGAND_SANITIZE=ON`.

Say what you have ruled out. If you are not sure it is a bug, say that too
and file it anyway.
