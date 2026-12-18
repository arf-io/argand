/* Stock prompt materials and the prompt surface (<argand/prompt_material.h>):
 * names resolve and the scene help lists them in order; every material
 * changes cells while it runs and holds still with motion off or reduced;
 * pinned frames hold the integer arithmetic to the same cells everywhere;
 * every member changes the frame and out-of-range members are refused;
 * every formula is replaceable (field, star, hue, a paint as the field,
 * the input row) and a failing hook keeps the last frame; the surface lays
 * out again on resize, takes typing, and gains or loses its row; and the
 * prompt op's look fields draw the same frames as the C calls. */
#include <argand/component.h>
#include <argand/editor.h>
#include <argand/json.h>
#include <argand/prompt_material.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {96, 40};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};

/* ---- frames as cells: first scalar, ink and paper, as the examples dump ---- */

enum { MAX_CELLS = 160 * 60 };
typedef struct Dump { size_t count; uint32_t cell[MAX_CELLS * 3]; } Dump;

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (b[0] < 0x80) return b[0];
    if ((b[0] & 0xe0) == 0xc0 && g.count >= 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if ((b[0] & 0xf0) == 0xe0 && g.count >= 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return 0xfffd;
}
static uint32_t rgb(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

static bool dump_frame(const ArgandFrame *frame, ArgandCellSize size, Dump *out)
{
    out->count = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (!frame || argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return false;
            const bool lead = cell.glyph.count && cell.lead.x == x;
            out->cell[out->count++] = lead ? decode(cell.glyph) : 32;
            out->cell[out->count++] = rgb(lead ? cell.style.foreground : cell.style.background);
            out->cell[out->count++] = rgb(cell.style.background);
        }
    return true;
}
static size_t differ(const Dump *a, const Dump *b)
{
    if (a->count != b->count) return SIZE_MAX;
    size_t n = 0;
    for (size_t i = 0; i < a->count; i += 3) n += memcmp(a->cell + i, b->cell + i, 3 * sizeof(uint32_t)) != 0;
    return n;
}
static uint64_t fnv(const Dump *d)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < d->count; i++)
        for (int k = 0; k < 4; k++) { h ^= (d->cell[i] >> (8 * k)) & 255; h *= 1099511628211ull; }
    return h;
}

/* A surface of a material at the root over an editor holding its text,
 * the caret at the end, published at a time. */
typedef struct Rig { ArgandTree *tree; ArgandEditor *editor; ArgandNodeId surface, row; } Rig;

static ArgandResult rig_open(Rig *rig, const ArgandPromptMaterial *m, ArgandResult (*row)(void *, ArgandPromptOptions *))
{
    memset(rig, 0, sizeof *rig);
    ArgandResult r = argand_tree_create(NULL, &rig->tree);
    if (!r) r = argand_editor_create(NULL, m->text, NULL, &rig->editor);
    if (!r) {
        const ArgandCaret end = {.offset = m->text.count, .affinity = ARGAND_CARET_LEADING};
        r = argand_editor_set_selection(rig->editor, (ArgandEditorSelection){.anchor = end, .active = end});
    }
    const ArgandPromptSurfaceOptions o = {.material = *m, .editor = rig->editor, .keys = NULL, .row = row};
    if (!r) r = argand_prompt_surface_mount(rig->tree, (ArgandNodeId){0}, plain, &o, &rig->surface);
    if (!r) r = argand_prompt_surface_row(rig->tree, rig->surface, &rig->row);
    return r;
}
static void rig_close(Rig *rig)
{
    argand_tree_destroy(rig->tree);
    argand_editor_destroy(rig->editor);
}
static ArgandResult rig_dump(Rig *rig, ArgandCellSize size, ArgandTimeUs t, ArgandMotionPolicy motion, Dump *out)
{
    ArgandResult r = argand_tree_tick(rig->tree, t, motion);
    if (!r) r = argand_tree_publish(rig->tree, size);
    if (!r && !dump_frame(argand_tree_frame(rig->tree), size, out)) r = ARGAND_RESULT_INVALID_ARGUMENT;
    return r;
}
static ArgandResult material_dump(const ArgandPromptMaterial *m, ArgandCellSize size, ArgandTimeUs t, ArgandMotionPolicy motion, Dump *out)
{
    Rig rig;
    ArgandResult r = rig_open(&rig, m, NULL);
    if (!r) r = rig_dump(&rig, size, t, motion, out);
    rig_close(&rig);
    return r;
}

static Dump a, b;

/* ---- names ---- */

static void names(void)
{
    CHECK(argand_prompt_material_count() == 16);
    size_t resolved = 0;
    for (size_t i = 0; i < argand_prompt_material_count(); ++i) {
        ArgandNameInfo info;
        size_t index = SIZE_MAX;
        ArgandPromptMaterial m;
        OK(argand_prompt_material_info(i, &info));
        OK(argand_prompt_material_find(info.name, &index));
        OK(argand_prompt_material_stock(info.name, &m));
        if (index == i && argand_prompt_material_valid(&m) && info.description && strlen(info.description) > 20 && m.text.count) ++resolved;
        for (size_t k = 0; k < i; ++k) {
            ArgandNameInfo other;
            OK(argand_prompt_material_info(k, &other));
            CHECK(strcmp(other.name, info.name));
        }
    }
    CHECK(resolved == 16);
    ArgandNameInfo info;
    ArgandPromptMaterial m;
    size_t index;
    CHECK(argand_prompt_material_info(16, &info) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_prompt_material_find("no-such", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_prompt_material_stock("no-such", &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_prompt_material_stock(NULL, &m) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("prompt look: all %zu names resolve to valid stock records; unknown names are refused\n", resolved);
}

/* ---- runs, stillness and pins ---- */

/* FNV-1a of every material's 96 x 40 frame at 1.6 s under full motion,
 * over (first scalar, ink, paper) per cell as 32-bit little-endian words. */
static const uint64_t PINS[16] = {
    0xff243c91eb24e197ull, 0x841d171c1a8da381ull, 0xf3dee31d41dffcf2ull, 0xa5d344c6176dd68full,
    0x7f18ecf7ef0f53a8ull, 0x05d1c691dc49277cull, 0x89faa5d807540117ull, 0x4b85f4be0ae45dd1ull,
    0x7b7f628a89cad58full, 0x1f52beca7a7772b9ull, 0x257954a9e315a2f1ull, 0xeed460ce8eb9eeb2ull,
    0xae31ea9db292b53full, 0x6c1b359bafde7abcull, 0xcc970583e1ea0eb5ull, 0x22238a96842d6ca1ull,
};

static void runs(void)
{
    size_t moving = 0, still = 0, pinned = 0;
    for (size_t i = 0; i < argand_prompt_material_count(); ++i) {
        ArgandNameInfo info;
        ArgandPromptMaterial m;
        OK(argand_prompt_material_info(i, &info));
        OK(argand_prompt_material_stock(info.name, &m));
        CHECK(!memcmp(m.captions[ARGAND_PROMPT_CAPTION_TITLE].data, "ARGAND / ", 9) && !memcmp(m.captions[ARGAND_PROMPT_CAPTION_HEADING].data, " ARGAND / ", 10));
        OK(material_dump(&m, screen, 0, ARGAND_MOTION_FULL, &a));
        OK(material_dump(&m, screen, 1600000, ARGAND_MOTION_FULL, &b));
        const size_t changed = differ(&a, &b);
        if (changed > 0 && changed != SIZE_MAX) ++moving;
        else fprintf(stderr, "%s: %zu cells change over 1.6 s\n", info.name, changed);
        const uint64_t pin = fnv(&b);
        if (pin == PINS[i]) ++pinned;
        else fprintf(stderr, "%s: frame 0x%016llx, pinned 0x%016llx\n", info.name, (unsigned long long)pin, (unsigned long long)PINS[i]);
        /* Reduced motion and motion off hold every clock at zero: the final
         * state is the frame at time zero. */
        OK(material_dump(&m, screen, 0, ARGAND_MOTION_REDUCED, &a));
        OK(material_dump(&m, screen, 5000000, ARGAND_MOTION_REDUCED, &b));
        size_t held = differ(&a, &b);
        m.motion = false;
        OK(material_dump(&m, screen, 5000000, ARGAND_MOTION_FULL, &b));
        held += differ(&a, &b);
        if (!held) ++still;
        else fprintf(stderr, "%s: %zu cells move with motion held\n", info.name, held);
    }
    CHECK(moving == 16 && still == 16 && pinned == 16);
    printf("prompt look: all 16 change cells while they run (%zu), hold still under reduced motion and with motion off (%zu), "
           "and match their pinned frames (%zu)\n", moving, still, pinned);
}

/* ---- parameters and refusals ---- */

/* One member changed, and one member out of range. */
typedef struct Case { const char *name, *what; void (*change)(ArgandPromptMaterial *); } Case;
#define CHANGE(fn, ...) static void change_##fn(ArgandPromptMaterial *m) { __VA_ARGS__; }
CHANGE(seed, m->seed = 7)
CHANGE(origin, m->origin_x = 9)
CHANGE(effect, m->effect = ARGAND_PATTERN_WAVE)
CHANGE(color, m->color = ARGAND_PATTERN_COLOR_HUE_WHEEL)
CHANGE(pixels, m->pixels = ARGAND_PROMPT_PIXELS_SHADE)
CHANGE(braille, m->pixels = ARGAND_PROMPT_PIXELS_BRAILLE)
CHANGE(layout, m->layout = ARGAND_PROMPT_LAYOUT_RIBBON)
CHANGE(period, m->period_ms = 900)
CHANGE(phase, m->phase = 90)
CHANGE(scale, m->scale = 9)
CHANGE(aspect, m->aspect = 1000)
CHANGE(saturation, m->saturation = 100)
CHANGE(brightness, m->brightness = 900)
CHANGE(grain, m->grain = 400)
CHANGE(palette, { static ArgandRgba own[8]; memcpy(own, m->palette, m->palette_count * sizeof *own); own[1] = (ArgandRgba){200, 40, 40, 255}; m->palette = own; })
CHANGE(bands, m->focus_row = 3)
CHANGE(row_brightness, m->row_brightness = 400)
CHANGE(stars, m->stars = false)
CHANGE(density, m->star_density = 600)
CHANGE(glyphs, { static const uint32_t hash[] = {'#'}; m->star_glyphs = ARGAND_PROMPT_STARS_CUSTOM; m->glyphs = hash; m->glyph_count = 1; })
CHANGE(star_palette, { static ArgandRgba own[8]; memcpy(own, m->star_palette, m->star_palette_count * sizeof *own); own[0] = (ArgandRgba){255, 0, 0, 255}; m->star_palette = own; })
CHANGE(star_floor, m->star_floor = 900)
CHANGE(foreground, m->foreground = (ArgandRgba){255, 255, 0, 255})
CHANGE(base, m->base = (ArgandRgba){0, 0, 80, 255})
CHANGE(hue, m->hue_step = 120)
CHANGE(scrim, m->text_scrim = 900)
CHANGE(cursor, m->cursor = ARGAND_PROMPT_CURSOR_BAR)
CHANGE(border, m->border = ARGAND_BORDER_DOUBLE)
CHANGE(selection, m->selection = 4)
CHANGE(value, m->value = 100)
CHANGE(modal, m->modal = true)
#undef CHANGE
/* A stock material's captions are the library's: a test that changes one copies them first. */
static ArgandByteView *own_captions(ArgandPromptMaterial *m)
{
    static ArgandByteView own[ARGAND_PROMPT_MATERIAL_CAPTIONS];
    for (uint32_t i = 0; i < ARGAND_PROMPT_MATERIAL_CAPTIONS; ++i) own[i] = i < m->caption_count ? m->captions[i] : (ArgandByteView){0};
    m->captions = own;
    m->caption_count = ARGAND_PROMPT_MATERIAL_CAPTIONS;
    return own;
}
#define BAD(fn, ...) static void fn(ArgandPromptMaterial *m) { __VA_ARGS__; }
BAD(b0, m->effect = ARGAND_PATTERN_CONCENTRIC) BAD(b1, m->color = (ArgandPatternColor)3)
BAD(b2, m->pixels = (ArgandPromptMaterialPixels)5) BAD(b3, m->layout = (ArgandPromptMaterialLayout)5)
BAD(b4, m->cursor = (ArgandPromptMaterialCursor)4) BAD(b5, m->star_glyphs = (ArgandPromptMaterialStarGlyphs)5)
BAD(b6, m->border = ARGAND_BORDER_ASCII) BAD(b7, m->period_ms = 0) BAD(b8, m->scale = 0) BAD(b9, m->aspect = 0)
BAD(b10, m->palette_count = 0) BAD(b11, m->palette = NULL) BAD(b12, m->star_palette_count = 0)
BAD(b13, m->row_speed = 0) BAD(b14, m->star_period_ms = 0) BAD(b15, { m->glyph_count = 1; m->glyphs = NULL; }) BAD(b16, m->star_density = 1001)
BAD(b17, m->saturation = -1) BAD(b18, m->brightness = 1001) BAD(b19, m->focus_row = -2) BAD(b20, m->phase = 360001)
BAD(b21, m->origin_x = 1000001) BAD(b22, m->star_duty = 1001) BAD(b23, m->text_scrim = 1001) BAD(b24, m->value = -1)
BAD(b25, m->hue_speed = -360001) BAD(b26, m->star_period_range_ms = 1000001) BAD(b27, m->text = (ArgandByteView){"\xff", 1})
BAD(b28, m->text = (ArgandByteView){NULL, 3}) BAD(b29, m->wave_amplitude = -1)
BAD(b30, own_captions(m)[ARGAND_PROMPT_CAPTION_TITLE] = (ArgandByteView){"\xc3", 1})
BAD(b31, own_captions(m)[ARGAND_PROMPT_CAPTION_MENU + 5] = (ArgandByteView){NULL, 2})
BAD(b32, m->star_palette = NULL) BAD(b33, m->caption_count = ARGAND_PROMPT_MATERIAL_CAPTIONS + 1) BAD(b34, m->captions = NULL)
#undef BAD

static void parameters(void)
{
    static const Case cases[] = {
        {"nebula", "seed", change_seed}, {"nebula", "origin", change_origin}, {"nebula", "effect", change_effect}, {"nebula", "color", change_color},
        {"nebula", "pixels", change_pixels}, {"dusk-plasma", "braille", change_braille}, {"nebula", "layout", change_layout}, {"nebula", "period", change_period},
        {"nebula", "phase", change_phase}, {"nebula", "scale", change_scale}, {"nebula", "aspect", change_aspect}, {"liquid-linen", "saturation", change_saturation},
        {"nebula", "brightness", change_brightness}, {"nebula", "grain", change_grain}, {"liquid-linen", "palette", change_palette},
        {"liquid-linen", "focus row", change_bands}, {"liquid-linen", "row brightness", change_row_brightness}, {"nebula", "stars", change_stars},
        {"nebula", "star density", change_density}, {"nebula", "star glyphs", change_glyphs}, {"black-creme", "star palette", change_star_palette},
        {"black-creme", "star floor", change_star_floor}, {"nebula", "foreground", change_foreground}, {"black-creme", "base", change_base},
        {"quiet-machinery", "hue step", change_hue}, {"liquid-linen", "text scrim", change_scrim}, {"nebula", "cursor", change_cursor},
        {"quiet-machinery", "border", change_border}, {"quiet-machinery", "selection", change_selection}, {"quiet-machinery", "value", change_value},
        {"quiet-machinery", "modal", change_modal},
    };
    size_t changed = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        ArgandPromptMaterial m;
        OK(argand_prompt_material_stock(cases[i].name, &m));
        OK(material_dump(&m, screen, 700000, ARGAND_MOTION_FULL, &a));
        cases[i].change(&m);
        CHECK(argand_prompt_material_valid(&m));
        OK(material_dump(&m, screen, 700000, ARGAND_MOTION_FULL, &b));
        const size_t n = differ(&a, &b);
        if (n > 0 && n != SIZE_MAX) ++changed;
        else fprintf(stderr, "%s: changing %s changes %zu cells\n", cases[i].name, cases[i].what, n);
    }
    CHECK(changed == sizeof cases / sizeof *cases);

    /* Out of range, one member at a time. */
    static void (*const bad[])(ArgandPromptMaterial *) = {b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11, b12, b13, b14,
                                                          b15, b16, b17, b18, b19, b20, b21, b22, b23, b24, b25, b26, b27, b28, b29, b30, b31, b32, b33, b34};
    size_t refused = 0;
    ArgandTree *tree;
    ArgandEditor *editor;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor));
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        ArgandPromptMaterial m;
        ArgandRgba c;
        ArgandPromptMaterialStar s;
        ArgandNodeId node;
        OK(argand_prompt_material_stock("nebula", &m));
        bad[i](&m);
        const ArgandPromptSurfaceOptions o = {.material = m, .editor = editor};
        if (!argand_prompt_material_valid(&m) && argand_prompt_surface_mount(tree, (ArgandNodeId){0}, plain, &o, &node) == ARGAND_RESULT_INVALID_ARGUMENT &&
            argand_prompt_material_field(&m, (ArgandPromptMaterialPoint){screen, 0, 0, 0}, &c) == ARGAND_RESULT_INVALID_ARGUMENT &&
            argand_prompt_material_star(&m, 0, 0, 0, &s) == ARGAND_RESULT_INVALID_ARGUMENT &&
            argand_prompt_material_hue(&m, 0, 0, &c) == ARGAND_RESULT_INVALID_ARGUMENT)
            ++refused;
        else fprintf(stderr, "bad member %zu accepted\n", i);
    }
    CHECK(refused == sizeof bad / sizeof *bad);
    /* An input row needs an editor; the field and scope layouts do not. */
    ArgandPromptMaterial m;
    ArgandNodeId node, row;
    OK(argand_prompt_material_stock("nebula", &m));
    CHECK(argand_prompt_surface_mount(tree, (ArgandNodeId){0}, plain, &(ArgandPromptSurfaceOptions){.material = m}, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_prompt_material_stock("pearl-signal", &m));
    OK(argand_prompt_surface_mount(tree, (ArgandNodeId){0}, plain, &(ArgandPromptSurfaceOptions){.material = m}, &node));
    OK(argand_prompt_surface_row(tree, node, &row));
    CHECK(!row.tree);
    CHECK(argand_prompt_material_hue(&m, 0, (int64_t)1 << 40, &(ArgandRgba){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    /* Every member at either end of its range draws, in every pixel mode
     * and layout, a day into the clock (the sanitizer builds check the
     * arithmetic). */
    size_t extremes = 0;
    for (int end = 0; end < 2; ++end)
        for (int pixels = 0; pixels <= ARGAND_PROMPT_PIXELS_BRAILLE; ++pixels)
            for (int layout = 0; layout <= ARGAND_PROMPT_LAYOUT_SCOPE; ++layout) {
                ArgandPromptMaterial e;
                OK(argand_prompt_material_stock("small-pocket", &e));
                const bool high = end == 1;
                e.effect = (ArgandPattern)(layout % 6); e.color = (ArgandPatternColor)(pixels % 3);
                e.pixels = (ArgandPromptMaterialPixels)pixels; e.layout = (ArgandPromptMaterialLayout)layout;
                e.seed = high ? UINT32_MAX : 0; e.origin_x = e.origin_y = high ? 1000000 : -1000000;
                e.period_ms = high ? 86400000 : 1; e.phase = e.angle = e.base_hue = high ? 360000 : -360000;
                e.scale = high ? 65536 : 1; e.aspect = high ? 100000 : 1; e.wave_amplitude = high ? 100000 : 0;
                /* More colors and glyphs than the 8 and 32 a material once held. */
                static ArgandRgba wide[64];
                static uint32_t marks[40];
                for (int i = 0; i < 64; ++i) wide[i] = (ArgandRgba){(uint8_t)(i * 4), (uint8_t)(255 - i * 4), (uint8_t)(i * 2), 255};
                e.saturation = e.brightness = e.grain = high ? 1000 : 0; e.palette = wide; e.palette_count = high ? 64 : 1;
                e.bands = true; e.focus_row = high ? 1000000 : -1; e.row_speed = high ? 1000000 : 1;
                e.row_saturation = e.row_brightness = high ? 1000 : 0; e.stars = true; e.star_density = 1000;
                e.star_glyphs = ARGAND_PROMPT_STARS_CUSTOM; e.glyph_count = high ? 40 : 0;
                for (int g = 0; g < 40; ++g) marks[g] = high ? 0x10ffffu - (uint32_t)g : (uint32_t)g;
                e.glyphs = marks;
                e.star_period_ms = high ? 1000000 : 1; e.star_period_range_ms = high ? 1000000 : 0;
                e.star_duty = e.star_attack = e.star_floor = e.star_peak = high ? 1000 : 0;
                e.star_palette = wide; e.star_palette_count = high ? 64 : 1; e.hue_step = e.hue_speed = high ? 360000 : -360000;
                e.hue_saturation = e.hue_brightness = e.text_scrim = high ? 1000 : 0; e.value = high ? 1000000 : 0;
                e.selection = high ? UINT32_MAX : 0; e.modal = high;
                CHECK(argand_prompt_material_valid(&e));
                extremes += material_dump(&e, screen, 86399999999ull, ARGAND_MOTION_FULL, &a) == ARGAND_RESULT_OK;
            }
    CHECK(extremes == 2 * 5 * 5);
    printf("prompt look: %zu of %zu members change the frame; %zu of %zu out-of-range members are refused, a row needs an editor, "
           "and %zu frames at the ends of every range draw\n", changed, sizeof cases / sizeof *cases, refused, sizeof bad / sizeof *bad, extremes);
}

/* ---- replaceable formulas ---- */

static ArgandResult red_field(void *user, const ArgandPromptMaterial *m, ArgandPromptMaterialPoint p, ArgandRgba *out)
{
    (void)user; (void)m; (void)p;
    *out = (ArgandRgba){200, 0, 0, 255};
    return ARGAND_RESULT_OK;
}
/* Wraps the stock field: its color with the red channel cleared. */
static ArgandResult wrapped_field(void *user, const ArgandPromptMaterial *m, ArgandPromptMaterialPoint p, ArgandRgba *out)
{
    (void)user;
    ArgandPromptMaterial stock = *m;
    stock.field = (ArgandPromptMaterialFieldHook){0};
    const ArgandResult r = argand_prompt_material_field(&stock, p, out);
    out->red = 0;
    return r;
}
static uint32_t star_scalar;
static ArgandResult every_star(void *user, const ArgandPromptMaterial *m, uint64_t ms, int32_t x, int32_t y, ArgandPromptMaterialStar *out)
{
    (void)user; (void)m; (void)ms; (void)x; (void)y;
    *out = (ArgandPromptMaterialStar){.lit = true, .scalar = star_scalar, .ink = {255, 255, 255, 255}, .amount = 1000};
    return ARGAND_RESULT_OK;
}
static ArgandResult green_hue(void *user, const ArgandPromptMaterial *m, uint64_t ms, int64_t index, ArgandRgba *out)
{
    (void)user; (void)m; (void)ms; (void)index;
    *out = (ArgandRgba){0, 255, 0, 255};
    return ARGAND_RESULT_OK;
}
static bool fail_now;
static ArgandResult failing_field(void *user, const ArgandPromptMaterial *m, ArgandPromptMaterialPoint p, ArgandRgba *out)
{
    (void)user;
    if (fail_now) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPromptMaterial stock = *m;
    stock.field = (ArgandPromptMaterialFieldHook){0};
    return argand_prompt_material_field(&stock, p, out);
}
static ArgandResult hash_caret(void *user, ArgandPromptOptions *o)
{
    (void)user;
    o->caret.glyph = argand_glyph_text("#");
    o->caret.style = NULL;
    o->caret.color = (ArgandRgba){255, 0, 255, 255};
    return ARGAND_RESULT_OK;
}

static ArgandResult hash_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context; (void)keep;
    *out = (ArgandShadeCell){.glyph = {"#", 1}, .columns = 1, .style = {.foreground = {255, 255, 255, 255}, .background = sample->below.style.background}};
    out->style.background.alpha = 255;
    return ARGAND_RESULT_OK;
}

static uint32_t at(const Dump *d, int32_t x, int32_t y, int k) { return d->cell[((size_t)y * screen.columns + (size_t)x) * 3 + (size_t)k]; }

static void hooks(void)
{
    size_t passed = 0;
    ArgandPromptMaterial m;
    /* A field hook replaces the field; the stock field stays callable. */
    OK(argand_prompt_material_stock("dusk-plasma", &m));
    m.field = (ArgandPromptMaterialFieldHook){red_field, NULL};
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &a));
    size_t red = 0;
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; x < (int32_t)screen.columns; ++x) red += at(&a, x, y, 2) == 0xc80000 && at(&a, x, y, 1) == 0xc80000;
    passed += red == screen.columns * screen.rows;
    m.field = (ArgandPromptMaterialFieldHook){wrapped_field, NULL};
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &a));
    size_t cleared = 0;
    for (int32_t y = 0; y < (int32_t)screen.rows; ++y) cleared += (at(&a, 10, y, 2) >> 16) == 0;
    passed += cleared == screen.rows;
    /* A paint is the field, in any pixel mode. */
    const ArgandPaint solid = {.kind = ARGAND_PAINT_SOLID, .content.solid = argand_color_from_rgba((ArgandRgba){10, 120, 200, 255}), .opacity = 1};
    OK(argand_prompt_material_stock("dusk-plasma", &m));
    m.paint = &solid;
    m.pixels = ARGAND_PROMPT_PIXELS_LEFT_HALF;
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &a));
    passed += at(&a, 30, 20, 0) == 0x258c && at(&a, 30, 20, 1) == 0x0a78c8 && at(&a, 30, 20, 2) == 0x0a78c8;
    /* A star hook draws its glyph everywhere; the glyph comes from the SDK's
     * own storage and agrees with argand_glyph_utf8 for every drawable scalar,
     * and anything else draws as '?'. */
    OK(argand_prompt_material_stock("iris", &m));
    m.star = (ArgandPromptMaterialStarHook){every_star, NULL};
    size_t agreed = 0, scalars = 0;
    for (uint32_t s = 32; s <= 0x28ff; ++s) {
        const bool drawable = s <= 126 || (s >= 0x2500 && s <= 0x259f) || s >= 0x2800 || s == 0xb7 || s == 0x2022 || s == 0x207a ||
                              s == 0x2217 || s == 0x2219 || s == 0x22c5 || s == 0x22c6;
        if (!drawable && s != 0x2603 && s != 0x00e9) continue;
        star_scalar = s;
        const ArgandShadeSample sample = {.position = {0, 0}, .size = {1, 1}, .now = 0, .motion = ARGAND_MOTION_FULL};
        ArgandShadeCell cell = {0};
        bool keep = true;
        OK(argand_prompt_material_shade(&m, &sample, &cell, &keep));
        char utf8[4];
        size_t n = s < 0x80 ? 1 : s < 0x800 ? 2 : 3;
        if (n == 1) utf8[0] = (char)s;
        else if (n == 2) { utf8[0] = (char)(0xc0 | s >> 6); utf8[1] = (char)(0x80 | (s & 63)); }
        else { utf8[0] = (char)(0xe0 | s >> 12); utf8[1] = (char)(0x80 | ((s >> 6) & 63)); utf8[2] = (char)(0x80 | (s & 63)); }
        const ArgandGlyph expected = drawable ? argand_glyph_utf8((ArgandByteView){utf8, n}) : argand_glyph_text("?");
        ++scalars;
        agreed += expected.length && cell.glyph.count == expected.length && !memcmp(cell.glyph.data, expected.utf8, expected.length) &&
                  cell.columns == 1;
    }
    passed += agreed == scalars;
    /* A hue hook inks the marks, frames, bars and cursor. */
    OK(argand_prompt_material_stock("pearl-signal", &m));
    m.hue = (ArgandPromptMaterialHueHook){green_hue, NULL};
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &a));
    passed += at(&a, 11, screen.rows - 3, 1) == 0x00ff00;
    /* The row hook changes the input row before it mounts. */
    OK(argand_prompt_material_stock("black-creme", &m));
    Rig rig;
    OK(rig_open(&rig, &m, hash_caret));
    OK(rig_dump(&rig, screen, 400000, ARGAND_MOTION_FULL, &a));
    const int32_t caret_x = 5 + 2 + (int32_t)m.text.count;
    passed += at(&a, caret_x, screen.rows / 2, 0) == '#' && at(&a, caret_x, screen.rows / 2, 1) == 0xff00ff;
    rig_close(&rig);
    /* A failing hook fails the publish and keeps the last frame. */
    OK(argand_prompt_material_stock("nebula", &m));
    m.field = (ArgandPromptMaterialFieldHook){failing_field, NULL};
    fail_now = false;
    OK(rig_open(&rig, &m, NULL));
    OK(rig_dump(&rig, screen, 300000, ARGAND_MOTION_FULL, &a));
    fail_now = true;
    const ArgandResult failed = rig_dump(&rig, screen, 600000, ARGAND_MOTION_FULL, &b);
    dump_frame(argand_tree_frame(rig.tree), screen, &b);
    passed += failed == ARGAND_RESULT_CALLBACK_FAILED && differ(&a, &b) == 0;
    fail_now = false;
    rig_close(&rig);
    /* Captions are the material's: changed, a caption changes its cells;
     * empty, it draws nothing there. */
    OK(argand_prompt_material_stock("black-creme", &m));
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &a));
    const bool stock_title = at(&a, 5, 2, 0) == 'A' && at(&a, 6, 2, 0) == 'R';
    own_captions(&m)[ARGAND_PROMPT_CAPTION_TITLE] = (ArgandByteView){"Q?", 2};
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &b));
    const bool changed_title = at(&b, 5, 2, 0) == 'Q' && differ(&a, &b) > 0;
    own_captions(&m)[ARGAND_PROMPT_CAPTION_TITLE] = (ArgandByteView){0};
    m.stars = false;
    OK(material_dump(&m, screen, 400000, ARGAND_MOTION_FULL, &a));
    passed += stock_title && changed_title && at(&a, 5, 2, 0) == ' ' && at(&a, 10, 2, 0) == ' ';
    /* The graph and wave are public shades: the stock ones as hooks change
     * nothing, and a hook of one's own replaces them. */
    OK(argand_prompt_material_stock("quiet-machinery", &m));
    OK(material_dump(&m, screen, 900000, ARGAND_MOTION_FULL, &a));
    m.graph = (ArgandShadeHook){argand_prompt_material_graph, &m};
    OK(material_dump(&m, screen, 900000, ARGAND_MOTION_FULL, &b));
    size_t same = differ(&a, &b) == 0;
    m.graph = (ArgandShadeHook){hash_shade, NULL};
    OK(material_dump(&m, screen, 900000, ARGAND_MOTION_FULL, &b));
    const bool graph_hooked = at(&b, 40, 20, 0) == '#';
    OK(argand_prompt_material_stock("chromatic-type", &m));
    OK(material_dump(&m, screen, 900000, ARGAND_MOTION_FULL, &a));
    m.wave = (ArgandShadeHook){argand_prompt_material_wave, &m};
    OK(material_dump(&m, screen, 900000, ARGAND_MOTION_FULL, &b));
    same += differ(&a, &b) == 0;
    m.wave = (ArgandShadeHook){hash_shade, NULL};
    OK(material_dump(&m, screen, 900000, ARGAND_MOTION_FULL, &b));
    passed += same == 2 && graph_hooked && at(&b, 10, screen.rows - 6, 0) == '#';
    CHECK(passed == 9);
    printf("prompt look: field, paint, star, hue, row, graph and wave hooks and the captions replace their parts (%zu of 9 checks; %zu glyphs agree with "
           "argand_glyph_utf8), and a failing hook keeps the last frame\n", passed, agreed);
}

/* ---- the surface: resize, typing, rows ---- */

/* The surface keeps its own copy of the material's palettes and glyphs:
 * what the caller does to its lists after the mount changes nothing drawn,
 * and the lists themselves do change the frame. */
static void copies_lists(void)
{
    const ArgandCellSize screen = {60, 16};
    static const ArgandRgba hues[] = {{0x30, 0x20, 0x50, 255}, {0x10, 0x60, 0x60, 255}, {0x70, 0x30, 0x40, 255}};
    static const ArgandRgba stars[] = {{0xff, 0xd0, 0xa0, 255}, {0xa0, 0xd0, 0xff, 255}};
    static const uint32_t glyphs[] = {'*', '+', 0x2726};
    ArgandRgba hue_copy[3], star_copy[2];
    uint32_t glyph_copy[3];
    memcpy(hue_copy, hues, sizeof hues);
    memcpy(star_copy, stars, sizeof stars);
    memcpy(glyph_copy, glyphs, sizeof glyphs);
    ArgandPromptMaterial m;
    OK(argand_prompt_material_stock("black-creme", &m));
    m.palette = hue_copy; m.palette_count = 3; m.star_palette = star_copy; m.star_palette_count = 2;
    m.star_glyphs = ARGAND_PROMPT_STARS_CUSTOM; m.glyphs = glyph_copy; m.glyph_count = 3; m.star_density = 400;
    Rig rig;
    OK(rig_open(&rig, &m, NULL));
    for (int i = 0; i < 3; ++i) { hue_copy[i] = (ArgandRgba){255, 255, 255, 255}; glyph_copy[i] = 'x'; }
    for (int i = 0; i < 2; ++i) star_copy[i] = (ArgandRgba){0, 255, 0, 255};
    OK(rig_dump(&rig, screen, 700000, ARGAND_MOTION_FULL, &a));
    rig_close(&rig);
    m.palette = hues; m.star_palette = stars; m.glyphs = glyphs;
    OK(material_dump(&m, screen, 700000, ARGAND_MOTION_FULL, &b));
    CHECK(!differ(&a, &b));
    m.palette = hue_copy; m.star_palette = star_copy; m.glyphs = glyph_copy;
    OK(material_dump(&m, screen, 700000, ARGAND_MOTION_FULL, &b));
    CHECK(differ(&a, &b) > 0);
    printf("prompt look: the surface keeps its own palettes and glyphs\n");
}

static void surface(void)
{
    size_t passed = 0;
    ArgandPromptMaterial m;
    Rig rig;
    /* The controls layout falls back to the prompt layout below 64 x 26 and
     * lays out again when the node grows. */
    OK(argand_prompt_material_stock("quiet-machinery", &m));
    OK(rig_open(&rig, &m, NULL));
    ArgandNodeGeometry g;
    OK(argand_tree_tick(rig.tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(rig.tree, (ArgandCellSize){60, 20}));
    OK(argand_tree_geometry(rig.tree, rig.row, &g));
    passed += g.bounds.origin.x == 7 && g.bounds.origin.y == 10 && g.bounds.size.columns == 60 - 9;
    OK(argand_tree_publish(rig.tree, (ArgandCellSize){96, 40}));
    OK(argand_tree_geometry(rig.tree, rig.row, &g));
    passed += g.bounds.origin.x == 7 && g.bounds.origin.y == 35 && g.bounds.size.columns == 96 - 12;
    /* Typing into the row draws the text and reports input effects. */
    OK(argand_tree_set_focus(rig.tree, rig.row));
    OK(rig_dump(&rig, screen, 100000, ARGAND_MOTION_FULL, &a));
    ArgandDispatchResult result;
    const ArgandEvent typed = {.kind = ARGAND_EVENT_TEXT, .at = 100000, .data.text = {"!", 1}};
    OK(argand_tree_dispatch(rig.tree, &typed, (ArgandByteView){0}, NULL, &result));
    OK(rig_dump(&rig, screen, 100000, ARGAND_MOTION_FULL, &b));
    ArgandInputEffect records[4];
    size_t count = 0;
    OK(argand_prompt_input_effects(rig.tree, rig.row, records, 4, &count));
    const int32_t x = 7 + (int32_t)m.text.count;
    passed += at(&b, x, 35, 0) == '!' && differ(&a, &b) > 0 && count == 1 && records[0].kind == ARGAND_INPUT_TYPED &&
              records[0].cell.x == x && records[0].cell.y == 35;
    /* The row goes with a layout that has none and returns with one. */
    ArgandPromptSurfaceOptions o = {.material = m, .editor = rig.editor};
    o.material.layout = ARGAND_PROMPT_LAYOUT_SCOPE;
    ArgandNodeId row;
    OK(argand_prompt_surface_set(rig.tree, rig.surface, &o));
    OK(argand_prompt_surface_row(rig.tree, rig.surface, &row));
    OK(rig_dump(&rig, screen, 200000, ARGAND_MOTION_FULL, &a));
    passed += !row.tree;
    o.material.layout = ARGAND_PROMPT_LAYOUT_RIBBON;
    OK(argand_prompt_surface_set(rig.tree, rig.surface, &o));
    OK(argand_prompt_surface_row(rig.tree, rig.surface, &row));
    OK(rig_dump(&rig, screen, 200000, ARGAND_MOTION_FULL, &a));
    passed += row.tree != NULL;
    /* A refused set keeps the surface as it was. */
    o.material.scale = 0;
    CHECK(argand_prompt_surface_set(rig.tree, rig.surface, &o) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(rig_dump(&rig, screen, 200000, ARGAND_MOTION_FULL, &b));
    passed += differ(&a, &b) == 0;
    rig_close(&rig);
    CHECK(passed == 6);
    printf("prompt look: the surface lays out again on resize, takes typing with input effects, and gains and loses its row "
           "(%zu of 6 checks)\n", passed);
}

/* ---- the scene's look fields ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static ArgandScene *scene_of(const char *doc)
{
    ArgandScene *scene;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene)) return NULL;
    if (command(scene, doc)) {
        fprintf(stderr, "scene refused %s: %s\n", doc, argand_scene_error(scene));
        argand_scene_destroy(scene);
        return NULL;
    }
    return scene;
}
static size_t scene_differs(ArgandScene *scene, ArgandTimeUs time, const Dump *c)
{
    const ArgandFrame *view;
    if (!scene || argand_scene_advance(scene, time, ARGAND_MOTION_FULL) || argand_scene_render(scene, screen, &view)) return SIZE_MAX;
    Dump *d = malloc(sizeof *d);
    const size_t n = d && dump_frame(view, screen, d) ? differ(d, c) : SIZE_MAX;
    free(d);
    return n;
}

static void scene_fields(void)
{
    size_t frames = 0, expected = 0;
    const ArgandTimeUs times[] = {300000, 1300000};
    for (size_t i = 0; i < argand_prompt_material_count(); ++i) {
        ArgandNameInfo info;
        ArgandPromptMaterial m;
        OK(argand_prompt_material_info(i, &info));
        OK(argand_prompt_material_stock(info.name, &m));
        char doc[256];
        snprintf(doc, sizeof doc, "{\"op\":\"prompt\",\"id\":\"p\",\"look\":\"%s\"}", info.name);
        ArgandScene *scene = scene_of(doc);
        CHECK(scene != NULL);
        for (size_t t = 0; t < 2; ++t) {
            OK(material_dump(&m, screen, times[t], ARGAND_MOTION_FULL, &a));
            const size_t n = scene_differs(scene, times[t], &a);
            if (n) { ++failures; fprintf(stderr, "scene look %s at %lld: %zu cells differ\n", info.name, (long long)times[t], n); }
            frames += !n;
            expected++;
        }
        argand_scene_destroy(scene);
    }
    /* Options as fields. */
    ArgandPromptMaterial m;
    OK(argand_prompt_material_stock("diagonal-silk", &m));
    m.effect = ARGAND_PATTERN_PLASMA; m.color = ARGAND_PATTERN_COLOR_HUE_WHEEL; m.pixels = ARGAND_PROMPT_PIXELS_BRAILLE;
    m.layout = ARGAND_PROMPT_LAYOUT_CONTROLS; m.seed = 11; m.origin_x = 3; m.origin_y = -2; m.period_ms = 5000; m.phase = 40;
    m.angle = 70; m.scale = 30; m.aspect = 1500; m.wave_amplitude = 900; m.base_hue = 100; m.saturation = 900;
    static const ArgandRgba two[] = {{0x11, 0x22, 0x33, 255}, {0x99, 0x44, 0x22, 255}}, one[] = {{0xff, 0xee, 0xdd, 255}};
    static const uint32_t glyphs[] = {'*', 0x2808};
    m.brightness = 800; m.grain = 30; m.palette_count = 2; m.palette = two; m.bands = true; m.focus_row = 9; m.row_speed = 700; m.row_saturation = 800;
    m.row_brightness = 900; m.stars = true; m.star_density = 90; m.star_glyphs = ARGAND_PROMPT_STARS_CUSTOM;
    m.glyphs = glyphs; m.glyph_count = 2; m.star_period_ms = 900; m.star_period_range_ms = 1200;
    m.star_duty = 700; m.star_attack = 200; m.star_floor = 100; m.star_peak = 900; m.star_palette_count = 1;
    m.star_palette = one; m.foreground = (ArgandRgba){0xee, 0xee, 0xcc, 255};
    m.base = (ArgandRgba){0x08, 0x10, 0x18, 255}; m.hue_step = 15; m.hue_speed = 50; m.hue_saturation = 600;
    m.hue_brightness = 700; m.text_scrim = 300; m.cursor = ARGAND_PROMPT_CURSOR_UNDERLINE; m.border = ARGAND_BORDER_HEAVY;
    m.selection = 5; m.value = 420; m.modal = true;
    static const char *const menu[6] = {"one", "two", "three", "four", "five", "six"};
    ArgandByteView *const captions = own_captions(&m);
    for (int i = 0; i < 6; ++i) captions[ARGAND_PROMPT_CAPTION_MENU + i] = (ArgandByteView){menu[i], strlen(menu[i])};
    captions[ARGAND_PROMPT_CAPTION_HEADING] = (ArgandByteView){" HEADING ", 9};
    captions[ARGAND_PROMPT_CAPTION_CLOSING] = (ArgandByteView){0};
    static const char options[] =
        "{\"op\":\"prompt\",\"id\":\"p\",\"look\":\"diagonal-silk\",\"lookOptions\":{\"effect\":\"plasma\",\"color\":\"hue-wheel\","
        "\"pixels\":\"braille\",\"layout\":\"controls\",\"seed\":11,\"origin\":[3,-2],\"periodMs\":5000,\"phase\":40,\"angle\":70,"
        "\"scale\":30,\"aspect\":1500,\"waveAmplitude\":900,\"baseHue\":100,\"saturation\":900,\"brightness\":800,\"grain\":30,"
        "\"palette\":[\"#112233\",\"#994422\"],\"bands\":true,\"focusRow\":9,\"rowSpeed\":700,\"rowSaturation\":800,"
        "\"rowBrightness\":900,\"stars\":true,\"starDensity\":90,\"starGlyphs\":\"custom\",\"glyphs\":\"*\xe2\xa0\x88\","
        "\"starPeriodMs\":900,\"starPeriodRangeMs\":1200,\"starDuty\":700,\"starAttack\":200,\"starFloor\":100,\"starPeak\":900,"
        "\"starPalette\":[\"#ffeedd\"],\"foreground\":\"#eeeecc\",\"base\":\"#081018\",\"hueStep\":15,\"hueSpeed\":50,"
        "\"hueSaturation\":600,\"hueBrightness\":700,\"textScrim\":300,\"cursor\":\"underline\",\"border\":\"heavy\","
        "\"selection\":5,\"value\":420,\"modal\":true,\"captions\":{\"heading\":\" HEADING \",\"closing\":\"\","
        "\"menu\":[\"one\",\"two\",\"three\",\"four\",\"five\",\"six\"]}}}";
    ArgandScene *scene = scene_of(options);
    CHECK(scene != NULL);
    for (size_t t = 0; t < 2; ++t) {
        OK(material_dump(&m, screen, times[t], ARGAND_MOTION_FULL, &a));
        const size_t n = scene_differs(scene, times[t], &a);
        if (n) { ++failures; fprintf(stderr, "scene lookOptions at %lld: %zu cells differ\n", (long long)times[t], n); }
        frames += !n;
        expected++;
    }
    /* Changing an option updates the surface in place; dropping the look
     * mounts a plain prompt over the same document; a draft reaches a look
     * without an input row. */
    m.value = 900;
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"p\",\"look\":\"diagonal-silk\",\"lookOptions\":{\"value\":900}}"));
    OK(argand_prompt_material_stock("diagonal-silk", &m));
    m.value = 900;
    OK(material_dump(&m, screen, 1400000, ARGAND_MOTION_FULL, &a));
    size_t updates = scene_differs(scene, 1400000, &a) == 0;
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"p\",\"look\":null,\"lookOptions\":null}"));
    const ArgandFrame *view;
    OK(argand_scene_render(scene, screen, &view));
    updates += dump_frame(view, screen, &b) && differ(&a, &b) > 0;
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"p\",\"look\":\"iris\",\"draft\":{\"text\":\"held\",\"caret\":4}}"));
    OK(argand_prompt_material_stock("iris", &m));
    OK(material_dump(&m, screen, 1500000, ARGAND_MOTION_FULL, &a));
    updates += scene_differs(scene, 1500000, &a) == 0;
    argand_scene_destroy(scene);
    /* Focus on a look reaches its input row: typing through the scene draws
     * what typing into the C surface draws. */
    scene = scene_of("{\"op\":\"prompt\",\"id\":\"p\",\"look\":\"black-creme\"}");
    OK(command(scene, "{\"op\":\"focus\",\"id\":\"p\"}"));
    OK(argand_scene_advance(scene, 100000, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, screen, &view));
    const ArgandEvent typed = {.kind = ARGAND_EVENT_TEXT, .at = 100000, .data.text = {"!?", 2}};
    ArgandDispatchResult dispatched;
    OK(argand_scene_dispatch(scene, &typed, (ArgandByteView){0}, NULL, &dispatched));
    OK(argand_prompt_material_stock("black-creme", &m));
    Rig rig;
    OK(rig_open(&rig, &m, NULL));
    OK(rig_dump(&rig, screen, 100000, ARGAND_MOTION_FULL, &a));
    OK(argand_tree_set_focus(rig.tree, rig.row));
    OK(argand_tree_dispatch(rig.tree, &typed, (ArgandByteView){0}, NULL, &dispatched));
    OK(rig_dump(&rig, screen, 250000, ARGAND_MOTION_FULL, &a));
    rig_close(&rig);
    const size_t typed_differ = scene_differs(scene, 250000, &a);
    if (typed_differ || at(&a, 5 + 2 + (int32_t)m.text.count, screen.rows / 2, 0) != '!')
        fprintf(stderr, "typing through focus: %zu cells differ from typing into the C surface\n", typed_differ);
    updates += typed_differ == 0 && at(&a, 5 + 2 + (int32_t)m.text.count, screen.rows / 2, 0) == '!';
    argand_scene_destroy(scene);
    CHECK(updates == 4);
    CHECK(frames == expected);

    /* Refusals, each naming its rule. */
    static const char *const bad[] = {
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"no-such\"}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"lookOptions\":{\"seed\":1}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"prefix\":\"> \"}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"fillPaint\":\"x\"}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"textScrim\":{\"alpha\":0.5}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"scale\":0}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"rowSpeed\":0}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"starDensity\":1001}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"palette\":[]}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"starPalette\":[]}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"starGlyphs\":\"custom\",\"glyphs\":\"ab\\u0007\"}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"layout\":\"sideways\"}}",
        "{\"op\":\"prompt\",\"id\":\"a\",\"look\":\"nebula\",\"lookOptions\":{\"captions\":{\"menu\":[\"only one\"]}}}",
    };
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    size_t refused = 0;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) != ARGAND_RESULT_OK) ++refused;
        else fprintf(stderr, "scene accepted %s\n", bad[i]);
    CHECK(refused == sizeof bad / sizeof *bad);
    /* More colors and glyphs than a material once held (8 and 32) are taken. */
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"wide\",\"look\":\"nebula\",\"lookOptions\":{\"palette\":[\"#102030\",\"#203040\","
                      "\"#304050\",\"#405060\",\"#506070\",\"#607080\",\"#708090\",\"#8090a0\",\"#90a0b0\"],\"starPalette\":[\"#ffffff\","
                      "\"#eeeeee\",\"#dddddd\",\"#cccccc\",\"#bbbbbb\",\"#aaaaaa\",\"#999999\",\"#888888\",\"#777777\"],\"starGlyphs\":\"custom\","
                      "\"glyphs\":\"0123456789012345678901234567890123\"}}"));
    /* The help lists every look, in the SDK's order. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *choices = strstr(text, "\"black-creme\",\"lavender-hush\"");
    CHECK(choices != NULL);
    size_t listed = 0;
    for (size_t i = 0; choices && i < argand_prompt_material_count(); ++i) {
        ArgandNameInfo info;
        OK(argand_prompt_material_info(i, &info));
        const size_t n = strlen(info.name);
        if (choices[0] == '"' && !strncmp(choices + 1, info.name, n) && choices[n + 1] == '"') ++listed;
        choices += n + 2 + (choices[n + 2] == ',');
    }
    CHECK(listed == 16);
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    printf("prompt look: the prompt op's look fields draw the C calls' frames (%zu of %zu), update in place and switch "
           "components and take typing through focus (%zu of 4), refuse %zu of %zu bad documents, and help lists all %zu looks in order\n", frames, expected,
           updates, refused, sizeof bad / sizeof *bad, listed);
}

/* ---- the breathing cursor ---- */

static void breathing(void)
{
    size_t passed = 0;
    ArgandCaretState c = {.now = 0, .motion = ARGAND_MOTION_FULL};
    OK(argand_caret_breathe(NULL, &c));
    passed += c.tint_alpha > .2499999 && c.tint_alpha < .2500001;
    c.now = 1080000;   /* A quarter of 4.32 s: the top of the breath. */
    OK(argand_caret_breathe(NULL, &c));
    passed += c.tint_alpha > .3999999 && c.tint_alpha < .4000001;
    c.motion = ARGAND_MOTION_REDUCED;
    c.tint_alpha = 0;
    OK(argand_caret_breathe(NULL, &c));
    passed += c.tint_alpha == .4;
    const ArgandCaretBreath slow = {.base = .5, .amplitude = .2, .still = .1, .period_us = 8000000};
    c = (ArgandCaretState){.now = 2000000, .motion = ARGAND_MOTION_FULL};
    OK(argand_caret_breathe((void *)&slow, &c));
    passed += c.tint_alpha > .6999999 && c.tint_alpha < .7000001;
    const ArgandCaretBreath zero = {.period_us = 0};
    passed += argand_caret_breathe((void *)&zero, &c) == ARGAND_RESULT_INVALID_ARGUMENT;
    /* From a scene: the stock callback "caret-breathe" draws what the C call does. */
    ArgandScene *scene = scene_of("{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"breathe\",\"fill\":{\"color\":\"#203040\",\"alpha\":1},"
                                  "\"caret\":{\"shape\":\"tint\",\"color\":\"#aaa0a2\",\"style\":\"caret-breathe\"}}");
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_editor_create(NULL, (ArgandByteView){"breathe", 7}, NULL, &editor));
    ArgandPromptOptions o = argand_prompt_options_default();
    o.editor = editor;
    o.keys = argand_editor_stock_keys();
    o.fill = (ArgandTint){.color = {0x20, 0x30, 0x40, 255}, .alpha = 1};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = {0xaa, 0xa0, 0xa2, 255}, .style = argand_caret_breathe};
    OK(argand_prompt_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &o, &node));
    size_t frames = 0;
    for (ArgandTimeUs t = 300000; t <= 2100000; t += 900000) {
        OK(argand_tree_tick(tree, t, ARGAND_MOTION_FULL));
        OK(argand_tree_publish(tree, screen));
        CHECK(dump_frame(argand_tree_frame(tree), screen, &a));
        frames += scene_differs(scene, t, &a) == 0;
    }
    passed += frames == 3;
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    argand_scene_destroy(scene);
    CHECK(passed == 6);
    printf("prompt look: the breathing cursor breathes, holds still, takes its own record, refuses a zero period, and the stock "
           "\"caret-breathe\" callback draws the C call's frames (%zu of 6 checks)\n", passed);
}

int main(void)
{
    names();
    runs();
    parameters();
    hooks();
    surface();
    copies_lists();
    scene_fields();
    breathing();
    if (failures) fprintf(stderr, "prompt look: %d failures\n", failures);
    return failures ? 1 : 0;
}
