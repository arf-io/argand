#ifndef ARGAND_CONTROLS_H
#define ARGAND_CONTROLS_H

#include <argand/editor.h>
#include <argand/skin.h>
#include <argand/widgets.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { ARGAND_INTENT_CONTROL = 0x4e430001 };
typedef enum ArgandControlEventKind {
    ARGAND_CONTROL_ACTIVATED, ARGAND_CONTROL_ITEM_CHANGED, ARGAND_CONTROL_CHECKBOX_CHANGED,
    ARGAND_CONTROL_CHOICE_CHANGED, ARGAND_CONTROL_SCROLL_CHANGED, ARGAND_CONTROL_EDITOR_CHANGED,
    ARGAND_CONTROL_EDITOR_SUBMITTED,
} ArgandControlEventKind;
typedef struct ArgandControlEvent { ArgandControlEventKind kind; uint64_t value; } ArgandControlEvent;
ArgandResult argand_control_event_decode(ArgandIntentView intent, ArgandControlEvent *out);

/* A short decoration drawn beside a control's label: a run of scalars
 * that each occupy one column, possibly empty. Malformed, wide or
 * oversized input returns the empty mark. */
enum { ARGAND_MARK_BYTES = 23 };
typedef struct ArgandMark { char utf8[ARGAND_MARK_BYTES]; uint8_t length; } ArgandMark;
ArgandMark argand_mark_text(const char *utf8);

/* The marks of every press and choice control. A two-state control
 * reserves the wider of its two marks, so a change of state never moves
 * the label. An empty mark draws nothing and reserves no columns. */
typedef struct ArgandControlMarks {
    ArgandMark button_open, button_close;
    ArgandMark item_off, item_on;
    ArgandMark checkbox_off, checkbox_on;
    ArgandMark radio_off, radio_on;
    ArgandMark list_off, list_on;
    ArgandMark choice_disabled;
    ArgandMark select_closed, select_open;
} ArgandControlMarks;
/* The stock ASCII marks, as a starting point to change. A zero-initialized
 * record draws labels alone. */
ArgandControlMarks argand_control_marks_default(void);

typedef struct ArgandControlStyle {
    ArgandCellStyle normal, focused, engaged;
    ArgandWidthPolicy width;
    bool custom_marks;      /* Draw marks exactly as given. False draws the stock marks. */
    ArgandControlMarks marks;
    ArgandWrapMode wrap;    /* Button, item and checkbox labels wrap over the assigned rows.
                               ARGAND_WRAP_NONE keeps one row. */
} ArgandControlStyle;
ArgandControlStyle argand_control_style_default(void);

/* Label views are copied. NULL style uses the stock palette. User actions
 * emit typed intents. Programmatic setters only change state and invalidate. */
ArgandResult argand_button_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 ArgandByteView label, const ArgandControlStyle *style, ArgandNodeId *out);
ArgandResult argand_button_pressed(const ArgandTree *tree, ArgandNodeId node, bool *out);
ArgandResult argand_item_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               ArgandByteView label, const ArgandControlStyle *style, bool selected, ArgandNodeId *out);
ArgandResult argand_item_get(const ArgandTree *tree, ArgandNodeId node, bool *out);
ArgandResult argand_item_set(ArgandTree *tree, ArgandNodeId node, bool selected);
ArgandResult argand_checkbox_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   ArgandByteView label, const ArgandControlStyle *style, bool checked, ArgandNodeId *out);
ArgandResult argand_checkbox_get(const ArgandTree *tree, ArgandNodeId node, bool *out);
ArgandResult argand_checkbox_set(ArgandTree *tree, ArgandNodeId node, bool checked);
/* Replace a mounted control's label and style (NULL: the stock palette).
 * The node, focus, the selected or checked value and a press in progress
 * are kept. */
ArgandResult argand_button_configure(ArgandTree *tree, ArgandNodeId node, ArgandByteView label, const ArgandControlStyle *style);
ArgandResult argand_item_configure(ArgandTree *tree, ArgandNodeId node, ArgandByteView label, const ArgandControlStyle *style);
ArgandResult argand_checkbox_configure(ArgandTree *tree, ArgandNodeId node, ArgandByteView label, const ArgandControlStyle *style);

#define ARGAND_CHOICE_NONE SIZE_MAX
typedef enum ArgandChoiceKind { ARGAND_CHOICE_LIST, ARGAND_CHOICE_RADIO, ARGAND_CHOICE_SELECT } ArgandChoiceKind;
typedef struct ArgandChoiceEntry { ArgandByteView label; bool disabled; } ArgandChoiceEntry;
typedef struct ArgandChoiceOptions {
    ArgandChoiceKind kind;
    const ArgandChoiceEntry *entries;
    size_t count, selected;
    uint32_t visible_rows;       /* Zero selects all available rows. */
    const ArgandControlStyle *style;
} ArgandChoiceOptions;
typedef struct ArgandChoiceState { size_t selected; bool expanded; } ArgandChoiceState;
/* A list or radio group displays a bounded window. A select can expand
 * inside its assigned bounds. The tree copies the array and labels. */
ArgandResult argand_choice_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandChoiceOptions *options, ArgandNodeId *out);
ArgandResult argand_choice_configure(ArgandTree *tree, ArgandNodeId node, const ArgandChoiceOptions *options);
ArgandResult argand_choice_get(const ArgandTree *tree, ArgandNodeId node, ArgandChoiceState *out);
ArgandResult argand_choice_set(ArgandTree *tree, ArgandNodeId node, size_t selected);

/* The cursor glyph defaults to a full block. */
typedef struct ArgandCursorOptions {
    ArgandCellStyle style;
    ArgandTimeUs phase_us;
    bool visible;
    ArgandGlyph glyph;
} ArgandCursorOptions;
/* The wait frames default to a four-step braille spinner, or to the ASCII
 * bar when ascii is set. A pattern supplies any number of frames up to
 * ARGAND_GLYPH_PATTERN_STEPS, one per phase; its own offset and step are unused. */
typedef struct ArgandWaitOptions {
    ArgandCellStyle style;
    ArgandTimeUs phase_us;
    bool ascii;
    ArgandGlyphPattern frames;
    /* Any number of frames, one grapheme cluster each, copied at mount and
     * set; nonempty, it takes precedence over the pattern. */
    ArgandByteView sequence;
    /* A positive alpha mixes the frame's ink over the cell beneath
     * (<argand/paint_mix.h>) in place of the style colors. */
    ArgandRgba ink;
    double ink_alpha;
} ArgandWaitOptions;
/* A bar fills from the left or the top, or from the far end when reversed.
 * The ramp resolves the boundary cell: its first step is drawn in the
 * remaining colors, every later step in the filled foreground over the
 * remaining background. The stock ramp is left-anchored eighth blocks for a
 * horizontal bar, bottom-anchored eighths for a reversed vertical bar and a
 * solid block otherwise. Set ascii for '-' and '#'. */
typedef struct ArgandProgressOptions {
    uint32_t value, maximum;
    ArgandCellStyle filled, remaining;
    bool vertical;
    bool reversed, ascii;
    ArgandGlyphRamp ramp;
} ArgandProgressOptions;
/* The stock track is a light line that turns heavy under focus, and the
 * stock thumb is a full block. Set ascii for '.', '#' and a focused '@'. */
typedef struct ArgandScrollBarOptions {
    uint32_t content, viewport, offset;
    ArgandCellStyle thumb, track;
    bool vertical;
    bool ascii;
    ArgandGlyph thumb_glyph, track_glyph, focused_thumb_glyph, focused_track_glyph;
} ArgandScrollBarOptions;
/* Cursor and wait use caller ticks. A zero phase leaves them steady. An
 * invalid glyph, ramp or pattern fails a mount or set with INVALID_ARGUMENT. */
ArgandResult argand_cursor_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 ArgandCursorOptions options, ArgandNodeId *out);
ArgandResult argand_cursor_set(ArgandTree *tree, ArgandNodeId node, ArgandCursorOptions options);
ArgandResult argand_wait_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               ArgandWaitOptions options, ArgandNodeId *out);
ArgandResult argand_wait_set(ArgandTree *tree, ArgandNodeId node, ArgandWaitOptions options);
ArgandResult argand_progress_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   ArgandProgressOptions options, ArgandNodeId *out);
ArgandResult argand_progress_set(ArgandTree *tree, ArgandNodeId node, ArgandProgressOptions options);
ArgandResult argand_progress_get(const ArgandTree *tree, ArgandNodeId node, ArgandProgressOptions *out);
ArgandResult argand_scrollbar_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    ArgandScrollBarOptions options, ArgandNodeId *out);
ArgandResult argand_scrollbar_set(ArgandTree *tree, ArgandNodeId node, ArgandScrollBarOptions options);
ArgandResult argand_scrollbar_get(const ArgandTree *tree, ArgandNodeId node, ArgandScrollBarOptions *out);

typedef struct ArgandEditorViewOptions {
    ArgandEditor *editor;
    const ArgandEditorKeyMap *keys;
    const ArgandControlStyle *style;
    ArgandWrapMode wrap;
    bool follow_caret, show_caret, submit_on_enter, scroll_keys;
} ArgandEditorViewOptions;
/* The editor and optional register bank are borrowed for the mount's
 * lifetime. Key bindings and styles are copied. Frame using a parent panel. */
ArgandResult argand_editor_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                      const ArgandEditorViewOptions *options, ArgandNodeId *out);
/* Replace every option of a mounted view in place, keeping the node, its
 * focus, its scroll request and a press in progress. */
ArgandResult argand_editor_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandEditorViewOptions *options);
ArgandResult argand_editor_view_scroll(ArgandTree *tree, ArgandNodeId node, ArgandCellSize requested);
ArgandResult argand_editor_view_offset(const ArgandTree *tree, ArgandNodeId node, ArgandCellSize *out);

#ifdef __cplusplus
}
#endif
#endif
