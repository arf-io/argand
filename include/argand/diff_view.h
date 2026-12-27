#ifndef ARGAND_DIFF_VIEW_H
#define ARGAND_DIFF_VIEW_H

#include <argand/component.h>
#include <argand/controls.h>
#include <argand/diff.h>
#include <argand/event_rules.h>
#include <argand/rows.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Two texts and what became of the one in the other: in one column or side by side, with numbers, with what changed within
 * a line, and with the parts that did not change folded away. */

typedef enum ArgandDiffLayout {
    ARGAND_DIFF_ONE_COLUMN,
    ARGAND_DIFF_SIDE_BY_SIDE,
    ARGAND_DIFF_BY_WIDTH          /* Side by side from 100 columns on. */
} ArgandDiffLayout;

typedef struct ArgandDiffStyle {
    ArgandCellStyle normal;
    ArgandCellStyle removed, added;           /* Whole lines. */
    ArgandCellStyle removed_mark, added_mark; /* What changed within them. */
    ArgandCellStyle numbers, heading, selected;
    ArgandWidthPolicy width;
} ArgandDiffStyle;

typedef struct ArgandDiffState {
    uint32_t section, line;       /* What is selected, by its index in the difference: a line with its section, a section
                                   * without a line, or both ARGAND_DIFF_NONE. Given without its section, a line
                                   * finds it. */
    uint32_t first_row;           /* Rows scrolled off, at most as many as it takes to see the last. */
    uint32_t first_column;        /* Columns scrolled off, of both sides together. */
} ArgandDiffState;

typedef struct ArgandDiffViewOptions {
    ArgandByteView before, after; /* The two texts, UTF-8. */
    ArgandRowSource *before_source, *after_source;  /* Either one as rows, a line each, in place of the text: the first
                                   * column counts. When rows change it compares again, in the next step of the tree
                                   * (argand_tree_tick). Borrowed: destroyed, that text is empty. */
    ArgandByteView patch;         /* Or a patch in place of both, UTF-8. */
    ArgandDiffOptions compare;    /* How many lines around a change, and more: diff.h. */
    ArgandDiffLayout layout;
    bool headings;                /* A row above every changed part of two texts too. A patch always has them. */
    bool bare;                    /* No line numbers. The signs stay. */
    bool ascii;                   /* > and v and | in place of finer marks. */
    uint32_t tab_stop;            /* Zero is 4. At most 16. */
    uint32_t preferred_rows;      /* Preferred by layout. Zero: all of them, up to 24. */
    ArgandByteView unchanged;     /* What stands after the count of lines that are folded away. Empty: "unchanged lines". */
    ArgandByteView unended;       /* After a changed last line without a line end. Empty: "no line end". */
    const ArgandDiffStyle *style; /* NULL uses the stock control colors with red and green. */
    const ArgandDiffState *state; /* NULL: the beginning and nothing selected, or as the mounted view stands. */
} ArgandDiffViewOptions;

typedef struct ArgandDiffShown {
    ArgandDiffState state;
    ArgandDiffInfo info;
    uint32_t rows, visible_rows;  /* As they are folded now, and from the last successful publication. */
    uint32_t columns;             /* Of the longest line, or a few more. */
    bool side_by_side;
} ArgandDiffShown;

/* The stock colors, to change some of them. */
ArgandDiffStyle argand_diff_style_default(void);

/* With the focus, Up and Down, Page Up and Page Down, Home and End select a row, and n and p the next and previous change.
 * On a heading Left folds and Right unfolds, elsewhere they scroll sideways, always both sides. Enter and Space do what a
 * click does: they fold or unfold a heading, and activate a line. The wheel scrolls, sideways too, also with Shift.
 *
 * Lines that did not change are folded at first, and all else is open. When the texts change and no state is given, what a
 * person opened and closed stays so where it is still there. */
ArgandResult argand_diff_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    const ArgandDiffViewOptions *options, ArgandNodeId *out);
/* Replace everything. With no explicit state the place and the selection stay as far as they are still there. */
ArgandResult argand_diff_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandDiffViewOptions *options);
/* Write state without an event. What is newly selected is brought into view, and unfolded if it has to be. */
ArgandResult argand_diff_view_set(ArgandTree *tree, ArgandNodeId node, ArgandDiffState state);
/* Fold or unfold a section without an event. ARGAND_DIFF_NONE does so with all that have a heading. */
ArgandResult argand_diff_view_fold(ArgandTree *tree, ArgandNodeId node, uint32_t section, bool folded);
ArgandResult argand_diff_view_folded(const ArgandTree *tree, ArgandNodeId node, uint32_t section, bool *out);
ArgandResult argand_diff_view_shown(const ArgandTree *tree, ArgandNodeId node, ArgandDiffShown *out);
/* The difference itself, borrowed until the view is configured or destroyed, or its sources change. */
ArgandResult argand_diff_view_diff(const ArgandTree *tree, ArgandNodeId node, const ArgandDiff **out);

enum { ARGAND_INTENT_DIFF = 0x4e55000a };
typedef enum ArgandDiffEventKind {
    ARGAND_DIFF_SELECTED,         /* section and line */
    ARGAND_DIFF_ACTIVATED,        /* section and line: a click on a line, Enter or Space */
    ARGAND_DIFF_FOLDED,           /* section */
    ARGAND_DIFF_UNFOLDED,         /* section */
    ARGAND_DIFF_SCROLLED          /* row and column are the first ones now */
} ArgandDiffEventKind;
typedef struct ArgandDiffEvent {
    ArgandDiffEventKind kind;
    uint32_t section, line;       /* ARGAND_DIFF_NONE for a heading, and where they say nothing. */
    uint32_t row, column;
} ArgandDiffEvent;
ArgandResult argand_diff_event_decode(ArgandEventIntentView intent, ArgandDiffEvent *out);

#ifdef __cplusplus
}
#endif
#endif
