/* The catalog prompt: the prompt op's shared controls, the document (draft,
 * input, paste and the editing keys), the prompt appearance's cursor, and
 * the catalog clock's pause.
 *
 * The document is kept as code points in the element
 * "old.prompt-state" (with the appearance), so every edit applies to the
 * document earlier commands left and rolls back with the scene. The shell's stock
 * prompt shows it: the element "old.prompt-view" carries its options (the
 * prompt-catalog example's compact look, the document as an accepted
 * draft, the appearance's caret) and the rows the scene viewport loses to
 * it, and the shell applies both (vocabulary.c shell_sync). A draft or
 * typed text spawns silk-tide surface fields at the glyphs' cells,
 * through the field op. */
#include "screen.h"

#include <argand/layout.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROMPT 8192

typedef struct Appearance {
    int cursor, shape, color_mode;
    uint32_t glyph, color, color2;
    double blink_ms, duty, color_period_ms;
    int weather, style, paste;
    double intensity, life_ms, speed;
} Appearance;

typedef struct PromptState {
    int count, caret, anchor;
    uint32_t glyphs[MAX_PROMPT];
    Appearance look;
} PromptState;

static size_t encode(uint32_t c, char *out)
{
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xc0 | c >> 6); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { out[0] = (char)(0xe0 | c >> 12); out[1] = (char)(0x80 | ((c >> 6) & 63)); out[2] = (char)(0x80 | (c & 63)); return 3; }
    out[0] = (char)(0xf0 | c >> 18); out[1] = (char)(0x80 | ((c >> 12) & 63)); out[2] = (char)(0x80 | ((c >> 6) & 63)); out[3] = (char)(0x80 | (c & 63));
    return 4;
}

static int decode(ArgandByteView s, uint32_t *out, int capacity)
{
    const unsigned char *b = (const unsigned char *)s.data;
    int n = 0;
    for (size_t i = 0; i < s.count;) {
        uint32_t c = b[i];
        const int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        c &= extra == 3 ? 7 : extra == 2 ? 15 : extra == 1 ? 31 : 127;
        for (int k = 1; k <= extra && i + k < s.count; ++k) c = (c << 6) | (b[i + k] & 63);
        if (n < capacity) out[n] = c;
        n++;
        i += 1 + extra;
    }
    return n;
}

/* ---- state ---- */

static double num(const ArgandJson *j, uint32_t at, const char *name, double fallback)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static void state_read(ArgandSceneContext *c, PromptState *p)
{
    memset(p, 0, sizeof *p);
    p->anchor = -1;
    const ArgandJson *r = catalog_record(c, "old.prompt-state");
    const uint32_t s = r ? argand_json_field(r, 0, "state") : ARGAND_JSON_NONE;
    if (s == ARGAND_JSON_NONE) return;
    const uint32_t glyphs = argand_json_field(r, s, "glyphs");
    for (uint32_t g = glyphs == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(r, glyphs); g != ARGAND_JSON_NONE && p->count < MAX_PROMPT;
         g = argand_json_after(r, glyphs, g))
        p->glyphs[p->count++] = (uint32_t)argand_json_token(r, g)->number;
    p->caret = (int)num(r, s, "caret", 0);
    p->anchor = (int)num(r, s, "anchor", -1);
    const uint32_t look = argand_json_field(r, s, "look");
    Appearance *a = &p->look;
    a->cursor = (int)num(r, look, "cursor", 0); a->shape = (int)num(r, look, "shape", 0); a->color_mode = (int)num(r, look, "colorMode", 0);
    a->glyph = (uint32_t)num(r, look, "glyph", 0); a->color = (uint32_t)num(r, look, "color", 0); a->color2 = (uint32_t)num(r, look, "color2", 0);
    a->blink_ms = num(r, look, "blinkMs", 0); a->duty = num(r, look, "duty", 0); a->color_period_ms = num(r, look, "colorPeriodMs", 0);
    a->weather = (int)num(r, look, "weather", 0); a->style = (int)num(r, look, "style", 0); a->paste = (int)num(r, look, "paste", 0);
    a->intensity = num(r, look, "intensity", 0); a->life_ms = num(r, look, "lifeMs", 0); a->speed = num(r, look, "speed", 0);
}

/* The catalog prompt op's shared controls (state.c defaults). */
typedef struct Controls { int active, mode; double alpha; int min_rows, max_rows; } Controls;

static Controls controls(ArgandSceneContext *c)
{
    const ArgandJson *r = catalog_record(c, "old.prompt");
    char mode[16];
    catalog_text(r, "mode", mode, sizeof mode, "marquee");
    return (Controls){.active = catalog_bool(r, "active", true), .mode = strcmp(mode, "grow") ? 0 : 1,
                      .alpha = catalog_number(r, "alpha", .22), .min_rows = (int)catalog_number(r, "minRows", 1),
                      .max_rows = (int)catalog_number(r, "maxRows", 8)};
}

/* Prompt lines and rows for the compact modes. */
static int prompt_rows(const PromptState *p, const Controls *k, CatalogSize size)
{
    if (!k->active) return 0;
    if (k->mode == 0) return 1;
    const int width = (int)size.columns - 4 > 0 ? (int)size.columns - 4 : 1;
    int line = 1, col = 0;
    for (int i = 0; i < p->count; i++) {
        if (p->glyphs[i] == 10) { line++; col = 0; }
        else { if (col >= width) { line++; col = 0; } col++; }
    }
    int rows = line < k->min_rows ? k->min_rows : line > k->max_rows ? k->max_rows : line;
    const int visible = size.rows > 5 ? (int)size.rows - 5 : 1;
    return rows < visible ? rows : visible;
}

/* Prompt coordinates for the compact modes with the scalar layout. */
static void coordinates(const PromptState *p, const Controls *k, CatalogSize size, int index, int *x, int *y)
{
    const int columns = (int)size.columns - 4 > 0 ? (int)size.columns - 4 : 1, rows = prompt_rows(p, k, size);
    const int top = (int)size.rows - rows - 2;
    if (k->mode == 0) {
        const int start = p->caret > columns ? p->caret - columns : 0;
        *x = 2 + index - start;
        *y = top;
        return;
    }
    int row = 0, column = 0;
    for (int i = 0; i <= index; i++) {
        *x = column >= columns ? 0 : column;
        *y = row + (column >= columns);
        if (i == index) break;
        if (p->glyphs[i] == 10) { row++; column = 0; }
        else { if (column >= columns) { row++; column = 0; } column++; }
    }
    *y += top;
}

static void put_glyph_json(CatalogText *t, uint32_t g)
{
    char bytes[4];
    const size_t n = encode(g, bytes);
    catalog_put_string(t, bytes, n);
}

/* The shell prompt's options for the state: the example's compact look. */
static void put_view(ArgandSceneContext *c, CatalogText *t, const PromptState *p, const Controls *k)
{
    const CatalogSize size = catalog_size(c);
    const int rows = prompt_rows(p, k, size);
    catalog_put(t, "{\"op\":\"catalog.prompt-view\",\"id\":\"old.prompt-view\",\"parent\":\"shell.records\",\"active\":%s,\"rows\":%d,\"prompt\":{",
                k->active ? "true" : "false", rows);
    const int visible = size.rows > 5 ? (int)size.rows - 5 : 1;
    catalog_put(t, "\"flow\":\"%s\",\"insets\":{\"left\":2,\"right\":%d},\"fill\":{\"color\":\"#0b121b\",\"alpha\":%.17g},\"keys\":[],",
                k->mode ? "grow" : "marquee", k->mode ? 2 : 1, k->alpha);
    catalog_put(t, "\"minRows\":%d,\"maxRows\":%d,", k->min_rows, k->max_rows < visible ? k->max_rows : visible);
    size_t caret_byte = 0;
    catalog_put(t, "\"draft\":{\"text\":\"");
    for (int i = 0; i < p->count; i++) {
        char bytes[4];
        const size_t n = encode(p->glyphs[i], bytes);
        if (i < p->caret) caret_byte += n;
        if (p->glyphs[i] == '"' || p->glyphs[i] == '\\') catalog_put(t, "\\%c", (int)p->glyphs[i]);
        else if (p->glyphs[i] < 0x20) catalog_put(t, "\\u%04x", (unsigned)p->glyphs[i]);
        else catalog_put(t, "%.*s", (int)n, bytes);
    }
    catalog_put(t, "\",\"caret\":%zu}", caret_byte);
    const Appearance *a = &p->look;
    if (a->cursor) {
        static const uint32_t glyphs[] = {32, 32, 0x2588, 0x258c, 0x2581, 0x2502, 0x2801, 32};
        static const char *const inks[] = {"fixed", "pulse", "cycle"};
        catalog_put(t, ",\"caret\":{\"shape\":\"%s\",\"glyph\":", a->shape == 1 ? "hidden" : "glyph");
        put_glyph_json(t, a->shape == 7 ? a->glyph : glyphs[a->shape]);
        catalog_put(t, ",\"color\":\"#%06x\",\"secondary\":\"#%06x\",\"alpha\":1,\"ink\":\"%s\",\"inkPeriodUs\":%.0f,\"blinkUs\":%.0f,\"duty\":%.17g",
                    a->color, a->color2, inks[a->color_mode],
                    /* The pulse turns cos() of the period phase in degrees through
                     * 2 pi: a period 180 / pi times the authored one (prompt-catalog). */
                    a->color_mode == 1 ? floor(a->color_period_ms * 1000 * 180 / 3.14159265358979323846 + .5) : a->color_period_ms * 1000,
                    a->blink_ms * 1000, a->duty);
        if (a->shape == 6)
            catalog_put(t, ",\"frames\":{\"glyphs\":[\"\\u2801\",\"\\u2808\",\"\\u2810\",\"\\u2820\",\"\\u2880\",\"\\u2840\",\"\\u2804\",\"\\u2802\"],"
                           "\"stepUs\":100000}");
        catalog_put(t, "}");
    }
    catalog_put(t, "}}");
}

static ArgandResult state_write(ArgandSceneContext *c, const PromptState *p)
{
    CatalogText t = {0};
    catalog_put(&t, "[{\"op\":\"catalog.prompt-state\",\"id\":\"old.prompt-state\",\"parent\":\"shell.records\",\"state\":{\"glyphs\":[");
    for (int i = 0; i < p->count; i++) catalog_put(&t, "%s%u", i ? "," : "", p->glyphs[i]);
    const Appearance *a = &p->look;
    catalog_put(&t, "],\"caret\":%d,\"anchor\":%d,\"look\":{\"cursor\":%d,\"shape\":%d,\"colorMode\":%d,\"glyph\":%u,\"color\":%u,\"color2\":%u,"
                    "\"blinkMs\":%.17g,\"duty\":%.17g,\"colorPeriodMs\":%.17g,\"weather\":%d,\"style\":%d,\"paste\":%d,\"intensity\":%.17g,"
                    "\"lifeMs\":%.17g,\"speed\":%.17g}}},",
                p->caret, p->anchor, a->cursor, a->shape, a->color_mode, a->glyph, a->color, a->color2, a->blink_ms, a->duty,
                a->color_period_ms, a->weather, a->style, a->paste, a->intensity, a->life_ms, a->speed);
    const Controls k = controls(c);
    put_view(c, &t, p, &k);
    catalog_put(&t, "]");
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : catalog_shell(c);
}

ArgandResult screen_prompt_follow(ArgandSceneContext *c)
{
    if (!catalog_record(c, "old.prompt-view")) return ARGAND_RESULT_OK;
    static PromptState p;
    state_read(c, &p);
    const Controls k = controls(c);
    CatalogText t = {0};
    put_view(c, &t, &p, &k);
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

/* The appearance's input step, then the silk-tide fields of input and a
 * committed draft when the appearance has no typing weather. origin: 0
 * typed, 1 drafted, 2 pasted. */
static ArgandResult spawn(ArgandSceneContext *c, const PromptState *p, int start, int count, int origin)
{
    const Appearance *a = &p->look;
    if (a->weather) {
        if (!a->style || !count || a->intensity == 0 || (origin == 2 && a->paste == 2)) return ARGAND_RESULT_OK;
        return argand_scene_context_fail(c, NULL, "typing weather (prompt-appearance.weather) is not drawn by the catalog vocabulary so far");
    }
    const Controls k = controls(c);
    const CatalogSize size = catalog_size(c);
    CatalogText t = {0};
    ArgandResult r = ARGAND_RESULT_OK;
    for (int i = start; !r && i < start + count; i++) {
        if (p->glyphs[i] == 10) continue;
        int x, y;
        coordinates(p, &k, size, i, &x, &y);
        catalog_put(&t, "{\"op\":\"field\",\"x\":%d,\"y\":%d}", x, y);
        r = catalog_run(c, &t);
    }
    catalog_text_free(&t);
    return r;
}

static ArgandResult unsupported_mode(ArgandSceneContext *c)
{
    const ArgandJson *r = catalog_record(c, "old.prompt");
    char presentation[16], layout[16];
    catalog_text(r, "presentation", presentation, sizeof presentation, "compact");
    catalog_text(r, "layout", layout, sizeof layout, "scalar");
    if (strcmp(presentation, "compact")) return argand_scene_context_fail(c, "presentation", "the framed prompt is not drawn by the catalog vocabulary so far");
    if (strcmp(layout, "scalar")) return argand_scene_context_fail(c, "layout", "prompt layouts other than scalar are not drawn by the catalog vocabulary so far");
    return ARGAND_RESULT_OK;
}

/* ---- draft, input, paste ---- */

static ArgandResult text_arg(ArgandSceneContext *c, const ArgandSceneArgs *a, uint32_t **out, int *n)
{
    const ArgandSceneArg v = argand_scene_get(a, "text");
    if (!argand_scene_present(v)) return argand_scene_context_fail(c, "text", "Invalid text or capacity");
    static uint32_t buffer[MAX_PROMPT];
    *n = decode(argand_scene_text(v), buffer, MAX_PROMPT);
    if (*n > MAX_PROMPT) return argand_scene_context_fail(c, "text", "prompt documents longer than 8192 code points are not drawn by the catalog vocabulary so far");
    *out = buffer;
    return ARGAND_RESULT_OK;
}

static ArgandResult draft_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t *g;
    int n;
    ArgandResult r = text_arg(c, a, &g, &n);
    if (!r) r = screen_integer_in(c, a, "caret", 0, n);
    return r;
}

static ArgandResult draft_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = unsupported_mode(c);
    static PromptState p;
    uint32_t *buf;
    int n;
    if (r || (r = text_arg(c, a, &buf, &n))) return r;
    state_read(c, &p);
    const ArgandSceneArg caret = argand_scene_get(a, "caret"), emit = argand_scene_get(a, "emitWeather");
    int start = 0, tail = 0;
    while (start < n && start < p.count && buf[start] == p.glyphs[start]) start++;
    while (tail < n - start && tail < p.count - start && buf[n - tail - 1] == p.glyphs[p.count - tail - 1]) tail++;
    memcpy(p.glyphs, buf, (size_t)n * sizeof *buf);
    p.count = n;
    p.anchor = -1;
    p.caret = argand_scene_present(caret) ? (int)argand_scene_number(caret) : n;
    if ((r = state_write(c, &p))) return r;
    return !argand_scene_present(emit) || argand_scene_bool(emit) ? spawn(c, &p, start, n - tail - start, 1) : ARGAND_RESULT_OK;
}

/* Input: replace the selection, the caret after the text. */
static ArgandResult insert(ArgandSceneContext *c, PromptState *p, const uint32_t *g, int n, int emit, int origin)
{
    int start = p->caret, end = p->caret;
    if (p->anchor >= 0) { start = p->anchor < p->caret ? p->anchor : p->caret; end = p->anchor > p->caret ? p->anchor : p->caret; }
    if (p->count - (end - start) + n > MAX_PROMPT)
        return argand_scene_context_fail(c, "text", "prompt documents longer than 8192 code points are not drawn by the catalog vocabulary so far");
    memmove(p->glyphs + start + n, p->glyphs + end, (size_t)(p->count - end) * sizeof *p->glyphs);
    if (n) memcpy(p->glyphs + start, g, (size_t)n * sizeof *g);
    p->count += n - (end - start);
    p->caret = start + n;
    p->anchor = -1;
    ArgandResult r = state_write(c, p);
    return !r && emit ? spawn(c, p, start, n, origin) : r;
}

static ArgandResult input_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t *g;
    int n;
    return text_arg(c, a, &g, &n);
}

static ArgandResult input_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    const int paste = !strcmp(((const CatalogOp *)user)->name, "paste");
    ArgandResult r = unsupported_mode(c);
    static PromptState p;
    uint32_t *g;
    int n;
    if (r || (r = text_arg(c, a, &g, &n))) return r;
    state_read(c, &p);
    if (paste && !n) return ARGAND_RESULT_OK;
    static uint32_t copy[MAX_PROMPT];
    memcpy(copy, g, (size_t)n * sizeof *g);
    return insert(c, &p, copy, n, 1, paste ? 2 : 0);
}

/* ---- key: the compact editor's keys ---- */

static int key_is(ArgandSceneArg v, const char *s)
{
    const ArgandByteView t = argand_scene_text(v);
    return t.count == strlen(s) && !memcmp(t.data, s, t.count);
}

static ArgandResult key_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    if (!argand_scene_present(argand_scene_get(a, "key"))) return argand_scene_context_fail(c, "key", "Key string");
    if (argand_scene_text(argand_scene_get(a, "key")).count >= 64) return argand_scene_context_fail(c, "key", "Key string");
    return screen_choice_in(c, a, "unit", "scalar grapheme", NULL);
}

static ArgandResult key_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = unsupported_mode(c);
    if (r) return r;
    const ArgandSceneArg key = argand_scene_get(a, "key");
    const ArgandSceneArg unit = argand_scene_get(a, "unit");
    if (argand_scene_present(unit) && key_is(unit, "grapheme"))
        return argand_scene_context_fail(c, "unit", "grapheme key units are not drawn by the catalog vocabulary so far");
    const int ctrl = argand_scene_bool(argand_scene_get(a, "ctrl")), shift = argand_scene_bool(argand_scene_get(a, "shift"));
    const int alt = argand_scene_bool(argand_scene_get(a, "alt")), meta = argand_scene_bool(argand_scene_get(a, "meta"));
    static PromptState p;
    state_read(c, &p);
    if (key_is(key, "F1") || key_is(key, "F6") || key_is(key, "PageUp") || key_is(key, "PageDown") || key_is(key, "ArrowUp") ||
        key_is(key, "ArrowDown") || key_is(key, "SelectAll") || (ctrl && (key_is(key, "z") || key_is(key, "r"))))
        return argand_scene_context_fail(c, "key", "the help modal, the window reader, history, vertical motion and selection keys "
                                               "are not drawn by the catalog vocabulary so far");
    if (key_is(key, "Escape")) {
        if (p.anchor >= 0) { p.anchor = -1; return state_write(c, &p); }
        return ARGAND_RESULT_OK;
    }
    if ((ctrl || alt || meta) && !(ctrl && !alt && !meta && (key_is(key, "a") || key_is(key, "e"))))
        return argand_scene_context_fail(c, "key", "Unsupported modified prompt key");
    const int arrow = key_is(key, "ArrowLeft") || key_is(key, "ArrowRight") || key_is(key, "Home") || key_is(key, "End");
    if (arrow && shift) return argand_scene_context_fail(c, "shift", "prompt selection is not drawn by the catalog vocabulary so far");
    if (arrow && p.anchor >= 0) {
        const int first = p.anchor < p.caret ? p.anchor : p.caret, last = p.anchor > p.caret ? p.anchor : p.caret;
        p.anchor = -1;
        if (key_is(key, "ArrowLeft")) { p.caret = first; return state_write(c, &p); }
        if (key_is(key, "ArrowRight")) { p.caret = last; return state_write(c, &p); }
    }
    if (ctrl && key_is(key, "a")) { p.anchor = -1; p.caret = 0; return state_write(c, &p); }
    if (ctrl && key_is(key, "e")) { p.anchor = -1; p.caret = p.count; return state_write(c, &p); }
    if (key_is(key, "ArrowLeft") || key_is(key, "Home")) { p.caret = key_is(key, "Home") ? 0 : p.caret > 0 ? p.caret - 1 : 0; return state_write(c, &p); }
    if (key_is(key, "ArrowRight") || key_is(key, "End")) { p.caret = key_is(key, "End") ? p.count : p.caret < p.count ? p.caret + 1 : p.count; return state_write(c, &p); }
    if (key_is(key, "Backspace") || key_is(key, "Delete")) {
        if (p.anchor >= 0 && p.anchor != p.caret) return insert(c, &p, NULL, 0, 0, 0);
        const int back = key_is(key, "Backspace"), lo = p.caret - back, hi = lo + 1;
        if (lo >= 0 && lo < p.count && hi > lo) {
            memmove(p.glyphs + lo, p.glyphs + hi, (size_t)(p.count - hi) * sizeof *p.glyphs);
            p.count -= hi - lo;
            p.caret = lo;
            return state_write(c, &p);
        }
        return ARGAND_RESULT_OK;
    }
    if (key_is(key, "Enter")) {
        static const uint32_t newline = 10;
        return insert(c, &p, &newline, 1, 0, 0);
    }
    uint32_t g[8];
    const int n = decode(argand_scene_text(key), g, 8);
    if (!ctrl && !alt && !meta && n == 1 && g[0] >= 32) return insert(c, &p, g, 1, 1, 0);
    return argand_scene_context_fail(c, "key", "Unsupported key");
}

/* ---- the prompt op ---- */

static ArgandResult prompt_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = screen_choice_in(c, a, "presentation", "compact framed", NULL);
    if (r) return argand_scene_context_fail(c, "presentation", "Prompt presentation must be compact or framed");
    if ((r = screen_choice_in(c, a, "mode", "marquee grow vim-inline vim-full", NULL))) return argand_scene_context_fail(c, "mode", "Invalid prompt mode");
    if ((r = screen_number_in(c, a, "alpha", 0, 1)) || (r = screen_integer_in(c, a, "minRows", 1, 2147483647.0)) ||
        (r = screen_integer_in(c, a, "maxRows", 1, 2147483647.0)) || (r = screen_choice_in(c, a, "border", "none rounded square double heavy", NULL)) ||
        (r = screen_integer_in(c, a, "padding", 0, 4)))
        return argand_scene_context_fail(c, NULL, "Invalid prompt shared control");
    const ArgandJson *old = catalog_record(c, "old.prompt");
    const ArgandSceneArg lo = argand_scene_get(a, "minRows"), hi = argand_scene_get(a, "maxRows");
    const double min_rows = argand_scene_present(lo) ? argand_scene_number(lo) : catalog_number(old, "minRows", 1);
    const double max_rows = argand_scene_present(hi) ? argand_scene_number(hi) : catalog_number(old, "maxRows", 8);
    if (min_rows > max_rows) return argand_scene_context_fail(c, NULL, "Prompt row bounds");
    const ArgandSceneArg mode = argand_scene_get(a, "mode");
    if (argand_scene_present(mode) && (key_is(mode, "vim-inline") || key_is(mode, "vim-full")))
        return argand_scene_context_fail(c, "mode", "the vim prompt modes are not drawn by the catalog vocabulary so far");
    const ArgandSceneArg presentation = argand_scene_get(a, "presentation");
    if (argand_scene_present(presentation) && key_is(presentation, "framed"))
        return argand_scene_context_fail(c, "presentation", "the framed prompt is not drawn by the catalog vocabulary so far");
    return ARGAND_RESULT_OK;
}

static ArgandResult prompt_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    static PromptState p;
    state_read(c, &p);
    return state_write(c, &p);
}

/* ---- prompt-appearance ---- */

static ArgandResult color_member(ArgandSceneContext *c, const ArgandJson *j, uint32_t at, const char *name, uint32_t *out)
{
    const uint32_t f = argand_json_field(j, at, name);
    if (f == ARGAND_JSON_NONE) return ARGAND_RESULT_OK;
    char text[16];
    if (argand_json_string(j, f, text, sizeof text, NULL) || strlen(text) != 7 || text[0] != '#') return argand_scene_context_fail(c, NULL, "Invalid cursor setting");
    for (int i = 1; i < 7; i++)
        if (!strchr("0123456789abcdefABCDEF", text[i])) return argand_scene_context_fail(c, NULL, "Invalid cursor setting");
    *out = (uint32_t)strtoul(text + 1, NULL, 16);
    return ARGAND_RESULT_OK;
}

static int member_choice(const ArgandJson *j, uint32_t at, const char *name, const char *const *names, int count, int *out)
{
    const uint32_t f = argand_json_field(j, at, name);
    if (f == ARGAND_JSON_NONE) return 1;
    char text[32];
    if (argand_json_string(j, f, text, sizeof text, NULL)) return 0;
    for (int k = 0; k < count; k++)
        if (!strcmp(text, names[k])) { *out = k; return 1; }
    return 0;
}

static int member_number(const ArgandJson *j, uint32_t at, const char *name, double *out, double lo, double hi)
{
    const uint32_t f = argand_json_field(j, at, name);
    if (f == ARGAND_JSON_NONE) return 1;
    if (argand_json_token(j, f)->type != ARGAND_JSON_NUMBER) return 0;
    const double v = argand_json_token(j, f)->number;
    if (!(v >= lo && v <= hi)) return 0;
    *out = v;
    return 1;
}

static ArgandResult fold_appearance(ArgandSceneContext *c, const ArgandSceneArgs *a, Appearance *q)
{
    uint32_t at;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, "cursor"), &at);
    ArgandResult r;
    if (j) {
        if ((r = catalog_members(c, argand_scene_get(a, "cursor"), "cursor", "shape glyph color secondaryColor blinkMs duty colorMode colorPeriodMs")))
            return argand_scene_context_fail(c, "cursor", "Unknown cursor field");
        if (!q->cursor) *q = (Appearance){.cursor = 1, .shape = 5, .glyph = 0x2502, .color = 0xa3cabe, .color2 = 0xc7aed7, .blink_ms = 600, .duty = .5,
                                          .color_period_ms = 2000, .weather = q->weather, .style = q->style, .paste = q->paste,
                                          .intensity = q->intensity, .life_ms = q->life_ms, .speed = q->speed};
        static const char *const shapes[] = {"inherit", "none", "block", "half", "underline", "bar", "braille", "custom"};
        static const char *const modes[] = {"fixed", "pulse", "cycle"};
        if (!member_choice(j, at, "shape", shapes, 8, &q->shape) || !member_choice(j, at, "colorMode", modes, 3, &q->color_mode) ||
            (r = color_member(c, j, at, "color", &q->color)) || (r = color_member(c, j, at, "secondaryColor", &q->color2)) ||
            !member_number(j, at, "blinkMs", &q->blink_ms, 0, 60000) || !(q->blink_ms == 0 || q->blink_ms >= 40) ||
            !member_number(j, at, "duty", &q->duty, 0, 1) || !member_number(j, at, "colorPeriodMs", &q->color_period_ms, 40, 60000))
            return argand_scene_context_fail(c, "cursor", "Invalid cursor setting");
        const uint32_t g = argand_json_field(j, at, "glyph");
        if (g != ARGAND_JSON_NONE) {
            char text[16];
            uint32_t points[2];
            if (argand_json_string(j, g, text, sizeof text, NULL) || decode((ArgandByteView){text, strlen(text)}, points, 2) != 1 || points[0] < 32 || points[0] == 127)
                return argand_scene_context_fail(c, "cursor.glyph", "Cursor glyph must be one printable Unicode scalar");
            q->glyph = points[0];
        }
        if (!q->shape) { q->cursor = q->shape = q->color_mode = 0; q->glyph = q->color = q->color2 = 0; q->blink_ms = q->duty = q->color_period_ms = 0; }
    }
    j = argand_scene_json(argand_scene_get(a, "weather"), &at);
    if (j) {
        if ((r = catalog_members(c, argand_scene_get(a, "weather"), "weather", "style intensity lifeMs speed paste")))
            return argand_scene_context_fail(c, "weather", "Unknown typing weather field");
        if (!q->weather) { q->weather = 1; q->style = 0; q->intensity = .65; q->life_ms = 1600; q->speed = 12; q->paste = 0; }
        static const char *const styles[] = {"off", "embers", "sparks", "nova", "rain", "snow", "ripples"};
        static const char *const pastes[] = {"each", "burst", "off"};
        if (!member_choice(j, at, "style", styles, 7, &q->style) || !member_choice(j, at, "paste", pastes, 3, &q->paste) ||
            !member_number(j, at, "intensity", &q->intensity, 0, 1) || !member_number(j, at, "lifeMs", &q->life_ms, 200, 8000) ||
            !member_number(j, at, "speed", &q->speed, 1, 50))
            return argand_scene_context_fail(c, "weather", "Invalid typing weather setting");
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult appearance_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    static PromptState p;
    state_read(c, &p);
    return fold_appearance(c, a, &p.look);
}

static ArgandResult appearance_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    static PromptState p;
    state_read(c, &p);
    ArgandResult r = fold_appearance(c, a, &p.look);
    return r ? r : state_write(c, &p);
}

/* ---- pause: the catalog clock stops while paused; the vocabulary's host
 * advances the scene whatever it holds, so only an unpaused clock is drawn. */

static ArgandResult pause_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg v = argand_scene_get(a, "paused");
    return argand_scene_present(v) && argand_scene_bool(v) ?
        argand_scene_context_fail(c, "paused", "a paused clock is not drawn by the catalog vocabulary so far") : ARGAND_RESULT_OK;
}

static ArgandResult empty_realize(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    if (argand_scene_context_node(c).tree) return ARGAND_RESULT_OK;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId out;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c),
                                                   (ArgandMountOptions){.enabled = false, .focusable = false, .hit_testable = false}, &box, &out);
    return r ? r : argand_scene_context_bind(c, out);
}

static const ArgandSceneField state_fields[] = {{.name = "state", .type = ARGAND_SCENE_JSON, .flags = 0, .help = "The catalog prompt document and appearance."}};
static const ArgandSceneField view_fields[] = {
    {.name = "active", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .help = "The catalog prompt is shown."},
    {.name = "rows", .type = ARGAND_SCENE_NUMBER, .flags = 0, .help = "Rows the catalog prompt takes from the scene viewport."},
    {.name = "prompt", .type = ARGAND_SCENE_JSON, .flags = 0, .help = "Fields of the shell's prompt element over its default."},
};

ArgandResult catalog_register_prompt(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        {.name = "catalog.prompt-state", .help = "The catalog prompt document and appearance.", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = state_fields,
         .field_count = 1, .apply = empty_realize},
        {.name = "catalog.prompt-view", .help = "The shell prompt the catalog prompt state shows.", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = view_fields,
         .field_count = 3, .apply = empty_realize},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < sizeof ops / sizeof *ops; i++) r = argand_scene_register(scene, &ops[i]);
    const CatalogOp catalog_ops[] = {
        {.name = "prompt", .supported = "active mode alpha minRows maxRows border padding presentation",
         .drives = "shell prompt (sdk.prompt): flow, insets, fill, rows; scene viewport rows", .check = prompt_check, .apply = prompt_apply,
         .flags = CATALOG_SINGLETON},
        {.name = "draft", .supported = "text caret emitWeather", .drives = "sdk.prompt draft; field (silk-tide at each drafted glyph)",
         .check = draft_check, .apply = draft_apply, .flags = CATALOG_NO_RECORD},
        {.name = "input", .supported = "text", .drives = "the catalog prompt document; sdk.prompt draft; field (silk-tide at each typed glyph)",
         .check = input_check, .apply = input_apply, .flags = CATALOG_NO_RECORD},
        {.name = "paste", .supported = "text", .drives = "the catalog prompt document; sdk.prompt draft; field (silk-tide at each pasted glyph)",
         .check = input_check, .apply = input_apply, .flags = CATALOG_NO_RECORD},
        {.name = "key", .supported = "key ctrl shift alt meta unit",
         .drives = "the catalog prompt document's editing keys (insert, Enter, Backspace, Delete, Left, Right, Home, End, Ctrl-A/E, Escape); sdk.prompt draft",
         .check = key_check, .apply = key_apply, .flags = CATALOG_NO_RECORD},
        {.name = "prompt-appearance", .supported = "cursor cursor.* weather weather.*", .drives = "sdk.prompt caret (glyph shapes, blink, pulse and cycle ink)",
         .check = appearance_check, .apply = appearance_apply, .flags = CATALOG_NO_RECORD},
        {.name = "pause", .supported = "paused", .drives = "the catalog clock (unpaused only)", .check = pause_check, .flags = CATALOG_SINGLETON},
    };
    for (size_t i = 0; !r && i < sizeof catalog_ops / sizeof *catalog_ops; i++) r = catalog_implement(scene, &catalog_ops[i]);
    return r;
}
