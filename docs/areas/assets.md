# Assets: fonts, cell art, palettes, materials and numerics

The great lettering of the bulletin-board days is still around, in TheDraw
fonts, and the SDK reads them and draws them as cell art. It reads TrueType and
CFF fonts too, and draws their letters by coverage on the sample grid, so a
headline can be as large as your window. It decodes ANSI art and reads named
palettes, and it paints any node through a material, which is a colour that can
vary with position, index and time. There are 24 stock materials to call by
name, from moving OKLCH hues to pattern fields such as plasma, aurora and
chevrons. The bundled math gives the same bits on every platform, so a frame
drawn from the same inputs is the same everywhere.

<!-- live: scene examples/scene-json/scenes/tdf-text.json, look cell-art -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/tdf.h>`](../../include/argand/tdf.h) | `argand_tdf_decode` (every font of a `.tdf` file: colour, block and outline), `argand_tdf_font_count`, `argand_tdf_font_info`, `argand_tdf_render` into cell art, `argand_cp437_scalar` |
| [`<argand/outline_font.h>`](../../include/argand/outline_font.h) | `argand_outline_font_decode` (TrueType `glyf` and CFF outlines), metrics, kerning, `argand_outline_text_measure`, `argand_outline_text_draw` onto an `ArgandCanvas` |
| [`<argand/cell_art.h>`](../../include/argand/cell_art.h) | `ArgandCellArt`, `argand_cell_art_decode_ansi`, `argand_cell_art_from_words`, `argand_surface_cell_art`, `argand_paint_cell_art`, and the component `argand_cell_art_mount` |
| [`<argand/palette.h>`](../../include/argand/palette.h) | `argand_palette_set_decode_json` (the `palettes.json` format; the SDK ships forty-eight in `palettes/argand.json`), `argand_palette_set_find`, `argand_color_parse_hex`, `argand_palette_xterm` |
| [`<argand/material.h>`](../../include/argand/material.h), [`<argand/paint_sample.h>`](../../include/argand/paint_sample.h) | `argand_material_hook` paints everything a node writes, text included, from an `ArgandPaint`; `ArgandPaintTrack` and channel paints for colours that move |
| [`<argand/pattern_material.h>`](../../include/argand/pattern_material.h) | The 24 stock materials (`argand_material_stock_count`, `_info`, `_find`, `argand_material_stock` with `ArgandMaterialStockOptions`, `argand_material_stock_bind`, `argand_material_stock_hook`) and the pattern material (`ArgandPatternMaterial`, `argand_pattern_material_defaults`, `_valid`, `_field`, `_palette`, `_color`, and the samplers `argand_pattern_material_paint`, `_point_paint`, `_palette_paint`) |
| [`<argand/color.h>`](../../include/argand/color.h) | `ArgandColorEffect` and `argand_rgba_apply_effects`: invert, opacity, grayscale, exposure, contrast, gamma, posterize, threshold, hue, saturate and brightness, applied in order; `argand_colors_apart` for colours that tell things apart, and `argand_color_contrast` |
| [`<argand/numeric.h>`](../../include/argand/numeric.h) | `argand_sin`, `argand_cos`, `argand_tan`, `argand_atan`, `argand_atan2`, `argand_exp`, `argand_log`, `argand_pow`, `argand_cbrt`, `argand_hypot` and more from fdlibm 5.3; table and series trigonometry; `ArgandMath` to choose a source per component |

## The forty-eight palettes

`palettes/argand.json` (installed to `share/argand/palettes`) holds
forty-eight named palettes, each four to sixteen colours in order with a
background and an ink that read together. Decode them with
`argand_palette_set_decode_json`, or put them in a scene as a `palette-set` and
name one from a paint:

```json
[{"op": "palette-set", "id": "argand", "json": [ ... the file ... ]},
 {"op": "paint", "id": "dreams", "kind": "palette", "field": {"pattern": "plasma", "scaleX": 60, "scaleY": 20},
  "palette": {"named": {"set": "argand", "palette": "neon-dreams"}, "address": "reflect"}}]
```

| Group | Palettes |
|---|---|
| signature | `smart-dark`, `black-creme`, `lavender-hush`, `sage-embers`, `amethyst` |
| elemental | `molten-lava`, `moss`, `tidal`, `storm`, `ember` |
| neon | `neon-dreams`, `vapor`, `acid-lime`, `hotline`, `arcade` |
| playful | `primary-kitsch`, `rainbow-bright`, `pistachio`, `blueberry` |
| neutral | `millennial-gray`, `pearl`, `cashmere` |
| corporate | `saas-blue` |
| metal | `copper`, `gold`, `rose-gold`, `titanium`, `oxidized` |
| seasonal | `autumn`, `winter`, `spring`, `summer` |
| cosmic | `stellar`, `redshift`, `ion`, `nebula`, `aurora`, `sunset` |
| subtle | `event-horizon`, `opal`, `inkwash`, `blackberry`, `warm-shadow` |
| legacy | `ansi16`, `ansi-earth`, `phosphor`, `amber`, `mono-blue` |

They are not the page palettes of `<argand/page_palette.h>`, which give a
whole screen its sixteen colours by role. Five names are in both (`tidal`,
`copper`, `pearl`, `ember`, `moss`), with colours of their own in each. The
Gallery's Palettes room shows all forty-eight moving
(`argand-gallery --exhibit ramps --inside`).

## Colours made to tell things apart

The lines of a plot, the authors of a log, the lanes of a history: they need as
many colours as there are, none louder than another, each far from the ones
before it, and all of them readable on the ground. `argand_colors_apart` makes
them at one lightness and one chroma in OKLCH. Each new hue halves the widest gap
that is left, so a colour that something has stays its own when more join. On a
ground it holds a contrast: 3 to 1 when you say nothing, 4.5 to 1 for small text.
A light ground makes all of them darker by the same amount, and a contrast that no
lightness has is refused.

An entry of a palette file can be made of them. In place of `colors` it has
`apart` with a `count`, and `contrast`, `lightness`, `chroma` and `turn` (degrees
that all hues are turned by) as you like; the ground is its `background`:

```json
[{"op": "palette-set", "id": "ours", "json": [
   {"id": "runs", "background": "#faf8f0", "apart": {"count": 8, "contrast": 4.5}}]},
 {"op": "paint", "id": "runs", "kind": "palette", "field": {"pattern": "linear", "scaleX": 40, "scaleY": 1},
  "palette": {"named": {"set": "ours", "palette": "runs"}}}]
```

## TheDraw fonts and tdfiglet

A TheDraw `.tdf` file is a chain of fonts, each drawing the characters
`!` to `~` as cells of CP437 characters: colour fonts store a character and
a DOS attribute per cell, block fonts a character drawn in the caller's
colours, outline fonts a code that the caller's style maps to box-drawing
characters. `argand_tdf_render` lays a line of text out in one font, with
extra spacing, a space width, ink and paper, transparent blanks and iCE
colours.

The reader follows the font layout documented by
[tdfiglet](https://github.com/arf-io/tdfiglet), the SDK author's fork of the
tdfiglet figlet for TheDraw fonts. It renders colour, block and outline
fonts in the terminal, reads files that hold several fonts (`-L` lists
them), decodes descenders, and documents the file format in its
[`docs/TDF-CLASSIC.md`](https://github.com/arf-io/tdfiglet/blob/master/docs/TDF-CLASSIC.md).
Both read the same font types and iCE colours. The tdfiglet repository
carries a font collection of 1198 `.tdf` files holding 3711 fonts, in
[`fonts/`](https://github.com/arf-io/tdfiglet/tree/master/fonts) (1071
files) and [`unused-fonts/`](https://github.com/arf-io/tdfiglet/tree/master/unused-fonts)
(127). `argand_tdf_decode` reads all 1198 files, 3711 fonts in all, and
`argand_tdf_font_info` gives each font's name, kind and height. It reads the
descender mark as the format describes: byte `0x26` followed by a row
separator or the end of a glyph takes no cell (and no attribute in a
colour font), any other `0x26` is an ampersand, and rows below a glyph's
declared height are drawn as descenders, so the tails of `Q`, `g` and `y`
and of a comma appear. tdfiglet is the quick way to look through the
collection and pick a font before loading it here.

Argand Stage loads these fonts by their path in that repository, such as
`fonts/fraktur.tdf`. A font resource offers the collection as a searchable
list ("from tdfiglet's fonts"), and a `tdf-text` element's font field lists
it beside the screen's own fonts; a path typed, pasted or dragged onto the
terminal works too, as does a plain `.tdf` file on disk. The fonts are not
part of this repository (its `apps/studio/tdfiglet-fonts.txt` holds their
names only), and the collection does not state their licence. A path is
read from a clone of tdfiglet when `ARGAND_TDFIGLET` names one, otherwise
from Argand Stage's cache (`$XDG_DATA_HOME/argand/tdfiglet`), otherwise
fetched once with the system's `curl` from
`https://raw.githubusercontent.com/arf-io/tdfiglet/master/` and kept in the
cache; `ARGAND_TDFIGLET_URL` names another address. Without curl or a
network Argand Stage says which, and that a clone works offline. On the web
page the page fetches the file and keeps it in the browser. The font
becomes part of the screen (the `tdf-font` resource's `base64`), and an
export's README names where each font came from.

## Stock materials

`argand_material_stock(name, options, &material)` fills a record that is ready
to install on any node:

```c
ArgandStockMaterial material;
argand_material_stock("pattern-aurora", NULL, &material);
material.hook.origin = (ArgandCellPoint){8, 5};   /* the node's place on screen */
const ArgandPaintHook hook = argand_material_stock_hook(&material);
argand_tree_set_paint_hook(tree, node, &hook);
```

The options are a seed (for the random tracks), a pattern period, a
palette and a base colour; zero is stock. Every member of the record can
then change: the ink paint, the hook's conversion, mixing and effects, and
the pattern record, whose `field` and `palette_hook` replace the stock
formulas. A record points into itself, so bind a copy before drawing it.

The channel materials move colour channels over time; the pattern
materials draw an integer field over cells (positions in 256ths of a cell,
shares in thousandths, a pinned 1024-step sine), so a pattern draws the
same cells on every platform. Its focus slows the clock and fades the
colour with distance, measured by rows, columns, radially or across a
diagonal band; its colour comes from its palette (looped, mirrored or in
steps, linear or smoothstep), a hue wheel or three phase-shifted sines.
The general `ArgandPaintField` patterns of `<argand/paint_sample.h>` share
the geometry of some kinds but sample in floating point, so the pattern
materials keep their own formula.

| Name | Look | Kind |
|---|---|---|
| `oklch-hue` | OKLCH at lightness 0.76 and chroma 0.08, its hue turning 90 degrees a second. | channels in OKLCH |
| `oklch-breathe` | OKLCH violet whose lightness breathes between 0.45 and 0.9. | channels in OKLCH |
| `oklab` | OKLab at lightness 0.72 with its a axis swinging between green and red. | channels in OKLab |
| `hsl` | HSL at saturation 0.6 and lightness 0.62, its hue turning 120 degrees a second. | channels in HSL |
| `hsv` | HSV at saturation 0.5 and value 0.9, its hue turning backward 60 degrees a second, smoothed. | channels in HSV |
| `rgb` | sRGB whose red bounces and blue loops on a two-second ease-out. | channels in sRGB |
| `linear-rgb` | Linear-light RGB whose red bounces over teal. | channels in linear sRGB |
| `cmyk` | CMYK whose magenta loops through its range each 3.3 seconds. | channels in CMYK |
| `indexed` | Five neon colors stepped through twice a second. | channels in 5 indexed colours |
| `gradient` | A loop through cyan, violet and amber in OKLCH, once every four seconds. | channels in OKLCH, 3 stops |
| `random` | An OKLCH hue held at a seeded random level, drawing the next after three minutes. | channels in OKLCH |
| `smooth-random` | An OKLCH hue easing between seeded random levels three minutes apart. | channels in OKLCH |
| `pattern-solid` | The flat base color, warm black. | pattern `solid`, palette black-creme |
| `pattern-linear` | Neon bands sliding across the columns. | pattern `linear`, palette neon-dreams |
| `pattern-diagonal` | Lava colors running down a diagonal. | pattern `diagonal`, palette molten-lava |
| `pattern-wave` | Blue bands bent by a travelling sine. | pattern `wave`, palette saas-blue |
| `pattern-rotating-linear` | Rainbow bands turning about the pivot. | pattern `rotating-linear`, palette rainbow-bright |
| `pattern-plasma` | Four sines in velvet colors. | pattern `plasma`, palette smart-dark |
| `pattern-concentric` | Copper rings spreading from the focus. | pattern `concentric`, palette copper |
| `pattern-moire` | Lavender interference of two close gratings. | pattern `moire`, palette lavender-hush |
| `pattern-aurora` | Green and violet curtains rippling down the rows. | pattern `aurora`, palette aurora |
| `pattern-interference` | Three crossing sines in vapor pastels. | pattern `interference`, palette vapor |
| `pattern-chevrons` | Primary-colored chevrons marching down. | pattern `chevrons`, palette primary-kitsch |
| `pattern-diamond` | Gold diamonds widening from the focus. | pattern `diamond`, palette gold |

A scene document names one on the `material` resource:

```json
{"op": "material", "id": "ink", "stock": "pattern-plasma", "origin": {"x": 8, "y": 5},
 "stockOptions": {"periodMs": 2000, "focus": "row", "focusY": 1280}}
```

`stockOptions` takes `seed`, `periodMs`, `palette` and `base` and every
pattern member (`kind`, `focus`, `scale`, `rotation`, `wrap`, `color`, ...);
the resource's other fields, when present, replace the stock's. A `paint`
resource takes `stock` and `stockOptions` for the ink alone. Argand Stage's
MATERIALS group has a starter for each.

## Options

- **Cell art.** Opacity, and the flatten and mix rules of `<argand/mix.h>`
  that decide how art mixes over the cell beneath.
- **Outline text.** A coverage threshold or alpha, oversampling, aspect,
  tracking and kerning; 16 scanlines per sample row by default.
- **Materials.** The sample origin, the `ArgandRgbaConversion` (gamut policy,
  byte rounding, chroma steps), the repaint cadence, and mix rules for fills
  and glyphs.
- **Colour on any component.** A material record also carries an index
  step (a hue or palette walks along a label's characters, or a fill's
  cells), composite options for ink and fill (27 blend modes and the
  Porter-Duff operators, in a chosen space; glyphs beneath a blended fill
  show through it) and colour-effect lists for ink and fill. No callback
  is involved, and a scene document sets them as fields of `material`.
- **Numerics.** The libraries build with `-ffp-contract=off -fno-fast-math`
  (`/fp:precise` on MSVC). Callers that carry their own formulas should use
  the same flags. `tools/use_bundled_math.py --check` reports any libm call
  in `src/` that the bundled math does not cover.

## The example

`examples/asset-lab` builds its own TheDraw and TrueType fonts from a 3 × 5
letter design, so no third-party font is needed.

```sh
cmake -S examples/asset-lab -B build-asset -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-asset
./build-asset/asset_lab                      # everything, to the terminal
./build-asset/asset_lab tdf ARGAND --dump tdf.tsv
./build-asset/asset_lab ttf Argand
./build-asset/asset_lab cell-art 0.5
./build-asset/asset_lab materials            # the SDK's stock material names
./build-asset/asset_lab material oklch-hue 1250000
./build-asset/asset_lab material pattern-aurora 900000 --widget text
./build-asset/asset_lab write-tdf lab.tdf    # the example's font, for other tools
```

## Tests

| Test | What it checks |
|---|---|
| `tdf` ([`tests/consumer/tdf.c`](../../tests/consumer/tdf.c)) | Decoding each font kind, lettering, release and malformed input |
| `outline_font` ([`tests/consumer/outline_font.c`](../../tests/consumer/outline_font.c)) | Table reading, glyphs, drawing, release and malformed input |
| `cell_art` ([`tests/consumer/cell_art.c`](../../tests/consumer/cell_art.c)) | ANSI and word decoding, budgets, malformed input and composition inside a tree |
| `palette` ([`tests/consumer/palette.c`](../../tests/consumer/palette.c)) | Decoding, lookup, malformed JSON and release |
| `material` ([`tests/consumer/material.c`](../../tests/consumer/material.c)) | Math sources, tracks, channel colours, the material hook on a running tree and mixing |
| `pattern_material` ([`tests/consumer/pattern_material.c`](../../tests/consumer/pattern_material.c)) | Every stock material by name, motion and stillness, pinned frames, parameters and refusals, replaceable formulas, copied records, and the scene resources drawing the C calls' frames |
| `component_color` ([`tests/consumer/component_color.c`](../../tests/consumer/component_color.c)) | Colour effects, a material stepping along a label's characters, and blend modes on a stock component's fills, ink and fill paint, in C and from a scene document |
| `numeric` ([`tests/consumer/numeric.c`](../../tests/consumer/numeric.c)) | Pinned result bits for every bundled function, and C99 Annex F special values |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `tdf-text.json`, `material-label.json` and the five `material-stock-*.json` documents render the same cells as `asset_lab tdf` and `asset_lab material` |

The decoder tests also feed truncated and bit-flipped input and fail
allocations one at a time. Configure with `-DARGAND_SANITIZE=ON` to run
them under the address and undefined-behaviour sanitizers.
