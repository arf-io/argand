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
| Menu | `argand_menu_mount`, `argand_menu_configure`, `argand_menu_open_at`, `argand_menu_close`, `argand_menu_get`. A bar over its children; dropdowns, menus in menus and a menu at the pointer, placed by `argand_place`. F10 enters the bar; choosing emits `ARGAND_INTENT_MENU`, read with `argand_menu_chosen_decode`. | `argand_menu`, `argand_scene_menu` |
| Tabs | `argand_tabs_mount`, `argand_tabs_configure`, `argand_tabs_select`, `argand_tabs_get`. A row of names over the page of the selected one; the pages are its children and only the selected one is placed. Names that do not fit go into a list behind a guillemet. Selecting emits `ARGAND_INTENT_TABS`, read with `argand_tabs_selected_decode`. | `argand_tabs`, `argand_scene_tabs` |
| Slider | `argand_slider_mount`, `argand_slider_configure`, `argand_slider_set`, `argand_slider_get`. One value, or a range of two thumbs that never cross, dragged, stepped or typed, on whole steps from the minimum; the value can be shown after the track. A press takes the nearer thumb and drags it; each pointer drags its own. A change emits `ARGAND_INTENT_SLIDER` with both ends, the thumb and whether it is finished, read with `argand_slider_change_decode`. | `argand_slider`, `argand_scene_slider` |
| Split | `argand_split_mount`, `argand_split_configure`, `argand_split_set`, `argand_split_get`, `argand_split_sizes`. Parts side by side or stacked, each its share of the room and at least its least size; edges dragged with the pointer, moved with the keys, and put back by a double press or Enter. | `ARGAND_INTENT_SPLIT` with the edge, the cell it stands on and whether the move is finished. |
| Tooltip | `argand_tooltips_mount`, `argand_tooltips_configure`, `argand_tooltip_set`, `argand_tooltips_get`. A host whose nodes show a tip beside them when the pointer rests there or a key leaves the focus there, above or below as there is room, wrapped to a width. | None: a tip never takes the pointer or the focus. |
| Popover | `argand_popover_push`, `argand_popover_set`, `argand_popover_placed`, with `argand_modal_dismiss`. A modal layer standing beside a node or a point, on the side that has room, holding the focus until it is closed. | `ARGAND_INTENT_MODAL_DISMISS` on Escape and on a press outside it. |
| Accordion | `argand_accordion_mount`, `argand_accordion_configure`, `argand_accordion_set`, `argand_accordion_is_open`, `argand_accordion_get`. Titles on rows of their own, each opening its section's body below it, one at a time or many, the bodies taking their own rows or sharing what is left. | `ARGAND_INTENT_ACCORDION` with the section and whether it is now open. |
| Code | `argand_code_mount`, `argand_code_configure`, with `argand_code_language_find` and `argand_code_next`. The text of a program in the colors of its language, one of ten or one of your own, with or without numbers, its long lines wrapped or cut with an ellipsis. | None. |
| Markdown | `argand_markdown_mount`, `argand_markdown_configure`, `argand_markdown_set`, `argand_markdown_append`, `argand_markdown_view`. Headings, lists, quotes, code, tables and links laid out for the width, from a text that may still be arriving. | None: its links lead where they say in a terminal and on a page. |
| Breadcrumb | `argand_breadcrumb_mount`, `argand_breadcrumb_configure`, `argand_breadcrumb_get`. A path along the top row over the program's content, the parts that do not fit folded into an ellipsis that opens a list of them. | `ARGAND_INTENT_BREADCRUMB` with the part chosen. |
| Pages | `argand_pages_mount`, `argand_pages_configure`, `argand_pages_set`, `argand_pages_get`. Page numbers along one row between two guillemets, the first and the last kept and an ellipsis for the pages left out when they do not fit. | `ARGAND_INTENT_PAGES` with the page turned to. |
| Toasts | `argand_toasts_mount`, `argand_toasts_configure`, `argand_toasts_post`, `argand_toasts_get`. Notification cards stacked in a corner over the program's content, the newest nearest the corner, a number shown at once and the older ones waiting. | The cards' `ARGAND_INTENT_NOTIFICATION`. |
| Command palette | `argand_palette_command_mount`, `argand_palette_command_configure`, `argand_palette_command_set_query`, `argand_palette_command_query`, `argand_palette_command_get`, `argand_palette_command_match`. A query over a menu's items, the commands that match best first, the characters matched in the engaged colour. | `ARGAND_INTENT_MENU`, as a menu's. |
| [Table](areas/tables.md) | `argand_table_mount`, `argand_table_configure`, `argand_table_set`, `argand_table_view`. Click or use Up, Down, Home, End, Page Up and Page Down to select. The wheel scrolls. A header click or Enter sorts. `argand_row_source_create` gives rows that change or are many. | `table`, The Night Collection |
| [Lanes](areas/lanes.md) | `argand_lanes_mount`, `argand_lanes_configure`, `argand_lanes_set`, `argand_lanes_view`, `argand_lanes_place`. Arrows go from mark to mark, Enter or a click activates one, `+`, `-`, `0` and Ctrl with the wheel zoom, a drag goes along. | `ARGAND_INTENT_LANES`, `lanes` |
| [Difference](areas/differences.md) | `argand_diff_view_mount`, `argand_diff_view_configure`, `argand_diff_view_set`, `argand_diff_view_fold`, `argand_diff_view_shown`. Up and Down select, `n` and `p` go from change to change, Left and Right fold and unfold a heading. | `ARGAND_INTENT_DIFF`, `diff_view` |
| [Terminal](areas/terminal.md) | `argand_terminal_view_mount`, `argand_terminal_view_configure`, `argand_terminal_view_scroll`, `argand_terminal_view_select`, `argand_terminal_view_shown`. Every key goes to the program; Shift with Page Up and Page Down scrolls, a drag selects. The terminal itself is `argand_terminal_create` and draws nothing. | `ARGAND_INTENT_TERMINAL`, `terminal_view` |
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
| Digit face, padding, stroke, per-segment ink, and how digits meet a field that is not of their size (`fit`, `across`, `down`) | `ArgandDigitsOptions` |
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
