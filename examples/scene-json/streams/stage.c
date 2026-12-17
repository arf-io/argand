/* The stage-sheet example's formulas, compiled from its own source (main.c,
 * with its entry point renamed): the stage ink and blend hooks of a node.
 * "stage-ink" (glyph recolor and blend) and "stage-blend" (blend only) take
 * params {node, role, dx, dy, vertical, background, base, palette}: node is
 * the example's own key=value node line, role one of fill text border rule
 * along bar item cursor dots digits, dx and dy the component's offset in
 * the node, and the scene colours as the example's --background, --base and
 * --palette. */
#include "streams.h"

#define main stage_sheet_main
#include "../../stage-sheet/main.c"
#undef main

typedef struct StageInk { Scene scene; Node node; Ink ink; } StageInk;

static ArgandResult make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    StageInk *s = calloc(1, sizeof *s);
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    double v;
    s->scene = (Scene){.background = 0x101319, .palette = {0x28304f, 0x785c89, 0x367876, 0xae7357, 0x504565}, .palette_count = 5};
    if (param_number(params, at, "background", &v)) s->scene.background = (uint32_t)v;
    s->scene.base = param_number(params, at, "base", &v) ? (uint32_t)v : s->scene.background;
    const uint32_t palette = argand_json_field(params, at, "palette");
    if (palette != ARGAND_JSON_NONE && argand_json_token(params, palette)->type == ARGAND_JSON_ARRAY) {
        s->scene.palette_count = 0;
        for (uint32_t i = argand_json_first(params, palette); i != ARGAND_JSON_NONE && s->scene.palette_count < 32; i = argand_json_after(params, palette, i))
            s->scene.palette[s->scene.palette_count++] = (uint32_t)argand_json_token(params, i)->number;
    }
    static char line[1 << 14];
    node_defaults(&s->node);
    param_text(params, at, "node", line, sizeof line);
    for (char *token = strtok(line, " "); token; token = strtok(NULL, " "))
        if (!node_field(&s->node, token)) { free(s); return ARGAND_RESULT_INVALID_ARGUMENT; }
    static const char *const roles[] = {"fill", "text", "border", "rule", "along", "bar", "item", "cursor", "dots", "digits"};
    char role[16];
    param_text(params, at, "role", role, sizeof role);
    int r = -1;
    for (int k = 0; k < 10; k++) if (!strcmp(role, roles[k])) r = k;
    if (r < 0) { free(s); return ARGAND_RESULT_INVALID_ARGUMENT; }
    double dx = 0, dy = 0, base = 0;
    param_number(params, at, "dx", &dx);
    param_number(params, at, "dy", &dy);
    param_number(params, at, "base", &base);
    const uint32_t vertical = argand_json_field(params, at, "vertical");
    s->ink = (Ink){&s->scene, &s->node, (Role)r, 0, vertical != ARGAND_JSON_NONE && argand_json_token(params, vertical)->type == ARGAND_JSON_TRUE,
                   {0}, {s->node.x + (int32_t)dx, s->node.y + (int32_t)dy}};
    *instance = &s->ink;
    return ARGAND_RESULT_OK;
}

static void release(void *user, void *instance)
{
    (void)user;
    free((char *)instance - offsetof(StageInk, ink));
}

ArgandResult register_stage_stream(ArgandScene *scene)
{
    tables();
    for (size_t i = 0; i <= MATERIAL_SLOTS; ++i)
        materials[i].alpha = (ArgandPaintTrack){.initial = 1, .maximum = 1, .period_us = 1000000, .boundary = ARGAND_PAINT_CLAMP,
                                                .easing = ARGAND_LINEAR, .seed = 1};
    ArgandPatternMaterial palette = argand_pattern_material_defaults();
    static const uint32_t stock[] = {0x28304f, 0x785c89, 0x367876, 0xae7357, 0x504565};
    static ArgandRgba colors[5];
    palette.palette_count = 5;
    for (size_t i = 0; i < 5; ++i) colors[i] = rgba(stock[i]);
    palette.palette = colors;
    material_define(MATERIAL_SLOTS, &palette);
    const ArgandSceneCallback ink = {.name = "stage-ink", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK,
                                     .paint = {.glyph = stage_glyph, .blend = stage_blend, .repaint_us = ARGAND_FRAME_US},
                                     .make = make, .release = release,
                                     .help = "A stage node's ink and blend: params {node, role, dx, dy, vertical, background, base, palette}."};
    const ArgandSceneCallback blend = {.name = "stage-blend", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK,
                                       .paint = {.blend = stage_blend, .repaint_us = ARGAND_FRAME_US}, .make = make, .release = release,
                                       .help = "A stage node's blend alone (its fill)."};
    ArgandResult r = argand_scene_register_callback(scene, &ink);
    return r ? r : argand_scene_register_callback(scene, &blend);
}
