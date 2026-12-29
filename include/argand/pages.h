#ifndef ARGAND_PAGES_H
#define ARGAND_PAGES_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when a person turns to another page; argand_pages_chosen_decode reads it. */
enum { ARGAND_INTENT_PAGES = 0x4e550007 };

typedef struct ArgandPagesOptions {
    size_t count;                    /* the number of pages; none draws an empty row */
    size_t current;                  /* the page shown, counted from zero; past the last is the last */
    bool ascii;                      /* "<", ">" and "..." in place of the single guillemets and the ellipsis */
    const ArgandControlStyle *style; /* NULL: the stock control style */
} ArgandPagesOptions;

typedef struct ArgandPagesState {
    size_t current;  /* the page shown, counted from zero */
    size_t count;
} ArgandPagesState;

/* Page numbers along one row: the numbers, counted from one, between a
 * guillemet that goes back a page and one that goes on a page. The page shown
 * is drawn engaged, or focused while the node holds the focus; a guillemet
 * that has no page to go to is dimmed.
 *
 * When every number does not fit, the row keeps the first and the last page
 * and as many pages around the one shown as fit, and an ellipsis stands for
 * each run of pages left out; a run of one page shows that page. When even
 * that does not fit, the row shows the page alone between the guillemets, and
 * then the page alone, cut short when it must be.
 *
 * With the node focused, Left and PageUp go back a page, Right and PageDown go
 * on a page, Home and End go to the first and the last page. A press on a
 * number turns to it, a press on a guillemet goes back or on, and a press on
 * an ellipsis turns to the middle of the pages it stands for.
 *
 * Turning emits ARGAND_INTENT_PAGES with the new page's index and draws it as
 * the page shown; the program shows what is on it. Turning to the page already
 * shown emits nothing. The node asks for one row and the width of every
 * number. */
ArgandResult argand_pages_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                const ArgandPagesOptions *options, ArgandNodeId *out);
/* Replace the count, the page shown and the look. */
ArgandResult argand_pages_configure(ArgandTree *tree, ArgandNodeId node, const ArgandPagesOptions *options);
/* Show a page from the program: no intent is emitted. A page past the last is refused with
 * ARGAND_RESULT_OUT_OF_RANGE. */
ArgandResult argand_pages_set(ArgandTree *tree, ArgandNodeId node, size_t page);
ArgandResult argand_pages_get(const ArgandTree *tree, ArgandNodeId node, ArgandPagesState *out);
/* The page an ARGAND_INTENT_PAGES turned to. */
ArgandResult argand_pages_chosen_decode(ArgandIntentView intent, size_t *out);

#ifdef __cplusplus
}
#endif

#endif
