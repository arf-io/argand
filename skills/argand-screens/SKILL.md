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
- A label, a plot or a bar without a colour takes a role of the scene's
  palette, so a draft is readable. An absent background is transparent. Name
  the colours of a screen you mean to keep.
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
- A table keeps its heading pinned and asks for only the rows in view
  when a source provides them. Use `table` for sorting and row selection,
  and [rows of labels](examples/table-rows.json) when a little comparison
  wants its own bars and typography.
- Give a column of numbers `align: end`, `decimals` for the places after
  the point and `numeric` for its order. `position` shows how far down a
  long table you are. [Tables](https://github.com/arf-io/argand/blob/main/docs/areas/tables.md)
  has the rules.
- Words can lead to a page: `link` on a `label` or a span, `links` in a row of
  a `table`. A link looks like any other text, so give it one color of its own
  on the whole screen (`linkForeground` in a table). `prompt` and `editor`
  copy, cut and select all by the usual keys when the host asks for it.
  [Links and copying](https://github.com/arf-io/argand/blob/main/docs/areas/links-and-copy.md)
- `bold`, `italic`, `underline` and `strike` work on a `label`, a span, a panel's
  `title` and a table's `header`. Use them for what matters on a screen without
  color too: a heading, a warning, a thing that is done.
  [Bold, italic, underlined, struck](https://github.com/arf-io/argand/blob/main/docs/areas/letters.md)
- Text with headings, lists, tables or code in it is one `markdown` element,
  and a program's text is `code` with its `language`. Neither scrolls by
  itself: put it into a `viewport` with `scrollRows`, and ask for more `rows`
  than there are to stay at the end. In a panel of 60 to 90 columns it reads
  best; over a whole wide screen the lines get too long.
  [Code and Markdown](https://github.com/arf-io/argand/blob/main/docs/areas/markdown.md)
- A photograph, a GIF or pixel art is an `image` (the file as `base64`) that an
  `image-view` shows. It takes all the room it is given, so bound its rows and
  columns in the `items` of its box; `fit: cover` fills them and `nearest`
  keeps pixel art square. Look at it in characters too, for that is what many
  people get. [Pictures](https://github.com/arf-io/argand/blob/main/docs/areas/pictures.md)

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
