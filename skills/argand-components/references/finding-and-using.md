# Finding a component and using it

Contents

- Where each question is answered
- Commands that list what exists
- Conventions every stock component keeps
- Intents: reading what the user did
- A look is data

## Where each question is answered

| Question | Source |
|---|---|
| Which ops, fields, choices and callbacks a scene can use | `build-scene/scene_json FILE --help-doc help.json` (the document must exist; an empty `{"size":[10,2],"steps":[]}` will do) |
| Which C functions an op drives | `realizes` of each op in `help.json` |
| The options record, its zero meaning and the setters | the header in `include/argand/`, found by the mount name |
| Ownership, operations and their errors, per family | `docs/component-contracts.json` (indexed by `docs/COMPONENTS.md`) |
| The basic controls in one table, and how to change their look | `docs/CONTROL-REFERENCE.md` |
| An area's headers, options, example program and tests | `docs/areas/README.md` and its pages |
| A working fragment of every component and effect, with fields | `apps/studio/starters.json` (143 entries, grouped) |
| Ready compositions with motion, palettes and rules | `packs/*.json`, listed under `"packs"` in help when registered ([packs.md](packs.md)) |
| A complete screen that combines them | `apps/exhibits/*/scene.json` |

`docs/COMPONENTS.md` names families (`choice-controls`,
`plot-geometry-and-charts`), not scene ops. Go from a family to its
`public_headers` and `operations` in `component-contracts.json`, and from
a header to the op through `realizes`.

## Commands that list what exists

Run from a repository checkout with `build-scene` built (see
[../../argand/SKILL.md](../../argand/SKILL.md)).

```sh
echo '{"size": [10, 2], "steps": []}' > empty.json
build-scene/scene_json empty.json --help-doc help.json
# every element op and the C functions it drives
python3 -c "
import json; d = json.load(open('help.json'))
for o in d['operations']:
    if o['kind'] == 'element': print(o['op'], '<-', ' '.join(o['realizes']))"
# one op's fields with type, choices and help
python3 -c "
import json; d = json.load(open('help.json'))
op = next(o for o in d['operations'] if o['op'] == 'choice')
for f in op['fields']: print(f['name'], f['type'], f.get('choices', ''), '-', f.get('help', ''))"
# every component a person would name, by group, with its looks (packs/components.json:
# Argand Stage's shelf, and what a look is drawn by: a starter or a pack entry)
python3 -c "
import json
for c in json.load(open('packs/components.json'))['components']:
    print(c['group'], '/', c['name'], ':', ', '.join(l['name'] for l in c['looks']))"
# Argand Stage's working fragments for one op
python3 -c "
import json
for s in json.load(open('apps/studio/starters.json')):
    if s['op'] == 'plot': print(s['label'], json.dumps(s['fields']))"
# every public mount function in the headers
grep -n "ArgandResult argand_[a-z_]*_mount" include/argand/*.h
```

The stock runner registers the stock, spatial and graph vocabularies, so
its help lists 74 ops at this commit; the simulation view is registered by
`argand_scene_register_simulation` and appears only where a program calls it.
Add `--pack packs/NAME.json` (repeatable) and help gains a `"packs"` list
with every component's description, size, parameters and rules.

## Conventions every stock component keeps

- **Zero is stock.** `ArgandProgressOptions o = {0}` draws a stock bar; an
  absent scene field reads as the zero of the C record. Colours are the
  exception that catches people: zero is transparent, so a label with no
  `foreground` draws nothing visible.
- **Mount, then set.** `argand_<name>_mount` creates the node;
  `argand_<name>_set` or `argand_<name>_configure` replaces its options in place,
  keeping the node, focus and a press in progress. A scene command for an
  existing id goes through the setter for the same reason.
- **Mount options are separate.** `ArgandMountOptions{enabled, focusable,
  hit_testable}` decides input eligibility. In a scene, `focusable` and
  `hitTestable` absent select each op's own default.
- **Refuse, do not guess.** An invalid option returns `ArgandResult` and
  changes nothing. Read the error: in a scene, `argand_scene_error` and the
  runner's `--log FILE` say where and why.
- **Borrowed versus copied.** Headers say which inputs are copied (labels,
  choice entries) and which are borrowed for the mount's life (an editor
  view's `ArgandEditor`). A borrowed input must outlive the node.

## Intents: reading what the user did

User actions become intents queued on the tree; programmatic setters never
emit one. After `argand_tree_dispatch` returns:

```c
ArgandIntentView intent;
while (argand_tree_peek_intent(tree, &intent)) {
    ArgandControlEvent control;
    if (argand_control_event_decode(intent, &control) == ARGAND_RESULT_OK) {
        /* control.kind: ARGAND_CONTROL_ACTIVATED, ARGAND_CONTROL_CHOICE_CHANGED, ...; control.value */
    }
    argand_tree_pop_intent(tree);
}
```

`intent.source` is the node that raised it; check it is still live before
addressing it. Typed intents (`argand_event_emit_fields`) are read with
`argand_tree_peek_event_intent`, which shows both kinds. Other families have
their own decoders taking an `ArgandEventIntentView`
(`argand_notification_event_decode`, `argand_status_event_decode`,
`argand_graph_event_decode`, `argand_graph_scene_event_decode`; list them with
`grep -n "_event_decode" include/argand/*.h`). In a scene, control intents become events
`/element/<id>/<activated|checkbox-changed|choice-changed|...>` that rules
and triggers can name.

## A look is data

Change a stock component's look before writing a new one:

1. **Skin fields** in its options record: glyph ramps, patterns, border
   glyph sets, control marks (`<argand/skin.h>`, the table in
   `docs/CONTROL-REFERENCE.md` "Change how a stock component looks").
   An empty glyph or a zero count selects the stock glyph.
2. **A paint hook** on any node, stock or custom:
   `argand_tree_set_paint_hook(tree, node, &(ArgandPaintHook){...})`. `glyph` and
   `fill` restyle each write, `before` and `after` draw beneath and above,
   `replace` skips the component's own paint and keeps its layout, input
   and intents, `repaint_us` repaints on a cadence under full motion,
   `blend` replaces compositing. In a scene: the `paintHook` field naming
   a registered callback, such as the stock `rule-hue` and `pulse-fill`.
3. **A material**: paints that colour a node, from `argand_material_hook`, or
   in a scene a `material` resource (24 stock materials by name) named in
   an element's `material` field. An element has a paint hook or a
   material, not both.
4. **A post-process** over the whole published frame:
   `argand_tree_set_post_process` (palette reduction, tint, dim), or the
   `color-reduction` element in a scene.

Effects, looks and palettes belong in the SDK by name (AGENTS.md "Rules of
this codebase"). If the look you need is not there, add it as a named
look; [../../argand-effects/SKILL.md](../../argand-effects/SKILL.md)
covers that.
