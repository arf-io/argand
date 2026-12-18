# Controls

These are the parts that answer back: buttons, checkboxes, choices, editors and
their relatives. For each one there is what it is, which functions mount and
change it, and a program you can run that uses it. Text and settings are copied when you pass them in, and
changing a control redraws it when that is needed. `ArgandMountOptions` says
whether it can take the keyboard and the pointer. When somebody uses one, it
leaves a message in the tree's queue that names the control; read it with
`argand_control_event_decode` before you pop it.
[Typed events, ownership and errors](CONTRACTS.md#basic-controls-and-typed-intents)

| Component | Mount, state and defaults | Runnable consumer |
| --- | --- | --- |
| Label | `argand_label_mount`, `argand_label_set`. Copied text and explicit wrap, width, alignment and paint. Display-only. | `composition_consumer`, Field Log heading and status |
| Box layout | `argand_box_layout_mount`, `argand_box_layout_set`. Copied per-child overrides. Zero initialization gives a start-aligned intrinsic row. | `box_layout_consumer`, Field Log root and rows |
| Box or panel | `argand_panel_mount`, `argand_panel_set`. One child. A frame, title and child clip are explicit. | `composition_consumer`, Field Log editor and guide |
| Rule | `argand_rule_mount`, `argand_rule_set`. Horizontal unless requested vertical. ASCII and style are caller choices. Display-only. | `composition_consumer`, Field Log separator |
| Button | `argand_button_mount`, `argand_button_pressed`. Starts released. Enter, Space and captured primary click emit activation. | `controls_consumer`, Field Log Save button |
| Selectable item | `argand_item_mount`, `argand_item_get`, `argand_item_set`. Choose initial selected state. User activation toggles it. | `controls_consumer` |
| Checkbox | `argand_checkbox_mount`, `argand_checkbox_get`, `argand_checkbox_set`. Choose initial checked state. User activation toggles it. | `controls_consumer` |
| List and radio | `argand_choice_mount` with `ARGAND_CHOICE_LIST` or `ARGAND_CHOICE_RADIO`. Set or clear selection, skip disabled rows, and use `visible_rows=0` for the assigned window. | `controls_consumer`, Field Log saved list |
| Select | `argand_choice_mount` with `ARGAND_CHOICE_SELECT`. Starts collapsed. Enter or Space toggles expansion and an enabled row click chooses it. | `controls_consumer` |
| Cursor | `argand_cursor_mount`, `argand_cursor_set`. Caller chooses visibility and interval. Zero interval is steady. | `controls_consumer` |
| Wait | `argand_wait_mount`, `argand_wait_set`. Caller chooses glyph set and interval. Reduced motion uses phase zero. | `controls_consumer` |
| Progress | `argand_progress_mount`, `argand_progress_get`, `argand_progress_set`. Caller supplies value and positive maximum. Horizontal unless requested vertical. | `controls_consumer`, Field Log saved capacity |
| Scrollbar | `argand_scrollbar_mount`, `argand_scrollbar_get`, `argand_scrollbar_set`. Caller supplies extent, viewport and axis. Offset clamps to the available range. Wire its typed changes to your content. | `controls_consumer`, Field Log guide track |
| Editor and reader | `argand_editor_view_mount`, `argand_editor_view_scroll`, `argand_editor_view_offset`. View borrows the buffer. Bind editing commands explicitly. A panel frames it. Optional scrolling keys work for readers. | `editor_consumer`, `editor_history_consumer`, `controls_consumer`, Field Log draft and guide |

`ArgandControlStyle` uses the stock palette when omitted. Programmatic
setters update state without generating a user-action intent. Validate a
new selection against the configured entries, and check every result
when constructing a tree. See the individual contracts for invalid inputs,
failed allocation behavior, and the lifecycle of borrowed state.
[Stock display contracts](CONTRACTS.md#stock-labels-boxes-panels-and-rules) · [Box layout](CONTRACTS.md#box-layouts) · [Basic controls](CONTRACTS.md#basic-controls-and-typed-intents)

## Change how a stock component looks

Every stock component draws with glyphs and colors that the caller can
replace. A zero value in any of these fields keeps the stock look, so a
zero-initialized options record always paints.

| What to change | Where |
| --- | --- |
| Bar fill glyphs and sub-cell resolution | `ArgandProgressOptions.ramp`, from `argand_glyph_ramp` or your own steps. `reversed` fills from the far end. |
| Scrollbar track and thumb, at rest and under focus | `ArgandScrollBarOptions.track_glyph`, `thumb_glyph`, `focused_track_glyph`, `focused_thumb_glyph` |
| Cursor glyph and wait frames | `ArgandCursorOptions.glyph`, `ArgandWaitOptions.frames` |
| Rule glyphs, static or travelling | `ArgandRuleOptions.pattern`, from `argand_glyph_pattern` |
| Panel frame | `ArgandPanelOptions.glyphs`, from `argand_border_glyphs` (square, rounded, double, heavy, ASCII) or any six strokes |
| Marks beside buttons, items, checkboxes, radios, lists and selects | `ArgandControlStyle.marks` with `custom_marks` set. Start from `argand_control_marks_default`. An empty mark draws the label alone. |
| Bar layout, pie start and sweep, markers, sample mapping | `ArgandPlotOptions` |
| Digit face, padding, stroke and per-segment ink | `ArgandDigitsOptions` |
| ASCII output | the `ascii` flag on the component |

For anything the options do not cover, `argand_tree_set_paint_hook` attaches
an `ArgandPaintHook` to any mounted node, stock or custom:

- `glyph` runs for each glyph the component writes and can change its
  bytes and colors or drop it.
- `before` and `after` paint beneath and above the component.
- `replace` skips the component's own paint and keeps its measurement,
  layout, input and events.
- `repaint_us` repaints on a cadence under full motion, which animates a
  component that is otherwise static.

```c
static ArgandResult hue(void *user, ArgandPaintCell *cell, bool *keep)
{
    (void)user; (void)keep;
    const double degrees = (double)((cell->lead.x * 7 + cell->now / 20000) % 360);
    return argand_color_to_rgba((ArgandColor){ARGAND_COLOR_OKLCH, {.70, .065, degrees}, 1},
                            ARGAND_GAMUT_CLIP, &cell->style.foreground);
}

ArgandGlyph strokes[6];                 /* the rule copies them when mounted */
ArgandRuleOptions rule = {.color = ink};
argand_glyph_pattern("─·_‾-━", 150000, strokes, 6, &rule.pattern);
argand_rule_mount(tree, parent, mount, rule, &node);
argand_tree_set_paint_hook(tree, node, &(ArgandPaintHook){.glyph = hue, .repaint_us = ARGAND_FRAME_US});
```

The SDK source checkout has a larger example in `examples/widget-sheet`.
[Skin fixture](../tests/consumer/skin.c)

## Run the fixtures against your installed SDK

Set `sdk` to the absolute path of the extracted SDK. To use fixtures from a
source checkout, set `fixture` to that checkout's `tests/consumer` directory.

```sh
fixture="$sdk/share/argand/tests/consumer"
cmake -S "$fixture" -B ./control-fixtures -DCMAKE_PREFIX_PATH="$sdk"
cmake --build ./control-fixtures
ctest --test-dir ./control-fixtures -V -R '^(controls_consumer|editor_consumer|editor_history_consumer|composition_consumer|box_layout_consumer|routing_consumer)$'
```

The controls fixture prints the assertions covered in each section. It
drives real focus, intent, pointer and value changes through the installed
API. Display-only controls exercise paint, resizing and explicit time as
applicable. The terminal example drives the same mounted controls from a
live tty. [Controls fixture](../tests/consumer/controls.c) · [Terminal quickstart](QUICKSTART.md)
