#ifndef ARGAND_TOOLTIP_H
#define ARGAND_TOOLTIP_H

#include <argand/controls.h>
#include <argand/placement.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandTooltipOptions {
    ArgandTimeUs delay_us;           /* how long the pointer rests on an anchor before its tip shows; 0: 500 ms */
    uint32_t width;                  /* the most columns of text in a tip before it wraps; 0: 40 */
    bool below;                      /* tips below their anchors when they fit there; otherwise above */
    const ArgandControlStyle *style; /* NULL: the stock control style. focused: the tip */
} ArgandTooltipOptions;

typedef struct ArgandTooltipState {
    ArgandNodeId showing;  /* the anchor whose tip shows, or a zero id */
    ArgandNodeId waiting;  /* the anchor whose tip shows when the delay is over, or a zero id */
    size_t tips;           /* the anchors given a tip */
} ArgandTooltipState;

/* Tooltips: a host over a part of a screen, whose children fill it, one
 * over another, and are that part. A node in it given a tip is an anchor.
 *
 * When the pointer rests on an anchor, or on a node inside one, with
 * nothing pressed, for delay_us, its tip shows beside it: above it (below it
 * when `below`) when it fits there whole, and otherwise as argand_place puts
 * it, inside the host's box, its start lined up with the anchor's. Moving on
 * to another anchor while a tip shows shows that one's at once. A key that
 * leaves the focus on an anchor shows its tip after the same delay. The tip
 * goes when the pointer moves off the anchors, at a press, at Escape and at
 * a key that moves the focus off it.
 *
 * A tip never takes the pointer or the focus: presses and keys go where they
 * would go without it, Escape included, and a tooltip emits nothing. Two
 * things are not seen: a focus the program moves itself shows no tip until
 * the next key, and when the pointer leaves the terminal no event says so,
 * so a tip stays until the next move, press or key.
 *
 * Mount and configure refuse an invalid style with
 * ARGAND_RESULT_INVALID_ARGUMENT and change nothing. */
ArgandResult argand_tooltips_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   const ArgandTooltipOptions *options, ArgandNodeId *out);
/* Replace the options; the tips are kept. */
ArgandResult argand_tooltips_configure(ArgandTree *tree, ArgandNodeId host, const ArgandTooltipOptions *options);
/* Give `anchor` a tip, or with empty text take its tip away. The text is copied; it wraps at the host's width, at
 * spaces where it can. An anchor that is removed loses its tip. */
ArgandResult argand_tooltip_set(ArgandTree *tree, ArgandNodeId host, ArgandNodeId anchor, ArgandByteView text);
ArgandResult argand_tooltips_get(const ArgandTree *tree, ArgandNodeId host, ArgandTooltipState *out);

#ifdef __cplusplus
}
#endif

#endif
