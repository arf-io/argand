#ifndef ARGAND_MODEL_SHAPES_INTERNAL_H
#define ARGAND_MODEL_SHAPES_INTERNAL_H

#include "model_mirror_internal.h"
#include "model_view_internal.h"
#include "shader_internal.h"

/* A model from a painter, in the characters of ARGAND_GLYPHS_SHAPES: 4 x 8 points a cell. What was loaded is kept while the
 * mesh, its pose and what is drawn of it are the same, and so is each cell whose points are what they were. */
typedef struct ModelShapes ModelShapes;

/* Whether a painter can draw what the options ask for; if not it is argand_spatial_rasterize's to draw. */
bool argand_model_shapes_draws(const ArgandModelViewOptions *options);
ArgandResult argand_model_shapes_create(const ArgandAllocator *allocator, ModelShapes **out);
void argand_model_shapes_destroy(ModelShapes *shapes);
/* Give back what the painter holds, which is about to change or to close. */
void argand_model_shapes_forget(ModelShapes *shapes);
/* What a model of argand_model_painter reflects in the pictures that follow; NULL is nothing. */
void argand_model_painter_mirror(void *model, const ModelMirror *mirror);
ArgandResult argand_model_shapes_paint(ModelShapes *shapes, const ArgandModelViewOptions *options, const ArgandSpatialTransform *pose,
                                       const ArgandSpatialCamera *camera, const ArgandSpatialProjection *projection, ArgandPaintContext *context, ArgandCellSize size,
                                       ArgandGlyphStyle mode, const ModelMirror *mirror);

#endif
