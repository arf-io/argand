/* The Gallery's WASM surface: ArgandScene behind a handle, with the scene-json
 * runner's vocabulary (stock, spatial, graph, every stream's named
 * callbacks; "rule-hue" and "segment-hue" are stock).
 *
 * The vocabulary, the callbacks and the cell rule of --dump are the runner's
 * own (runner_streams.h, screen.c). Every family of stream sources is
 * linked in (see CMakeLists.txt for how their shared helper names are kept
 * apart), so one scene accepts every document of examples/scene-json/.
 *
 * Calls return 0 for success or an ArgandResult; gw_error has the scene's
 * explanation. Text results (info, help, snapshot, a cell's glyph) stay
 * valid until the next call that produces text; gw_length is their size. */
#include "screen.h"
#include "runner_streams.h"

#include "catalog.h"

#include <argand/clipboard.h>

#include <stdlib.h>
#include <string.h>

#include "../../apps/kit/kit_page_links.h"

#define GW_EXPORT(name) __attribute__((export_name(#name)))

typedef struct Gallery {
    ArgandScene *scene;
    ArgandCellSize size;
    ArgandJsonWriter *out;
    const char *text;
    size_t length;
    uint32_t *cells;
    size_t capacity;
    uint32_t buttons;       /* the pointer buttons that are down */
    bool consumed, copied;
    PageLinks links;
} Gallery;

GW_EXPORT(gw_alloc) void *gw_alloc(size_t bytes) { return malloc(bytes ? bytes : 1); }
GW_EXPORT(gw_free) void gw_free(void *memory) { free(memory); }

/* The runner's scene: the same options, vocabulary and callbacks. */
GW_EXPORT(gw_create) Gallery *gw_create(uint32_t columns, uint32_t rows)
{
    Gallery *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    const ArgandSceneOptions options = {.json = {0, 1u << 20, 0}};
    if (argand_scene_create(NULL, &options, &g->scene) || argand_scene_register_stock(g->scene) || register_streams(g->scene) ||
        argand_json_writer_create(NULL, 0, &g->out)) {
        if (g->scene) argand_scene_destroy(g->scene);
        free(g);
        return NULL;
    }
    g->size = (ArgandCellSize){columns, rows};
    return g;
}

/* A scene of the catalog vocabulary (catalog/): the catalog
 * clock's options, the catalog's default world from the seed, and catalog commands
 * through gw_catalog_command; its size is the one the catalog resize op set. */
GW_EXPORT(gw_create_catalog) Gallery *gw_create_catalog(double seed)
{
    Gallery *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    const ArgandSceneOptions options = catalog_scene_options();
    if (argand_scene_create(NULL, &options, &g->scene) || argand_scene_register_stock(g->scene) || register_streams(g->scene) ||
        catalog_register_vocabulary(g->scene) || catalog_start(g->scene, seed) || argand_json_writer_create(NULL, 0, &g->out) ||
        catalog_scene_size(g->scene, &g->size)) {
        if (g->scene) argand_scene_destroy(g->scene);
        free(g);
        return NULL;
    }
    return g;
}

GW_EXPORT(gw_catalog_command) int gw_catalog_command(Gallery *g, const char *json, size_t length)
{
    const ArgandResult r = catalog_command(g->scene, (ArgandByteView){json, length});
    return r ? (int)r : (int)catalog_scene_size(g->scene, &g->size);
}

GW_EXPORT(gw_destroy) void gw_destroy(Gallery *g)
{
    if (!g) return;
    argand_json_writer_destroy(g->out);
    argand_scene_destroy(g->scene);
    free(g->cells);
    free(g);
}

GW_EXPORT(gw_command) int gw_command(Gallery *g, const char *json, size_t length)
{
    return (int)argand_scene_command(g->scene, (ArgandByteView){json, length});
}

GW_EXPORT(gw_error) const char *gw_error(Gallery *g) { return argand_scene_error(g->scene); }

GW_EXPORT(gw_advance) int gw_advance(Gallery *g, double time_us, int reduced)
{
    if (!(time_us >= 0) || time_us > 9007199254740992.0) return ARGAND_RESULT_INVALID_ARGUMENT;
    return (int)argand_scene_advance(g->scene, (ArgandTimeUs)time_us, reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL);
}

GW_EXPORT(gw_time) double gw_time(Gallery *g) { return (double)argand_scene_time(g->scene); }

GW_EXPORT(gw_resize) int gw_resize(Gallery *g, uint32_t columns, uint32_t rows)
{
    if (!columns || !rows || columns > 1024 || rows > 512) return ARGAND_RESULT_INVALID_ARGUMENT;
    g->size = (ArgandCellSize){columns, rows};
    return 0;
}

GW_EXPORT(gw_columns) uint32_t gw_columns(Gallery *g) { return g->size.columns; }
GW_EXPORT(gw_rows) uint32_t gw_rows(Gallery *g) { return g->size.rows; }

static size_t scalar_bytes(unsigned char lead)
{
    return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
}

/* Publish a frame. Four words per cell, row-major: the scalar the runner's
 * raw dump writes (32 for a cell without a glyph), the foreground and the
 * background as 0xRRGGBB, and flags: bit 0 the cell holds a glyph, bit 1 it
 * is not its glyph's lead column (the runner's "lead" dump writes such a
 * cell, and a glyphless one, as a space in its background), bit 2 the glyph
 * is more than one scalar (gw_glyph has its text), bits 8..15 the glyph's
 * columns, bits 16..23 the foreground alpha, bits 24..27 how its letters
 * look (ARGAND_LETTERS_). */
GW_EXPORT(gw_render) int gw_render(Gallery *g)
{
    const ArgandFrame *frame = NULL;
    ArgandResult r = argand_scene_render(g->scene, g->size, &frame);
    if (r) return (int)r;
    const size_t need = (size_t)g->size.columns * g->size.rows * 4;
    if (need > g->capacity) {
        uint32_t *grown = realloc(g->cells, need * sizeof *grown);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        g->cells = grown;
        g->capacity = need;
    }
    uint32_t *c = g->cells;
    for (int32_t y = 0; y < (int32_t)g->size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)g->size.columns; ++x, c += 4) {
            ArgandCellView cell;
            if ((r = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell))) return (int)r;
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            const bool glyph = cell.glyph.count > 0;
            c[0] = glyph ? screen_scalar(cell.glyph) : 32;
            c[1] = ((uint32_t)f.red << 16) | ((uint32_t)f.green << 8) | f.blue;
            c[2] = ((uint32_t)b.red << 16) | ((uint32_t)b.green << 8) | b.blue;
            c[3] = (glyph ? 1u : 0u) | (cell.lead.x != x ? 2u : 0u) |
                   (glyph && cell.glyph.count > scalar_bytes(*(const unsigned char *)cell.glyph.data) ? 4u : 0u) |
                   ((uint32_t)cell.glyph_columns << 8) | ((uint32_t)f.alpha << 16) | (cell.letters << 24);
        }
    return 0;
}

GW_EXPORT(gw_cells) const uint32_t *gw_cells(Gallery *g) { return g->cells; }

GW_EXPORT(gw_glyph) const char *gw_glyph(Gallery *g, int32_t x, int32_t y)
{
    const ArgandFrame *frame = NULL;
    ArgandCellView cell;
    g->text = "";
    g->length = 0;
    if (argand_scene_render(g->scene, g->size, &frame) || argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return g->text;
    g->text = cell.glyph.data;
    g->length = cell.glyph.count;
    return g->text;
}

GW_EXPORT(gw_length) size_t gw_length(Gallery *g) { return g->length; }

/* Input at the scene's time, routed through the frame as the runner routes
 * its input steps: render at the current size, then dispatch. */
static int dispatch(Gallery *g, const ArgandEvent *event)
{
    const ArgandFrame *ignored;
    ArgandDispatchResult routed = {0};
    ArgandResult r = argand_scene_render(g->scene, g->size, &ignored);
    if (!r) r = argand_scene_dispatch(g->scene, event, (ArgandByteView){0}, &(ArgandDispatchPolicy){.clipboard = true}, &routed);
    g->consumed = !r && routed.consumed;
    g->copied = !r && routed.copied;
    return (int)r;
}

GW_EXPORT(gw_consumed) int gw_consumed(Gallery *g) { return g->consumed; }

/* The text the last input copied or cut, empty when it copied none. */
GW_EXPORT(gw_copied) const char *gw_copied(Gallery *g)
{
    const ArgandByteView text = g->copied ? argand_tree_copied(argand_scene_tree(g->scene)) : (ArgandByteView){0};
    g->text = text.count ? text.data : "";
    g->length = text.count;
    return g->text;
}

/* Whether a paste would go into something now. */
GW_EXPORT(gw_takes_text) int gw_takes_text(Gallery *g) { return argand_tree_takes_text(argand_scene_tree(g->scene)); }

/* kind: 0 copy, 1 cut, 2 select all. */
GW_EXPORT(gw_clipboard) int gw_clipboard(Gallery *g, int kind)
{
    static const ArgandEventKind kinds[] = {ARGAND_EVENT_COPY, ARGAND_EVENT_CUT, ARGAND_EVENT_SELECT_ALL};
    if (kind < 0 || kind > 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEvent event = {.kind = kinds[kind], .at = argand_scene_time(g->scene)};
    return dispatch(g, &event);
}

/* The links of the frame at the current size, where they are others than when they were last asked for: gw_length bytes
 * of them, as kit_page_links.h has them. NULL where they are the same. */
GW_EXPORT(gw_links) const unsigned char *gw_links(Gallery *g)
{
    const ArgandFrame *frame;
    if (argand_scene_render(g->scene, g->size, &frame) || !page_links_read(&g->links, frame)) return NULL;
    g->length = g->links.count;
    return g->links.data[g->links.shown];
}

GW_EXPORT(gw_key) int gw_key(Gallery *g, uint32_t key, uint32_t modifiers, uint32_t state)
{
    if (state > ARGAND_KEY_RELEASE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEvent event = {ARGAND_EVENT_KEY, argand_scene_time(g->scene), {.key = {key, modifiers, (ArgandKeyState)state}}};
    return dispatch(g, &event);
}

GW_EXPORT(gw_text) int gw_text(Gallery *g, const char *text, size_t length, int paste)
{
    const ArgandEvent event = {paste ? ARGAND_EVENT_PASTE : ARGAND_EVENT_TEXT, argand_scene_time(g->scene),
                               {.text = {text, length}}};
    return dispatch(g, &event);
}

/* kind: 0 move, 1 down, 2 up, 3 cancel (the host withdrew the gesture). */
GW_EXPORT(gw_pointer) int gw_pointer(Gallery *g, int kind, int32_t x, int32_t y, uint32_t button, uint32_t pressed,
                                     uint32_t modifiers)
{
    static const ArgandEventKind kinds[] = {ARGAND_EVENT_POINTER_MOVE, ARGAND_EVENT_POINTER_DOWN, ARGAND_EVENT_POINTER_UP};
    ArgandEvent event = {ARGAND_EVENT_POINTER_CANCEL, argand_scene_time(g->scene), {.pointer_cancel = {1, ARGAND_CANCEL_HOST}}};
    if (kind < 0 || kind > 3) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* As the SDK's hosts do: a release of a button that is not down, and a press of one that is, go no further. A page sees
     * both, when a press began outside it or its release was lost. */
    if (kind == 1) {
        if (g->buttons & button) return ARGAND_RESULT_OK;
        g->buttons |= button;
    } else if (kind == 2) {
        if (!(g->buttons & button)) return ARGAND_RESULT_OK;
        g->buttons &= ~button;
    } else if (kind == 3) g->buttons = 0;
    if (kind < 3) {
        event.kind = kinds[kind];
        event.data.pointer = (ArgandPointerInput){1, {x, y}, button, pressed, true, modifiers};
    }
    return dispatch(g, &event);
}

GW_EXPORT(gw_wheel) int gw_wheel(Gallery *g, int32_t x, int32_t y, int32_t dx, int32_t dy, uint32_t modifiers)
{
    const ArgandEvent event = {ARGAND_EVENT_WHEEL, argand_scene_time(g->scene), {.wheel = {.position = {x, y}, .dx = dx, .dy = dy, .modifiers = modifiers}}};
    return dispatch(g, &event);
}

GW_EXPORT(gw_focus) int gw_focus(Gallery *g, int gained)
{
    const ArgandEvent event = {gained ? ARGAND_EVENT_FOCUS_GAIN : ARGAND_EVENT_FOCUS_LOSS, argand_scene_time(g->scene), {.reason = 0}};
    return dispatch(g, &event);
}

static const char *written(Gallery *g, ArgandResult r)
{
    const ArgandByteView v = argand_json_writer_view(g->out);
    g->text = r ? "" : v.data;
    g->length = r ? 0 : v.count;
    return g->text;
}

GW_EXPORT(gw_info) const char *gw_info(Gallery *g) { return written(g, argand_scene_info(g->scene, g->out)); }
GW_EXPORT(gw_help) const char *gw_help(Gallery *g) { return written(g, argand_scene_help(g->scene, g->out)); }
GW_EXPORT(gw_snapshot) const char *gw_snapshot(Gallery *g) { return written(g, argand_scene_snapshot(g->scene, g->out)); }

GW_EXPORT(gw_restore) int gw_restore(Gallery *g, const char *json, size_t length)
{
    return (int)argand_scene_restore(g->scene, (ArgandByteView){json, length});
}
