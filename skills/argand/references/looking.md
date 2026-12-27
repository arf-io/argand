# Looking at what you made

An agent that can read images can check a screen the way a person does.
Do it after every change that affects a frame. This page is how.

## One frame

```sh
build-scene/scene_json screen.json --size 120x36 --time 2000 --dump out.cells
python3 tools/render/cells2png.py out.cells out.png --cell 9x19
```

A dump is one cell a line, `x y scalar fg bg lead`, all decimal: the
glyph's code point (32 where no glyph shows), the colours flattened over
black, and `lead` 0 for the second half of a wide glyph. A seventh number
says how marked letters look: 1 bold, 2 italic, 4 underlined and 8 struck,
added together; a cell without a mark has six. It is plain text,
so two dumps can be compared with `cmp` or `diff`, and a frame can be
checked in a test without a picture.

`cells2png.py` draws braille, block elements and box drawing itself so
edges meet, and takes every other glyph from a monospace font. Several
dumps and `--columns N` give a contact sheet.

A person who writes along can have it open: `build-scene/scene_json --watch
screen.json` shows the document in their terminal and takes it again with each
save. A mistake leaves the last good screen and says line and column
([Watch and test a screen](https://github.com/arf-io/argand/blob/main/docs/areas/scene-tests.md)).

## Sizes and times

```sh
python3 skills/argand/scripts/look.py screen.json --sizes 80x24,120x36,200x56 --times 0,1500,4000
```

Look at every sheet. The counts it prints answer two questions quickly:
is anything drawn (glyph cells), and does anything move (cells that
differ between times).

Choose times that match the screen. Text transitions and reveals take a
second or more to finish: a frame at 600 ms shows them half done, which
is right for checking the motion and wrong for checking the result. Look
once mid-flight and once after everything has landed.

## An application, driven by a script

The Gallery and Argand Stage take `--script`, a file of steps: `wait 500`,
`key enter`, `text hello`, `click X Y`, `drag ...`, `dump out.cells`.

```sh
build-apps/gallery/argand-gallery --exhibit tidewatch --inside --size 120x36 --seconds 3 --dump out.cells
build-apps/gallery/argand-gallery --exhibit signal --inside --size 120x36 --script steps.txt
ARGAND_KIT_TRACE=1 build-apps/gallery/argand-gallery --exhibit signal --inside --seconds 1 --dump out.cells   # prints refused commands
```

Set `ARGAND_KIT_ANONYMOUS=1` for a picture that somebody else will see. Without
it Tidewatch shows this computer's name, and the journal and the log viewer show
what is on it. `tools/render/record.py` sets it.

A scene document can script itself too: `key`, `text`, `pointer`, `wheel`
and `time` are commands, so a document's steps can press a button and
advance the clock, and the dump shows the result. That is how interaction
is tested without a terminal.

`tools/render/record.py PROGRAM SIZE STEPS.txt OUT.webp` runs a script
and writes an animated WebP, one frame each `--every` milliseconds.

## What to check in a frame

- **Is it there?** A document can be accepted and draw nothing. A part that
  is missing got no space, or its colour is the ground's.
- **A rule or a bar one cell wide** is a child whose entry in the box's
  `items` lacks `growColumns`. `items` replaces `item` for that child.
- **A child squeezed to one row** inside a column whose `item` fixes
  every child at one row needs its own entry in `items`.
- **Nothing moves.** The element has no `frameUs` or `repaintUs`.
- **Text that was cut.** Fixed-width columns truncate; give the label
  `ellipsis` so it shows, then widen the column or shorten the text.
- **Text over a moving ground.** Check several times: a bright patch can
  pass under the words. Keep the ground dark where text sits, or put a
  translucent panel between them.
- **A black box where the background should show through.** Cell art
  replaces the cells beneath it, transparent ones included. Labels and
  plots leave the ground alone where they draw nothing.
- **Garbled text in something that flew in.** A window transition carries
  a picture of its content and resamples it. When it lands, replace it
  with the real element.
- **Big digits cut at the edge.** Segment digits need room; give them
  more columns or a smaller `stroke`.
- **The small size.** At 80x24 something has to go. Decide what, in the
  layout; do not let the box decide by clipping.

## Reporting what you saw

Say which sizes and times you rendered and what each showed. Attach the
sheets. If a frame is wrong and you cannot tell why, the smallest
document that shows it, with its dump, is the question to ask.
