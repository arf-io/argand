# catalog: the catalog command vocabulary over ArgandScene

The catalogue's screens are written in commands of their own, such as
`widget`, `text`, `window`, `emitter`, `field`, `camera` and `prompt`. Each
describes one thing on a screen of a fixed size, and a later command changes
only the fields it names. This directory adds those commands to an `ArgandScene`.
It uses the installed SDK, like the examples do; nothing here is part of the
SDK or installed with it. The art (formulas, palettes, glyph sets) stays in
`examples/`, reached through the named callbacks of
`examples/scene-json/streams/` or by compiling an example's sources where
they are. [Catalogue screens](../docs/areas/catalogue-screens.md)
describes what it draws and how it is tested.

## Layout

| Path | What |
|---|---|
| `vocabulary/op_tables.inc` | One pair of field tables per op (157): the fields a command takes and the fields its record keeps, with types, choices, defaults and help. Data, edited by hand. |
| `vocabulary/vocabulary.c` | The registry: every op registered under its name; records; the default screen ("the shell"); coverage. |
| `vocabulary/world.c` | Family-free ops: `resize`, `environment`, `camera`, and `emitter`, `field` and the seven weather style ops, drawn through the weather stream's formulas and checked against `studies.inc` (each identity's study commands, as data). |
| `scenes/` | Catalogue documents in this vocabulary: 46 `atlas-*` screens, 111 `effects-*` and 3 `projects-*`. |
| `vocabulary/glue/<family>.c` | Ops whose art lives in one example family (core, window, weather, sky, float); compiled inside that family. |
| `vocabulary/all.c`, `catalog.h` | What a host calls: the scene options of the catalog clock, registration, one command, the screen size. |
| `runner.c` | `catalog_run`, the replay runner. |
| `tests/flight.c` | `catalog_flight_test`: the flight's translation to an `ArgandFlightPlan` and the rules its check keeps. |
| `cmake/` | Family compilation with per-family symbol prefixes, so all families link into one program. |

## How the vocabulary works

- **Every op exists.** `catalog_register` registers all 157 ops. The value
  ops (`define`, `set`, `bind`, `trigger`, `schedule`, `batch`,
  `emit-intent`, `style-rule` and their removals) are the scene's own.
  Stock ops whose names the vocabulary reuses (`prompt`, `window`,
  `material`, `mesh`, `model-view`, `cell-art`, `reset`) are kept as
  `sdk.<name>`.
- **Nothing is ignored.** An op no glue implements fails with
  `op <name> not supported by the catalog vocabulary`. A field its
  implementation does not list fails with `<op>.<field>: field not
  supported by the catalog vocabulary`; so does a member of a JSON field
  (`catalog_members`). Unknown fields fail as `Unknown field`.
- **Records.** An object (widget 1, the environment) is a record element
  `old.<op>-<id>` (`old.<op>` for singletons) of op `catalog.<op>`,
  holding its fields merged over every command for it. Rollback,
  snapshots and restore cover records like any element. Names every
  element reserves (`enabled`, `material`, ...) are stored as
  `old.<name>`. The `old.` prefix is part of these element ids, which
  snapshots store. An
  implementation's `apply` reads records with `catalog_record` and writes
  the scene's element ops (`catalog_put`, `catalog_run`).
- **The shell** is the default screen, made on the first command:
  `shell.screen` (panel), `shell.layers`, `shell.world` (a layer view with
  the weather stream's environment and default starfield under the
  catalog camera), `shell.content` (widgets and other screen content),
  `shell.chrome` (prompt and header) and `shell.records`. It is emitted
  again from the `resize`, `environment` and `camera` records.
- **Host ops.** The `time` op is the host's advance: `catalog_command`
  turns it into `argand_scene_advance`.

## Adding an op

1. Write a `CatalogOp` in the glue of the family whose art it needs (or in
   a family-free file): `supported` lists the field paths it accepts
   (`"x y cursor.shape"`, or `"cursor.*"` for a whole JSON field it checks
   itself), `drives` names the scene ops and SDK functions it drives,
   `check` the validation beyond the field table, `apply` the translation,
   `realize` a record element's own mount when the record draws itself,
   and `fixed` the supported fields the example art accepts only at the
   value it was made for (checked by the op, counted apart in coverage).
2. `catalog_implement(scene, &op)` from the family's `catalog_register_<family>`.
3. Check it with `catalog_run --probe` and `catalog_run --coverage`, and run
   `node --test gallery/test/*.test.mjs`.

## Building and running

```sh
cmake -S . -B build && cmake --build build -j8 && cmake --install build --prefix "$PWD/install"
cmake -S catalog -B build-catalog -DCMAKE_PREFIX_PATH="$PWD/install" && cmake --build build-catalog -j8
./build-catalog/catalog_run catalog/scenes/atlas-material.json --time 1200000 --dump material.tsv
```

`catalog_run FILE --time US --dump out.tsv` replays one sequence (an array
of commands, or `{"seed", "timeUs", "commands", "actions"}`).
`catalog_run --probe` reads one command per line and prints `ok` or the
error. `catalog_run --coverage PATH` writes every op with its route and
supported fields.
