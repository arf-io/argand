# Component packs: using one, writing one

Contents

- Pack or component
- Using a pack
- Limits that matter when placing many
- Writing a pack
- Checking a pack
- Shipping a pack with the SDK

The format and the `place` op are in [docs/PACKS.md](../../../docs/PACKS.md);
the validation is `src/scene_pack.c`. A small pack that runs is
[`examples/pack/`](../examples/pack/).

## Pack or component

A pack is scene commands: stock ops, their fields, page palette roles,
parameters and rules. It can do anything a scene document can do and
nothing more. Choose a pack when the thing is a **composition**: a label
over a bar, a checkbox that reveals a warning, a camera flight to drop on
a backdrop. Choose a component when it needs **new drawing or new
behaviour**: a shape no op draws, input no op handles, state that must be
kept between frames. If a composition needs one missing piece, write that
piece as a component (or a named look) and keep the rest a pack.

## Using a pack

```sh
build-scene/scene_json screen.json --pack packs/operations.json --time 2000 --dump out.cells
```

```json
{"op": "place", "pack": "operations", "component": "metric-tile", "id": "cpu", "parent": "page", "palette": "tidal"}
```

- From C: `argand_scene_register_pack(scene, bytes)` once, then `place`
  commands. Each binding has the same call (`register_pack` in Rust and
  Python, `RegisterPack` in Go, `registerPack` in TypeScript).
- `params` overrides the component's parameters; the rest take their
  defaults. `palette` is one of the nine page palettes; the component's
  colours are written as roles, so the same component re-themes.
- Every part gets an id beginning with the placed `id` and `-`
  (`cpu-bar`), so later commands can address and update a part, and
  `place` refuses an id already taken.
- `target` applies a component with `targets` to an element you already
  have instead of making one: the motion pack's flights merge a camera
  flight into a `backdrop`, `layer-view` or `model-view`.
- `argand_scene_expand(scene, request, writer)` returns the commands `place`
  would run without running them; the Studio uses it so every part stays
  editable.
- To see what a pack has: `--help-doc` with `--pack`, then read
  `packs[].components[]` (name, description, size, params, standalone,
  targets, rules).

## Limits that matter when placing many

Each pack rule becomes a scene trigger and values under `/pack/<id>/`. A
scene with stock options holds 32 triggers and 64 values
(`<argand/scene.h>`, `ArgandSceneOptions`: also 32 schedules, 64 undelivered
events, 4096 elements, 32 style rules, 256 resources). The Studio's
`--check-packs` reports the effect: one screen holds 14 of the 15
interaction components and refuses the next with "Rule capacity reached".
Raise them where you create the scene:

```c
ArgandSceneOptions options = {.triggers = 256, .values = 512};
argand_scene_create(NULL, &options, &scene);
```

Placing all 15 interaction components in one scene, stock options took
14 and refused the 15th ("Rule capacity reached: the scene holds
ArgandSceneOptions.triggers rules (stock 32)"); with the options above all 15
placed.

The pack format's own bounds (name length, 1 to 1024 components, sizes
up to 1000) are in docs/PACKS.md; registration reads a pack of up to
16 MiB (`scene.h`).

## Writing a pack

Start from a working document, then generalise it:

1. Make the composition as an ordinary scene document and render it.
2. Give the root element `"id": "$id"` and no `parent`; give every other
   part an id beginning `$id-` and a `parent` of `$id` or another part.
   Resources come before what names them.
3. Replace each colour with a role: `$ink`, `$deep`, `$raised`, `$line`,
   `$faint`, `$dim`, `$text`, `$bright`, `$a` to `$e`, `$good`, `$warn`,
   `$bad`, or `$role/hh` for alpha. Look at it in two palettes; a colour
   left as `#rrggbb` will not re-theme.
4. Turn what a user would change into `params` with a `default` and
   `help`, and write `"$(name)"` where it goes. Substitution keeps the
   parameter's type, so `"$(value)"` with 62 is the number 62. A number
   given to a string field is refused when placed (`text: String
   required`).
5. Interaction: `rules` (`when` an event of a `source` part, `do` `set`,
   `show`, `hide` or `focus` on a `target` part). A part listed in
   `hidden` is not made until a `show` rule makes it.
6. `preview` (`size`, `atUs`) says how a browser of packs shows it, and
   `size` is what the Studio gives the placed piece.

Substitution applies to string values only, never keys or text inside a
string, and any other string beginning with `$` is refused at
registration; write `$$` for a literal leading `$`.

The Studio writes a pack for you: select a piece, press Ctrl+S in its
sheet, and it is saved as a component of `my-components` in the library
(`packs/my-components.json`), colours as roles and ids as `$id`.

## Checking a pack

```sh
build-scene/scene_json DOC.json --pack my.pack.json --log log.json --dump out.cells
python3 tools/render/cells2png.py out.cells out.png
```

A pack that does not register makes the runner fail with the reason; a
`place` that fails shows in `log.json` as that step's error. Place every
component in at least two palettes and look at both.

The Studio's check places every component of every pack it knows in two
palettes, compares its frame with the `place` op's cell for cell, and
answers each rule's event in both. It reads the shipped packs and one
pack of yours: the file `packs/my-components.json` in its library. At
this commit `--library DIR` is applied after the check modes return
(`apps/studio/main.c`), so give the library by environment:

```sh
lib=$(mktemp -d) && mkdir -p "$lib/packs"
cp my.pack.json "$lib/packs/my-components.json"
ARGAND_STUDIO_LIBRARY="$lib" build-apps/studio/argand-studio --check-packs
```

With the example pack that printed `ok readouts labelled-level` and
`ok readouts alarm-switch` and "175 components in 7 packs ... 0 failed".

## Shipping a pack with the SDK

The shipped packs are generated: `tools/packs/make_packs.py` writes
`packs/*.json`, and the `packs_current` test runs it with `--check`, so a
hand edit to `packs/` fails. To add components, add them to the script
(it can take a Studio starter's fields by label) and run
`python3 tools/packs/make_packs.py`. Its assertions (unique names, at most
12 parts per component, no stray `$`) are the script's house rules, not
limits of the format.

A new shipped pack is listed in more than one place; at this commit:
`PACKS` in `make_packs.py`, `pack_names` in
`tests/consumer/scene_pack_shipped.c`, the `foreach(pack ...)` in
`apps/studio/CMakeLists.txt`, the `shipped[]` array in
`apps/studio/packs.c`, and the list of packs in `LLMs.md` ("six component
packs"). Then `ctest --test-dir build -R "scene_pack|packs_current"` (three
tests) and `ctest --test-dir build-apps -R studio_pack` (`studio_packs`,
`studio_pack_sheet`).
