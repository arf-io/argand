# Ideas: components a data-heavy application may want

Contents

- How to check before calling something missing
- Data table or grid
- Heat map
- Tree map, flame or icicle graph
- Tree list with guides
- Timeline scrubber
- Hex or byte view
- Flow or sankey ribbons
- Gauge arc

These are ideas, not plans. Each says what the SDK had at the commit this
skill was written against, what composing it cannot do, and what a new
component would add. The vocabulary changes; check again before you
start, and if one of these has appeared, use it.

## How to check before calling something missing

```sh
build-scene/scene_json empty.json --help-doc help.json      # ops, fields, choices
grep -n "ArgandResult argand_[a-z_]*_mount" include/argand/*.h    # every mounted component
grep -il "WORD" include/argand/*.h                          # a concept by name
```

Then read the nearest header and its `docs/areas/` page, and look through
`apps/studio/starters.json` and the packs (the operations pack has gauges,
a sparkline, live bars, donuts, a scatter and status boards). At this
commit the element ops are: panel, label, rule, box, button, item,
checkbox, choice, cursor, wait, progress, scrollbar, color-reduction,
plot, digits, notification, workspace, window, viewport, editor, content,
cell-art, text-effect, mix-text, mix-frame, shade, status-area, prompt,
modal-stack, modal-layer, window-chrome, particle-view, particle-effect,
panel-mesh, model-view, graph-scene, backdrop, layer-view, graph, and
simulation-view where the simulation vocabulary is registered.

## Data table or grid

At this commit there is no op named `table` or `grid`; check the current
vocabulary. Closest: `choice` (a list with one selection, a bounded
window of `visibleRows`, keys and clicks, `choice-changed` intents; the
scene op takes up to 4096 entries), `box` rows with fixed `columns`
extents to align cells, `label` with `align` and `ellipsis`, `viewport`
(scrolls one mounted child) and `scrollbar` (offset and `scroll-changed`
intents). Composing them cannot give a selectable row made of aligned
cells, column headers that emit a sort intent and show a sort mark,
multiple selection, or virtual rows: `viewport` scrolls content that is
all mounted, so a million-row table would mount a million rows. A
component would hold a row source (a callback for row i), measure column
widths with the text layout, paint only visible rows, and expose
`ARGAND_PROPERTY_SELECTED` and `ARGAND_PROPERTY_OFFSET`.

## Heat map

At this commit there is no op named `heatmap`. Closest: `plot` kind
`scatter` with `sampleColors` (each point its own colour, at half-block or
braille sample resolution), `layer-view` draw and paint items (formula
callbacks over a raster), `cell-art` over an `art` resource made from
cells, and `content` with your own provider. Missing: a value grid mapped
through a colour scale (a paint ramp from `<argand/paint_sample.h>`
would fit), axis labels, a legend, and hover that reports the bin.

## Tree map, flame or icicle graph

At this commit there is no op named `treemap`, `flame` or `icicle`.
Closest: nested `box` rows and columns with fixed extents (a static
layout you compute yourself), `plot` kind `bars` with `barHorizontal`.
Missing: a hierarchical layout (squarified rectangles, or spans by depth),
labels that elide to fit, hit testing that names the frame or rectangle
under the pointer, and zoom into a subtree.

## Tree list with guides

At this commit there is no op named `tree`. Closest: a `choice` list
whose labels carry guide glyphs you type into the text, and the `graph`
view for node and edge layouts. Missing: expand and collapse with keys,
guides drawn from the structure, lazy children, and an intent that names
the node rather than a row index.

## Timeline scrubber

At this commit there is no scrubber op; `<argand/timeline.h>` is an
animation timeline (nested groups and tracks), not a widget. Closest:
`scrollbar` (a thumb over a track with an offset intent), `progress`,
and `plot` kind `line` for a value over time. Missing: a draggable
playhead with pointer capture over a time axis, marks and ranges, and a
time value (rather than a row offset) in the intent.

## Hex or byte view

At this commit there is no hex op. Closest: the `editor` op as a reader
(`scrollKeys`), and `label`s in a `box`. Missing: offset, hex and text
columns that scroll and select together, byte-granular selection, and a
data source so a large file is not held as text.

## Flow or sankey ribbons

At this commit there is no op named `sankey`. Closest: the `graph` view
(laid-out nodes and edges with labels and selection), `plot` kind
`edges`, and `<argand/spatial_ribbon.h>` (ribbons in 3D space).
Missing: weighted bands whose width follows the flow, stacking at nodes
and colour by source.

## Gauge arc

This one composes. A `plot` of kind `donut` with two slices, a start and
a sweep draws an arc gauge; this rendered a 240-degree braille arc filled
to 62%:

```json
{"op": "plot", "id": "g", "parent": "p", "kind": "donut", "sampling": "braille", "holeRatio": 0.7,
 "sampleColors": true, "startDegrees": 240, "sweepDegrees": 240,
 "data": [{"y": 62, "color": "#69a9a5"}, {"y": 38, "color": "#2a2b42"}]}
```

Missing: a needle, tick marks and labels around the arc. That is a pack
component if it can be built from a plot and labels, and a component only
if it needs drawing a plot cannot do.
