#ifndef ARGAND_INTERNAL_PINS_H
#define ARGAND_INTERNAL_PINS_H

#include <argand/pins.h>
#include <argand/spatial.h>

/* Where a view sees a pin's point: the cells that the pin goes beside, in the view's own. */
typedef struct PinSpot {
    enum { PIN_SPOT_NONE, PIN_SPOT_SEEN, PIN_SPOT_OUTSIDE, PIN_SPOT_BEHIND } state;
    ArgandCellRect at;
    double depth;
    /* What a model view found out last time, and for what: asking which triangle is in front goes through all of them. */
    struct {
        bool known, hidden;
        uint64_t set;
        ArgandVec3 point;
        ArgandVec3 eye;
        bool parallel;
    } behind;
} PinSpot;

/* What a view that can be pinned to gives its node (ArgandNode.spots). It is asked while the tree is arranged, for the
 * size it is about to get, and answers for the time and motion of the picture that it is about to paint. A pin that
 * shows through may be told BEHIND all the same: the caller goes by the pin. */
typedef ArgandResult (*PinSpots)(const void *state, ArgandCellSize assigned, ArgandTimeUs now, ArgandMotionPolicy motion,
                                 const ArgandPin *const *pins, PinSpot *const *spots, size_t count);

#endif
