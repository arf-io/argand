# Camera and backdrops

A starfield becomes a good deal more exciting once you are flying through it.
Camera rigs turn the keys and the pointer into an orbit, head, dolly, crane,
chase or spacecraft camera. Flight plans fly the camera for you, through cruises,
turns, climbs, dives, rolls and orbits, on a clock that your program hands over,
so the same flight can be flown again exactly. Backdrops are ordered layers of fields and starfields drawn under or into a scene, as a
frame, over a depth canvas, into a layer raster, or as a mounted
component. The SDK has seven stock sky fields and two stock starfields by
name, and the fifteen window backgrounds with the warp's starfield fly as
backdrop layers too; any field, star or look can also be the caller's own
formula. Flight recipes are the caller's;
[`examples/camera-sky`](../../examples/camera-sky/README.md) composes all of
these.

<!-- live: look camera-flight/barrel-roll, look camera-flight/slalom, look stars/oblique-sky, look background/caustic-sky -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/camera_rig.h>`](../../include/argand/camera_rig.h) | `ArgandCameraPose` and its basis; rigs (`argand_camera_rig_init`, `_axes`, `_input`, `_set_crane`, `_attach`, `_compose`); actions (`argand_camera_turn`, `_move`, `_dolly`, `_fit`); damping and inertia (`argand_camera_pose_damp`, `argand_camera_inertia_step`); flight (`argand_flight_pose`, `argand_flight_duration`, `argand_flight_manual`, `argand_flight_path_pose`); `argand_camera_pointer_point` |
| [`<argand/backdrop.h>`](../../include/argand/backdrop.h) | `argand_backdrop_render`, `argand_backdrop_render_over` (over a scene canvas), `argand_backdrop_mount` and `argand_backdrop_set` (a component on the tree clock), `argand_backdrop_project`, `argand_star_hash` |
| [`<argand/sky.h>`](../../include/argand/sky.h) | Stock skies: seven fields (`solid linear plasma wave caustic contours haze`) and the study and source starfields as backdrop layers (`argand_sky_count`, `_info`, `_find`, `_create`, `_layers`), every formula a public callback (`argand_sky_field_scalar`, `_color`, `_contrast`, `argand_sky_study_star`, `_look`, `_project`, `argand_sky_source_star`, `_look`) |
| [`<argand/window_background_warp.h>`](../../include/argand/window_background_warp.h) | A window background (`<argand/window_background.h>`) as a backdrop paint layer with the warp's starfield, or the observatory starfield for the observatory variant |
| [`<argand/numeric.h>`](../../include/argand/numeric.h) | `ArgandMath`: the trigonometry and square root a rig, flight or backdrop uses |

## Options

- **Rigs.** Kind and mode, three input axes each mapped to an action with
  inversion, sensitivity or disabling, pan scale, head mount, crane pivot
  and boom, chase offset and free aim, an anchor, pitch and distance limits,
  and a post-process callback.
- **Flight plans.** Steps of cruise, turn, climb, dive, roll and orbit,
  each with approach, aim, growth and bob as data. Any step can also
  change yaw, pitch and roll together (`yaw`, `pitch`, `roll`): a climbing
  coordinated turn with a 720 degree roll is one step, and a pitch past
  the vertical flies a loop. On an orbit step they turn the view away from
  the target. Constant-rate profiles integrate exactly; eased profiles take
  any `ArgandEasing`. With `repeat` the steps play again from the pose they
  reached, indefinitely, each pass the first moved by the motion it made,
  the pose at any time composed in closed form from the first pass. A look overlay and pitch clamps apply
  on top. `argand_flight_path_pose` follows a spatial path with tangent
  heading and bank. [Scripted flight contract](../CONTRACTS.md#scripted-flight)
- **Field layers.** Scalar and colour callbacks sampled at cell, half,
  vertical or braille resolution, with an optional dither threshold and a
  contrast callback for the braille classifier.
- **Starfields.** A lattice with sphere or capped-cube culling, or a list;
  generator, look, projection and visibility callbacks; glyph marks with
  trails from an earlier camera or a moving star, or dot marks written as
  tagged fragments into an `ArgandLayerRaster`. A look writes its marks into
  storage the draw hands it, as many as the starfield's `mark_capacity`
  (zero: four; scene `markCapacity`).
- **The stock look as data.** `ArgandStarStyle` gives a starfield without a
  look callback its color, a palette picked by each star's hue, a peak
  color, a glyph, an alpha, a trail strength and a twinkle.
- **Twinkle.** `ArgandTwinkle` varies a light's brightness as a sine, a brief
  pulse or an attack-and-decay envelope, with a period and a phase per
  light. It applies to the stock look and scales a custom one;
  `argand_twinkle_level` is the function behind it.
- **Twinkling cells.** A cell layer without a callback draws `ArgandCellStars`:
  a flat sky fixed to the screen, with density, glyphs, palette and
  twinkle as data. `argand_cell_stars_sample` gives the same star to any
  other painter.
- **Drift.** `ArgandStarDrift` carries every star along a velocity under a
  still camera and wraps the field around it, with a streak from where
  the star was `trail_us` earlier.
- **Stock skies.** `argand_sky_create` takes a field name and an
  `ArgandSkyOptions` record (zero is stock: background `#111018`, hybrid
  sampling, seed 2030, no stars). The study starfield is braille dots on a
  50-unit lattice, OKLCH colored, exposed by distance, twinkling and
  haloed; the source starfield is glyphs on an 80-unit lattice, brighter
  and larger as they near, with trails behind a moving camera. Their looks
  are formulas, not `ArgandStarStyle` data, because a star's color comes from
  its own luminance and hue and its mark from its distance. Replace any of
  the callbacks in the layers `argand_sky_layers` returns to change one
  formula.
- **Window backgrounds as a sky.** `argand_window_background_warp` gives a
  window background as a paint layer and, for the `warp` style, its
  starfield. The observatory variant (`ArgandWindowBackgroundOptions.variant`)
  draws with the bundled sine, lets stars peak at 0.65 and flies the
  observatory starfield; `cell_ink` chooses a blank cell's foreground under
  cell sampling.
- **A camera that flies.** A view with a `flight` samples its plan at
  every render, and at `exposure_us` earlier for trails, so a mounted
  backdrop flies without per-frame work by the application. With no
  cadence given, a backdrop that flies or twinkles repaints 30 times a
  second, and reduced motion holds it where it was. In a scene document a
  `model-view` flies the same plan through a mesh
  ([spatial](spatial.md#options)).

## The example

`examples/camera-sky` composes the SDK's seven sky fields, the study
starfield, the source starfield and the fifteen window backgrounds (in both
variants) into skies on its command line, flies them along its six flight
recipes, and runs pose scripts through the rigs and flight plans. Its
camera math (table sine, a polynomial arc tangent and a Newton root) is
its own.

```sh
cmake -S examples/camera-sky -B build-sky -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-sky
./build-sky/camera_sky sky plasma --time 1200
./build-sky/camera_sky sky stars --stars 450 --star-far 155 --flight eased --time 12000
./build-sky/camera_sky sky source --flight aerobatic --time 15000
./build-sky/camera_sky sky app-tunnel --size 136x44 --app-sampling braille
./build-sky/camera_sky poses examples/camera-sky/scripts/rig-crane.pose
printf 'camera 0 0 0 -18 8 12\ncruise 14 28 12\ntime 1200000\nprint\n' | ./build-sky/camera_sky poses
```

Sky names are `solid linear plasma wave caustic contours`, `stars`,
`source` and `app-` followed by one of `linear double-axis wave plasma
caustics vortex contours aurora woven moire tunnel diamond bilinear
checker warp`. Flights are `cruise banked flat climb-roll-dive eased
aerobatic`; `aerobatic` repeats combined manoeuvres, a loop among them.
`examples/scene-json/scenes/sky-source-aerobatic-stock.json` is the same
flight as a scene document:
`./build-scene/scene_json examples/scene-json/scenes/sky-source-aerobatic-stock.json --time 15000 --dump out.cells`.
[`scripts/`](../../examples/camera-sky/scripts) holds 25 pose scripts; the
script language is described at the top of
[`poses.c`](../../examples/camera-sky/poses.c).

## Tests

| Test | What it checks |
|---|---|
| `camera_rig` ([`tests/consumer/camera_rig.c`](../../tests/consumer/camera_rig.c)) | Rigs, actions, damping, inertia, flight plans, path flight and pointer picking; combined steps against a helix, a 720 degree roll in a climbing coordinated turn and a loop; repeating plans against every pass played in turn, over 2,000 passes |
| `camera_flight_golden` ([`tests/consumer/camera_flight_golden.c`](../../tests/consumer/camera_flight_golden.c)) | 16 flight plans of every kind at 26 times give the poses recorded from the release before combined manoeuvres, bit for bit |
| `backdrop` ([`tests/consumer/backdrop.c`](../../tests/consumer/backdrop.c)) | Field and starfield layers, drawing over a scene canvas and into a layer raster |
| `backdrop_view` ([`tests/consumer/backdrop_view.c`](../../tests/consumer/backdrop_view.c)) | The mounted backdrop on the tree clock |
| `sky_motion` ([`tests/consumer/sky_motion.c`](../../tests/consumer/sky_motion.c)) | Twinkle levels, the stock look as data, twinkling cells, a flight that plays with trails, drift, mounted and from a scene document; a document's repeating flight of combined steps across its seams |
| `sky` ([`tests/consumer/sky.c`](../../tests/consumer/sky.c)) | Every sky field and starfield by name, motion, options and refusals, replaceable formulas, the window background's observatory variant and cell ink, and a layer's `sky` field drawing the C calls' frames |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `sky-stars.json` and `sky-flight.json` (the example's callbacks), and `sky-stars-stock.json`, `sky-caustic-braille-stock.json`, `sky-source-flight-stock.json`, `sky-source-aerobatic-stock.json`, `sky-app-warp-cell-observatory.json` and `sky-app-aurora-braille-windows.json` (stock fields) render the same cells as the `camera_sky sky` commands they describe |
