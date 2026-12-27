# Choosing and combining effects

Contents: [what each is for](#what-each-family-is-for) ·
[where a transition travels](#where-a-transition-travels) ·
[cadence and cost](#cadence-and-cost) ·
[reduced motion](#reduced-motion) · [legibility](#legibility) ·
[combining](#combining) · [sizes](#sizes)

## What each family is for

Start from the reason for motion, then the family, then the name.

| The screen needs | Family | Why this one |
|---|---|---|
| A value or status that changed to be seen changing | Text transition on that text | It ends; the eye follows one arrival |
| A panel to appear for a reason (an alert, a detail) | Window transition on a panel mesh | It carries the panel's own cells in |
| A condition shown continuously (load, backlog, weather) | Weather or surface field with a parameter bound to a value | Its intensity can follow the value |
| A sense of place behind content | Sky field or stage background | Slow, whole-screen, kept dark |
| An input that is the centre of the screen | Prompt material | Field, layout and input row as one look |
| Colour that lives in a widget (a rule, digits, bars) | Widget look or stock material | It moves inside the widget, not around it |
| The screen as a smaller terminal shows it | Colour reduction | Checks the design, or makes the look |

A quiet screen (a status page, a log, a form) needs none of these, or one
short transition on the value that changed.

## Where a transition travels

A text transition draws only inside its element's cells. Put it in a box
entry one row high and every name stays on that row; the travel of a
falling or orbiting one is clipped and it reads as a pop. Give the element
more rows, or lay it over other content in a `stack`, and the travelling
names cross those rows: in a stack over two labels, `glyph-rain` replaced
label cells with its falling glyphs while it ran (observed).

To choose, this is where each name drew outside its settled cells, measured
at this commit by rendering a 23-character text at row 5 of an 11-row
element every 100 ms for 4 s with stock parameters and comparing each frame
with the settled one. `distance` and `scatter` change the reach; re-measure
the same way for your text and parameters.

| Where it draws while running | Names |
|---|---|
| Only in its own cells | `direct-ink`, `instant-ink`, `ink-dissolve`, `velvet-dissolve`, `cipher-resolve`, `static-resolve`, `station-board`, `departure-board`, `ribbon-left`, `ribbon-right`, `keystep`, `iris-type`, `spread`, `spotlights`, `print-head` |
| On its row, beyond the ends of the text | `travelling-line`, `ticker-type`, `curtain-type`, `weft-left`, `weft-right`, `scanline-type`, `line-jitter`, `burst` and `row-shuffle` (a text of several lines also above and below) |
| Rows above | `glyph-rain`, `falling-ink`, `elastic-type`, `gravity-loom`, `folded-type`; `skyfall-type` and `comet-stitch` also one row below; `tumble`, `rain-in`, and `comet` with its sparks |
| Rows below | `glyph-fall`, `rising-ink`, `fall-and-return` |
| Rows above and below | `satellite-type`, `star-map-type`, `prism-stitch`, `ash-type`, `constellation-type`, `prism-weave`, `ink-tide`, `orbital-type`, `zipper-type`, `gather`, `orbit-in`, `trade-places`, `rings`, `storm`, `swarm` |

Next to other text in a list or a table, use the first two rows. Use the
others where the element has empty rows around the text, such as a title
over a backdrop. From `gather` to `fall-and-return` whole letters leave their
place: give them five or more rows of room and a text that is worth it.

The same run gave settle times with stock parameters for that text:
`direct-ink` and `instant-ink` at once, `ribbon-left`, `ribbon-right` and
`keystep` by 0.6 s, the others between 2.1 and 2.7 s; of those whose letters
leave their place `line-jitter` 0.5 s, `row-shuffle` 0.9 s, `burst` 1.1 s, and
the rest 1.8 to 3.5 s, `spotlights` the longest. A screen that
updates every second wants the short ones, or a shorter `durationUs`.

## Cadence and cost

Nothing repaints on its own unless its cadence says so, and the zero means
something different per op. Read the field's help; at this commit:

| Field | Zero means |
|---|---|
| `text-effect.frameUs` | every 16 ms |
| `backdrop.frameUs` | 60 times a second when the camera flies or a layer twinkles; otherwise only with the tree |
| `layer-view.frameUs` | every frame at 60 a second when its backdrop animates; otherwise not at all (`src/layer_view.c`) |
| `shade.repaintUs`, `panel-mesh.repaintUs` | only on change |
| `material.repaintUs` | every frame at 60 a second in C (`<argand/material.h>`); the scene help says "only on change", so set it |

Everything Argand ships that moves, the starters, the samples and the
exhibits, does so at 60 frames a second: 16666 microseconds, `ARGAND_FRAME_US`
in C. Hold your own screens to the same: a cadence slower than that is seen
to step. A tempo is another matter: a pattern's `stepUs`, a split-flap's
flip, a caret's blink say how often something changes, not how often it is
drawn.

What costs most is area times cadence times work per cell. A full-screen
field sampled in braille or hybrid evaluates eight samples a cell; a
stepped weather simulates at 120 steps a second; every layer of a stack
paints. A small text transition is cheap; three full-screen layers at
16 ms are not. Repaint the large slow things slowly and let the small
fast thing be fast.

## Reduced motion

A host passes `ARGAND_MOTION_FULL` or `ARGAND_MOTION_REDUCED`; in a document the
`time` command takes `"motion": "reduced"`. What each family does, from
its header, and what a frame painted under reduced motion showed (append
`{"op": "time", "us": N, "motion": "reduced"}` to a document and dump):

| Family | Header says | Observed when painted under reduced motion |
|---|---|---|
| Text transitions | settles a reveal, draws nothing of a hide, no trails | the settled text |
| Backdrop (sky, stage, window background on a backdrop) | holds the time the motion stopped | held |
| Stock materials, stage inks, prompt looks | the clock is zero | the frame at time zero |
| Window transitions on a panel mesh | the caller owns the timing | a `clock` time expression keeps playing; `visibility: 1` holds it |
| Layer view (weather, surface fields) | repaints on its cadence only under full motion | the weather at the current time |
| Window background on a `shade` | nothing stated | the field at the current time |
| `rule-hue`, `segment-hue`, `pulse-fill` | nothing stated | changed between two times |

Where a family does not hold, decide in the application: hold a window
transition with `visibility`, and replace a weather or a shade field with
a still element (or remove it) when the host reports reduced motion.

## Legibility

Text over a moving field must stay readable at every time, not only the
one you rendered.

- Keep the field dark and quiet where text sits: `skyOptions.hazeEnergy`
  below 1, a low `brightness` in a stage pattern, a dark palette `base`.
- Put a pane between them: `shade.glass` with an `alpha`, or a panel with
  a fill; for a prompt look, `lookOptions.textScrim`.
- Give the field a slow period (`hazeTurnSeconds`, `periodMs`) so the
  contrast under a word does not flicker.
- Render at several times and look at the worst one.

## Combining

- **Depth.** A `stack` box: the backdrop first, the page last. Stars at
  different depths under a moving camera read as space.
- **Different speeds.** Background over a minute, camera over tens of
  seconds, an arrival in about a second. Equal speeds look mechanical.
- **One arrival at a time.** Stagger `startUs` (see
  `examples/text-transition.json`: the second line starts 1.2 s after the
  first). If everything arrives together nothing is seen arriving.
- **One role each.** One field behind, one thing that arrives, one
  accent that lives in a widget. A second moving field behind text
  usually costs more legibility than it adds.
- **One palette.** Take every colour, the effects' palettes included, from
  one page palette (`<argand/page_palette.h>`).

## Sizes

Render at 80x24, 120x36 and 200x56. Effects in world units do not scale
with the screen: a weather's emitter and camera, a window transition's
`width`, `height` and `viewport` stay the same size while the screen
grows, so a weather that fills 80x24 is a column in the middle of 200x56.
Fields (skies, stages, window backgrounds, materials) fill whatever they
are given.
