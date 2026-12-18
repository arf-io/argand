#ifndef ARGAND_SHADER_H
#define ARGAND_SHADER_H

#include <argand/shade.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A picture that a fragment shader draws, in cells. The shader is GLSL as
 * Shadertoy has it: `void mainImage(out vec4 color, in vec2 at)`, with
 * iResolution, iTime, iTimeDelta, iFrame, iMouse, iDate and iChannel0 to 3,
 * which are noise. It may declare uniforms of its own, and argand_shader_set
 * gives them their values: the numbers of a program, of music, of anything.
 *
 * A cell has two colors, and its character is the shape that parts the
 * colors in it best, so it changes as they do. What has an outline that
 * should stand still while the colors on both sides of it move can say so:
 * the shader sets iSurface, which is 1.0, to another number between 0 and 1
 * on that surface. Where two surfaces meet in a cell the character follows
 * the line between them, whatever their colors; inside of one it is a half
 * block. Braille and glow have no shapes and do not look at it.
 *
 * This header draws none of it. A shader painter does: the GPU's, from
 * <argand/gpu.h>, the browser's, or one of your own. Where there is none,
 * or it cannot, the fallback is shown. What the painter drew is sampled into
 * characters and colors as every other field is (ArgandGlyphStyle), so the
 * glyph style of a tree applies. */

/* The values of one uniform, in order: the components of a vector after one
 * another, and the elements of an array. */
typedef struct ArgandShaderValue {
    ArgandByteView name;
    const float *values;
    size_t count;
} ArgandShaderValue;

/* One picture that is wanted. A point that the shader sees is the same
 * size at each scale: iResolution is columns / scale by rows / scale. */
typedef struct ArgandShaderFrame {
    uint32_t columns, rows;     /* Points across and down, each of them square. */
    uint32_t scale;             /* Points to one of the shader's own, each way: 1 or 2. */
    uint32_t frame;             /* Pictures before this one. */
    double time, delta;         /* Seconds on the shader's clock, and since the picture before. */
    const ArgandShaderValue *values;
    size_t value_count;
} ArgandShaderFrame;

/* A model, for a painter: the corners of triangles, the ends of lines or
 * points, as they come, without indices. Lines and points have no normal. */
typedef enum ArgandPaintedKind { ARGAND_PAINTED_TRIANGLES, ARGAND_PAINTED_LINES, ARGAND_PAINTED_POINTS } ArgandPaintedKind;
typedef struct ArgandPaintedVertex {
    float position[3], normal[3];
    ArgandRgba color;
} ArgandPaintedVertex;

/* One picture of a model. Both matrices are column after column. */
typedef struct ArgandPaintedView {
    uint32_t columns, rows;
    float view[16];               /* From the model to the camera, which looks along -z: a turn and a move, no stretching. */
    float project[16];            /* From there to clip space, with depths from -1 to 1. */
    float light[3];               /* Toward the light, as the camera sees it, 1 long; zero leaves the colors unlit. */
    float ambient;                /* 0 to 1: the light where none falls. */
    ArgandRgba tint, background;  /* Multiplies the colors, which are opaque; where the model is not. */
    uint32_t point;               /* Pixels across a point. */
} ArgandPaintedView;

typedef struct ArgandShaderPainter {
    void *context;
    /* Make a program of a source. UNSUPPORTED_CAPABILITY says that nothing
     * here can draw shaders, INVALID_ARGUMENT that this one is at fault,
     * with the reason, and the line it names, in why. */
    ArgandResult (*compile)(void *context, ArgandByteView source, void **program, char *why, size_t capacity);
    /* Draw into columns * rows pixels, the upper row first. A name in
     * frame->values that the shader does not use is no failure. The alpha of
     * a pixel is no clearness but the surface it is on: 255 for what has no
     * outline of its own (see iSurface above). */
    ArgandResult (*draw)(void *context, void *program, const ArgandShaderFrame *frame, ArgandRgba *pixels);
    void (*release)(void *context, void *program);
    /* Models, for the model view under ARGAND_GLYPHS_SHAPES. Optional, all three
     * or none: without them the SDK draws a model with the processor. The
     * vertices are copied; draw_model gives the upper row first, the side of
     * a triangle that is seen is the lit one, and what is nearer hides what
     * is not. */
    ArgandResult (*load_model)(void *context, ArgandPaintedKind kind, const ArgandPaintedVertex *vertices, size_t count, void **model);
    ArgandResult (*draw_model)(void *context, void *model, const ArgandPaintedView *view, ArgandRgba *pixels);
    void (*release_model)(void *context, void *model);
} ArgandShaderPainter;

/* The stock limits, which a zero in the options' max_ members selects. */
enum {
    ARGAND_SHADER_WHY_BYTES = 512,
    ARGAND_SHADER_SOURCE_LIMIT = 262144,  /* bytes */
    ARGAND_SHADER_VALUE_LIMIT = 64,       /* names with values */
    ARGAND_SHADER_COMPONENT_LIMIT = 1024  /* numbers to a name */
};

/* Zeroed: no painter, so the fallback, and without one nothing is drawn. */
typedef struct ArgandShaderOptions {
    ArgandShaderPainter painter;  /* Copied; its context outlives the shader. */
    ArgandByteView source;        /* Copied. */
    ArgandGlyphStyle glyphs;      /* How it is drawn where the tree does not say; AS_DRAWN is SHAPES. */
    double speed;                 /* Of its clock, over the paint clock; zero is 1. */
    bool paused;                  /* Show the moment `still`, as where motion is reduced. */
    ArgandTimeUs still;           /* Zero is 8 seconds: many begin dark. */
    ArgandCellShade fallback;     /* Shown where it cannot be drawn; absent, the cells stay as they are. */
    void *fallback_context;       /* Borrowed. */
    const ArgandAllocator *allocator;
    /* Limits, each zero for its stock value: the source's bytes, the names
     * with values, and the numbers to a name. A set past one is OUT_OF_RANGE. */
    uint32_t max_source_bytes, max_values, max_components;
} ArgandShaderOptions;

typedef struct ArgandShader ArgandShader;

/* Compiles at once. A source that is wrong is INVALID_ARGUMENT, with the
 * compiler's words in why (ARGAND_SHADER_WHY_BYTES; NULL to leave them). A
 * painter that can draw nothing here is no failure: the fallback is shown,
 * and argand_shader_drawn is false. */
ArgandResult argand_shader_create(const ArgandShaderOptions *options, char *why, ArgandShader **out);
void argand_shader_destroy(ArgandShader *shader);
/* Whether the painter draws it. False from the first picture that failed. */
bool argand_shader_drawn(const ArgandShader *shader);
/* Give a uniform its values, copied, for the pictures from now on.
 * Invalidate what shows the shader if it is paused. */
ArgandResult argand_shader_set(ArgandShader *shader, ArgandByteView name, const float *values, size_t count);

/* An ArgandCellShade whose context is the ArgandShader: for a shade view, a panel's
 * or a window's background, a layer. A picture is drawn once for each
 * moment, size and set of values, at the region's first cell. */
ArgandResult argand_shader_shade(void *shader, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

#ifdef __cplusplus
}
#endif
#endif
