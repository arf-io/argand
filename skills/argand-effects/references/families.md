# The effect families

Contents: [listing](#listing-names-and-what-they-take) ·
[text transitions](#text-transitions) ·
[window transitions](#window-transitions) ·
[window backgrounds](#window-backgrounds) ·
[weather and surface fields](#weather-and-surface-fields) ·
[skies and starfields](#skies-and-starfields) ·
[prompt materials](#prompt-materials) ·
[stock materials](#stock-materials) ·
[stage backgrounds](#stage-backgrounds) ·
[stage inks](#stage-inks) · [widget looks](#widget-looks) ·
[colour reductions](#colour-reductions) · [page palettes](#page-palettes)

For each family: what it is for, where a document names it, how to list
its names and parameters, and what to watch for. Counts and names are not
copied here; get them from the build (SKILL.md, "Find what exists"). Every
statement about behaviour comes from the header named, or was observed
with `scene_json` at the commit this skill was written against.

## Listing names and what they take

Every family header has the same three listing functions: a `count`, an
`info` (at least `name` and `description`) and a `find` that refuses an
unknown name with `ARGAND_RESULT_INVALID_ARGUMENT`. Page palettes use
`argand_page_palette_get` in place of `info`. Some `info` records carry more:
`ArgandTextTransitionInfo.profile` and `.trails`, `ArgandWindowTransitionInfo.kind`,
`ArgandWeatherInfo.kind` and `.parameters` (the `ArgandWeatherSet` bits a weather
takes), `ArgandStockMaterialInfo.pattern`.

A ten-line program prints them; this one lists the weathers with the
parameters each takes (link it with `Argand::spatial`):

```c
#include <argand/weather.h>
#include <stdio.h>

int main(void)
{
    for (size_t i = 0; i < argand_weather_count(); ++i) {
        ArgandWeatherInfo info;
        if (argand_weather_info(i, &info) == ARGAND_RESULT_OK)
            printf("%-20s %s  takes 0x%05x  %s\n", info.name, info.kind == ARGAND_WEATHER_STEPPED ? "stepped" : "painted",
                   (unsigned)info.parameters, info.description);
    }
    return 0;
}
```

In a document, the help text of each options field gives the stock value
of every member ("absent: 0.6") and its range; an out-of-range value is
refused with the field's path.

## Text transitions

For text that arrives or leaves: a status that changed, a title, a
message. Header `<argand/text_transition.h>`; page
`docs/areas/text-transitions.md`; starters in `TRANSITIONS`.

- **Named** with `transition` on a `text-effect`; parameters in
  `transitionOptions` (`seed`, `phase` show or hide, `durationUs`,
  `staggerUs`, `distance`, `scatter`, `alphabet`, `easing` and more).
  `startUs` is when its clock starts, `doneUs` stops repainting that long
  after the start, `frameUs` zero repaints every 16 ms. `transition`
  replaces `effect` (an effect as data); a command with both is refused.
- **Profiles.** Each name is `SCATTERED` (seeded jitter, varied durations)
  or `SEQUENCED` (in order, two echo trails, a hue sweep); the profile
  sets the stock parameters, listed at the top of the header.
- **Paths.** From `gather` on, `info.path` is set: the letters leave their
  place and keep the text's colours. Your own go in `effect` as `path`,
  `light`, `sparks` and `extras` (`<argand/text_path.h>`), with the orders
  `rows` to `spread` for who begins when.
- **Room.** Poses draw only inside the element's cells. See
  [choosing-and-combining.md](choosing-and-combining.md#where-a-transition-travels)
  for which names leave their row.
- **Reduced motion** draws the settled text at once for a reveal and
  nothing for a hide, without trails (docs/CONTRACTS.md, "Animated text
  effects").

## Window transitions

For a panel that appears or goes: an alert, a detail view, a dialog.
Header `<argand/window_transition.h>`; page `docs/areas/windows.md`;
starters in `WINDOWS`.

- **Named** with `transition` on an item of a `panel-mesh` element's
  `meshes`; parameters in that item's `transitionOptions`. The item needs a
  `source` (a `frame` resource: the window's cells), a `region` of it and
  a `viewport` in the element's cells. Without a viewport nothing is drawn.
- **Timing is the caller's.** The element's `clock` (usually
  `{"expression": {"time": "us"}}`) runs the transition over `durationUs`,
  smoothstep eased; `repeatUs` starts it over; `phase` is `enter` or
  `exit`; `visibility` holds it at a fixed point instead of the clock.
- **Size.** `width` and `height` are world units and the camera decides
  how many cells that is. Tune them until the settled frame shows the
  texture one cell to one cell; otherwise rows or columns are doubled or
  dropped.
- **Kinds.** `THEATRE` names move the window in depth; `BLOOM` names grow
  it in its own plane (`ArgandWindowTransitionInfo.kind`). At visibility 1
  every native and source transition draws the frame of its kind's
  dissolve.
- **Reduced motion.** A clock driven by a time expression keeps playing
  under reduced motion (observed). Set `visibility` to 1 when the host
  asks for reduced motion.

## Window backgrounds

For a slow field behind a window's contents. Header
`<argand/window_background.h>`; page `docs/areas/windows.md`.

- **Named** with `background` on a `shade` (with `backgroundOptions` and
  `repaintUs`), or with `windowBackground` on a `backdrop` (with
  `windowBackgroundOptions`), where the warp's starfield flies over it.
- **Palette.** `backgroundOptions.palette` takes up to 32 `colors`, a
  `background` (the paper) and an `ink`; the stock is five stops over
  `#101319`. `variant` is `workspace` or `observatory`; `cellInk` decides a
  blank cell's foreground under `cell` sampling.
- **Glass.** `shade.glass` is a translucent pane with a line of text a
  row, the simplest way to keep text legible over a field.
- **Reduced motion.** The header states nothing; a shade background
  repainted under reduced motion drew the current time (observed).

## Weather and surface fields

For events and conditions in a world seen by a camera: rain, snow, sparks,
arcs, ripples. Header `<argand/weather.h>`; page `docs/areas/weather.md`;
starters in `WEATHER`.

- **Named** with `weather` and `weatherOptions`, or `surfaceField` and
  `surfaceFieldOptions`, on an item of a `layer-view`'s `paints` or
  `draws`. A painted weather paints only in the cell stage (`paints`); a
  stepped one draws only in the sample stage (`draws`).
- **An event, not a climate.** Each weather has a life (`durationMs`, the
  stock in `ArgandWeatherInfo.duration_ms`); after it the view is empty until
  `repeatUs` starts the clock over. Pick `repeatUs` from the frames, not
  from the duration: `rain-threads` showed marks for about two seconds of
  its 3.2 s life.
- **Parameters.** Each weather takes only the parameters its info lists
  and refuses the rest: "Invalid weather options: out of range, or a
  parameter the weather does not take". `camera`, `viewportRows` and
  `repeatUs` apply to every weather (in C, the inks too).
- **World units.** The emitter and camera are in the world; the stock
  camera is at (24, 16, 36). A weather does not grow with the screen.
- **Cadence.** `frameUs` zero repaints a layer view only when its backdrop
  animates; give a weather a `frameUs`.
- **Bound to data.** Any field may be an expression, so
  `"intensity": {"expression": {"path": "/queue/load"}}` follows a value.
  A changed value redrew `rain-threads` without restarting its clock
  (observed). `examples/weather-bound.json` shows it.
- **Reduced motion.** The layer view schedules no repaints; a stock
  weather painted under reduced motion drew the current time (observed).

## Skies and starfields

For a whole-screen environment behind content, still or under a moving
camera. Header `<argand/sky.h>`; page `docs/areas/camera.md`; starters
in `SKY`.

- **Named** with `sky` on a backdrop layer's `field` (a field) or `stars`
  (`study` braille dots, `source` glyphs with trails), options in
  `skyOptions`. Taken wherever backdrop layers are: `backdrop.layers` and
  `layer-view.backdrop`. A layer with a stock sky takes no other members;
  `skyOptions` without `sky` and a sky on the wrong kind are refused.
- **Content in front.** `hazeEnergy` below 1 quiets the haze behind dense
  content; `hazeDepth` sets how much of the background the thickest haze
  covers; `hazeTurnSeconds` how long a turn of the hue wheel takes.
- **Trails** of source stars need a camera with `exposureUs`.
- **Cadence.** `frameUs` zero repaints 30 times a second when the camera
  flies or a layer twinkles, and otherwise only with the tree: a still
  camera over a moving field needs a `frameUs`.
- **Reduced motion** holds the backdrop at the time the motion stopped
  (`<argand/backdrop.h>`, `argand_backdrop_mount`).

## Prompt materials

For an input surface that is the centre of the screen. Header
`<argand/prompt_material.h>`; page `docs/areas/widgets-and-prompts.md`;
starters in `PROMPTS`.

- **Named** with `look` on a `prompt`; members in `lookOptions` (field
  `effect`, `pixels`, `layout`, stars, hue, `captions`, `motion`). With a
  look, only `text`, `lines`, `readOnly`, `keys`, `caret`, `modal`,
  `effects`, `submitOnEnter` and `draft` of the prompt apply.
- **Captions.** The layouts carry stock captions; replace them in
  `lookOptions.captions` (an empty caption draws nothing).
- **Reduced motion** or `motion: false` holds every clock at zero.

## Stock materials

For colour that moves through glyphs or fills: a hue walking along a
label, a pattern under a plot. Header `<argand/pattern_material.h>`;
starters in `MATERIALS`.

- **Named** with `stock` on a `material` resource (elements name the
  resource in `material`), members in `stockOptions`; a `paint` resource
  takes the same two fields for the ink alone. The material's other
  fields, when present, replace the stock's.
- **Cadence.** In C a zero `repaint_us` repaints every 20 ms
  (`<argand/material.h>`); give `repaintUs` explicitly in a document.
- **Reduced motion** samples the clock at zero; `motion: false` in
  `stockOptions` does the same always.

## Stage backgrounds

For a patterned, starred field with ripples and novas on cue. Header
`<argand/stage_background.h>`; page `docs/areas/stage.md`; starters in
`STAGE`.

- **Named** with `stage` on a `backdrop`; members in `stageOptions`
  (`pattern` as a material's `stockOptions`, `grid`, stars, novas,
  ripples, `impulses` at given times). The backdrop's own `layers` then
  draw on cells over it.
- **Impulses** are the hook for data: a ripple or a nova at a place and
  `atMs`.

## Stage inks

For text or rules whose colour steps along the glyphs. Header
`<argand/stage_look.h>`; page `docs/areas/stage.md`.

- **Named** with `stageInk` on a `paint` resource, members in
  `stageInkOptions`; use the paint as a material's `ink` with
  `indexStep: 1` so each glyph takes the next index. `pulse` and `dim` mix
  the colour over `base`.

## Widget looks

Stock formulas for stock widgets. Header `<argand/widget_look.h>`;
page `docs/areas/widgets-and-prompts.md`; starters in `WIDGET LOOKS`.

- **Named** as callbacks: `rule-hue` and `pulse-fill` in `paintHook`,
  `segment-hue` in a `digits` element's `ink`, `bar-ink` in a `plot`'s
  `ink`. Give parameters as `{"callback": "bar-ink", "params": {...}}`;
  the help text of each entry in `help.json` `callbacks` lists them.
- **In C**, start from `argand_rule_hue_stock()` and the like: a zero record
  is not the stock.

## Colour reductions

For showing a screen as a 16- or 256-colour terminal would, or for a
deliberate limited palette. Header `<argand/color_reduction.h>`; page
`docs/areas/stage.md`.

- **Named** with `reduction` on a `color-reduction` element, or a palette
  of 1 to 256 `colors`. It takes no cells and reduces every frame while it
  exists. As a second element without a parent it was refused with
  "Element rejected its options" (observed), so give it one (a `stack`
  box is a good one).
- **Watch** dim fields: under `ansi16` a dark stage background became
  black and grey (observed with `examples/colour-reduction.json`).

## Page palettes

Every colour of a screen by role (ink, deep, raised, line, four text
weights, five accents, good, warn, bad). Header
`<argand/page_palette.h>`; nine stock palettes listed there.

- **In a document** a pack component takes one with `palette` on `place`
  (docs/PACKS.md). Elsewhere, copy the role colours from the header.
- **On a running tree**, `argand_color_map_story` and `argand_tree_set_color_map`
  show it in another palette without rebuilding it; `"ownColors": true` on an
  element keeps its colours.
- **In C**, `argand_page_palette_recolor` rewrites every role colour of one
  palette in a text (a whole scene document) to the same role of another.
