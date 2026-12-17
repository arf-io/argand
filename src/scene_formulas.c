/* Three stock formulas a scene document may name, registered with the
 * stock vocabulary so every host has them:
 *
 *   argand-weave   panel-content   a slow interference field in braille, for `content`
 *   argand-sway    panel-mesh      a texture hung from its top edge, for `panel-mesh`
 *   argand-tide    subcell-sample  slow bands between a shade's ink and paper, for `shade`
 *
 * They run on the bundled math, so every platform and binding draws the
 * same cells. */
#include <argand/panel_mesh.h>
#include <argand/shade.h>
#include <argand/window.h>

#include "allocator.h"
#include "argand_math.h"
#include "scene_internal.h"

/* ---- argand-weave ------------------------------------------------------ */

static ArgandResult weave_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)context;
    static const int dx[8] = {0, 0, 0, 1, 1, 1, 0, 1}, dy[8] = {0, 1, 2, 0, 1, 2, 3, 3};
    const double t = (double)argand_paint_time(paint) / 1e6;
    for (uint32_t y = 0; y < assigned.rows; ++y)
        for (uint32_t x = 0; x < assigned.columns; ++x) {
            unsigned bits = 0;
            double light = 0.0;
            for (int dot = 0; dot < 8; ++dot) {
                /* Braille dots: column dx, row dy within the cell. */
                const double px = (double)x * 2.0 + dx[dot], py = (double)y * 4.0 + dy[dot];
                const double v = argand_sin(px * 0.21 + t * 0.9) + argand_sin(py * 0.13 - t * 0.7) + argand_sin((px + py) * 0.09 + t * 0.4);
                if (v > 0.6) { bits |= 1u << dot; light += v; }
            }
            if (!bits) continue;
            const double k = light / 8.0 > 1.0 ? 1.0 : light / 8.0;
            const unsigned scalar = 0x2800u + bits;
            const char glyph[3] = {(char)(0xe0 | (scalar >> 12)), (char)(0x80 | ((scalar >> 6) & 0x3f)), (char)(0x80 | (scalar & 0x3f))};
            const ArgandCellStyle style = {{(uint8_t)(70 + 60 * k), (uint8_t)(120 + 70 * k), (uint8_t)(140 + 50 * k), 255}, {0, 0, 0, 0}};
            const ArgandResult r = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)x, (int32_t)y}, (ArgandByteView){glyph, 3}, 1, style);
            if (r) return r;
        }
    return ARGAND_RESULT_OK;
}

static ArgandResult weave_update(void *context, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    (void)context;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->next = (ArgandDeadline){true, info.now + ARGAND_FRAME_US};
    return ARGAND_RESULT_OK;
}

static ArgandResult weave_event(void *context, ArgandEventContext *event_context, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)context; (void)event_context; (void)event; (void)reply;
    return ARGAND_RESULT_OK;
}

static const ArgandPanelContentProvider weave_provider = {.context = NULL, .paint = weave_paint, .update = weave_update, .event = weave_event};

static const ArgandPanelContentProvider *weave(void *user, const char *element)
{
    (void)user; (void)element;
    return &weave_provider;
}

/* ---- argand-sway ------------------------------------------------------- */

typedef struct Sway { ArgandAllocator allocator; double seconds; ArgandCellRect viewport; } Sway;

static ArgandResult sway_place(void *context, ArgandPoint uv, ArgandMeshVertex *out, bool *visible)
{
    const Sway *sway = context;
    const double w = sway->viewport.size.columns ? (double)sway->viewport.size.columns : 1.0;
    const double h = sway->viewport.size.rows ? (double)sway->viewport.size.rows : 1.0;
    /* Pinned along the top; the free edge swings more. */
    const double swing = argand_sin(sway->seconds * 1.3 + uv.x * 3.0) * uv.y;
    out->position = (ArgandPoint){sway->viewport.origin.x + uv.x * (w - 1.0) + swing * 2.0,
                                  sway->viewport.origin.y + uv.y * (h - 1.0) * (0.92 + 0.08 * argand_cos(sway->seconds * 0.9))};
    out->depth = 1.0 + 0.25 * swing;
    out->opacity = 1.0;
    *visible = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult sway_make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)params; (void)at;
    ArgandAllocator a;
    (void)argand_allocator_get(NULL, &a);
    Sway *sway = argand_allocate(&a, sizeof *sway, sizeof(double));
    if (!sway) return ARGAND_RESULT_ALLOCATION_FAILED;
    *sway = (Sway){.allocator = a, .seconds = argand_scene_number(argand_scene_get(element, "clock"))};
    *instance = sway;
    return ARGAND_RESULT_OK;
}

static ArgandResult sway(void *instance, void *output)
{
    ArgandPanelMesh *record = output;
    Sway *state = instance;
    state->viewport = record->viewport;
    record->place = sway_place;
    record->place_context = state;
    return ARGAND_RESULT_OK;
}

/* ---- argand-tide ------------------------------------------------------- */

typedef struct Tide { ArgandRgba ink, paper; } Tide;

static ArgandResult tide_sample(void *context, const ArgandSubcellQuery *query, ArgandRgba *color, double *level)
{
    const Tide *tide = context;
    const double t = (double)query->now / 1e6;
    const double v = 0.5 + 0.25 * argand_sin(query->position.x * 0.35 + t * 0.8) + 0.25 * argand_sin(query->position.y * 0.9 - t * 0.5);
    const double k = v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
    *color = (ArgandRgba){(uint8_t)(tide->paper.red + (tide->ink.red - tide->paper.red) * k),
                          (uint8_t)(tide->paper.green + (tide->ink.green - tide->paper.green) * k),
                          (uint8_t)(tide->paper.blue + (tide->ink.blue - tide->paper.blue) * k), 255};
    *level = k;
    return ARGAND_RESULT_OK;
}

static ArgandResult tide_make(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)params; (void)at;
    ArgandAllocator a;
    (void)argand_allocator_get(NULL, &a);
    Tide *tide = argand_allocate(&a, sizeof *tide, sizeof(uint32_t));
    if (!tide) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandSceneArg subcells = argand_scene_get(element, "subcells");
    tide->ink = argand_scene_color(argand_scene_member(subcells, "ink"));
    tide->paper = argand_scene_color(argand_scene_member(subcells, "paper"));
    *instance = tide;
    return ARGAND_RESULT_OK;
}

static void sway_release(void *user, void *instance)
{
    (void)user;
    ArgandAllocator a;
    (void)argand_allocator_get(NULL, &a);
    argand_release(&a, instance, sizeof(Sway), sizeof(double));
}

static void tide_release(void *user, void *instance)
{
    (void)user;
    ArgandAllocator a;
    (void)argand_allocator_get(NULL, &a);
    argand_release(&a, instance, sizeof(Tide), sizeof(uint32_t));
}

ArgandResult scene_register_formulas(ArgandScene *scene)
{
    const ArgandSceneCallback callbacks[] = {
        {.name = "argand-weave", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))weave,
         .signature = "panel-content", .help = "A slow interference field in braille."},
        {.name = "argand-sway", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))sway,
         .signature = "panel-mesh", .help = "A texture hung from its top edge, swinging with the element's clock.",
         .make = sway_make, .release = sway_release},
        {.name = "argand-tide", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))tide_sample,
         .signature = "subcell-sample", .help = "Slow bands between the shade's subcell ink and paper.",
         .make = tide_make, .release = tide_release},
    };
    for (size_t i = 0; i < sizeof callbacks / sizeof callbacks[0]; ++i) {
        const ArgandResult r = scene_register_stock_callback(scene, &callbacks[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
