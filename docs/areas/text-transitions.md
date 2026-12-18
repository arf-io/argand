# Text transitions

A title can rain down, clatter into place like a station board, or stitch itself
together behind a comet. Text effects reveal, hide, move and recolour laid-out
text one grapheme cluster at a time, so an accent stays on its letter and an
emoji in one piece, on a clock the caller supplies. The SDK provides the
scheduling, sampling and painting, and 36 stock transitions, such as
`glyph-rain` or `station-board`, selected by name with a seed and
parameters from C, from a scene document or from Argand Stage. Every part of
a stock transition can be replaced, and an effect of your own is a set of
options and callbacks on the same record.

<!-- live: look text-reveal/glyph-rain, look text-reveal/comet-stitch, look text-reveal/station-board, look text-reveal/prism-weave -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/text_transition.h>`](../../include/argand/text_transition.h) | The stock transitions: `argand_text_transition_count`, `argand_text_transition_info` and `argand_text_transition_find` (names and descriptions), `argand_text_transition_create` and `argand_text_transition_effect` (a run over a text, as an `ArgandTextEffect`), `argand_text_transition_transform` and `argand_text_transition_schedule` (its callbacks, to wrap), `argand_text_transition_hue` and `argand_text_transition_wheel` (its inks) |
| [`<argand/text_effect.h>`](../../include/argand/text_effect.h) | `ArgandTextEffect`, `argand_text_effect_paint` (onto a surface), `argand_paint_text_effect` (inside a component's paint callback), `argand_text_pose_motion` and `argand_text_pose_noise` (stock pose helpers) |
| [`<argand/paint_view.h>`](../../include/argand/paint_view.h) | `argand_text_effect_view_mount` and `argand_text_effect_view_set`: a text effect as a mounted component on the tree clock |
| [`<argand/text_layout.h>`](../../include/argand/text_layout.h) | The layout an effect paints: graphemes, wide glyphs, bidirectional text and wrapping |
| [`<argand/color.h>`](../../include/argand/color.h), [`<argand/timeline.h>`](../../include/argand/timeline.h) | `argand_color_to_rgba_quantized`, `argand_rgba_rotate_hue`, and `argand_hash32` for seeded per-glyph values |

The [animated text contract](../CONTRACTS.md#animated-text-effects) defines
sampling, width, clipping and settlement.

## Stock transitions

```c
ArgandTextTransitionOptions options = {.position = {30, 18}, .width = 60, .screen = {120, 40}};
options.set = ARGAND_TEXT_TRANSITION_SET_DISTANCE;     /* replace the stock distance */
options.distance = 6;
ArgandTextTransition *run;
argand_text_transition_create(NULL, "glyph-rain", 2030, text, &options, &run);
ArgandTextEffect effect;
argand_text_transition_effect(run, &effect);
argand_text_effect_paint(&surface, options.position, layout, &paint, &effect);   /* at any elapsed time */
argand_text_transition_destroy(run);
```

A run is one transition over one text, the text the layout was made from.
`argand_text_transition_effect` returns the whole record: the schedule hook, the
pose transform, the trails, flattened ink, rounding and mix rules.

- **Parameters.** A zero `ArgandTextTransitionOptions` is the transition's
  stock. Duration, stagger, jitter, distance, scatter, variation, wind,
  overshoot, cycles, scramble rate, hue spread and trail length replace the
  stock value when their bit is in `set`, so an explicit zero is a value.
  Delay, batch size, easing, alphabet, order (`reverse_order`,
  `random_order`), `hide` and `local` are plain fields. Out-of-range or
  non-finite values are refused, as is an unknown name.
- **Profiles.** Each transition is `SCATTERED` (seeded jitter and varied
  durations, no trails until asked) or `SEQUENCED` (in order, two echo
  trails, a sweep of hue); the profile sets the stock parameters.
- **Placement models.** `CANONICAL` poses each cluster relative to its
  settled cell. `SOURCE` lets `glyph-fall` and `ash-type` travel away from
  their cells whether they reveal or hide. `SOURCE_PAINT` stamps glyphs at
  absolute, floored cells with an ink that drifts around a hue wheel, lays a
  sequenced run out by columns within `screen` and clips it to the
  screen's middle rows.
- **Accents, wide characters and emoji.** A cluster is always drawn whole: a
  letter keeps its combining marks and a family or a flag stays one picture.
  The marks and alphabet letters that stand in for a cluster are as wide as
  it is. A wide cluster takes the wide entries of `alphabet`, and shows
  itself where there are none (the stock alphabet has none).
- **Replacing parts.** `ink_at` replaces the ink of every pose; it receives
  the code point, the clock, the pose hue and the model, with the stock ink
  already filled in. The transform and schedule hook are public functions,
  so a transform of your own can call `argand_text_transition_transform` and
  then change the pose.

| Name | Profile | What it does |
|---|---|---|
| `direct-ink` | scattered | The whole text at once, settled, with no motion. |
| `ink-dissolve` | scattered | Each glyph fades in on its own seeded schedule. |
| `glyph-rain` | scattered | Glyphs fall into place from above with a seeded scatter and a sway of wind. Echo trails. |
| `cipher-resolve` | scattered | Each glyph scrambles through the alphabet, then resolves. |
| `station-board` | scattered | Each glyph flips through the alphabet like a split-flap board until it reaches its letter. |
| `ribbon-left` | scattered | Glyphs strike on one at a time, left to right. |
| `ribbon-right` | scattered | Glyphs strike on one at a time, right to left. |
| `travelling-line` | scattered | Glyphs slide in from the right across the width of the run. |
| `satellite-type` | scattered | Glyphs settle out of seeded orbits around their cells. Echo trails. |
| `star-map-type` | scattered | Glyphs gather from a seeded ring around the middle of the run. Echo trails. |
| `prism-stitch` | scattered | Alternate glyphs stitch in from opposite sides while their hue swings. |
| `gravity-loom` | scattered | Glyphs weave sideways as they rise into place. |
| `scanline-type` | scattered | A rule crosses each cell before its glyph appears, jittering sideways. |
| `elastic-type` | scattered | Glyphs rise into place and wobble on an elastic overshoot. |
| `keystep` | scattered | Glyphs strike on one at a time in typing order. |
| `curtain-type` | scattered | The two halves of the run slide in from both edges like a curtain. |
| `glyph-fall` | scattered | Glyphs drop under gravity with a drift of wind. |
| `ash-type` | scattered | Glyphs drift, crumble into ash and fade. |
| `instant-ink` | sequenced | The whole text at once, settled, with no motion. |
| `velvet-dissolve` | sequenced | A smooth fade, glyph after glyph. |
| `skyfall-type` | sequenced | Glyphs fall in from above in sequence, with scatter, wind and echoes. |
| `static-resolve` | sequenced | Glyphs flicker as static through the alphabet, then resolve in sequence. |
| `departure-board` | sequenced | A split-flap board: each glyph steps through the alphabet and lands on its letter. |
| `weft-left` | sequenced | Glyphs slide in from the left as they fade in. |
| `weft-right` | sequenced | Glyphs slide in from the right as they fade in, the last one first. |
| `rising-ink` | sequenced | Glyphs rise into place from below. |
| `falling-ink` | sequenced | Glyphs descend into place from above. |
| `ticker-type` | sequenced | The text slides in from the right like a ticker. |
| `iris-type` | sequenced | The text opens out from the middle of the run like an iris. |
| `constellation-type` | sequenced | Glyphs spiral in from seeded orbits while their hue settles. Echo trails. |
| `prism-weave` | sequenced | Glyphs weave in three phases above and below, with a spread of hue. Echo trails. |
| `ink-tide` | sequenced | A wave carries the glyphs in on the wind. |
| `comet-stitch` | sequenced | Glyphs arc in from the left like comets, trailing echoes and hue. |
| `orbital-type` | sequenced | Glyphs circle into place on a shared orbit. Echo trails. |
| `folded-type` | sequenced | Alternate glyphs unfold from opposite sides and drop into place. |
| `zipper-type` | sequenced | Alternate glyphs close in from above and below like a zipper. |

In a scene document, a `text-effect` element names one with `transition`
and gives its parameters in `transitionOptions` (`seed`, `phase`, `model`,
`durationUs`, `staggerUs`, `jitterUs`, `delayUs`, `batchSize`, `distance`,
`scatter`, `variation`, `wind`, `overshoot`, `cycles`, `scrambleHz`,
`hueSpread`, `trailLength`, `easing`, `alphabet`, `reverseOrder`,
`randomOrder`, `local`, `screen`). An absent member is the stock. The
element's `layout.columns.max` is the width, `position` the origin,
`foreground` the ink and `startUs` the clock. `transition` replaces
`effect`; a command with both is refused.

`durationUs` is the time of one cluster. Clusters start one after another
and `variation` makes some slower, so the run is over later. The scene's
info gives that time as the element's `endsUs`: from then on the words are
settled (or gone, when the phase hides them). A host that stops drawing a
text must wait for it. With `staggerUs`, `jitterUs` and `variation` at zero
the run ends at `startUs + delayUs + durationUs`. Glyphs travel to their
places and are drawn anywhere in the element's bounds on the way;
`distance` and `scatter` at zero keep them close.

```json
{"op": "text-effect", "id": "title", "text": "Argand Ink 2030",
 "layout": {"columns": {"max": 60, "bounded": true}, "wrap": "cluster"},
 "position": {"x": 30, "y": 18}, "foreground": "#71c2bc",
 "transition": "comet-stitch", "transitionOptions": {"trailLength": 8, "seed": 7}}
```

Argand Stage's TRANSITIONS group has six of them ready to place.

## Options of an effect of your own

All fields of `ArgandTextEffect` are zero for the stock behaviour.

- **Visibility and order.** `visibility` is `ARGAND_TEXT_REVEAL`, `ARGAND_TEXT_HIDE`
  or `ARGAND_TEXT_VISIBLE`. `order` walks clusters in logical or visual order,
  forwards or backwards.
- **Timing.** `delay_us`, `duration_us` and a seeded `ArgandTrackSchedule`
  stagger. `schedule_hook` replaces the schedule with an unquantized start
  and duration per cluster.
- **Glyphs.** `glyphs` keeps the authored glyphs, scrambles them, or flips
  them through an alphabet at a set rate.
- **Pose.** `transform` is a callback that moves, recolours or hides each
  cluster. With `transform_all` it also runs before a cluster starts and
  after it settles.
- **Trails.** `trails.mode` draws earlier-time history layers
  (`ARGAND_TEXT_TRAIL_HISTORY`) or same-time echoes (`ARGAND_TEXT_TRAIL_ECHO`,
  `ARGAND_TEXT_TRAIL_ECHO_RISING`).
- **Colour and ink.** `hue` rotates the foreground in HSL or OKLab, with
  `quantize` choosing the byte rounding. `ink = ARGAND_TEXT_INK_FLATTEN` writes
  opaque ink mixed over the colour the cell already shows, with `mix`
  choosing the rules from `<argand/mix.h>`.
- **Placement.** `rounding` rounds sub-cell offsets to nearest, half up or
  down.

[Text effect recipes](../TEXT-RECIPES.md) has a worked reveal and the
formula of every stock transition.

## The example

`examples/text-transitions` plays the stock transitions from the command
line: it parses its keys into `ArgandTextTransitionOptions`, picks one of four
material colours for the ink, and paints the effect the SDK returns over a
backdrop.

```sh
cmake -S examples/text-transitions -B build-text -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-text
./build-text/text_transitions glyph-rain --time-ms 700
./build-text/text_transitions station-board --phase hide --time-ms 500 --dump hide.tsv
./build-text/text_transitions comet-stitch --set trailLength=8 --run 'prism-weave;y=22'
```

Without `--dump` the frame is printed as ANSI text. `--dump` writes one
`x y scalar fg bg` line per cell. `--set` changes a parameter of the first
run, `--run` adds another run, and `--reduced` applies reduced motion.

## Tests

| Test | What it checks |
|---|---|
| `text_effect` ([`tests/consumer/text_effect.c`](../../tests/consumer/text_effect.c)) | Glyph substitution, bidirectional text and settlement, transforms, trails and atomic failure, motion sampling, travel, and the mounted component's measure, layout, update and paint |
| `text_effect_options` ([`tests/consumer/text_effect_options.c`](../../tests/consumer/text_effect_options.c)) | The schedule hook, all-phase transforms, echo and rising-echo trails, rounding, flattened ink, OKLab hue with quantization, easings, recolouring and validation; each case also shows the stock path behaving differently |
| `text_transition` ([`tests/consumer/text_transition.c`](../../tests/consumer/text_transition.c)) | Every name resolves and is described; every transition, revealing and hiding in both placements, changes cells during its run and ends settled or empty; `local` and reduced motion settle; parameters, the ink hook, hue and wheel change frames; unknown names and out-of-range options are refused; the scene's `transition` field paints the same frames as the C call for one case per option; help lists all 36 names in order |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `text-glyph-rain.json` (the `text-transition` callback), `text-comet-stitch.json` and `text-glyph-fall-paint.json` (the `transition` field) in `examples/scene-json/scenes` render the same cells as `text_transitions` at 300, 600 and 1100 ms |
