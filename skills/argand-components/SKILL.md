---
name: argand-components
description: Covers finding and using Argand's stock components and component packs, and writing a new component, scene op or pack and giving it back to the SDK. Load it when a screen needs a component you have not used, when no stock component draws or behaves the way a task needs, or when a composition should become a reusable pack.
---

# Argand components

A component is a node in an `ArgandTree`: five callbacks (measure, layout,
paint, event, dispose) plus an optional update, over state it owns. Every
stock widget, chart and view is one, and yours uses the same public
protocol. A pack is a different thing: a named set of ready compositions
of stock components, written as scene commands, re-themed by page palette.

Start with [../argand/SKILL.md](../argand/SKILL.md) for the build and
the look loop (dump a frame, render it with `tools/render/cells2png.py`,
open the PNG). This skill assumes `install/` and `build-scene/` exist.

## Find before you write

Most "the SDK cannot do this" turns out to be a field nobody looked up.
Before writing anything:

1. `build-scene/scene_json empty.json --help-doc help.json` lists every op
   and field with its type, choices and help, and each op's `realizes`
   (the C functions behind it). The document file must exist.
2. `apps/studio/starters.json` has a working fragment of every component;
   `packs/*.json` have compositions with motion and rules.
3. The header under `include/argand/` is the contract: what is copied,
   what is borrowed, what zero means.

[references/finding-and-using.md](references/finding-and-using.md) has the
commands, the conventions (zero is stock, mount then set, intents only for
user actions) and how to read intents back.

## Choose the vehicle

Pick the lightest thing that does the job; each step down costs more and
reaches further.

| Need | Vehicle |
|---|---|
| A stock component in another look | its skin fields, a material, a paint hook (`replace` keeps layout and input), a post-process |
| Your drawing and input inside an ordinary leaf, one application | a `content` provider (`ArgandPanelContentProvider`) |
| A reusable composition of stock parts, palette-aware, with simple rules | a pack |
| New drawing or behaviour for your application | a component in your repository, against the installed SDK |
| New drawing or behaviour others will want | a component in the SDK, with a scene op, a starter and the bindings |
| A look that should be selectable by name | an effect in the SDK ([../argand-effects/SKILL.md](../argand-effects/SKILL.md)) |

A pack can only say what a scene document can say. If one piece is
missing, make that piece a component or a named look and keep the rest a
pack. A component that draws around a gap in the SDK is the wrong shape:
"A limitation is a defect" (AGENTS.md).

## Writing a component: the way of working

1. Read `docs/COMPONENT-PROTOCOL.md` and `include/argand/component.h`,
   then [references/protocol.md](references/protocol.md) for what each
   callback may do and why.
2. Start from [examples/level/](examples/README.md): it measures, paints
   half blocks coloured from state, takes keys and a press, emits a typed
   intent, eases on caller time, settles under reduced motion, exposes
   properties and disposes. It builds with `-Wall -Wextra -Wpedantic
   -Werror` and runs clean under ASan and UBSan.
3. Keep `measure` and `paint` pure. Change state in `update` (time) and
   `event` (input), and in property `finish` (programmatic writes).
4. Take time only from `ArgandUpdateInfo.now`, `event->at` and
   `argand_paint_time`. Never read a clock.
5. Write a headless driver early: tick, dispatch, drain intents, dump the
   frame, look at it. Then add the scene op
   ([references/scene-vocabulary.md](references/scene-vocabulary.md)).
6. Decide where it lives and give it back
   ([references/giving-it-back.md](references/giving-it-back.md)).

## Traps found at this commit

Each was observed in a run or read in the source while writing this
skill; the reference named says which, and more. Check whether a later
commit has fixed them.

- **A cleared deadline cannot be re-armed.** Once `update` returns no
  deadline the node is not updated again until full motion comes back after
  reduced motion; neither an event nor `argand_tree_invalidate` wakes it. A component that must start moving on
  input keeps a slow deadline at rest. (protocol.md)
- **A scene ticks the tree once per advance.** Derive what you draw from
  the start time of a change and `now`; a component that steps per tick
  shows a different frame in a scene than under a host. (protocol.md)
- **Stage an intent before you change state.** If the context cannot
  reserve space the callback fails; state changed first is then out of
  step with what the application heard. (protocol.md)
- **An extension op's mount defaults are false.** `argand_scene_context_mount`
  reads an absent `focusable` or `hitTestable` as false; an interactive op
  sets its own default with `argand_scene_present`. Call
  `argand_scene_context_bind` after mounting. (scene-vocabulary.md)
- **The scene owns an element's paint hook.** After `apply` it installs
  the `paintHook` or `material` field, or clears the hook. (scene-vocabulary.md)
- **Your intent kind reaches scene rules without its value**, as
  `/element/<id>/intent-<8 hex digits>`. Raise meaningful events from the
  op's `collect` with `argand_scene_context_emit`. (scene-vocabulary.md)
- **`{"element": id, "property": name}` reads the wrong property** (one id
  below the name). Use the value store between elements.
  (properties-and-state.md)
- **`focus` applies at the next render.** Render before sending keys.
- **Packs fill the stock rule limits.** A scene holds 32 triggers and 64
  values unless `ArgandSceneOptions` raises them; each pack rule is a
  trigger. (packs.md)
- **`argand-stage --library DIR --check-packs` ignores DIR.** Use
  `ARGAND_STUDIO_LIBRARY=DIR`. (packs.md)
- **Paint is `const` for a reason.** `apps/front/main.c` casts it away to
  record hit regions; a component should not. Build canvases and text
  layouts when their input changes, not in paint. (drawing.md)

## References: open the one the task needs

| Open | When you are |
|---|---|
| [finding-and-using.md](references/finding-and-using.md) | looking for a component, reading its contract, reading intents, or changing how a stock component looks |
| [packs.md](references/packs.md) | placing a pack's components, raising limits, writing or checking a pack, shipping one |
| [protocol.md](references/protocol.md) | writing the callbacks: measurement, children, time and deadlines, input, intents, ownership, failure |
| [drawing.md](references/drawing.md) | drawing finer than a cell, computing or animating colour, painting text |
| [scene-vocabulary.md](references/scene-vocabulary.md) | making a component usable from a scene document, or from a binding's scene |
| [properties-and-state.md](references/properties-and-state.md) | exposing state to bindings, styles, snapshots and scene fields |
| [giving-it-back.md](references/giving-it-back.md) | deciding where a component lives, and the ordered steps and checks for the SDK |
| [ideas.md](references/ideas.md) | looking for something worth building: heat maps, tree maps, timelines and others, with what exists now |
| [examples/README.md](examples/README.md) | building and running the examples |

## Components from the other languages

The protocol is the same in every binding: Rust implements the
`Component` trait (`bindings/rust/src/component.rs`) and mounts with
`Tree::mount`; Go implements the `Component` interface, with
`ComponentBase` for defaults (`bindings/go/component.go`), and mounts with
`tree.Mount`; Python subclasses `argand.component.Component` and calls
`Tree.mount`; TypeScript passes an object of optional callbacks to
`tree.mountComponent`. A callback failure is reported to the call that
ran it (docs/BINDINGS.md). Choosing a binding and hosting it is
[../argand-hosts/SKILL.md](../argand-hosts/SKILL.md).

## Related skills

- [../argand-screens/SKILL.md](../argand-screens/SKILL.md): composing
  screens from these components.
- [../argand-live-data/SKILL.md](../argand-live-data/SKILL.md): feeding
  them changing values.
- [../argand-contributing/SKILL.md](../argand-contributing/SKILL.md):
  build, tests, coverage and the pull request.
