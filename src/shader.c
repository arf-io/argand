#include "glyphs_internal.h"
#include "shader_internal.h"
#include "cell_fit_internal.h"

#include <math.h>
#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(float);
ARGAND_DECLARE_ALIGNMENT(Fitted);
ARGAND_DECLARE_ALIGNMENT(ShaderValue);
ARGAND_DECLARE_ALIGNMENT(ArgandShaderValue);
ARGAND_DECLARE_ALIGNMENT(ArgandShader);
ARGAND_DECLARE_ALIGNMENT(ArgandByteView);
ARGAND_DECLARE_ALIGNMENT(ArgandCellStyle);

static void *take(const ArgandShader *s, size_t bytes, size_t alignment) { return argand_allocate(&s->allocator, bytes, alignment); }

static void forget_program(ArgandShader *s)
{
    if (s->program && s->painter.release) s->painter.release(s->painter.context, s->program);
    s->program = NULL;
}

static void release_picture(ArgandShader *s)
{
    argand_release(&s->allocator, s->pixels, s->capacity * sizeof *s->pixels, ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&s->allocator, s->before, s->capacity * sizeof *s->before, ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&s->allocator, s->cells, s->cell_capacity * sizeof *s->cells, ARGAND_ALIGNMENT(Fitted));
    s->pixels = s->before = NULL;
    s->cells = NULL;
    s->capacity = s->cell_capacity = 0;
}

ArgandResult argand_shader_set_painter_(ArgandShader *s, const ArgandShaderPainter *painter, char *why)
{
    static const char unsaid[] = "The shader was refused.";
    if (why) *why = 0;
    forget_program(s);
    s->painter = painter ? *painter : (ArgandShaderPainter){0};
    s->current = false;
    if (!s->painter.compile) return ARGAND_RESULT_OK;
    char words[ARGAND_SHADER_WHY_BYTES] = {0};
    ArgandResult result = s->painter.compile(s->painter.context, (ArgandByteView){s->source, s->source_count}, &s->program, words, sizeof words);
    if (result == ARGAND_RESULT_OK && !s->program) result = ARGAND_RESULT_CALLBACK_FAILED;
    if (result == ARGAND_RESULT_OK) return result;
    s->program = NULL;
    if (result == ARGAND_RESULT_UNSUPPORTED_CAPABILITY) return ARGAND_RESULT_OK;
    words[sizeof words - 1] = 0;
    if (why) memcpy(why, *words ? words : unsaid, *words ? strlen(words) + 1 : sizeof unsaid);
    return result;
}

ArgandResult argand_shader_create(const ArgandShaderOptions *options, char *why, ArgandShader **out)
{
    ArgandAllocator allocator;
    if (why) *why = 0;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    if (!options || !argand_allocator_get(options->allocator, &allocator) || !isfinite(options->speed) || options->speed < 0 || options->speed > 1000 ||
        options->glyphs < ARGAND_GLYPHS_AS_DRAWN || options->glyphs > ARGAND_GLYPHS_SHAPES_SEXTANTS || !options->source.data || !options->source.count ||
        memchr(options->source.data, 0, options->source.count) ||
        (!options->painter.compile != !options->painter.draw)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->source.count > (options->max_source_bytes ? options->max_source_bytes : ARGAND_SHADER_SOURCE_LIMIT))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandShader *s = argand_allocate(&allocator, sizeof *s, ARGAND_ALIGNMENT(ArgandShader));
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(s, 0, sizeof *s);
    s->allocator = allocator;
    s->layout = argand_glyph_style_or(options->glyphs, ARGAND_GLYPHS_SHAPES);
    s->speed = options->speed > 0 ? options->speed : 1;
    s->paused = options->paused;
    s->still = options->still ? options->still : 8000000;
    s->fallback = options->fallback;
    s->fallback_context = options->fallback_context;
    s->max_values = options->max_values;
    s->max_components = options->max_components;
    s->source = take(s, options->source.count, 1);
    if (!s->source) {
        argand_shader_destroy(s);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memcpy(s->source, options->source.data, options->source.count);
    s->source_count = options->source.count;
    const ArgandResult result = argand_shader_set_painter_(s, &options->painter, why);
    if (result != ARGAND_RESULT_OK) {
        argand_shader_destroy(s);
        return result;
    }
    *out = s;
    return ARGAND_RESULT_OK;
}

void argand_shader_destroy(ArgandShader *s)
{
    if (!s) return;
    forget_program(s);
    for (size_t i = 0; i < s->value_count; ++i) {
        argand_release(&s->allocator, s->values[i].name, s->views[i].name.count, 1);
        argand_release(&s->allocator, s->values[i].values, s->values[i].count * sizeof(float), ARGAND_ALIGNMENT(float));
    }
    if (s->values) argand_release(&s->allocator, s->values, s->value_capacity * sizeof *s->values, ARGAND_ALIGNMENT(ShaderValue));
    if (s->views) argand_release(&s->allocator, s->views, s->value_capacity * sizeof *s->views, ARGAND_ALIGNMENT(ArgandShaderValue));
    release_picture(s);
    argand_release(&s->allocator, s->source, s->source_count, 1);
    argand_release(&s->allocator, s, sizeof *s, ARGAND_ALIGNMENT(ArgandShader));
}

bool argand_shader_drawn(const ArgandShader *s) { return s && s->program; }

/* A name as GLSL has it: `level`, or a member of a struct, `music.bass`. */
static bool is_name(ArgandByteView name)
{
    if (!name.data || !name.count || name.count > 64) return false;
    for (size_t i = 0; i < name.count; ++i) {
        const char c = name.data[i];
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        const bool starts = !i || name.data[i - 1] == '.';
        if (!letter && (starts || !((c >= '0' && c <= '9') || c == '.'))) return false;
    }
    return name.data[name.count - 1] != '.';
}

/* Room for one more name: the two arrays grow together, to the limit. */
static ArgandResult value_room(ArgandShader *s)
{
    const size_t most = s->max_values ? s->max_values : ARGAND_SHADER_VALUE_LIMIT;
    if (s->value_count >= most) return ARGAND_RESULT_OUT_OF_RANGE;
    if (s->value_count < s->value_capacity) return ARGAND_RESULT_OK;
    size_t next = s->value_capacity ? s->value_capacity * 2 : 8;
    if (next > most) next = most;
    ShaderValue *values = take(s, next * sizeof *values, ARGAND_ALIGNMENT(ShaderValue));
    ArgandShaderValue *views = take(s, next * sizeof *views, ARGAND_ALIGNMENT(ArgandShaderValue));
    if (!values || !views) {
        if (values) argand_release(&s->allocator, values, next * sizeof *values, ARGAND_ALIGNMENT(ShaderValue));
        if (views) argand_release(&s->allocator, views, next * sizeof *views, ARGAND_ALIGNMENT(ArgandShaderValue));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (s->value_count) {
        memcpy(values, s->values, s->value_count * sizeof *values);
        memcpy(views, s->views, s->value_count * sizeof *views);
    }
    if (s->values) argand_release(&s->allocator, s->values, s->value_capacity * sizeof *s->values, ARGAND_ALIGNMENT(ShaderValue));
    if (s->views) argand_release(&s->allocator, s->views, s->value_capacity * sizeof *s->views, ARGAND_ALIGNMENT(ArgandShaderValue));
    s->values = values;
    s->views = views;
    s->value_capacity = next;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_shader_set(ArgandShader *s, ArgandByteView name, const float *values, size_t count)
{
    if (!s || !is_name(name) || !values || !count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > (s->max_components ? s->max_components : ARGAND_SHADER_COMPONENT_LIMIT) || count > SIZE_MAX / sizeof(float))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) if (!isfinite(values[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t at = 0;
    while (at < s->value_count && (s->views[at].name.count != name.count || memcmp(s->values[at].name, name.data, name.count))) ++at;
    if (at == s->value_count) {
        const ArgandResult room = value_room(s);
        if (room != ARGAND_RESULT_OK) return room;
    }
    const bool known = at < s->value_count;
    if (known && s->values[at].count == count) {
        if (!memcmp(s->values[at].values, values, count * sizeof *values)) return ARGAND_RESULT_OK;
        memcpy(s->values[at].values, values, count * sizeof *values);
    } else {
        float *room = take(s, count * sizeof *room, ARGAND_ALIGNMENT(float));
        char *word = known ? s->values[at].name : take(s, name.count, 1);
        if (!room || !word) {
            argand_release(&s->allocator, room, count * sizeof *room, ARGAND_ALIGNMENT(float));
            if (!known) argand_release(&s->allocator, word, name.count, 1);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(room, values, count * sizeof *room);
        if (known) argand_release(&s->allocator, s->values[at].values, s->values[at].count * sizeof(float), ARGAND_ALIGNMENT(float));
        else memcpy(word, name.data, name.count);
        s->values[at] = (ShaderValue){word, room, count};
        s->views[at] = (ArgandShaderValue){{word, name.count}, room, count};
        if (!known) ++s->value_count;
    }
    s->current = false;
    return ARGAND_RESULT_OK;
}

/* ---- the picture ------------------------------------------------------ */

static ArgandResult draw(ArgandShader *s, ArgandCellSize size, ArgandTimeUs moment, uint32_t scale, ArgandGlyphStyle layout)
{
    const uint64_t columns = (uint64_t)size.columns * 2 * scale, rows = (uint64_t)size.rows * 4 * scale;
    if (!columns || !rows || columns > 16384 || rows > 16384) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t count = (size_t)(columns * rows), cells = (size_t)size.columns * size.rows;
    if (count > s->capacity || cells > s->cell_capacity) {
        release_picture(s);
        s->pixels = take(s, count * sizeof *s->pixels, ARGAND_ALIGNMENT(ArgandRgba));
        s->before = take(s, count * sizeof *s->before, ARGAND_ALIGNMENT(ArgandRgba));
        s->cells = take(s, cells * sizeof *s->cells, ARGAND_ALIGNMENT(Fitted));
        s->capacity = count;
        s->cell_capacity = cells;
        s->picture = 0;
        if (!s->pixels || !s->before || !s->cells) {
            release_picture(s);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
    }
    if (s->columns != columns || s->rows != rows || s->fitted_as != layout || s->picture == UINT32_MAX) s->picture = 0;
    if (!s->picture) memset(s->cells, 0, cells * sizeof *s->cells);
    ArgandRgba *const last = s->pixels;
    s->pixels = s->before;
    s->before = last;
    const double time = (double)moment / 1e6 * s->speed, before = (double)s->moment / 1e6 * s->speed;
    const ArgandShaderFrame frame = {.columns = (uint32_t)columns, .rows = (uint32_t)rows, .scale = scale, .frame = s->frame, .time = time,
                                     .delta = s->frame && time > before ? time - before : 1.0 / 60, .values = s->views, .value_count = s->value_count};
    const ArgandResult result = s->painter.draw(s->painter.context, s->program, &frame, s->pixels);
    if (result != ARGAND_RESULT_OK) {
        /* It will not come back of itself: the fallback from here on. */
        forget_program(s);
        return ARGAND_RESULT_CALLBACK_FAILED;
    }
    s->columns = frame.columns;
    s->rows = frame.rows;
    s->scale = scale;
    s->fitted_as = layout;
    ++s->picture;
    s->moment = moment;
    s->current = true;
    ++s->frame;
    return ARGAND_RESULT_OK;
}

static const ArgandRgba *pixel(const ArgandShader *s, int64_t x, int64_t y)
{
    x = x < 0 ? 0 : x >= s->columns ? s->columns - 1 : x;
    y = y < 0 ? 0 : y >= s->rows ? s->rows - 1 : y;
    return s->pixels + y * s->columns + x;
}

/* The picture at a point: the pixel, where the point is its middle, and the mean of four at their corner. */
static ArgandResult look(void *context, const ArgandSubcellQuery *query, ArgandRgba *color, double *level)
{
    const ArgandShader *s = context;
    const double x = query->position.x * 2 * s->scale - .5, y = query->position.y * 4 * s->scale - .5;
    const int64_t left = (int64_t)floor(x), top = (int64_t)floor(y);
    const unsigned across = (unsigned)((x - (double)left) * 16 + .5), down = (unsigned)((y - (double)top) * 16 + .5);
    if (!across && !down) {
        *color = *pixel(s, left, top);
    } else {
        const ArgandRgba *a = pixel(s, left, top), *b = pixel(s, left + 1, top), *c = pixel(s, left, top + 1), *d = pixel(s, left + 1, top + 1);
        const unsigned wa = (16 - across) * (16 - down), wb = across * (16 - down), wc = (16 - across) * down, wd = across * down;
#define MEAN(channel) (uint8_t)((a->channel * wa + b->channel * wb + c->channel * wc + d->channel * wd + 128) / 256)
        *color = (ArgandRgba){MEAN(red), MEAN(green), MEAN(blue), 255};
#undef MEAN
    }
    color->alpha = 255;
    *level = (.2126 * color->red + .7152 * color->green + .0722 * color->blue) / 255;
    return ARGAND_RESULT_OK;
}

/* Whether the points of a cell are what they were in the picture before. */
static bool unchanged(const ArgandShader *s, ArgandCellPoint at)
{
    const size_t across = 2 * s->scale, down = 4 * s->scale;
    for (size_t y = 0; y < down; ++y) {
        const size_t from = ((size_t)at.y * down + y) * s->columns + (size_t)at.x * across;
        if (memcmp(s->pixels + from, s->before + from, across * sizeof *s->pixels)) return false;
    }
    return true;
}

/* The thirty-two points of a cell, opaque, and their marks. False: there is no mark in it. */
static bool points_of(const ArgandShader *s, ArgandCellPoint at, ArgandRgba points[32], uint8_t marks[32])
{
    const size_t across = 2 * s->scale, down = 4 * s->scale, each = 2 / s->scale;
    bool any = false;
    for (size_t y = 0; y < 8; ++y)
        for (size_t x = 0; x < 4; ++x) {
            const ArgandRgba c = s->pixels[((size_t)at.y * down + y / each) * s->columns + (size_t)at.x * across + x / each];
            any |= c.alpha < 255;
            marks[y * 4 + x] = c.alpha;
            points[y * 4 + x] = (ArgandRgba){c.red, c.green, c.blue, 255};
        }
    return any;
}

/* The glow of the whole picture at once: its dots are sharpened against those around them, and its ground is blurred across
 * the cells. */
static ArgandResult glow_all(ArgandShader *s, ArgandCellSize size)
{
    const size_t cells = (size_t)size.columns * size.rows;
    ArgandByteView *glyphs = take(s, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
    ArgandCellStyle *styles = take(s, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
    ArgandResult result = glyphs && styles ? argand_cells_glow(&s->allocator, s->pixels, size.columns, size.rows, glyphs, styles) : ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < cells; ++i)
        s->cells[i] = (Fitted){.cell = {.glyph = glyphs[i], .columns = 1, .style = styles[i]}, .picture = s->picture};
    if (glyphs) argand_release(&s->allocator, glyphs, cells * sizeof *glyphs, ARGAND_ALIGNMENT(ArgandByteView));
    if (styles) argand_release(&s->allocator, styles, cells * sizeof *styles, ARGAND_ALIGNMENT(ArgandCellStyle));
    return result;
}

static ArgandResult fit(ArgandShader *s, const ArgandShadeSample *sample, ArgandGlyphStyle layout, ArgandShadeCell *out, bool *keep)
{
    if (layout == ARGAND_GLYPHS_GLOW) {
        Fitted *cell = s->cells + (size_t)sample->position.y * sample->size.columns + (size_t)sample->position.x;
        if (cell->picture != s->picture) {
            const ArgandResult result = glow_all(s, sample->size);
            if (result != ARGAND_RESULT_OK) return result;
        }
        *out = cell->cell;
        return ARGAND_RESULT_OK;
    }
    Fitted *cell = s->cells + (size_t)sample->position.y * sample->size.columns + (size_t)sample->position.x;
    if (cell->picture != s->picture && !(cell->picture && cell->picture == s->picture - 1 && unchanged(s, sample->position))) {
        ArgandResult result;
        ArgandRgba marked[32];
        uint8_t marks[32];
        /* What it was is of use only in the picture right before. */
        if (cell->picture != s->picture - 1) cell->held = (ArgandHeldShape){0};
        if (argand_glyphs_fitted(layout) && points_of(s, sample->position, marked, marks)) {
            cell->cell = (ArgandShadeCell){.columns = 1};
            cell->held = (ArgandHeldShape){0};
            result = argand_cell_shapes_marked(marked, marks, layout, &cell->cell.glyph, &cell->cell.style);
        } else if (layout == ARGAND_GLYPHS_SHAPES || layout == ARGAND_GLYPHS_SHADES || layout == ARGAND_GLYPHS_SHAPES_SEXTANTS) {  /* The picture has the thirty-two points of the cell. */
            cell->cell = (ArgandShadeCell){.columns = 1};
            result = argand_cell_shapes_held(marked, layout == ARGAND_GLYPHS_SHADES ? ARGAND_SHAPE_SET_SHADES : layout == ARGAND_GLYPHS_SHAPES_SEXTANTS ? ARGAND_SHAPE_SET_SEXTANTS : ARGAND_SHAPE_SET_SHAPES,
                                             &cell->held, &cell->cell.glyph, &cell->cell.style);
        } else {
            /* Braille is asked for as a style, for dots of the brighter points over the ground they leave. */
            const bool dots = layout == ARGAND_GLYPHS_BRAILLE;
            ArgandSubcellPaint paint = {.layout = dots ? ARGAND_GLYPHS_FINEST : layout, .sample = look, .sample_context = s};
            ArgandShadeSample asked = *sample;
            asked.glyphs = dots ? ARGAND_GLYPHS_BRAILLE : ARGAND_GLYPHS_AS_DRAWN;
            result = argand_shade_subcells(&paint, &asked, &cell->cell, keep);
        }
        if (result != ARGAND_RESULT_OK) { cell->picture = 0; return result; }
    }
    cell->picture = s->picture;
    *out = cell->cell;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_shader_shade(void *shader, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    ArgandShader *s = shader;
    if (!s || !sample || !out || !keep || sample->position.x < 0 || sample->position.y < 0 ||
        (uint32_t)sample->position.x >= sample->size.columns || (uint32_t)sample->position.y >= sample->size.rows) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (s->program) {
        const ArgandGlyphStyle layout = argand_glyph_style_or(sample->glyphs, s->layout);
        const uint32_t scale = argand_glyphs_fine(layout) ? 2 : 1;
        const ArgandTimeUs moment = s->paused || sample->motion == ARGAND_MOTION_REDUCED ? s->still : sample->now;
        ArgandResult result = ARGAND_RESULT_OK;
        if (!s->current || moment != s->moment || layout != s->fitted_as || s->columns != sample->size.columns * 2 * scale || s->rows != sample->size.rows * 4 * scale)
            result = draw(s, sample->size, moment, scale, layout);
        if (result == ARGAND_RESULT_ALLOCATION_FAILED || result == ARGAND_RESULT_OUT_OF_RANGE) return result;
        if (result == ARGAND_RESULT_OK) return fit(s, sample, layout, out, keep);
    }
    if (s->fallback) return s->fallback(s->fallback_context, sample, out, keep);
    *keep = false;
    return ARGAND_RESULT_OK;
}
