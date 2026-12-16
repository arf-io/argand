# Native windows

A window host draws the same frame of cells with a GUI toolkit and feeds
the toolkit's input back as SDK events. This page says what the SDK gives
such a host and what the host has to write.

Contents:

- What is in this repository
- What a window host does
- Cell metrics and size
- Drawing a frame
- Input
- Time
- One tree, two surfaces
- Checking a window host without a window

## What is in this repository

No GUI host code. A search of the tree at this commit for GTK, Cairo, SDL,
Cocoa, Win32 window creation, Wayland, Xlib, GLFW and Pango finds nothing
in `src/`, `include/`, `apps/`, `bindings/` or `tools/`, and only a
sentence in `README.md` and in `site/pages.mjs` about another
application's GTK window.

So a window host is application code on the public frame and event API.
The repository has two hosts that already "draw the cells yourself", and
they are the models:

- `gallery/web/canvas.mjs` with `glyphs.mjs`: a 2D canvas, the closest
  thing to a toolkit drawing surface ([web.md](web.md));
- `tools/render/cells2png.py`: Pillow, from a dump file
  ([headless.md](headless.md)).

## What a window host does

| Job | With |
|---|---|
| choose a cell size from the font | the toolkit's font metrics |
| turn the window's size into columns and rows | integer division by the cell size |
| advance and render the tree or scene at that size | `argand_tree_tick` + `argand_tree_publish`, or `argand_scene_advance` + `argand_scene_render` |
| draw each cell | `argand_frame_size`, `argand_frame_cell` (`frame.h`), the toolkit's rectangles and text |
| turn toolkit input into `ArgandEvent` records | `event.h`, `argand_event_validate` |
| dispatch | `argand_tree_dispatch`, or `argand_scene_dispatch` for a scene |
| drive time | the toolkit's frame clock, as microseconds since start |
| choose motion and width policy | the platform's accessibility setting; `ArgandWidthPolicy` |

## Cell metrics and size

Take the cell width from the advance of a monospace font and the height
from its line height, and round both to whole device pixels, or adjacent
cells overlap and seams appear between block glyphs. The web host fixes
the height at twice the width (`CellCanvas.layout`); a window can use the
font's own proportions. On resize, compute `columns = width / cell_width`
and `rows = height / cell_height` (integer division) and render at the new
size on the next frame. The layout does the rest; a host never positions
anything.

## Drawing a frame

For every cell of `argand_frame_size(frame)`:

1. `argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)`.
2. Fill the cell with `cell.style.background` flattened over your matte
   (colours are straight-alpha sRGB; an absent colour is transparent).
3. Skip the glyph if `cell.glyph.count` is 0, if
   `cell.style.foreground.alpha` is 0, or if `cell.lead` is not this cell
   (it is the second column of a wide glyph, drawn from its lead).
4. Flatten the foreground over the background. If the glyph is one scalar
   in the braille, block-element or box-drawing ranges, draw it as shapes;
   otherwise hand the cluster's UTF-8 to the text renderer, centred across
   `cell.glyph_columns` cells.

Draw all backgrounds before any glyph, so the second column's background
does not cover the right half of a wide glyph.

Shapes, not font glyphs, for the geometric ranges: a font's braille dots
and box lines rarely meet at cell edges, and block elements must fill the
cell exactly. `glyphs.mjs` covers braille (U+2800 to U+28FF), blocks and
quadrants (U+2580 to U+259F), box drawing with light, heavy and double
arms, dashes, arcs and diagonals, and sextants (U+1FB00 to U+1FB3B);
`cells2png.py` covers braille, blocks and sextants. Translate one of them.

Everything else goes through the toolkit's text renderer with font
fallback, so CJK and emoji find a font. The frame has already decided each
glyph's columns with `argand_glyph_measure`; do not re-measure with the
toolkit to place cells.

Redraw only what changed: keep the previous frame's cells (glyph bytes,
colours, flags) and compare, as `canvas.mjs` does with its previous array,
or redraw everything when much of the frame changed.

## Input

- **Keys.** Named keys map to `ArgandNamedKey` (`ARGAND_KEY_ENTER`,
  `ARGAND_KEY_LEFT`, `ARGAND_KEY_F1`...); a printable key is its Unicode scalar,
  with the text it types passed as `key_text` to the dispatch call.
  Modifiers map to `ARGAND_MOD_*`. `site/src/js/host.mjs` (`KEY`, `modifiers`)
  is a complete mapping from browser events to copy.
- **Text input methods.** Committed text becomes `ARGAND_EVENT_TEXT`; paste
  becomes `ARGAND_EVENT_PASTE`.
- **Pointer.** Divide pixel coordinates by the cell size (floor) and clamp
  to the frame. `button` is the button that changed and `pressed` the mask
  still held, in SDK bits (`ARGAND_BUTTON_PRIMARY` 1, `ARGAND_BUTTON_MIDDLE` 2,
  `ARGAND_BUTTON_SECONDARY` 4); browsers number middle and secondary the other
  way round, which `host.mjs` swaps. Send a `ARGAND_EVENT_POINTER_CANCEL` when
  the toolkit cancels a press.
- **Wheel.** Accumulate smooth-scroll deltas into whole steps
  (`host.mjs` uses 30 pixels a step).
- **Focus.** Window focus in and out become `ARGAND_EVENT_FOCUS_GAIN` and
  `ARGAND_EVENT_FOCUS_LOSS`.
- Check events you build with `argand_event_validate` while developing.

## Time

Use the toolkit's frame clock, converted to microseconds since the window
opened, and only ever increasing. Advance and render once per frame the
toolkit asks for, and ask for frames only while something moves:
`argand_tree_next_update(tree)` says when the tree next needs to run, and a
still screen needs no frames until input arrives.

## One tree, two surfaces

A tree has one published frame, made by `argand_tree_publish(tree, size)` at one
size (`component.h`), and an open POSIX host publishes its tree at the
terminal's size inside every step. A terminal and a window of different
sizes therefore cannot both present one publication. Two ways that follow
from the API (inferred, not observed in a host): render a scene
twice per frame, once at each size, presenting each frame before the next
render; or keep one tree per surface, built by the same code, and share the
application state underneath.

## Checking a window host without a window

The drawing half can be tested with no toolkit: render a document, walk the
frame as above, and write a picture (SVG or HTML with `<rect>` and
`<text>`), plus the same cells in `scene_json`'s dump format
(`x<TAB>y<TAB>scalar<TAB>fg<TAB>bg`, colours as stored). `cmp` the dump
with `build-scene/scene_json DOC.json --time T --dump ref.cells` at the same
size: identical files prove the walk reads the frame correctly, and the
picture shows whether the drawing rules are right. This was done for this
skill with `../examples/drawing-card.json` (braille digits, an eighths bar, a
framed panel and a wide CJK glyph): the dumps were byte-identical and the
frame lines met at the corners.
