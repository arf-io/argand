#ifndef ARGAND_PLACEMENT_H
#define ARGAND_PLACEMENT_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The side of an anchor that something small is put on: a menu below its
 * name, a menu in a menu to the right of its row, a tooltip above. */
typedef enum ArgandPlaceSide {
    ARGAND_PLACE_BELOW,   /* zero: under the anchor, as a dropdown opens */
    ARGAND_PLACE_ABOVE,
    ARGAND_PLACE_RIGHT,
    ARGAND_PLACE_LEFT
} ArgandPlaceSide;

/* Where it went. */
typedef struct ArgandPlaced {
    ArgandCellRect rect;     /* inside the area */
    ArgandPlaceSide side;    /* the side it was put on */
    bool moved;              /* moved along that side, or over the anchor, to stay inside the area */
    bool smaller;            /* given fewer columns or rows than asked for */
} ArgandPlaced;

/* The one placement rule of tooltips, popovers and menus. A box of `size` goes
 * beside `anchor` on the `wanted` side when it fits there whole; otherwise on
 * the opposite side, then on the other two, when it fits there whole. When it
 * fits whole on no side, it goes on whichever of the wanted and the opposite
 * side has more room (the wanted one when they have the same), is moved along
 * that side to stay inside `area`, and only then made smaller. Along its side
 * it is lined up with the anchor by `align`: its start edge with the anchor's
 * start edge, its middle with the anchor's middle, or its end edge with the
 * anchor's end edge. An anchor of no size is a point, such as the pointer.
 *
 * Nothing is kept; `out` is written only on success. A size or an area with
 * no columns or no rows, a side or alignment out of range, or a NULL `out` is
 * ARGAND_RESULT_INVALID_ARGUMENT. */
ArgandResult argand_place(ArgandCellRect anchor, ArgandCellSize size, ArgandCellRect area, ArgandPlaceSide wanted,
                          ArgandAlign align, ArgandPlaced *out);

#ifdef __cplusplus
}
#endif

#endif
