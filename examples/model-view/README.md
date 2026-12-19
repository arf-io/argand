# Model View

If you have a Wavefront OBJ file, you can have it lit in your terminal a few
minutes from now. This is all it takes:

```c
argand_spatial_mesh_decode_obj(NULL, bytes, &mesh);
ArgandModelViewOptions options = argand_model_view_options(mesh);
argand_model_view_mount(tree, root, mount, &options, &node);
```

`argand_model_view_options` gives braille sampling, a light that follows the
camera and an orbit camera fitted to the mesh. Every part of that is an
option on `ArgandModelViewOptions`:

| To change | Set |
|---|---|
| What is drawn | `draw`: faces, wire, faces and wire, or points |
| Colors | `tint`, `wire`, `background`, per-vertex colors in the OBJ (`v x y z r g b`), a `texture` |
| Camera | `azimuth`, `elevation`, `distance`, `field_of_view`, `orthographic`, or `custom_camera` with any `ArgandSpatialCamera` and `ArgandSpatialProjection` |
| Motion | `turn_per_second`, `frame_us` |
| Light | `light.direction`, `light.ambient`, `light.view_space`; a zero direction leaves colors unlit |
| Cell reduction | `sample.mode` and `sample.average` (linear, sRGB, OKLab, OKLCH, HSL and more) |
| Extra geometry | `lines`, `points`: depth-tested against the mesh |
| Transparency | any alpha below 255 in the tint, mesh colors or texture; `layers`, `composite` |
| Every fragment | `shade`: a callback that recolors or discards each sample |
| Every cell | a paint hook on the node (`argand_tree_set_paint_hook`) |

`argand_model_view_hit` returns the mesh fragment under a cell, for picking.

## Build and run

```sh
cmake -S . -B build && cmake --build build && cmake --install build --prefix "$PWD/install"
cmake -S examples/model-view -B build-model -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-model
```

With an OBJ file of yours as `model.obj`:

```sh
build-model/model_view model.obj --animate 10
build-model/model_view model.obj --draw wire --size 100x40
```

The decoder accepts polygons of any size, negative indices, vertex
colors, and the nonplanar quads that exporters write for curved
surfaces.

## Draw modes

A torus knot of 384 vertex-coloured quads at 900 ms in faces, wire,
both and points.

<!-- live: look model/turning-knot, look model/model -->

The first line writes the knot:

```sh
PYTHONPATH=tools/scenes python3 -c 'import write_documents; print(write_documents.knot_obj())' > knot.obj
build-model/model_view knot.obj --size 48x24 --draw points --time 900 --turn 0.6
```

[Spatial and 3D](../../docs/areas/spatial.md) describes the SDK side.
