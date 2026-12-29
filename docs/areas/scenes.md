# Declarative scenes

A scene builds and changes a whole component tree from JSON commands, so a screen
can be a file that you open, edit and send to a friend. It owns the tree, a store of typed values, expressions, conditions,
triggers, schedules, delivered events and a table of elements; every
element is a node of a stock or registered component. One document plays
the same from C, Rust, Go, Python and TypeScript, and a running scene can
be snapshotted and restored in another process. The full reference is
[Scene documents](../SCENE.md).

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/scene.h>`](../../include/argand/scene.h) | `argand_scene_create`, `argand_scene_command` (one object or an array, as one transaction), `argand_scene_advance`, `argand_scene_next_update` (when that is needed next, for a host that sleeps in between), `argand_scene_render`, `argand_scene_dispatch`, `argand_scene_info`, `argand_scene_help`, `argand_scene_blank` (parts that nobody sees), `argand_scene_snapshot`, `argand_scene_restore`; `argand_scene_register_stock` and `argand_scene_register` for your own ops |
| [`<argand/scene_spatial.h>`](../../include/argand/scene_spatial.h), [`<argand/scene_graph.h>`](../../include/argand/scene_graph.h), [`<argand/scene_simulation.h>`](../../include/argand/scene_simulation.h) | Model views, 3D graphs, backdrops and layer views; the graph view; the simulation view |
| [`<argand/scene_feed.h>`](../../include/argand/scene_feed.h) | Live data described as data: `argand_scene_feeds_create` reads a list of sources (walk, series, bars, clock, counter, cycle, log, messages, follow), each naming the element and option it writes, and `argand_scene_feeds_run` sends what is due before each advance. The library reads no clock: the clock source shows the time the options give plus the scene's time |
| [`<argand/scene_project.h>`](../../include/argand/scene_project.h) | A program of several screens from one document: `argand_scene_project_create`, `argand_scene_project_advance`, `argand_scene_project_render`, the values, events and answers a program hands over, and `argand_scene_project_next_event` for what happened. [Projects](../PROJECTS.md) is the guide |
| [`<argand/json.h>`](../../include/argand/json.h) | A strict, bounded JSON reader and writer with exact number conversion, used on its own or by the scene |
| [`<argand/expression.h>`](../../include/argand/expression.h) | `ArgandStore`, the numeric and data expression languages, and Schmitt-trigger conditions |

## Options

- **Elements.** One op per stock component, with fields that mirror its
  options record. A later command with the same `id` updates the node
  through its setter, keeping focus and pressed state.
- **Values.** `define`, `set`, `bind`, `trigger`, `schedule`, `batch`,
  `emit-intent` and their removals. Any element field may be an
  expression.
- **Resources.** Art, fonts, palettes, paints, materials, frames, meshes and
  images, with dependencies; a resource in use cannot be removed.
- **Callbacks.** Formulas stay in C: a host registers named callbacks with
  per-use parameters, and a document refers to them by name.
- **Advance.** All or nothing by default; `ArgandSceneOptions.advance_chunk_steps`
  commits the advance in chunks. A scene may run for 285 years (2^53 - 1
  microseconds), and a jump over a long time costs what changes in it, not
  its steps ([Values, rules and the clock](../SCENE.md#values-rules-and-the-clock)).

## The example

`examples/scene-json` is a runner that plays a document and renders or
dumps it. One source is built five times, once per family of example
formulas it links: `scene_json`, `scene_json_window`, `scene_json_sky`,
`scene_json_weather` and `scene_json_float`.

```sh
cmake -S examples/scene-json -B build-scene -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-scene
./build-scene/scene_json examples/scene-json/widgets/donut-active.json
./build-scene/scene_json examples/scene-json/scenes/status-modes.json --time 900 --dump-style lead --dump status.tsv
./build-scene/scene_json_sky examples/scene-json/scenes/sky-flight.json --time 6000
```

[`widgets/`](../../examples/scene-json/widgets) holds 38 widget documents,
[`scenes/`](../../examples/scene-json/scenes) 52 documents that each
describe one of the C examples, and [`resume/`](../../examples/scene-json/resume)
a snapshot and resume across processes:

```sh
./build-scene/scene_json examples/scene-json/resume/part1.json --time 150 --snapshot snap.json
./build-scene/scene_json examples/scene-json/resume/part2.json --restore snap.json --time 500 --dump resumed.tsv
./build-scene/scene_json examples/scene-json/resume/full.json --time 500 --dump straight.tsv
cmp resumed.tsv straight.tsv && echo identical
```

While you write a document, `scene_json --watch FILE` shows it in the terminal
and takes it again with each save, and `scene_json --test FILE` presses, types
and looks without one: [Watch and test a screen](scene-tests.md).

## Tests

| Test | What it checks |
|---|---|
| `json` ([`tests/consumer/json.c`](../../tests/consumer/json.c)) | Rejected documents and bytes, exact decimal conversion, number formatting |
| `expression` ([`tests/consumer/expression.c`](../../tests/consumer/expression.c)) | The value store, expressions, conditions and payload paths |
| `scene` ([`tests/consumer/scene.c`](../../tests/consumer/scene.c)) | Rollback of failed commands, hostile JSON, op overrides, snapshots restored into a fresh scene |
| `scene_layer` ([`tests/consumer/scene_layer.c`](../../tests/consumer/scene_layer.c)) | Setters, tuples, resources, reset, chunked advance, pointer states, editor snapshots and keys, host intents, callback instances, focus rollback, reading authored fields |
| `scene_motion`, `scene_mix_choices` | Keyframe tracks and waves moving element fields on the scene clock; every mix and flatten name rendered and checked against the rule it names |
| `scene_feed` ([`tests/consumer/scene_feed.c`](../../tests/consumer/scene_feed.c)) | Every live-data source, `follow` reading a checkbox, the clock in a given zone, restarting when time goes back, refused lists, and the three stock formulas |
| `scene_project` ([`tests/consumer/scene_project.c`](../../tests/consumer/scene_project.c)) | Several screens: refused documents, shared data, events and rules, every kind of move, what is kept, sources and their mistakes, tables, a hundred thousand events nobody fetches, and memory that runs out |
| `scene_long_run` ([`tests/consumer/scene_long_run.c`](../../tests/consumer/scene_long_run.c)) | A dashboard with waves, a track, a feed and rules drawing the same cells on day 1, 400 and 3650 as on its first; saving and restoring there; the last scene time and what is refused after it; formulas that read the clock; a jump in chunks; a feed after a pause |
| `scene_vocabulary` ([`tests/consumer/scene_vocabulary.c`](../../tests/consumer/scene_vocabulary.c)) | Every public mount function has an op, and help lists every op and field |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | The 38 widget documents against `widget_sheet` and the 52 scene documents against their C examples, cell by cell |

`check_documents.py --build` configures and builds the examples and
runners it needs against `install/`; without it they are expected in
`build-*` directories. Its last run here: 52 of 52 scene documents
identical, and 38 of 38 widget documents identical.
`write_documents.py` writes the scene documents that carry generated data
(meshes, fonts, textures) from the examples' own data.
