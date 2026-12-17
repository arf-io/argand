/* Stage Sheet: 14 stage component kinds, mounted from stock SDK
 * components and described by node fields.
 *
 *   stage_sheet [options] key=value ...      one stage node
 *   stage_sheet [options] --nodes FILE       one node per line, drawn in order
 *
 * Options: --size WxH (80x24), --time MS (0), --times MS,MS,... (one tree
 * ticked through each time in order, each frame dumped to PATH.MS),
 * --background RRGGBB (101319),
 * --base RRGGBB (the state-3 dimming base, the background by default),
 * --palette RRGGBB,... (the material palette for colorAnimation 2 and the
 * pie and donut slices), --dump PATH (x y scalar fg bg per cell).
 *
 * Node keys are the source-stage-component fields: kind, x, y, width,
 * height, state, value, fromValue, changedMs, durationMs, fg, bg,
 * fgOpacity, bgOpacity, style, text (or texthex, UTF-8 in hex), data
 * (comma separated), hueStep, hueSpeed, hueBase, revealMs, hueSaturation,
 * hueBrightness, colorAnimation, glyph and zoom.
 *
 * kind=area and kind=status mirror the area and status commands and
 * mount stock status areas (<argand/notification.h>). An area takes id,
 * parent, x, y (negative counts from the bottom), width, height, padding,
 * margin, border (0 none, 1 rounded, 2 square, 3 double, 4 heavy), alpha,
 * speedX, speedY, fadeMs, gapMs, layout (0 ordered, 1 queue, 2 direct),
 * hideEmpty and material (the default materials 0 to 3). A status
 * takes id, area, text, mode (0 static to 6 vertical-fade, in that
 * order), durationMs, priority, startMs, x, y, key, coalesce, important,
 * dwellPerCharacterMs, minDurationMs, maxDurationMs and postMs, the time
 * the message is posted.
 *
 * kind=material id=K with p.<field> lines defines a pattern material
 * in slot K (the field names: p.kind=plasma, p.periodMs, p.palette as
 * a comma list, ...); a node with materialId=K+1 takes its colors from it.
 * kind=scene with s.<field> lines is the source-stage scene (its config
 * values, palette, starPalette, glyphs, novaGlyphs and events), drawn as a
 * backdrop beneath every node. kind=environment (styleName, stars, bg,
 * sampling, starFar, fov, camera), kind=header, kind=prompt and
 * kind=indicator (x, y, text as the frame sequence, durationMs as the
 * step, material) draw the rest of the screen.
 *
 * Each kind is a stock component: label, panel, rule, item, cursor, wait,
 * progress, digits and plot. The look comes from their options and
 * skins, and from paint hooks that carry the example's formulas: the per-cell
 * hue animations, the reveal, and the cell compositing rule (an
 * opacity mix over the flattened background, a translucent fill that
 * fades the glyph beneath, braille dots that join the dots already in a
 * cell). Values that tween are sampled from <argand/animation.h> on the
 * tree clock and set on the components before each tick.
 */
#include <argand/prompt_material.h>
#include <argand/animation.h>
#include <argand/backdrop.h>
#include <argand/component.h>
#include <argand/controls.h>
#include <argand/layout.h>
#include <argand/material.h>
#include <argand/notification.h>
#include <argand/paint_mix.h>
#include <argand/paint_sample.h>
#include <argand/prompt.h>
#include <argand/plot.h>
#include <argand/present.h>
#include <argand/widgets.h>

#include <argand/pattern_material.h>
#include <argand/stage_look.h>
#include "camera_sky.h"
#include "stage_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT, BOX, RULE, BUTTON, ITEM, CURSOR, PROGRESS, BARS, PIE, DONUT, SCATTER, LINE, DIGITS, EDGE, AREA, STATUS,
       MATERIAL, SCENE, ENVIRONMENT, HEADER, PROMPT, INDICATOR, KIND_COUNT };
static const char *const kind_names[KIND_COUNT] = {
    "text", "box", "rule", "button", "item", "cursor", "progress", "bars", "pie", "donut", "scatter", "line", "digits",
    "edge", "area", "status", "material", "scene", "environment", "header", "prompt", "indicator"};
enum { TEXT_LIMIT = 1024, DATA_LIMIT = 1024, NODE_LIMIT = 2048, INK_LIMIT = 8 * NODE_LIMIT };

typedef struct Node {
    int kind;
    int32_t x, y, w, h, state, value, from, duration, fga, bga, style;
    int32_t hue_step, hue_speed, hue_base, reveal, saturation, brightness, animation, glyph, zoom;
    uint64_t changed;
    uint32_t fg, bg;
    uint32_t text[TEXT_LIMIT];
    size_t text_count;
    int32_t data[DATA_LIMIT];
    size_t data_count;
    /* Areas and status messages, as the commands. */
    int32_t id, parent, padding, margin, border, layout, hide_empty, material, fade, gap;
    double alpha, speed_x, speed_y;
    int32_t area, mode, priority, coalesce, important, dwell, min_ms, max_ms, post;
    bool has_duration;
    uint64_t start;
    char key[64];
    /* Materials: the material command's pattern, and a stage node's materialId. */
    int32_t material_id;
    ArgandPatternMaterial pattern;
    bool has_pattern, scope;
    ArgandPaintTrack alpha_track;
    /* The environment: a style name, star count, sampling and camera. */
    char style_name[24], sampling[16];
    int32_t stars;
    double star_far, fov, camera[6];
    bool has_camera;
} Node;

typedef struct Scene {
    ArgandTree *tree;
    uint32_t columns;
    ArgandNodeId screen;
    uint32_t background, base;
    uint32_t palette[32];
    size_t palette_count;
} Scene;

/* ---- Integer helpers: the pie's angle and the compositor's mixes. ---- */

static int32_t sin_q30[4097];

static void tables(void)
{
    for (int i = 0; i <= 4096; ++i) sin_q30[i] = (int32_t)llround(sin(6.283185307179586 * i / 4096) * 1073741824.0);
}

static int32_t clampi(int32_t n, int32_t lo, int32_t hi) { return n < lo ? lo : n > hi ? hi : n; }
static int32_t modp(int64_t n, int32_t d) { const int64_t r = n % d; return (int32_t)(r < 0 ? r + d : r); }

static int32_t sin1024(int32_t phase)
{
    const int64_t v = (int64_t)sin_q30[modp(phase, 1024) * 4] * 1000;
    return (int32_t)(v >= 0 ? (v + (1LL << 29)) / (1LL << 30) : (v - (1LL << 29)) / (1LL << 30));
}

static uint32_t mix(uint32_t a, uint32_t b, int32_t p)
{
    p = clampi(p, 0, 1000);
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int32_t av = (int32_t)(a >> shift & 255), bv = (int32_t)(b >> shift & 255);
        out |= (uint32_t)(av + (bv - av) * p / 1000) << shift;
    }
    return out;
}

static int32_t smooth(int32_t p) { return (int32_t)((int64_t)p * p * (3000 - 2 * p) / 1000000); }

/* ---- Materials: the pattern materials, as paint data. ----
 * Each material is two ArgandPaint samplers over one pattern record
 * (<argand/pattern_material.h>): the palette at a phase, which
 * colors colorAnimation 2 and pie slices, and the pattern at a screen
 * cell, which replaces the ink and fill of a node that names the material.
 * Slot 16 is the scene's own palette. */
enum { MATERIAL_SLOTS = 16 };
typedef struct Material {
    ArgandPatternMaterial pattern;
    ArgandPaint palette, field;
    bool used;                 /* A pattern is set. */
    ArgandPaintTrack alpha;    /* The material's alpha track; constant one unless set. */
    bool scope;                /* The alpha track steps with the node id. */
} Material;
static Material materials[MATERIAL_SLOTS + 1];

static void material_define(size_t slot, const ArgandPatternMaterial *pattern)
{
    Material *m = &materials[slot];
    if (!pattern) { m->used = false; return; }
    m->pattern = *pattern;
    m->palette = (ArgandPaint){.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
    m->palette.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_palette_paint, .user = &m->pattern};
    m->field = (ArgandPaint){.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
    m->field.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_paint, .user = &m->pattern};
    m->used = true;
}

/* A materialId names slot id - 1; only a slot with a pattern changes the look. */
static const Material *node_material(const Node *n)
{
    return n->material_id >= 1 && n->material_id <= MATERIAL_SLOTS && materials[n->material_id - 1].used ?
           &materials[n->material_id - 1] : NULL;
}

/* The material's alpha at the node, in permille: every opacity the
 * node writes is scaled by it, pattern or not. */
static int32_t material_alpha(const Node *n, ArgandTimeUs now)
{
    if (n->material_id < 1 || n->material_id > MATERIAL_SLOTS) return 1000;
    const Material *m = &materials[n->material_id - 1];
    double value = 1;
    if (argand_paint_track_sample(&m->alpha, now, m->scope ? n->id : 0, &value) != ARGAND_RESULT_OK) return 1000;
    value = value < 0 ? 0 : value > 1 ? 1 : value;
    return (int32_t)(uint32_t)(value * 1000.0);
}

static uint32_t palette_color(const Node *n, int64_t phase)
{
    const Material *m = node_material(n);
    ArgandRgba out = {0};
    argand_paint_sample_index_rgba(&(m ? m : &materials[MATERIAL_SLOTS])->palette, (ArgandPaintSample){0}, (double)phase,
                                   (ArgandRgbaConversion){0}, &out);
    return (uint32_t)out.red << 16 | (uint32_t)out.green << 8 | out.blue;
}

static uint64_t milliseconds(ArgandTimeUs now) { return now / 1000; }
static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* The ink of glyph or dot number index at time t (milliseconds): the SDK's
 * stage ink (<argand/stage_look.h>) for the node's colorAnimation (0
 * solid, 1 hsv, 2 palette, any other oklch), the palette its material's
 * or the scene's, dimmed toward the base in state 3. */
static uint32_t node_color(const Scene *scene, const Node *n, int64_t index, uint64_t t)
{
    const Material *m = node_material(n);
    const ArgandStageInk ink = {.hue = n->animation == 0 ? ARGAND_STAGE_HUE_SOLID : n->animation == 1 || n->animation == 2 ? (ArgandStageHue)n->animation : ARGAND_STAGE_HUE_OKLCH,
                                .color = {(uint8_t)(n->fg >> 16), (uint8_t)(n->fg >> 8), (uint8_t)n->fg, 255},
                                .hue_base = n->hue_base, .hue_step = n->hue_step, .hue_speed = n->hue_speed,
                                .saturation = n->saturation, .brightness = n->brightness,
                                .palette = &(m ? m : &materials[MATERIAL_SLOTS])->palette,
                                .base = {(uint8_t)(scene->base >> 16), (uint8_t)(scene->base >> 8), (uint8_t)scene->base, 255},
                                .dim = n->state == 3};
    ArgandRgba out = {0};
    argand_stage_ink_color(&ink, index, t * 1000, &out);
    return packed(out);
}

static uint64_t age_ms(const Node *n, uint64_t t) { return t >= n->changed ? t - n->changed : 0; }

/* The smoothstep tween in permille: from the SDK's linear progress
 * through the change, truncated the way the integers were. */
static int32_t tween(int32_t from, int32_t to, const Node *n, ArgandTimeUs now)
{
    const ArgandTween line = {.from = 0, .to = 1000, .duration_us = (uint64_t)n->duration * 1000, .delay_us = n->changed * 1000, .easing = ARGAND_LINEAR, .repeat = ARGAND_ONCE};
    ArgandAnimationSample sample;
    if (!n->duration || argand_tween_sample(&line, now, &sample) != ARGAND_OK) return to;
    if (sample.phase == ARGAND_FINISHED) return to;
    const int32_t p = smooth((int32_t)floor(sample.value + 1e-9));
    return (int32_t)((int64_t)from + ((int64_t)to - from) * p / 1000);
}

/* ---- Cell composition: the rule, as a paint hook compositor. ---- */

static ArgandRgba rgba(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 0;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static size_t encode(uint32_t scalar, char *out)
{
    if (scalar < 0x80) { out[0] = (char)scalar; return 1; }
    if (scalar < 0x800) { out[0] = (char)(0xc0 | scalar >> 6); out[1] = (char)(0x80 | (scalar & 63)); return 2; }
    if (scalar < 0x10000) {
        out[0] = (char)(0xe0 | scalar >> 12); out[1] = (char)(0x80 | (scalar >> 6 & 63));
        out[2] = (char)(0x80 | (scalar & 63)); return 3;
    }
    out[0] = (char)(0xf0 | scalar >> 18); out[1] = (char)(0x80 | (scalar >> 12 & 63));
    out[2] = (char)(0x80 | (scalar >> 6 & 63)); out[3] = (char)(0x80 | (scalar & 63)); return 4;
}

static int permitted(uint32_t g)
{
    return (g >= 0x2190 && g <= 0x22ff) || (g >= 0x2500 && g <= 0x25ff) || g == 0x2726 || g == 0x2727 ||
           g == 0x203a || g == 0x2039 || g == 0xd7 || g == 0xb0 || (g >= 32 && g <= 126) ||
           (g >= 0x2800 && g <= 0x28ff) || g == 0xb7 || g == 0x2022 || g == 0x2219 || g == 0x22c5 ||
           g == 0x22c6 || g == 0x207a || g == 0x2217;
}

/* What a glyph hook maps a written glyph to: the glyph or dot index. */
typedef enum Role { ROLE_FILL, ROLE_TEXT, ROLE_BORDER, ROLE_RULE, ROLE_ALONG, ROLE_BAR, ROLE_ITEM, ROLE_CURSOR,
                    ROLE_DOTS, ROLE_DIGITS } Role;

typedef struct Ink {
    const Scene *scene;
    const Node *node;
    Role role;
    int32_t base;            /* Bars: the bar's first index. Text: the first glyph index. */
    bool vertical;
    char glyph[5];           /* Storage for a composed glyph. */
    ArgandCellPoint origin;  /* The component's (0, 0) on the screen, where materials sample. */
} Ink;

static Ink inks[INK_LIMIT];
static size_t ink_count;

static Ink *ink_for(const Scene *scene, const Node *node, Role role, int32_t dx, int32_t dy)
{
    if (ink_count == INK_LIMIT) return NULL;
    inks[ink_count] = (Ink){scene, node, role, 0, false, {0}, {node->x + dx, node->y + dy}};
    return &inks[ink_count++];
}

/* Text index k of the glyph written sequence-th: newlines take an index but no cell. */
static int64_t text_index(const Node *n, uint32_t sequence)
{
    uint32_t seen = 0;
    for (size_t k = 0; k < n->text_count; ++k) {
        if (n->text[k] == '\n') continue;
        if (seen++ == sequence) return (int64_t)k;
    }
    return -1;
}

static int64_t revealed(const Node *n, uint64_t t)
{
    const uint64_t age = age_ms(n, t);
    if (n->reveal > 0 && age / (uint32_t)n->reveal < n->text_count) return (int64_t)(age / (uint32_t)n->reveal);
    return (int64_t)n->text_count;
}

/* A node with a pattern material takes the pattern's color at each of its
 * screen cells, on the frame clock, in place of its own. */
static bool pattern_at(const Ink *ink, ArgandCellPoint lead, ArgandTimeUs now, ArgandMotionPolicy motion, uint32_t *color)
{
    const Material *m = node_material(ink->node);
    if (!m) return false;
    const ArgandMaterialHook sampler = {.origin = ink->origin};
    ArgandRgba out;
    if (argand_material_sample(&sampler, &m->field, lead, now, motion, &out) != ARGAND_RESULT_OK) return false;
    *color = packed(out);
    return true;
}

static ArgandResult stage_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    const Ink *ink = user;
    const Node *n = ink->node;
    const uint64_t t = milliseconds(cell->now);
    const int32_t x = cell->lead.x, y = cell->lead.y, w = n->w, h = n->h;
    int64_t index = 0;
    switch (ink->role) {
    case ROLE_TEXT:
        index = text_index(n, cell->sequence);
        if (index < 0 || index >= revealed(n, t)) *keep = false;
        break;
    case ROLE_ITEM:
        /* The mark is the state glyph and a gap the item never drew;
         * the label follows as text. */
        if (cell->sequence == 1) *keep = false;
        else if (cell->sequence >= 2) {
            index = text_index(n, cell->sequence - 2);
            if (index < 0 || index >= revealed(n, t)) *keep = false;
        }
        break;
    case ROLE_BORDER:
        if (y == 0) index = x == w - 1 ? w : x;
        else if (y == h - 1) index = x == 0 ? h : x == w - 1 ? w + h : w + h + x;
        else index = x == 0 ? y : w + y;
        break;
    case ROLE_RULE: index = ink->vertical ? y : x; break;
    case ROLE_ALONG: index = x; break;
    case ROLE_BAR: index = ink->base + y; break;
    default: break;
    }
    uint32_t color = ink->role == ROLE_DIGITS ? packed(cell->style.foreground) : node_color(ink->scene, n, index, t);
    if (ink->role == ROLE_CURSOR) color = mix(ink->scene->base, color, 400 + argand_stage_pulse(cell->now) * 600 / 1000);
    pattern_at(ink, cell->lead, cell->now, cell->motion, &color);
    cell->style.foreground = rgba(color);
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_segment(void *user, ArgandDigitsSegment segment, ArgandRgba *color)
{
    const Ink *ink = user;
    *color = rgba(node_color(ink->scene, ink->node, (int64_t)segment.slot * 6 + segment.segment,
                             milliseconds(segment.now)));
    return ARGAND_RESULT_OK;
}

static int half_block(uint32_t g) { return g == 0x2580 || g == 0x258c; }

/* The frame keeps an empty cell as an upper half block in its own
 * background color. Glyphs mix over the flattened background by the node
 * opacity, fills fade the glyph beneath toward the new background, and
 * braille dots join the dots already in the cell. */
static ArgandResult stage_blend(void *user, ArgandPaintBlend *cell)
{
    Ink *ink = user;
    const Node *n = ink->node;
    const uint32_t under = cell->beneath_glyph.count ? decode(cell->beneath_glyph) : 0x2580;
    const uint32_t under_bg = packed(cell->beneath.background);
    const uint32_t under_fg = cell->beneath_glyph.count ? packed(cell->beneath.foreground) : under_bg;
    const uint32_t flat = half_block(under) || under == 0x2584 ? mix(under_bg, under_fg, 500) : under_bg;
    uint32_t glyph = under, fg = under_fg, bg = under_bg;
    const int32_t scale = material_alpha(n, cell->now), fga = n->fga * scale / 1000, bga = n->bga * scale / 1000;
    if (cell->fill) {
        uint32_t fill = packed(cell->style.background);
        pattern_at(ink, cell->lead, cell->now, cell->motion, &fill);
        bg = mix(flat, fill, bga);
        fg = mix(under_fg, bg, bga);
        if (n->bga == 1000) glyph = ' ';
    } else if (!n->fga) {
        /* A transparent node writes nothing. */
    } else if (ink->role == ROLE_DOTS) {
        const uint32_t dots = decode(cell->glyph) - 0x2800;
        if (under < 0x2800 || under > 0x28ff) {
            glyph = 0x2800;
            bg = half_block(under) ? mix(under_bg, under_fg, 500) : under_bg;
        }
        glyph |= dots;
        uint32_t color = packed(cell->style.foreground);
        pattern_at(ink, cell->lead, cell->now, cell->motion, &color);
        fg = mix(bg, color, fga);
    } else {
        const uint32_t source = decode(cell->glyph), color = packed(cell->style.foreground);
        const int tint = ink->role == ROLE_CURSOR && n->style % 5 == 0 && under != ' ' && !half_block(under);
        if (tint) {
            const uint32_t base = half_block(under) ? mix(under_bg, under_fg, 500) : under_bg;
            bg = mix(base, node_color(ink->scene, n, 0, milliseconds(cell->now)),
                     400 + argand_stage_pulse(cell->now) / 3);
            pattern_at(ink, cell->lead, cell->now, cell->motion, &bg);
            bg = mix(under_bg, bg, scale);
        } else {
            glyph = permitted(source) ? source : '?';
            fg = mix(flat, color, fga);
            bg = flat;
        }
    }
    /* A half block in its background color is the empty cell. */
    const bool empty = glyph == 0x2580 && fg == bg;
    cell->glyph = empty ? (ArgandByteView){0} : (ArgandByteView){ink->glyph, encode(glyph, ink->glyph)};
    cell->style = (ArgandCellStyle){.foreground = empty ? (ArgandRgba){0} : rgba(fg), .background = rgba(bg)};
    return ARGAND_RESULT_OK;
}

static ArgandResult hook(Scene *scene, ArgandNodeId node, Ink *ink, bool recolor)
{
    if (!ink) return ARGAND_RESULT_ALLOCATION_FAILED;
    const Node *n = ink->node;
    /* Repaint on a cadence whenever a formula here reads the clock. */
    const bool timed = n->animation || ink->role == ROLE_CURSOR || node_material(n) ||
        (n->material_id >= 1 && n->material_id <= MATERIAL_SLOTS) ||
        (n->reveal > 0 && (ink->role == ROLE_TEXT || ink->role == ROLE_ITEM));
    const ArgandPaintHook paint = {.glyph = recolor ? stage_glyph : NULL, .blend = stage_blend,
                                   .user = ink, .repaint_us = timed ? 20000 : 0};
    return argand_tree_set_paint_hook(scene->tree, node, &paint);
}

/* ---- Mounting. ---- */

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};

/* A transparent placement: its one child sits at x, y with size w by h. */
static ArgandResult at(Scene *scene, ArgandNodeId parent, int32_t x, int32_t y, int32_t w, int32_t h, ArgandNodeId *out)
{
    const ArgandBoxItem item = {.columns = {.min = (uint32_t)w, .max = (uint32_t)w, .bounded = true}, .rows = {.min = (uint32_t)h, .max = (uint32_t)h, .bounded = true}, .grow_columns = false, .grow_rows = false};
    /* Padding for a position on the screen, an offset for one before it. */
    const ArgandBoxLayout layout = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = (uint32_t)(x > 0 ? x : 0), .top = (uint32_t)(y > 0 ? y : 0), .right = 0, .bottom = 0}, .gap = 0,
                                    .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START, .fallback = item, .items = NULL, .item_count = 0, .offset = {x < 0 ? x : 0, y < 0 ? y : 0}};
    return argand_box_layout_mount(scene->tree, parent, plain, &layout, out);
}

static ArgandResult label(Scene *scene, ArgandNodeId parent, const Node *n, int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (w < 1 || h < 1 || !n->text_count) return ARGAND_RESULT_OK;
    static char utf8[NODE_LIMIT][4 * TEXT_LIMIT];
    static size_t used;
    if (used == NODE_LIMIT) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *bytes = utf8[used++];
    size_t count = 0;
    for (size_t k = 0; k < n->text_count; ++k) count += encode(n->text[k], bytes + count);
    ArgandNodeId place, node;
    const ArgandLabelOptions options = {.text = {bytes, count}, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_ONE}, .wrap = ARGAND_WRAP_CLUSTER,
        .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_LTR, .tab_stop = 4, .ellipsis = false, .color = {.foreground = rgba(n->fg), .background = {0}}}};
    ArgandResult result = at(scene, parent, x, y, w, h, &place);
    if (result == ARGAND_RESULT_OK) result = argand_label_mount(scene->tree, place, plain, &options, &node);
    return result == ARGAND_RESULT_OK ? hook(scene, node, ink_for(scene, n, ROLE_TEXT, x, y), true) : result;
}

static ArgandResult box(Scene *scene, ArgandNodeId parent, const Node *n)
{
    if (n->w < 2 || n->h < 2) return ARGAND_RESULT_OK;
    static const ArgandBorderStyle styles[4] = {ARGAND_BORDER_ROUNDED, ARGAND_BORDER_SQUARE, ARGAND_BORDER_DOUBLE, ARGAND_BORDER_HEAVY};
    const ArgandPanelOptions options = {.framed = true, .border = {.foreground = rgba(n->fg), .background = {0}},
                                        .glyphs = argand_border_glyphs(styles[n->style % 4])};
    ArgandNodeId place, node;
    ArgandResult result = at(scene, parent, 0, 0, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK) result = argand_panel_mount(scene->tree, place, plain, &options, &node);
    return result == ARGAND_RESULT_OK ? hook(scene, node, ink_for(scene, n, ROLE_BORDER, 0, 0), true) : result;
}

static ArgandResult rule(Scene *scene, ArgandNodeId parent, const Node *n)
{
    static const char *const sets[12] = {"────", "━━━━", "════", "·⋅∙·", "⠁⠈⠐⠂", "▁▂▃▂", "››› ", "▀▄▀▄",
                                         "╴ ╶ ", "╱╲╱╲", " ∙•∙", "○·○·"};
    const int style = n->style % 12;
    const bool vertical = n->h > n->w;
    ArgandGlyph glyphs[4];  /* The rule copies them when it is mounted. */
    ArgandGlyphPattern pattern;
    ArgandResult result = argand_glyph_pattern(vertical && style < 3 ? (style == 0 ? "│" : style == 1 ? "┃" : "║") :
                                               sets[style], 150000, glyphs, 4, &pattern);
    if (result != ARGAND_RESULT_OK) return result;
    pattern.backward = true;
    const ArgandRuleOptions options = {.vertical = vertical, .color = {.foreground = rgba(n->fg), .background = {0}}, .pattern = pattern};
    ArgandNodeId place, node;
    result = at(scene, parent, 0, 0, vertical ? 1 : n->w, vertical ? n->h : 1, &place);
    if (result == ARGAND_RESULT_OK) result = argand_rule_mount(scene->tree, place, plain, options, &node);
    if (result != ARGAND_RESULT_OK) return result;
    Ink *ink = ink_for(scene, n, ROLE_RULE, 0, 0);
    if (ink) ink->vertical = vertical;
    return hook(scene, node, ink, true);
}

static ArgandGlyphRamp progress_ramp(int style)
{
    if (style == 0) return argand_glyph_ramp(ARGAND_RAMP_EIGHTHS_RIGHT);
    /* Nine steps, the first apart: the bar copies them when it is mounted or set. */
    static ArgandGlyph steps[2][9];
    ArgandGlyph *ramp = steps[style == 1 ? 0 : 1];
    ramp[0] = argand_glyph_text(style == 1 ? "─" : "□");
    for (int i = 1; i < 9; ++i) ramp[i] = argand_glyph_text(style == 1 ? "▄" : "■");
    return (ArgandGlyphRamp){ramp, 9};
}

/* Components whose options follow the clock, set again at each frame. */
typedef struct Animated { const Node *node; ArgandNodeId component; int bar; } Animated;
static Animated animated[NODE_LIMIT * 4];
static size_t animated_count;

static ArgandResult animate(Scene *scene, ArgandTimeUs now)
{
    for (size_t i = 0; i < animated_count; ++i) {
        const Animated *a = &animated[i];
        const Node *n = a->node;
        ArgandResult result = ARGAND_RESULT_OK;
        if (n->kind == PROGRESS || n->kind == BARS) {
            ArgandProgressOptions options;
            result = argand_progress_get(scene->tree, a->component, &options);
            if (result != ARGAND_RESULT_OK) return result;
            options.value = (uint32_t)clampi(n->kind == PROGRESS ? tween(n->from, n->value, n, now) :
                                             tween(0, clampi(n->data[a->bar], 0, 1000), n, now), 0, 1000);
            result = argand_progress_set(scene->tree, a->component, options);
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult progress(Scene *scene, ArgandNodeId parent, const Node *n, ArgandNodeId *out)
{
    const ArgandProgressOptions options = {.value = 0, .maximum = 1000, .filled = {.foreground = rgba(n->fg), .background = {0}},
                                           .remaining = {.foreground = rgba(n->fg), .background = {0}}, .ramp = progress_ramp(n->style % 3)};
    ArgandNodeId place;
    ArgandResult result = at(scene, parent, 0, n->h / 2, n->w, 1, &place);
    if (result == ARGAND_RESULT_OK) result = argand_progress_mount(scene->tree, place, plain, options, out);
    if (result == ARGAND_RESULT_OK) animated[animated_count++] = (Animated){n, *out, 0};
    return result == ARGAND_RESULT_OK ? hook(scene, *out, ink_for(scene, n, ROLE_ALONG, 0, n->h / 2), true) : result;
}

static ArgandResult bars(Scene *scene, ArgandNodeId parent, const Node *n)
{
    const int32_t count = (int32_t)n->data_count;
    if (count < 1) return ARGAND_RESULT_OK;
    const int32_t bar = n->w / count > 1 ? n->w / count : 1;
    for (int32_t k = 0; k < count && (int64_t)k * bar < n->w; ++k) {
        const int32_t left = k * bar, right = left + bar - (bar > 2 ? 1 : 0) < n->w ? left + bar - (bar > 2) : n->w;
        const ArgandProgressOptions options = {.maximum = 1000, .filled = {.foreground = rgba(n->fg), .background = {0}},
                                               .remaining = {.foreground = rgba(n->fg), .background = {0}}, .vertical = true, .reversed = true,
                                               .ramp = argand_glyph_ramp(ARGAND_RAMP_EIGHTHS_UP)};
        ArgandNodeId place, node;
        ArgandResult result = at(scene, parent, left, 0, right - left, n->h, &place);
        if (result == ARGAND_RESULT_OK) result = argand_progress_mount(scene->tree, place, plain, options, &node);
        if (result != ARGAND_RESULT_OK) return result;
        animated[animated_count++] = (Animated){n, node, k};
        Ink *ink = ink_for(scene, n, ROLE_BAR, left, 0);
        if (ink) ink->base = k * 5;
        result = hook(scene, node, ink, true);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult item(Scene *scene, ArgandNodeId parent, const Node *n)
{
    static const char *const glyphs[4] = {"○ ", "› ", "▶ ", "× "};
    static char utf8[NODE_LIMIT][4 * TEXT_LIMIT];
    static size_t used;
    if (used == NODE_LIMIT) return ARGAND_RESULT_ALLOCATION_FAILED;
    char *bytes = utf8[used++];
    size_t count = 0;
    for (size_t k = 0; k < n->text_count; ++k) count += encode(n->text[k], bytes + count);
    ArgandControlStyle style = argand_control_style_default();
    style.normal = style.focused = style.engaged = (ArgandCellStyle){.foreground = rgba(n->fg), .background = {0}};
    style.width = (ArgandWidthPolicy){.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_ONE};
    style.wrap = ARGAND_WRAP_CLUSTER;
    style.custom_marks = true;
    style.marks.item_off = style.marks.item_on = argand_mark_text(glyphs[n->state]);
    ArgandNodeId place, node;
    ArgandResult result = at(scene, parent, 0, 0, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK)
        result = argand_item_mount(scene->tree, place, plain, (ArgandByteView){bytes, count}, &style, n->state == 2, &node);
    return result == ARGAND_RESULT_OK ? hook(scene, node, ink_for(scene, n, ROLE_ITEM, 0, 0), true) : result;
}

static ArgandResult cursor(Scene *scene, ArgandNodeId parent, const Node *n)
{
    ArgandNodeId place, node;
    ArgandResult result = at(scene, parent, 0, 0, 1, 1, &place);
    if (result != ARGAND_RESULT_OK) return result;
    const int style = n->style % 5;
    if (!n->glyph && style == 4) {
        /* A dot that steps around the braille cell every 120 ms. */
        ArgandGlyph dots[8];  /* The wait mark copies them when it is mounted. */
        ArgandWaitOptions options = {.style = {.foreground = rgba(n->fg), .background = {0}}, .phase_us = 120000};
        result = argand_glyph_pattern("⠁⠂⠄⠈⠐⠠⡀⢀", 0, dots, 8, &options.frames);
        if (result == ARGAND_RESULT_OK) result = argand_wait_mount(scene->tree, place, plain, options, &node);
    } else {
        static const char *const glyphs[4] = {"█", "▁", "▏", "▸"};
        const ArgandCursorOptions options = {.style = {.foreground = rgba(n->fg), .background = {0}}, .visible = true,
                                             .glyph = n->glyph ? argand_glyph_scalar((uint32_t)n->glyph) :
                                                             argand_glyph_text(glyphs[style])};
        result = argand_cursor_mount(scene->tree, place, plain, options, &node);
    }
    return result == ARGAND_RESULT_OK ? hook(scene, node, ink_for(scene, n, ROLE_CURSOR, 0, 0), true) : result;
}

static ArgandResult digits(Scene *scene, ArgandNodeId parent, const Node *n)
{
    static char text[NODE_LIMIT][40];
    static size_t used;
    if (used == NODE_LIMIT || n->text_count > 40) return ARGAND_RESULT_OUT_OF_RANGE;
    char *bytes = text[used++];
    for (size_t k = 0; k < n->text_count; ++k) bytes[k] = n->text[k] < 128 ? (char)n->text[k] : ' ';
    Ink *ink = ink_for(scene, n, ROLE_DIGITS, 0, 0);
    if (!ink) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandDigitsOptions options = {.foreground = rgba(n->fg), .face = ARGAND_DIGITS_CELLS,
        .ink = {.color = stage_segment, .user = ink, .repaint_us = n->animation ? 20000 : 0}, .text = {bytes, n->text_count},
        .scale = (uint32_t)n->zoom, .cells = argand_stage_digit_face()};
    ArgandNodeId place, node;
    ArgandResult result = at(scene, parent, 0, 0, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK) result = argand_digits_mount(scene->tree, place, plain, &options, &node);
    return result == ARGAND_RESULT_OK ? hook(scene, node, ink, true) : result;
}

/* The braille charts place each dot at its integer sample, on a domain
 * of one unit per sample with both ends on a sample center. */
static ArgandPlotDatum dot(const Node *n, int64_t px, int64_t py, uint32_t color)
{
    return (ArgandPlotDatum){.point = {(double)px, (double)(4 * (int64_t)n->h - 1 - py)}, .color = rgba(color)};
}

/* Pie angle: the first step of the 1024-step sine table at or past the sample's direction. */
static ArgandResult pie_turn(void *user, ArgandPoint offset, double *out)
{
    (void)user;
    const int64_t dx = (int64_t)llround(offset.x), dy = (int64_t)llround(offset.y);
    const int32_t ax = (int32_t)(dx < 0 ? -dx : dx), ay = (int32_t)(dy < 0 ? -dy : dy);
    int32_t lo = 0, hi = 256;
    while (lo < hi) {
        const int32_t m = (lo + hi) / 2;
        if ((int64_t)sin1024(m) * ax < (int64_t)sin1024(m + 256) * ay) lo = m + 1; else hi = m;
    }
    const int32_t angle = !dx && !dy ? 0 : dx >= 0 ? (dy >= 0 ? lo : modp(1024 - lo, 1024)) :
                                                      (dy >= 0 ? 512 - lo : 512 + lo);
    *out = modp(angle + 256, 1024) / 1024.0;
    return ARGAND_RESULT_OK;
}

typedef struct Pie { const Node *node; ArgandNodeId component; ArgandPlotDatum data[DATA_LIMIT]; } Pie;
static Pie pies[64];
static size_t pie_count;

static ArgandResult pie_options(const Pie *pie, ArgandTimeUs now, ArgandPlotOptions *options)
{
    const Node *n = pie->node;
    const int64_t r = (n->w < 2 * (int64_t)n->h ? n->w : 2 * (int64_t)n->h) - 1, r2 = r * r;
    const int64_t inner = r2 / 100 * 38 + (r2 % 100) * 38 / 100;
    const int32_t reveal = tween(0, 1024, n, now);
    *options = (ArgandPlotOptions){0};
    options->kind = n->kind == PIE ? ARGAND_PLOT_PIE : ARGAND_PLOT_DONUT;
    options->data = pie->data;
    options->count = n->data_count;
    options->sample_colors = true;
    options->sampling = ARGAND_GLYPHS_BRAILLE;
    options->average = ARGAND_AVERAGE_LAST;
    /* Integer dot positions, inclusive of the rim, exclusive of the hole. */
    options->radius = sqrt((double)r2 + .5);
    options->center = (ArgandPoint){(n->w + .5) / 2, (2.0 * n->h + .5) / 4};
    options->hole_ratio = inner > 0 ? sqrt(inner - .5) / options->radius : 0;
    if (n->kind == PIE) options->hole_ratio = 0;
    options->visible_degrees = reveal >= 1023 ? 0 : (reveal + .5) * 360 / 1024;
    options->turn = pie_turn;
    return r < 1 || reveal < 0 ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
}

static ArgandResult pie(Scene *scene, ArgandNodeId parent, const Node *n)
{
    if (pie_count == 64) return ARGAND_RESULT_OUT_OF_RANGE;
    Pie *p = &pies[pie_count];
    p->node = n;
    int64_t total = 0;
    for (size_t k = 0; k < n->data_count; ++k) {
        const int32_t weight = n->data[k] > 0 ? n->data[k] : 0;
        total += weight;
        p->data[k] = (ArgandPlotDatum){.point = {(double)k, (double)weight},
                                       .color = rgba(palette_color(n, (int64_t)k * 1024 / (int64_t)n->data_count))};
    }
    const int64_t r = (n->w < 2 * (int64_t)n->h ? n->w : 2 * (int64_t)n->h) - 1;
    if (!total || r < 1) return ARGAND_RESULT_OK;
    ArgandPlotOptions options;
    ArgandResult result = pie_options(p, 0, &options);
    ArgandNodeId place;
    if (result == ARGAND_RESULT_OK) result = at(scene, parent, 0, 0, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK) result = argand_plot_mount(scene->tree, place, plain, &options, &p->component);
    if (result != ARGAND_RESULT_OK) return result;
    ++pie_count;
    return hook(scene, p->component, ink_for(scene, n, ROLE_DOTS, 0, 0), false);
}

static ArgandResult animate_pies(Scene *scene, ArgandTimeUs now)
{
    for (size_t i = 0; i < pie_count; ++i) {
        ArgandPlotOptions options;
        ArgandResult result = pie_options(&pies[i], now, &options);
        if (result == ARGAND_RESULT_OK) result = argand_plot_set(scene->tree, pies[i].component, &options);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

typedef struct Series { const Node *node; ArgandNodeId line, mark; ArgandPlotDatum data[DATA_LIMIT]; } Series;
static Series series[256];
static size_t series_count;

static uint32_t series_color(const Scene *scene, const Node *n, int64_t index, ArgandTimeUs now)
{
    return node_color(scene, n, index, milliseconds(now));
}

/* Data colors follow the hue clock, and the edge marker its path. */
static ArgandResult series_options(const Scene *scene, Series *s, ArgandTimeUs now, bool marker, ArgandPlotOptions *options,
                                   size_t *count)
{
    const Node *n = s->node;
    const int64_t wide = 2 * (int64_t)n->w - 1, tall = 4 * (int64_t)n->h - 1;
    const int32_t *d = n->data;
    size_t m = 0;
    if (marker) {
        const int points = (int)n->data_count / 2;
        const uint64_t t = milliseconds(now);
        const int phase = (int)(t % 2400) * 1000 / 2400;
        int part = phase * (points - 1) / 1000;
        const int local = phase * (points - 1) % 1000;
        if (part >= points - 1) part = points - 2;
        const int a = d[part * 2], b = d[(part + 1) * 2], c = d[part * 2 + 1], e = d[(part + 1) * 2 + 1];
        const int64_t px = (int64_t)(a + (b - a) * local / 1000) * wide / 1000;
        const int64_t py = (int64_t)(c + (e - c) * local / 1000) * tall / 1000;
        s->data[m++] = dot(n, px, py, 0xf2e6d4);
        s->data[m++] = dot(n, px + 1, py, 0xf2e6d4);
    } else if (n->kind == SCATTER) {
        for (size_t k = 0; k + 1 < n->data_count; k += 2)
            s->data[m++] = dot(n, clampi(d[k], 0, 1000) * wide / 1000, (1000 - clampi(d[k + 1], 0, 1000)) * tall / 1000,
                               series_color(scene, n, (int64_t)k * 7, now));
    } else if (n->kind == LINE) {
        const size_t points = n->data_count;
        for (size_t k = 0; k < points; ++k)
            s->data[m++] = dot(n, points == 1 ? 0 : (int64_t)k * wide / (int64_t)(points - 1),
                               (1000 - clampi(d[k], 0, 1000)) * tall / 1000, series_color(scene, n, (int64_t)k * 2, now));
    } else {
        for (size_t k = 0; k < n->data_count / 2; ++k)
            s->data[m++] = dot(n, clampi(d[2 * k], 0, 1000) * wide / 1000, clampi(d[2 * k + 1], 0, 1000) * tall / 1000,
                               series_color(scene, n, (int64_t)k * 2, now));
    }
    *count = m;
    *options = (ArgandPlotOptions){0};
    options->kind = marker || n->kind == SCATTER ? ARGAND_PLOT_SCATTER : ARGAND_PLOT_LINE;
    options->data = s->data;
    options->count = m;
    options->domain = (ArgandPlotBounds){.x = {.min = 0, .max = (double)wide}, .y = {.min = 0, .max = (double)tall}};
    options->sample_colors = true;
    options->sampling = ARGAND_GLYPHS_BRAILLE;
    options->average = ARGAND_AVERAGE_NEWEST;
    options->sample_centers = true;
    options->marker = !marker && n->kind == SCATTER && n->style % 2 ? ARGAND_PLOT_MARK_PLUS : ARGAND_PLOT_MARK_POINT;
    options->line_rule = ARGAND_LINE_CUT_BRESENHAM;
    return ARGAND_RESULT_OK;
}

static ArgandResult plotted(Scene *scene, ArgandNodeId parent, const Node *n)
{
    if (series_count == 256) return ARGAND_RESULT_OUT_OF_RANGE;
    Series *s = &series[series_count];
    *s = (Series){.node = n};
    const bool marker = n->kind == EDGE && n->data_count / 2 >= 2;
    ArgandPlotOptions options;
    size_t count;
    ArgandResult result = series_options(scene, s, 0, false, &options, &count);
    ArgandNodeId place;
    if (result == ARGAND_RESULT_OK && count) result = at(scene, parent, 0, 0, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK && count) result = argand_plot_mount(scene->tree, place, plain, &options, &s->line);
    if (result == ARGAND_RESULT_OK && count) result = hook(scene, s->line, ink_for(scene, n, ROLE_DOTS, 0, 0), false);
    if (result != ARGAND_RESULT_OK || !count) return result;
    ++series_count;
    if (!marker) return ARGAND_RESULT_OK;
    Series *mark = &series[series_count];
    *mark = (Series){.node = n};
    result = series_options(scene, mark, 0, true, &options, &count);
    if (result == ARGAND_RESULT_OK) result = at(scene, parent, 0, 0, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK) result = argand_plot_mount(scene->tree, place, plain, &options, &mark->mark);
    if (result == ARGAND_RESULT_OK) result = hook(scene, mark->mark, ink_for(scene, n, ROLE_DOTS, 0, 0), false);
    if (result == ARGAND_RESULT_OK) ++series_count;
    return result;
}

static ArgandResult animate_series(Scene *scene, ArgandTimeUs now)
{
    for (size_t i = 0; i < series_count; ++i) {
        Series *s = &series[i];
        const bool marker = s->mark.tree != NULL;
        ArgandPlotOptions options;
        size_t count;
        ArgandResult result = series_options(scene, s, now, marker, &options, &count);
        if (result == ARGAND_RESULT_OK) result = argand_plot_set(scene->tree, marker ? s->mark : s->line, &options);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

/* ---- Layout areas and their messages: stock status areas. ---- */

/* The default materials 0 to 3, as material paint: a fixed OKLCH
 * color, converted with the example's rounding. Higher ids fall back
 * to material 0. */
static ArgandRgba material_ink(int32_t material)
{
    const double hue = material == 1 ? 55 : material == 2 ? 190 : 290;
    ArgandPaint paint = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    paint.content.channels = (ArgandPaintChannels){.space = ARGAND_COLOR_OKLCH,
        .channel = {argand_paint_track_constant(.76), argand_paint_track_constant(.08), argand_paint_track_constant(hue),
                    argand_paint_track_constant(0)}};
    ArgandRgba out = {0};
    argand_paint_sample_index_rgba(&paint, (ArgandPaintSample){0}, 0, (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA,
                                   .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16}, &out);
    return out;
}

typedef struct Area { const Node *node; ArgandNodeId status, inside; bool has_inside; } Area;
static Area areas[64];
static size_t area_count;

static Area *area_by_id(int32_t id)
{
    for (size_t i = 0; i < area_count; ++i) if (areas[i].node->id == id) return &areas[i];
    return NULL;
}

/* The area: a 0x122028 fill at its alpha that also tints half-block
 * and braille ink, a frame at 0.7 and text at full coverage in its
 * material color. A child area sits at its offset inside its parent. */
static ArgandResult area(Scene *scene, const Node *n, int32_t screen_rows)
{
    static const ArgandBorderStyle styles[5] = {ARGAND_BORDER_ROUNDED, ARGAND_BORDER_ROUNDED, ARGAND_BORDER_SQUARE, ARGAND_BORDER_DOUBLE,
                                                ARGAND_BORDER_HEAVY};
    if (area_count == 64) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandNodeId parent = scene->screen;
    if (n->parent) {
        Area *outer = area_by_id(n->parent);
        if (!outer) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (!outer->has_inside) {
            const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {0}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                .fallback = {.columns = {.min = 0, .max = UINT32_MAX, .bounded = false}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}, .grow_columns = true, .grow_rows = true}, .items = NULL, .item_count = 0, .offset = {0, 0}};
            const ArgandResult result = argand_box_layout_mount(scene->tree, outer->status, plain, &stack, &outer->inside);
            if (result != ARGAND_RESULT_OK) return result;
            outer->has_inside = true;
        }
        parent = outer->inside;
    }
    const ArgandRgba ink = material_ink(n->material);
    ArgandStatusAreaOptions o = {0};
    o.fill = (ArgandTint){.color = rgba(0x122028), .alpha = n->alpha};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.framed = n->border != 0;
    o.border = argand_border_glyphs(styles[n->border]);
    o.border_ink = (ArgandTint){.color = ink, .alpha = .7};
    o.padding = (uint32_t)n->padding;
    o.margin = (uint32_t)n->margin;
    o.layout = (ArgandStatusLayout)n->layout;
    o.speed_x = n->speed_x;
    o.speed_y = n->speed_y;
    o.fade_us = (ArgandTimeUs)n->fade * 1000;
    o.gap_us = (ArgandTimeUs)n->gap * 1000;
    o.hide_empty = n->hide_empty;
    o.text = (ArgandTint){.color = ink, .alpha = 1};
    Area *a = &areas[area_count];
    *a = (Area){.node = n};
    ArgandNodeId place;
    const int32_t y = !n->parent && n->y < 0 ? screen_rows + n->y : n->y;
    ArgandResult result = at(scene, parent, n->x, y, n->w, n->h, &place);
    if (result == ARGAND_RESULT_OK) result = argand_status_area_mount(scene->tree, place, plain, &o, &a->status);
    if (result == ARGAND_RESULT_OK) ++area_count;
    return result;
}

/* Messages post on the clock, as the status command did. */
typedef struct Post { const Node *node; char text[4 * TEXT_LIMIT]; size_t bytes; bool done; } Post;
static Post posts[256];
static size_t post_count;

static ArgandResult post(Scene *scene, Post *p)
{
    const Node *n = p->node;
    Area *a = area_by_id(n->area);
    if (!a) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandStatusMessage m = {.text = {p->text, p->bytes}, .key = {n->key, strlen(n->key)}, .mode = (ArgandStatusMode)n->mode,
                             .priority = (uint32_t)n->priority, .ready_us = n->start * 1000,
                             .duration_us = n->has_duration ? (ArgandTimeUs)n->duration * 1000 : (n->dwell ? 0 : 6000000),
                             .position = {n->x, n->y}, .coalesce = (ArgandStatusCoalesce)n->coalesce,
                             .important = n->important != 0};
    if (n->dwell) {
        m.dwell_per_cluster_us = (ArgandTimeUs)n->dwell * 1000;
        m.min_duration_us = (ArgandTimeUs)(n->min_ms ? n->min_ms : 1000) * 1000;
        m.max_duration_us = (ArgandTimeUs)(n->max_ms ? n->max_ms : 60000) * 1000;
    }
    p->done = true;
    return argand_status_post(scene->tree, a->status, &m, NULL);
}

/* Post every message due by now, ticking the tree to each post time. */
static ArgandResult post_due(Scene *scene, ArgandTimeUs now, ArgandCellSize screen)
{
    for (size_t i = 0; i < post_count; ++i) {
        Post *p = &posts[i];
        const ArgandTimeUs at = (ArgandTimeUs)p->node->post * 1000;
        if (p->done || at > now) continue;
        ArgandResult result = argand_tree_tick(scene->tree, at, ARGAND_MOTION_FULL);
        if (result == ARGAND_RESULT_OK) result = argand_tree_publish(scene->tree, screen);
        if (result == ARGAND_RESULT_OK) result = post(scene, p);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult status(const Node *n)
{
    if (post_count == 256) return ARGAND_RESULT_OUT_OF_RANGE;
    Post *p = &posts[post_count++];
    p->node = n;
    p->bytes = 0;
    for (size_t k = 0; k < n->text_count; ++k) p->bytes += encode(n->text[k], p->text + p->bytes);
    return ARGAND_RESULT_OK;
}

static ArgandRgba material_ink(int32_t material);

/* ---- The screen around the nodes: sky, header, prompt, indicators. ---- */

/* The environment, as the camera-sky example builds it, mounted as a backdrop. */
static ArgandResult environment(Scene *scene, const Node *n, ArgandCellSize screen)
{
    SkyOptions o = {.kind = SKY_ENVIRONMENT, .size = screen, .seed = 2030, .background = n->bg,
                    .sampling = ARGAND_GLYPHS_HYBRID, .stars = (unsigned)n->stars, .star_far = n->star_far ? n->star_far : 150,
                    .camera = {.position = {0, 10, 48}, .yaw = 0, .pitch = -8, .roll = 0}, .fov = n->fov ? n->fov : 65, .near_depth = .15,
                    .far_depth = 500, .sky_density = 9, .sky_radius = 280, .sky_exposure = 6500, .trail_ms = 100,
                    .text_lightness = .83, .text_chroma = .1};
    if ((o.style = camera_sky_style(n->style_name)) < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (n->sampling[0] && argand_glyph_style_parse(n->sampling, &o.sampling) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (n->has_camera) o.camera = (ArgandCameraPose){.position = {n->camera[0], n->camera[1], n->camera[2]}, .yaw = n->camera[3], .pitch = n->camera[4],
                                                     .roll = n->camera[5]};
    o.viewport = (ArgandCellSize){screen.columns, screen.rows > 4 ? screen.rows - 4 : 1};
    o.previous = o.camera;
    static ArgandBackdropView view;
    Sky *sky;
    if (!camera_sky_scene(&o, &view, &sky)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t count;
    const ArgandBackdropLayer *layers = camera_sky_layers(sky, &count);
    const ArgandBackdropOptions options = {.layers = layers, .count = count, .view = view, .repaint_us = 1000};
    ArgandNodeId node;
    return argand_backdrop_mount(scene->tree, scene->screen, plain, &options, &node);
}

/* The header bar: a label over a 0.9 mix of 0x0b1118 on row 0, which
 * also shades half-block and braille ink beneath. */
static ArgandResult header_fill(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user;
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, rgba(0x0b1118), .9,
                                 &(ArgandMixOptions){.ink = ARGAND_MIX_INK_TINTED});
}

/* Header text replaces the glyph beneath and folds that glyph's coverage
 * into the background first, as argand_paint_mix_glyph does. */
static ArgandResult header_glyph(void *user, ArgandPaintBlend *cell)
{
    (void)user;
    if (cell->fill) return ARGAND_RESULT_OK;
    const ArgandGlyphInk beneath = argand_glyph_ink(cell->beneath_glyph);
    const ArgandRgba background = cell->beneath_glyph.count ?
        argand_rgba_mix(cell->beneath.background, cell->beneath.foreground, beneath.coverage, NULL) : cell->beneath.background;
    cell->style = (ArgandCellStyle){.foreground = cell->style.foreground, .background = background};
    return ARGAND_RESULT_OK;
}

static ArgandResult header(Scene *scene, ArgandCellSize screen)
{
    static const ArgandPaintHook fill = {.before = header_fill};
    static const ArgandPaintHook fold = {.blend = header_glyph};
    static const char wide[] = "ARGAND | F1 Help | F6 Reader", narrow[] = "ARGAND | F1 help";
    const bool small = screen.columns < 60;
    const ArgandLabelOptions text = {.text = {small ? narrow : wide, small ? sizeof(narrow) - 1 : sizeof(wide) - 1},
                                     .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_ALIGN_START, .direction = ARGAND_DIRECTION_AUTO, .tab_stop = 4,
                                  .ellipsis = false, .color = {.foreground = rgba(0xbcc3bb), .background = {0}}}};
    const ArgandBoxLayout inset = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 1, .top = 0, .right = 1, .bottom = 0}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                   .fallback = {.columns = {.min = 0, .max = screen.columns - 2, .bounded = true}, .rows = {.min = 1, .max = 1, .bounded = true}, .grow_columns = true, .grow_rows = false}, .items = NULL, .item_count = 0, .offset = {0, 0}};
    ArgandNodeId band, inner, label;
    ArgandResult result = at(scene, scene->screen, 0, 0, (int32_t)screen.columns, 1, &band);
    if (result == ARGAND_RESULT_OK) result = argand_box_layout_mount(scene->tree, band, plain, &inset, &inner);
    if (result == ARGAND_RESULT_OK) result = argand_tree_set_paint_hook(scene->tree, inner, &fill);
    if (result == ARGAND_RESULT_OK) result = argand_label_mount(scene->tree, inner, plain, &text, &label);
    return result == ARGAND_RESULT_OK ? argand_tree_set_paint_hook(scene->tree, label, &fold) : result;
}

static ArgandNodeId focus;

/* The empty compact prompt, two rows above the bottom. Its caret breathes
 * 0xaaa0a2 into the background with the SDK's argand_caret_breathe. */
static ArgandResult prompt(Scene *scene, ArgandCellSize screen)
{
    static ArgandEditor *editor;
    ArgandResult result = editor ? ARGAND_RESULT_OK : argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor);
    if (result != ARGAND_RESULT_OK) return result;
    static ArgandPromptOptions o;
    o = argand_prompt_options_default();
    o.editor = editor;
    o.flow = ARGAND_PROMPT_MARQUEE;
    o.insets = (ArgandBoxInsets){.left = 2, .top = 0, .right = 1, .bottom = 0};
    o.fill = (ArgandTint){.color = rgba(0x0b121b), .alpha = .22};
    o.fill_mix.ink = ARGAND_MIX_INK_TINTED;
    o.text = (ArgandTint){.color = rgba(0xe4dacc), .alpha = 1};
    o.selection = (ArgandTint){.color = rgba(0x43637f), .alpha = .8};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = rgba(0xaaa0a2), .style = argand_caret_breathe};
    o.min_rows = 1;
    o.max_rows = 8 < screen.rows - 5 ? 8 : screen.rows - 5;
    static ArgandPromptLabel chevron;   /* The prompt copies it; set_prompt may read it again. */
    chevron = (ArgandPromptLabel){.text = {">", 1}, .anchor = ARGAND_PROMPT_TOP_LEFT, .max_columns = 1,
                                  .ink = {.color = rgba(0xbbd7c5), .alpha = 1}, .above = true};
    o.labels = &chevron;
    o.label_count = 1;
    o.repaint_us = ARGAND_FRAME_US;
    const ArgandBoxLayout bottom = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 0, .top = 0, .right = 0, .bottom = 2}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_END,
                                    .fallback = {.columns = {.min = screen.columns, .max = screen.columns, .bounded = true}, .rows = {.min = 0, .max = 0, .bounded = false}, .grow_columns = false, .grow_rows = false}, .items = NULL, .item_count = 0, .offset = {0, 0}};
    ArgandNodeId slot, node;
    result = argand_box_layout_mount(scene->tree, scene->screen, plain, &bottom, &slot);
    if (result == ARGAND_RESULT_OK) result = argand_prompt_mount(scene->tree, slot, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &o, &node);
    if (result == ARGAND_RESULT_OK) focus = node;  /* Focused once published: the prompt always has the caret. */
    return result;
}

/* A wait indicator: its frame sequence, mixed over the cell. */
static ArgandResult indicator(Scene *scene, const Node *n)
{
    static char text[64][4 * 64];
    static size_t used;
    if (used == 64) return ARGAND_RESULT_OUT_OF_RANGE;
    char *bytes = text[used++];
    size_t count = 0;
    for (size_t k = 0; k < n->text_count && k < 64; ++k) count += encode(n->text[k], bytes + count);
    const ArgandWaitOptions o = {.phase_us = (ArgandTimeUs)n->duration * 1000, .sequence = {bytes, count},
                                 .ink = material_ink(n->material), .ink_alpha = 1};
    ArgandNodeId place, node;
    ArgandResult result = at(scene, scene->screen, n->x, n->y, 1, 1, &place);
    return result == ARGAND_RESULT_OK ? argand_wait_mount(scene->tree, place, plain, o, &node) : result;
}

static ArgandResult mount(Scene *scene, const Node *n, int32_t screen_rows)
{
    const ArgandCellSize screen = {scene->columns, (uint32_t)screen_rows};
    if (n->kind == ENVIRONMENT) return environment(scene, n, screen);
    if (n->kind == HEADER) return header(scene, screen);
    if (n->kind == PROMPT) return prompt(scene, screen);
    if (n->kind == INDICATOR) return indicator(scene, n);
    if (n->kind == AREA) return area(scene, n, screen_rows);
    if (n->kind == STATUS) return status(n);
    if (n->kind == SCENE) return ARGAND_RESULT_OK;
    if (n->kind == MATERIAL) {
        if (n->id < 0 || n->id >= MATERIAL_SLOTS) return ARGAND_RESULT_INVALID_ARGUMENT;
        material_define((size_t)n->id, n->has_pattern ? &n->pattern : NULL);
        materials[n->id].alpha = n->alpha_track;
        materials[n->id].scope = n->scope;
        return ARGAND_RESULT_OK;
    }
    ArgandNodeId place, slot;
    ArgandResult result = at(scene, scene->screen, n->x, n->y, n->w, n->h, &place);
    if (result != ARGAND_RESULT_OK) return result;
    /* The slot fills the node with its background; the fill opacity is
     * the compositor's, so a zero opacity paints nothing. */
    const ArgandPanelOptions fill = {.fill = n->bga ? rgba(n->bg) : (ArgandRgba){0}};
    result = argand_panel_mount(scene->tree, place, plain, &fill, &slot);
    if (result == ARGAND_RESULT_OK) result = hook(scene, slot, ink_for(scene, n, ROLE_FILL, 0, 0), false);
    ArgandNodeId body;
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {0}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
        .fallback = {.columns = {.min = (uint32_t)n->w, .max = (uint32_t)n->w, .bounded = true}, .rows = {.min = (uint32_t)n->h, .max = (uint32_t)n->h, .bounded = true}, .grow_columns = false, .grow_rows = false}, .items = NULL, .item_count = 0, .offset = {0, 0}};
    if (result == ARGAND_RESULT_OK) result = argand_box_layout_mount(scene->tree, slot, plain, &stack, &body);
    if (result != ARGAND_RESULT_OK) return result;
    switch (n->kind) {
    case TEXT: return label(scene, body, n, 0, 0, n->w, n->h);
    case BOX:
        result = box(scene, body, n);
        return result == ARGAND_RESULT_OK ? label(scene, body, n, 2, 0, n->w - 2, n->h) : result;
    case BUTTON: {
        result = box(scene, body, n);
        const int32_t tx = (int64_t)n->text_count < n->w - 2 ? (n->w - (int32_t)n->text_count) / 2 : 2;
        return result == ARGAND_RESULT_OK ? label(scene, body, n, tx, n->h / 2, n->w - tx, n->h - n->h / 2) : result;
    }
    case RULE: return rule(scene, body, n);
    case ITEM: return item(scene, body, n);
    case CURSOR: return cursor(scene, body, n);
    case PROGRESS: { ArgandNodeId node; return progress(scene, body, n, &node); }
    case BARS: return bars(scene, body, n);
    case PIE: case DONUT: return pie(scene, body, n);
    case DIGITS: return digits(scene, body, n);
    default: return plotted(scene, body, n);
    }
}

/* ---- Input. ---- */

static int hex(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                               c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

static size_t utf8_scalars(const unsigned char *s, size_t count, uint32_t *out, size_t limit)
{
    size_t n = 0;
    for (size_t i = 0; i < count && n < limit;) {
        const unsigned char b = s[i];
        const size_t len = b < 0x80 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4;
        if (i + len > count) break;
        out[n++] = decode((ArgandByteView){(const char *)s + i, len});
        i += len;
    }
    return n;
}

/* One field of a material pattern, under its name. */
static int pattern_field(ArgandPatternMaterial *c, const char *name, size_t key, const char *value)
{
    static const char *const kinds[] = {"solid", "linear", "diagonal", "wave", "rotating-linear", "plasma",
                                        "concentric", "moire", "aurora", "interference", "chevrons", "diamond"};
#define PIS(field) (key == sizeof(field) - 1 && !strncmp(name, field, key))
    if (PIS("kind")) {
        for (uint32_t i = 0; i < 12; ++i) if (!strcmp(value, kinds[i])) { c->kind = (ArgandPattern)i; return 1; }
        return 0;
    }
    if (PIS("palette")) {
        /* The material borrows its palette: one pool for the program's materials. */
        static ArgandRgba pool[4096];
        static size_t used;
        ArgandRgba *colors = pool + used;
        uint32_t n = 0;
        for (const char *p = value; *p && used + n < sizeof pool / sizeof *pool;) {
            char *end;
            colors[n++] = rgba((uint32_t)strtoul(p, &end, 10));
            p = *end == ',' ? end + 1 : end;
        }
        used += n;
        c->palette = colors;
        c->palette_count = n;
        return n > 0;
    }
    const long long v = strtoll(value, NULL, 10);
    struct { const char *name; int32_t *s; uint32_t *u; } fields[] = {
        {"focusXQ8", &c->focus_x, NULL}, {"focusYQ8", &c->focus_y, NULL},
        {"periodMs", NULL, &c->period_ms}, {"saturationMilli", &c->saturation, NULL},
        {"brightnessMilli", &c->brightness, NULL}, {"speedFalloffMilli", &c->speed_falloff, NULL},
        {"saturationFalloffMilli", &c->saturation_falloff, NULL},
        {"brightnessFalloffMilli", &c->brightness_falloff, NULL}, {"cellAspectMilli", &c->aspect, NULL},
        {"scaleQ8", &c->scale, NULL}, {"angleMilliDegrees", &c->angle, NULL},
        {"pivotXQ8", &c->pivot_x, NULL}, {"pivotYQ8", &c->pivot_y, NULL},
        {"rotationPeriodMs", NULL, &c->rotation_period_ms},
        {"swingMilliDegrees", &c->swing, NULL}, {"phase1024", &c->phase, NULL},
        {"hueOffsetDegrees", &c->hue_offset, NULL},
        {"originXCells", &c->origin_x, NULL}, {"originYCells", &c->origin_y, NULL},
        {"waveAmplitudeMilli", &c->wave_amplitude, NULL}};
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); ++i)
        if (key == strlen(fields[i].name) && !strncmp(name, fields[i].name, key)) {
            if (fields[i].s) *fields[i].s = (int32_t)v; else *fields[i].u = (uint32_t)v;
            return 1;
        }
    if (PIS("focusMode")) { c->focus = (ArgandPatternFocus)v; return 1; }
    if (PIS("rotationMode")) { c->rotation = (ArgandPatternTurn)v; return 1; }
    if (PIS("gradientWrap")) { c->wrap = (ArgandPatternWrap)v; return 1; }
    if (PIS("colorMode")) { c->color = (ArgandPatternColor)v; return 1; }
    if (PIS("baseRgb")) { c->base = rgba((uint32_t)v); return 1; }
    if (PIS("interpolation")) { c->smooth = v != 0; return 1; }
    if (PIS("motion")) { c->motion = v != 0; return 1; }
    if (PIS("reverse")) { c->reverse = v != 0; return 1; }
#undef PIS
    return 0;
}

/* The source-stage scene, when a scene line names one. */
static StageScene stage_scene;
static bool scene_used;

/* One field of a track, under its name; boundary and easing by name. */
static int track_field(ArgandPaintTrack *t, const char *name, size_t key, const char *value)
{
    static const char *const boundaries[] = {"clamp", "loop", "reverse", "random", "smooth-random"};
    static const char *const easings[] = {"linear", "ease-in", "ease-out", "smooth", "smoother", "sine", "step"};
    static const ArgandEasing sdk_easing[] = {ARGAND_LINEAR, ARGAND_EASE_IN, ARGAND_EASE_OUT, ARGAND_SMOOTH, ARGAND_SMOOTHER, ARGAND_SINE, ARGAND_STEP_END};
#define TIS(field) (key == sizeof(field) - 1 && !strncmp(name, field, key))
    if (TIS("boundary")) {
        for (int i = 0; i < 5; ++i) if (!strcmp(value, boundaries[i])) { t->boundary = (ArgandPaintBoundary)i; return 1; }
        return 0;
    }
    if (TIS("easing")) {
        for (int i = 0; i < 7; ++i) if (!strcmp(value, easings[i])) { t->easing = sdk_easing[i]; return 1; }
        return 0;
    }
    if (TIS("periodMs")) { t->period_us = (ArgandTimeUs)(strtod(value, NULL) * 1000); return 1; }
    if (TIS("seed")) { t->seed = (uint32_t)strtoul(value, NULL, 10); return 1; }
    double *fields[] = {&t->initial, &t->rate, &t->minimum, &t->maximum, &t->step};
    static const char *const names[] = {"initial", "rate", "min", "max", "step"};
    for (int i = 0; i < 5; ++i)
        if (key == strlen(names[i]) && !strncmp(name, names[i], key)) { *fields[i] = strtod(value, NULL); return 1; }
#undef TIS
    return 0;
}

static int node_field(Node *n, const char *token)
{
    const char *eq = strchr(token, '=');
    if (!eq) return 0;
    const size_t key = (size_t)(eq - token);
    const char *value = eq + 1;
#define IS(name) (key == sizeof(name) - 1 && !strncmp(token, name, key))
    if (IS("kind")) {
        for (int i = 0; i < KIND_COUNT; ++i) if (!strcmp(value, kind_names[i])) { n->kind = i; return 1; }
        return 0;
    }
    if (key > 2 && !strncmp(token, "p.", 2)) {
        n->has_pattern = true;
        return pattern_field(&n->pattern, token + 2, key - 2, value);
    }
    if (key > 2 && !strncmp(token, "a.", 2)) return track_field(&n->alpha_track, token + 2, key - 2, value);
    if (IS("scope")) { n->scope = strtol(value, NULL, 10) != 0; return 1; }
    if (key > 2 && !strncmp(token, "s.", 2)) {
        scene_used = true;
        return stage_scene_field(&stage_scene, token + 2, key - 2, value);
    }
    if (IS("text")) {
        n->text_count = utf8_scalars((const unsigned char *)value, strlen(value), n->text, TEXT_LIMIT);
        return 1;
    }
    if (IS("texthex")) {
        static unsigned char bytes[4 * TEXT_LIMIT];
        size_t count = 0;
        for (const char *p = value; p[0] && p[1] && count < sizeof(bytes); p += 2)
            bytes[count++] = (unsigned char)(hex(p[0]) << 4 | hex(p[1]));
        n->text_count = utf8_scalars(bytes, count, n->text, TEXT_LIMIT);
        return 1;
    }
    if (IS("data")) {
        n->data_count = 0;
        for (const char *p = value; *p && n->data_count < DATA_LIMIT;) {
            char *end;
            n->data[n->data_count++] = (int32_t)strtol(p, &end, 10);
            p = *end == ',' ? end + 1 : end;
            if (end == p && *p) return 0;
        }
        return 1;
    }
    const long long number = strtoll(value, NULL, 10);
    if (IS("durationMs")) { n->duration = (int32_t)number; n->has_duration = true; return 1; }
    struct { const char *name; int32_t *field; } fields[] = {
        {"x", &n->x}, {"y", &n->y}, {"width", &n->w}, {"height", &n->h}, {"state", &n->state},
        {"value", &n->value}, {"fromValue", &n->from}, {"durationMs", &n->duration}, {"fgOpacity", &n->fga},
        {"bgOpacity", &n->bga}, {"style", &n->style}, {"hueStep", &n->hue_step}, {"hueSpeed", &n->hue_speed},
        {"hueBase", &n->hue_base}, {"revealMs", &n->reveal}, {"hueSaturation", &n->saturation},
        {"hueBrightness", &n->brightness}, {"colorAnimation", &n->animation}, {"glyph", &n->glyph},
        {"zoom", &n->zoom}, {"id", &n->id}, {"parent", &n->parent}, {"padding", &n->padding},
        {"margin", &n->margin}, {"border", &n->border}, {"layout", &n->layout}, {"hideEmpty", &n->hide_empty},
        {"material", &n->material}, {"fadeMs", &n->fade}, {"gapMs", &n->gap}, {"area", &n->area},
        {"mode", &n->mode}, {"priority", &n->priority}, {"coalesce", &n->coalesce}, {"important", &n->important},
        {"dwellPerCharacterMs", &n->dwell}, {"minDurationMs", &n->min_ms}, {"maxDurationMs", &n->max_ms},
        {"postMs", &n->post}};
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); ++i)
        if (key == strlen(fields[i].name) && !strncmp(token, fields[i].name, key)) {
            *fields[i].field = (int32_t)number;
            return 1;
        }
    if (IS("fg")) { n->fg = (uint32_t)number; return 1; }
    if (IS("bg")) { n->bg = (uint32_t)number; return 1; }
    if (IS("changedMs")) { n->changed = (uint64_t)number; return 1; }
    if (IS("startMs")) { n->start = (uint64_t)number; return 1; }
    if (IS("styleName")) { snprintf(n->style_name, sizeof(n->style_name), "%s", value); return 1; }
    if (IS("sampling")) { snprintf(n->sampling, sizeof(n->sampling), "%s", value); return 1; }
    if (IS("stars")) { n->stars = (int32_t)number; return 1; }
    if (IS("starFar")) { n->star_far = strtod(value, NULL); return 1; }
    if (IS("fov")) { n->fov = strtod(value, NULL); return 1; }
    if (IS("camera")) {
        n->has_camera = sscanf(value, "%lf,%lf,%lf,%lf,%lf,%lf", &n->camera[0], &n->camera[1], &n->camera[2],
                               &n->camera[3], &n->camera[4], &n->camera[5]) == 6;
        return n->has_camera;
    }
    if (IS("key")) { snprintf(n->key, sizeof(n->key), "%s", value); return 1; }
    struct { const char *name; double *field; } reals[] = {{"alpha", &n->alpha}, {"speedX", &n->speed_x},
                                                           {"speedY", &n->speed_y}};
    for (size_t i = 0; i < sizeof(reals) / sizeof(*reals); ++i)
        if (key == strlen(reals[i].name) && !strncmp(token, reals[i].name, key)) {
            *reals[i].field = strtod(value, NULL);
            return 1;
        }
    if (IS("materialId")) { n->material_id = (int32_t)number; return 1; }
    if (IS("legacyFlags")) return 1;
#undef IS
    return 0;
}

static void node_defaults(Node *n)
{
    memset(n, 0, sizeof(*n));
    n->w = n->h = 1;
    n->fg = 0xe2d9c9;
    n->bg = 0x11100e;
    n->fga = 1000;
    n->hue_step = 17;
    n->hue_speed = 24;
    n->saturation = 620;
    n->brightness = 830;
    n->zoom = 1;
    /* The area defaults. */
    n->padding = 1;
    n->border = 1;
    n->alpha = .4;
    n->material = 2;
    n->speed_x = 8;
    n->speed_y = 1;
    n->fade = 500;
    n->gap = 300;
    n->pattern = argand_pattern_material_defaults();
    n->alpha_track = (ArgandPaintTrack){.initial = 1, .maximum = 1, .period_us = 1000000, .boundary = ARGAND_PAINT_CLAMP,
                                .easing = ARGAND_LINEAR, .seed = 1};
}

static Node nodes[NODE_LIMIT];
static size_t node_count;

static int read_nodes(const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    static char line[1 << 16];
    while (fgets(line, sizeof(line), file) && node_count < NODE_LIMIT) {
        Node *n = &nodes[node_count];
        node_defaults(n);
        int fields = 0;
        for (char *token = strtok(line, " \t\r\n"); token; token = strtok(NULL, " \t\r\n")) {
            if (!node_field(n, token)) { fprintf(stderr, "stage_sheet: bad field %s\n", token); fclose(file); return 0; }
            ++fields;
        }
        if (fields) ++node_count;
    }
    fclose(file);
    return 1;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static int dump(const ArgandFrame *frame, ArgandCellSize screen, const char *path)
{
    FILE *out = fopen(path, "w");
    int ok = out != NULL;
    for (int32_t y = 0; ok && y < (int32_t)screen.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)screen.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, cell.glyph.count ? decode(cell.glyph) : 32,
                            packed(cell.style.foreground), packed(cell.style.background));
        }
    if (out && fclose(out)) ok = 0;
    return ok;
}

int main(int argc, char **argv)
{
    tables();
    ArgandCellSize screen = {80, 24};
    uint64_t time_ms = 0, times[64];
    size_t time_count = 0;
    Scene scene = {.background = 0x101319, .palette = {0x28304f, 0x785c89, 0x367876, 0xae7357, 0x504565},
                   .palette_count = 5};
    bool base_set = false;
    const char *dump_path = NULL;
    stage_scene_defaults(&stage_scene);
    Node *single = &nodes[0];
    node_defaults(single);
    bool any_field = false;
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        const bool more = i + 1 < argc;
        if (!strcmp(a, "--size") && more) {
            unsigned w, h;
            if (sscanf(argv[++i], "%ux%u", &w, &h) != 2) return 2;
            screen = (ArgandCellSize){w, h};
        } else if (!strcmp(a, "--time") && more) time_ms = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(a, "--times") && more) {
            for (char *p = argv[++i]; *p && time_count < 64;) {
                char *end;
                times[time_count++] = strtoull(p, &end, 10);
                p = *end == ',' ? end + 1 : end;
                if (end == p && *p) return 2;
            }
        }
        else if (!strcmp(a, "--background") && more) scene.background = (uint32_t)strtoul(argv[++i], NULL, 16);
        else if (!strcmp(a, "--base") && more) { scene.base = (uint32_t)strtoul(argv[++i], NULL, 16); base_set = true; }
        else if (!strcmp(a, "--palette") && more) {
            scene.palette_count = 0;
            for (char *p = argv[++i]; *p && scene.palette_count < 32;) {
                char *end;
                scene.palette[scene.palette_count++] = (uint32_t)strtoul(p, &end, 16);
                p = *end == ',' ? end + 1 : end;
                if (end == p && *p) return 2;
            }
        } else if (!strcmp(a, "--dump") && more) dump_path = argv[++i];
        else if (!strcmp(a, "--nodes") && more) { if (!read_nodes(argv[++i])) return 2; }
        else if (node_field(single, a)) any_field = true;
        else {
            fprintf(stderr, "usage: stage_sheet [--size WxH] [--time MS] [--background RRGGBB] [--base RRGGBB]\n"
                            "                   [--palette RRGGBB,...] [--dump PATH] (key=value ... | --nodes FILE)\n");
            return 2;
        }
    }
    if (any_field && !node_count) node_count = 1;
    if (!base_set) scene.base = scene.background;
    if (!scene.palette_count) return 2;
    for (size_t i = 0; i <= MATERIAL_SLOTS; ++i)
        materials[i].alpha = (ArgandPaintTrack){.initial = 1, .maximum = 1, .period_us = 1000000, .boundary = ARGAND_PAINT_CLAMP,
                                .easing = ARGAND_LINEAR, .seed = 1};
    ArgandPatternMaterial scene_palette = argand_pattern_material_defaults();
    scene_palette.palette_count = (uint32_t)scene.palette_count;
    static ArgandRgba scene_colors[32];
    for (size_t i = 0; i < 32; ++i) scene_colors[i] = rgba(scene.palette[i]);
    scene_palette.palette = scene_colors;
    material_define(MATERIAL_SLOTS, &scene_palette);

    ArgandNodeId root;
    const ArgandPanelOptions background = {.fill = rgba(scene.background)};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {0}, .gap = 0, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
        .fallback = {.columns = {.min = screen.columns, .max = screen.columns, .bounded = true}, .rows = {.min = screen.rows, .max = screen.rows, .bounded = true}, .grow_columns = false, .grow_rows = false}, .items = NULL, .item_count = 0, .offset = {0, 0}};
    scene.columns = screen.columns;
    ArgandResult result = argand_tree_create(NULL, &scene.tree);
    if (result == ARGAND_RESULT_OK) result = argand_panel_mount(scene.tree, (ArgandNodeId){0}, plain, &background, &root);
    if (result == ARGAND_RESULT_OK) result = argand_box_layout_mount(scene.tree, root, plain, &stack, &scene.screen);
    if (result == ARGAND_RESULT_OK && scene_used) {
        /* The scene background, beneath every node; its formulas read the clock. */
        result = stage_scene_layers(&stage_scene);
        /* The scene's palette, with its color mode, wrap and easing, colors
         * colorAnimation 2 and pie slices of nodes without a pattern. */
        material_define(MATERIAL_SLOTS, &stage_scene.background.pattern);
        const ArgandBackdropOptions sky = {.layers = stage_scene.layers, .count = ARGAND_STAGE_LAYERS, .view = {.background = rgba(scene.background)}, .repaint_us = 1000};
        ArgandNodeId field;
        if (result == ARGAND_RESULT_OK) result = argand_backdrop_mount(scene.tree, scene.screen, plain, &sky, &field);
        if (result == ARGAND_RESULT_OK) result = stage_scene_quantize(scene.tree, &stage_scene);
    }
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < node_count; ++i) result = mount(&scene, &nodes[i], (int32_t)screen.rows);
    if (!time_count) times[time_count++] = time_ms;
    /* One tree through every requested time: set what follows the clock, tick, publish. */
    int ok = 1;
    for (size_t f = 0; result == ARGAND_RESULT_OK && ok && f < time_count; ++f) {
        const ArgandTimeUs now = times[f] * 1000;
        if (f && times[f] < times[f - 1]) { result = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        if (result == ARGAND_RESULT_OK) result = animate(&scene, now);
        if (result == ARGAND_RESULT_OK) result = animate_pies(&scene, now);
        if (result == ARGAND_RESULT_OK) result = animate_series(&scene, now);
        if (result == ARGAND_RESULT_OK) result = post_due(&scene, now, screen);
        if (result == ARGAND_RESULT_OK) result = argand_tree_tick(scene.tree, now, ARGAND_MOTION_FULL);
        /* As a host does: publish only what the tree reports as changed. */
        if (result == ARGAND_RESULT_OK && (!f || argand_tree_pending(scene.tree) != ARGAND_INVALIDATE_NONE))
            result = argand_tree_publish(scene.tree, screen);
        if (result == ARGAND_RESULT_OK && !f && focus.tree) {
            result = argand_tree_set_focus(scene.tree, focus);
            if (result == ARGAND_RESULT_OK) result = argand_tree_publish(scene.tree, screen);
        }
        if (result == ARGAND_RESULT_OK && dump_path) {
            char path[4096];
            if (time_count > 1) snprintf(path, sizeof(path), "%s.%llu", dump_path, (unsigned long long)times[f]);
            else snprintf(path, sizeof(path), "%s", dump_path);
            ok = dump(argand_tree_frame(scene.tree), screen, path);
        }
    }
    if (result != ARGAND_RESULT_OK) {
        fprintf(stderr, "stage_sheet: failed (%d)\n", (int)result);
        return 1;
    }
    const ArgandFrame *frame = argand_tree_frame(scene.tree);
    if (!dump_path) {
        ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false,
                                                          .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                          .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                         .matte = rgba(scene.background), .write = file_write, .write_context = stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        ok = argand_frame_present(&sink, frame, NULL, 0) == ARGAND_RESULT_OK;
    }
    argand_tree_destroy(scene.tree);
    argand_stage_destroy(stage_scene.stage);
    return ok ? 0 : 1;
}
