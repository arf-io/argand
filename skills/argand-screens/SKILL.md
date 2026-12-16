---
name: argand-screens
description: Composing an Argand screen as a scene document - layout that holds at every terminal size, colour by palette role, numbers and histories drawn finer than a cell, motion written as data, and keyboard and pointer input. Use it when building or changing a dashboard, monitor, form, log view, title or any other terminal interface with Argand, and when a screen is empty, cramped, still or hard to read.
---

# Composing a screen

A screen is a scene document: JSON commands that build a tree of stock
components. This skill is about making that screen good: clear at every
size, quiet where it should be, alive where it helps. Load
[argand](../argand/SKILL.md) first for the build and the look loop.

## How to work

1. **Decide what the one thing is.** Every screen has one reading that
   matters most. It gets the size, the brightest type and the space. The
   rest is arranged around it in dimmer weights.
2. **Sketch the boxes, then render them empty.** A page column holding
   rows of framed panels, each with a title on its frame, rendered at
   three sizes, tells you whether the layout holds before any content is
   in it.
3. **Fill one panel, render, look.** Then the next. A refused command
   names its path; an accepted screen still has to be looked at.
4. **Add motion last, and give each motion a reason**: something arrived,
   a value changed, the person did something.

Field names come from `scene_json --help-doc`, fragments from
`apps/studio/starters.json`, whole screens from `apps/exhibits/`. Read
the fields of an op before using it.

## The decisions that matter

**Quiet or dynamic.** A status page, a form, a log: the reader wants the
content, and motion is noise. One background, three text weights, one
accent used for state. A title, a wall dashboard, a monitor someone
watches: layer it, with something slow behind, the content in front, and
arrivals one at a time. Most screens are quieter than a first draft makes
them.

**Layout, not position.** Rows, columns and stacks, children that grow,
side columns with bounds. Then decide what happens when the screen is
small: a layout squeezed below the size it was made for breaks before it
shrinks. Give a screen size classes, each its own arrangement with fewer
parts, and switch between them. See [references/layout.md](references/layout.md).

**Colour by role.** Take every colour from one page palette: `ink`,
`deep`, `raised`, `line`, four weights of type, five accents, and
`good`/`warn`/`bad`. A screen written in roles can be redrawn in any
palette, including one of your own. See [references/colour.md](references/colour.md).

**Subcell first.** Lines in braille, fills in half blocks, bars in
eighths, the important number in big digits. A filled chart is half-block
bars under a braille line in a stack. See [references/data.md](references/data.md).

**Motion is data.** A `track`, a `wave`, a `reveal`, a transition by
name, an expression of time. Different speeds read as depth; one speed
reads as a machine. Nothing repaints without a frame interval. See
[references/motion.md](references/motion.md).

**It has to work.** Focus is visible, keys do what the hint row says, an
empty or failing state is designed. Input is commands too, so interaction
can be tested from a document. See [references/interaction.md](references/interaction.md).

## Traps, each met in practice

- `items` on a box replaces `item` for that child: a bar or rule that
  comes out one cell wide lacks `growColumns` in its own entry.
- A column whose `item` fixes every child at one row squeezes a chart
  placed in it to one row. Give that child its own entry in `items`.
- A panel holds one child. Put a box in it.
- An absent colour is transparent: a label needs a `foreground`, and a
  stock control needs a `style` or it draws nothing.
- Bars in eighths on adjacent rows merge into one shape. In a table use
  the `line` ramp, which leaves air between rows.
- Cell art replaces the cells beneath it, transparent ones included.
  Build see-through shapes from labels.
- The stock `graph` draws its edges with slashes. `graph-scene` draws
  them in braille, frames itself when it is given no `view`, and needs a
  `background` (without one it draws black).
- A window transition carries a picture of the window and resamples it.
  When it lands, replace it with the real element
  ([examples/land-a-card.json](examples/land-a-card.json)).
- A transition that travels (`glyph-rain`) crosses the rows above it.
  Beside other text choose one that stays on its row.
- Text effects take a second or more. A frame taken early shows them half
  done; look again after they land.
- There is no table element at this commit (check `--help-doc`): rows of
  labels in boxes draw one ([examples/table-rows.json](examples/table-rows.json)),
  but they do not scroll or sort. A table that does is a component to
  write ([argand-components](../argand-components/SKILL.md)).

## Examples that run

```sh
python3 skills/argand/scripts/look.py skills/argand-screens/examples/area-chart.json --sizes 84x22,120x36 --times 300,900,2500
```

| Document | Shows |
|---|---|
| [area-chart.json](examples/area-chart.json) | a glass panel over a slow ground, big digits, a filled chart that is uncovered |
| [table-rows.json](examples/table-rows.json) | a table from rows of labels, thin bars, a selected row |
| [links.json](examples/links.json) | a graph of cards with braille edges and a dot riding each edge |
| [land-a-card.json](examples/land-a-card.json) | a card arriving in a window transition, then replaced by the real panel with `schedule` |

## References

- [layout.md](references/layout.md): boxes, bounds, growing, stacks, size
  classes, and why a child got no space.
- [colour.md](references/colour.md): roles, weights, glass, palettes of
  your own, and reduced colour.
- [data.md](references/data.md): which display for which kind of number,
  and how each is built.
- [motion.md](references/motion.md): the clock, tracks and waves, reveals,
  arrivals, choreography, reduced motion.
- [interaction.md](references/interaction.md): focus, controls, events as
  rules, input as commands.
- [ideas.md](references/ideas.md): things worth trying, offered as ideas.

For effects by name go to [argand-effects](../argand-effects/SKILL.md);
for data that changes, [argand-live-data](../argand-live-data/SKILL.md).
