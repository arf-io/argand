#ifndef GRAPH3D_ART_H
#define GRAPH3D_ART_H

#include <argand/backdrop.h>
#include <argand/graph_spatial.h>
#include <argand/prompt.h>

/* The numeric kernels, as ArgandMath members. */
double graph3d_table_sin(void *user, double degrees);
double graph3d_table_cos(void *user, double degrees);
double graph3d_newton_sqrt(void *user, double value);
/* OKLCH in millionths and thousandths of a degree. */
ArgandRgba graph3d_oklch(int32_t l, int32_t c, int32_t h);
ArgandRgba graph3d_kind_hue(const char *kind);
/* Focal length in samples of a view rows tall with a vertical field in degrees. */
double graph3d_focal(double rows, double fov);
/* The card formula; user points at a bool: compact source cards. */
ArgandResult graph3d_fade_card(void *user, const ArgandGraphSceneCardState *state, ArgandGraphSceneCard *card);
/* The environment's stars under the graph, around the recipe's camera. */
ArgandResult graph3d_draw_sky(void *user, ArgandLayerRaster *raster, const ArgandLayerCamera *view, ArgandTimeUs now);
ArgandResult graph3d_header_fill(void *user, ArgandPaintContext *paint, ArgandCellSize size);
ArgandResult graph3d_breathe(void *user, ArgandCaretState *caret);

#endif
