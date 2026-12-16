# Showing numbers

## Contents

- Which display for which number
- A history: line, fill, area
- One value: digits and gauges
- Many values: bars, strips, tables
- Relations: graphs
- What the display says when there is no data

## Which display for which number

| The reader asks | Show |
|---|---|
| What is it now? | big `digits` for the one that matters; a `label` for the rest |
| How full is it? | a `progress` gauge against its limit |
| Where has it been? | a `plot` line or area over time |
| Which is biggest? | sorted rows with a thin bar each; `plot` bars |
| What share is each? | a `plot` donut, or stacked gauges |
| What is connected to what? | a `graph-scene` of cards |
| What just happened? | a `status-area` or rows that arrive |

Pick by the question, then make everything else on the screen quieter
than the answer.

## A history: line, fill, area

`plot` draws on a grid of samples finer than cells. `sampling` chooses
the grid: `braille` for lines (two by four dots a cell), `half-block` for
fills, `hybrid` for both.

```json
{"op": "plot", "id": "cpu", "parent": "slot", "kind": "line", "sampling": "braille", "foreground": "#59b8b0",
 "domain": {"x": {"min": 0, "max": 89}, "y": {"min": 0, "max": 100}},
 "data": [{"x": 0, "y": 31}, {"x": 1, "y": 34}]}
```

- Give a history a fixed `domain`. With `autoY` the scale jumps when a
  spike arrives and every other reading appears to move.
- A fixed x domain with points arriving at the right is a chart that
  fills; send the window of points you keep.
- **An area chart is two plots in a stack**: `bars` in half blocks with
  `barGap` 0 and `barFill` 1 in a dim colour, and the `line` in braille
  in the accent over it ([../examples/area-chart.json](../examples/area-chart.json)).
- A third plot in the same stack, two points with the same x, is a
  marker: a playhead, a threshold, the moment being inspected.
- `sampleColors` lets each point carry its own colour: bars coloured by
  kind or by level, a scatter of events coloured by severity.
- `reveal` uncovers a plot when it first appears (`wipe` from the leading
  edge, `grow` from the baseline).

## One value: digits and gauges

`digits` draws a number large. `face` chooses the lettering (`segments`
is drawn on the sample grid and takes `sampling` and `stroke`); `text`
replaces the value when you need padding or a placeholder (`" --"`).
Digits need room, roughly four rows and eight columns a digit with
`stroke` 2 and less with 1; render and look, because digits that do not
fit are cut, not shrunk. Put a unit beside them as a small dim label.

`progress` is a gauge. `ramp` chooses how the boundary cell is drawn:

| Ramp | Use it for |
|---|---|
| `eighths-right` | one solid bar that fills smoothly |
| `line` | thin bars in rows of a table or a list: adjacent rows stay apart |
| `braille-right`, `squares` | a quieter, textured bar |
| `shade`, `solid`, `ascii` | reduced terminals |

Bars in `eighths-right` on rows that touch merge into one block. Use
`line` wherever bars are stacked.

## Many values: bars, strips, tables

- `plot` with `kind: "bars"`, braille sampling, `sampleCenters` and a
  point for each item gives a row of upright bars (the cores in
  Tidewatch).
- A table is rows of labels in row boxes that share one list of column
  bounds, with the selected row inside a panel filled `raised`
  ([../examples/table-rows.json](../examples/table-rows.json)). That
  draws a table; it does not scroll, sort or select by itself. A `choice`
  list selects one line of text; a `viewport` scrolls one child. A table
  with columns that does all three is not in the vocabulary at this
  commit (check `--help-doc`).
- Align numbers to the end and text to the start. Give every cell
  `ellipsis`.

## Relations: graphs

`graph-scene` lays cards out in world space and draws edges between them
on a sample grid ([../examples/links.json](../examples/links.json)).

- Leave `view` out and it frames the graph itself.
- Give it a `background`; without one it draws black.
- `edgeTag` with `"sampling": "braille"` draws thin edges.
- An edge's `tip` is a dot some fraction of the way along. Make it an
  expression (`{"wave": {"shape": "saw", ...}}`) and the dot travels,
  which reads as traffic, at a pace you bind to the rate.
- `fixed` with pinned positions when you decide the layout; `layout`
  when it should. `from` positions and `transitionUs` make nodes travel
  in.

The simpler `graph` element lays out nodes with labels and draws its
edges with slash characters.

## What the display says when there is no data

Design the empty state. A chart with no points, a number with no
reading and a list with no rows each say why in `dim` text, in the place
the data will be: "waiting for the first reading", "needs the helper",
"no process matches". A faint placeholder (`" --"` in digits) holds the
layout still so nothing jumps when data arrives.
