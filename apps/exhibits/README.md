# Exhibits

An exhibit is one screen that does something and can be used. It hangs in the
Gallery, and Argand Stage can open it and export it.

```
apps/exhibits/<id>/
  scene.json   the document: scene commands over the SDK's components
  feed.c       its ExhibitSpec, its live data, and any formulas it registers
  feed.rs  feed.go  feed.py  feed.ts  feed.wasm.mjs   the same code, per language, which the Gallery shows
apps/exhibits/ORDER   what hangs, one id per line, in order
```

`<id>` is lowercase letters, digits and underscores. Adding a directory and
a line to `ORDER` is all it takes; the build embeds the document and the
sources and generates the list.

## The document

`scene.json` is `{"size": [columns, rows], "timeUs": N, "steps": [commands]}`,
the format `examples/scene-json` runs. Every command is in the SDK's scene
vocabulary ([docs/SCENE.md](../../docs/SCENE.md)); list the vocabulary with

```sh
build-scene/scene_json FILE --help-doc help.json      # every op and field
build-scene/scene_json apps/exhibits/<id>/scene.json --time 2000 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png --cell 9x19
```

Rules that keep a document usable everywhere:

- **It must lay out at any size** from 72 x 22 to 240 x 70: the hall shows it
  small and stepping in gives it the window. Use `box` rows and columns
  with `growColumns`/`growRows` and bounded side columns, never absolute
  positions. Render at 80x24, 120x36 and 200x56 before calling it done.
- **Data and formulas stay apart.** Colours, glyphs, ramps and timings are
  fields. Anything computed per cell or per frame is a callback the feed
  registers by name with `argand_scene_register_callback`.
- **Time comes from the scene.** Animate with `{"expression": {"time": "s"}}`,
  text effects, particle emitters, rule patterns and paint tracks, or from
  the feed. Never from a wall clock inside a formula.

## How a person changes it

F4, in the hall and in every room, opens a sheet with three choices for the
piece in front: what its pictures are drawn with (half blocks, sextants,
wedges, braille and so on), a palette, and the sixteen colours of that palette,
each of which opens the SDK's colour picker. A changed palette is kept as one
of the person's own. Each piece has a look of its own, kept in `looks.json` in
the Gallery's data folder. `argand-play` has the same sheet.

An exhibit does nothing for this. The SDK shows its tree through a colour map
made from the exhibit's `.story` (its page palette) to the one chosen, and in
the glyph style chosen. Two things follow for a document:

- **Draw in the colours of your `.story`.** They go to the same role of
  another palette exactly; a colour between two of them follows both.
- **Mark what must keep its colours** with `"ownColors": true`: swatches, a
  chart of palettes. Everything inside that element keeps them too.

Leave F4 to the Gallery.

## The code that supplies the data

`feed.c` defines `const ExhibitSpec exhibit_<id>` (see
[signal/feed.c](signal/feed.c)). Its `feed(exhibit, now)` runs before every
frame with the scene's own time and sends commands with
`exhibit_command(exhibit, "<json>", ...)`. A command for an existing `id`
merges into the element, so a feed sends only what changed. Throttle to
what the data needs (10 Hz is plenty for a chart) with `exhibit->last_feed`.

`input(exhibit, event)`, when set, sees every event before the scene does
and returns true to keep it from the scene: for keys a screen binds
whatever element has the focus (page up and down in a room whose prompt
holds the focus). It runs between frames, so it records what it wants and
the feed sends the commands with the scene's time.

`open` runs before the document loads: register callbacks and allocate
`exhibit->data` there; free it in `close`. Real data (the system, files, a
clock) is read in the feed, never faked when the real thing is available.

The front (`apps/front`) shows exhibits too. In a terminal, `argand-front`
hangs two at a time, drawn by lot from all of them, and changes one every so
often; an exhibit that should not be shown there says `.not_featured = true`.
The site's front page has a row of six, named in `apps/front/page.c`, and they
take turns in the middle.

Run one exhibit without the hall:

```sh
cmake -S apps -B build-apps -DCMAKE_PREFIX_PATH=$PWD/install && cmake --build build-apps
build-apps/gallery/argand-gallery --exhibit <id> --inside                 # in a terminal
build-apps/gallery/argand-gallery --exhibit <id> --inside --size 120x36 --seconds 3 --dump out.cells
build-apps/gallery/argand-gallery --exhibit <id> --inside --script steps.txt   # wait/key/text/click/drag/dump
ARGAND_KIT_TRACE=1 ...                                                                 # print refused commands
```

## The look

Argand is movement and colour first: a quiet dark room in which light,
type and data move. An exhibit is judged by its rendered frames.

- **One colour story per exhibit**, named in its spec. Use only that
  story's colours (hex below), at most three accents on screen at once,
  and keep large areas at `ink`/`deep`. Type has four weights: `faint`
  for furniture, `dim` for labels, `text` for content, `bright` for the
  one thing that matters.

  | story | ink | deep | raised | line | faint | dim | text | bright | a | b | c | d | e |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | `ARGAND_KIT_STORY_VELVET` | 0c0d16 | 11121d | 191a2a | 2a2b42 | 3c3e5a | 6d6f90 | b7b8d2 | eeedf8 | 647795 | af88bb | 69a9a5 | b89477 | 7f73ad |
  | `ARGAND_KIT_STORY_TIDAL` | 061118 | 0a1921 | 0f232e | 1b3845 | 2d505e | 5a8491 | a7cbd2 | e6f6f5 | 3a7d9c | 59b8b0 | 8fd6c2 | d9c08a | 4d6fa3 |
  | `ARGAND_KIT_STORY_COPPER` | 110c0a | 19120f | 231914 | 3a2a21 | 574132 | 92725b | d6baa4 | f7ece2 | b5653a | d99a5b | e7c88f | 7fa39a | 8d5a6b |
  | `ARGAND_KIT_STORY_PEARL` | 0d0e11 | 131519 | 1b1e24 | 2f333b | 464b56 | 7b8290 | c3c8d2 | f4f5f8 | 9aa7c7 | d7b9c9 | bfd8d2 | e3d3b0 | a99fc9 |
  | `ARGAND_KIT_STORY_EMBER` | 140b0c | 1c1012 | 27161a | 402429 | 5e383e | 9a6a70 | dcc0c2 | fbeeee | c8553d | e08a4f | f0c27b | 8fb3a6 | a45a7a |
  | `ARGAND_KIT_STORY_MOSS` | 0b100c | 10170f | 172117 | 273826 | 3d543b | 6f8c6a | bdd2b6 | eef6ea | 6f9a5b | a9c46c | d8cf8a | 6aa7a0 | 9a86b8 |
  | `ARGAND_KIT_STORY_DUSK` | 100c16 | 17111f | 21192c | 382a48 | 54416a | 8b77a6 | cfc2e2 | f6f0fc | 8f6fc2 | d07fa8 | f0a98a | 6fa3c9 | b9a4e8 |
  | `ARGAND_KIT_STORY_FROST` | 0a0e14 | 0e141c | 141c27 | 223042 | 34485f | 6884a3 | b9cde2 | f0f6fc | 6fa8dc | 9fc9e8 | d8e8f2 | 8fd0c4 | a3a0dc |

  The stories are the SDK's page palettes (`<argand/page_palette.h>`).
  Write colours as these hex values: when a visitor picks another palette
  in the hall, every one of them is redrawn as the same role of that
  palette (a colour that is not a role stays as it is, and a colour sent as
  a number is never recoloured).

  good `7fd1a6`, warn `e2b46a`, bad `e07a86` (velvet; each palette has its own).
- **Space is a material.** One-cell margins inside panels, a blank row
  between groups, titles in letter-spaced capitals (`"S I G N A L"`),
  labels in small capitals on the frame (`" THROUGHPUT "`). Rounded frames
  in `line`, never bright borders. No boxes inside boxes inside boxes.
- **Subcell first.** Lines and curves in braille, bars and gradients in
  half blocks and eighths, big numbers in `digits`, lettering in `tdf-text`
  or `outline-text`. Plain ASCII art is the look of 1985; avoid it.
- **Everything arrives.** Text inks in (`text-effect`), charts reveal
  (`reveal`), values glide rather than jump. Motion is slow and continuous;
  nothing blinks, flashes or bounces for attention.
- **It works.** Keys and the pointer do what the hint row says. Focus is
  visible. An empty or loading state is designed, not accidental.
