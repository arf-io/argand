# Layout

## Contents

- The three boxes
- Bounds and growing
- `item` and `items`
- Overlays and placing one thing
- Size classes
- When a child got no space

## The three boxes

A `box` is a `row`, a `column` or a `stack`. Rows and columns share out
their space among their children with a `gap` between them and `padding`
inside their edges. A stack gives every child the whole box, one over the
other, in the order they were added.

A `panel` is a fill, an optional frame and a title around exactly one
child. To put several things in a panel, put a box in it.

A screen is usually: a panel for the ground, a column for the page (title
row, body, hint row), rows and columns of panels in the body, and a
column or row inside each panel.

## Bounds and growing

Each child has bounds on its columns and its rows, and may grow.

```json
{"columns": {"min": 28, "max": 28, "bounded": true}, "growRows": true}
```

- `min` equal to `max` with `bounded` fixes an extent: a side column 28
  wide, a title row one high.
- `growColumns` and `growRows` give the child a share of what is left.
- A child with neither a bound nor a grow takes what its content asks
  for. A label asks for its text. A plot has no size of its own unless it
  is given a `preferred` one, so tell a plot to grow or give it bounds.

The pattern that holds at every size: fixed things that must stay
readable (a number, a side column, a row of keys) get bounds, and one
thing in each direction grows (the chart, the table).

## `item` and `items`

`item` is the sizing every child gets. `items` is an array of sizings by
the order the children were added, and **an entry in `items` replaces
`item` for that child entirely**.

Two mistakes follow from that, and both are common:

- A box with `"item": {"growColumns": true}` and an `items` array: every
  child with an entry has lost `growColumns` unless its entry repeats it.
  A rule or a bar that comes out one cell wide is this.
- A column with `"item": {"growColumns": true, "rows": {"min": 1, "max":
  1, "bounded": true}}` is a tidy list of one-row lines, until a chart is
  added to it and is one row high. Give the chart its own entry.

## Overlays and placing one thing

A stack is how a background lies behind a page, and how a card lies over
it. To place a card in one corner of a stack, add a row or a column that
fills the stack, align it, and give its one child fixed bounds:

```json
{"op": "box", "id": "place", "parent": "layers", "kind": "row", "horizontal": "end", "vertical": "start",
 "padding": {"left": 0, "top": 1, "right": 2, "bottom": 0},
 "items": [{"columns": {"min": 48, "max": 48, "bounded": true}, "rows": {"min": 7, "max": 7, "bounded": true}}]}
```

Padding is also a position that can move: `padding.left` may be an
expression, which is how a title slides in.

## Size classes

A layout made for 160 columns does not become a good layout at 100 by
being squeezed. Big digits are cut, side panels crush the middle, labels
turn to ellipses. Decide instead what the screen is at each size.

- **Fewer parts, not smaller ones.** At a narrower size a panel keeps its
  place and loses its secondary lines; a table loses a column; a long
  title becomes a short one.
- **A different arrangement when it is much smaller.** At 80x24 a
  dashboard of eight panels is a number, a chart, a handful of bars and a
  list. Write that as its own document.
- **Choose the class from the size the host reports**, and send that
  class's commands. An element whose `id`, kind and parent are the same
  in both keeps its node and state across the change (a parent is fixed
  when an element is created).

Render every class at its smallest and its largest size. The sizes the
SDK asks every screen to hold are 72x22 to 240x70; 80x24, 120x36 and
200x56 are the three to check every time.

## When a child got no space

| What you see | Look for |
|---|---|
| Nothing where the element should be | no `parent`, a parent that is a panel already holding a child, or bounds of zero with nothing growing |
| One cell wide | an `items` entry without `growColumns` |
| One row high | a column whose `item` fixes rows at one |
| The last child missing | fixed rows that add up to more than the box has; the box clips |
| A plot that is a thin strip | a plot beside labels in a row with no `growRows` on its entry |
| Everything shifted by one | the children were added in a different order than `items` was written |
