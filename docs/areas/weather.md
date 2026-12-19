# Weather, particles and fields

Ask for `snowglobe` and it snows. The SDK has 28 weathers that you call by name,
and underneath them is everything you need to make the twenty-ninth.

Particle emitters run either analytically (a particle's state is a
function of time) or as a fixed-step simulation with birth, spawn and
integrate callbacks. Settled particles become deposits, and deposits can
merge into tiles and be released again. Optical fields (ripple trains
and analytic waves) can be sampled for motion or colour or drawn into
cell backgrounds. Cell layers paint glyphs, tints, braille dots and lines
over a resolved frame. On these the SDK gives 28 stock weathers by name,
such as `rain-threads` or `snowglobe`, 4 surface fields and electrical arcs
([`<argand/weather.h>`](../../include/argand/weather.h)), each drawn by a
layer view and selectable from a scene document;
[`examples/weather-catalog`](../../examples/weather-catalog/main.c) shows each
in a study screen.

<!-- live: look weather/pearl-bloom, look weather/starburst, look weather/autumn-drift, look weather/snow-globe -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/particle.h>`](../../include/argand/particle.h) | `argand_particle_emitter_create`, `_sample` (analytic), `_advance` and `_states` (stepped), `_paint`, `_draw`, `_reemit`, `_insert`, `_remove`, `_restore`; `argand_particle_view_mount` |
| [`<argand/particle_effect.h>`](../../include/argand/particle_effect.h) | Ready recipes (`ARGAND_PARTICLE_RECIPE_BURST`, `_NOVA`, `_GLITTER`, `_RAIN`, `_SNOW`, `_EMBERS`, `_LEAVES`, `_SPARKS`, `_FIREWORK`) and `argand_particle_effect_mount` |
| [`<argand/deposit.h>`](../../include/argand/deposit.h) | `ArgandDeposits`: per-surface caps, tiles merged by key, retention and fade, captures |
| [`<argand/field.h>`](../../include/argand/field.h) | `argand_field_sample`, `argand_field_color`, `argand_field_draw`, `argand_ripple_field_default`, `argand_wave_field_default` |
| [`<argand/cell_layer.h>`](../../include/argand/cell_layer.h) | `ArgandCellLayer`: `argand_cell_layer_glyph`, `_tint`, `_dot`, `_line`, `_fill`, keyed tile compositing with `argand_cell_layer_composite` |
| [`<argand/numeric.h>`](../../include/argand/numeric.h) | Deterministic numerics: `argand_hash32`, table and series sine and cosine, series powers, a Newton square root |
| [`<argand/weather.h>`](../../include/argand/weather.h) (spatial) | Stock weathers: `argand_weather_count`, `_info`, `_find`, `_create`, `_draw` and `_paint` (layer view stages), `_layer`, `_simulate`, `_emitter`, `_deposits`, `_draw_tiles`, `_set_camera`, `_view`; surface fields: `argand_surface_field_stock`, `_blend`, `_paint`, `_live`, `_center`; `argand_weather_arc_draw`; the view's camera and projection |

Contracts: [particle emission and trails](../CONTRACTS.md#seeded-particle-emission-motion-and-trails),
[deposits](../CONTRACTS.md#deposits-tiles-and-re-emission),
[visual recipes](../CONTRACTS.md#visual-particle-recipes-and-branches),
[optical fields](../CONTRACTS.md#optical-fields-ripple-trains-and-analytic-waves),
[stock weather](../CONTRACTS.md#stock-weathers-surface-fields-and-electrical-arcs).

## Stock weathers

| Kind | Weathers |
|---|---|
| Painted, at the emitter | `hearth-spray`, `branchlight`, `chrysanthemum`, `wire-rain`, `pearl-flurry`, `fractured-sun`, `livewire`, `copper-cinders`, `slantfall`, `crystalline-drift`, `rain-threads`, `snow-dust`, `lantern-motes`, `pinfire`, `corona-flare`, `pearl-bloom` |
| Painted, projected from the emitter's space | `starburst`, `forked-voltage`, `solar-cinders`, `leaf-ribbon`, `storm-volume`, `snowfall-volume`, `ejecta-shell`, `pressure-shell` (a ripple on an oriented plane), `thermal-cinders`, `autumn-drift` |
| Stepped (simulated at 120 steps a second) | `silver-squall` (rain that splashes), `snowglobe` (snow that settles, merges into floor tiles and can be released again) |

Each takes a seed and the parameters its `ArgandWeatherInfo.parameters` lists
(duration, speed, intensity, width, gravity, scale, opacity, strength,
count, rings; for stepped weathers the lifetimes, running time, birth
velocity, drag, the floor's deposits, a re-emission and the settled ink),
and refuses the others. Every weather takes a camera, a viewport, a
repeating clock and its 360 inks. The camera is a pinhole over the cell
grid; the stock is the study camera at (24, 16, 36), yaw -33, pitch -12.

The surface fields `silk-tide`, `satin-rings`, `opal-fronts` and
`interference-tide` are records: `argand_surface_field_stock` fills one in a
mode, band and optics fields mix into a raster's samples
(`argand_surface_field_blend`) and painted fields paint on cells
(`argand_surface_field_paint`).

In a scene document, a `layer-view` draw or paint item takes `weather` and
`weatherOptions`, or `surfaceField` and `surfaceFieldOptions`, in place of a
`formula`:

```json
{"op": "layer-view", "id": "sky", "background": "#111018",
 "draws": [{"weather": "snowglobe", "weatherOptions": {"repeatUs": 6000000}}],
 "paints": [{"weather": "chrysanthemum", "weatherOptions": {"emitter": [0, 8, 0], "repeatUs": 3000000}},
            {"surfaceField": "silk-tide", "surfaceFieldOptions": {"x": 50, "y": 20}}],
 "frameUs": 16666}
```

A painted weather goes in `paints` and a stepped one in `draws`. In the other
list the command is accepted and the weather draws nothing, so look there first
when the sky stays empty. Most weathers come from one place in the world, so
give them an `emitter` and a `camera` that looks at it.

Argand Stage's WEATHER group has six starters built this way.

## Options

- **Stepping.** `ArgandParticleStepping` sets the step rate and fixed-point
  quantum and holds the deposit store. `ArgandParticleProgram` supplies
  `evaluate`, `emit` and `paint`, and for stepped emitters `birth`, `spawn`,
  `integrate`, `settle` and `reemit`; `ArgandParticleRandom`
  chooses the random source.
- **Deposits.** A settled particle is kept as a deposit up to a cap, then
  merged into a tile by a key the caller names. `argand_particle_emitter_reemit`
  releases particles from a tile.
- **Fields.** Ripple trains with speed, width, strength and lifetime;
  analytic waves; a falloff and palette for colour.
- **Cell layers.** Glyph stamps over the flattened cell, tints, braille dots
  and lines, and tiles with separate glyph and background weights, all
  under the mix rules of `<argand/mix.h>`.

## The example

`examples/weather-catalog` draws each stock weather and surface field on a
100 × 40 study screen: a solid background with the default starfield, the
weather in the same layer raster, and a header and prompt drawn by stock
components. Its electrical studies are trees of SDK arcs, and its atlas
screens compose the floor guide, leaves drawn from a stepped weather's
particles and deposits (with the settled ink as a hook), and band fields.

```sh
cmake -S examples/weather-catalog -B build-weather -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-weather
./build-weather/weather_catalog --list
./build-weather/weather_catalog weather/rain-threads --time 2.4
./build-weather/weather_catalog weather/snowglobe --time 16 --particles states.tsv
./build-weather/weather_catalog surface-field/silk-tide --time 1.2 --dump field.tsv
```

`--list` prints the 40 names: 28 `weather/` identities, 4 `surface-field/`
fields, 5 `electrical/` studies and 3 `atlas/` screens.

## Tests

| Test | What it checks |
|---|---|
| `particles` ([`tests/consumer/particles.c`](../../tests/consumer/particles.c)) | Schedules and motion, seeding, limits, the mounted view, dropped births, allocation and exact motion boundaries |
| `particle_program` ([`tests/consumer/particle_program.c`](../../tests/consumer/particle_program.c)) | Births and stepped programs |
| `particle_tiles` ([`tests/consumer/particle_tiles.c`](../../tests/consumer/particle_tiles.c)) | Merging by key, the deposit cap, refusal, re-emission and captures |
| `particle_effects` ([`tests/consumer/particle_effects.c`](../../tests/consumer/particle_effects.c)) | Radial and sway motion, glitter and the recipes, the mounted effect, branch timing and drawing |
| `deposits` ([`tests/consumer/deposits.c`](../../tests/consumer/deposits.c)) | Caps, slots, piles and captures |
| `fields` ([`tests/consumer/fields.c`](../../tests/consumer/fields.c)) | Optical falloff, the ripple clock and precision, wave precision, palettes and paint |
| `cell_layer` ([`tests/consumer/cell_layer.c`](../../tests/consumer/cell_layer.c)) | Numerics, mixing, painting and fields on a cell layer |
| `weather` ([`tests/consumer/weather.c`](../../tests/consumer/weather.c)) | Every name resolves; every weather draws during its run and ends in its final state; every listed parameter changes frames; bad and unlisted options are refused; wrapped stages, inks, the repeating clock, the camera and the stepped simulation; surface fields in every mode; arcs; the layer-view items against the C calls |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `weather-rain-threads.json`, `weather-snowglobe.json`, `surface-field-silk-tide.json` and the four `-stock` documents (the layer view's `weather` and `surfaceField` items) against `weather_catalog` at 0.6, 1.2 and 2.4 s |
