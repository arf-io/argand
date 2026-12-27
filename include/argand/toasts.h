#ifndef ARGAND_TOASTS_H
#define ARGAND_TOASTS_H

#include <argand/notification.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The corner the cards stack in. Zero is the bottom end. */
typedef enum ArgandToastsCorner {
    ARGAND_TOASTS_BOTTOM_END, ARGAND_TOASTS_BOTTOM_START, ARGAND_TOASTS_BOTTOM_CENTER,
    ARGAND_TOASTS_TOP_END, ARGAND_TOASTS_TOP_START, ARGAND_TOASTS_TOP_CENTER
} ArgandToastsCorner;

/* The stock number of cards shown at once, which a zero `shown` selects. */
enum { ARGAND_TOASTS_SHOWN = 3 };

typedef struct ArgandToastsOptions {
    ArgandToastsCorner corner;
    uint32_t shown;   /* the most cards shown at once; zero: ARGAND_TOASTS_SHOWN */
    uint32_t gap;     /* rows between two cards */
    uint32_t margin;  /* cells between the cards and the node's edges */
} ArgandToastsOptions;

typedef struct ArgandToastsState {
    size_t shown;    /* cards in the stack */
    size_t waiting;  /* cards that wait for room, the oldest first */
} ArgandToastsState;

/* Toasts: cards that come and go over the program's content. The node's
 * children are its content, each filling the node, and its notification
 * children (<argand/notification.h>) are the cards, stacked in a corner over
 * the content, the newest nearest the corner and `gap` rows apart. Each card
 * is as wide as it asks, cut to the node's width less the margins.
 *
 * At most `shown` cards are in the stack; older cards wait, and come back in
 * as newer ones expire or are dismissed. A card that does not fit in the
 * node's rows is not drawn. Cards are notifications in every other way: they
 * expire on their own, a person's action or dismissal emits
 * ARGAND_INTENT_NOTIFICATION, and expiry and argand_notification_dismiss are
 * silent.
 *
 * NULL options are zero options. A corner that is not one of the six is
 * ARGAND_RESULT_INVALID_ARGUMENT. */
ArgandResult argand_toasts_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandToastsOptions *options, ArgandNodeId *out);
/* Replace the corner, the number shown, the gap and the margin. */
ArgandResult argand_toasts_configure(ArgandTree *tree, ArgandNodeId node, const ArgandToastsOptions *options);
/* Post a card: a notification mounted as the node's newest child, focusable
 * and hit-testable. A nonzero `lasts` sets the card to expire that long after
 * the tree's latest time; zero keeps the card's own expires_at. The cards
 * that have expired or been dismissed are removed after the new one is
 * mounted, so their ids go stale; a card that is refused leaves the cards as
 * they were. */
ArgandResult argand_toasts_post(ArgandTree *tree, ArgandNodeId node, const ArgandNotificationOptions *card,
                                ArgandTimeUs lasts, ArgandNodeId *out);
ArgandResult argand_toasts_get(const ArgandTree *tree, ArgandNodeId node, ArgandToastsState *out);

#ifdef __cplusplus
}
#endif

#endif
