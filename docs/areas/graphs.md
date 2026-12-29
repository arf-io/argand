# Graphs

You bring the nodes and the edges, and Argand works out where they should go.
`Argand::graph` lays a graph out in the plane, in layers, in rings or by force,
and mounts a view of it where nodes can be pinned, labelled in any script and
selected. The spatial library lays one out in three dimensions, so that you can
fly around it: the edges are drawn in a layer raster, the nodes are cards with
rows of text, and there are an inspector to lay over them, arrangements that
bring a node to the front, and selection with the pointer.

<!-- live: look graph-in-space, look graph -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/graph.h>`](../../include/argand/graph.h) (`Argand::graph`) | `argand_graph_layout_create` with `ARGAND_GRAPH_LAYERED`, `ARGAND_GRAPH_RADIAL` or `ARGAND_GRAPH_FORCE`; `argand_graph_view_mount`, `argand_graph_view_select`, `argand_graph_view_hit`, `argand_graph_event_decode` |
| [`<argand/graph_spatial.h>`](../../include/argand/graph_spatial.h) (`Argand::spatial`) | `argand_graph_spatial_layout`; the 3D scene `argand_graph_scene_mount`, `_set`, `_select`, `_selection`, `_hit`, `_positions`, `argand_graph_scene_card_size`, `argand_graph_scene_event_decode` |
| [`<argand/scene_graph.h>`](../../include/argand/scene_graph.h) | `argand_scene_register_graph`: the graph view as a scene element |

Contract: [graph layout and mounted graph view](../CONTRACTS.md#graph-layout-and-mounted-graph-view).

## Options

- **Spatial layout kinds.** `ARGAND_GRAPH_SPATIAL_PACKED` ranks strongly
  connected groups, orders them by barycentre sweeps, packs components and
  relaxes them with a seeded force pass. `ARGAND_GRAPH_SPATIAL_GRID` places
  ranks on a pitch raised by node extents. `ARGAND_GRAPH_SPATIAL_CALLBACK` lets
  the caller place nodes.
- **Modes.** Layered, force or radial, with the axis down or across, and
  flat (2D) placement. Nodes can be pinned and given extents; edges have
  weights.
- **Numerics.** An `ArgandMath` record chooses the trigonometry and square
  roots. The stock kernels are the bundled ones, so positions are the same
  on every platform.
- **Cards.** Rows of text with colour, indent, width, gap and a link to a
  node; padding, size bounds, borders, fill and ink opacity. Leading rows
  can stay fixed while the rest scroll. A `card` callback restyles any card
  each frame, and `overlays` are cards drawn over everything.
- **Focus.** A selection rearranges the view: parents above the node,
  children below, siblings beside, then the rest, each easing there and
  back.
- **How single edges look.** The 2D view draws all edges in one colour, and an
  edge that is to stand out says so itself: `color`, `weight` (from 2 on a
  heavy line, on top of the lighter ones), `label`, which lies on the line
  where there is room, and a light that goes from source to target in
  `pulseUs`, over and over, shifted by `pulsePhase` and coloured by
  `pulseColor`. In C these are the `edge_looks` of the view's options, in Go
  `EdgeLooks`, in TypeScript `edgeLooks`; Rust and Python reach the C record.

  ```json
  {"op": "graph", "id": "calls", "parent": "page",
   "nodes": [{"id": 1, "pinned": true, "x": 0.1, "y": 0.5}, {"id": 2, "pinned": true, "x": 0.9, "y": 0.5}],
   "edges": [{"id": 1, "source": 1, "target": 2, "directed": true, "color": "#e8a33d",
              "weight": 3, "label": "40 calls a second", "pulseUs": 1500000}]}
  ```
- **Limits.** How big a graph may be is a setting, zero for the stock value:
  `max_nodes` and `max_edges` in the layout options (512 and 4096; the 3D
  scene takes its own from its layout), `max_iterations` for the 2D force
  layout (64), and `max_label_bytes` and `max_label_columns` for the 2D
  view's labels (256 and 24). A scene document writes them as
  `layout.maxNodes`, `layout.maxEdges`, `layout.maxIterations`,
  `maxLabelBytes` and `maxLabelColumns`, and a list past one is refused there
  by name.
- **Edges in space.** An edge of the 3D scene says the same about itself: `width`
  in samples (a cell has two across and four down, up to 32), `label` and
  `labelColor`, and the light with `pulseUs`, `pulsePhase` and `pulseColor`. A
  label goes to the middle of its edge, or to a third of it, wherever no card
  and no other label is; the widest edge chooses first, and a label that finds
  no room is left out. A press on a label is a press on its edge. Under reduced
  motion there is no light. Dots along a line need `edgeTag` with a `sampling`
  such as `braille`; without one an edge only tints the cells it crosses.

  ```json
  {"op": "graph-scene", "id": "calls", "parent": "page", "edgeTag": {"sampling": "braille"},
   "nodes": [{"id": 1, "card": {"rows": [{"text": "gateway", "color": "#ffffff"}]}},
             {"id": 2, "card": {"rows": [{"text": "orders", "color": "#ffffff"}]}}],
   "edges": [{"source": 1, "target": 2, "color": "#5a8ad8", "width": 3, "label": "40/s", "pulseUs": 1600000}]}
  ```
- **Parts tied to a node.** `<argand/pins.h>` ties any small component to a node
  of the 3D scene; it goes where the node goes:
  [labels in space](spatial.md#labels-in-space).
- **Edges and backdrop.** Edges are drawn into an `ArgandLayerRaster`, one owner
  per edge, with an optional tip; an `underlay` callback draws into the
  same raster first (the example draws stars there).

## The example

[`examples/graph-3d`](../../examples/graph-3d/README.md) draws a work graph
of eight nodes on a 160 × 52 screen with the header, prompt and status
line, and prints layouts for any graph it reads.

```sh
cmake -S examples/graph-3d -B build-graph3d -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-graph3d
./build-graph3d/graph_3d frame 1200000
./build-graph3d/graph_3d frame 1200000 --select 4@400000 --dump selected.tsv
./build-graph3d/graph_3d frame 900000 --source --overlap
```

`graph_3d layout < spec.txt` reads a graph description (kind, mode, axis,
controls, nodes and edges) and prints every node position at full
precision.

## Tests

| Test | What it checks |
|---|---|
| `graph_layout`, `graph_view`, `graph_workflow` ([`tests/consumer/graph_workflow.c`](../../tests/consumer/graph_workflow.c)) | Planar layouts, the mounted view's hits, selection and loop direction, and a whole workflow from layout to selection |
| `graph_edges` ([`tests/consumer/graph_edges.c`](../../tests/consumer/graph_edges.c)) | Single edges with their own colour, weight, label and light, where labels go and when the light moves |
| `graph_spatial` ([`tests/consumer/graph_spatial.c`](../../tests/consumer/graph_spatial.c)) | Packed chains and groups, determinism, pins, the grid layout, callbacks and rejected input |
| `graph_scene` ([`tests/consumer/graph_scene.c`](../../tests/consumer/graph_scene.c)) | Card measurement with wide and combining text, stars drawn into the caller's raster, cards, edge hits and selection, the focus arrangement and its return, overlays with linked rows |
| `graph_scene` (widths, labels, light) | The same file: what a wide edge covers, where its label goes and when it is left out, the light's way and that its last picture is asked for, numbers that are refused |
| `scene_graph` | The graph view element in a scene document |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `graph-3d.json` and `graph-3d-source.json` render the same cells as `graph_3d frame` (and `--source`) at 0, 0.4 and 1.2 s |
