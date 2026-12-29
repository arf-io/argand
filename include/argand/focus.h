#ifndef ARGAND_FOCUS_H
#define ARGAND_FOCUS_H

#include <argand/component.h>
#include <argand/event.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Everything that can be clicked, by keyboard.
 *
 * With ArgandDispatchPolicy.traverse_focus, Tab and Shift+Tab go from one focusable node to the next. A component that
 * draws many things to click in one node, as a program does that draws its own page, says where they are while it paints:
 * a stop each. Tab then goes through the stops of the node too, Enter and Space do what a click there does (the node gets
 * the pointer's events, so nothing has to be written for it), and the tree draws a mark around the stop that has the focus.
 * The mark goes when the pointer is pressed, when something is typed, and when the component uses an arrow key or another
 * that moves a choice of its own; Tab goes on from where it was.
 *
 *     static ArgandResult paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
 *     {
 *         draw_a_button(paint, 2, 1);
 *         return argand_paint_stop(paint, &(ArgandFocusStop){.bounds = {{2, 1}, {10, 1}}, .id = SAVE});
 *     }
 *
 * The order is that of reading: by section, then by row, then by column. */

typedef enum ArgandStopKind {
    ARGAND_STOP_CLICK,          /* A click there does something. */
    ARGAND_STOP_COVER,          /* No stop: something that lies over what was said before it, and takes clicks from it. */
    ARGAND_STOP_ALONE,          /* No stop: from here on a dialog is drawn. What was said before is out of reach. */
    ARGAND_STOP_CHOSEN,         /* No stop: the one with this section, id and data is what the program's own keys, or what it
                                 * opened with, have chosen. When that becomes another one, Tab goes on from there, unless a
                                 * stop is marked or a click did it; from the beginning when there
                                 * is no such stop. bounds count for nothing. */
    ARGAND_STOP_KEY             /* A click there presses a key: a hint such as "n next" that can be pressed. The component does
                                 * not hear the click; what it does is what the key does. data is the key (event.h), id the
                                 * modifiers held with it and, from bit 16 on, how many keys after that one belong to it too:
                                 * '1' and 8 is "1-9", and each click presses the next. argand_key_hint_stop makes one. */
} ArgandStopKind;

typedef struct ArgandFocusStop {
    ArgandCellRect bounds;      /* In the node's own cells. What lies outside the node is cut off. */
    int32_t id, data;           /* What it is, for the program. The focus stays with these two and the section while the
                                 * stop moves. Two of the same are one, in two parts. */
    int32_t section;            /* Lower ones come first, whatever their rows: a header, a column, a footer. */
    ArgandStopKind kind;
} ArgandFocusStop;

/* Say that there is a stop, while the node paints. It holds until the node is painted again. INVALID_ARGUMENT for an unknown
 * kind. */
ArgandResult argand_paint_stop(ArgandPaintContext *paint, const ArgandFocusStop *stop);

/* ---- Keys that can be pressed ---------------------------------------------
 *
 * A line of hints at the bottom of a screen names keys, and a finger has none. Say where they are with ARGAND_STOP_KEY and
 * each hint is a control: it is pressed with the pointer, a finger, or Tab and Enter, and the key it names comes to the
 * program as if it had been typed, through the same host, the same reserved keys and the same component. A label does all of
 * it by itself with ArgandLabelOptions.keys (widgets.h).
 *
 * The four hosts of the library and the application kit give the pressed key to the program. A loop of one's own does it
 * after each argand_tree_dispatch:
 *
 *     ArgandKeyInput key;
 *     ArgandByteView text;
 *     while (argand_tree_take_pressed_key(tree, &key, &text)) my_own_way_of_giving_a_key(key, text); */

/* A key that a text names, and the bytes of the text that say so with what the key does: "n next" is 'n', 0 to 6. */
typedef struct ArgandKeyHint {
    size_t begin, end;
    uint32_t key, modifiers;    /* event.h */
    uint32_t more;              /* So many keys after this one belong to it: 8 for "1-9". */
} ArgandKeyHint;

/* The keys a line of hints names, in order. Between two of them are two spaces, " · ", " | " or the end of a line. Each
 * begins with a key or several, and the words after that say what it does: "esc back", "up/down choose", "ctrl+s or F5:
 * save", "1-9 palette", "← → language". Of several the last has the words. What begins with anything else, as "click a
 * name", names none. *count is how many there are, of which the first `capacity` are written. INVALID_ARGUMENT for text that
 * is not UTF-8. */
ArgandResult argand_key_hints(ArgandByteView text, ArgandKeyHint *out, size_t capacity, size_t *count);
/* The stop of one, drawn at these cells. Give it the section it belongs to. */
ArgandFocusStop argand_key_hint_stop(const ArgandKeyHint *hint, ArgandCellRect bounds);

/* The key that a click, or Enter, on an ARGAND_STOP_KEY pressed since the last call, once, with the text it types (borrowed
 * until the next one is pressed). Dispatch it as a key that is pressed: it is never released. */
bool argand_tree_take_pressed_key(ArgandTree *tree, ArgandKeyInput *key, ArgandByteView *text);
/* For a component that shows a tree of its own: a key pressed in that tree, to be taken from this one. Like
 * argand_event_copy it counts only when the callback succeeds. */
ArgandResult argand_event_press_key(ArgandEventContext *context, const ArgandKeyInput *key);

/* A finger is not a mouse, and a hint is a small thing to hit. While this is set, a press beside a key stop still means it:
 * each is at least this large, and where two are within reach the nearer one is meant. A host sets it before the events of a
 * finger and sets it to zero before those of a mouse; the library's web and GTK hosts do. Zero: as large as they are drawn. */
ArgandResult argand_tree_set_finger_size(ArgandTree *tree, ArgandCellSize cells);
ArgandCellSize argand_tree_finger_size(const ArgandTree *tree);
/* The cells a finger of so many pixels takes, where a cell has these; 44 (ARGAND_FINGER_PIXELS) is what a finger needs. */
#define ARGAND_FINGER_PIXELS 44
ArgandCellSize argand_finger_cells(double pixels, double cell_width, double cell_height);

/* What a node does with Tab. */
typedef enum ArgandTabUse {
    ARGAND_TAB_AUTOMATIC,       /* The component is asked first, as with every key, unless it has stops and nothing is being
                                 * typed into it (argand_tree_takes_text). */
    ARGAND_TAB_KEPT,            /* The component is asked first also then: an editor in which Tab writes. */
    ARGAND_TAB_TAKEN,           /* The component never gets Tab: an editor that Tab leaves. */
    ARGAND_TAB_INNER,           /* The component shows a tree of its own: it is asked first, also when Tab comes to it, and
                                 * the focus goes on when it does not use the key. Give the inner tree
                                 * ArgandFocusOptions.leaves. */
    ARGAND_TAB_PASSED           /* Tab passes it by. A click still gives it the focus. */
} ArgandTabUse;
ArgandResult argand_tree_set_tab(ArgandTree *tree, ArgandNodeId node, ArgandTabUse use);
ArgandTabUse argand_tree_tab(const ArgandTree *tree, ArgandNodeId node);

/* More than is shown. Tab is about to go out of a section of the node, or into the node: `from` is the section it leaves,
 * INT32_MIN or INT32_MAX when it comes from before or after the node. When there is a section next to it that is not shown,
 * or not at its place, the program begins to bring it into view, writes which it is and returns true; the focus waits until
 * it has a stop. False: the tree goes on with what is shown. With `asking` nothing may be changed: it is only to know
 * whether Tab would leave. */
typedef struct ArgandFocusReveal { int32_t from; bool reverse, asking; } ArgandFocusReveal;
typedef bool (*ArgandFocusRevealer)(void *user, const ArgandFocusReveal *reveal, int32_t *section);
ArgandResult argand_tree_set_focus_reveal(ArgandTree *tree, ArgandNodeId node, ArgandFocusRevealer reveal, void *user);

typedef enum ArgandFocusMark {
    ARGAND_FOCUS_MARK_AUTOMATIC,    /* Calm: one or two rows are filled, more get a thin line round them. Letters under the line
                                     * stay and take its color; where most of it would be letters the edge is filled as in EDGE. */
    ARGAND_FOCUS_MARK_FILL,
    ARGAND_FOCUS_MARK_EDGE,         /* Strong: the edge is filled, one cell wide, so one or two rows are all of it. */
    ARGAND_FOCUS_MARK_NONE          /* The program draws its own, from argand_tree_focus_stop. */
} ArgandFocusMark;

/* Zero is stock. */
typedef struct ArgandFocusOptions {
    ArgandFocusMark mark;
    ArgandRgba color;           /* Alpha zero: amber, or blue on light, or another that stands out from what is there. */
    bool leaves;                /* After the last stop, and before the first, Tab is not used, for what is around the tree to
                                 * take: a page, a window's other widgets. Zero: after the last comes the first. A focus scope,
                                 * such as a modal window, keeps the focus either way. */
    ArgandRgba accent;          /* The color the program would like, such as its palette's accent: taken where it stands out by
                                 * 3 to 1, else the choice is as if there were none. Alpha zero: none. Unused with a color. */
    bool ascii;                 /* The thin line is drawn with + - and |. */
} ArgandFocusOptions;
ArgandResult argand_tree_set_focus_options(ArgandTree *tree, const ArgandFocusOptions *options);
ArgandFocusOptions argand_tree_focus_options(const ArgandTree *tree);

/* The stop that has the focus, in its node's cells. False when none has, or the pointer was used since. */
bool argand_tree_focus_stop(const ArgandTree *tree, ArgandNodeId *node, ArgandFocusStop *stop);

/* What a press at this cell of the tree is on: the component, and its stop there. A component that says no stops takes every
 * press on it, and the stop is then empty. False where nothing can be pressed: outside, or beside the stops of a component that
 * says them. For a pointer that changes its shape. */
bool argand_tree_stop_at(const ArgandTree *tree, ArgandCellPoint at, ArgandNodeId *node, ArgandFocusStop *stop);
/* The focus was moved by a key, and not by the pointer since. */
bool argand_tree_focus_by_key(const ArgandTree *tree);
/* Whether Tab, or Shift+Tab, would now go out of the tree (ArgandFocusOptions.leaves). For a host that has to know before it
 * sends the key. False also where only the component could tell. */
bool argand_tree_tab_leaves(ArgandTree *tree, bool reverse);
/* The focus is outside: the next Tab comes to the first stop, Shift+Tab to the last, and there is no mark. Nor does a component
 * draw itself as focused: while it paints, argand_tree_focus names none. What had the focus keeps its place, and has it again with
 * the next key it uses or the next press on it. */
ArgandResult argand_tree_focus_outside(ArgandTree *tree);

/* "calm" or "automatic", "fill", "strong" or "edge", and "none", for a program that lets its user choose. */
ArgandResult argand_focus_mark_parse(const char *name, ArgandFocusMark *out);

#ifdef __cplusplus
}
#endif
#endif
