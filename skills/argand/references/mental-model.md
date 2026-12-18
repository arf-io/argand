# The model, with its parts named

## Contents

- Cells and what is finer than a cell
- The tree
- The scene: the tree as data
- Time
- Values and rules
- Where a frame goes
- What is stock and what is yours

## Cells and what is finer than a cell

A frame is a grid of cells. A cell is one glyph with a foreground and a
background colour; a wide glyph takes two cells, the second a
continuation. `<argand/frame.h>` is the storage and its readers.

Detail finer than a cell comes from sampling. A component draws into a
grid of samples and the SDK reduces each cell's samples to a glyph and two
colours: `cell` (one sample a cell), `half-block` (two, stacked), `braille`
(two by four dots), `hybrid` (half blocks where an area is filled,
braille where it is a line), or the closest character of a set:
`quadrant`, `sextant`, `octant`, `wedge`, and `finest` for several sets at
once, which gives smooth edges at any angle. Plots, big digits, 3D views, weathers and
skies all take a `sampling` choice. This is why a line chart in Argand
is a curve and not a staircase.

## The tree

An interface is a tree of mounted components (`<argand/component.h>`). A
component is five functions and its state: `measure` (how big it wants to
be inside given bounds), `layout` (place its children in the size it was
given), `paint`, `event` and `dispose`. Stock components and yours use the
same five.

Layout is rows, columns and stacks (`<argand/layout.h>`), each child
with bounds and a share of the spare space. A stack overlays its children,
which is how a background sits behind a page and a card sits over it.
Absolute positions are not how a screen is built: a screen has to hold
from 72x22 to 240x70.

A component is created with an options record. Zero in every member is
the stock behaviour, so `{0}` always mounts something sensible, and a
member added later cannot change what existing code does.

## The scene: the tree as data

`<argand/scene.h>` owns a tree and builds it from JSON commands
([docs/SCENE.md](../../../docs/SCENE.md)). There are three kinds of op:

- **element** ops, one for each stock component (`panel`, `box`, `label`,
  `plot`, `digits`, ...), whose fields mirror the component's options;
- **resource** ops for what elements share (`paint`, `material`, `art`,
  `frame`, `mesh`, fonts, palettes);
- **command** ops that act (`set`, `trigger`, `schedule`, `place`,
  `remove`, `focus`, and input as commands: `key`, `pointer`, `time`).

The first command with an `id` creates the element; a later one with the
same `id` updates it through the component's setter, keeping its node,
focus and state. That is the whole of a live screen: send what changed.

Every command, advance and dispatch is a transaction. If anything in it
is refused, the tree, the snapshot and the frame are byte for byte what
they were, and the error names the path.

A scene document for the runner is `{"size": [columns, rows], "timeUs": N,
"steps": [commands]}`. A document is the best bug report and the best
test there is, because anyone can run it.

## Time

The application passes the time in: `argand_scene_advance(scene, now_us,
ARGAND_MOTION_FULL)`. Motion in a document is written against that clock:
`{"expression": {"time": "s"}}`, a keyframe `track`, a `wave`, a
transition's `startUs`, a reveal. Library code uses the SDK's own math
(`argand_sin` and the rest), never the C library's.

Two things follow. A frame is a function of the commands and the time, so
it can be tested by comparing dumps and replayed exactly. And nothing
moves unless it was given a frame interval (`frameUs`, `repaintUs`): a
still screen is the first thing to check when an animation "does not
work".

`ARGAND_MOTION_REDUCED` is the other motion policy. A host passes it for a
person who asked for less motion; components then sample their end state.

## Values and rules

A scene holds named values (`define`, `set`), bindings from a value to an
element's field, and triggers: rules that write a value or run commands
when a condition holds, with hysteresis, debounce and cooldown. `schedule`
runs a command at a future scene time. Any field may be an `expression`
over values, time and other elements. Simple behaviour (a bar that follows
a number, a label that changes when a threshold is crossed) needs no code
in the host.

## Where a frame goes

A host owns the terminal, the window or the page: it reads input, passes
time, and presents each frame. `<argand/posix_host.h>` and
`<argand/windows_host.h>` are terminal hosts; the Gallery and Argand Stage
pages host the same C programs compiled to WebAssembly; a headless host
writes dumps for tests and pictures. The tree does not know which one it
is in.

## What is stock and what is yours

Effects, looks and palettes are in the SDK by name: text and window
transitions, weathers, skies, materials, stage backgrounds, widget looks,
page palettes. Component packs (`packs/*.json`) are ready compositions of
stock parts with their motion and rules. Your application is a
composition of these, its data, and whatever it had to add. What it had to
add that another application would want is a contribution.
