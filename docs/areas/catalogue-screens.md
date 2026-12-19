# Catalogue screens

The Catalogue can show a hundred effects because each of its screens is a short
document. The catalog vocabulary they are written in is a second, flat command
language for a scene:
ops such as `widget`, `text`, `window`, `emitter`, `field`, `camera` and
`prompt` that each describe an object on a fixed default screen, with
partial updates merged into what earlier commands set. It lives in
[`catalog/`](../../catalog/README.md) as a consumer of the installed SDK.
Nothing in it is compiled into the SDK. Each op is translated into the
scene's own element ops and drawn by stock components with the examples'
formulas. The catalogue's three catalog families (46 screens, 111 effects
and 3 projects) are documents in this vocabulary.

The [Catalogue](../../gallery/README.md) plays all of them in a web page, with
their settings beside them.

## What it provides

- **157 ops**, registered with a field table each
  ([`op_tables.inc`](../../catalog/vocabulary/op_tables.inc)). In this
  build, 62 are translated by the catalog's glue, 13 are the scene's own
  value-layer ops under the same names (`define`, `set`, `bind`, `trigger`,
  `schedule`, `batch` and the rest), and 82 fail with
  `op NAME not supported by the catalog vocabulary`. A field an op does not
  list fails the same way, so nothing is silently dropped.
- **Records.** Each object (widget 1, the environment, window 3) is a
  record element holding its fields merged over every command for it, so
  rollback, snapshots and restore cover it like any element.
- **The default screen**, made on the first command: a screen panel, a
  world layer view with the environment and default starfield under the
  catalog camera, a content layer, a header and prompt, and the records.
- **Host ops.** The catalog `time` op is the host's advance:
  `catalog_command` turns it into `argand_scene_advance`.

The vocabulary uses one SDK addition of its own:
`argand_scene_context_element_count`, `argand_scene_context_element_at` and
`argand_scene_context_authored` in [`<argand/scene.h>`](../../include/argand/scene.h)
let a command op read what earlier commands authored on an element.

## Running a document

```sh
cmake -S . -B build && cmake --build build -j && cmake --install build --prefix "$PWD/install"
cmake -S catalog -B build-catalog -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-catalog -j
./build-catalog/catalog_run catalog/scenes/atlas-material.json --time 1200000 --dump material.tsv
./build-catalog/catalog_run catalog/scenes/effects-text-comet-stitch.json --time 900000
echo '{"op":"widget","id":1,"kind":"donut","x":4,"y":3,"width":28,"height":12}' | ./build-catalog/catalog_run --probe
```

`catalog_run FILE` replays a JSON array of commands, or a document with
`seed`, `timeUs`, `commands` and timed `actions`; `--probe` reads one
command per line and prints `ok` or the error; `--coverage PATH` writes
every op with its route and supported fields. In the Gallery page and the
Workshop the same documents play in the WebAssembly module, and an
`argand.project.v1` project opens in this vocabulary
([project format](../../gallery/PROJECT.md)).

## Tests

| Test | What it checks |
|---|---|
| `wasm-parity.test.mjs` ([`gallery/test`](../../gallery/test)) | Every catalogue entry with a check, catalog documents included, renders in the WebAssembly module exactly as `catalog_run` or the scene runner does natively, at each of its sample times |
| `terminal.test.mjs` | The terminal Gallery reaches each checked entry and its scene region equals the native runner's |
| `export.test.mjs`, `workshop.test.mjs` | The three `catalog-*.v1.json` projects open in the catalog vocabulary, compile to the command sequences in `catalog/scenes/projects-*.json`, export back to the same v1 bytes and export as TypeScript |
| `scene_layer` ([`tests/consumer/scene_layer.c`](../../tests/consumer/scene_layer.c)) | `authored()`: reads of authored fields merge across transactions, and a failing transaction that read the trial model leaves the snapshot unchanged |
| `catalog_flight` ([`catalog/tests/flight.c`](../../catalog/tests/flight.c)) | The flight's translation: one step of each kind with the extra yaw, pitch and roll, loops and `repeat` give the poses of the hand-written `ArgandFlightPlan`, bit for bit; and the rules the check keeps (step ranges, one plan, no second flight, no default-profile flight) |

Run them with `node tools/gallery/build.mjs native wasm pages` and then
`node --test gallery/test/*.test.mjs`. `catalog_flight` builds from the catalog's own
CMake project against an installed SDK:
`cmake -S catalog -B build-catalog -DCMAKE_PREFIX_PATH=<install> && cmake --build build-catalog --target catalog_flight_test && ctest --test-dir build-catalog`.
