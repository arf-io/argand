# Gradients and glass

One color runs into another: down a screen, across a line of letters, around a
point, out from the middle. A gradient can lie behind your text, color the text
itself, or be drawn in characters, where blocks and wedges put an edge in the
middle of a cell.

```json
[
  {"op": "box", "id": "page", "kind": "stack"},
  {"op": "gradient-fill", "id": "evening", "parent": "page", "target": "cell", "to": [0, 24],
   "stops": [{"position": 0, "color": "#0b0f1a"}, {"position": 0.6, "color": "#7a4bc2"}, {"position": 1, "color": "#ffd9a0"}],
   "item": {"growColumns": true, "growRows": true}},
  {"op": "gradient-text", "id": "title", "parent": "page", "text": "Last boat at half past nine", "bold": true,
   "stops": [{"position": 0, "color": "#5fd7ff"}, {"position": 1, "color": "#ff9ed2"}]}
]
```

## Where the color goes

| `target` | What is colored |
|---|---|
| `background` | The ground, one color to a cell. Characters stay as they are. |
| `foreground` | The characters that are beneath, one color to each. |
| `both` | Both. `background` gives the ground stops of its own, `offset` puts it ahead. |
| `cell` | 4 by 8 points of every cell, drawn with the character and the two colors that come closest. Letters, emoji and pictures stay, on a colored ground. |

The `shape` is `linear`, `radial`, `conic` or `diamond`. `from` and `to` are
places in cells from the upper left corner, and rows count for their height, so
a circle is round. Without them a line runs from the left edge to the right,
and the others start in the middle and reach the right edge. `address` says
what comes after the last stop: `pad` keeps its color, `repeat` starts over,
`reflect` turns back.

Two stops at one position make a hard edge. With `cell` that edge can fall
inside a character: at an eighth of its height, at a quarter of its width, or
at a slant.

Every field can be an expression, so a gradient moves when `from` and `to` do.

## Colors

Colors are mixed in OKLab, by their alpha, and one that no screen can show
loses chroma until it can. `interpolation` chooses another space (`oklch`,
`linear-srgb`, `srgb`, `hsl` and more), the way around the hues and what becomes
of colors out of range. A stop with alpha lets through what is beneath, by the rules of
`composite`. That one is `{"space": "oklab", "gamut": "reduce-chroma"}` until
you say otherwise.

## Inside the cells

`composite` has a `method`. `channels`, which is what you get when you say
nothing, mixes the ground with the ground and the letters with the letters, and
a character on top takes the place of the one below. `subcell` mixes the
shapes. A half block over another half block leaves both halves, and a pane
over dots leaves the dots. `glyphs` says which characters may draw the result.
Letters stay letters either way.

A material takes it in `inkComposite` and `fillComposite`, so a bar can glide
over a chart and let its curve through:

```json
{"op": "material", "id": "through", "inkComposite": {"method": "subcell", "glyphs": ["sextants"]}}
```

## Glass

```json
{"op": "glass-panel", "id": "note", "parent": "page", "tint": "#3c78c85a", "frost": 1.5, "framed": true, "title": "Tonight"}
```

`glass-panel` is a panel you can look through. Put it in a `box` of kind
`stack`, after what lies behind it.

| Field | What it does |
|---|---|
| `tint` | The color of the glass. Its alpha says how strong. |
| `frost` | How far the light behind it is spread, in columns: 0 is clear, 1 is soft, 64 is the most. Behind frost a letter is a smudge of its color. |
| `refraction` | How far things behind it are moved: `{"x": 1, "y": 0}` is one column to the right. Parts of a cell work too. |
| `composite` | How the tint lies over. Without it the shapes are mixed (`subcell`). `{"method": "channels"}` keeps every character behind the glass and colors it. |

`fill`, `padding`, `framed`, `border`, `title` and `glyphs` are those of `panel`.
Every field can be an expression, so glass can breathe or drift. It follows
what changes behind it.

## Terminals with fewer colors

A terminal host tells the tree what its terminal shows, and `cell` reads it.
With 256 colors or sixteen it mixes those there are, as shades, dots or blocks of an
eighth, so a sweep has fewer hard bands. Without colors, light becomes how much
of a cell is filled. `depth` (`truecolor`, `xterm256`, `ansi16`, `mono`) chooses it
yourself. The other three targets leave each color to the nearest one the
terminal has.

`glyphs` lists what may be drawn with: `half-blocks`, `eighths`, `quadrants`,
`shades`, `sextants`, `wedges`, `octants`, `braille`, or one of the ways
`shapes`, `shapes-sextants` and `glow`. Without it the scene's glyph style
decides.

## In C

```c
#include <argand/gradient_fill.h>

const ArgandGradientStop stops[] = {{.position = 0, .color = night}, {.position = 1, .color = lamp}};
const ArgandGradientFill evening = {
    .gradient = {.stops = stops, .count = 2}, .to = {0, 24}, .target = ARGAND_GRADIENT_CELL,
};
argand_surface_fill_gradient(&view, rect, &evening);                    /* onto a surface */
argand_gradient_fill_mount(tree, parent, options, &evening, &node);     /* as a component */
```

`argand_gradient_text_mount` is a label whose letters take a gradient, with
another behind it if you like. `argand_gradient_fill_set` and
`argand_gradient_text_set` change what is there. In a zeroed fill the colors are
OKLab and lose chroma when out of range. Set a bit of `set` to have
`interpolation` or `composite` taken as it stands, zero included.

```c
#include <argand/glass.h>

const ArgandGlass pane = {.tint = {60, 120, 200, 90}, .frost = 1.5};
argand_surface_glass(&view, rect, &pane, owner);                        /* onto a surface */
argand_glass_panel_mount(tree, parent, options, &(ArgandGlassPanelOptions){.panel = {.framed = true}, .glass = pane}, &node);
```

`<argand/cell_blend.h>` has the mix by itself: `argand_cell_blend` for one cell,
`argand_surface_blend_cells` and `argand_surface_blend_fill` for a rectangle. A layer
of `argand_surface_compose` takes a `composite` as well.

Go, Python, Rust and TypeScript have all of these, under their own names.

## What it does not do

- `background`, `foreground` and `both` do not mix the colors a terminal lacks. Only
  `cell` does.
- With fewer colors each cell chooses from the four that are nearest its mean,
  so a hard edge between two far colors can lose one side of it.
- Letters are not taken apart. Behind frost their shape is lost, and moved by
  a part of a cell too.
- Glass is slower than a panel: every cell behind it is taken apart and drawn again
  whenever something there changes.
- A terminal cannot say which characters its font has. Sextants and wedges are
  in most fonts of today, octants in fewer.

## Files

| | |
|---|---|
| Headers | `argand/gradient_fill.h`, `glass.h`, `cell_blend.h`, and `cell_fit.h` for one cell by itself |
| Packs | [`packs/gradients.json`](../../packs/gradients.json), 30 entries, and [`packs/glass.json`](../../packs/glass.json), 11 |
| Tests | `tests/consumer/gradient_fill.c`, `gradient_view.c`, `scene_gradients.c`, `cell_fit.c`, `cell_blend.c`, `cell_blend_surface.c`, `glass_panel.c`, and each language's own |
