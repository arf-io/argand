# Windows

A window can pour out of a lamp like a genie, open like a petal, or fold itself up
and be gone, and the text inside it goes along with every bend. Windows are
panels that float, dock, minimize and maximize inside a
workspace, with title-bar controls and modal layers above them. Their
transitions are drawn by projecting the window's cells: a flat affine
projection, a textured grid of quads, or a forward-mapped "splat" panel
for warps that fold the window over itself. The SDK provides 43 stock
transitions, such as `lamp-genie` or `petal-bloom`, selected by name with a
seed and parameters from C, from a scene document or from Argand Stage; each
is a formula, a window shape, a pose and camera, and the blend that lays
the window over what is beneath, and every part can be replaced. A
transition of your own is a place and a shade callback on the same mesh.
Behind the windows, 15 stock backgrounds animate a palette's ramp, a warp
flies a starfield over one, and glass lays a captioned translucent pane
over what is drawn.

<!-- live: look window-opening/genie, look window-opening/portal, look window-opening/venetian, look window/sky-window -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/window_transition.h>`](../../include/argand/window_transition.h) | The stock transitions: `argand_window_transition_count`, `argand_window_transition_info` and `argand_window_transition_find` (names, descriptions, kinds), `argand_window_transition_create` (a transition with a seed and options), `argand_window_transition_mesh` and `argand_window_transition_splat` (the panel mesh or splat panel at a visibility), `argand_window_transition_place`, `argand_window_transition_shade`, `argand_window_transition_splat_place` and `argand_window_transition_splat_shade` (its callbacks, to wrap), `argand_window_transition_point` and `argand_window_transition_contains` (the formula and outline alone) |
| [`<argand/window_background.h>`](../../include/argand/window_background.h) | The window palette (`argand_window_palette_prepare`, `argand_window_palette_color_at`, `argand_window_palette_ink`: a plain record of a 2048-step ramp and a 360-step ink wheel), the stock backgrounds (`argand_window_background_count`, `_info`, `_find`, `_create`, `_field`, `_palette`, and `argand_window_background_shade`, a cell shade) and glass (`argand_window_glass_shade`) |
| [`<argand/window_background_warp.h>`](../../include/argand/window_background_warp.h) | Spatial library: `argand_window_background_warp`, a background and a flying starfield as two backdrop layers for `argand_backdrop_render` |
| [`<argand/window.h>`](../../include/argand/window.h) | `argand_window_workspace_mount`, `argand_window_mount`, `argand_window_set`, `argand_window_animate`, `argand_window_focus`, `argand_window_set_behavior`, `argand_window_set_panel`; `argand_panel_content_mount` for a caller-authored content provider. A workspace holds up to 64 windows. |
| [`<argand/window_chrome.h>`](../../include/argand/window_chrome.h) | Title-bar controls: `argand_window_chrome_layout` and `argand_window_chrome_hit` for geometry, `argand_window_chrome_mount` for a leaf that paints them and emits `ARGAND_INTENT_WINDOW_CHROME` |
| [`<argand/modal.h>`](../../include/argand/modal.h) | A modal stack: `argand_modal_stack_mount`, `argand_modal_push`, `argand_modal_dismiss`, `argand_modal_settle`. A layer captures pointers outside its content, keeps Tab inside it, and turns Escape into `ARGAND_INTENT_MODAL_DISMISS`. Up to 8 layers. |
| [`<argand/panel_transform.h>`](../../include/argand/panel_transform.h) | Affine panel projection through a fixed viewport with a per-cell remap: `argand_surface_project_panels`, `argand_paint_project_panels`, `argand_panel_pose_at` |
| [`<argand/panel_mesh.h>`](../../include/argand/panel_mesh.h) | `argand_surface_project_meshes`: a grid of quads placed by a vertex callback, perspective-correct texture lookup, a shared depth buffer and a per-cell shade. `argand_surface_splat_panels`: each source cell placed by a callback, its background stretched to its diagonal neighbour so a fold does not tear. |
| [`<argand/shade.h>`](../../include/argand/shade.h) | `argand_surface_shade` and `argand_paint_shade` rewrite a region from what is drawn beneath it (glass, dims, scanlines); `argand_shade_subcells` paints a field at cell, half-block or braille resolution |
| [`<argand/shader.h>`](../../include/argand/shader.h) | `argand_shader_create` and `argand_shader_shade`: a picture that a GLSL fragment shader draws, as Shadertoy has them, for a background, a panel or a layer, with uniforms from `argand_shader_set`. A painter draws it: the one of [`<argand/gpu.h>`](../../include/argand/gpu.h) (`Argand::gpu`) or your own |

Contracts: [window workspace](../CONTRACTS.md#window-workspace-and-panel-content-providers),
[panel projection](../CONTRACTS.md#panel-projection-and-transitions),
[chrome, modal layers, meshes and shades](../CONTRACTS.md#window-chrome-modal-layers-panel-meshes-and-shades).

## Stock transitions

```c
ArgandWindowTransitionOptions options = {.geometry = ARGAND_WINDOW_GEOMETRY_NATIVE, .shape = ARGAND_SHAPE_ROUNDED,
                                     .camera = {.position = {0, 12, 48}, .pitch = -9, .fov_degrees = 60}};
options.set = ARGAND_WINDOW_TRANSITION_SET_BEND;      /* replace the stock bend */
options.bend = 14;
ArgandWindowTransition *window;
argand_window_transition_create(NULL, "lamp-genie", 2030, &options, &window);
ArgandPanelMesh mesh;
argand_window_transition_mesh(window, visibility, texture, (ArgandCellRect){{0, 0}, {24, 10}}, viewport, &mesh);
argand_surface_project_meshes(&root, &mesh, 1, &depth);   /* at any visibility in [0, 1] */
argand_window_transition_destroy(window);
```

A transition is one window's formula with its options; the caller maps
its own clock to a visibility (0 hidden, 1 in place) with any easing, and
draws the mesh or splat the transition fills at that visibility.

- **Kinds.** `THEATRE` transitions (21) move the window in depth: genies,
  rails, apertures, an iris, a shard burst, folds and orbits. `BLOOM`
  transitions (22) grow it in its own plane from an edge, a corner or its
  centre, with folds, petals and spirals.
- **Geometries.** `NATIVE` runs the formulas over the window's grid in
  world units with table sines, on a 12 x 8 mesh. `SOURCE` uses a
  compensated radian series for the theatre formulas and the window's texel
  grid for the bloom ones, on an 8 x max(12, 2 folds) mesh (shard-burst
  6 x 4 with a seam). `TEXEL` moves every texel of a splat panel on its own,
  with a rolled header strip, a fade, a screen clip and a genie anchor.
- **Shapes.** Rectangle, rounded, ellipse, hexagon, diamond, capsule,
  ticket, squircle, petal and wave; `TEXEL` adds cloud and a polygon of
  your own. Shapes other than rectangle and rounded draw a dotted rim.
- **Pose and camera.** The window's centre, yaw, pitch and roll; a camera
  with a position, angles, field of view, near and far planes and a
  projection: `VERTICAL` (field across the height, table sines) or
  `HORIZONTAL` (field across the width, series or, with `exact`, the
  bundled libm). A zero camera is (0, 0, 40) at 60 degrees.
- **Parameters.** A zero `ArgandWindowTransitionOptions` is the stock. Overshoot,
  bend, scatter, the genie anchor, alpha, fade and body replace their stock
  value when their bit is in `set`, so an explicit zero is a value; width,
  height and folds are stock at zero. Out-of-range or non-finite values are
  refused, as is an unknown name or a shape the geometry does not draw.
- **Ends.** At visibility 0 nothing is drawn. At 1 every `NATIVE` and
  `SOURCE` transition draws exactly the frame of its kind's dissolve;
  `TEXEL` does too, except that the rails, pockets, the two circles and
  ribbon-unspool trim the texels on the window's edge, and portal-fold,
  orbital-bloom, venetian and ribbon-unfurl show the window whole at any
  visibility above 0.
- **Accents, wide characters and emoji.** A cluster is drawn whole and at its
  width. A wide one moves or vanishes as one: where a fold, a squeeze, the
  edge of the shape or the viewport leaves room for one of its two cells,
  both show their background only.
- **Replacing parts.** The mesh's place and shade, and the splat's, are
  public functions with the transition as context: wrap them to move or
  recolour what they produce, or call `argand_window_transition_point` and
  `argand_window_transition_contains` from a mesh of your own.

| Name | Kind | What it does |
|---|---|---|
| `glass-dissolve` | theatre | Fades in place. |
| `elastic-pop` | theatre | Scales up from its centre with an elastic overshoot. |
| `lamp-genie` | theatre | Pours out of an anchor below the window, bending like smoke from a lamp. |
| `scroll-up` | theatre | Unrolls downward from its top edge, rippling in depth. |
| `scroll-down` | theatre | Unrolls upward from its bottom edge, rippling in depth. |
| `rail-left` | theatre | Grows across from its left edge. |
| `rail-right` | theatre | Grows across from its right edge. |
| `rail-top` | theatre | Grows down from its top edge. |
| `rail-bottom` | theatre | Grows up from its bottom edge. |
| `center-aperture` | theatre | Opens out from its centre. |
| `northwest-aperture` | theatre | Opens out from its top-left corner. |
| `northeast-aperture` | theatre | Opens out from its top-right corner. |
| `southwest-aperture` | theatre | Opens out from its bottom-left corner. |
| `southeast-aperture` | theatre | Opens out from its bottom-right corner. |
| `circular-iris` | theatre | A circle opens from its centre to reveal it. |
| `shard-burst` | theatre | Shards fly together out of a seeded burst in depth. |
| `concertina` | theatre | Unfolds in depth like a concertina. |
| `portal-fold` | theatre | Spins in through a full turn out of the distance. |
| `orbital-bloom` | theatre | Swings down into place on a half-turn orbit. |
| `venetian` | theatre | Its slats turn open like a venetian blind. |
| `ribbon-unfurl` | theatre | Unfurls across with a twisting ribbon. |
| `silk-dissolve` | bloom | Fades in place. |
| `center-bloom` | bloom | Blooms out from its centre. |
| `northwest-bloom` | bloom | Blooms out from its top-left corner. |
| `northeast-bloom` | bloom | Blooms out from its top-right corner. |
| `southwest-bloom` | bloom | Blooms out from its bottom-left corner. |
| `southeast-bloom` | bloom | Blooms out from its bottom-right corner. |
| `circle-bloom` | bloom | A circle opens from its centre to reveal it. |
| `reel-up` | bloom | Reels down from its top edge. |
| `reel-down` | bloom | Reels up from its bottom edge. |
| `pocket-left` | bloom | Slides in from the left, clipped to its frame. |
| `pocket-right` | bloom | Slides in from the right, clipped to its frame. |
| `pocket-top` | bloom | Slides down from the top, clipped to its frame. |
| `pocket-bottom` | bloom | Slides up from the bottom, clipped to its frame. |
| `spring-pop` | bloom | Springs up from its bottom edge with an overshoot. |
| `ribbon-genie` | bloom | Pours up from its bottom edge, narrow at the top, with a sideways bend. |
| `fragment-scatter` | bloom | Gathers its blocks out of a seeded scatter. |
| `accordion-fold` | bloom | Unfolds across like an accordion, rippling as it opens. |
| `origami` | bloom | Unfolds from a crease down its middle like paper. |
| `vortex-fold` | bloom | Spirals in out of a vortex through one and a half turns. |
| `ribbon-unspool` | bloom | Unspools from the top row by row with a ripple. |
| `petal-bloom` | bloom | Opens through a six-petal outline. |
| `gravity-well` | bloom | Spirals out of a gravity well through half a turn. |

In a scene document, a `panel-mesh` item names one with `transition` in
place of `formula` and gives its options in `transitionOptions`
(`seed`, `geometry`, `phase`, `durationUs`, `repeatUs`, `visibility`,
`shape`, `width`, `height`, `overshoot`, `bend`, `scatter`, `anchorX`,
`anchorY`, `folds`, `alpha`, `settle`, `position`, `yaw`, `pitch`, `roll`, and
`camera` with `position`, `yaw`, `pitch`, `roll`, `fov`, `near`, `far`,
`projection`, `exact` and `screen`). The element's `clock` (microseconds)
runs the transition over `durationUs` with smoothstep easing, entering or
exiting by `phase`; `visibility` holds it still instead. The transition
sizes its own grid, so the item's `columns`, `rows` and `seam` belong to
`formula`; giving both `formula` and `transition` is refused.

The pockets and `circle-bloom` cut the window by whole quads of the mesh, and
the quads at the cut are half seen through until the last frame fills them.
`settle` (0 to 1, zero is that) fills them little by little instead, over that
much of the way at its end: with 0.06 and smoothstep easing it is about the last
tenth of the time.

```json
{"op": "panel-mesh", "id": "window", "clock": {"expression": {"time": "us"}},
 "meshes": [{"source": "texture", "region": {"x": 0, "y": 0, "columns": 24, "rows": 10},
             "viewport": {"x": 0, "y": 0, "columns": 80, "rows": 30},
             "transition": "portal-fold",
             "transitionOptions": {"geometry": "source", "phase": "exit", "position": [6, 2, -4],
                                   "yaw": 25, "pitch": -10, "roll": 5,
                                   "camera": {"position": [0, 12, 48], "pitch": -9}}}]}
```

Argand Stage's WINDOWS group has five of them ready to place.

## Stock backgrounds, palette and glass

```c
ArgandWindowPalette palette;
const ArgandRgba stops[3] = {{0x64, 0x77, 0x95, 255}, {0xaf, 0x88, 0xbb, 255}, {0x69, 0xa9, 0xa5, 255}};
ArgandWindowPaletteOptions colors = {.colors = stops, .color_count = 3, .hue_offset = 20};
argand_window_palette_prepare(&colors, &palette);
ArgandWindowBackgroundOptions options = {.sampling = ARGAND_GLYPHS_BRAILLE, .palette = &palette};
ArgandWindowBackground *aurora;
argand_window_background_create(NULL, "aurora", &options, &aurora);
const ArgandPanelOptions panel = {.background = {.shade = argand_window_background_shade, .context = aurora}};
```

- **The palette.** A ramp of 2048 colours spread over up to 32 OKLCH stops
  with weights, at a locked lightness and capped chroma, dimmed toward the
  background by `brightness`, plus a 360-step wheel of text inks. It is a
  plain record: index the ramp yourself or use `argand_window_palette_color_at`
  and `argand_window_palette_ink`. Members that are not zero at stock replace
  their value when their bit is in `set`.
- **Backgrounds.** A scalar field over the screen, turned on two axes and
  drifting with time, looked up in the palette's ramp and drawn at half
  block, side-by-side, braille or whole-cell resolution, with a hashed few
  cells twinkling as stars in the palette's inks (`stars` turns them off,
  `star_density` sets how many). `argand_window_background_shade` is a cell
  shade, so a background can be a panel's background, a shade view or a
  region of any surface; it runs on the clock the shade is given, and
  `argand_window_background_field` gives the field alone. `variant` chooses
  the workspace look (series sines, stars peaking at 0.7) or the
  observatory look (bundled sines, stars peaking at 0.65), and `cell_ink`
  whether a blank cell under whole-cell sampling takes the palette's ink
  or its own background as its foreground.
- **Warp.** `argand_window_background_warp` returns two backdrop layers: the
  background, then 420 stars flying toward the camera with short trails;
  for the observatory variant, the observatory's stars, which leave a
  trail when its far end is in view and a braille dot otherwise.
- **Glass.** `argand_window_glass_shade` tints what lies beneath toward a colour,
  flattens it, and draws a line of ASCII text on each of its first rows, as
  many as it is given, in that row's ink, inside an indent.

| Name | What it draws |
|---|---|
| `linear` | A straight gradient across the screen at the gradient angle. |
| `double-axis` | A gradient turned on two axes, tilting in depth as it turns. |
| `wave` | A gradient rippled by a slow sine across it. |
| `plasma` | Four interfering sines, rings among them, drifting as plasma. |
| `caustics` | Bright folded bands like light through water. |
| `vortex` | A spiral turning around the pivot. |
| `contours` | Broad crossing swells read as contour bands. |
| `aurora` | Curtains hanging across the screen, rippling along their length. |
| `woven` | A fine crossed weave of two sines. |
| `moire` | Two close line gratings beating into moire. |
| `tunnel` | Rings receding into a tunnel at the pivot, twisting slowly. |
| `diamond` | Concentric diamonds around the pivot. |
| `bilinear` | A saddle of two axes multiplied together. |
| `checker` | A soft checkerboard of crossed sines. |
| `warp` | Slow rings at the pivot, the field of a starfield flight. |

In a scene document the `shade` op takes `background` (a name) with
`backgroundOptions` (`sampling`, `stars`, `gradientScreens`,
`gradientAngle`, `gradientSpeed`, `gradientPhase`, `pivotX`, `pivotY`,
`axisPitch`, `rotationSpeed`, `secondAxisSpeed`, `starDensity`,
`variant` (`workspace`, `observatory`), `cellInk` (`ink`, `match`), and
`palette` with `colors`, `stopWidths`, `background`, `ink`,
`lockLightness`, `lightness`, `chroma`, `brightness`, `hueOffset`,
`feather`, `textLightness` and `textChroma`), or `glass` (`color`,
`alpha`, `lines`, `ink`, `indent`), or `recolor`; one shade op takes one of
`shade`, `subcells`, `background`, `glass` and `recolor`. Set `repaintUs` to animate a
background. The spatial `backdrop` op takes `windowBackground` and
`windowBackgroundOptions` and draws the warp's two layers under its own.

```json
{"op": "shade", "id": "workspace", "background": "aurora", "repaintUs": 16666,
 "backgroundOptions": {"sampling": "braille", "palette": {"colors": ["#647795", "#af88bb", "#69a9a5"], "hueOffset": 20}}}
```

`recolor` shows what lies beneath in other colours
([`<argand/color_map.h>`](../../include/argand/color_map.h)): `from` is
the page palette it was drawn in, and `to` another one, or `story` one of your
own from a `ground`, an `ink` and `colors`. `pairs` name single colours. What
lies between two of them follows both, so gradients and shaded pictures keep
their shape.

```json
{"op": "shade", "id": "sea", "parent": "layers", "hitTestable": false, "recolor": {"from": "velvet", "to": "tidal"}}
```

For a whole program, give its tree a map instead: `argand_color_map_story` and
`argand_tree_set_color_map`. Only the cells that changed are mapped, so it costs
next to nothing while the screen is quiet. An element whose colours are what
it shows, such as a row of swatches, keeps them with `"ownColors": true`
(`argand_tree_set_own_colors`), and so does all that is in it.

Argand Stage's WINDOWS group has four backgrounds, the warp and a glass pane
after its transitions.

## Options

- **Placement.** `ArgandWindowPlacement` holds a floating rectangle, a mode
  (normal, minimized, maximized) and a dock side with its extent. The
  floating rectangle is kept across dock and mode changes.
- **Animation.** `argand_window_animate` tweens a window to a destination
  rectangle with any `ArgandEasing`.
- **Chrome.** Up to 8 controls, each with an action (close, minimize,
  maximize, background or custom), a glyph, a label, ink and an optional
  frame. Controls run from the left or right side; titles are framed,
  centred or placed in the middle.
- **Meshes.** The vertex callback places each grid point and can hide it.
  The shade callback decides each written cell and sees both the source
  cell and what is already drawn. Depth is optional and shared across calls.
- **Splats.** `max_extent` caps how far a background stretches; the shade
  sees the background and glyph passes separately.
- **Shades.** `ArgandCellShade` receives the cell beneath and writes the cell
  to draw. `argand_shade_tint` and `argand_shade_glyph` are ready-made operations.

[Panel transition recipes](../PANEL-RECIPES.md) list the formulas of the
43 stock transitions and show how a reveal is built from a pose and a
remap.

## The example

`examples/window-catalog` draws the stock transitions in three scenes, the
stock backgrounds, title-bar chrome, a modal layer, a three-window screen
and windows with generated content. Its screens, textures and scripts are
its own; every transition, background, palette and glass is the SDK's.

```sh
cmake -S examples/window-catalog -B build-window -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-window
./build-window/window_catalog transition lamp-genie native enter 400000
./build-window/window_catalog transition portal-fold source exit 550000 posed --dump portal.tsv
./build-window/window_catalog background aurora 1200000 braille
./build-window/window_catalog chrome mac 60 20
./build-window/window_catalog modal 600000
./build-window/window_catalog content lamp-genie maximize 1500000
```

A transition draws one stock 30 × 14 window entering or leaving over one
second on an 80 × 30 screen. `native` and `source` select the geometry;
`posed` tilts the window in 3D under a pitched camera, and `pair` adds a
still window behind it. `content` draws a window with generated content
through the `SOURCE` geometry, and `atelier` draws two windows as `TEXEL`
splat panels with a tool strip that rolls and a genie that pulls toward the
dock.

## Tests

| Test | What it checks |
|---|---|
| `window` ([`tests/consumer/window.c`](../../tests/consumer/window.c)) | Content providers' paint, update, events and disposal; bounds; pointer drag; animation endpoints; rounding and chrome |
| `window_chrome` ([`tests/consumer/window_chrome.c`](../../tests/consumer/window_chrome.c)) | Control layout from either side, hit testing, painting and the chrome intent |
| `modal` ([`tests/consumer/modal.c`](../../tests/consumer/modal.c)) | Pointer capture, scoped Tab, focus moved in on publish and restored on removal, nested layers, backdrop dims |
| `panel_transform` ([`tests/consumer/panel_transform.c`](../../tests/consumer/panel_transform.c)) | Affine and inverse mapping at cell boundaries, remaps, contribution thresholds, whole-glyph placement, transactions and the mounted component |
| `panel_mesh` ([`tests/consumer/panel_mesh.c`](../../tests/consumer/panel_mesh.c)) | Identity copy, perspective, depth and visibility, shading and atomic failure, splat placement and overrides, both surface and paint entry points |
| `shade` ([`tests/consumer/shade.c`](../../tests/consumer/shade.c)) | Region rewrites, wide glyphs, atomic failure, tints, panel backgrounds, fields and subcell painting |
| `window_transition` ([`tests/consumer/window_transition.c`](../../tests/consumer/window_transition.c)) | Every name resolves and is described; every transition, in all three geometries, draws nothing hidden, changes cells during its run and ends on its documented frame; parameters, pose, camera, shapes and the TEXEL options change frames; the place and shade wrap; unknown names and out-of-range options are refused; the panel-mesh `transition` field draws the C call's frames for every option; help lists all 43 names in order |
| `window_background` ([`tests/consumer/window_background.c`](../../tests/consumer/window_background.c)) | The palette follows every option and refuses bad ones; every background animates in all four samplings, 14 twinkle and warp does not, and every option changes frames; glass tints and writes inside its indent; the warp's stars fly; the shade op's `background` and `glass` and the backdrop op's `windowBackground` draw the C calls' frames; a failed update keeps the old frame; help lists all 15 names in order |
| `window_terminal` ([`tests/consumer/window_terminal.py`](../../tests/consumer/window_terminal.py)) | A moving notification and a docked panel through the POSIX host in a real pseudo-terminal |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | `window-lamp-genie.json` (the `window-transition` callback), `window-vortex-fold-native.json` and `window-portal-fold-source-posed.json` (the `transition` field and the `glass` field) render the same cells as `window_catalog transition` at 250, 500 and 900 ms; `window-background-aurora-braille.json`, `window-background-plasma.json` and `window-background-warp.json` the same cells as `window_catalog background` at 0, 1.2 and 7.35 s |
