# Stage components

Some screens are drawn more like a poster than like a form, with every piece
exactly where you want it and a pattern moving slowly behind them. A stage is
such a screen, described as a list of positioned nodes: text, boxes,
rules, buttons, items, cursors, progress bars, bar charts, pies, donuts,
scatter plots, lines, digits and edges, together with status areas,
materials, a patterned scene background and an optional colour reduction.
The background is one of the SDK's 12 stage backgrounds
([`<argand/stage_background.h>`](../../include/argand/stage_background.h))
and the reduction one of its colour reductions
([`<argand/color_reduction.h>`](../../include/argand/color_reduction.h)).
[`examples/stage-sheet`](../../examples/stage-sheet/README.md) builds each
node from stock components and shows which options and hooks give it its
look.

<!-- live: look background/aurora-stage, look background/ring-stage-rippling-from-two-impulses, look digits/stage-digits, look pie-chart -->

## What each node is made of

| Node kind | Stock component | Look supplied through |
|---|---|---|
| text | `argand_label_mount`, cluster wrap | a glyph hook that colours by text index (`ArgandPaintCell.sequence`) and drops glyphs for the reveal |
| box, button | framed `argand_panel_mount` and a label | `argand_border_glyphs`, colour by border position |
| item | `argand_item_mount` | the state glyph as `ArgandControlMarks`, `ArgandControlStyle.wrap` |
| rule | `argand_rule_mount` | glyph sets as `ArgandGlyphPattern`, travelling backwards every 150 ms |
| cursor | `argand_cursor_mount`, `argand_wait_mount` | cursor glyphs, an eight-frame braille spinner, a pulse in the hook |
| progress, bars | `argand_progress_mount` | ramps, the value from `argand_tween_sample` |
| scatter, line, edge | `argand_plot_mount` | `ARGAND_LINE_CUT_BRESENHAM`, `ARGAND_AVERAGE_NEWEST`, sample centres, a plus marker |
| pie, donut | `argand_plot_mount` | `radius`, `center`, `turn`, `visible_degrees` |
| digits | `argand_digits_mount` | `ARGAND_DIGITS_CELLS` with a 4 × 5 face as data, `scale` |
| areas and messages | `argand_status_area_mount`, `argand_status_post` | fill, frame and text colours as tints |
| scene background | `argand_backdrop_mount` | `argand_stage_layers`: the stage background's field layer and its star paint layer |
| colour reduction | `argand_tree_set_post_process` | `argand_color_reduction_frame` over the stock `ansi16` or `xterm256` reduction |
| the characters of every picture | `argand_tree_set_glyph_style` | half blocks, quadrants, sextants, octants, wedges, braille or the finest fit, for the whole tree |

## Stage backgrounds

`argand_stage_background_stock(name, &record)` fills a record; change any
member, then `argand_stage_create` and `argand_stage_layers` give two backdrop layers
for `argand_backdrop_mount`, a layer view or `argand_backdrop_render`. Each name is
the stock record with that pattern kind:

| Name | Look |
|---|---|
| `solid` | The base color alone under the stars and ripples |
| `linear` | Bands sweeping across the columns |
| `diagonal` | Bands sweeping along the diagonal |
| `wave` | Bands bent by a sine running down the rows |
| `rotating-linear` | Bands turning about a pivot |
| `plasma` | Four sines across the columns, rows, diagonal and rings, drifting apart |
| `concentric` | Rings spreading from the focus |
| `moire` | Two close sines beating against each other |
| `aurora` | Curtains hanging from the top, bending in a slow wave |
| `interference` | Three crossing sines |
| `chevrons` | Zigzag bands |
| `diamond` | Diamonds widening from the focus |

The record says the rest: the grid (half blocks, side-by-side halves, whole
cells in an ink, or dithered braille), the star lattice (density, period,
duty, attack, peak, glyphs and colours), novas (chance, cycle, life and
glyphs), ripples (speed, width, life, opacity and rings) and up to 128
impulses, each a ripple or a nova at a place and time. The two formulas,
`argand_stage_field_scalar` and `argand_stage_stars_paint`, are public, so either
can be wrapped or replaced in the layers.

## Stage inks and the digit face

`<argand/stage_look.h>` holds the colour animations stage nodes use, as
an `ArgandPaint` sampler over an `ArgandStageInk` record that inks each glyph or dot
by its index and the clock: `solid`, `hsv` (integer HSV), `palette` (a
palette paint walked along the glyphs, the pattern material's by default)
and `oklch` (fixed-point OKLCH, chroma bisected into gamut). `dim` keeps a
third of the colour over the base, as a stage node in state 3 shows, and
`pulse` mixes it with `argand_stage_pulse`, a 1.6 s sine, as a stage cursor
breathes. `argand_stage_digit_face` is the four-by-five cell digit face; unlike
`ARGAND_DIGITS_BLOCKS`, which draws the same strokes, it numbers the segments
top, upper left, upper right, middle, lower left, lower right, bottom and
leaves `:` and `.` blank. The prompt's caret breathes with the SDK's
`argand_caret_breathe`.

## Colour reductions

`argand_color_reduction("ansi16", &r)` or `"xterm256"`, or
`argand_color_reduction_palette` for a palette of its own, then either
`argand_tree_set_post_process(tree, argand_color_reduction_frame, &r)` or
`argand_color_reduction_mount`, a node that reduces its tree while it is
mounted. Every glyph colour and background goes to the nearest palette
colour, the earliest on a tie; `xterm256` searches its cube and greys before
the VGA colours.

## In a scene

A `backdrop` takes `stage` (one of the 12 names) and `stageOptions` (the
record's members, `pattern` as a material's `stockOptions`, `impulses` as a
list); its own `layers` then draw on cells over it. A `color-reduction`
element (`reduction`: `ansi16` or `xterm256`, or `colors`) reduces every
frame while it exists. A `paint` resource takes `stageInk` (one of the four
inks) and `stageInkOptions`; as a material's ink with `indexStep` 1 it walks
along a label's glyphs. A `digits` element takes `"face": "stage"`. Argand Stage's STAGE group has five stage backgrounds,
three reductions, three inked texts, a pulsing caret and stage digits.

## Headers involved

[`<argand/paint.h>`](../../include/argand/paint.h) (`ArgandPaintHook.blend`,
a per-node compositor that sees the cell beneath),
[`<argand/surface.h>`](../../include/argand/surface.h) (`ArgandSurfaceTap.blend`),
[`<argand/canvas.h>`](../../include/argand/canvas.h) (`ARGAND_AVERAGE_NEWEST`,
line rules, `argand_canvas_line_with`),
[`<argand/plot.h>`](../../include/argand/plot.h) (placed pies, digit faces),
[`<argand/skin.h>`](../../include/argand/skin.h) (`ArgandGlyphPattern.backward`),
[`<argand/controls.h>`](../../include/argand/controls.h) (`ArgandControlStyle.wrap`),
[`<argand/layout.h>`](../../include/argand/layout.h) (`ArgandBoxLayout.offset`),
[`<argand/backdrop.h>`](../../include/argand/backdrop.h),
[`<argand/stage_background.h>`](../../include/argand/stage_background.h),
[`<argand/color_reduction.h>`](../../include/argand/color_reduction.h),
[`<argand/stage_look.h>`](../../include/argand/stage_look.h) and
[`<argand/notification.h>`](../../include/argand/notification.h).

The example's own code is the composition handed to those mechanisms: an
integer permille compositor as a `blend` hook, the glyph index each role
inks by and the reveal, the pie angle, and the node placements; its colours
are the SDK's stage inks, its cursor the SDK's pulse, its digits the SDK's
stage face. Its rule glyph sets, item marks, cursor glyphs, spinner frames
and progress ramps are SDK data it fills in (`argand_glyph_pattern`,
`argand_mark_text`, `argand_glyph_text`, `ArgandGlyphRamp`). Its `kind=scene` fields set the members of
a stage background record and its `quantize` picks a stock reduction.

## The example

```sh
cmake -S examples/stage-sheet -B build-stage -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-stage
./build-stage/stage_sheet kind=progress x=8 y=5 width=37 height=3 style=1 value=910 fromValue=120 \
    changedMs=50 durationMs=1300 colorAnimation=1 --time 470
./build-stage/stage_sheet --nodes nodes.txt --size 144x48 --time 1200 --dump cells.tsv
```

One node per argument list, or one per line with `--nodes`. Lines can also
define status areas and messages, pattern materials, the scene background
(`kind=scene`), the environment sky, the header bar, the prompt and wait
indicators. The comment at the top of
[`main.c`](../../examples/stage-sheet/main.c) lists every key. The example
draws its pattern materials with `<argand/pattern_material.h>` and the skies of
`examples/camera-sky`, and needs the `spatial` component.

## Tests

| Test | What it checks |
|---|---|
| `stage` ([`tests/consumer/stage.c`](../../tests/consumer/stage.c)) | The blend compositor, newest averaging, line rules, a fixed turn and placed pie, block and cell digit faces, the backward pattern, wrapping items, layout offsets, and status areas waking the host after a post |
| `backdrop_view` ([`tests/consumer/backdrop_view.c`](../../tests/consumer/backdrop_view.c)) | The backdrop component on the tree clock |
| `stage_background` ([`tests/consumer/stage_background.c`](../../tests/consumer/stage_background.c)) | Every name, a pinned frame, motion, parameters, refusals, copied impulses, replaced formulas, and the backdrop's `stage` field drawing the C frames |
| `stage_look` ([`tests/consumer/stage_look.c`](../../tests/consumer/stage_look.c)) | Every ink, colours pinned to the example's own formulas, motion, dim and pulse, the sampler under reduced motion, a palette of its own, refusals, the digit face, and the `stageInk` paint and `stage` digits face drawing the C frames |
| `color_reduction` ([`tests/consumer/color_reduction.c`](../../tests/consumer/color_reduction.c)) | Both stock palettes in their search order, nearest and tie rules, the post-process and its map, the reduction node's lifecycle, and the scene element through update, removal, reset and restore |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `stage-sheet.json` renders the same cells as `stage_sheet --nodes` at 0, 0.7 and 1.5 s, and the four `stage-background-*.json` documents the same cells as `stage_sheet kind=scene` at 0, 1.3 and 5.2 s |
