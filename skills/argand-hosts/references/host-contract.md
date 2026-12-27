# The host contract

What every host does, whatever it draws on. Read from
`include/argand/component.h`, `frame.h`, `present.h`, `event.h`,
`input.h` and `scene.h` at this commit.

Contents:

- What the SDK does and what the host does
- One frame, in order
- A tree, or a scene that owns a tree
- Reading a frame
- Events
- Rules that hold for every host
- Four hosts for one tree

## What the SDK does and what the host does

The SDK never reads a clock, a file descriptor, a window or a socket on its
own. `present.h` says it in one line about frame sinks: "The caller owns
clock and I/O." The host is the code that does those things:

| The host | The SDK |
|---|---|
| reads its clock and passes microseconds in (`ArgandTimeUs`) | advances animations, value steps and schedules to that time |
| decides the size in cells | lays out and paints the tree at that size |
| reads keys, text, paste, pointer, wheel, focus and resize, and turns them into `ArgandEvent` records | routes each event through the tree: hit testing, focus, capture, bubbling |
| shows the frame: escape sequences, canvas calls, a toolkit's drawing | produces the frame: a grid of cells, each a glyph, a foreground and a background |
| chooses colour depth, glyph support, width policy and motion policy | refuses what it cannot do, and draws to the policy it is given |

The POSIX and Windows console hosts are optional libraries
(`Argand::posix_host`, `Argand::windows_host`) that do this for a
terminal. Any other host (a page, a window, a test) is application code on
the public calls below.

## One frame, in order

For a bare tree (`component.h`):

1. `argand_tree_tick(tree, now, motion)`: components with an `update` run at
   `now`. `argand_tree_next_update(tree)` then says when the tree next wants
   to run (`ArgandDeadline`), so a host can sleep until then.
2. `argand_tree_dispatch(tree, &event, key_text, &policy, &result)` for each
   input event.
3. `argand_tree_publish(tree, size)`: measure, layout and paint into a new
   frame at `size` cells. `argand_tree_pending(tree)` says whether anything is
   invalid; a host that publishes only when something changed checks it.
4. `argand_tree_frame(tree)`: the published frame, to read or present.

For a scene (`scene.h`), the same steps are `argand_scene_advance(scene, now,
motion)` (value steps, scheduled commands and triggers up to `now`, then a
tick of its tree), `argand_scene_dispatch` and `argand_scene_render(scene, size,
&frame)`. A frame from `argand_scene_render` borrows from the scene's tree.

## A tree, or a scene that owns a tree

`argand_scene_tree(scene)` gives the scene's tree to C code, but the hosts in
this repository do not hand that tree to a terminal host. They build an
outer tree with one stage component that projects the scene's frame
(`argand_paint_project_panels`, `<argand/panel_transform.h>`) and passes each
event to `argand_scene_dispatch`. Reasons, from `scene.h`:

- `argand_scene_dispatch` routes the event and then turns the intents it raised
  into scene events (`/element/<id>/<what>`) and runs a value tick. A host
  that calls `argand_tree_dispatch` on the scene's tree skips that.
- `argand_scene_restore` "replaces the scene with it in a new tree (so
  argand_scene_tree changes)". A host holding the old tree would hold a stale
  one.

Models: `apps/players/c/argand_app.h` (a scene document as a terminal
program, one header), `apps/gallery/exhibit.c` with `apps/players/c/main.c`,
and `apps/studio/`. The stage pattern also lets the host keep keys for
itself (quit, a menu) before the scene sees them.

## Reading a frame

`frame.h`:

- `argand_frame_size(frame)` gives columns and rows.
- `argand_frame_cell(frame, point, &view)` fills an `ArgandCellView`: `glyph`
  (counted UTF-8, one grapheme cluster), `lead` (the cell where the glyph
  starts), `glyph_columns` (1 or 2), `style.foreground`,
  `style.background` and `owner`. For the second column of a wide glyph,
  the view resolves to the lead's glyph and foreground; the background is
  the requested cell's. Draw a glyph only where `lead` equals the cell you
  asked for.
- A background-only cell has no glyph and a zero foreground.
- Colours are straight-alpha sRGB bytes (`base.h`). An absent colour is
  transparent, so a host flattens over a matte colour of its own before
  drawing. `ArgandAnsiPresenter.matte` is that colour for the terminal.
- Glyph borrows last until the frame next changes. Copy what you keep.

`apps/kit/kit_web.c` (`argand_kit_web_frame`) and `argand_kit_dump_frame` in
`apps/kit/kit_app.c` are complete frame walks; both flatten over the matte
and mark lead cells.

## Events

`event.h` defines the normalized events: `ARGAND_EVENT_KEY`, `TEXT`, `PASTE`,
`POINTER_DOWN`, `POINTER_MOVE`, `POINTER_UP`, `WHEEL`, `POINTER_CANCEL`,
`FOCUS_GAIN`, `FOCUS_LOSS`, `HOST_CANCEL` and `RESIZE`. Each carries `at`,
a time on the host's clock.

- Printable keys are Unicode scalars; named keys (`ARGAND_KEY_ESCAPE`,
  `ARGAND_KEY_ENTER`, arrows, `ARGAND_KEY_F1`...) sit above `0x10FFFF`. Modifiers
  are a mask (`ARGAND_MOD_SHIFT`, `ARGAND_MOD_ALT`, `ARGAND_MOD_CONTROL`,
  `ARGAND_MOD_SUPER`...). Key state is press, repeat or release.
- A key can carry the text it types as `key_text` in the dispatch call.
  The tree delivers that text only when the key was not consumed
  (`argand_kit_key_types` in `apps/kit/kit.h` explains this), so a component that
  forwards input to a scene leaves typing keys unconsumed.
- Pointer positions are in cells. `button` is the button that changed,
  `pressed` is the mask still held.
- A host that builds events itself can check one with `argand_event_validate`.
- A host that reads terminal bytes itself (the Go player does) turns them
  into events with the input decoder (`input.h`): `argand_input_read` one
  record at a time, and `argand_input_deadline` for the lone-Escape timeout.
  `NULL` options give a 25 ms Escape delay and a 1 MiB paste limit.

`ArgandDispatchPolicy` names reserved chords (they come back as
`result.reserved` instead of reaching a component) and whether Tab moves
focus (`traverse_focus`).

## Rules that hold for every host

- **Time only goes forward.** `argand_posix_host_step` returns
  `ARGAND_RESULT_OUT_OF_RANGE` for a time earlier than the last
  (`src/posix_host.c`); scene time is monotonic (`scene.h`). Take time from
  a monotonic clock, subtract a start time, and never from the wall clock.
  To go back in time, restore a scene snapshot.
- **One caller at a time.** Trees, scenes, frames and hosts are serialized
  by their caller (`component.h`, `frame.h`). Mutating a tree from inside
  one of its callbacks fails with `ARGAND_RESULT_WRONG_PHASE`.
- **Focus needs geometry.** Observed here: `argand_tree_set_focus` on a
  focusable node before the tree's first publish returned
  `ARGAND_RESULT_INVALID_ARGUMENT`, and `ARGAND_RESULT_OK` after it.
  `examples/field-log/main.c` waits for the node's geometry before focusing
  it; `argand_app.h` sets focus after each frame if none is set.
- **Motion policy is the host's choice.** `ARGAND_MOTION_REDUCED` is passed in
  on every tick and advance; see [fallbacks.md](fallbacks.md).

## Four hosts for one tree

| Host | Clock | Input | Output | In this repository |
|---|---|---|---|---|
| Terminal | the program's monotonic clock | terminal bytes through the decoder | ANSI through `ArgandAnsiPresenter` / `ArgandAnsiDiff` | `<argand/posix_host.h>`, `<argand/windows_host.h>` |
| Web page | `requestAnimationFrame` time | DOM events turned into SDK events in JavaScript | a canvas, drawn cell by cell | `apps/kit/kit_web.c` with `site/src/js/host.mjs`; `gallery/wasm` with `gallery/web/` |
| Window | the toolkit's frame clock | toolkit events turned into SDK events | the toolkit's text renderer and shapes | none: application code on the frame and event API ([window.md](window.md)) |
| Headless | a counter: frame k at k × 10⁶ / fps µs | a script | a dump file, a PNG, a recording | `--dump` and `--script` on the runners and applications ([headless.md](headless.md)) |
