#ifndef ARGAND_TABS_H
#define ARGAND_TABS_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when a person selects a page; argand_tabs_selected_decode reads it. */
enum { ARGAND_INTENT_TABS = 0x4e550002 };

/* No name. */
#define ARGAND_TABS_NONE SIZE_MAX

typedef struct ArgandTabsOptions {
    const ArgandByteView *names;     /* one per page; the pages are the node's children, in the same order */
    size_t count;
    size_t selected;                 /* the page shown; below count, or 0 when there are no names */
    bool ascii;                      /* ">" and an ASCII frame in place of the guillemet and line drawing */
    const ArgandControlStyle *style; /* NULL: the stock control style */
} ArgandTabsOptions;

typedef struct ArgandTabsState {
    size_t selected;
    size_t hidden;       /* the first name that did not fit on the row at the node's size; the count when all fit */
    size_t highlighted;  /* the name lit in the list of those that did not fit; ARGAND_TABS_NONE when it is closed */
    bool open;           /* that list is open */
} ArgandTabsState;

/* Tabs: a row of names on the node's top row and, below it, the page that
 * belongs to the selected name. The pages are the node's children, mounted
 * by the program in the order of the names; only the selected page is
 * placed, so the others are neither drawn nor reached by the pointer or by
 * focus. A child beyond the names is not placed either.
 *
 * Names that do not fit end the row in a guillemet; pressing it opens the
 * list of the names that did not fit below it, placed by argand_place
 * (placement.h). With the node focused, Left and Right select the previous
 * and next name, Home and End the first and last, and Down opens that list;
 * keys to a page stay the page's. In the list, Up, Down, Home and End move the
 * highlight, Enter and Space select, Escape closes, and Tab closes it and
 * moves the focus on. A press on a name or a
 * row selects it, a press anywhere else inside the node closes the list, and
 * the pointer moving over a row lights it.
 *
 * A person's selection emits ARGAND_INTENT_TABS before anything changes.
 * The names and their texts are copied. Mount and configure refuse names
 * without data and a selection at or past the count with
 * ARGAND_RESULT_INVALID_ARGUMENT, and change nothing. */
ArgandResult argand_tabs_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandTabsOptions *options, ArgandNodeId *out);
/* Replace the names, the selection and the look; closes the list. */
ArgandResult argand_tabs_configure(ArgandTree *tree, ArgandNodeId node, const ArgandTabsOptions *options);
/* Select a page from the program: no intent is emitted. A focused node in the page it hides loses focus at the next
 * publication; the program moves focus where it wants it. ARGAND_RESULT_OUT_OF_RANGE at or past the count. */
ArgandResult argand_tabs_select(ArgandTree *tree, ArgandNodeId node, size_t index);
ArgandResult argand_tabs_get(const ArgandTree *tree, ArgandNodeId node, ArgandTabsState *out);
/* The page an ARGAND_INTENT_TABS selected. */
ArgandResult argand_tabs_selected_decode(ArgandIntentView intent, size_t *out);

#ifdef __cplusplus
}
#endif

#endif
