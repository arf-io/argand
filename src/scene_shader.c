#include "scene_fields.h"
#include "component_internal.h"
#include "shader_internal.h"

#include <stdio.h>
#include <string.h>

/* The shader of one element. It lives as long as the element, in the element's memory: giving a uniform another value
 * compiles nothing, and what did not change in the picture keeps its characters. */
typedef struct SceneShader {
    ArgandScene *scene;
    struct SceneShader *next, **link;   /* In scene->shaders. */
    ArgandShader *shader;
    bool waiting;                       /* For the painter the scene was given since; taken up when it is next painted. */
    ArgandCellShade shade;              /* Shown where it cannot be drawn; with neither, the cells stay as they are. */
    void *context;
    ArgandSubcellPaint subcells;
} SceneShader;

static const ArgandSceneField number_field[] = {
    FLD("value", ARGAND_SCENE_JSON, 0, 0, 0, NULL, NULL, "A number, or a list of them: the components of a vector, the elements of an array."),
};
const ArgandSceneField scene_shader_fields[9] = {
    FLD("source", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL,
        "GLSL as Shadertoy has it: void mainImage(out vec4 color, in vec2 at), with iResolution, iTime, iTimeDelta, iFrame, iMouse, iDate and iChannel0 to 3."),
    {.name = "values", .type = ARGAND_SCENE_MAP, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL,
     .help = "Numbers for the uniforms it declares, by name: one, or a list of up to maxComponents. Each may be an expression over the scene's values.",
     .fields = number_field, .field_count = 1, .min_items = 0, .max_items = 4294967295u, .property = 0},
    FLD("glyphs", ARGAND_SCENE_CHOICE, 0, 0, 0, "as-drawn cell half-block quadrant sextant octant wedge braille finest shapes", NULL,
        "What it is drawn with where the scene's glyph style does not say; as-drawn is shapes."),
    FLD("speed", ARGAND_SCENE_NUMBER, B, 0, 1000, NULL, NULL, "Of its clock; absent or zero: 1."),
    FLD("paused", ARGAND_SCENE_BOOLEAN, 0, 0, 0, NULL, NULL, "Show the one moment stillUs. Where motion is reduced it always does."),
    FLD("stillUs", ARGAND_SCENE_INTEGER, B, 0, 86400000000.0, NULL, NULL, "The moment, in microseconds of its clock; absent or zero: 8 seconds."),
    FLD("maxSourceBytes", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most bytes of source; zero or absent: 262144."),
    FLD("maxValues", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most names in values; zero or absent: 64."),
    FLD("maxComponents", ARGAND_SCENE_INTEGER, B, 0, 4294967295.0, NULL, NULL, "The most numbers to a name; zero or absent: 1024."),
};

static void release(void *memory)
{
    SceneShader *m = memory;
    argand_shader_destroy(m->shader);
    if (!m->link) return;
    *m->link = m->next;
    if (m->next) m->next->link = m->link;
}

static ArgandResult shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    SceneShader *m = context;
    if (m->waiting) {
        /* Refused, it has no program, and what is shown instead follows. */
        m->waiting = false;
        (void)argand_shader_set_painter_(m->shader, &m->scene->painter, NULL);
    }
    if (argand_shader_drawn(m->shader)) {
        const ArgandShadeCell beneath = *out;
        const bool kept = *keep;
        const ArgandResult result = argand_shader_shade(m->shader, sample, out, keep);
        if (result != ARGAND_RESULT_OK || argand_shader_drawn(m->shader)) return result;
        *out = beneath;
        *keep = kept;
    }
    if (m->shade) return m->shade(m->context, sample, out, keep);
    if (m->subcells.sample) return argand_shade_subcells(&m->subcells, sample, out, keep);
    *keep = false;
    return ARGAND_RESULT_OK;
}

/* Whether a shader is the one a document asks for but for its values: the same source, look and clock, and no uniform with
 * a value that the document no longer gives (a shader's own starting value cannot be put back). */
static bool same_shader(const ArgandShader *a, const ArgandShader *b)
{
    if (a->source_count != b->source_count || memcmp(a->source, b->source, a->source_count) || a->layout != b->layout ||
        a->speed < b->speed || a->speed > b->speed || a->paused != b->paused || a->still != b->still ||
        a->max_values != b->max_values || a->max_components != b->max_components) return false;
    for (size_t i = 0; i < a->value_count; ++i) {
        size_t k = 0;
        while (k < b->value_count && (a->views[i].name.count != b->views[k].name.count ||
                                      memcmp(a->views[i].name.data, b->views[k].name.data, a->views[i].name.count))) ++k;
        if (k == b->value_count) return false;
    }
    return true;
}

static ArgandResult values_of(ArgandSceneContext *c, ArgandSceneArg values, ArgandShader *shader)
{
    uint32_t object;
    const ArgandJson *json = argand_scene_json(values, &object);
    if (!json) return ARGAND_RESULT_OK;
    const uint32_t most_values = shader->max_values ? shader->max_values : ARGAND_SHADER_VALUE_LIMIT,
                   most_components = shader->max_components ? shader->max_components : ARGAND_SHADER_COMPONENT_LIMIT;
    char past[120];
    const uint32_t names = argand_json_token(json, object)->count;
    if (names > most_values) {
        snprintf(past, sizeof past, "%u values: at most %u (maxValues)", names, most_values);
        return argand_scene_context_fail(c, "shader.values", past);
    }
    for (uint32_t key = argand_json_first(json, object); key != ARGAND_JSON_NONE; key = argand_json_after(json, object, key)) {
        char name[96], at[128];
        size_t count = 0;
        if (argand_json_string(json, key, name, sizeof name, NULL)) return argand_scene_context_fail(c, "shader.values", "Invalid name");
        snprintf(at, sizeof at, "shader.values.%s", name);
        const ArgandJsonToken *given = argand_json_token(json, key + 1);
        const bool list = given->type == ARGAND_JSON_ARRAY;
        if (list && !given->count) return argand_scene_context_fail(c, at, "A list has at least one number");
        if (list && given->count > most_components) {
            snprintf(past, sizeof past, "%u numbers: at most %u (maxComponents)", given->count, most_components);
            return argand_scene_context_fail(c, at, past);
        }
        float *numbers;
        const ArgandResult kept = argand_scene_context_keep(c, (list ? given->count : 1) * sizeof *numbers, (void **)&numbers);
        if (kept) return kept;
        for (uint32_t item = list ? argand_json_first(json, key + 1) : key + 1; item != ARGAND_JSON_NONE; item = list ? argand_json_after(json, key + 1, item) : ARGAND_JSON_NONE) {
            const ArgandJsonToken *number = argand_json_token(json, item);
            if (number->type != ARGAND_JSON_NUMBER || number->number > 3.4e38 || number->number < -3.4e38)
                return argand_scene_context_fail(c, at, "A number a shader can hold, or a list of them, is required");
            numbers[count++] = (float)number->number;
        }
        const ArgandResult result = argand_shader_set(shader, (ArgandByteView){name, strlen(name)}, numbers, count);
        if (result == ARGAND_RESULT_ALLOCATION_FAILED) return result;
        if (result) return argand_scene_context_fail(c, at, "Not a name that a uniform can have");
    }
    return ARGAND_RESULT_OK;
}

ArgandResult scene_shader_of(ArgandSceneContext *c, ArgandSceneArg arg, ArgandShadeViewOptions *o)
{
    ArgandScene *s = argand_scene_context_scene(c);
    void *memory;
    ArgandResult r = argand_scene_context_memory(c, sizeof(SceneShader), release, &memory);
    if (r) return r;
    SceneShader *m = memory;
    /* Without a painter it compiles nothing: a record of what is asked for, checked, that becomes the shader if the one
     * there cannot take its values. */
    const ArgandShaderOptions options = {
        .source = argand_scene_text(argand_scene_member(arg, "source")), .glyphs = argand_scene_glyph_style(argand_scene_member(arg, "glyphs")),
        .speed = argand_scene_number(argand_scene_member(arg, "speed")), .paused = argand_scene_bool(argand_scene_member(arg, "paused")),
        .still = (ArgandTimeUs)argand_scene_integer(argand_scene_member(arg, "stillUs")), .allocator = argand_allocator_arg(&s->allocator),
        .max_source_bytes = (uint32_t)argand_scene_integer(argand_scene_member(arg, "maxSourceBytes")),
        .max_values = (uint32_t)argand_scene_integer(argand_scene_member(arg, "maxValues")),
        .max_components = (uint32_t)argand_scene_integer(argand_scene_member(arg, "maxComponents"))};
    ArgandShader *asked;
    if ((r = argand_shader_create(&options, NULL, &asked))) {
        if (r == ARGAND_RESULT_INVALID_ARGUMENT) return argand_scene_context_fail(c, "shader.source", "A shader of at least one byte, without a zero byte, is required");
        if (r != ARGAND_RESULT_OUT_OF_RANGE) return r;
        char past[120];
        snprintf(past, sizeof past, "%zu bytes of source: at most %u (maxSourceBytes)", options.source.count,
                 options.max_source_bytes ? options.max_source_bytes : ARGAND_SHADER_SOURCE_LIMIT);
        return argand_scene_context_fail(c, "shader.source", past);
    }
    if ((r = values_of(c, argand_scene_member(arg, "values"), asked))) {
        argand_shader_destroy(asked);
        return r;
    }
    if (m->shader && same_shader(m->shader, asked)) {
        for (size_t i = 0; i < asked->value_count && !r; ++i)
            r = argand_shader_set(m->shader, asked->views[i].name, asked->views[i].values, asked->views[i].count);
        argand_shader_destroy(asked);
        if (r) return r;
    } else {
        char why[ARGAND_SHADER_WHY_BYTES];
        r = argand_shader_set_painter_(asked, &s->painter, why);
        if (r && !s->restoring) {
            argand_shader_destroy(asked);
            return argand_scene_context_fail(c, "shader.source", why);
        }
        argand_shader_destroy(m->shader);
        m->shader = asked;
        m->waiting = false;
    }
    if (!m->link) {
        m->scene = s;
        m->next = s->shaders;
        m->link = &s->shaders;
        if (m->next) m->next->link = &m->next;
        s->shaders = m;
    }
    m->shade = o->shade;
    m->context = o->context;
    m->subcells = o->subcells;
    o->shade = shade;
    o->context = m;
    memset(&o->subcells, 0, sizeof o->subcells);
    return ARGAND_RESULT_OK;
}

ArgandShaderPainter argand_scene_painter_(const ArgandScene *scene) { return scene->painter; }

ArgandResult argand_scene_set_shader_painter(ArgandScene *scene, const ArgandShaderPainter *painter)
{
    if (!scene || (painter && (!painter->compile != !painter->draw || !argand_model_painter_valid(painter)))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    for (SceneShader *m = scene->shaders; m; m = m->next) {
        (void)argand_shader_set_painter_(m->shader, NULL, NULL);
        m->waiting = true;
    }
    scene->painter = painter ? *painter : (ArgandShaderPainter){0};
    for (ArgandPainterUser *user = scene->tree->painter_users; user; user = user->next) user->change(user, painter);
    if (scene->shaders || scene->tree->painter_users) argand_tree_dirty(scene->tree, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}
