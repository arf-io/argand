#ifndef ARGAND_SLIDER_H
#define ARGAND_SLIDER_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when a person moves a slider; argand_slider_change_decode reads it. */
enum { ARGAND_INTENT_SLIDER = 0x4e550003 };

typedef struct ArgandSliderOptions {
    double minimum, maximum;         /* both zero: 0 to 1 */
    double step;                     /* 0: any value; otherwise values are minimum + k * step, at most maximum */
    double page;                     /* what PageUp and PageDown move; 0: a tenth of the range, at least a step */
    double value;                    /* the value, or a range's low end */
    double high;                     /* a range's high end; unused for one value */
    bool range;                      /* two thumbs, low and high, that never cross */
    bool vertical;                   /* the minimum at the bottom */
    bool show_value;                 /* the value, or the range, after the track, with the fewest decimals
                                      * that write the step and the minimum exactly (no step: 2, 1 or 0 by
                                      * the range) */
    bool ascii;                      /* '-', '=' and 'O' (vertical '|', '#') in place of line drawing and a disc */
    const ArgandControlStyle *style; /* NULL: the stock control style. normal: the value, and the track dimmed
                                      * halfway to its background; engaged's background: the filled part and
                                      * the thumbs; focused: the thumb the keys move, while the slider has focus */
} ArgandSliderOptions;

typedef struct ArgandSliderState {
    double value, high;
    uint32_t thumb;     /* the thumb keys and typing move: 0 the value or low end, 1 the high end */
    uint32_t dragged;   /* bit 0: the low thumb is held by a pointer, bit 1: the high thumb */
    bool typing;        /* a number is being typed */
} ArgandSliderState;

/* What one ARGAND_INTENT_SLIDER says: both ends as they are after the change, the thumb that moved, and whether
 * the change is finished: a pointer's release (or the system taking it away), a key's step or a typed number.
 * Every change of one drag before its finish belongs to that drag, so one drag can be one undo step. */
typedef struct ArgandSliderChange {
    double value, high;
    uint32_t thumb;
    bool done;
} ArgandSliderChange;

/* A slider: one value, or a range between two, dragged, stepped or typed.
 *
 * A press on the track takes the pointer and the focus, moves the nearer
 * thumb there and drags it until that pointer is released; each pointer
 * drags the thumb it pressed, so two pointers move the two thumbs of a range
 * at once. A node that loses the focus loses its pointers (the component
 * protocol's rule), so the mouse's press on another slider ends this one's drag; a second finger's does not
 * (ARGAND_POINTER_FINGER), and two fingers move two sliders. Two thumbs in one place give the
 * drag the one on the side it goes. A thumb lands on whole cells, so a drag
 * reaches one value a cell; the keys reach every step. With the slider focused, Left and Down step
 * down, Right and Up step up (one step, or a hundredth of the range when there
 * is no step), PageDown and PageUp move a page, Home and End go to the ends,
 * and in a range Space changes the thumb the keys move. Digits, '.', '-', '+',
 * 'e' and 'E' start typing a number, shown after the track; Enter takes it,
 * as JSON spells numbers, put inside the range and on the step, and so does
 * Tab, which then moves the focus on; Escape, a number that does not read and
 * a loss of focus drop it, and Backspace takes back a character.
 *
 * A person's change emits ARGAND_INTENT_SLIDER before anything changes, and
 * nothing is emitted when nothing changes, except the end of a drag. Mount,
 * configure and set refuse a value that is not finite, a minimum not below
 * the maximum (unless both are zero), a negative step or page, a value outside
 * the range, and a high end below the value or above the maximum, with
 * ARGAND_RESULT_INVALID_ARGUMENT, and change nothing; a value between steps
 * is taken to the nearest step. The limits are finite: a number with no
 * limits that slides relative to its value is the program's to build, on
 * limits it moves. */
ArgandResult argand_slider_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandSliderOptions *options, ArgandNodeId *out);
/* Replace everything, the value included; any drag and typing end without an intent. */
ArgandResult argand_slider_configure(ArgandTree *tree, ArgandNodeId node, const ArgandSliderOptions *options);
/* Set the value (and a range's high end) from the program: no intent is emitted, and any typing ends. */
ArgandResult argand_slider_set(ArgandTree *tree, ArgandNodeId node, double value, double high);
ArgandResult argand_slider_get(const ArgandTree *tree, ArgandNodeId node, ArgandSliderState *out);
ArgandResult argand_slider_change_decode(ArgandIntentView intent, ArgandSliderChange *out);

#ifdef __cplusplus
}
#endif

#endif
