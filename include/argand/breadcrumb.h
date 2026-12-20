#ifndef ARGAND_BREADCRUMB_H
#define ARGAND_BREADCRUMB_H

#include <argand/controls.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Emitted when a person chooses a part of the path; argand_breadcrumb_chosen_decode reads it. */
enum { ARGAND_INTENT_BREADCRUMB = 0x4e550006 };

/* No part. */
#define ARGAND_BREADCRUMB_NONE SIZE_MAX

typedef struct ArgandBreadcrumbOptions {
    const ArgandByteView *parts;     /* the path, first to last; the last is where the person is */
    size_t count;
    bool ascii;                      /* ">" and "..." in place of the single guillemet and the ellipsis */
    const ArgandControlStyle *style; /* NULL: the stock control style */
} ArgandBreadcrumbOptions;

typedef struct ArgandBreadcrumbState {
    size_t current;      /* the part the keys act on; a hidden part when the keys are on the ellipsis */
    size_t hidden_from;  /* the parts folded into the ellipsis at the node's width: from hidden_from */
    size_t hidden_to;    /* up to but not including hidden_to; the two are equal when every part shows */
    size_t highlighted;  /* the part lit in the open list; ARGAND_BREADCRUMB_NONE when it is closed */
    bool open;           /* the list of the folded parts is open */
} ArgandBreadcrumbState;

/* A breadcrumb: a path of parts along the node's top row, joined by a single
 * guillemet, and below it the program's content, the node's children, each
 * filling the rows below the path. The last part is drawn as the place the
 * person is in.
 *
 * Parts that do not fit fold into an ellipsis after the first part, the last
 * parts showing as far as they fit; the last part always shows, cut short when
 * it must. Pressing the ellipsis opens the list of the folded parts below it,
 * over the content, placed by argand_place (placement.h); a node with no rows
 * below the path has no room for it.
 *
 * With the node focused, Left and Right move between the parts shown and the
 * ellipsis, Home and End go to the first and the last part, Enter and Space
 * choose the part, or open the list on the ellipsis, as Down does there; keys
 * to the content stay the content's. In the list, Up, Down, Home and End move
 * the highlight, Enter and Space choose, Escape closes, and Tab closes it and
 * moves the focus on. A press on a part or a row chooses it, a press anywhere
 * else inside the node closes the list, and the pointer moving over a row
 * lights it.
 *
 * Choosing emits ARGAND_INTENT_BREADCRUMB with the part's index; the program
 * answers, usually with argand_breadcrumb_configure and a shorter path. The
 * parts and their texts are copied. Mount and configure refuse parts without
 * data with ARGAND_RESULT_INVALID_ARGUMENT, and change nothing. */
ArgandResult argand_breadcrumb_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandBreadcrumbOptions *options, ArgandNodeId *out);
/* Replace the parts and the look; the keys go to the last part and the list closes. */
ArgandResult argand_breadcrumb_configure(ArgandTree *tree, ArgandNodeId node, const ArgandBreadcrumbOptions *options);
ArgandResult argand_breadcrumb_get(const ArgandTree *tree, ArgandNodeId node, ArgandBreadcrumbState *out);
/* The part an ARGAND_INTENT_BREADCRUMB chose. */
ArgandResult argand_breadcrumb_chosen_decode(ArgandIntentView intent, size_t *out);

#ifdef __cplusplus
}
#endif

#endif
