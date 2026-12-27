# Bold, italic, underlined, struck

Terminals could make a letter bold before most of us could read one. In
Argand a glyph has two colors and four marks: bold, italic, underlined and
struck. Mix them as you like. They work without any color at all, which is
where they earn their keep.

```json
[
  {"op": "box", "id": "note", "kind": "column"},
  {"op": "label", "id": "title", "parent": "note", "text": "Pump house 3", "bold": true},
  {"op": "label", "id": "plan", "parent": "note", "text": "Oil the big one", "strike": true},
  {"op": "label", "id": "now", "parent": "note", "text": "Oil the loud one", "italic": true, "underline": true}
]
```

## Where they go

- `bold`, `italic`, `underline` and `strike` are true or false on a `label`, on
  a `text-effect` and each of its `spans`, in the `title` of a `panel` or a
  `window`, and in the `header` of a `table`.
- [Markdown](markdown.md) uses them by itself: strong text is bold, emphasis
  slanted, struck text struck, links underlined and headings bold, each still
  in its color. `"plain": true` keeps to the colors.

In C the marks are the state of the pen, as a link is:

```c
argand_paint_letters(paint, ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE);
argand_paint_glyph(paint, at, glyph, 1, ink);
argand_paint_letters(paint, 0);         /* plain again */
```

`argand_frame_letters` and `argand_surface_letters` do the same for a frame and
a surface. Labels, text styles and tables have a member for them, and
`ArgandCellView.letters` reads them back. Go, Python, Rust and TypeScript call
the set `Letters`. The marks belong to the glyph. They stay when a shade or a
fill gives it other colors, and they travel with it through panels, layers and
transitions.

## Who shows them

| Where | What you see |
|---|---|
| A terminal | The marks that `ArgandTerminalCapabilities.letters` names. The probe names all four for most terminals, fewer for the plainer ones, and none for a terminal that says it is dumb. |
| A browser, and a program shared with the web host | All four |
| The GTK window | All four, with the font's own bold and slanted letters where it has them |
| A Windows console | All four in Windows Terminal, bold and underlined in the older window |

A terminal is sent nothing that it was not named. A program that sets its
capabilities by hand and leaves `letters` at zero sends the bytes it always
sent. Say what it knows, and the letters come.

A mark that does not exist is refused, and so is a number where a scene wants
true or false.

## What it does not do

- Underlines have one shape and the color of their letter.
- A style sheet cannot set the marks.
- Buttons, menus and other parts have no field for them. Write the label
  yourself, or give the part a color.

## Files

| | |
|---|---|
| Header | `argand/frame.h`, and `present.h` for what a terminal is sent |
| Test | `tests/consumer/letters.c`, and each language's own |
