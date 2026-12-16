# Typed properties: letting the rest of the SDK reach your state

Contents

- When it is worth doing
- Descriptors or a provider
- The write protocol
- What reads and writes properties
- A defect to know about

Declarations: `include/argand/property.h`, `binding.h`, `state.h`,
`event_rules.h`, `style.h`. Fixtures: `tests/consumer/property_provider.c`,
`binding.c`, `state_update.c`, `style.c`. Stock examples:
`src/digits.c` (value and colours), `src/choices.c` (selection).

## When it is worth doing

A property is a typed value of a mounted node that code outside the
component can read and write by node and id, without knowing its state
struct. Define properties when any of these holds:

- the component has a value a user changes (a level, a selection, text),
  so snapshots, scene bindings and restores must see the input-made value;
- the component will be a scene op: a field with `.property` is written
  to the node without re-running `apply`, and keeps its input-made value
  when other fields change;
- other nodes should follow it through a binding graph, style rules or
  event rules (`argand_event_apply_rules` reads properties to derive typed
  intents);
- you need an update path from a node id to the state at all. A custom
  component has no public "state of node" lookup; `argand_tree_properties_apply`
  is the generic setter. The level op updates itself this way.

A display-only component whose options a caller replaces wholesale does
not need them; a mount function plus a caller-owned state (pulse) is
enough.

Use the stock ids where they fit (`ARGAND_PROPERTY_TEXT`, `_VALUE`,
`_CHECKED`, `_SELECTED`, `_OFFSET`, `_FOREGROUND`, `_BACKGROUND`); they are
what style rules and scene expressions name. Kinds are `ARGAND_VALUE_BOOL`,
`I64`, `U64`, `REAL`, `TEXT`, `RGBA`; values never coerce, and a write of
the wrong kind is refused before your callbacks run.

## Descriptors or a provider

- `argand_tree_define_properties(tree, node, table, count)`: a copied table of
  `ArgandPropertyDescriptor{id, kind, invalidation, read, prepare, finish}`
  whose callbacks receive the mounted state. Simplest; the level and
  digits components use it. Call it right after a successful mount; if it
  fails, remove the node.
- `argand_tree_define_property_provider(tree, node, infos, count, &provider)`:
  one context and callbacks that dispatch by id, with its own `release`.
  Use it when the properties live outside the component state (a model
  shared with the application) or are generated.

## The write protocol

A write is two-phase so a batch can be all or nothing:

1. `prepare(state, value, &prepared)` validates and does every fallible
   thing (allocating, laying out, copying text, since the input text is
   only borrowed for the call). It must leave the component's observable
   state unchanged, even when it succeeds.
2. `finish(state, value, prepared, commit)` is infallible. With `commit`
   it changes only this property; without, it releases what prepare made.

`argand_tree_properties_apply` validates every target and copies text first,
prepares each assignment, and commits in order only if all prepared; a
failure discards earlier preparations in reverse. Omit `finish` for a
read-only property; omit `prepare` when the write cannot fail. The
level's caption is the full form: prepare copies the text and builds a new
layout, finish swaps it in and frees the old one, or frees the new one.
The `invalidation` member tells the tree what to repaint after a commit.

A programmatic write is not a user action: do not emit an intent from
`finish`.

## What reads and writes properties

| Reader or writer | API |
|---|---|
| The application | `argand_tree_property_get`, `argand_tree_property_set`, `argand_tree_properties_apply`, `argand_tree_property_count` / `_at` to list them |
| Binding graphs | `argand_binding_graph_create` / `_apply`: inputs, property sources and computed values written to target properties atomically |
| State snapshots | `argand_tree_state_capture` / `argand_tree_state_restore` of listed writable properties, versioned bytes |
| Scene | element fields with `.property`; snapshots' `"live"` member; style rule `states` read `selected`, `checked`, `focused` |
| Event rules | `ArgandEventRule.properties` read and passed to predicates and derivations |

## A defect to know about

At this commit the scene expression leaf `{"element": id, "property":
name}` reads the property one id below the name: `"value"` reads
`ARGAND_PROPERTY_TEXT` and `"background"` reads `ARGAND_PROPERTY_FOREGROUND`.
`src/scene.c` maps the name's index in `"text value checked selected
offset foreground background"` to `ref - 16`, while the ids start at
`ARGAND_PROPERTY_TEXT = 1`. Reproduction with stock elements:

```json
{"size": [20, 4], "steps": [
 {"op": "box", "id": "col", "kind": "column"},
 {"op": "digits", "id": "a", "parent": "col", "value": 42, "foreground": "#ffffff"},
 {"op": "digits", "id": "b", "parent": "col", "foreground": "#ffffff",
  "value": {"expression": {"element": "a", "property": "value"}}}
]}
```

`scene_json --log` reports `element b: Expression evaluation failed` for
the last step; with `"property": "background"` on a background field, `b`
takes `a`'s foreground. No test covers the leaf. Until it is fixed, carry
a value between elements through the value store (a trigger or a
`binding`) as the level document does, and report or fix it.
