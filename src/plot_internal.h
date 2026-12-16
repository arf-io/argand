#ifndef ARGAND_INTERNAL_PLOT_H
#define ARGAND_INTERNAL_PLOT_H

#include <argand/plot.h>

bool argand_plot_domain_valid(ArgandPlotDomain domain);
bool argand_plot_aspect_valid(double aspect);
/* Fit continuous extents with an authored ratio of physical width to height. */
ArgandPoint argand_plot_fit(ArgandPoint extents, double aspect, double width, double height);
ArgandPoint argand_plot_project_inside(const ArgandPlotViewport *viewport, ArgandPoint value);

/* Reveal progress in [0,1]; reduced motion and a zero duration are 1. */
double argand_plot_reveal_at(ArgandPlotReveal reveal, ArgandTimeUs now, ArgandMotionPolicy motion);
/* Wake on the reveal's frames until it ends, and on a cadence when nonzero. */
void argand_plot_reveal_schedule(ArgandPlotReveal reveal, ArgandTimeUs cadence, ArgandUpdateInfo info, ArgandUpdateReply *reply);
bool argand_plot_reveal_valid(ArgandPlotReveal reveal);
/* The shorter of two nonzero cadences, for an ink and a sample paint. */
ArgandTimeUs argand_plot_cadence(ArgandTimeUs ink, ArgandPlotPaint paint);

/* How a chart turns one tile of samples into a cell. */
typedef struct ArgandChartCellRule {
    ArgandSampleOptions sample;
    ArgandCellRule cell;
    ArgandPlotGround ground;
    ArgandRgba background;      /* The ground under ARGAND_PLOT_GROUND_FILL. */
    ArgandPlotPaint paint;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    bool ascii;
} ArgandChartCellRule;
bool argand_plot_ground_valid(const ArgandPlotGround *ground);
/* Reduce a tile whose covered pixels carry their ink and write it at a
 * paint-local cell; a tile without coverage is skipped. The samples are
 * rewritten with the ground. */
ArgandResult argand_chart_cell(ArgandPaintContext *paint, ArgandCellPoint cell, ArgandCellSamples *samples,
                               const ArgandChartCellRule *rule);

#endif
