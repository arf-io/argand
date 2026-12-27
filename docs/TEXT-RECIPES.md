# Text effect recipes

A word can fade in letter by letter, come up out of a scramble, or fall into place
one character at a time. These are effects you put together yourself. For the 52
that come ready, by name, go to
[stock transitions](#the-52-named-transitions). An effect paints a text
layout, the same one you measured with. For each frame set
`ArgandTextPaintOptions.elapsed_us` to how long it has been running, say whether
motion is full or reduced, and paint. Inside a component's paint callback, use
`argand_paint_text_effect`.

This reveal gives each visible grapheme a 75 ms fade, with starts 24 ms
apart in logical reading order. While the fade runs, the accent glyphs
rotate every 15 ms. A grapheme with no matching-width accent keeps its
authored glyph.

```c
#include <argand/text_effect.h>

ArgandResult paint_title(const ArgandSurfaceView *surface, const ArgandTextLayout *layout,
                     ArgandTimeUs elapsed, ArgandMotionPolicy motion)
{
    static const ArgandByteView alphabet[] = {{"*", 1}, {"+", 1}, {".", 1}};
    const ArgandTextEffect effect = {
        .duration_us = 75000,
        .schedule = {.stagger_us = 24000},
        .opacity_easing = ARGAND_EASE_OUT,
        .glyphs = {ARGAND_TEXT_FLIPBOARD, alphabet, 3, 15000, 0},
        .seed = 42
    };
    const ArgandTextPaintOptions paint = {
        .base = {.color = {.foreground = {218, 221, 224, 255}}},
        .elapsed_us = elapsed,
        .motion = motion
    };
    return argand_text_effect_paint(surface, (ArgandCellPoint){2, 1}, layout, &paint, &effect);
}
```

Set `visibility` to `ARGAND_TEXT_HIDE` to run an exit, and schedule its start
from the caller's clock. A trail example is `.trails = {2, 16000, .5}`,
which draws history layers 16 ms apart.

## The 52 named transitions

`<argand/text_transition.h>` holds 52 stock transitions, selected by
name. Each is an ordinary effect record over public options. In sixteen of
them, `gather` to `fall-and-return`, the letters
[leave their place](areas/text-transitions.md#letters-that-leave-their-place),
and the record holds data. In the other 36 a formula moves each letter about
its own cell, and `argand_text_transition_effect` returns:

```c
const ArgandTextEffect effect = {
    .visibility = hide ? ARGAND_TEXT_HIDE : ARGAND_TEXT_REVEAL,
    .seed = seed,
    .trails = {.count = trail_length, .decay = 1, .mode = ARGAND_TEXT_TRAIL_ECHO},
    .transform = argand_text_transition_transform,   /* the per-transition pose formula */
    .context = run,
    .schedule_hook = argand_text_transition_schedule, /* delay and duration per cluster, unquantized */
    .transform_all = true,           /* poses before onset and after settling too */
    .ink = ARGAND_TEXT_INK_FLATTEN,      /* opaque encoded-sRGB ink over the cell's apparent color */
    .rounding = ARGAND_TEXT_ROUND_HALF_UP,
};
```

How those 36 are built (profile 0 is `ARGAND_TEXT_TRANSITION_SCATTERED`, profile 1
`ARGAND_TEXT_TRANSITION_SEQUENCED`):

- **Clock.** The schedule hook returns `start_us` and `duration_us` from the
  transition's formula. That is `delay + floor(rank / batch) * stagger`, plus a
  seeded jitter for profile 0, and the duration divided (profile 0) or
  multiplied (profile 1) by a seeded variation. The transform reads
  `sample->progress` as raw progress and `sample->age_us` as the time since
  onset. It eases progress itself, with smooth easing (`ARGAND_SMOOTH`) as the
  default.
- **Seeded unit.** `argand_hash32(seed ^ ((index + 1) * 0x9e3779b9)) / 2^32`.
  The index is the code-point index, and a newline takes one.
- **Phases.** With `transform_all`, the transform sees `ARGAND_DELAYED`,
  `ARGAND_RUNNING` and `ARGAND_FINISHED`.
  - A finished cluster settles at opacity 1 (show) or 0 (hide). For
    profile 0 it keeps its hue `index * hueSpread`.
  - Before onset, profile 0 hides already show their substituted glyphs.
    Profile 1 hides show the authored glyph in place.
- **Echo trails.** For skyfall, constellation, prism-weave, comet-stitch
  and orbital, layer n moves by `(-wind * .15 * n, -/+ .45 * n)` and its
  opacity is multiplied by `away / (n + 2)`.
- **Color.** The base foreground is the options' ink, stock
  OKLCH(.76, .08, 190), which is `0x71c2bc`. The hue shift
  rotates OKLab a/b by a table sine and cosine, and the transform
  passes the result as the pose's `recolor` color. Opacity then mixes that
  color into the backdrop.
  - The table is `round(sin(2πi/4096) · 2^30)`, linearly interpolated.
  - The conversion uses `argand_color_convert` and `argand_color_to_rgba_quantized`
    with chroma reduction and `ARGAND_QUANTIZE_LINEAR`.
  - `ARGAND_TEXT_HUE_OKLAB` with `ARGAND_QUANTIZE_LINEAR` does the same rotation with
    libm trigonometry, which can round one channel differently.

[`recipes/text.tsv`](recipes/text.tsv) lists the per-identity formula for each
algorithm and profile. In it, `r` and `b` are seeded
units, `p` is eased progress, `raw` is linear progress and `away` is `1 - p`
for show or `p` for hide.

| Catalogue reference | Algorithm / profile |
|---|---:|
| `text/direct-ink` | 0 / 0 |
| `text/ink-dissolve` | 1 / 0 |
| `text/glyph-rain` | 2 / 0 |
| `text/cipher-resolve` | 3 / 0 |
| `text/station-board` | 4 / 0 |
| `text/ribbon-left` | 5 / 0 |
| `text/ribbon-right` | 6 / 0 |
| `text/travelling-line` | 7 / 0 |
| `text/satellite-type` | 8 / 0 |
| `text/star-map-type` | 9 / 0 |
| `text/prism-stitch` | 10 / 0 |
| `text/gravity-loom` | 11 / 0 |
| `text/scanline-type` | 12 / 0 |
| `text/elastic-type` | 13 / 0 |
| `text/keystep` | 14 / 0 |
| `text/curtain-type` | 15 / 0 |
| `text/glyph-fall` | 16 / 0 |
| `text/ash-type` | 17 / 0 |
| `text/instant-ink` | 0 / 1 |
| `text/velvet-dissolve` | 1 / 1 |
| `text/skyfall-type` | 2 / 1 |
| `text/static-resolve` | 3 / 1 |
| `text/departure-board` | 4 / 1 |
| `text/weft-left` | 5 / 1 |
| `text/weft-right` | 6 / 1 |
| `text/rising-ink` | 18 / 1 |
| `text/falling-ink` | 16 / 1 |
| `text/ticker-type` | 7 / 1 |
| `text/iris-type` | 19 / 1 |
| `text/constellation-type` | 9 / 1 |
| `text/prism-weave` | 20 / 1 |
| `text/ink-tide` | 21 / 1 |
| `text/comet-stitch` | 22 / 1 |
| `text/orbital-type` | 8 / 1 |
| `text/folded-type` | 23 / 1 |
| `text/zipper-type` | 24 / 1 |

The [animated text contract](CONTRACTS.md#animated-text-effects) defines
sampling, grapheme width, clipping and settlement. The [installed text effect
consumer](../tests/consumer/text_effect.c) exercises recipes in both mounted and
surface paint paths, and the [options consumer](../tests/consumer/text_effect_options.c)
covers the options above.
