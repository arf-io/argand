# Capabilities and fallbacks

What a host decides about colour, glyphs, widths and motion, and what the
SDK does with each decision. From `present.h`, `src/present.c`,
`src/present_internal.h`, `color_reduction.h`, `text.h`, `base.h` and the
scene help (`build-scene/scene_json any.json --help-doc help.json`).

Contents:

- The capability record
- Colour depth
- Seeing a lower colour depth before a user does
- Glyphs the terminal cannot show
- ASCII forms of the stock components
- Gradients on a terminal with fewer colours
- Widths: never measure by hand
- Motion: the host decides

## The capability record

`ArgandTerminalCapabilities` (`present.h`): `color` (`ARGAND_COLOR_MONO`,
`ARGAND_COLOR_SIXTEEN`, `ARGAND_COLOR_INDEXED`, `ARGAND_COLOR_TRUECOLOR`), `interactive`, `utf8`,
`glyphs` (an `ArgandGlyphSet`: `ARGAND_GLYPH_SET_HALF_BLOCKS` and
`ARGAND_GLYPH_SET_BRAILLE` say what the terminal shows), `pointer`,
`bracketed_paste`, and `width` (an `ArgandWidthPolicy`). A terminal host gets a suggestion from its probe
([terminal.md](terminal.md)); a page or a window sets its own (a canvas can
draw every colour and every glyph). The record goes to the presenter, not to
the tree: the tree paints what its options say, and the presenter reduces at
output. One part reads the terminal, a gradient inside the cells (below). Anything a screen should do differently on a
poor terminal (an ASCII border, a text cue in place of a colour) is the
host's choice, made by setting options on the tree.

## Colour depth

How the presenter writes a cell's colours (`argand_ansi_cell_colors`): it
flattens the background over the `matte` and the foreground over that, then

- truecolour: `38;2;R;G;B` and `48;2;R;G;B`;
- indexed: the nearest entry of the presenter's palette
  (`argand_palette_nearest`), written as `38;5;N`. A palette given for
  interactive indexed output is 1 to 256 opaque colours in the terminal's index
  order; none is the reference xterm 256, which `argand_xterm256_palette` also
  fills;
- sixteen: the nearest of the palette's first sixteen, written as `30`-`37`, `90`-`97` and
  the same for the ground from `40` and `100`;
- monochrome: no colour sequences. `docs/COMPATIBILITY.md`: "Monochrome
  output retains glyphs and drops cell colors. Use a text or glyph cue for
  state such as focus, selection or a draft caret". `examples/field-log`
  checks `color == ARGAND_COLOR_MONO` and changes its footer.

Give every colour in full; what a terminal shows of it is made here, at the end.
Most terminals get it in full, but not all: `NO_COLOR`, `ARGAND_COLORS`, a console and
an answer of the terminal give fewer (`docs/OVER-SSH.md`). A design that relies on two close dark
colours (a panel on a background) then becomes one colour.

## Seeing a lower colour depth before a user does

`<argand/color_reduction.h>` rewrites every colour of a finished frame to
the nearest colour of a palette: stock `ansi16` and `xterm256`, or any
palette of 1 to 256 colours. Use it as a frame post-process
(`argand_tree_set_post_process(tree, argand_color_reduction_frame, &reduction)`) or
mount a reduction node (`argand_color_reduction_mount`). In a scene document it
is the `color-reduction` op (`reduction` or `colors`), a node that takes no
cells; place it inside a box that has room for a child, and render:

```json
{"op": "color-reduction", "id": "sixteen", "parent": "foot", "reduction": "ansi16"}
```

Observed with the test screen in `../examples/screen.json`: at `ansi16`
the two dark backgrounds both became black and the teal progress bar became
grey. The reduction uses squared distance between encoded sRGB bytes; the
indexed presenter uses `argand_palette_nearest`. Treat a reduction as a preview
of an indexed terminal, not as the same bytes.

## Glyphs the terminal cannot show

The presenter checks every glyph against the capabilities
(`glyph_supported` in `src/present.c`) and writes `?` (or `??` for a
two-column glyph) when the glyph cannot be shown in place:

- anything outside ASCII when `utf8` is false;
- braille (U+2800 to U+28FF) when `glyphs` lacks `ARGAND_GLYPH_SET_BRAILLE`;
- the half blocks `▀` and `▄` when `glyphs` lacks `ARGAND_GLYPH_SET_HALF_BLOCKS`;
- a glyph whose measured width under `capabilities.width` is not the number
  of columns the frame gave it, and a few clusters terminals are known to
  draw at the wrong width (a lone regional indicator, trailing Jamo).

A lone combining mark is drawn on a dotted circle (U+25CC) so it stays in
its own cell (`frame.h`).

`?` is the last resort, not a design. If a screen is meant to run where
UTF-8 or braille may be missing, switch the components to their ASCII
forms instead.

## ASCII forms of the stock components

Fields named `ascii` exist on the scene ops `panel`, `rule`, `wait`,
`progress`, `scrollbar`, `plot`, `digits` and on a `window`'s panel (listed
from `--help-doc` at this commit; ask it again rather than trusting this
list). In C they are `ascii` members of the options records in
`widgets.h`, `controls.h` and `plot.h`, and the skins have `ARGAND_RAMP_ASCII`
and `ARGAND_BORDER_ASCII` (`skin.h`). A host that finds `utf8` or `braille`
false sends the same commands again with `"ascii": true`; a later command
with the same `id` updates the element.

## Gradients on a terminal with fewer colours

A gradient fill with the target `cell` mixes the colours a terminal has with
the characters it has: shades, dots and eighths of a cell in place of bands.
It does so when it knows the terminal. A terminal host tells the tree as it
opens (`argand_tree_set_terminal_colors`, from the capabilities, the matte and
the palette); tell it yourself in a host of your own, or after the open to say
something else. One fill may be told by itself (`terminal` of
`ArgandGradientFill`, `depth` on the scene op). `argand_cell_fit_for`
(`cell_fit.h`) does one cell from samples of yours, in OKLab or in the space
you name.

- 256 or 16 colours: two entries of the palette to a cell.
- Monochrome: how much of the cell is filled is how light it is.
- No UTF-8: the ten characters ` .:-=+*#%@`.
- Ambiguous characters two wide: no block elements, so sextants, wedges,
  octants or dots.

Everything else is painted as in true colour, and the presenter reduces it.

## Widths: never measure by hand

A cell grid only lines up if every party agrees how many columns each
grapheme takes. `argand_glyph_measure(glyph, policy, &metrics)` (`text.h`)
measures one grapheme cluster under an `ArgandWidthPolicy` (ambiguous
characters and emoji each one or two columns) with the SDK's pinned Unicode
data (`argand_unicode_version()`). Use it, or the bindings' wrappers
(`MeasureGlyph` in Go, `sdk.measureGlyph` in TypeScript), instead of
`wcwidth`, string length or a font's advance. Labels take a `width` field
for the same policy.

The presenter measures each glyph again under `capabilities.width` and
draws `?` for a mismatch, so the policy the screen was laid out with and
the policy given to the presenter must be the same. The POSIX probe
suggests ambiguous one, emoji two. Where a user's terminal or font draws
ambiguous characters two wide, let the user choose the policy, and pass it
to both the components and the presenter.

## Motion: the host decides

`ArgandMotionPolicy` is `ARGAND_MOTION_FULL` or `ARGAND_MOTION_REDUCED` (`base.h`). It
is an argument to `argand_tree_tick`, `argand_scene_advance` and
`ArgandPosixHostOptions.motion`, and components read it in `update` and paint
(`argand_paint_motion`). What each component does with it is the component's
business; `argand_panel_pose_at`, for example, "selects the authored target"
under reduced motion.

There is nothing for a terminal host to probe: `ArgandTerminalCapabilities`
has no motion field and terminals report no preference. So a terminal
program takes a flag: `--reduced` in `argand_kit_app_run` and the players,
`--reduced-motion` in `examples/field-log`. A page reads the browser's
preference: `site/src/js/host.mjs` follows `matchMedia('(prefers-reduced-motion:
reduce)')` and its changes, and passes it to the module (`argand_kit_web_reduced`).
A window host can read the platform's accessibility setting through its
toolkit. Whatever the source, pass the same policy on every tick and
advance.

## The characters pictures are drawn in: also the host's choice

`argand_tree_set_glyph_style(tree, style)` draws everything that is sampled in
one set of characters, whatever each component asks for by itself: 3D
views, simulations, plots, big digits, layers, backdrops, skies, stages,
window backgrounds and sub-cell shades. The styles are `as-drawn` (each its
own), `cell`, `half-block`, `quadrant`, `sextant`, `octant`, `wedge`,
`braille` and `finest`; `argand_glyph_style_parse` reads those names, for a
setting or a flag.

- `half-block` and `braille` are in nearly every font. `quadrant` is in most.
  `sextant` and `wedge` need Unicode 13, `octant` Unicode 16 (2024). A
  terminal that draws these characters itself needs no font for them; the
  window and page hosts here do so too. No terminal answers what it can
  draw, so let the person choose.
- Text, borders and drawn characters stay. So does an image or an outline
  letter that was turned into cells before it was mounted.
- The next frame is painted whole, once. After that only what changes is.
- A scene's snapshot does not hold the style, and a restore keeps it.
- A component of your own that samples a picture reads
  `argand_paint_glyph_style(paint)`, and draws with
  `argand_glyph_style_or(style, its own)`.
