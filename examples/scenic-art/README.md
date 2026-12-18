# Scenic Art

Five landscapes to look out on from a terminal: Pearl Cascade, Copper Causeway,
Red Shift, Tidal Glass and Silt. Every one is made of triangles, lines and points
in a world with depth, and ends up as braille.

The [Catalogue](../../gallery/README.md) plays all five.

The `source/` directory holds the art: a world-space sampler that emits
triangles, lines and points for each landscape, and a fixed-point
projection. Everything else is the SDK. There are two routes from the art
to cells:

- **`--raster source`** (default). The fixed-point projection emits one
  fragment per covered sample. `argand_canvas_fragment` depth-tests and blends
  each one under an `ArgandDepthRule`, and `argand_canvas_render_with` reduces each
  2 × 4 tile to a braille cell.
- **`--raster sdk`**. The art's triangles, lines and points are collected
  into a mesh with a colour per face, an `ArgandSpatialLines` set and
  `ArgandSpatialPoints` sets, and `argand_spatial_rasterize` draws them with the
  art's camera. Nothing of the fixed-point projection is used. Cells on
  triangle edges can differ from the first route, because the fixed-point
  projection snaps vertices to a sixteenth of a sample and the SDK raster
  does not round them.

`ArgandFrame` stores the cells and `ArgandAnsiPresenter` writes them to the
terminal on both routes.

```sh
cmake -S examples/scenic-art -B build-scenic -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build-scenic
./build-scenic/scenic_art tidal-glass                      # one frame at 1.2 s
./build-scenic/scenic_art pearl-cascade --animate 6        # six seconds in the terminal
./build-scenic/scenic_art tidal-glass --preset winter-swell --time 3000
./build-scenic/scenic_art silt --size 160x48 --dump silt.tsv
./build-scenic/scenic_art copper-causeway --world 160,52,1,-17408,12288,-24576,8960,-5632,0,15872,1,56320,1000,0,2030,800,3072,1,940,1053465,0,0,0,1
```

`--world` and `--detail` take all 24 world fields and all 8 detail fields
as comma-separated Q values, in the order of `source/scenic_art.h`, so a
caller can draw any configuration the art accepts. `--model PATH` draws a
file of model records (nine Q8 coordinates and a colour per triangle)
through the same projection and canvas instead of a landscape; for OBJ
files see [Model View](../model-view/README.md).

Each tile is reduced by the SDK sampler. The default averaging rule is
`ARGAND_AVERAGE_SRGB_FLOOR`, an integer mean of the lit dots rounded down.
`--average linear` selects the stock linear-light rule instead: the glyphs
stay the same, and cells with mixed dot colours change by a few RGB units.

`--stars 150` adds the SDK's study starfield (`<argand/sky.h>`) through
`<argand/backdrop.h>`, its stars and look the SDK's; the stars project through this
landscape's own fixed-point raster, `argand_backdrop_render_over` depth-tests
them against the canvas depth plane and resolves the cells they own
through the layer raster, and every other cell is unchanged.

```sh
./build-scenic/scenic_art silt --size 120x36 --stars 150 --time 4000
```

[Spatial and 3D](../../docs/areas/spatial.md) describes the SDK side.
