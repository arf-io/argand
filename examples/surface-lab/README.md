# Surface Lab

One float, one small patch of waves, and all the numbers behind them, one step at
a time. It draws the waterline, and beside it a rail on which `B` marks how high the float is. The
panel gives the time, the volume of water pushed aside and the heave. It uses
the simulation library, the ordinary panel and line plot, and a small
component of its own.

Build against an Argand prefix that contains the `simulation`
component. The same example is in `share/argand/examples/surface-lab`
in a release archive.

```sh
cmake -S examples/surface-lab -B build-surface-lab -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build-surface-lab
./build-surface-lab/surface_lab 0
./build-surface-lab/surface_lab 80
ctest --test-dir build-surface-lab --output-on-failure
```

The optional step count defaults to 80. Every step advances 10 ms of
caller-owned simulation time. Wave samples provide a tangent plane for
hull immersion. Buoyancy supplies the load for the body step. The
example presents one plain frame and can run in scripts or pipes.

The frame check verifies that the stock plot and custom marker change
as the model advances, and that removing the panel removes its rendered
children from the next published frame.
