# Graph 3D

A plan of work looks a good deal better when it hangs among the stars. This is a
graph in three dimensions, with cards joined by lines, and an inspector for the
one you select. `argand_graph_spatial_layout` places the nodes. `argand_graph_scene_mount` draws
the scene: edges as layered fragments, environment stars in the same
raster, node cards over them, and an inspector overlay while a node is
selected. Header bar, compact prompt and status line are the stock
prompt and status components.

```sh
graph_3d frame TIME_US [--source] [--overlap] [--select ID@US] [--click X,Y@US] [--dump cells.tsv] [--hits hits.tsv]
graph_3d layout < spec.txt
```

The look lives here, not in the SDK:
- the work-graph records, card rows and colours;
- the kind hue, an OKLCH formula over the table sine;
- the depth fade of cards;
- the star placement, brightness and twinkle;
- the choice of numeric kernels from `<argand/numeric.h>`.

All of it goes through public options and callbacks.

`--dump` writes `x y scalar fg bg` per cell, as `examples/widget-sheet`
does. [Graphs](../../docs/areas/graphs.md) describes the SDK side.
