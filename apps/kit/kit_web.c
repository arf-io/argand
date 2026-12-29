/* The kit's run loop for a web page: the same applications, compiled for
 * wasm32-wasi, with the page as the host.
 *
 * argand_kit_app_run keeps the application's options and parks: it calls the page's
 * "park" import, which unwinds to the page and leaves main's frame (and
 * everything the application built in it) in place. From then on the page
 * calls argand_kit_web_frame once per animation frame and reads the cells, and sends
 * input through argand_kit_web_key (argand_kit_web_key_release: whether it wants releases too), argand_kit_web_text, argand_kit_web_pointer (argand_kit_web_fingers: or argand_kit_web_finger instead), argand_kit_web_wheel and argand_kit_web_clipboard.
 * What is copied goes to the page's "copy" import. Nothing else in an
 * application knows which host is running it. */
#include "kit.h"
#include "kit_page_links.h"
#include "kit_run.h"

#include <argand/clipboard.h>
#include <argand/text.h>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARGAND_KIT_WEB_EXPORT(name) __attribute__((export_name(#name)))
#define ARGAND_KIT_WEB_IMPORT(name) __attribute__((import_module("argand"), import_name(#name)))

ARGAND_KIT_WEB_IMPORT(park) void argand_kit_web_host_park(void);
ARGAND_KIT_WEB_IMPORT(open) void argand_kit_web_host_open(const char *url, size_t length);
ARGAND_KIT_WEB_IMPORT(copy) int argand_kit_web_host_copy(const char *text, size_t length);

static struct {
    ArgandKitAppOptions options;
    bool running, quit, reduced, published, published_reduced, every, sent, used;
    ArgandTimeUs now;
    uint32_t *cells;
    size_t capacity;
    int32_t *changed;           /* two to a row: the first changed column, and the one after the last */
    size_t changed_rows;
    ArgandCellSize size;
    const char *text;
    size_t length;
} web;

/* Where the page runs other programs: the numbers last said, and how often they have changed. */
static struct { float *numbers; size_t count, capacity; uint32_t version; } screens;
static const char *const *part_names;
static size_t part_name_count;

void argand_kit_app_screens(const float *numbers, size_t count)
{
    if (!numbers && count) return;
    if (screens.version && screens.count == count && (!count || !memcmp(screens.numbers, numbers, count * sizeof *numbers))) return;
    if (count > screens.capacity) {
        float *grown = realloc(screens.numbers, count * sizeof *grown);
        if (!grown) return;     /* the page goes on with the last numbers */
        screens.numbers = grown;
        screens.capacity = count;
    }
    if (count) memcpy(screens.numbers, numbers, count * sizeof *numbers);
    screens.count = count;
    ++screens.version;
}

/* How far the program behind each name is, and the one that somebody wants tried again. */
enum { MAX_PARTS = 64 };
static struct { ArgandKitPart of[MAX_PARTS]; uint32_t version; int again; ArgandKitPartsWhen when; } parts = {.again = -1};

void argand_kit_app_names(const char *const *names, size_t count)
{
    part_names = names;
    part_name_count = count;
    for (int i = 0; i < MAX_PARTS; ++i) parts.of[i] = (ArgandKitPart){.percent = -1};
}
ArgandKitPart argand_kit_app_part(size_t index) { return index < MAX_PARTS ? parts.of[index] : (ArgandKitPart){.percent = -1}; }
uint32_t argand_kit_app_parts_version(void) { return parts.version; }
void argand_kit_app_part_again(size_t index) { if (index < part_name_count) parts.again = (int)index; }
ArgandKitPartsWhen argand_kit_app_parts_when(void) { return parts.when; }
void argand_kit_app_parts_when_choose(ArgandKitPartsWhen when)
{
    if (!parts.when || when < ARGAND_KIT_PARTS_EARLY || when > ARGAND_KIT_PARTS_ASKED || when == parts.when) return;
    parts.when = when;
    ++parts.version;
}
/* When they are fetched, as the program has it now; and the page says it first, or says it is something else. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_parts_when) uint32_t argand_kit_web_parts_when(void) { return parts.when; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_parts_when_is) void argand_kit_web_parts_when_is(uint32_t when)
{
    if (when > ARGAND_KIT_PARTS_ASKED || when == parts.when) return;
    parts.when = (ArgandKitPartsWhen)when;
    ++parts.version;
}
ARGAND_KIT_WEB_EXPORT(argand_kit_web_part) void argand_kit_web_part(size_t index, uint32_t state, int came, int percent)
{
    if (index >= part_name_count || index >= MAX_PARTS || state > ARGAND_KIT_PART_WAITING) return;
    const ArgandKitPart next = {(ArgandKitPartState)state, came != 0, percent < 0 ? -1 : percent > 100 ? 100 : percent};
    ArgandKitPart *now = &parts.of[index];
    if (now->state == next.state && now->came == next.came && now->percent == next.percent) return;
    *now = next;
    ++parts.version;
}
/* The index of the name whose program is asked for, or wanted again, once; -1 for none. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_part_again) int argand_kit_web_part_again(void)
{
    const int again = parts.again;
    parts.again = -1;
    return again;
}

ARGAND_KIT_WEB_EXPORT(argand_kit_web_screens) const float *argand_kit_web_screens(void) { return screens.numbers; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_screens_count) size_t argand_kit_web_screens_count(void) { return screens.count; }
/* Counts their changes; 0 while there are none. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_screens_version) uint32_t argand_kit_web_screens_version(void) { return screens.version; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_name) const char *argand_kit_web_name(size_t index) { return index < part_name_count ? part_names[index] : ""; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_name_length) size_t argand_kit_web_name_length(size_t index) { return index < part_name_count ? strlen(part_names[index]) : 0; }

static uint32_t host_glyphs;
ArgandGlyphStyle argand_kit_app_glyphs(void) { return (ArgandGlyphStyle)host_glyphs; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_glyphs) void argand_kit_web_glyphs(uint32_t style) { host_glyphs = style <= ARGAND_GLYPHS_SHAPES_SEXTANTS ? style : 0; }

/* The page scrolls; the program reads where it is, and says where it would like to be. */
static struct { double length, at, wanted; bool asks; } scroll;
void argand_kit_app_scroll_length(double windows) { scroll.length = windows > 0.0 ? windows : 0.0; }
double argand_kit_app_scrolled(void) { return scroll.at; }
void argand_kit_app_scroll_to(double windows)
{
    scroll.wanted = windows < 0.0 ? 0.0 : windows > scroll.length ? scroll.length : windows;
    scroll.asks = true;
}
ARGAND_KIT_WEB_EXPORT(argand_kit_web_scroll_length) double argand_kit_web_scroll_length(void) { return scroll.length; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_scrolled) void argand_kit_web_scrolled(double windows) { scroll.at = windows < 0.0 || windows != windows ? 0.0 : windows > scroll.length ? scroll.length : windows; }
/* Where the program would like the page to go, once for each time it asks; -1 when it has not. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_scroll_wanted) double argand_kit_web_scroll_wanted(void)
{
    const double wanted = scroll.asks ? scroll.wanted : -1.0;
    scroll.asks = false;
    return wanted;
}

void argand_kit_app_quit(void) { web.quit = true; }
bool argand_kit_app_reduced(void) { return web.reduced; }
ArgandCellSize argand_kit_app_cell(void) { return (ArgandCellSize){0}; }
ArgandCellSize argand_kit_app_finger(void) { return argand_tree_finger_size(web.options.tree); }
bool argand_kit_app_every_frame(void) { return web.every; }
bool argand_kit_app_headless(void) { return false; }
void argand_kit_app_no_screen(void) {}
bool argand_kit_app_truecolor(void) { return true; }
ArgandTimeUs argand_kit_app_step(ArgandTimeUs usual)
{
    const char *pace = getenv("ARGAND_KIT_PACE");
    return pace && !strcmp(pace, "display") ? 1 : usual;
}
void argand_kit_app_open(const char *url) { argand_kit_web_host_open(url, strlen(url)); }
bool argand_kit_app_copy(const char *text, size_t bytes)
{
    if (argand_tree_copy(web.options.tree, (ArgandByteView){text, bytes}) != ARGAND_RESULT_OK) return false;
    web.sent = true;
    return argand_kit_web_host_copy(text, bytes) != 0;
}
bool argand_kit_dump_frame(const ArgandFrame *frame, ArgandRgba matte, const char *path)
{
    (void)frame; (void)matte; (void)path;
    return false;
}

/* ---- the browser's graphics processor (gallery/web/painter.mjs) ---------- */

ARGAND_KIT_WEB_IMPORT(gpu_compile) int argand_kit_web_gpu_compile(const char *source, size_t length, char *why, size_t capacity);
ARGAND_KIT_WEB_IMPORT(gpu_draw) int argand_kit_web_gpu_draw(int program, uint32_t columns, uint32_t rows, uint32_t scale, uint32_t frame, double time, double delta,
                                                            const ArgandShaderValue *values, size_t count, ArgandRgba *pixels);
ARGAND_KIT_WEB_IMPORT(gpu_release) void argand_kit_web_gpu_release(int program);
ARGAND_KIT_WEB_IMPORT(gpu_load) int argand_kit_web_gpu_load(int kind, const ArgandPaintedVertex *vertices, size_t count);
ARGAND_KIT_WEB_IMPORT(gpu_model) int argand_kit_web_gpu_model(int model, uint32_t columns, uint32_t rows, const float *view, const ArgandRgba *tint, const ArgandRgba *background,
                                                              uint32_t point, ArgandRgba *pixels);
ARGAND_KIT_WEB_IMPORT(gpu_unload) void argand_kit_web_gpu_unload(int model);

/* The page reads these where they lie. */
typedef char NwKnownBytes[sizeof(ArgandPaintedVertex) == 28 && sizeof(ArgandShaderValue) == 16 && sizeof(ArgandRgba) == 4 &&
                          offsetof(ArgandPaintedView, project) == offsetof(ArgandPaintedView, view) + 64 &&
                          offsetof(ArgandPaintedView, light) == offsetof(ArgandPaintedView, view) + 128 &&
                          offsetof(ArgandPaintedView, ambient) == offsetof(ArgandPaintedView, view) + 140 ? 1 : -1];

/* A number above 0 is the thing, -1 that nothing here can draw it, -2 that the source is at fault. */
static ArgandResult made(int number, void **out)
{
    if (number > 0) { *out = (void *)(intptr_t)number; return ARGAND_RESULT_OK; }
    return number == -1 ? ARGAND_RESULT_UNSUPPORTED_CAPABILITY : number == -2 ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_TRANSPORT_FAILED;
}
static int number_of(void *thing) { return (int)(intptr_t)thing; }
static ArgandResult gpu_compile(void *context, ArgandByteView source, void **program, char *why, size_t capacity)
{
    (void)context;
    return made(argand_kit_web_gpu_compile(source.data, source.count, why, capacity), program);
}
static ArgandResult gpu_draw(void *context, void *program, const ArgandShaderFrame *f, ArgandRgba *pixels)
{
    (void)context;
    return argand_kit_web_gpu_draw(number_of(program), f->columns, f->rows, f->scale, f->frame, f->time, f->delta, f->values, f->value_count, pixels) ?
               ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}
static void gpu_release(void *context, void *program) { (void)context; argand_kit_web_gpu_release(number_of(program)); }
static ArgandResult gpu_load(void *context, ArgandPaintedKind kind, const ArgandPaintedVertex *vertices, size_t count, void **model)
{
    (void)context;
    return made(argand_kit_web_gpu_load((int)kind, vertices, count), model);
}
static ArgandResult gpu_model(void *context, void *model, const ArgandPaintedView *v, ArgandRgba *pixels)
{
    (void)context;
    return argand_kit_web_gpu_model(number_of(model), v->columns, v->rows, v->view, &v->tint, &v->background, v->point, pixels) ? ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}
static void gpu_unload(void *context, void *model) { (void)context; argand_kit_web_gpu_unload(number_of(model)); }

const ArgandShaderPainter *argand_kit_app_painter(void)
{
    static const ArgandShaderPainter painter = {.context = NULL, .compile = gpu_compile, .draw = gpu_draw, .release = gpu_release,
                                                .load_model = gpu_load, .draw_model = gpu_model, .release_model = gpu_unload};
    return &painter;
}

/* A page has no command line. */
int argand_kit_app_options(const char *program, const char *usage, const char *const *own, int argc, char **argv)
{
    (void)program; (void)usage; (void)own; (void)argc; (void)argv;
    return -1;
}

int argand_kit_app_run(const ArgandKitAppOptions *options, int *argc, char **argv)
{
    for (int i = 1; i < *argc; ++i)
        if (!strcmp(argv[i], "--reduced")) web.reduced = true;
    web.options = *options;
    argand_kit_keyboard_open(false);
    argand_kit_keyboard_dress(options->tree, true);
    web.running = true;
    if (options->key_release) (void)argand_tree_set_key_releases(options->tree, true);
    argand_kit_web_host_park();
    return 0;
}

ARGAND_KIT_WEB_EXPORT(argand_kit_web_alloc) void *argand_kit_web_alloc(size_t size) { return malloc(size ? size : 1); }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_free) void argand_kit_web_free(void *pointer) { free(pointer); }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_running) int argand_kit_web_running(void) { return web.running && !web.quit; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_reduced) void argand_kit_web_reduced(int reduced) { web.reduced = reduced != 0; }
/* Publish every frame, changed or not: for tests that the unchanged-frame skip shows the same frames. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_every_frame) void argand_kit_web_every_frame(int every) { web.every = every != 0; }
/* Scene renders so far, or those that kept the scene's last frame: for the speed measurement. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_scene_renders) uint32_t argand_kit_web_scene_renders(int kept) { return (uint32_t)argand_kit_scene_renders(kept != 0); }

static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

static size_t scalar_bytes(unsigned char lead)
{
    return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
}


static bool room_for(uint32_t columns, uint32_t rows)
{
    const size_t need = (size_t)columns * rows * 4;
    if (need > web.capacity) {
        uint32_t *grown = realloc(web.cells, need * sizeof *grown);
        if (!grown) return false;
        web.cells = grown;
        web.capacity = need;
    }
    if (rows > web.changed_rows) {
        int32_t *grown = realloc(web.changed, (size_t)rows * 2 * sizeof *grown);
        if (!grown) return false;
        web.changed = grown;
        web.changed_rows = rows;
    }
    return true;
}

/* One frame at now (microseconds, as a double so the page needs no 64-bit
 * integers) and size. When nothing has asked to be drawn again since the last
 * frame, at the same size and motion, it returns ARGAND_KIT_WEB_UNCHANGED (-1): the cells
 * are those of that frame and the page keeps what it showed. Otherwise the
 * cells are four words each: the first scalar, the
 * foreground and the background as 0xRRGGBB flattened over the matte, and
 * flags: bit 0 the cell holds a glyph, bit 1 it is not the glyph's lead
 * column, bit 2 the glyph is more than one scalar (argand_kit_web_glyph has its text),
 * bits 8..15 the glyph's columns, bits 24..27 how its letters look (ARGAND_LETTERS_).
 * Only the cells that differ from the last frame's are written, and
 * argand_kit_web_changed says where they are. A glyph of more than one scalar counts as
 * changed whenever its cell is painted, since its text is not in the cell. */
#define ARGAND_KIT_WEB_UNCHANGED (-1)

ARGAND_KIT_WEB_EXPORT(argand_kit_web_frame) int argand_kit_web_frame(double now_us, uint32_t columns, uint32_t rows)
{
    if (!web.running) return ARGAND_RESULT_WRONG_PHASE;
    if (columns < 8) columns = 8;
    if (rows < 4) rows = 4;
    web.now = (ArgandTimeUs)(now_us < 0 ? 0 : now_us);
    const bool sized = web.published && web.size.columns == columns && web.size.rows == rows;
    const bool same = sized && web.published_reduced == web.reduced;
    web.size = (ArgandCellSize){columns, rows};
    if (!sized) web.published = false;      /* until the cells are of this size */
    if (web.options.frame) web.options.frame(web.options.user, web.now, web.size);
    argand_kit_keyboard_dress(web.options.tree, true);      /* The palette moves, and the mark with it. */
    ArgandResult r = argand_tree_tick(web.options.tree, web.now, web.reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL);
    if (r != ARGAND_RESULT_OK) return (int)r;
    /* Nothing changed: no component asked to be laid out or painted again. */
    if (same && !web.every && argand_tree_pending(web.options.tree) == ARGAND_INVALIDATE_NONE) return ARGAND_KIT_WEB_UNCHANGED;
    if ((r = argand_tree_publish(web.options.tree, web.size)) != ARGAND_RESULT_OK) return (int)r;
    if (!room_for(columns, rows)) { web.published = false; return ARGAND_RESULT_ALLOCATION_FAILED; }
    const ArgandFrame *frame = argand_tree_frame(web.options.tree);
    ArgandRgba matte = web.options.matte;
    matte.alpha = 255;
    uint32_t *c = web.cells;
    for (int32_t y = 0; y < (int32_t)rows; ++y) {
        int32_t first = (int32_t)columns, last = 0;
        for (int32_t x = 0; x < (int32_t)columns; ++x, c += 4) {
            ArgandCellView cell;
            uint32_t scalar = 32, ink = rgb(matte), paper = rgb(matte), flags = 0;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK) {
                ArgandCellBackground background = {0};
                (void)argand_frame_background(frame, (ArgandCellPoint){x, y}, &background);
                const bool glyph = cell.glyph.count > 0 && cell.style.foreground.alpha > 0;
                if (glyph) {
                    size_t offset = 0;
                    (void)argand_utf8_decode(cell.glyph, &offset, &scalar);
                }
                flags = (glyph ? 1u : 0u) | (cell.lead.x != x ? 2u : 0u) |
                        (glyph && cell.glyph.count > scalar_bytes(*(const unsigned char *)cell.glyph.data) ? 4u : 0u) |
                        ((uint32_t)cell.glyph_columns << 8) | (cell.letters << 24);
                const ArgandRgba below = argand_kit_flatten(matte, background.color);
                ink = rgb(argand_kit_flatten(below, cell.style.foreground));
                paper = rgb(below);
            }
            if (sized && c[0] == scalar && c[1] == ink && c[2] == paper && c[3] == flags && !(flags & 4u)) continue;
            c[0] = scalar; c[1] = ink; c[2] = paper; c[3] = flags;
            if (x < first) first = x;
            last = x + 1;
        }
        web.changed[y * 2] = last ? first : 0;
        web.changed[y * 2 + 1] = last;
    }
    web.published = true;
    web.published_reduced = web.reduced;
    return 0;
}

/* For each row of the frame that argand_kit_web_frame last returned 0 for: the first column whose cell differs from the frame
 * before, and the column after the last; equal where the row is as it was. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_changed) const int32_t *argand_kit_web_changed(void) { return web.changed; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_cells) const uint32_t *argand_kit_web_cells(void) { return web.cells; }

ARGAND_KIT_WEB_EXPORT(argand_kit_web_glyph) const char *argand_kit_web_glyph(int32_t x, int32_t y)
{
    ArgandCellView cell;
    web.text = "";
    web.length = 0;
    if (!web.running || argand_frame_cell(argand_tree_frame(web.options.tree), (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) return web.text;
    web.text = cell.glyph.data;
    web.length = cell.glyph.count;
    return web.text;
}

ARGAND_KIT_WEB_EXPORT(argand_kit_web_length) size_t argand_kit_web_length(void) { return web.length; }

/* The links of the frame, where they are others than when they were last asked for: argand_kit_web_length bytes of them,
 * as kit_page_links.h has them. NULL where they are the same. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_links) const unsigned char *argand_kit_web_links(void)
{
    static PageLinks links;
    if (!web.running || !page_links_read(&links, argand_tree_frame(web.options.tree))) return NULL;
    web.length = links.count;
    return links.data[links.shown];
}

static int dispatch_one(const ArgandEvent *event, ArgandByteView text)
{
    if (!web.running) return ARGAND_RESULT_WRONG_PHASE;
    ArgandDispatchResult result = {0};
    const ArgandDispatchPolicy policy = {.traverse_focus = !argand_kit_keyboard().tab_off, .clipboard = true};
    web.sent = web.used = false;
    const ArgandResult r = argand_tree_dispatch(web.options.tree, event, text, &policy, &result);
    web.used = result.consumed;
    if (result.copied && !web.sent) {
        const ArgandByteView copied = argand_tree_copied(web.options.tree);
        (void)argand_kit_web_host_copy(copied.data, copied.count);
    }
    return (int)r;
}

/* An event, and the key it pressed on the screen, as if it had been typed. */
static int dispatch(const ArgandEvent *event, ArgandByteView text)
{
    int r = dispatch_one(event, text);
    const bool used = web.used;
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    while (web.running && argand_tree_take_pressed_key(web.options.tree, &key.data.key, &text)) r = dispatch_one(&key, text);
    web.used = used;
    return r;
}

/* Copy (0), cut (1) or select all (2), from the browser's event or its menu. True when something used it. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_clipboard) int argand_kit_web_clipboard(int kind)
{
    static const ArgandEventKind kinds[] = {ARGAND_EVENT_COPY, ARGAND_EVENT_CUT, ARGAND_EVENT_SELECT_ALL};
    if (kind < 0 || kind > 2) return 0;
    const ArgandEvent event = {.kind = kinds[kind], .at = web.now};
    return dispatch(&event, (ArgandByteView){0}) == ARGAND_RESULT_OK && web.used;
}

/* Whether a paste would go into something now: the page then offers its menu, and a phone its keyboard. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_takes_text) int argand_kit_web_takes_text(void) { return web.running && argand_tree_takes_text(web.options.tree); }

/* Tab, for a page around the program. What it does is known before the page has to say whether the key is its own: 1 when the
 * program used the last key, else the page moves the focus on. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_used) int argand_kit_web_used(void) { return web.used; }
/* Whether Tab would leave the program now: 1 forward, 2 backward, for a program in another thread, which cannot be asked. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_tab_leaves) int argand_kit_web_tab_leaves(void)
{
    if (!web.running || argand_kit_keyboard().tab_off) return 3;
    return (argand_tree_tab_leaves(web.options.tree, false) ? 1 : 0) | (argand_tree_tab_leaves(web.options.tree, true) ? 2 : 0);
}
/* What Tab is on and shows: its id, data and section, and where it is in the program's cells; NULL when it is on nothing. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_stop) const int32_t *argand_kit_web_stop(void)
{
    static int32_t told[7];
    ArgandNodeId node;
    ArgandFocusStop stop;
    ArgandNodeGeometry place;
    if (!web.running || !argand_tree_focus_stop(web.options.tree, &node, &stop) || argand_tree_geometry(web.options.tree, node, &place) != ARGAND_RESULT_OK) return NULL;
    const int32_t now[7] = {stop.id, stop.data, stop.section, place.bounds.origin.x + stop.bounds.origin.x, place.bounds.origin.y + stop.bounds.origin.y,
                            (int32_t)stop.bounds.size.columns, (int32_t)stop.bounds.size.rows};
    memcpy(told, now, sizeof told);
    return told;
}
/* The focus went elsewhere in the page: the next Tab begins at the end it comes from. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_outside) void argand_kit_web_outside(void) { if (web.running) (void)argand_tree_focus_outside(web.options.tree); }

/* Whether the page is to send releases, with the key and the place it sent when the key went down, and to say when it lost
 * the keyboard (argand_kit_web_let_go_keys). */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_key_release) int argand_kit_web_key_release(void) { return web.running && web.options.key_release; }
ARGAND_KIT_WEB_EXPORT(argand_kit_web_let_go_keys) int argand_kit_web_let_go_keys(void)
{
    return web.running ? (int)argand_tree_let_go_keys(web.options.tree, web.now) : ARGAND_RESULT_WRONG_PHASE;
}

/* A key, where it is (ArgandKeyInput.place) and, for a key that types, the text it types. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_key) int argand_kit_web_key(uint32_t key, uint32_t modifiers, uint32_t state, const char *text, size_t length, uint32_t place)
{
    if (state > ARGAND_KEY_RELEASE) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEvent event = {ARGAND_EVENT_KEY, web.now, {.key = {.key = key, .modifiers = modifiers, .state = (ArgandKeyState)state, .place = place}}};
    return dispatch(&event, (ArgandByteView){text, length});
}

ARGAND_KIT_WEB_EXPORT(argand_kit_web_text) int argand_kit_web_text(const char *text, size_t length, int paste)
{
    if (!length) return ARGAND_RESULT_OK;
    const ArgandEvent event = {paste ? ARGAND_EVENT_PASTE : ARGAND_EVENT_TEXT, web.now, {.text = {text, length}}};
    return dispatch(&event, (ArgandByteView){0});
}

/* kind: 0 move, 1 down, 2 up, 3 cancel. finger: the cells one takes, columns above and rows in the low 16 bits; 0 for a mouse. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_pointer) int argand_kit_web_pointer(int kind, int32_t x, int32_t y, uint32_t button, uint32_t pressed, uint32_t modifiers,
                                                                       uint32_t finger)
{
    static const ArgandEventKind kinds[] = {ARGAND_EVENT_POINTER_MOVE, ARGAND_EVENT_POINTER_DOWN, ARGAND_EVENT_POINTER_UP};
    ArgandEvent event = {ARGAND_EVENT_POINTER_CANCEL, web.now, {.pointer_cancel = {1, ARGAND_CANCEL_HOST}}};
    if (kind < 0 || kind > 3) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind < 3) {
        event.kind = kinds[kind];
        event.data.pointer = (ArgandPointerInput){.id = 1, .position = {x, y}, .button = button, .pressed = pressed, .has_position = true, .modifiers = modifiers};
        if (web.running) (void)argand_tree_set_finger_size(web.options.tree, (ArgandCellSize){finger >> 16, finger & 0xffff});
    }
    return dispatch(&event, (ArgandByteView){0});
}

/* Whether each finger is a pointer of its own; the page then says every pointer with argand_kit_web_finger. */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_fingers) int argand_kit_web_fingers(void) { return web.running && web.options.fingers; }

/* As argand_kit_web_pointer, with the finger (0: the mouse or a pen), what it is (ArgandPointerKind), how hard it is pressed
 * (0 to 1), how far it went in cells, and the cells a finger takes (large, as for argand_kit_web_pointer). */
ARGAND_KIT_WEB_EXPORT(argand_kit_web_finger) int argand_kit_web_finger(int kind, int32_t x, int32_t y, uint32_t button, uint32_t pressed, uint32_t modifiers,
                                                                      uint32_t finger, uint32_t device, float pressure, float dx, float dy, uint32_t large)
{
    static const ArgandEventKind kinds[] = {ARGAND_EVENT_POINTER_MOVE, ARGAND_EVENT_POINTER_DOWN, ARGAND_EVENT_POINTER_UP};
    const ArgandPointerId id = (ArgandPointerId)finger + 1;
    ArgandEvent event = {ARGAND_EVENT_POINTER_CANCEL, web.now, {.pointer_cancel = {id, ARGAND_CANCEL_HOST}}};
    if (kind < 0 || kind > 3) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (kind < 3) {
        event.kind = kinds[kind];
        event.data.pointer = (ArgandPointerInput){.id = id, .position = {x, y}, .button = button, .pressed = pressed, .has_position = true, .modifiers = modifiers,
                                                  .kind = (ArgandPointerKind)device, .pressure = pressure, .dx = dx, .dy = dy};
        if (web.running) (void)argand_tree_set_finger_size(web.options.tree, (ArgandCellSize){large >> 16, large & 0xffff});
    }
    return dispatch(&event, (ArgandByteView){0});
}

ARGAND_KIT_WEB_EXPORT(argand_kit_web_wheel) int argand_kit_web_wheel(int32_t x, int32_t y, int32_t dx, int32_t dy, uint32_t modifiers)
{
    const ArgandEvent event = {ARGAND_EVENT_WHEEL, web.now, {.wheel = {.position = {x, y}, .dx = dx, .dy = dy, .modifiers = modifiers}}};
    return dispatch(&event, (ArgandByteView){0});
}
