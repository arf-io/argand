# Model Bench

A workbench with a model on it. You type notes beside a textured 3D mesh that you
can turn, raise and click. It uses only the installed headers, with the spatial and POSIX host
targets.

Build it against an installed SDK or an unpacked release archive.

```sh
cmake -S examples/model-bench -B build-model-bench -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build-model-bench
./build-model-bench/model_bench
```

For the copy in a release archive, point `-S` at
`share/argand/examples/model-bench` inside the prefix.

The editor starts focused. Type a note, then use Tab to reach the mesh.
Left and Right orbit the camera. Enter raises or lowers the mesh.
Click a covered cell to see its object and face IDs. Ctrl+Q exits.
In a cell-only monochrome terminal, `#` marks the covered mesh cells.
Use Tab, the arrows and Enter to operate that view.

The app paints a candidate raster during publication and uses the
previous raster for pointer events until the new frame commits. Its
resize callback updates the raster and restores eligible focus before
the host reads the next input batch. Geometry, bindings and selection
policy belong to the example.

Run the real-terminal check with a locally installed tmux.

```sh
python3 examples/model-bench/verify_terminal.py ./build-model-bench/model_bench
```
