# Drawing: cells, finer than cells, colour and text

Contents

- What a paint callback can call
- Finer than a cell
- Colour that is computed or moves
- Text
- Changing how an existing component looks

## What a paint callback can call

`<argand/paint.h>` is the core: `argand_paint_glyph(paint, lead, glyph,
columns, style)`, `argand_paint_fill(paint, rect, colour)`,
`argand_paint_erase_glyph`, `argand_paint_clip`, and `argand_paint_time` /
`argand_paint_motion` (the tree's time and motion policy as of the latest
tick, so a look can follow time without a clock). Coordinates are
node-local; the context clips and assigns the node as the owner of what it
writes. A glyph wider than one cell is written at its lead with
`columns = 2`.

Many other headers paint into the same context. List them:

```sh
grep -n "ArgandPaintContext \*" include/argand/*.h | grep -v "(\*"
```

At this commit that finds, among others, `argand_paint_mix_glyph` and
`argand_paint_mix_fill` (translucent ink over what is beneath,
`<argand/paint_mix.h>`), `argand_paint_styled_text`, `argand_paint_cell_art`,
`argand_paint_shade`, `argand_paint_text_effect`, `argand_field_draw`,
`argand_particle_emitter_draw`, `argand_layer_raster_paint` and
`argand_paint_project_panels`. Reuse one of these before drawing by hand.

## Finer than a cell

A cell stands for a 2 by 4 tile of samples. The SDK reduces a tile to a
glyph and two colours; you choose the reduction.

- **Per cell, no allocation.** Fill an `ArgandCellSamples` (eight
  `ArgandCanvasPixel` in row-major order, top-left first, each with a colour
  and a `covered` flag, and eight background colours), call
  `argand_cell_sample_with(&tile, (ArgandSampleOptions){mode, average}, &out)`,
  and paint `out.glyph` with `out.style`. The modes are glyph styles
  (`<argand/base.h>`): `ARGAND_GLYPHS_CELL`, `ARGAND_GLYPHS_HALF_BLOCK`,
  `ARGAND_GLYPHS_BRAILLE`, `ARGAND_GLYPHS_HYBRID`, and
  `ARGAND_GLYPHS_QUADRANT`, `_SEXTANT`, `_OCTANT`, `_WEDGE` and `_FINEST`,
  which pick the closest character of their set (`argand_cell_fit` in
  `<argand/cell_fit.h>` does it for samples of your own);
  averages are listed in `<argand/canvas.h>`. The level example does
  exactly this. With half blocks every cell came back as `▀` with the top
  half as foreground and the bottom half as background, so the colours
  carry the shape. `argand_cell_sample_rule` adds the block rule for cell
  sampling.
- **A canvas** (`argand_canvas_create`, lines, triangles, fills, depth-tested
  fragments) when you draw primitives. It allocates: create and draw it
  when the data changes, keep it in state, and in paint read it back per
  cell with `argand_canvas_cell(canvas, cell, render, &sampled)`.
  `argand_canvas_render` makes a whole `ArgandFrame` instead.
- **A cell layer** (`<argand/cell_layer.h>`) when you work in resolved
  cells: glyph stamps, tints, braille dots and lines that accumulate, and
  layers composited onto each other. Its mixing follows
  `<argand/mix.h>`; pass the same `ArgandMixRules` to `argand_rgba_mix` and
  `argand_glyph_flatten` if you compute colours yourself so they agree.
- **A plot** already samples bars, pies, donuts, scatter, lines and edges
  to half blocks or braille (`plot` op, `<argand/plot.h>`). Check it
  before writing a chart.

## Colour that is computed or moves

- `<argand/color.h>`: `argand_color_from_rgba`, `argand_color_convert`,
  `argand_color_to_rgba`, and `argand_color_mix(a, b, progress, interpolation,
  &out)` in any space (OKLab and OKLCH keep lightness even). The level
  example colours its fill by height with an OKLab mix between its empty
  colour and its ink.
- `<argand/paint_sample.h>`: an `ArgandPaint` is a solid, gradient, palette
  ramp, channel tracks or a sampler, sampled at a position, time and index
  (`argand_paint_sample_rgba`, `argand_paint_sample_index_rgba`). Use it when the
  colour should be data the caller supplies.
- `<argand/gradient_fill.h>`: `argand_surface_fill_gradient` colours a
  rectangle of cells by a gradient: the ground, the letters, both, or
  finer than a cell. Use it before writing a loop over cells.
- `<argand/cell_blend.h>` and `<argand/glass.h>`: lay cells, a colour or a pane of
  glass over what is drawn (`argand_surface_blend_cells`, `argand_surface_blend_fill`,
  `argand_surface_glass`; `argand_paint_...` inside a component). The method
  `ARGAND_COMPOSITE_METHOD_SUBCELL` mixes the shapes inside the cells.
- `<argand/material.h>`: `argand_material_hook(&record)` turns paints into a
  paint hook that recolours any node, stock or custom, without changing
  its code. In a scene this is the `material` resource and the common
  `material` field.
- Library code uses the bundled math (`argand_sin` and the rest), never the C
  library's (`python3 tools/use_bundled_math.py --check`). An example in
  your own repository may use either.

## Text

Do not measure or split UTF-8 yourself. Build an `ArgandTextLayout` from the
text when it changes (`argand_text_layout_create` from an `ArgandText`, or
`argand_text_layout_create_borrowed` over bytes you keep alive), keep it in
state, and in paint walk `argand_text_layout_cluster`: each `ArgandClusterView`
has the glyph bytes, its position and its `columns`, so wide glyphs,
combining marks and emoji arrive measured. The level example's caption
does this; with the caption `水位` the text dump shows two two-column
glyphs at the right place.

`argand_paint_styled_text(paint, position, layout, options, styles)` paints a
whole layout with spans and style sheets; its `styles` argument must not
be NULL (it returns INVALID_ARGUMENT, read in `src/style.c`). Zero is not
stock for the width policy: `ArgandWidthPolicy` members are `ARGAND_WIDTH_ONE` or
`ARGAND_WIDTH_TWO` (`<argand/base.h>`), and a layout created with a zero
policy was refused with `ARGAND_RESULT_INVALID_ARGUMENT`. Set both, as the
level example does with `{ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}`. For a single glyph,
`argand_glyph_measure` gives its columns under a width policy.

`tools/render/cells2png.py` draws a glyph only if its font has it; on a
machine without a CJK font the PNG shows boxes for wide glyphs that the
frame holds correctly. Check text in the dump or on a terminal.

## Changing how an existing component looks

Before writing a component to get a different look, see what the stock one
takes ([finding-and-using.md](finding-and-using.md) "A look is data"):
skin fields in its options record, a paint hook (`glyph`, `fill`,
`before`, `after`, `replace`, `repaint_us`, `blend`), a material, or a
post-process over the whole frame (`argand_tree_set_post_process`). A paint
hook with `replace` keeps the component's measurement, layout, input and
intents and draws everything itself, which is often all a "new
component" needed.
