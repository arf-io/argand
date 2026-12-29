# Changes to the C interface since the first release

Argand's first release, 0.1.0, was the first under its own names, at native ABI 3. The release after it made one type
of the types that said the same thing, and new reads were added. The interface settles at 1.0 and holds through the 1.x releases
([COMPATIBILITY.md](COMPATIBILITY.md)); until then a minor release may change it, and says how here. This page lists
every identifier that changed since 0.1.0, with what takes its place. Scene documents keep their op and field names, except the glyph style names
listed below, which an Argand Stage file of an earlier release is read with.

`tools/duplicate_types.py check` (ctest `duplicate_types`) fails when two public records have the same fields or two
enums the same members, so a type is not added twice again.

## One glyph style

`ArgandGlyphStyle` (`<argand/base.h>`) takes the place of five lists. Its zero, `ARGAND_GLYPHS_AS_DRAWN`, is each
part's stock style; `argand_glyph_style_or(style, stock)` resolves it.

| Was | Now |
|---|---|
| `ArgandSamplingMode`, `ARGAND_SAMPLE_*` (canvas.h) | `ArgandGlyphStyle`, `ARGAND_GLYPHS_CELL` to `ARGAND_GLYPHS_HYBRID` |
| `ArgandSubcellLayout`, `ARGAND_SUBCELL_UPPER_LOWER`, `_LEFT_RIGHT`, `_QUADRANTS` ... (shade.h) | `ARGAND_GLYPHS_HALF_BLOCK`, `_HALF_COLUMNS`, `_QUADRANT` ... |
| `ArgandWindowBackgroundSampling`, `ARGAND_WINDOW_BACKGROUND_HALF`, `_VERTICAL` ... | `ARGAND_GLYPHS_HALF_BLOCK`, `_HALF_COLUMNS` ... |
| `ArgandBackdropGrid`, `ARGAND_BACKDROP_SAMPLES`, `_HALF`, `_VERTICAL`, `_CELL`, `_DITHER` | `ARGAND_GLYPHS_SAMPLES`, `_HALF_BLOCK`, `_HALF_COLUMNS`, `_CELL`, `_DITHER` |
| `ArgandStageGrid` (the stage grid), `ARGAND_STAGE_CELLS`, `_HALVES`, `_VERTICAL_HALVES`, `_BRAILLE` | `ARGAND_GLYPHS_CELL`, `_HALF_BLOCK`, `_HALF_COLUMNS`, `_BRAILLE` |
| `argand_sampling_mode_parse` | `argand_glyph_style_parse`, which reads every style's name |
| `argand_glyph_style_sampling`, `argand_glyph_style_layout` | `argand_glyph_style_or` |
| scene names `upper-lower`, `left-right`, `half`, `vertical`, `halves`, `vertical-halves`, `quadrants`, `sextants`, `octants`, `wedges`, `cells` | `half-block`, `half-columns`, `half-block`, `half-columns`, `half-block`, `half-columns`, `quadrant`, `sextant`, `octant`, `wedge`, `cell` |

Bindings: Go `SamplingMode` and `Sample*` are `GlyphStyle` and `Glyphs*`, `ParseSamplingMode` is `ParseGlyphStyle`;
Python `SamplingMode` and `BackdropGrid` are `GlyphStyle` (`argand.canvas`), `parse_sampling_mode` is
`parse_glyph_style`; Rust `parse_sampling_mode` is `parse_glyph_style`, `SubcellLayout` is `GlyphStyle`; TypeScript
`SamplingMode` and `samplingModes` are `GlyphStyle` and `glyphStyles`, `parseSamplingMode` is `parseGlyphStyle`.

## Types made one

| Was | Now | Where |
|---|---|---|
| `ArgandGtkPollFd`, `ArgandWebPollFd` | `ArgandPollFd` | base.h |
| `ArgandBoxAlign` (`ARGAND_BOX_START` ...), `ArgandTextAlign` (`ARGAND_TEXT_ALIGN_START` ...) | `ArgandAlign` (`ARGAND_ALIGN_START`, `_CENTER`, `_END`) | base.h |
| `ArgandGraphSceneHitKind` (`ARGAND_GRAPH_SCENE_NONE` ...) | `ArgandGraphHitKind` (`ARGAND_GRAPH_HIT_NONE` ... `_OVERLAP`) | base.h |
| `ArgandWindowShape` (`ARGAND_WINDOW_SHAPE_*`), `ArgandSurfaceMaskKind` (`ARGAND_MASK_*`) | `ArgandShape` (`ARGAND_SHAPE_*`; `ARGAND_MASK_ROUNDED_RECTANGLE` is `ARGAND_SHAPE_ROUNDED`). The mask kinds' numbers changed. | base.h |
| `ArgandSpatialScreen` | `ArgandPoint` | base.h |
| `ArgandEditorMove` (`ARGAND_EDITOR_PREVIOUS_CLUSTER` ...), `ArgandModalMotion` (`ARGAND_MODAL_CHAR_PREVIOUS` ...) | `ArgandTextMove` (`ARGAND_TEXT_MOVE_*`; `CHAR_PREVIOUS` and `CHAR_NEXT` are `PREVIOUS_CLUSTER` and `NEXT_CLUSTER`). The modal motions' numbers changed; scene names did not. | editor.h |
| `ArgandPanelBackground`, `ArgandPromptMaterialShadeHook` | `ArgandShadeHook` | shade.h |
| `ArgandContentCell`, `ArgandSurfaceGlyph` | `ArgandPlacedGlyph` | frame.h |
| `ArgandArtCell`, `ArgandLayerCell` | `ArgandDrawnCell` | frame.h |
| `ArgandSkyInfo`, `ArgandStageBackgroundInfo`, `ArgandStageInkInfo`, `ArgandWindowBackgroundInfo`, `ArgandWidgetLookInfo`, `ArgandPromptMaterialInfo`, `ArgandSurfaceFieldInfo` | `ArgandNameInfo` | base.h |
| `ArgandPatternKind`, `ArgandPromptMaterialEffect` (`ARGAND_PROMPT_MATERIAL_SOLID` ... `_ROTATION` ...) | `ArgandPattern` (`ARGAND_PATTERN_*`; `ROTATION` is `ROTATING_LINEAR`) | paint_sample.h |
| `ArgandPatternColor` (`ARGAND_PATTERN_PALETTE` ...), `ArgandPromptMaterialColor` | `ArgandPatternColor` (`ARGAND_PATTERN_COLOR_PALETTE`, `_HUE_WHEEL`, `_RGB_SINE`) | paint_sample.h |
| `ArgandPaintRotation` (`ARGAND_PAINT_FIXED` ...), `ArgandPatternRotation` (`ARGAND_PATTERN_FIXED` ...) | `ArgandPatternTurn` (`ARGAND_PATTERN_TURN_FIXED`, `_SPIN`, `_SWING`) | paint_sample.h |
| `ArgandPaintFocusMode` (`ARGAND_PAINT_FOCUS_*`) | `ArgandPatternFocus` (`ARGAND_PATTERN_FOCUS_*`) | paint_sample.h |
| `ArgandGtkHostMode`, `ArgandWebHostMode` (`ARGAND_GTK_HOST_DRIVE` ...) | `ArgandHostMode` (`ARGAND_HOST_MODE_DRIVE`, `_MIRROR`) | base.h |
| `ArgandCellGlyphs` (`ARGAND_CELL_GLYPHS_*`) | `ArgandGlyphSet` (`ARGAND_GLYPH_SET_*`, with `HALF_BLOCKS` and `BRAILLE`) | base.h |

Kept apart: `ArgandPaintPattern`, whose zero is `LINEAR` where `ArgandPattern`'s is `SOLID`; `ArgandGraphLayoutKind`
and `ArgandGraphSpatialKind`, which name different layouts.

Bindings: Go `BoxAlign`, `TextAlign` are `Align` (`AlignStart` ...); Go `SurfaceMaskKind` (`Mask*`) is `Shape`
(`Shape*`); Go and Python `EditorMove` are `TextMove`; TypeScript `EditorMove` is `TextMove`.

## Terminal capabilities

`ArgandTerminalCapabilities` loses `half_blocks` and `braille` and gains `ArgandGlyphSet glyphs`: set
`ARGAND_GLYPH_SET_HALF_BLOCKS` and `ARGAND_GLYPH_SET_BRAILLE` where the terminal shows them. The bindings keep their two
booleans.

It also gains `clipboard`, `links` and `link_bytes`, and `ArgandPosixTerminalReport` gains `extensions`. A record
written before them has them at zero, which is off.

## Links and copying

`<argand/clipboard.h>` is new, and so are three event kinds: `ARGAND_EVENT_COPY` (12), `ARGAND_EVENT_CUT` (13) and
`ARGAND_EVENT_SELECT_ALL` (14). A component gets them only from a program that asks for them, so a `switch` over
`ArgandEventKind` needs a `default` for the compiler and for nothing else. These records grew at their end, and zero in
the new members is what was before:

| Record | New |
|---|---|
| `ArgandCellView` | `link` |
| `ArgandDispatchPolicy`, `ArgandDispatchResult` | `clipboard`; `copied` |
| `ArgandLabelOptions`, `ArgandTextPaintStyle` | `link` |
| `ArgandTableOptions` | `links`, `read_links`, `link_foreground` |
| `ArgandPosixHostOptions`, `ArgandPosixStep` | `clipboard_bytes`; `copied` |
| `ArgandWindowsStep` | `copied` |
| `ArgandWebHostOptions`, `ArgandWebHostStep` | `links`, `clipboard`, `link_bytes`, `page_link_bytes`, `clipboard_bytes`; `copied` |

What a program can notice without asking for anything: text selected in a prompt is drawn on the prompt's stock
selection color, where it was not marked before. The bindings have the members too. In Rust a record written out in
full needs them.

## Damage

New: `<argand/damage.h>` with `argand_tree_damage`, `ArgandDamageView`, `ArgandDamageReason` and
`argand_damage_reason_name`, and `Tree.Damage` (Go), `Tree.damage` (Python, TypeScript) and `Tree::damage` (Rust).

## Frame sinks take the damage

| Was | Now |
|---|---|
| `ArgandFrameSink.present(context, frame, now)` | `present(context, frame, damage, now)` |
| `argand_frame_present(sink, frame, now)` | `argand_frame_present(sink, frame, damage, now)` |
| `argand_ansi_present(context, frame, now)` | `argand_ansi_present(context, frame, damage, now)` |
| `argand_ansi_diff_present(diff, presenter, frame, synchronized)` | `argand_ansi_diff_present(diff, presenter, frame, damage, synchronized)` |

`damage` is a `const ArgandDamageView *` from `argand_tree_damage`, or NULL for every cell. A sink that shows every
cell whatever the damage says is always right; `argand_ansi_present` does. Damage with an unknown reason, more than
`ARGAND_DAMAGE_RECTS` rectangles, or a count without rectangles is refused before a sink is called. A program that
presented a frame passes NULL where it passed nothing.

## Records that held arrays

From 1.0 a minor release only appends members, so a public record can no longer hold an array of fixed length that a
limit sizes. These records now point at storage and a count, and the constants that only gave the lengths are gone.

| Was | Now |
|---|---|
| `ArgandWindowGlass.lines[4]`, `ink[4]` | `const ArgandByteView *lines`, `const ArgandRgba *ink`, `size_t line_count` |
| `ArgandWindowChrome.controls[ARGAND_WINDOW_CHROME_MAX_CONTROLS]` | `const ArgandWindowControl *controls` (copied with their labels by mount and set) |
| `argand_window_chrome_layout(chrome, width, out[8])` | `argand_window_chrome_layout(chrome, width, out, capacity)` |
| `ARGAND_INTENT_WINDOW_CHROME` payload: the index in one byte | the index in eight bytes, least significant first |
| `ArgandWeatherArc.points[32]` | `const ArgandWeatherArcPoint *points` |
| `ArgandPromptOptions.labels[ARGAND_PROMPT_MAX_LABELS]` | `const ArgandPromptLabel *labels` (copied with their text) |
| `ArgandGraphSceneCard.rows[ARGAND_GRAPH_SCENE_MAX_ROWS]` | `const ArgandGraphSceneRow *rows` |
| `ArgandFlowSample.ports[9]`, `retained[8]` | the caller's `ArgandFlowPort *ports`, `double *retained` and `size_t capacity` |
| `ArgandPatternMaterial.palette[ARGAND_PATTERN_COLORS]` | `const ArgandRgba *palette` (borrowed; `palette_count` at least 1) |
| `ArgandStockMaterial.colors[8]` | none: the material's palette points at the library's stock colors or the options' palette |
| `ArgandStarLook.marks[ARGAND_STAR_MARKS]` | none: a look writes into the `ArgandStarMark *marks` and `size_t capacity` the draw passes it, after `out`; `ArgandStarfield.mark_capacity` (appended, zero: 4) sets the capacity |
| `argand_sky_study_look`, `argand_sky_source_look` | take `marks` and `capacity` after `out`; NULL marks or a zero capacity is `ARGAND_RESULT_INVALID_ARGUMENT` |
| `ArgandPromptMaterial.palette[ARGAND_PROMPT_MATERIAL_COLORS]`, `glyphs[ARGAND_PROMPT_MATERIAL_GLYPHS]`, `star_palette[ARGAND_PROMPT_MATERIAL_COLORS]` | `const ArgandRgba *palette`, `const uint32_t *glyphs`, `const ArgandRgba *star_palette` (borrowed while drawn; the prompt surface copies them with the text) |
| `ArgandPromptMaterial.captions[ARGAND_PROMPT_MATERIAL_CAPTIONS]` | `const ArgandByteView *captions`, `uint32_t caption_count` (by `ArgandPromptMaterialCaption`; one past the count is empty; a stock material points at the library's captions, so copy them before changing one; the prompt surface copies them with the text) |
| `ArgandGlyphRamp.steps[ARGAND_GLYPH_RAMP_STEPS]`, `uint8_t count` | `const ArgandGlyph *steps`, `uint32_t count` (two or more; a progress bar copies them at mount and set; `argand_glyph_ramp` points at the library's steps) |
| `ArgandGlyphPattern.glyphs[ARGAND_GLYPH_PATTERN_STEPS]`, `uint8_t count` | `const ArgandGlyph *glyphs`, `uint32_t count` (a rule, a wait mark and a prompt caret copy them at mount and set) |
| `ArgandGlyphPattern argand_glyph_pattern(const char *utf8, ArgandTimeUs step_us)` | `ArgandResult argand_glyph_pattern(const char *utf8, ArgandTimeUs step_us, ArgandGlyph *glyphs, size_t capacity, ArgandGlyphPattern *out)`: the glyphs go into the caller's storage; `strlen(utf8)` is always enough, and too little is `ARGAND_RESULT_OUT_OF_RANGE` |
| `ArgandStageBackground.star_glyphs[32]`, `star_colors[32]`, `nova_glyphs[16]` | `const uint32_t *star_glyphs`, `const ArgandRgba *star_colors`, `const uint32_t *nova_glyphs` (copied by `argand_stage_create`) |
| `ARGAND_WINDOW_CHROME_MAX_CONTROLS`, `ARGAND_PROMPT_MAX_LABELS`, `ARGAND_GRAPH_SCENE_MAX_ROWS`, `ARGAND_PATTERN_COLORS`, `ARGAND_STAGE_STAR_GLYPHS`, `ARGAND_STAGE_STAR_COLORS`, `ARGAND_STAGE_NOVA_GLYPHS`, `ARGAND_STAR_MARKS`, `ARGAND_PROMPT_MATERIAL_COLORS`, `ARGAND_PROMPT_MATERIAL_GLYPHS`, `ARGAND_GLYPH_RAMP_STEPS`, `ARGAND_GLYPH_PATTERN_STEPS` | none: any count |

A count with no storage is refused with `ARGAND_RESULT_INVALID_ARGUMENT`. `argand_window_chrome_layout` and
`argand_flow_sample` (and `argand_simulation_flow_state`) refuse storage too small for the count with
`ARGAND_RESULT_OUT_OF_RANGE` and write nothing. A pattern material's palette was its stock colors repeated through
all 32 slots, so code that raised `palette_count` alone read them again; it now sets `palette` with the count, since
the stock palette has five colors. A stock material's options palette is no longer copied: keep it while the material
draws. A prompt material's stock lists are the library's; to change one color, point `palette` at a copy. A star look that wrote `out->marks[i]` writes `marks[i]`, at most `capacity` of them; a look's `mark_count`
above the capacity fails the draw with `ARGAND_RESULT_CALLBACK_FAILED`, as more than four did. `ARGAND_FLOW_MAX_STAGES` stays the flow solver's stage bound; it no
longer sizes a record. Scene documents keep their fields; the lists that were bounded by these constants (glass
lines and inks, chrome controls, prompt labels, card rows, pattern palettes, stage star and nova lists, prompt
material palettes and glyphs, progress ramp steps, rule pattern glyphs, wait frames and caret frames) are bounded by
the scene's JSON limits. Text that `argand_glyph_pattern` once cut to an empty pattern past eight glyphs now makes a
longer one, and text it refused for a bad glyph is refused with `ARGAND_RESULT_INVALID_ARGUMENT`. A progress bar's
`argand_progress_get` gives a ramp that points into the bar's own copy, valid until the bar is next set or removed.

In the bindings: Go loses `WindowChromeMaxControls`, `GlyphRampSteps` and `GlyphPatternSteps`, Python
`window.MAX_CONTROLS`, `prompt.MAX_LABELS`, `skin.RAMP_STEPS` and `skin.PATTERN_STEPS`, Rust `RAMP_STEPS` and
`PATTERN_STEPS`; Python gains `window.chrome_index` to read a chrome payload. The typed wrappers take any number of
controls, labels, rows, ramp steps and pattern glyphs. Go's `GlyphRamp` is `Steps []Glyph` and its `GlyphPattern`
is `Glyphs []Glyph` (neither has `Count`), so they, `Progress`, `WaitOptions` and `RuleOptions` compare with
`reflect.DeepEqual`, not `==`. Rust's `GlyphRamp` and `GlyphPattern` own their glyphs (`count()`, `glyphs()`,
`from_glyphs` for glyphs the tree checks); `ProgressOptions` and `RuleOptions` are Rust records that the mount and
set calls take by reference, and `PromptOptions.caret_frames` holds the caret's frames.

## Pictures

`<argand/picture.h>`, `<argand/picture_view.h>` and `<argand/picture_ask.h>` are new. `argand_tree_set_cell_pixels`
tells a tree the shape of a cell, `argand_frame_copy` gives a frame that stays when its tree goes, and
`argand_ansi_diff_pending` and `argand_ansi_diff_drop_pictures` are for a loop of your own that sends pixels. These
records grew at their end, and zero in the new members is what was before:

| Record | New |
|---|---|
| `ArgandTerminalCapabilities` | `pictures` |
| `ArgandAnsiDiffStats` | `pictures`, `picture_bytes`, `picture_way` |
| `ArgandPosixStep` | `pictures` |

Nothing is asked of a terminal and no pixels are sent until a program sets `capabilities.pictures.way`. A scene's
`image` takes files (`base64`) and `frames` beside `size` and `pixels`. The kit's programs wait five seconds for a
terminal that takes nothing before they count it as gone; it was a quarter of a second.

## Fewer colours

`argand_cell_fit_for` fits a cell for a terminal that shows less than true colour, and
`argand_tree_set_terminal_colors` tells a tree what its terminal shows. The terminal hosts set it as they open. Only a
gradient inside the cells reads it (`gradient_fill.h`); everything else is painted as before. The first publish after a
change paints the whole tree, with the reason `ARGAND_DAMAGE_GLYPHS`.

`ArgandCellFitOptions` says the space the samples are parted, averaged and compared in (`space`, with its bit
`ARGAND_CELL_FIT_SET_SPACE` where sRGB is meant) and what becomes of a mean outside sRGB (`gamut`). A zeroed record is
OKLab and clips, which is `argand_cell_fit`.

Indexed colour without a palette was refused; it is the reference xterm palette now, for pictures too.

## Default colours

`ArgandColorSpace` has `ARGAND_COLOR_DEFAULT` and `ArgandGamutPolicy` has `ARGAND_GAMUT_DEFAULT`, both after the names there
were, so no number changed. In options they are OKLab, or OKLCH where a direction of hue is named, and reduced chroma.
Zero is still sRGB and clip. No colour is in the default space. A `switch` over either type that names every value has
one more to name.

A gradient fill or a scene's gradient that names a direction of hue and no space sweeps through OKLCH; it was OKLab, where
a direction does nothing.

## Gradients

`<argand/gradient_fill.h>` is new: a gradient over a rectangle of a surface, and two components.
`ArgandCompositeOptions` has two members more at its end, `method` and `glyphs`. Zero is what compositing did before.
`glyphs` without `ARGAND_COMPOSITE_METHOD_SUBCELL` are refused with `ARGAND_RESULT_INVALID_ARGUMENT`, and so is the method
itself where there is one colour and no cell: `argand_rgba_composite` and its kin, a canvas, a mesh. A program that fills
the record by position compiles as it did.

## Cells laid over cells

`<argand/cell_blend.h>` and `<argand/glass.h>` are new. `ArgandSurfaceLayer` has one member more at its end, `composite`;
NULL composes as before. `<argand/surface.h>` now includes `<argand/blend.h>`. In a scene, `composite` takes `method` and
`glyphs` wherever it is taken, and `glass-panel` is a new element. A material's composites take the method `SUBCELL`, which
they refused.

## Limits that are settings

The third release made most of the library's limits settings. Each is a member of the options record it governs, or a
call that sets it, and zero there gives the stock value the constant still names, so a program that zeroes its
options keeps the limits it had. The records grew, so a program built against the second release's headers is
rebuilt against these. What else such a program can notice:

| Was | Now |
|---|---|
| `ARGAND_NOTIFICATION_MAX_MESSAGE_ROWS` (8); more `message_rows` was `ARGAND_RESULT_OUT_OF_RANGE` | gone: `message_rows` takes up to `INT32_MAX` |
| `ArgandWebHostOptions.max_clients` above 16: `ARGAND_RESULT_INVALID_ARGUMENT` | taken, up to `INT_MAX - 1` |
| A shader's source past its bytes, or a value with more components than its limit: `ARGAND_RESULT_INVALID_ARGUMENT` | `ARGAND_RESULT_OUT_OF_RANGE` |
| The graph scene view given a graph past its nodes or edges: `ARGAND_RESULT_INVALID_ARGUMENT` | `ARGAND_RESULT_OUT_OF_RANGE`, as the spatial layout already said |
| A simulation past its waves, section changes or colliders: `ARGAND_RESULT_INVALID_ARGUMENT` | `ARGAND_RESULT_OUT_OF_RANGE` |
| A simulation with a particle capacity from 4097 to 8192: refused | taken; its emitter takes the simulation's capacity |
| A window transition's polygon of more than 64 points: `ARGAND_RESULT_INVALID_ARGUMENT` | `ARGAND_RESULT_OUT_OF_RANGE`; no polygon, or fewer than three points, stays `ARGAND_RESULT_INVALID_ARGUMENT` |
| A post to a status area holding 48 messages: `ARGAND_RESULT_OUT_OF_RANGE` | the oldest finished message, expired or dismissed, makes room; `ARGAND_RESULT_OUT_OF_RANGE` only when every message kept is queued, shown or important and not yet acknowledged |
| `argand_simulation_restore` of a capture made by the second release or the first | `ARGAND_RESULT_INVALID_ARGUMENT` in the third and fourth releases, which raised the number of a capture whose bytes are the same; since then every one of them is read |

The release after the fourth goes on with six more, each at the end of its record: `max_bodies`, `max_rates`, `max_hull_vertices` and
`max_hull_triangles` of `ArgandSimLimits`, and `max_vertices` and `max_triangles` of `ArgandHullGeometry`. What else a program
can notice:

| Was | Now |
|---|---|
| A simulation's flow with more than 128 rates: `ARGAND_RESULT_INVALID_ARGUMENT` | `ARGAND_RESULT_OUT_OF_RANGE`, until `max_rates` says more |
| A simulation's flow with 65 to 128 rates: taken, and refused with `ARGAND_RESULT_OUT_OF_RANGE` once it was read or drawn | read and drawn |
| `argand_hull_immerse_water` with more than 64 triangles: `ARGAND_RESULT_OUT_OF_RANGE` | taken, any number |
| A simulation's body with a hull on a surface of more than 64 triangles: made, and then every `argand_simulation_advance` was `ARGAND_RESULT_OUT_OF_RANGE` | it floats |
| A simulation's body with a hull past 128 vertices or 252 triangles: `ARGAND_RESULT_INVALID_ARGUMENT` | `ARGAND_RESULT_OUT_OF_RANGE`, until the two limits say more |
| `argand_simulation_restore` with no memory left: a crash | `ARGAND_RESULT_ALLOCATION_FAILED`, and the simulation as it was |

## One namespace, the kit's too

The kit that the Studio, the Gallery, the front page and the exhibits are built with (the CMake package `ArgandKit`,
headers in `include/argand-kit/`) had a prefix of its own. Its names are the SDK's now:

| Was | Now |
|---|---|
| `ak_` functions, `Ak` types, `AK_` macros (`ak_app_run`, `AkApp`, `AK_FRAME_US` ...) | `argand_kit_`, `ArgandKit`, `ARGAND_KIT_` (`argand_kit_app_run`, `ArgandKitApp`, `ARGAND_KIT_FRAME_US`) |
| `aw_` exports and `AW_` macros of a kit page on the web (`aw_frame`, `aw_cells`, `AW_EXPORT` ...) | `argand_kit_web_`, `ARGAND_KIT_WEB_` (`argand_kit_web_frame`, `argand_kit_web_cells`, `ARGAND_KIT_WEB_EXPORT`) |
| `ak.h`, `ak_run.h`, `ak_sky.h`, `ak_harness.h` | `kit.h`, `kit_run.h`, `kit_sky.h`, `kit_harness.h` |
| the settings `AK_TRACE`, `AK_ANONYMOUS`, `AK_TODAY`, `AK_ZONE`, `AK_COLORS` ... | `ARGAND_KIT_TRACE`, `ARGAND_KIT_ANONYMOUS`, `ARGAND_KIT_TODAY`, `ARGAND_KIT_ZONE`, `ARGAND_KIT_COLORS` ... |

## Nothing from before the first release is read

Settings, data folders, screen file endings, project and pack schemas, formula names and the importer's calls, imports
and project marks are read only under Argand's names. Names from before Argand's first release are not read any more.
`tools/name.py` rewrites the repository it is in: run in a branch of this one, or copied into a program's own
`tools/` folder, it puts the names right there, the kit's earlier names with them.

## Text that wraps

Two things are set right, so a screen with text that wraps can look different where they were wrong:

- A word that fills its row to the last cell stays in it. The space behind it counted before, and the word went to the
  next row.
- What wraps beside something else in a row box has all of its rows. Its height was taken for the whole row's width
  before, and its last rows were cut off.

## A terminal that is behind

`ArgandPosixHostTuning` has a last field `keep_up`: pictures are left out while the terminal is behind, as over a slow
SSH connection. Zero is the behaviour of before. `argand_input_status_reports` counts a terminal's answers to
`ESC[5n`. The kit's programs have `--behind skip` and `--behind send`, and skip without it.

## True colour first

`argand_posix_terminal_probe` gives every terminal every colour unless it is known to show fewer. Before, `COLORTERM` had
to say so, `-256color` in `TERM` meant 256 and every other name none, which is most terminals over SSH. A name that no list
has is an interactive terminal now, with plain controls; it was plain output before. The rule is a table in
[CONTRACTS.md](CONTRACTS.md). `ARGAND_COLORS=auto`, `truecolor`, `256`, `16` or `none` is the person's own word, and
`NO_COLOR` counts as before.

- `ARGAND_COLOR_SIXTEEN` is a new last value of `ArgandColorMode`. It is not less than `TRUECOLOR`: compare for equal only.
- `ArgandColorChoice` and `ArgandColorReason` are new, with their names and `argand_color_choice_parse`.
- New last fields: `colors`, `term_program` and `term_program_version` in `ArgandPosixTerminalHints`; `color_reason` and
  `ask_color` in `ArgandPosixTerminalReport`, and in `ArgandPosixHostOptions`; `color` and `color_reason` in
  `ArgandPosixStep`; `colors` in `ArgandPosixHostTuning`. Zero is the behaviour of before in all of them.
- Pass `report.color_reason` and `report.ask_color` on to `argand_posix_host_open`. Without the second the terminal is not
  asked, and one that would have said no gets every colour.
- Rust: a program that names every field of these structs has to name the new ones, or end with `..Default::default()`.
- The kit: `--color auto|truecolor|256|16|none`, and F8 in a terminal goes through them unless the program has F8 itself.

## Fingers, keys that are let go, and a mirror

- New last fields: `place` in `ArgandKeyInput`; `kind`, `pressure`, `dx` and `dy` in `ArgandPointerInput`; `cells` in
  `ArgandWheelInput`; `next` and `yield` in `ArgandEventReply`; `key_release` and `crash` in `ArgandPosixHostOptions`;
  `key_releases` in `ArgandPosixStep`; `mirror` in `ArgandModelViewOptions`. Zero is the behaviour of before in all of them.
- Rust: a program that writes out a whole `ArgandKeyInput`, `ArgandPointerInput`, `ArgandWheelInput` or `ArgandEventReply`
  has to name the new fields, or end with `..Default::default()`.

## Code and Markdown

`<argand/code.h>` and `<argand/markdown.h>` are new, and so are the scene elements `code` and `markdown`. A scene's
`viewport` takes any 32-bit offset in `requested`; it was refused above 65,535.

## Digits keep their shape

- New last fields in `ArgandDigitsOptions`: `fit`, `across` and `down`, with `ArgandDigitsFit` and `ArgandDigitsPlace`.
  In a scene, `digits` takes `"fit"` (`keep`, `grow` or `fill`), `"across"` and `"down"` (`auto`, `start`, `middle`, `end`).
- Zero is not the behaviour of before: segment digits were stretched over their whole field, each way by itself, and the
  other faces were cut off where they did not fit. Now they keep their proportions, take the largest size that fits and,
  with no room for a shape, are plain text. `ARGAND_DIGITS_FIT_FILL` is the old way.
