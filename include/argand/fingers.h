#ifndef ARGAND_FINGERS_H
#define ARGAND_FINGERS_H

#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What fingers mean together: two move, pinch and turn; one presses long or
 * swipes. A component keeps an ArgandFingers in its state, takes the capture
 * of each finger that goes down on it and gives argand_fingers_event every
 * pointer event it hears. It works the same behind every host that gives a
 * finger a number of its own (ArgandPointerInput.id).
 *
 * With two fingers or more the report says how the middle between them went,
 * how much farther apart they are and how far they turned about it. A finger
 * that joins or leaves makes no jump. One finger alone reports no movement:
 * its events have it already, and a page scrolls with it.
 *
 * A long press is one finger that stays where it is. It is reported once,
 * while the finger is still down, so argand_fingers_tick has to be called
 * at report.next (ArgandEventReply.next and ArgandUpdateReply.next take it
 * as it is). A swipe is one
 * finger that goes far and up again soon; it is reported as it goes up. A
 * finger that was ever down beside another one does neither. */
typedef enum ArgandSwipe { ARGAND_SWIPE_NONE, ARGAND_SWIPE_LEFT, ARGAND_SWIPE_RIGHT, ARGAND_SWIPE_UP, ARGAND_SWIPE_DOWN } ArgandSwipe;

/* Zero is every gesture, by fingers and pens, with the numbers named here. */
typedef struct ArgandFingersOptions {
    bool no_pan, no_pinch, no_turn, no_long_press, no_swipe;
    bool mouse;                     /* The mouse's first button presses long and swipes as well. */
    ArgandTimeUs long_press_us;     /* Zero: 500,000. */
    double still_rows;              /* So far a finger may wander and still press long. Zero: 1. */
    ArgandTimeUs swipe_us;          /* A swipe is over within this. Zero: 300,000. */
    double swipe_rows;              /* And goes at least so far. Zero: 4. */
    double cell_aspect;             /* How much taller than wide a cell is. Zero: 2. */
} ArgandFingersOptions;

enum { ARGAND_FINGERS_LIMIT = 10 };

/* Zero is no finger down. The fields are the library's. */
typedef struct ArgandFinger {
    ArgandPointerId id;
    double x, y, from_x, from_y;
    ArgandTimeUs since;
} ArgandFinger;
typedef struct ArgandFingers {
    ArgandFinger finger[ARGAND_FINGERS_LIMIT];
    uint32_t count;
    bool together, pressed, moved;  /* Since the first went down: another was beside it; it pressed long; it wandered. */
} ArgandFingers;

typedef struct ArgandFingersReport {
    uint32_t count;                 /* Fingers down now. */
    double x, y;                    /* The middle between them, in cells of the frame; of the last finger as it goes up. */
    double pan_x, pan_y;            /* How far the middle went, in cells. */
    double pinch;                   /* Times as far apart as before; 1 is no pinch. */
    double turn;                    /* Radians about the middle, clockwise on the screen. */
    bool long_press;
    ArgandSwipe swipe;
    ArgandDeadline next;            /* When to call argand_fingers_tick. */
} ArgandFingersReport;

/* One pointer event, a cancel with it; other kinds change nothing. NULL options are zero options. INVALID_ARGUMENT for a
 * missing record, an event argand_event_validate refuses, or an option that is negative or no number. */
ArgandResult argand_fingers_event(ArgandFingers *fingers, const ArgandFingersOptions *options, const ArgandEvent *event,
                                  ArgandFingersReport *report);
ArgandResult argand_fingers_tick(ArgandFingers *fingers, const ArgandFingersOptions *options, ArgandTimeUs now,
                                 ArgandFingersReport *report);

#ifdef __cplusplus
}
#endif

#endif
