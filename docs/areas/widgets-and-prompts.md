# Widgets and prompts

A button can look like anything you like, and here are the parts to dress up. The
stock widgets are labels, panels, rules, buttons, items, checkboxes,
radio and select choices, cursors, wait indicators, progress bars,
scrollbars, plots, digits and editor views. The prompt is a stock
component for a command line or a framed input band, with caret styles,
typing effects and an optional vim-style modal editor. Status areas show
queued and expiring messages. None of them carries a house style: their
glyphs come from skins, and paint hooks can restyle anything they draw.

<!-- live: look button/transport, look checkbox/settings-list, look choice/list, look prompt/nebula -->

## Headers and functions

| Header | What it gives you |
|---|---|
| [`<argand/widgets.h>`](../../include/argand/widgets.h) | `argand_label_mount`, `argand_panel_mount`, `argand_rule_mount` and their setters |
| [`<argand/controls.h>`](../../include/argand/controls.h) | `argand_button_mount`, `argand_item_mount`, `argand_checkbox_mount`, `argand_choice_mount` (radio and select), `argand_cursor_mount`, `argand_wait_mount`, `argand_progress_mount`, `argand_scrollbar_mount`, `argand_editor_view_mount`; `argand_control_event_decode` reads their typed intents |
| [`<argand/table.h>`](../../include/argand/table.h) | [Sortable tables](tables.md) with a pinned header, keyboard and mouse selection, and indexed rows |
| [`<argand/color_picker.h>`](../../include/argand/color_picker.h) | The colour picker, as a component (`argand_color_picker_view_mount`) and as an object that paints into a part of your own page (`argand_color_picker_create`, `_paint`, `_event`) |
| [`<argand/skin.h>`](../../include/argand/skin.h) | Glyph sets: `argand_glyph_ramp`, `argand_glyph_pattern`, `argand_border_glyphs`, and the marks beside buttons, items and choices |
| [`<argand/paint.h>`](../../include/argand/paint.h), [`<argand/component.h>`](../../include/argand/component.h) | `ArgandPaintHook`, installed with `argand_tree_set_paint_hook`: it sees every glyph and fill a node writes and can restyle, add to or replace it. `argand_tree_set_post_process` rewrites the finished frame. |
| [`<argand/prompt.h>`](../../include/argand/prompt.h) | `argand_prompt_mount`, `argand_prompt_set`, `argand_prompt_draft`, `argand_prompt_input_effects` |
| [`<argand/prompt_material.h>`](../../include/argand/prompt_material.h) | 16 stock prompt materials by name (`argand_prompt_material_count`, `_info`, `_find`, `_stock`), their formulas (`_field`, `_star`, `_hue`), `argand_prompt_material_shade`, and the prompt surface that lays a material out around an input row (`argand_prompt_surface_mount`, `_set`, `_row`) |
| [`<argand/modal_edit.h>`](../../include/argand/modal_edit.h) | `argand_modal_editor_create` and its queries: modal editing described as data (modes, key maps, motions, operators, registers, a command line) |
| [`<argand/notification.h>`](../../include/argand/notification.h) | Expiring notifications (`argand_notification_mount`) and status areas (`argand_status_area_mount`, `argand_status_post`, `argand_status_acknowledge`, `argand_status_dismiss`) |
| [`<argand/editor.h>`](../../include/argand/editor.h) | The editor buffer under the prompt and editor view: grapheme-aware selection, undo, history and key maps |

Contracts: [stock labels and panels](../CONTRACTS.md#stock-labels-boxes-panels-and-rules),
[controls](../CONTRACTS.md#basic-controls-and-typed-intents),
[notifications and status cards](../CONTRACTS.md#notifications-and-persistent-status-cards),
[editor](../CONTRACTS.md#editor-buffer-and-grapheme-selection),
[prompt materials](../CONTRACTS.md#stock-prompt-materials-and-the-prompt-surface).
The [control reference](../CONTROL-REFERENCE.md) lists the keys each control answers.

## Options

- **Skins.** Bar ramps, rule patterns (which can travel forwards or
  backwards), border sets, cursor and scrollbar glyphs, and control marks
  are all fields of the options records.
- **Paint hooks.** A hook's `glyph` and `fill` callbacks see label, button
  and editor text as well as fills; `blend` composites a cell over what is
  beneath it. `argand_tree_set_post_process` rewrites the finished frame.
- **Prompt flow.** Marquee (one row, the caret held on the last column) or
  grow (wrapping between `min_rows` and `max_rows`, scrolling to follow the
  caret) or grow-words (the same, wrapping between words: a row breaks after
  the last run of spaces that fits, the spaces hang at the end of the row,
  and a word longer than a row breaks at a character). `show` draws the whole text or only the part before the caret.
- **Prompt chrome.** Mixed fill, an optional frame, up to 8 anchored
  labels, a line-number gutter and a first-row mark.
- **Caret.** Tint, glyph or glyph on space; a braille frame pattern; blink
  with a duty cycle; pulse or OKLab hue cycling; a style callback, such as
  the stock `argand_caret_breathe` (`caret-breathe` in a scene), whose tint
  breathes on a sine of the clock.
- **Input effects.** One record per inserted cluster, with its cell, text,
  time and intensity, for typed, pasted and drafted input. Paste can produce
  one record per cluster, one burst or none.
- **Prompt materials.** A whole prompt surface as one record: an animated
  field, stars, a layout, the input row's ink and cursor and a stepping hue
  (see below).
- **Status areas.** Seven display modes (static, horizontal, vertical,
  fade, pop and the two fades), three layouts (ordered, queue, direct),
  coalescing, dwell derived from text length, important messages that wait
  for acknowledgement, and action buttons that emit an intent. The area
  keeps up to `max_messages` messages (48 when zero), finished ones too, and
  a post to a full area forgets the oldest finished one; `max_actions` (4)
  and `max_key_bytes` (63) bound each message. A scene writes them as
  `maxMessages`, `maxActions` and `maxKeyBytes`.

## Widget looks

`<argand/widget_look.h>` holds four named looks any widget can wear, each
a plain record with a `_stock` value and the entry point its component
takes: `rule-hue` (`argand_rule_hue_hook`, a paint hook whose glyph callback
inks each cell an OKLCH hue that travels along the node and with time),
`segment-hue` (`argand_segment_hue_ink`, a digits ink giving each segment and
slot its own turning hue), `bar-ink` (`argand_bar_ink`, a plot ink that
brightens a bar toward a colour by its level as drawn) and `pulse-fill`
(`argand_pulse_fill_hook`, a fill breathing over the node in a colour or a
pattern material). The scene registers the four under those names as stock
callbacks with their members as `params`; Argand Stage's WIDGET LOOKS group
shows each. `examples/widget-sheet` draws its rule, digits, bars and active
pulse with them.

## The colour picker

<!-- live: look colour-picker/sheet -->

One colour, chosen in OKLCH, OKLab, sRGB, linear RGB, HSL, HSV or CMYK: on a
field or a wheel, on a track for each channel, typed as `#rrggbb` or in words
(`oklch 0.7 0.12 250`), from the colours that go with it, or from a palette. A
colour no screen can show is drawn dark, and `n` takes the nearest one that
can be shown. It works with the keys alone and with the pointer.

There are three ways to have it, and all three take the same options:

| You want | Use |
|---|---|
| A picker in a screen | `{"op": "color-picker"}`, or `argand_color_picker_view_mount` in C and the same in Rust, Go, Python and TypeScript |
| A picker you can take apart | The [`color-picker` pack](../PACK-CONTENTS.md#colour-picker), made of `color-field`, `color-wheel`, `color-track` and `color-swatches` with panels, words and rules |
| A picker inside a component you paint yourself | `argand_color_picker_create`, `argand_color_picker_paint` and `argand_color_picker_event` |

```json
[{"op": "panel", "id": "screen", "fill": "#0c0d16"},
 {"op": "box", "id": "page", "parent": "screen", "kind": "column",
  "items": [{"growColumns": true, "growRows": true},
            {"growColumns": true, "rows": {"min": 3, "max": 3, "bounded": true}}]},
 {"op": "define", "path": "/on", "value": 1},
 {"op": "define", "path": "/chosen", "value": "#60aaf3"},
 {"op": "color-picker", "id": "pick", "parent": "page", "form": "column", "color": "#60aaf3"},
 {"op": "panel", "id": "shown", "parent": "page", "fill": {"expression": {"path": "/chosen"}}},
 {"op": "trigger", "id": 1, "source": "/on", "threshold": 0, "event": "/element/pick/color-changed",
  "target": "/chosen", "expression": {"intentPath": "/text"}}]
```

The panel at the foot takes each colour as it is chosen.

- **Form.** `sheet` has everything in two columns, `wheel` has hue round a
  disc, `column` fits the side of a page and `strip` takes one row for a
  channel. `parts` leaves out what you do not need.
- **Pieces that belong together.** Give one piece the colour, and the others
  `"with": "its id"`. They show and change the same colour, and the events come
  from the one that keeps it.
- **Palettes.** The nine page palettes, the 48 that ship and your own.
  With `"give": true` a person can hand a whole palette to your program, which
  arrives as `palette-given`; the pack's palette chooser redraws a screen in it.
- **Its own look.** `page` or `colors` for its colours, `glyphs` for what its
  pictures are drawn with, `words` for every word it writes. A word can have
  shorter forms after line breaks, and the first that fits is used.
- **Events.** `color-changed`, `color-kept` (Enter), `color-left` (Escape),
  `color-copied` and `palette-given`, with the colour as text, its space and
  its channels.

When a screen is shown in other colours
([`color_map.h`](../../include/argand/color_map.h)), the picker's frame and
words follow, and the colours it shows stay what they are.

## Stock prompt materials

A prompt material is a prompt surface described as data
(`ArgandPromptMaterial`): an animated field drawn behind everything, twinkling
stars, a layout of labels and instruments around an input row, the row's
ink, scrim and cursor, and a hue that steps along marks, frames, bars and
typed characters. Every member is a plain value, and the field, star and
hue formulas and the input row's options each have a hook.

- **Field.** `effect`: solid, linear, diagonal (at `angle`), wave (by
  `wave_amplitude`), rotation (turning once a `period_ms`) or an integer
  plasma; `color`: the `palette` (up to 8 stops), an HSV hue wheel from
  `base_hue`, or three phase-shifted sines; `saturation`, `brightness` over
  `base`, `grain`, `scale`, `aspect`, `origin_x`/`origin_y`, `seed`. `paint`
  draws any `ArgandPaint` as the field instead.
- **Pixel modes.** `pixels`: a cell, an upper half block, a left half block,
  a light or medium shade dither, or braille dots raised where the field is
  brighter than `base`. They apply to any field, `paint` included.
- **Bands.** With `bands`, rows fall off from `focus_row` (the middle by
  default): saturation, brightness and speed are multiplied by
  `row_saturation`, `row_brightness` and `row_speed` thousandths per row.
- **Stars.** `stars`, `star_density`, a glyph set (`star_glyphs`: mixed,
  braille, punctuation, mathematical or your own `glyphs`), a period of
  `star_period_ms` plus a hashed share of `star_period_range_ms`, a lit
  `star_duty` with a smoothstep `star_attack`, `star_floor`, `star_peak` and
  a `star_palette`.
- **Layouts.** `layout`: the field alone; a prompt with captions; a
  playground of menu, live bars and a braille interference graph around a
  framed input row (with `modal`, dimmed under a panel); a ribbon whose
  characters each take the next hue over a hue wave; or a scope of the
  graph and a bar.
- **Input row and cursor.** `foreground` over `base` at `text_scrim`;
  `cursor`: a left half block, an underline, a bar or a braille dot orbiting
  the cell, glowing in the hue; `hue_step`, `hue_speed`, `hue_saturation`,
  `hue_brightness`; typing effects for each pasted character.
- **Captions.** Every line of text a layout draws besides the input row
  (`captions` and `caption_count`, indexed by `ArgandPromptMaterialCaption`:
  the mark, titles, the six menu rows, the modal's lines and buttons, ...);
  an empty caption draws nothing. The stock captions are the library's, so
  copy them into your own array before changing one.
- **Formulas.** `field`, `star` and `hue` hooks, `graph` and `wave` shades
  (the stock ones are `argand_prompt_material_graph` and `_wave`), and the
  surface's `row` hook for the input row's options.

`argand_prompt_material_stock(name, &m)` fills the record for a name;
`argand_prompt_surface_mount` draws it at whatever size the node gets and
mounts a stock prompt as its input row (`argand_prompt_surface_row` returns
it); `argand_prompt_material_shade` draws just the field and stars as any cell
shade. In a scene document the `prompt` op's `look` names one, and
`lookOptions` changes any member (`effect`, `pixels`, `layout`,
`starDensity`, `cursor`, `captions`, ...); focus on the element reaches its input row.
Argand Stage's PROMPTS group has a starter for each, ready to type into.

| `look` | What it looks like | Field | Stars | Layout |
|---|---|---|---|---|
| `black-creme` | Warm black under a sparse field of mixed glyph stars, behind a labelled prompt | solid | mixed, 165 / 1000 | prompt |
| `lavender-hush` | Warm black under slow lavender braille stars | solid | braille, 280 / 1000, 2.8 to 11 s, lit 0.66 | prompt |
| `sage-embers` | Warm black with quick sage and ember punctuation sparks | solid | punctuation, 170 / 1000, 1.8 to 7.6 s, lit 0.4 | prompt |
| `liquid-linen` | A teal and rose gradient sliding sideways, brightest on the prompt's row | linear, 1.8 s, banded | none | prompt |
| `diagonal-silk` | A diagonal gradient at 38 degrees in indigo, jade and plum | diagonal, 2.4 s, banded | none | prompt |
| `tidepool` | A rippling wave gradient in blues, sea green and violet | wave, 2.2 s, banded | none | prompt |
| `iris` | A gradient turning once every 9.4 s, in upper half blocks | rotation, upper halves | none | field |
| `dusk-plasma` | A slow plasma in dusk violet, teal and gold, in upper half blocks | plasma, 16 s, upper halves | none | field |
| `nebula` | A dim plasma under dense stars, even across every row | plasma, 13 s, cells | mixed, 220 / 1000 | prompt |
| `chromatic-type` | Each typed character in the next hue, an orbiting braille cursor and a hue wave below | solid | mixed, 80 / 1000 | ribbon |
| `quiet-machinery` | A framed playground: menu, live bars, a braille interference graph and an input row | plasma, 18 s, faint | mixed, 45 / 1000 | controls |
| `small-pocket` | The playground dimmed beneath a modal panel with a dotted bar and two buttons | plasma, 14 s | mixed, 120 / 1000 | controls, modal |
| `pearl-signal` | A field instrument: a framed braille interference graph and a live bar over a pale gradient | linear, 20 s, faint | none | scope |
| `split-light` | A diagonal gradient in left half blocks, each cell split in two | diagonal, 7 s, left halves | none | field |
| `braille-field` | A plasma drawn as raised braille dots over the base | plasma, 14 s, braille | none | field |
| `plasma-360` | A plasma colored by three phase-shifted sines, in upper half blocks | plasma, sines, upper halves | none | field |

The field and scope layouts have no input row; their Argand Stage starters set
`lookOptions.layout` to `prompt` (the five fields, at seven rows: the field
and an input row) and `controls` (`pearl-signal`), so every starter takes
typing.

## The examples

[`examples/widget-sheet`](../../examples/widget-sheet/README.md) mounts each
of 19 widget kinds from stock components on an 80 × 24 screen, in a default
and an active state.

```sh
cmake -S examples/widget-sheet -B build-widgets -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-widgets
./build-widgets/widget_sheet donut active
./build-widgets/widget_sheet rule default --dump rule.tsv
```

`examples/prompt-catalog` draws prompt presentations, caret modes, typing
effects, status areas, indicators, a reader and vim editing, each on an
80 × 24 screen with scripted input on the scene clock.

```sh
cmake -S examples/prompt-catalog -B build-prompt -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-prompt
./build-prompt/prompt_catalog framed-hue 900000
./build-prompt/prompt_catalog typing-embers 1500000 --effects effects.json
./build-prompt/prompt_catalog vim-framed 2000000 --dump vim.tsv
```

The scene names are the `IS("...")` cases in
[`main.c`](../../examples/prompt-catalog/main.c), plus `first-`,
`first-cursor-`, `first-typed-` and `first-select-` followed by a stock
material's name, each a prompt surface over a 96 × 40 screen
([`first_prompt.inc`](../../examples/prompt-catalog/first_prompt.inc)),
and `first-layer`, one composited as a layer over the screen beneath it.

```sh
./build-prompt/prompt_catalog first-quiet-machinery 1600000 --dump machinery.tsv
./build-prompt/prompt_catalog first-typed-chromatic-type 1600000
```
The vim key maps are data in [`vim.inc`](../../examples/prompt-catalog/vim.inc).

## Tests

`scene_color_picker` ([`tests/consumer/scene_color_picker.c`](../../tests/consumer/scene_color_picker.c)) checks the five scene elements, pieces that share one colour, the events, the rules of the pack and the refusals, and `color_picker` ([`tests/color_picker.c`](../../tests/color_picker.c)) every form at many sizes, each cell that can be pressed and what is sampled again.

`widget_look` ([`tests/consumer/widget_look.c`](../../tests/consumer/widget_look.c)) checks every look's formula, motion, parameters and refusals, and the four stock callbacks drawing the C frames and marked stock in help.

| Test | What it checks |
|---|---|
| `controls` ([`tests/consumer/controls.c`](../../tests/consumer/controls.c)) | Pointer and key activation, typed intents, press and choice controls, indicators, the editor view, measure and layout of each control, release and refused release |
| `skin` ([`tests/consumer/skin.c`](../../tests/consumer/skin.c)) | Every glyph set, control marks, sample averaging, paint hooks before, after and on text and fills, surface taps, colour reduction and frame post-processing |
| `prompt` ([`tests/consumer/prompt.c`](../../tests/consumer/prompt.c)) | Input effect records landing where their glyph is drawn, paste policies, wide carets, layout and show modes, dispatch, and hosting a modal editor |
| `modal_edit` ([`tests/consumer/modal_edit.c`](../../tests/consumer/modal_edit.c)) | Counts, operators, registers, repeat, rejected keys, the command line and search |
| `status_area` ([`tests/consumer/status_area.c`](../../tests/consumer/status_area.c)) | Queueing, motion modes, action buttons, wait sequences, and a full area making room for the next message |
| `notification` ([`tests/consumer/notification.c`](../../tests/consumer/notification.c)) | Click and key dismissal, replacement and expiry |
| `editor`, `editor_history` | The buffer, selection, undo and submitted history |
| [`tools/scenes/check_documents.py`](../../tools/scenes/check_documents.py) | The widget documents in `examples/scene-json/widgets/` against `widget_sheet`, and `prompt-typing.json` and `status-modes.json` against `prompt_catalog` |

| `prompt_pointer` ([`tests/consumer/prompt_pointer.c`](../../tests/consumer/prompt_pointer.c)) | The pointer in a prompt: a press places the caret, Shift+press and a drag select, and presses past the text clamp to the row's or the document's end |
| `prompt_look` ([`tests/consumer/prompt_look.c`](../../tests/consumer/prompt_look.c)) | The 16 stock prompt materials: names and the help's order, motion and stillness, pinned frames, every member and its range, the hooks, the surface's resize, typing and row, and the prompt op's `look` fields against the C calls |
| `prompt_material` ([`tests/consumer/prompt_material.c`](../../tests/consumer/prompt_material.c)) | A prompt as a material: a field paint banded by distance from the caret's row, ink stepping by character, a selection paint and twinkling cells beneath the text, in C and from a scene document |
