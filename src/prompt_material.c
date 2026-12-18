/* Prompt materials: the stock records, the integer field, stars and hue,
 * and the cell shade that draws them. */
#include "prompt_material_internal.h"

#include <argand/numeric.h>
#include <argand/text.h>

#include <math.h>
#include <string.h>

#include "prompt_material_sine.inc"

/* ---- integer helpers ---- */

int32_t argand_pm_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t modulo(int64_t v, int32_t d) { int32_t r = (int32_t)(v % d); return r < 0 ? r + d : r; }
int32_t argand_pm_sin(int64_t phase) { return SINE[modulo(phase, 1024)]; }
uint32_t argand_pm_rgb(int32_t r, int32_t g, int32_t b)
{
    return ((uint32_t)argand_pm_clamp(r, 0, 255) << 16) | ((uint32_t)argand_pm_clamp(g, 0, 255) << 8) | (uint32_t)argand_pm_clamp(b, 0, 255);
}
static int32_t red(uint32_t c) { return (int32_t)((c >> 16) & 255); }
static int32_t green(uint32_t c) { return (int32_t)((c >> 8) & 255); }
static int32_t blue(uint32_t c) { return (int32_t)(c & 255); }
uint32_t argand_pm_mix(uint32_t a, uint32_t b, int32_t p)
{
    p = argand_pm_clamp(p, 0, 1000);
    return argand_pm_rgb(red(a) + (red(b) - red(a)) * p / 1000, green(a) + (green(b) - green(a)) * p / 1000,
                         blue(a) + (blue(b) - blue(a)) * p / 1000);
}
uint32_t argand_pm_of(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }
ArgandRgba argand_pm_rgba(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }
static uint32_t saturate(uint32_t c, int32_t p)
{
    const int32_t l = (2126 * red(c) + 7152 * green(c) + 722 * blue(c)) / 10000;
    return argand_pm_rgb(l + (red(c) - l) * p / 1000, l + (green(c) - l) * p / 1000, l + (blue(c) - l) * p / 1000);
}
static uint32_t hsv(int64_t hue, int32_t saturation, int32_t value)
{
    const int32_t h = modulo(hue, 360), c = value * saturation / 1000;
    const int32_t x = c * (60 - ((h % 120) > 60 ? (h % 120) - 60 : 60 - (h % 120))) / 60, m = value - c;
    int32_t r = 0, g = 0, b = 0;
    switch (h / 60) {
        case 0: r = c; g = x; break;
        case 1: r = x; g = c; break;
        case 2: g = c; b = x; break;
        case 3: g = x; b = c; break;
        case 4: r = x; b = c; break;
        default: r = c; b = x; break;
    }
    return argand_pm_rgb((r + m) * 255 / 1000, (g + m) * 255 / 1000, (b + m) * 255 / 1000);
}
static int32_t decay(int32_t value, int32_t factor, uint32_t distance)
{
    distance = distance > 256 ? 256 : distance;
    for (uint32_t d = 0; d < distance; d++) value = value * factor / 1000;
    return value;
}
static uint64_t isqrt(uint64_t n)
{
    uint64_t result = 0, bit = (uint64_t)1 << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= result + bit) { n -= result + bit; result = (result >> 1) + bit; }
        else result >>= 1;
        bit >>= 2;
    }
    return result;
}
static int32_t smooth(int32_t p)
{
    p = argand_pm_clamp(p, 0, 1000);
    return (int32_t)((int64_t)p * p * (3000 - 2 * p) / 1000000);
}
static uint32_t cell_hash(const ArgandPromptMaterial *m, int32_t x, int32_t y)
{
    return argand_hash32((m->seed ^ ((uint32_t)(x + m->origin_x) * 0x9e3779b9u)) ^ ((uint32_t)(y + m->origin_y) * 0x85ebca6bu));
}

uint32_t argand_pm_flat(uint32_t glyph, uint32_t fg, uint32_t bg)
{
    return glyph == 0x2580 || glyph == 0x258c ? argand_pm_mix(bg, fg, 500) : bg;
}

uint32_t argand_pm_scalar(ArgandByteView g)
{
    if (!g.count) return ' ';
    const unsigned char *b = (const unsigned char *)g.data;
    if (b[0] < 0x80) return b[0];
    if ((b[0] & 0xe0) == 0xc0 && g.count >= 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if ((b[0] & 0xf0) == 0xe0 && g.count >= 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    if (g.count >= 4) return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
    return 0xfffd;
}

/* ---- glyphs, from static storage ---- */

#define U3(c) (char)(0xe0 | ((c) >> 12)), (char)(0x80 | (((c) >> 6) & 63)), (char)(0x80 | ((c) & 63))
#define R4(c) U3(c), U3((c) + 1), U3((c) + 2), U3((c) + 3)
#define R16(c) R4(c), R4((c) + 4), R4((c) + 8), R4((c) + 12)
static const char BOXES[160 * 3] = {R16(0x2500), R16(0x2510), R16(0x2520), R16(0x2530), R16(0x2540),
                                    R16(0x2550), R16(0x2560), R16(0x2570), R16(0x2580), R16(0x2590)};
static const char BRAILLE[256 * 3] = {R16(0x2800), R16(0x2810), R16(0x2820), R16(0x2830), R16(0x2840), R16(0x2850),
                                      R16(0x2860), R16(0x2870), R16(0x2880), R16(0x2890), R16(0x28a0), R16(0x28b0),
                                      R16(0x28c0), R16(0x28d0), R16(0x28e0), R16(0x28f0)};
#undef R16
#undef R4
#undef U3
static const char ASCII[] = " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~";

ArgandByteView argand_pm_glyph(uint32_t s)
{
    if (s >= 32 && s <= 126) return (ArgandByteView){ASCII + (s - 32), 1};
    if (s >= 0x2500 && s <= 0x259f) return (ArgandByteView){BOXES + (s - 0x2500) * 3, 3};
    if (s >= 0x2800 && s <= 0x28ff) return (ArgandByteView){BRAILLE + (s - 0x2800) * 3, 3};
    switch (s) {
        case 0xb7: return (ArgandByteView){"\xc2\xb7", 2};
        case 0x2022: return (ArgandByteView){"\xe2\x80\xa2", 3};
        case 0x207a: return (ArgandByteView){"\xe2\x81\xba", 3};
        case 0x2217: return (ArgandByteView){"\xe2\x88\x97", 3};
        case 0x2219: return (ArgandByteView){"\xe2\x88\x99", 3};
        case 0x22c5: return (ArgandByteView){"\xe2\x8b\x85", 3};
        case 0x22c6: return (ArgandByteView){"\xe2\x8b\x86", 3};
        default: return (ArgandByteView){"?", 1};
    }
}

ArgandShadeCell argand_pm_cell(uint32_t glyph, uint32_t foreground, uint32_t background)
{
    return (ArgandShadeCell){.glyph = argand_pm_glyph(glyph), .columns = 1,
                             .style = {.foreground = argand_pm_rgba(foreground), .background = argand_pm_rgba(background)}};
}

static ArgandGlyphInk classify(void *user, ArgandByteView glyph)
{
    (void)user;
    const uint32_t s = argand_pm_scalar(glyph);
    return (ArgandGlyphInk){.coverage = s == 0x2580 || s == 0x258c ? .5 : 0, .tint = false, .decorative = true};
}
ArgandMixOptions argand_pm_mix_rules(void)
{
    return (ArgandMixOptions){.rules = {.classify = classify, .rounding = ARGAND_MIX_TRUNCATE_PERMILLE}};
}

uint64_t argand_pm_ms(const ArgandPromptMaterial *m, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    return m->motion && motion == ARGAND_MOTION_FULL ? now / 1000 : 0;
}

/* ---- the field ---- */

static uint32_t palette_at(const ArgandPromptMaterial *m, int64_t phase)
{
    const int32_t count = (int32_t)m->palette_count, p = modulo(phase, 1024) * count, index = p / 1024;
    return argand_pm_mix(argand_pm_of(m->palette[index]), argand_pm_of(m->palette[(index + 1) % count]), (p % 1024) * 1000 / 1024);
}
static uint64_t row_period(const ArgandPromptMaterial *m, uint32_t distance)
{
    if (m->row_speed < 1) return 0;
    uint64_t p = m->period_ms;
    distance = distance > 256 ? 256 : distance;
    for (uint32_t d = 0; d < distance; d++) {
        if (p > ((uint64_t)1 << 52) / 1000) return (uint64_t)1 << 52;
        p = p * 1000 / (uint32_t)m->row_speed;
        if (!p) p = 1;     /* A row that speeds up still turns once a millisecond at most. */
    }
    return p;
}
static int32_t focus_of(const ArgandPromptMaterial *m, ArgandCellSize area)
{
    const int32_t h = area.rows > INT32_MAX ? INT32_MAX : (int32_t)area.rows;
    return m->focus_row < 0 ? h / 2 : argand_pm_clamp(m->focus_row, 0, h > 0 ? h - 1 : 0);
}

static uint32_t field_stock(const ArgandPromptMaterial *m, ArgandCellSize area, uint64_t ms, int32_t xq, int32_t yq)
{
    const uint32_t base = argand_pm_of(m->base);
    if (m->effect == ARGAND_PATTERN_SOLID) return base;
    const int32_t row = yq / 1024, focus = focus_of(m, area), distance = row > focus ? row - focus : focus - row;
    const bool band = m->bands;
    const int32_t sat = band ? decay(m->saturation, m->row_saturation, (uint32_t)distance) : m->saturation;
    const int32_t bright = band ? decay(m->brightness, m->row_brightness, (uint32_t)distance) : m->brightness;
    const uint64_t period = band ? row_period(m, (uint32_t)distance) : (uint64_t)m->period_ms;
    const int32_t phase = (int32_t)((ms % period) * 1024 / period) + m->phase * 1024 / 360;
    const int64_t x = ((int64_t)xq + (int64_t)m->origin_x * 1024) / m->scale;
    const int64_t y = (((int64_t)yq + (int64_t)m->origin_y * 1024) * m->aspect / 1000) / m->scale;
    int64_t field = 0;
    switch (m->effect) {
        case ARGAND_PATTERN_LINEAR: field = x + phase; break;
        case ARGAND_PATTERN_DIAGONAL: {
            const int32_t angle = m->angle * 1024 / 360;
            field = (x * argand_pm_sin(angle + 256) + y * argand_pm_sin(angle)) / 1000 + phase;
            break;
        }
        case ARGAND_PATTERN_WAVE: field = x + argand_pm_sin(y + phase) * m->wave_amplitude / 1300 + phase; break;
        case ARGAND_PATTERN_ROTATING_LINEAR: field = (x * argand_pm_sin(phase + 256) + y * argand_pm_sin(phase)) / 1000; break;
        default: {
            const int64_t xx = x % 8192, yy = y % 8192, radius = (int64_t)isqrt((uint64_t)(xx * xx + yy * yy));
            const int32_t sum = argand_pm_sin(x + phase) + argand_pm_sin(y - phase) + argand_pm_sin((x + y) / 2 + phase * 2) +
                                argand_pm_sin(radius - phase * 3);
            field = (sum + 4000) * 1024 / 8000 + phase;
            break;
        }
    }
    const uint32_t hue = m->color == ARGAND_PATTERN_COLOR_HUE_WHEEL ? hsv(field * 360 / 1024 + m->base_hue, 1000, 800) :
        m->color == ARGAND_PATTERN_COLOR_RGB_SINE ?
            argand_pm_rgb((argand_pm_sin(field) + 1000) * 95 / 1000 + 30, (argand_pm_sin(field + 341) + 1000) * 95 / 1000 + 30,
                          (argand_pm_sin(field + 682) + 1000) * 95 / 1000 + 30) :
        palette_at(m, field);
    const uint32_t color = argand_pm_mix(base, saturate(hue, sat), bright);
    const int32_t grain = ((int32_t)(cell_hash(m, xq / 1024, yq / 1024) % 17) - 8) * m->grain / 1000;
    return argand_pm_rgb(red(color) + grain, green(color) + grain, blue(color) + grain);
}

ArgandResult argand_pm_field(const ArgandPromptMaterial *m, ArgandCellSize area, uint64_t ms, int32_t x, int32_t y, uint32_t *out)
{
    if (m->field.color) {
        ArgandRgba c;
        const ArgandResult r = m->field.color(m->field.user, m, (ArgandPromptMaterialPoint){area, ms, x, y}, &c);
        if (r != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
        *out = argand_pm_of(c);
        return ARGAND_RESULT_OK;
    }
    if (m->paint) {
        ArgandRgba c;
        const ArgandPaintSample s = {.x = x / 1024.0 + m->origin_x, .y = y / 1024.0 + m->origin_y,
                                     .elapsed_us = (ArgandTimeUs)ms * 1000, .motion = ARGAND_MOTION_FULL};
        const ArgandResult r = argand_paint_sample_rgba(m->paint, s, ARGAND_GAMUT_CLIP, &c);
        if (r != ARGAND_RESULT_OK) return r;
        *out = argand_pm_of(c);
        return ARGAND_RESULT_OK;
    }
    *out = field_stock(m, area, ms, x, y);
    return ARGAND_RESULT_OK;
}

/* ---- stars ---- */

static uint32_t star_glyph(const ArgandPromptMaterial *m, uint32_t hash)
{
    static const uint32_t mixed[] = {0x2801, 0x2808, 0x2802, 0x2810, 0x2804, 0x2820, 0x2840, 0x2880, 0xb7, 0x2219,
                                     0x22c5, '.', 0x2801, 0xb7, 0x22c6, '+', 0x2809, 0x2812, 0x2801};
    static const uint32_t braille[] = {0x2801, 0x2808, 0x2802, 0x2810, 0x2804, 0x2820, 0x2840, 0x2880, 0x2809, 0x2812,
                                       0x2824};
    static const uint32_t punctuation[] = {'.', 0xb7, 0x2219, 0x2022, ':', '+', '*'};
    static const uint32_t math[] = {0x22c5, 0x22c6, 0x2217, '+', 0x207a, 0x2219};
    switch (m->star_glyphs) {
        case ARGAND_PROMPT_STARS_BRAILLE: return braille[hash % (sizeof(braille) / sizeof(*braille))];
        case ARGAND_PROMPT_STARS_PUNCTUATION: return punctuation[hash % (sizeof(punctuation) / sizeof(*punctuation))];
        case ARGAND_PROMPT_STARS_MATH: return math[hash % (sizeof(math) / sizeof(*math))];
        case ARGAND_PROMPT_STARS_CUSTOM:
            if (m->glyph_count > 0) return m->glyphs[hash % m->glyph_count];
            return mixed[hash % (sizeof(mixed) / sizeof(*mixed))];
        default: return mixed[hash % (sizeof(mixed) / sizeof(*mixed))];
    }
}

static void star_stock(const ArgandPromptMaterial *m, uint64_t ms, int32_t x, int32_t y, ArgandPromptMaterialStar *out)
{
    *out = (ArgandPromptMaterialStar){.lit = false, .scalar = ' ', .ink = {0}, .amount = 0};
    if (!m->stars) return;
    const uint32_t h = cell_hash(m, x, y);
    if ((int32_t)(h % 1000) >= m->star_density) return;
    const uint32_t rh = argand_hash32(h ^ 0xa2c79b3du);
    const uint32_t period = m->star_period_ms + rh % (m->star_period_range_ms + 1);
    const uint32_t p = (uint32_t)(((ms % period) + argand_hash32(h ^ 0x13579bdfu) % period) % period);
    uint32_t duration = period * (uint32_t)m->star_duty / 1000;
    if (duration < 2) duration = 2;
    uint32_t attack = duration * (uint32_t)m->star_attack / 1000;
    if (attack < 1) attack = 1;
    if (attack >= duration) attack = duration - 1;
    int32_t envelope = 0;
    if (p < duration)
        envelope = p < attack ? smooth((int32_t)(p * 1000 / attack)) : smooth((int32_t)((duration - p) * 1000 / (duration - attack)));
    int32_t amount = m->star_floor + (1000 - m->star_floor) * envelope / 1000;
    amount = amount * m->star_peak / 1000;
    if (amount < 8) return;
    *out = (ArgandPromptMaterialStar){.lit = true, .scalar = star_glyph(m, argand_hash32(h ^ 0xdeadbeefu)),
                                      .ink = m->star_palette[argand_hash32(h) % m->star_palette_count], .amount = amount};
    out->ink.alpha = 255;
}

ArgandResult argand_pm_star(const ArgandPromptMaterial *m, uint64_t ms, int32_t x, int32_t y, ArgandPromptMaterialStar *out)
{
    if (!m->star.star) { star_stock(m, ms, x, y, out); return ARGAND_RESULT_OK; }
    ArgandPromptMaterialStar s = {0};
    if (m->star.star(m->star.user, m, ms, x, y, &s) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
    s.amount = argand_pm_clamp(s.amount, 0, 1000);
    *out = s;
    return ARGAND_RESULT_OK;
}

/* ---- hue ---- */

static uint32_t hue_stock(const ArgandPromptMaterial *m, uint64_t ms, int64_t index)
{
    const int64_t hue = m->base_hue + index * m->hue_step + (int64_t)(ms % 360000) * m->hue_speed / 1000;
    return hsv(hue, m->hue_saturation, m->hue_brightness);
}

ArgandResult argand_pm_hue(const ArgandPromptMaterial *m, uint64_t ms, int64_t index, uint32_t *out)
{
    if (!m->hue.hue) { *out = hue_stock(m, ms, index); return ARGAND_RESULT_OK; }
    ArgandRgba c;
    if (m->hue.hue(m->hue.user, m, ms, index, &c) != ARGAND_RESULT_OK) return ARGAND_RESULT_CALLBACK_FAILED;
    *out = argand_pm_of(c);
    return ARGAND_RESULT_OK;
}

/* ---- the public formulas ---- */

ArgandResult argand_prompt_material_field(const ArgandPromptMaterial *material, ArgandPromptMaterialPoint point, ArgandRgba *out)
{
    if (!out || !argand_prompt_material_valid(material)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_pm_rgba(field_stock(material, point.area, point.ms, point.x, point.y));
    return ARGAND_RESULT_OK;
}

ArgandResult argand_prompt_material_star(const ArgandPromptMaterial *material, uint64_t ms, int32_t x, int32_t y,
                                         ArgandPromptMaterialStar *out)
{
    if (!out || !argand_prompt_material_valid(material)) return ARGAND_RESULT_INVALID_ARGUMENT;
    star_stock(material, ms, x, y, out);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_prompt_material_hue(const ArgandPromptMaterial *material, uint64_t ms, int64_t index, ArgandRgba *out)
{
    if (!out || !argand_prompt_material_valid(material) || index > INT32_MAX || index < -INT32_MAX)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_pm_rgba(hue_stock(material, ms, index));
    return ARGAND_RESULT_OK;
}

/* ---- the shade ---- */

ArgandResult argand_prompt_material_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)keep;
    const ArgandPromptMaterial *m = context;
    if (!m || !sample || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t ms = argand_pm_ms(m, sample->now, sample->motion);
    const ArgandCellSize area = sample->size;
    const int32_t x = sample->position.x, y = sample->position.y;
    const uint32_t foreground = argand_pm_of(m->foreground);
    uint32_t bg, glyph = ' ', fore = foreground, back;
    ArgandResult r = argand_pm_field(m, area, ms, x * 1024, y * 1024, &bg);
    back = bg;
    switch (m->pixels) {
        case ARGAND_PROMPT_PIXELS_UPPER_HALF:
            glyph = 0x2580;
            if (r == ARGAND_RESULT_OK) r = argand_pm_field(m, area, ms, x * 1024, y * 1024 + 256, &fore);
            if (r == ARGAND_RESULT_OK) r = argand_pm_field(m, area, ms, x * 1024, y * 1024 + 768, &back);
            break;
        case ARGAND_PROMPT_PIXELS_LEFT_HALF:
            glyph = 0x258c;
            if (r == ARGAND_RESULT_OK) r = argand_pm_field(m, area, ms, x * 1024 + 256, y * 1024, &fore);
            if (r == ARGAND_RESULT_OK) r = argand_pm_field(m, area, ms, x * 1024 + 768, y * 1024, &back);
            break;
        case ARGAND_PROMPT_PIXELS_SHADE:
            glyph = (x + y) % 3 == 0 ? 0x2591 : 0x2592;
            fore = argand_pm_mix(bg, foreground, 130);
            break;
        case ARGAND_PROMPT_PIXELS_BRAILLE: {
            static const int32_t levels[4][2] = {{5, 41}, {57, 21}, {29, 61}, {45, 13}};
            static const uint32_t dots[4][2] = {{1, 8}, {2, 16}, {4, 32}, {64, 128}};
            uint32_t mask = 0;
            const uint32_t b = argand_pm_of(m->base);
            const int32_t base = (red(b) + green(b) + blue(b)) / 3;
            for (int32_t dy = 0; dy < 4 && r == ARGAND_RESULT_OK; dy++)
                for (int32_t dx = 0; dx < 2 && r == ARGAND_RESULT_OK; dx++) {
                    uint32_t s = 0;
                    r = argand_pm_field(m, area, ms, x * 1024 + dx * 512 + 256, y * 1024 + dy * 256 + 128, &s);
                    if ((red(s) + green(s) + blue(s)) / 3 - base > levels[dy][dx]) mask |= dots[dy][dx];
                }
            glyph = 0x2800 + mask;
            fore = argand_pm_mix(bg, foreground, 250);
            break;
        }
        default: break;
    }
    ArgandPromptMaterialStar star = {0};
    if (r == ARGAND_RESULT_OK) r = argand_pm_star(m, ms, x, y, &star);
    if (r != ARGAND_RESULT_OK) return r;
    if (star.lit) {
        const uint32_t flat = argand_pm_flat(glyph, fore, back);
        glyph = star.scalar;
        back = flat;
        fore = argand_pm_mix(flat, argand_pm_of(star.ink), star.amount);
    }
    *out = argand_pm_cell(glyph, fore, back);
    return ARGAND_RESULT_OK;
}

/* ---- the layouts' formulas ---- */

ArgandResult argand_prompt_material_graph(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const ArgandPromptMaterial *m = context;
    if (!m || !sample || !out || !keep) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const uint8_t dots[4][2] = {{1, 8}, {2, 16}, {4, 32}, {64, 128}};
    const uint64_t ms = argand_pm_ms(m, sample->now, sample->motion);
    const int32_t cx = sample->position.x, cy = sample->position.y;
    const int32_t h = sample->size.rows > 1000000 ? 1000000 : (int32_t)sample->size.rows;
    const int32_t phase = (int32_t)((ms % 6000) * 1024 / 6000), amp = argand_pm_clamp(m->value, 100, 1000);
    uint32_t mask = 0;
    for (int dx = 0; dx < 2; dx++) {
        const int32_t px = cx * 2 + dx;
        const int32_t wave = (argand_pm_sin(px * 17 + phase) + argand_pm_sin(px * 31 - phase) * 3 / 10) * amp / 1000;
        const int32_t py = argand_pm_clamp((h * 4 - 1) / 2 + wave * (h * 4 - 3) / 2600, 0, h * 4 - 1);
        if (py / 4 == cy) mask |= dots[py % 4][dx];
        const int32_t second = argand_pm_clamp((h * 4 - 1) / 2 + argand_pm_sin(px * 11 - phase) * (h * 4 - 3) / 4500, 0, h * 4 - 1);
        if (second / 4 == cy) mask |= dots[second % 4][dx];
    }
    if (!mask) { *keep = false; return ARGAND_RESULT_OK; }
    uint32_t hue;
    const ArgandResult r = argand_pm_hue(m, ms, cx / 2, &hue);
    if (r != ARGAND_RESULT_OK) return r;
    const uint32_t flat = argand_pm_flat(argand_pm_scalar(sample->below.glyph), argand_pm_of(sample->below.style.foreground),
                                         argand_pm_of(sample->below.style.background));
    *out = argand_pm_cell(0x2800 + mask, hue, flat);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_prompt_material_wave(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const ArgandPromptMaterial *m = context;
    if (!m || !sample || !out || !keep) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t ms = argand_pm_ms(m, sample->now, sample->motion);
    const int32_t i = sample->position.x;
    const int32_t yy = argand_pm_sin(i * 30 + (int64_t)(ms % 5000) * 1024 / 5000) / 600;
    if (sample->position.y != yy + 6) { *keep = false; return ARGAND_RESULT_OK; }
    uint32_t hue;
    const ArgandResult r = argand_pm_hue(m, ms, i, &hue);
    if (r != ARGAND_RESULT_OK) return r;
    *out = argand_pm_cell(0x2584, hue, argand_pm_flat(argand_pm_scalar(sample->below.glyph), argand_pm_of(sample->below.style.foreground),
                                                      argand_pm_of(sample->below.style.background)));
    return ARGAND_RESULT_OK;
}

/* ---- a breathing cursor ---- */

ArgandResult argand_caret_breathe(void *user, ArgandCaretState *caret)
{
    static const ArgandCaretBreath stock = {.base = .25, .amplitude = .15, .still = .4, .period_us = 4320000};
    const ArgandCaretBreath *b = user ? user : &stock;
    if (!caret || !b->period_us || !isfinite(b->base) || !isfinite(b->amplitude) || !isfinite(b->still))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const double degrees = fmod((double)caret->now / ((double)b->period_us / 360.0), 360.0);
    caret->tint_alpha = caret->motion == ARGAND_MOTION_FULL ? b->base + b->amplitude * argand_sin(degrees * 3.14159265358979323846 / 180.0) :
                                                          b->still;
    return ARGAND_RESULT_OK;
}

/* ---- the stock materials ---- */

typedef enum Member {
    M_EFFECT, M_LAYOUT, M_STARS, M_DENSITY, M_GLYPHS, M_STAR_PERIOD, M_STAR_RANGE, M_STAR_DUTY, M_STAR_ATTACK,
    M_PERIOD, M_SATURATION, M_BRIGHTNESS, M_ROW_SPEED, M_ROW_SATURATION, M_ROW_BRIGHTNESS, M_ANGLE, M_SCALE,
    M_WAVE, M_HUE_STEP, M_HUE_SPEED, M_HUE_SATURATION, M_PIXELS, M_CURSOR, M_MODAL, M_COLOR
} Member;
typedef struct Setting { Member member; int32_t value; } Setting;
typedef struct Stock {
    const char *name, *description, *text;
    Setting settings[12];
    int count;
    ArgandRgba palette[8];          /* The stock materials' own; a material points at them. */
    uint32_t palette_count;
    ArgandRgba stars[8];
    uint32_t star_count;
} Stock;
#define C(h) {(uint8_t)((h) >> 16), (uint8_t)((h) >> 8), (uint8_t)(h), 255}

static const char WONDER[] = "leave room for wonder.";
#define CAPTION_TEXT(text) {text, sizeof text - 1}
static const ArgandByteView CAPTIONS[ARGAND_PROMPT_MATERIAL_CAPTIONS] = {
    [ARGAND_PROMPT_CAPTION_MARK] = CAPTION_TEXT(">"), [ARGAND_PROMPT_CAPTION_TITLE] = CAPTION_TEXT("ARGAND / PROMPT SURFACE"),
    [ARGAND_PROMPT_CAPTION_ABOVE] = CAPTION_TEXT("  leave room for the unexpected."), [ARGAND_PROMPT_CAPTION_BELOW] = CAPTION_TEXT("  a little light. a little mischief."),
    [ARGAND_PROMPT_CAPTION_FOOTER] = CAPTION_TEXT("motion 30 Hz   /   data is event-driven"),
    [ARGAND_PROMPT_CAPTION_HEADING] = CAPTION_TEXT(" ARGAND / MATERIAL PLAYGROUND "), [ARGAND_PROMPT_CAPTION_COLLECTION] = CAPTION_TEXT("COLLECTION"),
    [ARGAND_PROMPT_CAPTION_MENU] = CAPTION_TEXT("Star nursery"), [ARGAND_PROMPT_CAPTION_MENU + 1] = CAPTION_TEXT("Prompt surfaces"),
    [ARGAND_PROMPT_CAPTION_MENU + 2] = CAPTION_TEXT("Liquid chrome"), [ARGAND_PROMPT_CAPTION_MENU + 3] = CAPTION_TEXT("Field instruments"),
    [ARGAND_PROMPT_CAPTION_MENU + 4] = CAPTION_TEXT("Quiet machinery"), [ARGAND_PROMPT_CAPTION_MENU + 5] = CAPTION_TEXT("Demoscene"),
    [ARGAND_PROMPT_CAPTION_SIGNAL] = CAPTION_TEXT("SIGNAL / LIVE VALUE"), [ARGAND_PROMPT_CAPTION_UNIT] = CAPTION_TEXT("%"),
    [ARGAND_PROMPT_CAPTION_RAIL] = CAPTION_TEXT("HALF-CELL LIGHT RAIL"), [ARGAND_PROMPT_CAPTION_GRAPH] = CAPTION_TEXT("BRAILLE INTERFERENCE / SYNTHETIC"),
    [ARGAND_PROMPT_CAPTION_CLOSING] = CAPTION_TEXT(" immediate data / unhurried light "),
    [ARGAND_PROMPT_CAPTION_MODAL_TITLE] = CAPTION_TEXT("A SMALL POCKET OF POSSIBILITY"),
    [ARGAND_PROMPT_CAPTION_MODAL_LINE] = CAPTION_TEXT("Keep the stars. Change everything else."),
    [ARGAND_PROMPT_CAPTION_MODAL_BUTTONS] = CAPTION_TEXT("[ keep exploring ]        [ close ]"),
    [ARGAND_PROMPT_CAPTION_RIBBON_TITLE] = CAPTION_TEXT("CHROMATIC TYPE / PHASE-LOCKED HUES"),
    [ARGAND_PROMPT_CAPTION_RIBBON_FOOTER] = CAPTION_TEXT("hue(i,t) = base + i * step + t * speed"),
    [ARGAND_PROMPT_CAPTION_SCOPE_TITLE] = CAPTION_TEXT(" FIELD INSTRUMENTS "), [ARGAND_PROMPT_CAPTION_SCOPE_LINE] = CAPTION_TEXT("synthetic interference / 2 x 4 subcells"),
    [ARGAND_PROMPT_CAPTION_SCOPE_VALUE] = CAPTION_TEXT("data /"),
};
#undef CAPTION_TEXT
static const Stock STOCK[] = {
    {"black-creme", "Warm black under a sparse field of mixed glyph stars, behind a labelled prompt.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 0}, {M_STARS, 1}, {M_DENSITY, 165}}, 4, {{0}}, 0, {{0}}, 0},
    {"lavender-hush", "Warm black under slow lavender braille stars.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 0}, {M_STARS, 1}, {M_GLYPHS, 1}, {M_DENSITY, 280}, {M_STAR_PERIOD, 2800},
      {M_STAR_RANGE, 8200}, {M_STAR_DUTY, 660}}, 8,
     {{0}}, 0, {C(0xb8a6c8), C(0x969dba), C(0xbcb0bf), C(0x98a8ba)}, 4},
    {"sage-embers", "Warm black with quick sage and ember punctuation sparks.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 0}, {M_STARS, 1}, {M_GLYPHS, 2}, {M_DENSITY, 170}, {M_STAR_ATTACK, 190},
      {M_STAR_DUTY, 400}, {M_STAR_PERIOD, 1800}, {M_STAR_RANGE, 5800}}, 9,
     {{0}}, 0, {C(0xa8b7a3), C(0xc5b69e), C(0xb5a092), C(0xa3b7b1)}, 4},
    {"liquid-linen", "A teal and rose gradient sliding sideways, brightest on the prompt's row.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 1}, {M_STARS, 0}, {M_PERIOD, 1800}, {M_BRIGHTNESS, 720}, {M_SCALE, 65}}, 6,
     {C(0x416d78), C(0x896273)}, 2, {{0}}, 0},
    {"diagonal-silk", "A diagonal gradient at 38 degrees in indigo, jade and plum.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 2}, {M_STARS, 0}, {M_PERIOD, 2400}, {M_ANGLE, 38}, {M_BRIGHTNESS, 690},
      {M_SCALE, 45}}, 7,
     {C(0x686a8f), C(0x43827b), C(0x906a7d)}, 3, {{0}}, 0},
    {"tidepool", "A rippling wave gradient in blues, sea green and violet.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 3}, {M_STARS, 0}, {M_PERIOD, 2200}, {M_BRIGHTNESS, 700}, {M_WAVE, 1100}}, 6,
     {C(0x526c91), C(0x497d73), C(0x8a6489)}, 3, {{0}}, 0},
    {"iris", "A gradient turning once every 9.4 s, in upper half blocks across the whole area.", WONDER,
     {{M_LAYOUT, 0}, {M_EFFECT, 4}, {M_STARS, 0}, {M_PIXELS, 1}, {M_PERIOD, 9400}, {M_BRIGHTNESS, 770},
      {M_SATURATION, 850}, {M_SCALE, 70}}, 8,
     {C(0x61639a), C(0x488980), C(0xaa7583), C(0x94815b)}, 4, {{0}}, 0},
    {"dusk-plasma", "A slow integer plasma in dusk violet, teal and gold, in upper half blocks.", WONDER,
     {{M_LAYOUT, 0}, {M_EFFECT, 5}, {M_STARS, 0}, {M_PIXELS, 1}, {M_PERIOD, 16000}, {M_BRIGHTNESS, 720},
      {M_SATURATION, 920}, {M_SCALE, 54}}, 8,
     {C(0x775583), C(0x426f76), C(0x806579), C(0x807247)}, 4, {{0}}, 0},
    {"nebula", "A dim plasma under dense stars, even across every row.", WONDER,
     {{M_LAYOUT, 1}, {M_EFFECT, 5}, {M_STARS, 1}, {M_DENSITY, 220}, {M_PIXELS, 0}, {M_PERIOD, 13000},
      {M_BRIGHTNESS, 490}, {M_ROW_BRIGHTNESS, 1000}, {M_ROW_SATURATION, 1000}, {M_ROW_SPEED, 1000}}, 10,
     {{0}}, 0, {{0}}, 0},
    {"chromatic-type", "Each typed character in the next hue, an orbiting braille cursor and a hue wave below.",
     "the world is your burrito.",
     {{M_LAYOUT, 3}, {M_EFFECT, 0}, {M_STARS, 1}, {M_DENSITY, 80}, {M_HUE_STEP, 27}, {M_HUE_SPEED, 24},
      {M_HUE_SATURATION, 470}, {M_CURSOR, 3}}, 8,
     {{0}}, 0, {{0}}, 0},
    {"quiet-machinery", "A framed playground: menu, live bars, a braille interference graph and an input row.", WONDER,
     {{M_LAYOUT, 2}, {M_EFFECT, 5}, {M_STARS, 1}, {M_DENSITY, 45}, {M_BRIGHTNESS, 160}, {M_PERIOD, 18000},
      {M_HUE_STEP, 8}, {M_HUE_SPEED, 12}}, 8,
     {{0}}, 0, {{0}}, 0},
    {"small-pocket", "The playground dimmed beneath a modal panel with a dotted bar and two buttons.", WONDER,
     {{M_LAYOUT, 2}, {M_EFFECT, 5}, {M_STARS, 1}, {M_DENSITY, 120}, {M_BRIGHTNESS, 330}, {M_PERIOD, 14000},
      {M_MODAL, 1}, {M_HUE_STEP, 10}, {M_HUE_SPEED, 20}}, 9,
     {{0}}, 0, {{0}}, 0},
    {"pearl-signal", "A field instrument: a framed braille interference graph and a live bar over a pale gradient.", WONDER,
     {{M_LAYOUT, 4}, {M_EFFECT, 1}, {M_STARS, 0}, {M_BRIGHTNESS, 140}, {M_PERIOD, 20000}, {M_HUE_STEP, 8},
      {M_HUE_SPEED, 15}}, 7,
     {{0}}, 0, {{0}}, 0},
    {"split-light", "A diagonal gradient in left half blocks, each cell split in two.", WONDER,
     {{M_LAYOUT, 0}, {M_EFFECT, 2}, {M_STARS, 0}, {M_PIXELS, 2}, {M_PERIOD, 7000}, {M_BRIGHTNESS, 730},
      {M_SCALE, 28}, {M_SATURATION, 950}}, 8,
     {C(0x457987), C(0x9a6786), C(0x9a824b), C(0x4e7e71)}, 4, {{0}}, 0},
    {"braille-field", "A plasma drawn as raised braille dots over the base.", WONDER,
     {{M_LAYOUT, 0}, {M_EFFECT, 5}, {M_STARS, 0}, {M_PIXELS, 4}, {M_PERIOD, 14000}, {M_BRIGHTNESS, 430},
      {M_SCALE, 38}}, 7,
     {{0}}, 0, {{0}}, 0},
    {"plasma-360", "A plasma colored by three phase-shifted sines, in upper half blocks.", WONDER,
     {{M_LAYOUT, 0}, {M_EFFECT, 5}, {M_COLOR, 2}, {M_STARS, 0}, {M_PIXELS, 1}, {M_PERIOD, 14000},
      {M_BRIGHTNESS, 570}, {M_SATURATION, 480}, {M_SCALE, 60}}, 9,
     {{0}}, 0, {{0}}, 0},
};
enum { STOCK_COUNT = sizeof(STOCK) / sizeof(*STOCK) };

size_t argand_prompt_material_count(void) { return STOCK_COUNT; }

ArgandResult argand_prompt_material_info(size_t index, ArgandNameInfo *out)
{
    if (!out || index >= STOCK_COUNT) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandNameInfo){STOCK[index].name, STOCK[index].description};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_prompt_material_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < STOCK_COUNT; i++)
        if (!strcmp(STOCK[i].name, name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

/* What every stock material starts from. */
static ArgandPromptMaterial defaults(void)
{
    static const ArgandRgba palette[4] = {C(0x654f72), C(0x356a6a), C(0x735569), C(0x817451)};
    static const ArgandRgba stars[6] = {C(0xb6a4c4), C(0x9fb9b0), C(0xc7bca7), C(0x9cacca), C(0xc6a0aa), C(0xadbdbb)};
    ArgandPromptMaterial m;
    memset(&m, 0, sizeof m);
    m.effect = ARGAND_PATTERN_SOLID;
    m.layout = ARGAND_PROMPT_LAYOUT_PROMPT;
    m.seed = 73419;
    m.period_ms = 3200;
    m.angle = 32;
    m.scale = 42;
    m.aspect = 2000;
    m.wave_amplitude = 650;
    m.base_hue = 220;
    m.saturation = 700;
    m.brightness = 500;
    m.grain = 12;
    m.palette = palette;
    m.palette_count = 4;
    m.focus_row = -1;
    m.row_speed = 500;
    m.row_saturation = 620;
    m.row_brightness = 860;
    m.stars = true;
    m.star_density = 135;
    m.star_period_ms = 1600;
    m.star_period_range_ms = 6400;
    m.star_duty = 500;
    m.star_attack = 350;
    m.star_floor = 25;
    m.star_peak = 1000;
    m.star_palette = stars;
    m.star_palette_count = 6;
    m.foreground = argand_pm_rgba(0xd6ccbc);
    m.base = argand_pm_rgba(0x11100e);
    m.hue_step = 23;
    m.hue_speed = 35;
    m.hue_saturation = 430;
    m.hue_brightness = 780;
    m.text_scrim = 180;
    m.motion = true;
    m.border = ARGAND_BORDER_ROUNDED;
    m.selection = 2;
    m.value = 630;
    return m;
}

static void apply(ArgandPromptMaterial *m, Setting s)
{
    const int32_t v = s.value;
    switch (s.member) {
        case M_EFFECT: m->effect = (ArgandPattern)v; break;
        case M_LAYOUT: m->layout = (ArgandPromptMaterialLayout)v; break;
        case M_STARS: m->stars = v != 0; break;
        case M_DENSITY: m->star_density = v; break;
        case M_GLYPHS: m->star_glyphs = (ArgandPromptMaterialStarGlyphs)v; break;
        case M_STAR_PERIOD: m->star_period_ms = (uint32_t)v; break;
        case M_STAR_RANGE: m->star_period_range_ms = (uint32_t)v; break;
        case M_STAR_DUTY: m->star_duty = v; break;
        case M_STAR_ATTACK: m->star_attack = v; break;
        case M_PERIOD: m->period_ms = (uint32_t)v; break;
        case M_SATURATION: m->saturation = v; break;
        case M_BRIGHTNESS: m->brightness = v; break;
        case M_ROW_SPEED: m->row_speed = v; break;
        case M_ROW_SATURATION: m->row_saturation = v; break;
        case M_ROW_BRIGHTNESS: m->row_brightness = v; break;
        case M_ANGLE: m->angle = v; break;
        case M_SCALE: m->scale = v; break;
        case M_WAVE: m->wave_amplitude = v; break;
        case M_HUE_STEP: m->hue_step = v; break;
        case M_HUE_SPEED: m->hue_speed = v; break;
        case M_HUE_SATURATION: m->hue_saturation = v; break;
        case M_PIXELS: m->pixels = (ArgandPromptMaterialPixels)v; break;
        case M_CURSOR: m->cursor = (ArgandPromptMaterialCursor)v; break;
        case M_MODAL: m->modal = v != 0; break;
        case M_COLOR: m->color = (ArgandPatternColor)v; break;
    }
}

#undef C

ArgandResult argand_prompt_material_stock(const char *name, ArgandPromptMaterial *out)
{
    size_t index;
    if (!out || argand_prompt_material_find(name, &index) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Stock *s = &STOCK[index];
    ArgandPromptMaterial m = defaults();
    for (int i = 0; i < s->count; i++) apply(&m, s->settings[i]);
    if (s->palette_count) {
        m.palette = s->palette;
        m.palette_count = s->palette_count;
    }
    if (s->star_count) {
        m.star_palette = s->stars;
        m.star_palette_count = s->star_count;
    }
    /* The materials drawn around a prompt fall off from its row. */
    m.bands = m.layout == ARGAND_PROMPT_LAYOUT_PROMPT;
    m.text = (ArgandByteView){s->text, strlen(s->text)};
    m.captions = CAPTIONS;
    m.caption_count = ARGAND_PROMPT_MATERIAL_CAPTIONS;
    *out = m;
    return ARGAND_RESULT_OK;
}

static bool within(int64_t v, int64_t lo, int64_t hi) { return v >= lo && v <= hi; }

bool argand_prompt_material_valid(const ArgandPromptMaterial *m)
{
    if (!m) return false;
    if ((unsigned)m->effect > ARGAND_PATTERN_PLASMA || (unsigned)m->color > ARGAND_PATTERN_COLOR_RGB_SINE ||
        (unsigned)m->pixels > ARGAND_PROMPT_PIXELS_BRAILLE || (unsigned)m->layout > ARGAND_PROMPT_LAYOUT_SCOPE ||
        (unsigned)m->cursor > ARGAND_PROMPT_CURSOR_ORBIT || (unsigned)m->star_glyphs > ARGAND_PROMPT_STARS_CUSTOM)
        return false;
    if (m->border != ARGAND_BORDER_ROUNDED && m->border != ARGAND_BORDER_SQUARE && m->border != ARGAND_BORDER_DOUBLE &&
        m->border != ARGAND_BORDER_HEAVY)
        return false;
    if (!within(m->origin_x, -1000000, 1000000) || !within(m->origin_y, -1000000, 1000000) ||
        !within(m->period_ms, 1, 86400000) || !within(m->phase, -360000, 360000) || !within(m->angle, -360000, 360000) ||
        !within(m->base_hue, -360000, 360000) || !within(m->scale, 1, 65536) || !within(m->aspect, 1, 100000) ||
        !within(m->wave_amplitude, 0, 100000) || !within(m->saturation, 0, 1000) || !within(m->brightness, 0, 1000) ||
        !within(m->grain, 0, 1000) || !m->palette_count || !m->palette ||
        !within(m->focus_row, -1, 1000000) || !within(m->row_speed, 1, 1000000) || !within(m->row_saturation, 0, 1000) ||
        !within(m->row_brightness, 0, 1000) || !within(m->star_density, 0, 1000) ||
        (m->glyph_count && !m->glyphs) || !within(m->star_period_ms, 1, 1000000) ||
        !within(m->star_period_range_ms, 0, 1000000) || !within(m->star_duty, 0, 1000) ||
        !within(m->star_attack, 0, 1000) || !within(m->star_floor, 0, 1000) || !within(m->star_peak, 0, 1000) ||
        !m->star_palette_count || !m->star_palette || !within(m->hue_step, -360000, 360000) ||
        !within(m->hue_speed, -360000, 360000) || !within(m->hue_saturation, 0, 1000) ||
        !within(m->hue_brightness, 0, 1000) || !within(m->text_scrim, 0, 1000) || !within(m->value, 0, 1000000))
        return false;
    if (m->text.count && (!m->text.data || argand_utf8_validate(m->text, NULL) != ARGAND_RESULT_OK)) return false;
    if (m->caption_count > ARGAND_PROMPT_MATERIAL_CAPTIONS || (m->caption_count && !m->captions)) return false;
    for (uint32_t i = 0; i < m->caption_count; i++)
        if (m->captions[i].count && (!m->captions[i].data || argand_utf8_validate(m->captions[i], NULL) != ARGAND_RESULT_OK)) return false;
    return true;
}
