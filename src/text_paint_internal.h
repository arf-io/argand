#ifndef ARGAND_INTERNAL_TEXT_PAINT_H
#define ARGAND_INTERNAL_TEXT_PAINT_H

#include <argand/text_effect.h>

typedef ArgandResult (*ArgandTextStyleResolve)(void *context, ArgandClusterView cluster, ArgandTextPaintStyle *style);
ArgandResult argand_text_paint_resolved(const ArgandSurfaceView *view, ArgandCellPoint position,
                                        const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                        ArgandTextStyleResolve resolve, void *context, bool mounted, ArgandOwnerToken owner);

/* Paint directly into a frame candidate whose caller handles publication. */
ArgandResult argand_text_paint_candidate(const ArgandSurfaceView *view, ArgandCellPoint position,
                                         const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                         ArgandOwnerToken owner);

ArgandResult argand_text_effect_paint_owner(const ArgandSurfaceView *view, ArgandCellPoint position,
                                            const ArgandTextLayout *layout, const ArgandTextPaintOptions *options,
                                            const ArgandTextEffect *effect, ArgandOwnerToken owner);

#endif
