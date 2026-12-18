#ifndef ARGAND_SHADER_INTERNAL_H
#define ARGAND_SHADER_INTERNAL_H

#include <argand/shader.h>

#include "allocator.h"
#include "cell_fit_internal.h"

/* What a cell of the picture was drawn as, and in which picture. */
typedef struct Fitted { ArgandShadeCell cell; uint32_t picture; ArgandHeldShape held; } Fitted;
typedef struct ShaderValue { char *name; float *values; size_t count; } ShaderValue;

struct ArgandShader {
    ArgandAllocator allocator;
    ArgandShaderPainter painter;
    void *program;
    char *source;                       /* Kept, so that another painter can be given the same shader. */
    size_t source_count;
    ArgandGlyphStyle layout;
    double speed;
    bool paused;
    ArgandTimeUs still;
    ArgandCellShade fallback;
    void *fallback_context;
    ShaderValue *values;                /* value_count of value_capacity each, from the allocator. */
    ArgandShaderValue *views;
    size_t value_count, value_capacity;
    uint32_t max_values, max_components; /* As given; zero is the stock value. */
    /* The picture that was drawn last, what it was drawn for, and the one before it. A cell whose points are as they were
     * keeps the character it had: most of a picture stands still in most shaders, and the fit is what takes the time. */
    ArgandRgba *pixels, *before;
    Fitted *cells;
    size_t capacity, cell_capacity;
    uint32_t picture;                   /* counts pictures of one size and layout, from 1 */
    ArgandGlyphStyle fitted_as;
    uint32_t columns, rows, scale, frame;
    ArgandTimeUs moment;
    bool current;
};

/* Another painter for the same source and values, or none (NULL). The program of the painter before is released first.
 * A refusal leaves the shader without a program, so its fallback is shown. */
ArgandResult argand_shader_set_painter_(ArgandShader *shader, const ArgandShaderPainter *painter, char *why);

/* What the host of a scene gave it (argand_scene_set_shader_painter). */
struct ArgandScene;
ArgandShaderPainter argand_scene_painter_(const struct ArgandScene *scene);
/* A painter draws models with all three of its functions or with none. */
static inline bool argand_model_painter_valid(const ArgandShaderPainter *painter)
{
    return !painter->load_model == !painter->draw_model && !painter->load_model == !painter->release_model;
}

#endif
