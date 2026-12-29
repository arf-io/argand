# The component protocol, and why it is shaped this way

Contents

- The five callbacks and update
- Measurement and layout
- Time, deadlines and reduced motion
- Input: routing, focus, capture
- Intents: telling the application something happened
- Ownership, disposal and failure
- Things that are easy to get wrong

The contract is [docs/COMPONENT-PROTOCOL.md](../../../docs/COMPONENT-PROTOCOL.md);
the declarations are `include/argand/component.h`, `event.h` and
`event_rules.h`. Read those before writing a component. This page says
what each rule means for code you write, and what breaks if you ignore it.
The worked example is [`examples/level/level.c`](../examples/level/level.c).

## The five callbacks and update

`ArgandComponentOps` has `measure`, `layout`, `update`, `paint`, `event` and
`dispose`. Mount requires `measure`, `layout` and `paint`; the other three
may be NULL. The tree copies the record, so it can live on the stack, but a
`static const` table is the usual form.

| Callback | Gets | May | May not |
|---|---|---|---|
| `measure` | `const` state, constraints | read state, measure direct children through the context | change state, read a clock |
| `layout` | `const` state, assigned size | place each direct child once (`argand_layout_place`, `argand_layout_place_clipped`) | change state |
| `update` | state, `ArgandUpdateInfo{now, elapsed, motion}` | change state, request paint or layout, set or clear the next deadline | read a clock, mutate the tree |
| `paint` | `const` state, paint context, assigned size | draw through the context, read `argand_paint_time` and `argand_paint_motion` | change state, allocate per frame if avoidable |
| `event` | state, event context, event | change state, emit intents, ask for focus or capture, consume | mount, move or remove nodes (WRONG_PHASE) |
| `dispose` | state | free what the component owns | call back into the tree |

Why: the tree publishes a frame as one unit of geometry and cells. If
measure or paint changed state, a failed frame could leave the component
changed while the screen shows the old one. Keeping them pure is what lets
the tree keep the last good frame and its invalidations when anything
fails (`tests/consumer/component.c` makes a paint fail and checks that the
previous frame and geometry stay).

`apps/front/main.c` casts the `const` away in paint to record hit regions.
It is an application, not an SDK component; do not copy that.

## Measurement and layout

- Return a size within the constraints: clamp to `max` when `bounded`,
  then raise to `min` (`fit` in the example, the same steps as
  `examples/field-log/pulse.c`). A container decides shrinking, so a leaf
  may be given less than it asked for; draw what fits.
- A leaf that cannot hold children should say so: return
  `ARGAND_RESULT_INVALID_ARGUMENT` when `argand_measure_child_count` or
  `argand_layout_child_count` is not zero.
- A container measures children with `argand_measure_child` and places each
  with `argand_layout_place` (bounds parent-local, z-order, optional mask). A
  child it does not place is not painted, hit or focusable that frame.
  `tests/consumer/component.c` has a centring container in 30 lines.
  Nested synchronous child measures are limited to 128 deep
  (`component.h`).
- `argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT)` names the node whose
  paint changed. When every invalidation since the last frame is one of
  those, the publish may paint the named nodes alone, so name every node
  whose paint changed: one that was not named keeps its old cells. It is not
  a way to repaint the whole tree by naming any node
  (docs/COMPONENT-PROTOCOL.md).
- Paint coordinates are local to the node and the context clips. Query the
  committed size outside paint with `argand_tree_geometry` (allowed inside a
  callback; it reads the last published snapshot).

## Time, deadlines and reduced motion

The tree has no clock. The host calls `argand_tree_tick(tree, now, motion)`
with monotonic microseconds; `update` receives `now` and `elapsed`; the
reply's `next` is the time this node wants its next update.
`argand_tree_next_update` gives the host the earliest deadline, so a host can
sleep until then. The first update after mount runs at the next tick.

- Derive what you draw from the start time of a change and `now`, not from
  counting ticks. A scene ticks the tree once per advance, at its end
  (docs/SCENE.md "Values, rules and the clock"), so a component that steps
  per tick looks different in a scene than under a 60 Hz host. The level
  example started its ease at the first update that saw a change and,
  under the scene runner, showed the start of the ease at 1.5 s; starting
  it at `event->at` fixed that.
- Under `ARGAND_MOTION_REDUCED`, jump to the end state and return no deadline.
  That is the contract ("reduced motion lets the component settle a
  transition and stop requesting ticks").
- Guard deadline arithmetic: `if (wait <= UINT64_MAX - now)`, as pulse does.

**A cleared deadline cannot be re-armed from outside `update` at this
commit.** Once `update` returns `next.scheduled == false`, the node is not
updated again: an event reply has no deadline member, and
`argand_tree_invalidate` asks for a layout or a repaint and sets no deadline.
The stock components set their node's deadline through private headers
(`src/notification.c`, `state_changed`). A throwaway program confirmed it: a component whose
update returned no deadline received a key, an invalidation and five more
ticks, and was never updated again (`argand_tree_next_update` stayed
unscheduled). Until there is a public way to wake a node, a component that
must start moving on input keeps a slow deadline at rest (the level
example uses 100 ms) and pays one cheap callback per period. Under reduced
motion it needs none, because an event can set the end state directly, and
the tick that brings full motion back updates every component without a
deadline once.
This is a gap to report or fix in the SDK, not a design to copy forever.

## Input: routing, focus, capture

- `ArgandMountOptions{enabled, focusable, hit_testable}` decides eligibility.
  Keys, text and paste go to the focused node; pointers go to the node hit
  front to back (reverse paint order) unless a pointer is captured.
- A routed event visits ancestors in preview (root to parent), the target
  once, then ancestors in bubble. Check `argand_event_phase(context)`; most
  leaves act only on `ARGAND_EVENT_TARGET`. Set `reply->consume` to stop the
  route. An unhandled key should return without consuming so it can
  bubble.
- Only the target can ask for focus (`reply->focus`) or capture
  (`reply->capture = ARGAND_CAPTURE_TAKE`) for the current pointer; capture
  needs an active gesture. Handle `ARGAND_EVENT_FOCUS_LOSS` and
  `ARGAND_EVENT_POINTER_CANCEL` by dropping any held gesture.
- `argand_event_local_position` gives the pointer in node-local cells.
- The reply arrives zero-initialized (`src/component_input.c`), so set only
  what you need.
- A component with something to copy answers `ARGAND_EVENT_COPY` with
  `argand_event_copy(context, text)` and consumes it, and `ARGAND_EVENT_CUT`
  the same way before it removes the text. With nothing selected it leaves
  both alone: then Ctrl+C can still end the program. One that shows a second
  tree passes the event on with the same policy and copies that tree's text.
  `argand_paint_link` makes the glyphs after it lead somewhere.

## Intents: telling the application something happened

A component does not call the application. It stages an intent, and the
application drains the queue after the SDK call returns.

- Bytes: `argand_event_emit(context, kind, payload)`. Typed fields:
  `argand_event_emit_fields(context, kind, fields, count)` with strictly
  increasing nonzero field ids. `argand_event_apply_rules` derives typed
  intents from declarative rules over properties.
- The application reads with `argand_tree_peek_event_intent` (both payload
  kinds) or `argand_tree_peek_intent`, then `argand_tree_pop_intent`. Stock
  controls use kind `ARGAND_INTENT_CONTROL`; decode those with
  `argand_control_event_decode`. Choose your own kind constant for your own
  intents; do not imitate the control payload, whose byte layout is not in
  the header.
- Emit for user actions only. The stock convention (`controls.h`):
  "Programmatic setters only change state and invalidate."
- Stage the intent before changing state. If the context cannot reserve
  space it fails, and nothing of that callback is published; if you
  changed state first, the component and the application now disagree.

## Ownership, disposal and failure

- A successful mount takes the state pointer. With `dispose`, the tree
  calls it exactly once after detach (removal or tree destruction,
  descendants before ancestors). With `dispose == NULL` the caller lends
  the state and must keep it alive until the node is gone; that is what
  `examples/field-log` does with state inside its model.
- A failed mount leaves ownership with the caller: free the state
  yourself.
- After a successful mount, undo by removing the node; removal disposes
  it. `level_mount` does this when `argand_tree_define_properties` fails.
- Every SDK operation that fails leaves its outputs and committed state
  unchanged. Write yours the same way: validate and allocate first, then
  commit. A mount function that refuses invalid options before allocating
  is the pattern (`level_mount` refuses a value outside 0 to 1).
- Tree mutation from inside a callback returns `ARGAND_RESULT_WRONG_PHASE`.
  Do structural work in the application between SDK calls.

## Things that are easy to get wrong

- Mounting an interactive component with `{.enabled = true}` only: it is
  then neither focusable nor hit-testable.
- Forgetting that a static `ArgandComponentOps` holds function pointers only:
  per-instance data belongs in the state.
- Drawing at absolute positions: paint is node-local.
- Allocating a canvas or a text layout in paint: build it when the input
  changes (mount, a setter, a property's prepare) and keep it in state.
- Comparing a node id by slot alone: a reused slot has a new generation.
