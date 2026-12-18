# Anatomy of a stock effect: the sky family

Contents: [the six parts](#the-six-parts) · [1. the header](#1-the-header) ·
[2. replaceable formulas](#2-replaceable-formulas) ·
[3. the scene field](#3-the-scene-field) · [4. the consumer test](#4-the-consumer-test) ·
[5. Argand Stage starter](#5-argand-stage-starter) · [6. the docs row](#6-the-docs-row) ·
[the build and the bindings](#the-build-and-the-bindings) ·
[two shapes of constructor](#two-shapes-of-constructor)

The sky family is small enough to read in one sitting and has every part.
Open the files beside this page; the names below are the ones in them.

| Part | Where, for the sky |
|---|---|
| Header | `include/argand/sky.h` |
| Implementation | `src/sky.c`, `src/sky_internal.h` |
| Scene field | `src/scene_spatial.c`: `SKY_FIELDS`, `sky_option_fields`, `stock_sky`, `scene_backdrop_layers` |
| Consumer test | `tests/consumer/sky.c`, registered in `CMakeLists.txt` as `sky` |
| Argand Stage starters | `apps/studio/starters.json`, group `SKY` |
| Docs | `docs/areas/camera.md` |

## The six parts

LLMs.md, "Extending the engine", names them: a header that lists and
builds by name with a parameters record where zero is stock; every formula
replaceable; a scene field with the names as choices; a consumer test; an
Argand Stage starter after its group; a paragraph and a row in `docs/areas/`.

## 1. The header

`include/argand/sky.h` does four things.

- **States the formulas.** The comment at the top gives each field as
  arithmetic (`wave  sin(0.8 x + 19 t) + sin(1.5 y + 0.5 x - 11 t)`), the
  palette lookup, the haze's noise and the starfields' laws. A reviewer
  checks the code against it, and the test checks a sample of the haze
  against it (`haze_level_at` in the test).
- **Lists the names.** `argand_sky_count()`, `argand_sky_info(index, &info)`
  (`ArgandNameInfo` is `name` and `description`) and `argand_sky_find(name,
  &index)`, which returns `ARGAND_RESULT_INVALID_ARGUMENT` for an unknown name.
- **Builds one by name.** `argand_sky_create(allocator, name, options, &sky)`,
  `argand_sky_destroy`, and `argand_sky_update(sky, options)`, which validates as
  create does and changes nothing on a refusal.
- **Documents the parameters.** `ArgandSkyOptions` has a `set` member of
  `ArgandSkySet` bits: a member replaces its stock value only when its bit is
  set, so an explicit zero is a value. A zero record is the stock. The
  comment above the record lists each member's stock value and range
  ("haze_depth 0.6, 0..1"); out of range or not finite is refused.

In `src/sky.c` the names are one table, `fields[]` of `ArgandNameInfo`, and the
listing functions read it. `argand_sky_init_` does the validation in one
place: unknown `set` bits (`set & ~0x3ffffu`) and enum values out of range
are `ARGAND_RESULT_INVALID_ARGUMENT`; numbers outside their range or not
finite (`within`, which calls `isfinite`) are `ARGAND_RESULT_OUT_OF_RANGE`.
Then it fills each member whose bit is clear with the stock value.
`argand_sky_create` sets `*out` to NULL first, allocates through the
caller's `ArgandAllocator` and releases on any refusal, so a refusal leaves
nothing behind. `argand_sky_size_` and `argand_sky_init_` (declared in
`src/sky_internal.h`, not public) let the scene build a sky in memory it
keeps for the element.

Determinism: the file has `#pragma STDC FP_CONTRACT OFF` for clang and is
in the `-ffp-contract=off` list in `CMakeLists.txt`; sines are
`argand_table_sin`, roots `argand_newton_sqrt`, and the source stars use
`argand_hypot` and `argand_exp`; randomness is `argand_hash32` of the `seed` option;
time is `view->time`, given by the caller. `floor`, `fabs` and `isfinite`
stay on `<math.h>`: `tools/use_bundled_math.py` leaves operations that
IEEE 754 rounds exactly alone.

## 2. Replaceable formulas

`argand_sky_layers(sky, layers, &count)` fills one or two `ArgandBackdropLayer`
records whose callbacks are public functions of the header, with the sky
as `user`: `argand_sky_field_scalar`, `argand_sky_field_color`,
`argand_sky_field_contrast` for the field; `argand_sky_study_star`,
`argand_sky_study_look`, `argand_sky_study_project` or `argand_sky_source_star`,
`argand_sky_source_look` for the stars. A caller replaces one by assigning
its own function in the layer it was given, and can call the stock one
from inside it. Nothing is hidden behind a static function the caller
cannot reach.

## 3. The scene field

In `src/scene_spatial.c`:

- `#define SKY_FIELDS "solid linear plasma wave caustic contours haze"` is
  the choices string. The scene passes the choice's index to
  `argand_sky_info`, so the string must hold the same names in the same order
  as `fields[]`. The test checks that order in the help output.
- `field_layer_fields` declares `NULLABLE_CHOICE("sky", SKY_FIELDS, ...)`
  and `OBJ("skyOptions", sky_option_fields, ...)`; `stars_layer_fields`
  does the same with `"study source"`.
- `sky_option_fields[]` gives each option its type, bounds and help text,
  and the help text states the stock value ("absent: 0.6"). The bounds
  repeat the header's ranges, so the scene refuses before the C call.
- `stock_sky()` refuses any other member on a layer that has `sky`, sets
  each present member and its `ARGAND_SKY_SET_*` bit (the `SET` macro), builds
  the sky with `argand_sky_init_` in `argand_scene_context_keep` memory, and fails
  with "Sky option out of range" or "Invalid sky".
- `scene_backdrop_layers()` refuses `skyOptions` without `sky` and a sky on
  the wrong layer kind. Backdrop layers are read there for both `backdrop`
  and `layer-view`, so the field appears in both ops' help.

## 4. The consumer test

`tests/consumer/sky.c` is one `main` calling one function per claim, each
printing one line, with a `CHECK` macro that counts failures:

| Function | What it shows |
|---|---|
| `names` | every name resolves by index and by name and round-trips; an index past the end, an unknown name and NULL are refused |
| `fields` | every field but `solid` changes cells between 0 and 1.7 s; `solid` is its background everywhere; background and sampling change the frame |
| `stars` | each starfield draws (counts braille or glyph cells), twinkles or streaks; seed, count, trail and exposure change it |
| `haze` | the field against its stated formula; each of nine options changes the frame; `argand_sky_update` matches a fresh create and a refused update changes nothing |
| `replaceable` | the layers carry the public callbacks, and replacing one changes the frame |
| `refusals` | 18 bad option records, an unknown name, NULL arguments |
| `scene_fields` | a document's `sky` draws the same cells as the C calls at 0, 0.9 and 2.6 s; bad documents are refused; the help lists the names in the SDK's order |

The comparison helper is `differ(a, b)`, a count of cells whose glyph,
foreground or background differ. It is registered in `CMakeLists.txt`
inside the spatial block:

```cmake
add_executable(argand_sky tests/consumer/sky.c)
target_link_libraries(argand_sky PRIVATE Argand::spatial)
add_test(NAME sky COMMAND argand_sky)
```

Run from a build it prints, at this commit:

```
sky: 7 fields resolve by name and index
sky fields: six move with time, solid is its background, background and sampling change frames
sky stars: 29 study dots twinkle, seed and count change them; 95 source glyphs streak, trail and exposure change them
sky haze: 792 clear and 623 hazy cells in half blocks, turns through the hues, depth 0 is the background, 9 options each change it, 108 samples agree with the formula, update matches create
sky formulas: the layers carry the public callbacks, and replacing one changes the frame
sky refusals: 18 bad options, an unknown name and the window background's bad variant and cell ink
window background: the observatory variant changes the field and flies its own starfield; a matched cell ink is every blank cell's background
sky scene fields: a layer's sky and the window background's variant and cell ink draw the C calls' frames (18 of 18), bad input is refused, and help lists all 7 fields and both starfields
```

## 5. Argand Stage starter

`apps/studio/starters.json` is one array; each entry has `group`, `label`,
`op`, `mark`, `hint`, `width`, `height`, `fields` and optionally `parts`
(resources it needs, ids starting `$id`). Colours are tokens (`$ink`,
`$text`, `$a`) that Argand Stage resolves to its current palette
(`starter_resolve` in `apps/studio/vocab.c`). The newest sky, "Haze sky",
is the last entry of the `SKY` block: new starters go after the existing
entries of their group, because the shelf's filter lists them in that
order. The shelf itself lists `packs/components.json`, where a starter
is a look of a component: arrange the new one in
`tools/packs/components_index.py` (the Haze sky is the `same` of the
Haze field's look in `backgrounds()`), after that component's looks,
and run the script. Scripted tests click fixed rows of that list
(`click 8 27` in `apps/studio/test/demo.script` places the Progress
bar). The every-kind test in `apps/studio/test/run.py` also finds each
starter by typing its label or hint into the shelf filter, so a new
label or hint must be the first match for itself.

## 6. The docs row

`docs/areas/camera.md` has the header's row in "Headers and functions",
a "Stock skies" paragraph under "Options" and the test's row under
"Tests". Counts appear in more places than the page. When `haze` was
added the count changed from six to seven, and at this commit "six" or
"6" is still written in `README.md`, `docs/areas/README.md`,
`docs/areas/camera.md` (the header row lists six names),
`docs/CONTRACTS.md`, `examples/camera-sky/README.md` and the first comment
of `src/sky.c`. Search for the old count before you finish:

```sh
git grep -n -i -E "(six|6) (stock )?sky"
```

That finds five of them. The sixth, in `docs/CONTRACTS.md`, breaks the
line between "names 6" and "sky fields", so also read the family's
section of `docs/CONTRACTS.md` and `docs/component-contracts.json`.

## The build and the bindings

`src/sky.c` is in the `argand_spatial` library's sources, in the
`-ffp-contract=off` source list, and `include/argand/sky.h` is in that
library's `install(FILES ...)` and excluded from the core header install
by a `PATTERN "sky.h" EXCLUDE` line (all in `CMakeLists.txt`).
`tools/generate_binding_api.py` lists `sky.h` in its `OPTIONAL["spatial"]`
tuple; any header not listed there is treated as core. Its output,
`bindings/go/raw_api.inc` and `bindings/typescript/native/raw_api.inc`,
is the only place the bindings mention the sky at this commit
(`grep -rl argand_sky bindings/`); no binding has a typed sky wrapper to
update.

## Two shapes of constructor

Not every family is built like the sky. Match the family you join:

- **Create by name with an options record, zero is stock** (often with
  `set` bits): sky, weather, text transitions, window transitions, window
  backgrounds. `argand_<family>_create(allocator, name, [seed,] options, &out)`.
- **Fill a stock record by name, then edit it**: stage backgrounds
  (`argand_stage_background_stock`), stage inks (`argand_stage_ink_stock`), prompt
  materials (`argand_prompt_material_stock`), stock materials
  (`argand_material_stock`, whose small options record is zero-stock), surface
  fields (`argand_surface_field_stock`), colour reductions
  (`argand_color_reduction`), and the widget looks, which have one
  `argand_<look>_stock()` each. These records' zero is not the stock.

A new family that the scene names should take the first shape unless its
parameters are a large record the caller is expected to edit.
