#ifndef ARGAND_LANES_H
#define ARGAND_LANES_H

#include <argand/component.h>
#include <argand/controls.h>
#include <argand/event_rules.h>
#include <argand/rows.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Lanes over time: a line for each thing that goes on, marks for when it did, one axis for all of them. */

#define ARGAND_LANES_NONE UINT32_MAX

typedef struct ArgandLane {
    ArgandByteView name;          /* At the left, one line. */
    ArgandRgba ink;               /* What its marks are filled with, unless they say otherwise. Zero: as the style. */
} ArgandLane;

typedef struct ArgandLaneMark {
    uint32_t lane;
    double start, end;            /* An end at the start is a moment, shown as a diamond. Numbers of any unit: seconds
                                   * with `time`. */
    bool open;                    /* It has not ended yet: it goes on to the end of the view. `end` is left out. */
    ArgandByteView label;         /* In a mark that has room for it, and behind a moment. One line. */
    ArgandRgba ground, ink;       /* Its filling and its letters. Zero: as the lane, and dark or light by the filling. */
} ArgandLaneMark;

typedef struct ArgandLanesStyle {
    ArgandCellStyle axis, names, normal, selected;
    ArgandRgba mark;              /* The filling of the marks of a lane without an ink. */
    ArgandRgba cursor;
    ArgandWidthPolicy width;
} ArgandLanesStyle;

typedef struct ArgandLanesState {
    double start, end;            /* What is in view. Both zero: everything there is, also what is still to come. */
    double cursor;
    bool has_cursor;              /* A line through all lanes at `cursor`. */
    uint32_t selected;            /* A mark or ARGAND_LANES_NONE. */
    uint32_t first_line;          /* Lines scrolled off, at most as many as it takes to see the last. */
} ArgandLanesState;

typedef struct ArgandLanesOptions {
    const ArgandLane *lanes;
    uint32_t lane_count;          /* At most 1024. */
    const ArgandLaneMark *marks;  /* In any order. */
    uint32_t mark_count;          /* At most 65536. */
    ArgandRowSource *source;      /* The marks as rows, in place of `marks`: the name of the lane, start, end, and if there is
                                   * a fourth column, the label. An empty end is a moment, and + goes on. A name that no
                                   * lane has gets a lane of its own. The colours of the label's cell are the mark's. A
                                   * row without a start or with an end before it is not shown. Of more than 65536 rows
                                   * the last ones are. Borrowed: destroyed, the view shows no marks. */
    double first, last;           /* What everything reaches over at least. Both zero: from the first mark to the last. */
    bool time;                    /* The numbers are seconds, and the axis says 0:42 and 2h 14m. */
    bool follow;                  /* When the end of everything is in view and later marks come, so are they. */
    bool bare;                    /* No axis. */
    bool detail;                  /* A line at the bottom about the mark under the pointer, or else the selected one. */
    uint32_t stack;               /* Marks of a lane that overlap stand under one another, in up to so many lines, 16 at
                                   * most. Zero and one: over one another, the later ones in front. */
    uint32_t name_columns;        /* Zero: as the longest name, up to a third of the width. */
    uint32_t preferred_lines;     /* Lines of lanes preferred by layout. Zero: all of them, up to 24. */
    bool ascii;                   /* * and > and | in place of a diamond and finer marks. */
    const ArgandLanesStyle *style;/* NULL uses the stock control colors. */
    const ArgandLanesState *state;/* NULL: everything in view and nothing selected, or as the mounted view stands. */
} ArgandLanesOptions;

typedef struct ArgandLanesView {
    ArgandLanesState state;
    double start, end;            /* What is in view, in numbers also when that is everything. */
    double first, last;           /* What everything is. */
    uint32_t lanes, marks;        /* How many there are; with a source, how many rows were read. */
    uint32_t lines, visible_lines;/* Of all lanes, and from the last successful publication. */
    uint32_t pointed;             /* The mark under the pointer or ARGAND_LANES_NONE. */
} ArgandLanesView;

/* The stock colors, to change some of them. */
ArgandLanesStyle argand_lanes_style_default(void);

/* A line is as high as a cell, and everything in view is spread over the width. A mark takes at least one cell, so that a
 * short one among long ones is still there.
 *
 * With the focus, Left and Right go to the mark before and after in the lane, Up and Down to the nearest one in the next
 * lane that has any, Home and End to the first and last. Enter and Space do what a click does: they activate the mark.
 * +, - and 0 zoom in, out and to everything, around the selected mark or the middle; Page Up and Page Down go back and
 * forth in time. The wheel scrolls the lanes, with Ctrl it zooms around the pointer, and sideways or with Shift it goes
 * along the time. A drag on a lane moves what is in view, one on the axis the cursor.
 *
 * Marks are named by their index in `marks`, or by their row in the source. A selection that is no longer there is
 * dropped. What a source changes is read in the next step of the tree (argand_tree_tick). */
ArgandResult argand_lanes_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandLanesOptions *options, ArgandNodeId *out);
/* Replace everything. With no explicit state what is in view, the cursor and the selection stay. */
ArgandResult argand_lanes_configure(ArgandTree *tree, ArgandNodeId node, const ArgandLanesOptions *options);
/* Write state without an event. A mark that is newly selected is brought into view. */
ArgandResult argand_lanes_set(ArgandTree *tree, ArgandNodeId node, ArgandLanesState state);
ArgandResult argand_lanes_view(const ArgandTree *tree, ArgandNodeId node, ArgandLanesView *out);
/* Where a mark stands on the last published frame, in cells of the view. False in `visible` for one that is out of it. */
ArgandResult argand_lanes_place(const ArgandTree *tree, ArgandNodeId node, uint32_t mark, bool *visible, ArgandCellRect *out);

enum { ARGAND_INTENT_LANES = 0x4e550009 };
typedef enum ArgandLanesEventKind {
    ARGAND_LANES_SELECTED,        /* mark */
    ARGAND_LANES_ACTIVATED,       /* mark: a click, Enter or Space */
    ARGAND_LANES_POINTED,         /* mark, or ARGAND_LANES_NONE when the pointer went from one to an empty place */
    ARGAND_LANES_VIEWED,          /* start and end are in view now */
    ARGAND_LANES_CURSOR,          /* start is where the cursor is now */
    ARGAND_LANES_SCROLLED         /* line is the first one now */
} ArgandLanesEventKind;
typedef struct ArgandLanesEvent {
    ArgandLanesEventKind kind;
    uint32_t mark, line;
    double start, end;
} ArgandLanesEvent;
ArgandResult argand_lanes_event_decode(ArgandEventIntentView intent, ArgandLanesEvent *out);

#ifdef __cplusplus
}
#endif
#endif
