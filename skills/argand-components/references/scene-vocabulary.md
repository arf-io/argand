# Making a component usable from a scene document

Contents

- Three routes, from lightest to fullest
- An element op: the field table
- apply: mount the first time, update in place after
- realizes, save, load, collect
- What the op context gives you
- Events a scene sees from your component
- Running a document that uses your op
- The same from the bindings

The model is [docs/SCENE.md](../../../docs/SCENE.md) "Adding vocabulary";
the declarations are `include/argand/scene.h`; real ops are in
`src/scene_stock.c` (`op_wait`, `op_progress`, `op_content` are short).
The worked op is [`examples/level/scene.c`](../examples/level/scene.c).

## Three routes, from lightest to fullest

1. **A paint hook callback.** `argand_scene_register_callback` with kind
   `ARGAND_SCENE_CALLBACK_PAINT_HOOK`; any element names it in `paintHook`
   (with `params` as data and an optional `make`/`release` per element).
   Use it when a stock component's layout and input are right and only
   the drawing changes.
2. **A provider for a stock op.** Some ops take a `FUNCTION` callback by
   signature: `content` takes a `panel-content` function returning an
   `ArgandPanelContentProvider` (paint, update, event, dispose over your own
   context) — your drawing and input inside a stock leaf, without a new
   op. Others: `plot` `ink` and `turn`, `layer-view` draw and paint items,
   `backdrop` fields and stars, `text-effect`, `particle-program`
   (SCENE.md lists the signatures; `help.json` shows each callback field's
   `choices`). For `content`, the factory runs at every realization and
   `argand_panel_content_set` disposes the previous provider's context, so
   return a fresh context each time if the provider has `dispose`.
3. **An element op.** `argand_scene_register` with an `ArgandSceneOp` of kind
   `ARGAND_SCENE_OP_ELEMENT` and a field table. The document then writes
   `{"op": "level", "id": "tank", "value": 0.3}` like any stock element.
   This is what an SDK component needs (every public mount function has an
   op, checked by `tests/consumer/scene_vocabulary.c`).

## An element op: the field table

Each `ArgandSceneField` is `{name, type, flags, minimum, maximum, choices,
fallback, help, fields, field_count, min_items, max_items, property}`.
From that one table the scene validates every command before `apply`
runs (unknown fields, type, range, choice, required, item counts,
references), fills fallbacks, writes `argand_scene_help`, and Argand Stage
builds a form. So:

- Bound every number (`ARGAND_SCENE_BOUNDED` with min and max) and every
  string you copy. The level op bounds `value` to 0..1 and `caption` to
  64 bytes; a document with `"value": 2` is refused before `apply` runs
  (`step 0 failed: $.value: Number out of range`).
- Write `help` for every field; the SDK's vocabulary test fails on a
  field without it.
- Use `ARGAND_SCENE_CHOICE` with space-separated names for enumerations;
  `argand_scene_choice` returns the index.
- Nested records are `ARGAND_SCENE_OBJECT` with a member table; lists add
  `ARGAND_SCENE_LIST`; fixed arrays are `ARGAND_SCENE_TUPLE`.
- Do not redefine the common element fields (`id`, `parent`, `role`,
  `enabled`, `focusable`, `hitTestable`, `paintHook`, `material`).
- Cross-field rules go in the op's optional `check`.
- A field with a `property` id is written to the live node with
  `argand_tree_properties_apply` when it is the only kind of change, without
  calling `apply`; input-made values of such fields are kept when other
  fields change and are saved in snapshots. A throwaway check of the level
  op showed the user-set value in the snapshot's `"live"` member and again
  after `argand_scene_restore` into a fresh scene. See
  [properties-and-state.md](properties-and-state.md).

## apply: mount the first time, update in place after

The shape of `apply_level` in `examples/level/scene.c`, with the update
and the mount call abbreviated:

```c
ArgandNodeId node = argand_scene_context_node(c);          /* zero on the first realization */
if (node.tree) return update_in_place(...);         /* a setter, or argand_tree_properties_apply */
ArgandMountOptions mount = argand_scene_context_mount(c);
if (!argand_scene_present(argand_scene_get(a, "focusable"))) mount.focusable = true;     /* interactive default */
if (!argand_scene_present(argand_scene_get(a, "hitTestable"))) mount.hit_testable = true;
ArgandResult r = my_mount(argand_scene_context_tree(c), argand_scene_context_parent(c), mount, &options, &node);
return r ? r : argand_scene_context_bind(c, node);
```

- **Bind.** After mounting, `argand_scene_context_bind` reports the node; an
  apply that mounts without binding fails with "Element op did not bind a
  node".
- **Mount defaults.** `argand_scene_context_mount` reads an absent
  `focusable` or `hitTestable` as false (`src/scene.c`). The stock ops
  pass their own default through a private helper; an extension op must
  test `argand_scene_present` itself, as above, or it is not focusable until
  the document says so. The snippet in SCENE.md does not show this.
- **Update in place** keeps the node, focus and a press. If your
  component has no setter, mount again: remove the old node first
  (`argand_tree_remove`), then mount and bind. That loses focus, which is why
  the stock ops prefer setters.
- **Text and arrays** from `argand_scene_text` and friends are valid for the
  callback only. Copy them, or keep them with `argand_scene_context_keep`
  (until the next realization) or `argand_scene_context_memory` (across
  realizations).
- **Failure.** Return an error, with `argand_scene_context_fail(c, field,
  message)` for a located message. The whole command rolls back and the
  frame, info and snapshot stay byte-identical.
- **Paint hooks.** After `apply`, the scene installs the element's
  `paintHook` or `material` on the node, or clears the hook when there is
  neither (`realize` in `src/scene.c`). A hook your op sets on its own
  node does not survive; draw in the component instead.

## realizes, save, load, collect

- `realizes`: the public functions the op drives, space-separated; help
  lists them and the vocabulary test checks each is declared in a header.
- `save` / `load`: live state that has no property (an edited document, a
  caret) written into snapshots and put back after a restore. The `editor`
  op is the example in `src/scene_stock.c`.
- `collect`: runs after each dispatch and advance; turn component state
  into scene events with `argand_scene_context_emit(c, what, value,
  payload)`, which raises `/element/<id>/<what>`.

## What the op context gives you

`argand_scene_context_tree`, `_parent`, `_node`, `_bind`, `_mount`,
`_element` (the id), `_lookup` (another element's node), `_time` and
`_authored_time` (when the element's fields last changed, for components
that keep time-dependent state), `_memory`, `_keep`, `_instance` and
`_callback` (a callback field's instance), `_resource` and `_provide`
(resource ops), `_command` (command ops composing other ops), `_fail`
and `_emit`. Each is declared with a comment in `scene.h`.

## Events a scene sees from your component

`argand_scene_dispatch` turns intents into events for rules and triggers:

- `ARGAND_INTENT_CONTROL` intents from a stock control become
  `/element/<id>/activated`, `checkbox-changed` and the rest, with the
  control's value.
- Any other intent kind becomes `/element/<id>/intent-<kind as 8 hex
  digits>` with value 0; typed fields are not carried. In the level
  document, a trigger on `/element/tank/intent-4c564c31` counted three
  key presses.
- So raise meaningful events from `collect`: the level op compares the
  value property with what it saw last (kept in
  `argand_scene_context_memory`) and emits `changed` with the value; a
  trigger with `"valueFrom": "intentValue"` then wrote 0.6 into a value
  that a `progress` and a `digits` element read.

## Running a document that uses your op

`build-scene/scene_json` registers only the SDK's vocabularies, so a
document with your op needs a runner that registers it.
`examples/level/scene.c` is one in about 70 lines: create the scene,
`argand_scene_register_stock`, `argand_scene_register(scene, &op)`, run each step
with `argand_scene_command` (`argand_json_span` gives a step's bytes), render
after each step so pointer commands and `focus` take effect, and write
the frame as `x y scalar fg bg` lines for `tools/render/cells2png.py`.

Two behaviours to plan for: `{"op": "focus"}` moves focus at the next
render, so render before sending keys; and an advance ticks the tree once,
at its end (see [protocol.md](protocol.md) "Time").

## The same from the bindings

Each binding can register an op, but not every binding exposes every
member of `ArgandSceneOp` at this commit; read its `SceneOp` before relying on
`collect`, `save` or `load`:

| Binding | Register | SceneOp members (source) |
|---|---|---|
| Rust | `Scene::register_op(SceneOp::new(...))` | name, help, kind, fields, flags, realizes, apply, check (`bindings/rust/src/scene.rs`) |
| Go | `scene.Register(SceneOp{...})` | Name, Help, Kind, Fields, Check, Apply, Flags, Realizes (`bindings/go/scene.go`) |
| Python | `scene.register_op(SceneOp(...))` | name, kind, apply, fields, help, check, flags, realizes, save, load, collect (`bindings/python/src/argand/scene.py`) |
| TypeScript | `scene.registerOp({...})` | apply, check, collect, save, load, topLevel, realizes (`bindings/typescript/src/scene.ts`) |

docs/BINDINGS.md's "JSON scene layer" row leaves the Go column empty,
although `bindings/go/scene.go` has `Register` and `RegisterPack`.
