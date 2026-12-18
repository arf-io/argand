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
  defaults. `parts` changes any field of any part, whether or not the
  author made it a parameter: `"parts": {"$id-bar": {"filled":
  {"foreground": "$c"}}}`. Objects merge member by member; anything else
  replaces the value. `palette` is one of the nine page palettes; the component's
  colours are written as roles, so the same component re-themes.
- Every part gets an id beginning with the placed `id` and `-`
  (`cpu-bar`), so later commands can address and update a part, and
  `place` refuses an id already taken.
- `target` applies a component with `targets` to an element you already
  have instead of making one: the motion pack's flights merge a camera
  flight into a `backdrop`, `layer-view` or `model-view`.
- `argand_scene_expand(scene, request, writer)` returns the commands `place`
  would run without running them; Argand Stage uses it so every part stays
  editable. With `"origins": true` it also says, for every field of every
  part, who set it: `"here"` (the request's `parts`) or the component of the
  chain that did, as `pack/component`.
- To see what a pack has: `--help-doc` with `--pack`, then read
  `packs[].components[]` (name, description, size, params, standalone,
  targets, rules).

## Limits that matter when placing many

Each pack rule becomes a scene trigger and values under `/pack/<id>/`. A
scene with stock options holds 32 triggers and 64 values
(`<argand/scene.h>`, `ArgandSceneOptions`: also 32 schedules, 64 undelivered
events, 4096 elements, 32 style rules, 256 resources). Argand Stage's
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

A pack's own bounds are the scene's too, in `ArgandSceneOptions.packs`
(`ArgandPackLimits`), each zero meaning its stock value: a document of
16 MiB, 1024 components, sizes up to 1000 columns and rows, a chain of 64
components made one from another, and names of 255 bytes. A pack past one
is refused by name.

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
   `size` is what Argand Stage gives the placed piece.

Substitution applies to string values only, never keys or text inside a
string, and any other string beginning with `$` is refused at
registration; write `$$` for a literal leading `$`.

### A component made from another

In a pack of `"format": "argand.pack.v2"` a component can name a `base`
and say only what differs; a mend in the base reaches every component made
from it:

```json
{"name": "memory-gauge", "title": "Memory gauge", "description": "The gauge in the third accent.",
 "base": {"pack": "operations", "component": "cpu-gauge"},
 "params": {"label": {"default": "MEMORY"}},
 "parts": {"$id-bar": {"filled": {"foreground": "$c"}}}}
```

`parts` changes the base's parts (`null` takes the base's value back),
`commands` adds parts, and `without` leaves parts of the base out. A base
whose pack is not registered yet makes the component wait, and one that no
longer fits marks it broken; `help` says which, and what was placed stays.
docs/PACKS.md, "Format 2", has every member.

### Making and keeping a pack from code

The library builds packs as well as reading them (C names; the bindings
have the same calls):

- `argand_scene_make_component(scene, request, writer)` writes a component
  made from an element on the screen and everything inside it: colours as
  the palette's roles, ids as `$id`, the resources its parts name. With
  `base` it writes only what differs from that component.
- `argand_scene_pack_put(scene, pack, component)` puts it into a pack (made
  when there is none), checked as registering checks it;
  `argand_scene_pack_remove` takes one out.
- `argand_scene_pack_write(scene, pack, writer)` writes the pack's document
  to keep in a file and register another day. The library opens no file.

Argand Stage writes a pack for you: select a piece, press Ctrl+S in its
sheet, and it is saved as a component of `my-components` in the library
(`packs/my-components.json`), colours as roles and ids as `$id`. A piece
placed from a component is saved as one made from it, with only what
differs. Pieces placed from a component follow it when it is saved again,
keeping their own changes; Ctrl+T takes one apart.

## Checking a pack

```sh
build-scene/scene_json DOC.json --pack my.pack.json --log log.json --dump out.cells
python3 tools/render/cells2png.py out.cells out.png
```

A pack that does not register makes the runner fail with the reason; a
`place` that fails shows in `log.json` as that step's error. Place every
component in at least two palettes and look at both.

Argand Stage's check places every component of every pack it knows in two
palettes, compares its frame with the `place` op's cell for cell, and
answers each rule's event in both. It reads the shipped packs and one
pack of yours: the file `packs/my-components.json` in its library. At
this commit `--library DIR` is applied after the check modes return
(`apps/studio/main.c`), so give the library by environment:

```sh
lib=$(mktemp -d) && mkdir -p "$lib/packs"
cp my.pack.json "$lib/packs/my-components.json"
ARGAND_STUDIO_LIBRARY="$lib" build-apps/studio/argand-stage --check-packs
```

With the example pack that printed `ok readouts labelled-level` and
`ok readouts alarm-switch` and "175 components in 7 packs ... 0 failed".

On Argand Stage's shelf a component of yours stands with what it is made
from: one whose chain of `base`s ends at a shipped component is a look of
that component, on its board after the looks that ship ("My gauge, of
your own"), and one made from nothing is under YOUR OWN.

## Shipping a pack with the SDK

The shipped packs are generated: `tools/packs/make_packs.py` writes
`packs/*.json`, and the `packs_current` test runs it with `--check`, so a
hand edit to `packs/` fails. To add components, add them to the script
(it can take an Argand Stage starter's fields by label) and run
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
