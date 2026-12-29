# Plots

A chart made of characters can be surprisingly smooth. The plot component draws
bars, pies, donuts, scatter plots, lines and edges on a grid of samples finer
than the cells, so a bar can grow by half a row and a line of braille dots by a
quarter of one. The digits component draws large numbers in four faces, for the
one reading that everybody in the room should see. Both can arrive over time,
draw over the cells beneath them or over a fill of their own, and take their
colours from the data, from a callback for each datum or from a sampled paint.

<!-- live: look donut-chart, look line-chart, look bar-chart/live-bars, look digits/count-up -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/plot.h>`](../../include/argand/plot.h) | `argand_plot_mount`, `argand_plot_set`, `argand_digits_mount`, `argand_digits_set`; `argand_plot_project` and `argand_plot_clip_segment` for the same geometry outside a tree |
| [`<argand/canvas.h>`](../../include/argand/canvas.h) | Sampling modes, averaging rules (`ArgandSampleAverage`), cell rules (`ARGAND_CELL_RULE_MEAN`, `ARGAND_CELL_RULE_BLOCK`) and line rules (`ARGAND_LINE_ROUNDED`, `ARGAND_LINE_BRESENHAM`, `ARGAND_LINE_CUT_BRESENHAM`) |
| [`<argand/mix.h>`](../../include/argand/mix.h) | `argand_rgba_mix` and `argand_glyph_flatten`: how ink is mixed over the colour a cell shows |
| [`<argand/paint_mix.h>`](../../include/argand/paint_mix.h) | Mixed fills, mixed text runs (`argand_mix_text_mount`) and mixed frames (`argand_mix_frame_mount`) |
| [`<argand/paint_sample.h>`](../../include/argand/paint_sample.h) | `ArgandPaint`: solid, gradient, channel-track and sampler paints that a plot can sample per dot |

Contract: [plot and numeric components](../CONTRACTS.md#plot-and-numeric-components).

## Options

- **Kinds.** `ARGAND_PLOT_BARS`, `ARGAND_PLOT_PIE`, `ARGAND_PLOT_DONUT`,
  `ARGAND_PLOT_SCATTER`, `ARGAND_PLOT_LINE`, `ARGAND_PLOT_EDGES`. Digits take
  `ARGAND_DIGITS_SEGMENTS`, `ARGAND_DIGITS_STROKES`, `ARGAND_DIGITS_BLOCKS` or
  `ARGAND_DIGITS_CELLS` (a face of any size given as data).
- **A number in a field of any size.** Digits keep their proportions. Segments
  take the largest size that fits both ways and stand in the middle; the other
  faces keep their `scale`, or a smaller one where that does not fit, and turn
  to half blocks below five rows. A field too small for any shape gets plain
  text, and a number longer than its field ends with an ellipsis, so that 1234 is
  never taken for 12. `fit` is `KEEP` for all of this, `GROW` to let the other
  faces grow too, or `FILL` for the old way: stretched over the whole box and
  cut off at its edge. `across` and `down` say where the digits stand.
- **Sampling.** Cell, half block, braille, hybrid, quadrant, sextant,
  octant, wedge or finest (the closest character of several sets, by
  [`<argand/cell_fit.h>`](../../include/argand/cell_fit.h)), with the averaging
  rule and cell rule of `<argand/canvas.h>`.
- **Reveal.** `ArgandPlotReveal` gives a start, a duration, an easing and a
  style: a wipe from the leading edge or bars growing from the baseline.
  Pies and donuts sweep.
- **Ground.** `ARGAND_PLOT_GROUND_FILL` draws on the plot's own fill;
  `ARGAND_PLOT_GROUND_BENEATH` mixes ink over whatever is already in each cell,
  at `ink_alpha`.
- **Colour.** Each datum has a colour; `ink` is a callback that sees the
  point as drawn, the reveal progress and the clock; `sample_paint` takes
  every lit sample's colour from an `ArgandPaint`.
- **Geometry.** Bar fill, gap, snapping and horizontal bars; pie start
  angle, visible sweep, rim inset, hole ratio, radius, centre and a `turn`
  callback for the angle of each sample; sample-centre mapping and the line
  rule for scatter, lines and edges.

In a scene document a plot needs only its values:

```json
{"op": "plot", "id": "flow", "kind": "line", "data": [{"y": 1}, {"y": 3}, {"y": 2}]}
```

Points of a line or a scatter that name no `x` stand where they are in the list.
Give every point an `x` or none of them: a mix is refused. An axis that `domain`
says nothing of is fitted to the data, unless `autoX` or `autoY` is `false`. In C
a plot takes its options as they are.

## The example

[`examples/mixed-materials`](../../examples/mixed-materials/README.md)
draws one 160 × 52 screen from stock components: a wave background with
stars, four text widgets, three donuts in cell, half-block and braille
sampling revealing over 1.6 s, a progress bar, a braille line, a prompt,
a status line and a header.

```sh
cmake -S examples/mixed-materials -B build-mixed -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-mixed
./build-mixed/mixed_materials --time 1200
./build-mixed/mixed_materials --time 400 --dump frame.tsv
```

The widget sheet exposes the chart options on its command line:

```sh
./build-widgets/widget_sheet donut default --sampling half --reveal 1600 --time 600
./build-widgets/widget_sheet bars default --reveal 1600 --change 800 --replay --time 1200
```

## Tests

| Test | What it checks |
|---|---|
| `plot` ([`tests/consumer/plot.c`](../../tests/consumer/plot.c)) | Geometry, markers, bars and reveal, sectors, clipping, digits, line ink, and measure, layout and paint under a parent |
| `plot_ground` ([`tests/consumer/plot_ground.c`](../../tests/consumer/plot_ground.c)) | The block cell rule, glyph flattening, the beneath ground and ink alpha, per-datum ink, horizontal bars, sampled paint and the digits wipe |
| `stage` ([`tests/consumer/stage.c`](../../tests/consumer/stage.c)) | Line rules, placed pies with a rim inset, block and cell digit faces |
| `mix` ([`tests/consumer/mix.c`](../../tests/consumer/mix.c)) | Every mix and flatten rule of `<argand/mix.h>` against reference implementations kept in the test, over every channel pair at 40 coverages and over all braille and block glyphs |
| `paint_mix` ([`tests/consumer/paint_mix.c`](../../tests/consumer/paint_mix.c)) | Mixed fills, text runs and frames, rounding, ink by index and layers |
