# Camera and Sky

Take the stick and fly a camera through the SDK's skies, or write a flight plan
and let it fly for you. Barrel rolls are encouraged. You can look at any moment
of a flight. It is built on `<argand/camera_rig.h>`, `<argand/backdrop.h>`, `<argand/sky.h>` and
`<argand/window_background_warp.h>`.

The SDK supplies every look: the seven sky fields, the study and source
starfields, and the fifteen window backgrounds with the warp's starfield in
the workspace and observatory variants. This example composes them:

- `sky.c` chooses the sky for a name and sets the view: the sky's layers,
  its raster for the study stars, the previous camera for trails, or a
  window background (a blank cell matching its background under cell
  sampling) with the warp's starfield.
- `main.c` holds the six flight recipes and the command line.
- `poses.c` interprets pose scripts: lines that place a camera, drive a rig
  or a flight plan and print the composed pose.
- `source/look_math.c` is the example's camera math for eased flights and
  the pointer pick: the SDK's table sine and Newton root with a polynomial
  arc tangent.

```sh
cmake -S examples/camera-sky -B build-camera -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build-camera
./build-camera/camera_sky sky plasma --time 1200                 # an environment style
./build-camera/camera_sky sky stars --stars 450 --star-far 155 --flight eased --time 12000
./build-camera/camera_sky sky source --flight banked --time 4000 # the source stars in flight
./build-camera/camera_sky sky source --flight aerobatic --time 15000 # in the loop of a repeating plan
./build-camera/camera_sky sky app-tunnel --size 136x44 --app-sampling braille
./build-camera/camera_sky sky app-warp --size 136x44 --dump warp.tsv
./build-camera/camera_sky sky app-warp --size 136x44 --app-scene observatory --time 7000
./build-camera/camera_sky poses examples/camera-sky/scripts/rig-crane.pose
printf 'camera 0 0 0 -18 8 12\ncruise 14 28 12\ntime 1200000\nprint\n' | ./build-camera/camera_sky poses
```

Sky names: `solid linear plasma wave caustic contours` (the SDK's sky
fields), `stars` (solid under the study starfield), `source` (solid under
the source starfield), `app-STYLE` for the window backgrounds `linear
double-axis wave plasma caustics vortex contours aurora woven moire tunnel
diamond bilinear checker warp`. Flights: `cruise banked flat
climb-roll-dive eased aerobatic`; `aerobatic` repeats a pass of combined
manoeuvres (a climbing coordinated turn rolling twice, a barrel roll, a
loop and a descending turn) indefinitely. `--app-scene observatory` selects the window
backgrounds' observatory variant (bundled sine, stars peaking at 0.65, the
observatory starfield). `scripts/` holds 25 pose scripts covering
the rigs, actions, flights, path travel and pointer grabs. `--dump` writes
`x y scalar fg bg` per cell. The pose script prints the composed and
carrier pose (position, yaw, pitch, roll) at each `print`; its commands
are listed at the top of `poses.c`.

[Camera and backdrops](../../docs/areas/camera.md) describes the SDK side.
