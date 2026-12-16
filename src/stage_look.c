/* Stage inks and the stage digit face: integer colour animations by glyph
 * index and time, the cursor pulse, and a four-by-five cell digit face. */
#include <argand/stage_look.h>
#include <argand/paint_sample.h>
#include <argand/pattern_material.h>

#include <math.h>
#include <string.h>

#include "prompt_material_sine.inc"

/* The sRGB byte boundaries in Q20 linear light: entry m is the linear
 * value of byte m + 0.5, so a channel encodes to the first byte whose
 * boundary it does not exceed. */
static const int32_t SRGB_STEP[255] = {
159,477,796,1114,1432,1750,2069,2387,2705,3024,3343,3680,4035,4410,4804,5219,
5653,6108,6583,7079,7597,8135,8696,9278,9883,10510,11159,11832,12527,13246,13988,14754,
15543,16357,17196,18058,18946,19858,20796,21759,22747,23761,24801,25867,26960,28079,29224,30396,
31596,32822,34076,35357,36666,38003,39367,40760,42181,43631,45110,46617,48153,49718,51313,52937,
54590,56274,57987,59730,61504,63308,65142,67007,68903,70830,72787,74776,76797,78848,80932,83047,
85194,87373,89585,91828,94104,96413,98754,101128,103535,105976,108449,110956,113496,116070,118678,121319,
123995,126704,129448,132226,135039,137886,140768,143685,146636,149623,152645,155702,158795,161923,165087,168287,
171522,174794,178102,181446,184826,188242,191696,195186,198712,202276,205877,209514,213189,216901,220651,224438,
228263,232126,236026,239965,243942,247956,252009,256101,260231,264399,268606,272852,277137,281461,285824,290226,
294667,299148,303669,308229,312828,317468,322147,326866,331626,336425,341265,346145,351066,356027,361029,366072,
371156,376280,381446,386652,391900,397189,402520,407892,413306,418761,424258,429797,435378,441001,446666,452374,
458123,463915,469750,475627,481547,487510,493515,499563,505655,511789,517967,524188,530452,536760,543111,549506,
555945,562428,568954,575524,582139,588797,595500,602247,609038,615874,622755,629680,636649,643664,650723,657828,
664977,672172,679411,686697,694027,701403,708824,716291,723804,731362,738966,746617,754313,762055,769844,777678,
785559,793487,801460,809481,817548,825662,833822,842029,850284,858585,866933,875329,883772,892262,900799,909384,
918017,926697,935425,944200,953024,961895,970814,979782,988797,997861,1006973,1016133,1025342,1034599,1043905
};

static const char *const names[] = {"solid", "hsv", "palette", "oklch"};
static const char *const descriptions[] = {
    "One color for every glyph.",
    "An integer HSV hue stepping along the glyphs and turning with time.",
    "A palette walked along the glyphs and with time.",
    "A fixed-point OKLCH hue stepping along the glyphs and turning with time.",
};

size_t argand_stage_ink_count(void) { return sizeof names / sizeof *names; }

ArgandResult argand_stage_ink_info(size_t index, ArgandStageInkInfo *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_stage_ink_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = (ArgandStageInkInfo){names[index], descriptions[index]};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_stage_ink_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < argand_stage_ink_count(); ++i)
        if (!strcmp(name, names[i])) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandRgba rgba_of(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }
static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

ArgandResult argand_stage_ink_stock(const char *name, ArgandStageInk *out)
{
    size_t index;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult r = argand_stage_ink_find(name, &index);
    if (r) return r;
    *out = (ArgandStageInk){.hue = (ArgandStageHue)index, .color = rgba_of(0xe2d9c9), .hue_step = 17, .hue_speed = 24,
                            .saturation = 620, .brightness = 830, .palette = NULL, .base = rgba_of(0x101319)};
    return ARGAND_RESULT_OK;
}

static bool within(int64_t v, int64_t lo, int64_t hi) { return v >= lo && v <= hi; }

bool argand_stage_ink_valid(const ArgandStageInk *ink)
{
    return ink && (unsigned)ink->hue <= ARGAND_STAGE_HUE_OKLCH && within(ink->saturation, 0, 1000) &&
           within(ink->brightness, 0, 1000) && within(ink->hue_base, -1000000, 1000000) &&
           within(ink->hue_step, -1000000, 1000000) && within(ink->hue_speed, -1000000, 1000000);
}

/* ---- the formulas ---- */

static int32_t clampi(int32_t n, int32_t lo, int32_t hi) { return n < lo ? lo : n > hi ? hi : n; }
static int32_t modp(int64_t n, int32_t d) { const int64_t r = n % d; return (int32_t)(r < 0 ? r + d : r); }
static int32_t sin1024(int32_t phase) { return SINE[modp(phase, 1024)]; }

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

static uint32_t hsv(int64_t hue, int32_t saturation, int32_t value)
{
    const int32_t h = modp(hue, 360), c = value * saturation / 1000, within_turn = h % 120;
    const int32_t x = c * (60 - (within_turn > 60 ? within_turn - 60 : 60 - within_turn)) / 60, m = value - c;
    int32_t r = 0, g = 0, b = 0;
    switch (h / 60) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    return (uint32_t)((r + m) * 255 / 1000) << 16 | (uint32_t)((g + m) * 255 / 1000) << 8 | (uint32_t)((b + m) * 255 / 1000);
}

/* OKLCH in Q20 fixed point, gamut-reduced by chroma bisection. */
static int64_t cube(int64_t x) { return (x * x / 1048576LL) * x / 1048576LL; }

static void ok_linear(int32_t l, int32_t c, int32_t h, int64_t out[3])
{
    const int64_t L = (int64_t)l * 1048576 / 1000, C = (int64_t)c * 1048576 / 10000;
    const int32_t phase = (int32_t)((int64_t)modp(h, 360000) * 1024 / 360000);
    const int64_t a = C * sin1024(phase + 256) / 1000, b = C * sin1024(phase) / 1000;
    const int64_t ll = cube(L + (396338 * a + 215804 * b) / 1000000), m = cube(L - (105561 * a + 63854 * b) / 1000000);
    const int64_t s = cube(L - (89484 * a + 1291486 * b) / 1000000);
    out[0] = (4076742 * ll - 3307712 * m + 230970 * s) / 1000000;
    out[1] = (-1268438 * ll + 2609757 * m - 341319 * s) / 1000000;
    out[2] = (-4196 * ll - 703419 * m + 1707615 * s) / 1000000;
}

static int in_gamut(const int64_t v[3])
{
    return v[0] >= 0 && v[0] <= 1048576 && v[1] >= 0 && v[1] <= 1048576 && v[2] >= 0 && v[2] <= 1048576;
}

static uint32_t oklch(int32_t l, int32_t c, int32_t h)
{
    if (!l) return 0;
    if (l == 1000) return 0xffffff;
    int64_t v[3];
    ok_linear(l, c, h, v);
    if (!in_gamut(v)) {
        int lo = 0, hi = c;
        for (int i = 0; i < 14 && lo < hi; ++i) {
            const int middle = (lo + hi + 1) / 2;
            ok_linear(l, middle, h, v);
            if (in_gamut(v)) lo = middle; else hi = middle - 1;
        }
        ok_linear(l, lo, h, v);
    }
    uint32_t out = 0;
    for (int k = 0; k < 3; ++k) {
        int lo = 0, hi = 255;
        while (lo < hi) {
            const int middle = (lo + hi) / 2;
            if (v[k] > SRGB_STEP[middle]) lo = middle + 1; else hi = middle;
        }
        out = out << 8 | (uint32_t)lo;
    }
    return out;
}

int32_t argand_stage_pulse(ArgandTimeUs time_us)
{
    const uint64_t t = time_us / 1000;
    return (sin1024((int32_t)((int64_t)(t % 1600) * 1024 / 1600)) + 1000) / 2;
}

static ArgandResult palette_at(const ArgandStageInk *ink, int64_t phase, uint32_t *out)
{
    ArgandRgba color = {0};
    ArgandResult r;
    if (ink->palette) {
        r = argand_paint_sample_index_rgba(ink->palette, (ArgandPaintSample){0}, (double)phase, (ArgandRgbaConversion){0}, &color);
    } else {
        const ArgandPatternMaterial stock = argand_pattern_material_defaults();
        ArgandPaint paint = {.kind = ARGAND_PAINT_SAMPLER, .opacity = 1};
        paint.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_palette_paint, .user = (void *)&stock};
        r = argand_paint_sample_index_rgba(&paint, (ArgandPaintSample){0}, (double)phase, (ArgandRgbaConversion){0}, &color);
    }
    if (r == ARGAND_RESULT_OK) *out = packed(color);
    return r;
}

/* The animation alone, at index and t whole milliseconds. */
static ArgandResult hue_of(const ArgandStageInk *ink, int64_t index, uint64_t t, uint32_t *out)
{
    const int64_t phase = (int64_t)(t % 360000);
    switch (ink->hue) {
    case ARGAND_STAGE_HUE_HSV:
        *out = hsv((int64_t)ink->hue_base + index * ink->hue_step + phase * ink->hue_speed / 1000, ink->saturation, ink->brightness);
        return ARGAND_RESULT_OK;
    case ARGAND_STAGE_HUE_PALETTE: return palette_at(ink, index * 37 + phase * ink->hue_speed / 350, out);
    case ARGAND_STAGE_HUE_OKLCH:
        *out = oklch(ink->brightness, ink->saturation * 4,
                     modp((int64_t)ink->hue_base * 1000 + index * ink->hue_step * 1000 + phase * ink->hue_speed, 360000));
        return ARGAND_RESULT_OK;
    default: *out = packed(ink->color); return ARGAND_RESULT_OK;
    }
}

ArgandResult argand_stage_ink_color(const ArgandStageInk *ink, int64_t index, ArgandTimeUs time_us, ArgandRgba *out)
{
    if (!out || !argand_stage_ink_valid(ink) || index < -(INT64_C(1) << 40) || index > (INT64_C(1) << 40)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t t = time_us / 1000;
    uint32_t color;
    const ArgandResult r = hue_of(ink, index, t, &color);
    if (r != ARGAND_RESULT_OK) return r;
    if (ink->dim) color = mix(packed(ink->base), color, 330);
    if (ink->pulse) color = mix(packed(ink->base), color, 400 + argand_stage_pulse(time_us) * 600 / 1000);
    *out = rgba_of(color);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_stage_ink_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out)
{
    if (!out || !(index >= -1099511627776.0 && index <= 1099511627776.0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandRgba color;
    const ArgandTimeUs t = sample.motion == ARGAND_MOTION_FULL ? sample.elapsed_us / 1000 * 1000 : 0;
    const ArgandResult r = argand_stage_ink_color(user, (int64_t)llround(index), t, &color);
    if (r == ARGAND_RESULT_OK) *out = argand_color_from_rgba(color);
    return r;
}

/* ---- the digit face ---- */

ArgandResult argand_stage_digit_cell(void *user, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out)
{
    (void)user;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const unsigned masks[10] = {119, 36, 93, 109, 46, 107, 123, 37, 127, 111};
    static const uint8_t strokes[7][4] = {{1, 0, 2, 0}, {0, 1, 1, 2}, {3, 1, 1, 2}, {1, 2, 2, 0}, {0, 3, 1, 2},
                                          {3, 3, 1, 2}, {1, 4, 2, 1}};
    static const char *const glyphs[3] = {"\xe2\x96\x84", "\xe2\x96\x80", "\xe2\x96\x88"};
    const unsigned mask = character >= '0' && character <= '9' ? masks[character - '0'] : character == '-' ? 8 : 0;
    *out = (ArgandDigitsCell){.glyph = {.utf8 = {0}, .length = 0}, .segment = 0};
    for (uint32_t j = 0; j < 7; ++j) {
        const uint8_t *s = strokes[j];
        if ((mask >> j & 1) && y == s[1] && x >= s[0] && x < (uint32_t)s[0] + s[2])
            *out = (ArgandDigitsCell){.glyph = argand_glyph_text(glyphs[s[3]]), .segment = j};
    }
    return ARGAND_RESULT_OK;
}

ArgandDigitsCellFace argand_stage_digit_face(void)
{
    return (ArgandDigitsCellFace){.columns = 4, .rows = 5, .gap = 1, .cell = argand_stage_digit_cell, .user = NULL};
}
