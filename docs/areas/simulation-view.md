# Simulation view

A waterfall, a pool for it to fill and a float that bobs on it can all be one
part of your screen. The simulation view is a stock component that holds a whole
surface simulation as data: a mesh of surfaces, flows, volumes, sinks, sprays,
floating bodies, weather emitters with colliders and endings, a floor, a
deposit store and a camera. It steps at a fixed rate on the tree's clock
and draws through a layer raster. It can be redefined while it runs,
keeping state by id, and its whole running state can be captured and
restored. In a scene document it is the `simulation-view` element.

<!-- live: look water -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/simulation_view.h>`](../../include/argand/simulation_view.h) | The data records (`ArgandSimulationOptions`, `ArgandSimSurface`, `ArgandSimFlow`, `ArgandSimSink`, `ArgandSimBody`, `ArgandSimEmitter`, `ArgandSimFloor`, `ArgandSimCamera`); `argand_simulation_create`, `_set`, `_set_at`, `_advance`, `_draw`, `_capture`, `_restore`; queries for surfaces, bodies, flows, sinks, particles and deposits; stock painters (`argand_simulation_paint_particle`, `_deposit`, `_tile`, `_body`, `_floor`); the node: `argand_simulation_view_mount`, `_set`, `_set_at`, `_get` |
| [`<argand/deposit.h>`](../../include/argand/deposit.h) | `ArgandDeposits`, the one deposit store the view and stepped emitters share |
| [`<argand/scene_simulation.h>`](../../include/argand/scene_simulation.h) | `argand_scene_register_simulation`: the `simulation-view` element, with snapshot save and load |

## Options

- **Steps.** 120 steps a second by default; the view advances to the
  tree's time, whole or in pieces, with the same result. When nothing
  flies, floats, foams, dries or cools and no birth, ending or expiry is
  due, the steps up to the next of those are passed over together, so a
  view that has come to rest can be left for years or jump over them. A
  view with floating bodies, foam, or an emitter that never ends runs every
  step of a jump, 10.4 million for a day: in the example scenes that is
  from 5 microseconds a step (`surface-flow`) to 4 milliseconds
  (`surface-foam`), a minute to many hours for a day passed over at once,
  also when the view is added to a scene that is a day old. An emitter by `rate` stops after a thousand million
  births.
- **How many.** `ArgandSimLimits`, and `limits` in a scene, say the most of
  everything, and zero is the stock value: 64 bodies, 128 rates of a flow, a
  hull of 128 corners and 252 triangles. Want a whole regatta? Ask for it.
  Balls are nearly free: 138 of them bobbing on a pool of 1,800 triangles took
  us 3 milliseconds a step. The water is lifted once for everyone, and then
  each ball looks for the triangle under it. A hull is measured exactly, to the last bit, and that has a price
  for each one: with some twenty triangles of water under it, 4 milliseconds a
  step for a box of 8 corners and 23 for a drum of 128. For 60 frames a second
  keep hulls few and simple, make the water under them coarse, or lower
  `steps_per_second`.
- **Redefinition.** `argand_simulation_set` replaces the definition and keeps
  every element whose id is unchanged; `argand_simulation_set_at` schedules the
  change for a later time.
- **Formulas.** Painters, the particle program, the wave trigonometry and
  the random source are callbacks; in a scene they are named callbacks
  (`camera-math`, `particle-random`, `simulation-painters`,
  `simulation-emitter`).
- **Captures.** `argand_simulation_capture` writes the running state;
  `argand_simulation_restore` refuses a capture that is corrupt or from another
  definition and leaves the view unchanged.

## The example and a resume across processes

[`examples/surface-flow-float`](../../examples/surface-flow-float/README.md)
describes every scene as an `ArgandSimulationOptions` record. `--element`
writes the scene as a `simulation-view` element instead of drawing it:

```sh
./build-float/surface_flow_float channel --element channel.json
```

`examples/scene-json/resume/simulation-full.json` redefines the surface
scene at 2 s, removing emitters while their deposits stay. A run stopped
at 2.5 s and resumed in a new process gives the same frame at 4 s as a run
that went straight there:

```sh
R=./build-scene/scene_json_float D=examples/scene-json/resume
$R $D/simulation-full.json --time 2500 --snapshot snap.json      # 137,078 bytes
echo '{"size":[160,52],"steps":[]}' > empty.json
$R empty.json --restore snap.json --time 4000 --dump resumed.tsv --info resumed.json
$R $D/simulation-full.json --time 4000 --dump straight.tsv --info straight.json
cmp resumed.tsv straight.tsv && cmp resumed.json straight.json && echo identical
```

## Tests

| Test | What it checks |
|---|---|
| `simulation_view` ([`tests/consumer/simulation_view.c`](../../tests/consumer/simulation_view.c)) | Two views in one tree drawing as they do alone; one advance equal to many; steps with nothing to do passed over without changing the result, over ten years; redefinition keeping state by id and timed redefinition landing at its time; captures restoring exactly and refusing corrupt ones; programs and hooks; history that cannot be rewritten; a full particle pool |
| `scene_layer` ([`tests/consumer/scene_layer.c`](../../tests/consumer/scene_layer.c)) | A scene transaction that fails after realizing a simulation view leaves the frame and snapshot byte-identical |
| `deposits`, `particle_tiles`, `particle_program` | The deposit store: caps, tiles, slots, retention, the expiry hook, captures |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | The seven `surface-*.json` documents render the same cells as `surface_flow_float` at 0.5, 1.5 and 3 s |
