#ifndef ARGAND_PINS_H
#define ARGAND_PINS_H

#include <argand/component.h>
#include <argand/motion.h>
#include <argand/placement.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Texts, or any other small components, tied to points of a view in space.
 *
 * The pins node holds the view, a model view (<argand/model_view.h>) or a
 * graph scene (<argand/graph_spatial.h>), as an ordinary child that fills it,
 * and any number of pins over that. A pin holds what it ties: a label, a
 * button, a box of several. In every publication each pin goes where the
 * camera of that same publication sees its point, beside the point's cell, and
 * so follows a view that turns and a graph that moves. It is placed nowhere
 * where its point is outside the view, or behind what is in front of it unless
 * it shows through.
 *
 * Pins do not cover each other. They take their places from the highest rank to
 * the lowest, the nearer first where ranks are the same, then in the order they
 * were mounted. One whose place is taken steps aside to another side of its
 * point, and where every side is taken or has no room it drops out.
 *
 * What a pin holds gets the pointer and the keys as any component does; what
 * is between the pins is the view's. */

/* Zero fields are the stock behavior.
 *   gap    columns and, for more than one, rows kept free between two pins.
 *   crowd  pins may cover each other: none steps aside for another or drops
 *          out for want of a place, and the highest rank lies on top. */
typedef struct ArgandPinsOptions {
    uint32_t gap;
    bool crowd;
} ArgandPinsOptions;

/* Zero fields are the stock behavior.
 *   point    of a model view: where in the model, in the space of its vertices,
 *            so that it moves as the model is posed. Of a graph scene: where in
 *            its world, or, with a node, how far from the middle of that node.
 *   world    the point of a model view is one of its world instead: it stays
 *            where the model is posed another way.
 *   node     a node of the graph scene, which the pin follows. With a zero
 *            point it goes beside the node's card, not beside one cell.
 *   rank     who has the first choice of a place, and who keeps it.
 *   through  shown also where something is in front of the point.
 *   over     lies with its middle on the point (a marker) instead of beside it.
 *   side, align   as argand_place has them: the side wanted, and how it is
 *            lined up along that side. */
typedef struct ArgandPin {
    ArgandVec3 point;
    uint64_t node;
    bool world;
    int32_t rank;
    bool through, over;
    ArgandPlaceSide side;
    ArgandAlign align;
} ArgandPin;

/* What became of a pin in the last publication. */
typedef enum ArgandPinState {
    ARGAND_PIN_NOWHERE,     /* No publication yet, or no view, or no such node. */
    ARGAND_PIN_SHOWN,
    ARGAND_PIN_OUTSIDE,     /* Its point is outside the view, or nearer or farther than the camera sees. */
    ARGAND_PIN_BEHIND,      /* Something is in front of it. */
    ARGAND_PIN_CROWDED      /* No place that is free and has room for it. */
} ArgandPinState;
typedef struct ArgandPinReport {
    ArgandPinState state;
    ArgandCellRect at;      /* When shown: its cells in the pins node. */
    ArgandPlaceSide side;   /* When shown beside its point: the side it got. */
    double depth;           /* From the camera along its view, unless NOWHERE or OUTSIDE. */
} ArgandPinReport;

/* The size asked for is the view's; pins do not count. */
ArgandResult argand_pins_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandPinsOptions *options, ArgandNodeId *out);
ArgandResult argand_pins_set(ArgandTree *tree, ArgandNodeId pins, const ArgandPinsOptions *options);
/* Put a pin in a pins node; what it holds is mounted in the returned node. A
 * parent of another kind, a number that is not finite, or a side or alignment
 * out of range, is ARGAND_RESULT_INVALID_ARGUMENT. */
ArgandResult argand_pin_mount(ArgandTree *tree, ArgandNodeId pins, ArgandMountOptions mount, const ArgandPin *pin,
                              ArgandNodeId *out);
ArgandResult argand_pin_set(ArgandTree *tree, ArgandNodeId node, const ArgandPin *pin);
ArgandResult argand_pin_report(const ArgandTree *tree, ArgandNodeId node, ArgandPinReport *out);

#ifdef __cplusplus
}
#endif
#endif
