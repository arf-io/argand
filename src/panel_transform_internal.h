#ifndef ARGAND_INTERNAL_PANEL_TRANSFORM_H
#define ARGAND_INTERNAL_PANEL_TRANSFORM_H

#include <argand/panel_transform.h>
#include <fenv.h>

#include "scaled_sum_internal.h"

typedef struct ArgandPanelAxis {
    ArgandScaledSum origin, divisor;
    ArgandScaledTerm approximate_divisor;
} ArgandPanelAxis;

typedef struct ArgandPanelBasis {
    ArgandPanelAxis x, y;
    double cosine, sine;
    bool drawable;
} ArgandPanelBasis;

bool argand_panel_begin_geometry(fenv_t *saved);
bool argand_panel_finish_geometry(const fenv_t *saved);
ArgandResult argand_panel_basis(const ArgandPanelPose *pose, ArgandPanelBasis *out);
/* The caller holds the standard geometry environment. */
ArgandResult argand_panel_inverse_point(const ArgandPanelBasis *basis, ArgandPoint destination, ArgandPoint *out);
ArgandResult argand_panel_source_cell(ArgandPanelPixel pixel, ArgandCellRect region, ArgandCellPoint *out, bool *inside);
ArgandResult argand_panel_project_owned(const ArgandSurfaceView *view, const ArgandPanelLayer *layers, size_t count,
                                        ArgandOwnerToken owner);

#endif
