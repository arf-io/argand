#ifndef ARGAND_INTERNAL_PART_MOVE_H
#define ARGAND_INTERNAL_PART_MOVE_H

#include <argand/surface.h>
#include <argand/window_transition.h>

/* How something comes or goes: one of the stock window transitions with its settings, and how long it takes. */
typedef struct ArgandMoveLook {
    double overshoot, bend, scatter, anchor_x, anchor_y;
    ArgandTimeUs length;
    uint32_t transition;           /* Its index, for argand_window_transition_info. */
    uint32_t seed, set, folds;     /* set: which of the numbers above are given (ArgandWindowTransitionSet). */
    uint8_t geometry, shape;
} ArgandMoveLook;

/* Lay the cells of picture's region over what the view shows, as the transition has them at a visibility in [0, 1].
 * The region's place at rest is the view's bounds, which are of its size; the view's clip bounds what is drawn. A cell of
 * the picture with no glyph and no background is a hole: what is beneath shows. picture and the view's frame are two
 * frames. */
ArgandResult argand_move_draw(const ArgandAllocator *allocator, const ArgandMoveLook *look, double visibility,
                              const ArgandFrame *picture, ArgandCellRect region, const ArgandSurfaceView *view,
                              ArgandOwnerToken owner);

#endif
