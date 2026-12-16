/* The Spatial Atelier application: the example's integer-free painter
 * over the screen, cell by cell, in drawing order. */
#include "application.h"
#include "look_math.h"

#include <argand/numeric.h>

#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    t = look_clamp(t, 0, 1);
    uint32_t out = 0;
    for (int k = 0; k < 24; k += 8) {
        const double av = (a >> k) & 255, bv = (b >> k) & 255;
        out |= (uint32_t)look_floor(av * (1 - t) + bv * t + .5) << k;
    }
    return out;
}

static uint32_t flat(const UiCell *c)
{
    return c->glyph == 0x2580 || c->glyph == 0x2584 || c->glyph == 0x258c || c->glyph == 0x2590 ? mix(c->fg, c->bg, .5) : c->bg;
}

/* A background: the glyph cleared, its color mixed in. */
static void fill(UiCell *c, uint32_t color, double alpha)
{
    c->glyph = 32;
    c->fg = color;
    c->bg = mix(c->bg, color, alpha);
}

/* A glyph over the color the cell reads as. */
static void put(UiCell *c, uint32_t glyph, uint32_t color, double alpha)
{
    const uint32_t b = flat(c);
    *c = (UiCell){glyph, mix(b, color, alpha), b};
}

static bool stage_glyph(uint32_t g)
{
    return (g >= 32 && g <= 126) || (g >= 161 && g <= 767 && g != 173) || (g >= 880 && g <= 1023) || (g >= 8208 && g <= 8231) ||
           (g >= 8592 && g <= 8959) || (g >= 9472 && g <= 9724) || (g >= 10240 && g <= 10495) || g == 8962 || g == 8976 ||
           g == 9733 || g == 9734 || g == 9744 || g == 9745 || g == 10022 || g == 10023 || g == 10038 || g == 10041;
}

static double random_at(uint32_t seed, uint32_t i) { return look_hash(seed ^ ((i + 1u) * 2654435769u)) / 4294967296.0; }

/* FNV-1a over "x:y" in decimal, then the engine hash. */
static uint32_t coordinate_hash(uint32_t x, uint32_t y)
{
    char digits[16];
    uint32_t h = 2166136261u;
    for (int pass = 0; pass < 2; pass++) {
        int n = 0;
        uint32_t v = pass ? y : x;
        do { digits[n++] = (char)('0' + v % 10); v /= 10; } while (v);
        while (n) h = (h ^ (unsigned char)digits[--n]) * 16777619u;
        if (!pass) h = (h ^ ':') * 16777619u;
    }
    return look_hash(h);
}

static size_t scalars(const char *text, uint32_t *out, size_t capacity)
{
    size_t n = 0;
    for (size_t i = 0; text && text[i] && n < capacity;) {
        const unsigned char b = (unsigned char)text[i];
        const size_t len = b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : b >= 0xc0 ? 2 : 1;
        uint32_t v = len == 1 ? b : len == 2 ? b & 31u : len == 3 ? b & 15u : b & 7u;
        for (size_t k = 1; k < len && text[i + k]; k++) v = (v << 6) | ((unsigned char)text[i + k] & 63u);
        out[n++] = v;
        i += len;
    }
    return n;
}

static UiCell cell_of(const ArgandShadeCell *c)
{
    return (UiCell){ui_decode(c->glyph), packed(c->style.foreground), packed(c->style.background)};
}

/* ---- the field and the stars ---- */

typedef struct Ground { Application *app; char glyph[4]; } Ground;

static ArgandResult ground_shade(void *context, const ArgandShadeSample *s, ArgandShadeCell *out, bool *keep)
{
    Ground *g = context;
    Application *app = g->app;
    ArgandShadeSample at = *s;
    at.now = app->now;
    ArgandResult r = argand_window_background_shade(app->background, &at, out, keep);
    const int32_t x = s->position.x, y = s->position.y;
    if (r || y < 4 || y >= (int32_t)s->size.rows - 6 || !app->star_glyph_count) return r;
    const uint32_t seed = coordinate_hash((uint32_t)x, (uint32_t)y);
    if (random_at(seed, 0) > app->star_density) return ARGAND_RESULT_OK;
    const double time = (double)app->now / 1000000.0, period = 3 + random_at(seed, 2) * 6;
    double phase = time / period + random_at(seed, 3);
    phase -= look_floor(phase);
    double alpha = argand_sin(phase * LOOK_PI);
    alpha *= alpha;
    alpha *= alpha;
    alpha *= alpha;
    alpha *= .7;
    UiCell c = cell_of(out);
    put(&c, app->star_glyphs[seed % app->star_glyph_count], palette_ink(argand_window_background_palette(app->background), seed % 360), alpha);
    *out = (ArgandShadeCell){.glyph = {g->glyph, ui_encode(c.glyph, g->glyph)}, .columns = 1, .style = {.foreground = RGB(c.fg), .background = RGB(c.bg)}};
    return ARGAND_RESULT_OK;
}

ArgandResult application_backdrop(const UiTarget *target, Application *app, ArgandCellSize screen)
{
    /* The application's own stars replace the field's twinkle: the
     * background is made with ARGAND_WINDOW_BACKGROUND_NO_STARS. */
    Ground g = {app, {0}};
    return ui_shade(target, (ArgandCellRect){{0, 0}, screen}, ground_shade, &g);
}

/* ---- the chrome ---- */

typedef struct Tab { uint32_t title[192]; size_t count; int mode; bool selected; } Tab;

typedef struct Chrome {
    const Application *app;
    Tab *tabs;
    size_t tab_count;
    int size;
    uint32_t fps[64], draft[2048];
    size_t fps_count, draft_count, draft_start;
    char glyph[4];
} Chrome;

/* text at (x, y): the glyph of this cell, if it is one of them. */
static void text_at(UiCell *c, ArgandCellPoint p, int32_t x, int32_t y, const uint32_t *text, size_t n, uint32_t color, double alpha)
{
    if (p.y == y && p.x >= x && (size_t)(p.x - x) < n) put(c, text[p.x - x], color, alpha);
}

static void ascii_at(UiCell *c, ArgandCellPoint p, int32_t x, int32_t y, const char *text, uint32_t color, double alpha, int limit)
{
    if (p.y != y || p.x < x || p.x - x >= limit || (size_t)(p.x - x) >= strlen(text)) return;
    put(c, (unsigned char)text[p.x - x], color, alpha);
}

static ArgandResult chrome_shade(void *context, const ArgandShadeSample *s, ArgandShadeCell *out, bool *keep)
{
    Chrome *ch = context;
    (void)keep;
    const Palette *p = argand_window_background_palette(ch->app->background);
    const ArgandCellPoint at = s->position;
    const int32_t W = (int32_t)s->size.columns, H = (int32_t)s->size.rows;
    UiCell c = {ui_decode(s->below.glyph), packed(s->below.style.foreground), packed(s->below.style.background)};
    static const char *const modes[3] = {"FOCUS / RESTORE", "MINIMIZED / RESTORE", "CLOSED / RESTORE"};
    for (size_t i = 0; i < ch->tab_count; i++) {
        const Tab *t = &ch->tabs[i];
        const int32_t x = 3 + (int32_t)i * ch->size, y = H - 7;
        if ((at.y == y || at.y == y + 1) && at.x >= x && at.x < W - 2 && at.x < x + ch->size - 1)
            fill(&c, t->selected ? 0x34464b : 0x222230, .97);
        text_at(&c, at, x + 1, y, t->title, t->count, palette_ink(p, t->mode ? 55 : 185), 1);
        ascii_at(&c, at, x + 1, y + 1, modes[t->mode], palette_ink(p, 280), .65, 100);
    }
    if (at.y < 4) fill(&c, 0x0d0f17, 1);
    if (at.y >= H - 5) fill(&c, 0x10131d, 1);
    ascii_at(&c, at, 2, 1, "ARGAND / SPATIAL ATELIER", palette_ink(p, 180), 1, 100);
    if (W > 100) text_at(&c, at, W - 54, 1, ch->fps, ch->fps_count, palette_ink(p, 285), .85);
    ascii_at(&c, at, 2, 3, "Windows, surfaces and tools.", palette_ink(p, 210), .65, W - 4);
    if (at.x == 3 && at.y == H - 4) put(&c, '>', palette_ink(p, 185), 1);
    for (size_t i = ch->draft_start; i < ch->draft_count; i++)
        if (at.y == H - 4 && at.x == 5 + (int32_t)(i - ch->draft_start))
            put(&c, ch->draft[i], palette_ink(p, (double)(i - ch->draft_start) * 13 + ch->app->hue_offset), 1);
    if (at.y == H - 4 && at.x == 5 + (int32_t)(ch->draft_count - ch->draft_start)) put(&c, 0x258f, palette_ink(p, 180), 1);
    ascii_at(&c, at, 3, H - 2, "SPACE pause on stage  /  H home  /  ? controls", palette_ink(p, 215), .52, W - 6);
    if (!stage_glyph(c.glyph)) c.glyph = '?';
    *out = (ArgandShadeCell){.glyph = {ch->glyph, ui_encode(c.glyph, ch->glyph)}, .columns = 1, .style = {.foreground = RGB(c.fg), .background = RGB(c.bg)}};
    return ARGAND_RESULT_OK;
}

ArgandResult application_chrome(const UiTarget *target, Application *app, ArgandCellSize screen)
{
    Chrome *ch = calloc(1, sizeof *ch);
    Tab *tabs = app->tab_count ? calloc(app->tab_count, sizeof *tabs) : NULL;
    if (!ch || (app->tab_count && !tabs)) { free(ch); free(tabs); return ARGAND_RESULT_ALLOCATION_FAILED; }
    ch->app = app;
    ch->tabs = tabs;
    ch->tab_count = app->tab_count;
    const double per = app->tab_count ? look_floor(((double)screen.columns - 6) / (double)app->tab_count) : 12;
    ch->size = (int)(per > 12 ? per : 12);
    for (size_t i = 0; i < app->tab_count; i++) {
        Tab *t = &tabs[i];
        t->mode = app->tabs[i].mode;
        t->selected = app->tabs[i].selected;
        t->title[0] = t->mode ? 0x25b1 : 0x25a3;
        t->title[1] = ' ';
        t->count = 2 + scalars(app->tabs[i].title, t->title + 2, 160);
        if ((int)t->count > ch->size - 3) t->count = ch->size - 3 > 0 ? (size_t)(ch->size - 3) : 0;
    }
    const int fps = (int)look_floor(app->fps + .5);
    if (fps >= 100) ch->fps[ch->fps_count++] = '0' + (uint32_t)(fps / 100);
    if (fps >= 10) ch->fps[ch->fps_count++] = '0' + (uint32_t)(fps / 10 % 10);
    ch->fps[ch->fps_count++] = '0' + (uint32_t)(fps % 10);
    ch->fps_count += scalars(" FPS TARGET   OKLCh", ch->fps + ch->fps_count, 64 - ch->fps_count);
    ch->draft_count = scalars(app->draft, ch->draft, 2048);
    const long width = (long)screen.columns - 10, start = (long)ch->draft_count - (width > 1 ? width : 1);
    ch->draft_start = start > 0 ? (size_t)start : 0;
    const ArgandResult r = ui_shade(target, (ArgandCellRect){{0, 0}, screen}, chrome_shade, ch);
    free(tabs);
    free(ch);
    return r;
}
