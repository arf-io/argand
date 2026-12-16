/* The catalog vocabulary's ops whose art is the window family's: windows
 * with generated content, drawn by the window-catalog example's
 * renderer (examples/scene-json/streams/window.c "window-scene") through the
 * SDK's stock window transitions.
 *
 * A catalog window is more than its authored fields: commands and actions
 * move its clocks, pose and selection at the time they run. Each window
 * keeps that derived state, as the window-catalog example's Window and
 * WindowContent records hold it, in an element
 * "old.window-state-<id>" of op catalog.window-state; "old.windows" holds
 * the selection. After every window command the vocabulary emits one
 * element, catalog.windows, a box over the content layer whose paint hook
 * draws every window, the dock and the theatre toolbar from them. With the
 * Spatial Atelier application on (window-application, scene
 * atelier-windows), the element sits over the chrome layer instead and
 * draws the application around the windows, over the prompt and header. */
#include "vocabulary.h"

#include <argand/layout.h>
#include <argand/window_transition.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_WINDOWS = 32, MAX_TEXT = 2048 };
enum { RESTORE, MINIMIZE, CLOSE, MAXIMIZE, MOVE, ROTATE, SUMMON, VISIT, ROLL_UP, ROLL_DOWN, READ, SCROLL, PAGE_NEXT, PAGE_PREV,
       BACKGROUND, FADE };
static const char *const action_names = "restore minimize close maximize move rotate summon visit roll-up roll-down read scroll "
                                        "page-next page-prev background fade";
static const char *const shape_names[] = {"rectangle", "rounded", "ellipse", "hexagon", "diamond", "capsule", "ticket",
                                          "squircle", "petal", "wave", "cloud", "polygon"};

/* ---- state ---- */

#define NUMBER(n) {.name = n, .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_NULLABLE}
#define TEXT(n) {.name = n, .type = ARGAND_SCENE_STRING, .flags = ARGAND_SCENE_NULLABLE}
#define FLAG(n) {.name = n, .type = ARGAND_SCENE_BOOLEAN, .flags = ARGAND_SCENE_NULLABLE}
static const ArgandSceneField state_fields[] = {
    NUMBER("slot"), {.name = "position", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE}, NUMBER("yaw"), NUMBER("pitch"),
    NUMBER("roll"), NUMBER("anchorX"), NUMBER("anchorY"), NUMBER("overshoot"), NUMBER("scatter"), NUMBER("bend"), NUMBER("folds"),
    NUMBER("seed"), TEXT("effect"), NUMBER("durationUs"), NUMBER("alpha"), NUMBER("from"), NUMBER("target"), NUMBER("atUs"),
    FLAG("maximized"), FLAG("presentation"), NUMBER("depthFade"), TEXT("chrome"), NUMBER("controlWidth"), NUMBER("controlHeight"),
    TEXT("customSide"), TEXT("customOrder"), TEXT("customGlyphs"), NUMBER("order"), FLAG("content"), NUMBER("cFrom"), NUMBER("cTo"),
    NUMBER("cDurationUs"), NUMBER("cAtUs"), NUMBER("mFrom"), NUMBER("mTo"), NUMBER("mAtUs"), TEXT("cEffect"), TEXT("cText"),
    TEXT("cLabel"), NUMBER("cSourceIndex"), NUMBER("selected"), NUMBER("dockPage"),
    FLAG("atelier"), NUMBER("mode"), FLAG("rolled"), {.name = "aVis", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE},
    {.name = "aMax", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE}, {.name = "aFade", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE},
    {.name = "aBody", .type = ARGAND_SCENE_JSON, .flags = ARGAND_SCENE_NULLABLE}, FLAG("appOn"), NUMBER("appAtUs"), NUMBER("appMotionMs"),
};

static ArgandResult state_realize(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    if (argand_scene_context_node(c).tree) return ARGAND_RESULT_OK;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId out;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c),
                                                   (ArgandMountOptions){.enabled = false, .focusable = false, .hit_testable = false}, &box, &out);
    return r ? r : argand_scene_context_bind(c, out);
}

static void state_id(double id, char out[64]) { snprintf(out, 64, "old.window-state-%.0f", id); }

/* ---- validation ---- */

static bool is_text(ArgandSceneArg v, const char *s)
{
    const ArgandByteView t = argand_scene_text(v);
    return argand_scene_present(v) && t.count == strlen(s) && !memcmp(t.data, s, t.count);
}

static ArgandResult integer_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= low && x <= high && x == floor(x) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid integer parameter");
}

static ArgandResult number_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= low && x <= high ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid numeric parameter");
}

static ArgandResult duration_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v), us = x * 1000;
    return x >= 0 && x <= 60000 && us == floor(us) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid duration");
}

/* The index of the word of list equal to v, or -1. */
static int choice_of(ArgandSceneArg v, const char *list)
{
    const ArgandByteView t = argand_scene_text(v);
    int i = 0;
    for (const char *p = list; *p; i++) {
        const char *q = strchr(p, ' ');
        const size_t n = q ? (size_t)(q - p) : strlen(p);
        if (n == t.count && !memcmp(p, t.data, n)) return i;
        p += n + (q ? 1 : 0);
    }
    return -1;
}

static ArgandResult choice_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, const char *list)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    return !argand_scene_present(v) || choice_of(v, list) >= 0 ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid choice");
}

/* UTF-8 scalars of a text, or -1 past cap or with a control other than tab and line breaks. */
static long scalars(ArgandByteView t, long cap, bool controls)
{
    long n = 0;
    for (size_t i = 0; i < t.count; i++) {
        const unsigned char ch = (unsigned char)t.data[i];
        if ((ch & 0xc0) == 0x80) continue;
        if (!controls && ch < 32 && ch != 9 && ch != 10 && ch != 11 && ch != 12 && ch != 13) return -1;
        if (++n > cap) return -1;
    }
    return n;
}

/* "window-transition/<name>" names one of the SDK's stock window transitions. */
static bool transition_of(ArgandByteView effect)
{
    static const char prefix[] = "window-transition/";
    char name[96];
    size_t index;
    if (effect.count <= sizeof prefix - 1 || effect.count >= sizeof name || memcmp(effect.data, prefix, sizeof prefix - 1)) return false;
    memcpy(name, effect.data + sizeof prefix - 1, effect.count - (sizeof prefix - 1));
    name[effect.count - (sizeof prefix - 1)] = 0;
    return argand_window_transition_find(name, &index) == ARGAND_RESULT_OK;
}

static ArgandResult effect_in(ArgandSceneContext *c, const ArgandSceneArgs *a)
{
    const ArgandSceneArg v = argand_scene_get(a, "effect");
    return !argand_scene_present(v) || transition_of(argand_scene_text(v)) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, "effect", "Unknown window transition");
}

static bool action_list(ArgandByteView t, int out[4])
{
    int n = 0;
    for (size_t i = 0; i <= t.count;) {
        size_t k = i;
        while (k < t.count && t.data[k] != ',') k++;
        if (n >= 4 || k == i) return false;
        static const char *const names[4] = {"close", "minimize", "maximize", "background"};
        int found = -1;
        for (int a = 0; a < 4; a++) if (strlen(names[a]) == k - i && !memcmp(names[a], t.data + i, k - i)) found = a;
        if (found < 0) return false;
        out[n++] = found;
        if (k == t.count) break;
        i = k + 1;
    }
    if (n != 4) return false;
    unsigned seen = 0;
    for (int k = 0; k < 4; k++) seen |= 1u << out[k];
    return seen == 15;
}

static uint32_t decode_at(const char *s, size_t n, size_t *i)
{
    const unsigned char b = (unsigned char)s[*i];
    const size_t len = b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : b >= 0xc0 ? 2 : 1;
    uint32_t v = len == 1 ? b : len == 2 ? b & 31u : len == 3 ? b & 15u : b & 7u;
    for (size_t k = 1; k < len && *i + k < n; k++) v = (v << 6) | ((unsigned char)s[*i + k] & 63u);
    *i += len;
    return v;
}

static bool glyph_list(ArgandByteView t, uint32_t out[4])
{
    int item = 0, count = 0;
    for (size_t i = 0; i <= t.count;) {
        if (i < t.count && t.data[i] != ',') {
            if (item >= 4) return false;
            out[item] = decode_at(t.data, t.count, &i);
            if (out[item] <= 0x1f || (out[item] >= 0x7f && out[item] <= 0x9f) || (out[item] >= 0xd800 && out[item] <= 0xdfff)) return false;
            count++;
            continue;
        }
        if (item >= 4 || count != 1) return false;
        item++;
        count = 0;
        i++;
    }
    return item == 4;
}

static ArgandResult window_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = integer_in(c, a, "id", 1, 65535);
    if (!r && !argand_scene_present(argand_scene_get(a, "id"))) r = argand_scene_context_fail(c, "id", "Window id required");
    const ArgandSceneArg title = argand_scene_get(a, "title"), text = argand_scene_get(a, "text");
    if (!r && ((argand_scene_present(title) && scalars(argand_scene_text(title), 160, false) < 0) ||
               (argand_scene_present(text) && scalars(argand_scene_text(text), MAX_TEXT, false) < 0)))
        r = argand_scene_context_fail(c, NULL, "Window document capacity");
    if (!r) r = effect_in(c, a);
    if (!r) r = choice_in(c, a, "shape", "rectangle rounded ellipse hexagon diamond capsule ticket squircle petal wave cloud polygon");
    const ArgandSceneArg polygon = argand_scene_get(a, "polygon");
    if (!r && argand_scene_present(polygon)) {
        const size_t n = argand_scene_items(polygon);
        double area = 0;
        bool ok = n >= 3 && n <= 32;
        for (size_t k = 0; ok && k < n; k++) {
            const ArgandSceneArg p = argand_scene_item(polygon, k), q = argand_scene_item(polygon, (k + 1) % n);
            ok = argand_scene_items(p) == 2 && argand_scene_items(q) == 2;
            for (size_t axis = 0; ok && axis < 2; axis++) {
                const double v = argand_scene_number(argand_scene_item(p, axis));
                ok = v >= 0 && v <= 1;
            }
            if (ok) area += argand_scene_number(argand_scene_item(p, 0)) * argand_scene_number(argand_scene_item(q, 1)) -
                            argand_scene_number(argand_scene_item(q, 0)) * argand_scene_number(argand_scene_item(p, 1));
        }
        if (!ok || !(fabs(area) > 1e-8)) r = argand_scene_context_fail(c, "polygon", "Invalid window polygon");
    }
    if (!r) r = number_in(c, a, "anchorX", -2, 3);
    if (!r) r = number_in(c, a, "anchorY", -2, 3);
    if (!r) r = number_in(c, a, "overshoot", 0, 1);
    if (!r) r = number_in(c, a, "scatter", 0, 100);
    if (!r) r = number_in(c, a, "bend", -40, 40);
    if (!r) r = integer_in(c, a, "folds", 1, 32);
    if (!r) r = integer_in(c, a, "seed", 0, 4294967295.0);
    const ArgandSceneArg position = argand_scene_get(a, "position");
    for (size_t k = 0; !r && argand_scene_present(position) && k < 3; k++) {
        const double v = argand_scene_number(argand_scene_item(position, k));
        if (argand_scene_items(position) != 3 || !(v >= -16000 && v <= 16000)) r = argand_scene_context_fail(c, "position", "Invalid vector parameter");
    }
    if (!r) r = number_in(c, a, "yaw", -36000, 36000);
    if (!r) r = number_in(c, a, "pitch", -36000, 36000);
    if (!r) r = number_in(c, a, "roll", -36000, 36000);
    if (!r) r = number_in(c, a, "width", 1, 2147483647.0);
    if (!r) r = number_in(c, a, "height", 1, 2147483647.0);
    if (!r) r = number_in(c, a, "alpha", 0, 1);
    if (!r) r = duration_in(c, a, "durationMs");
    /* The readable panel. */
    if (!r) r = integer_in(c, a, "material", 0, 15);
    if (!r) r = integer_in(c, a, "padding", 0, 8);
    if (!r) r = integer_in(c, a, "chromeSize", 1, 5);
    if (!r) r = integer_in(c, a, "minColumns", 8, 2147483647.0);
    if (!r) r = integer_in(c, a, "maxColumns", 8, 2147483647.0);
    if (!r) r = number_in(c, a, "fadeStartRatio", .001, 8);
    if (!r) r = number_in(c, a, "fadeEndRatio", 0, 8);
    if (!r) r = integer_in(c, a, "meshColumns", 2, 32);
    if (!r) r = integer_in(c, a, "meshRows", 2, 24);
    /* The source presentation patch. */
    if (!r) r = number_in(c, a, "depthFade", 0, .08);
    if (!r) r = integer_in(c, a, "controlWidth", 5, 15);
    if (!r) r = integer_in(c, a, "controlHeight", 3, 6);
    if (!r) r = choice_in(c, a, "chrome", "mac windows gnome custom");
    if (!r) r = choice_in(c, a, "customSide", "left right");
    int order[4];
    uint32_t glyphs[4];
    const ArgandSceneArg custom_order = argand_scene_get(a, "customOrder"), custom_glyphs = argand_scene_get(a, "customGlyphs");
    if (!r && argand_scene_present(custom_order) && !action_list(argand_scene_text(custom_order), order))
        r = argand_scene_context_fail(c, "customOrder", "Invalid source window presentation");
    if (!r && argand_scene_present(custom_glyphs) && !glyph_list(argand_scene_text(custom_glyphs), glyphs))
        r = argand_scene_context_fail(c, "customGlyphs", "Invalid source window presentation");
    static const char *const source_fields[] = {"depthFade", "chrome", "controlWidth", "controlHeight", "customSide", "customOrder", "customGlyphs"};
    bool any = false;
    for (size_t k = 0; k < sizeof source_fields / sizeof *source_fields; k++) any |= argand_scene_present(argand_scene_get(a, source_fields[k]));
    const ArgandSceneArg marker = argand_scene_get(a, "sourcePresentation");
    if (!r && argand_scene_present(marker) && !argand_scene_bool(marker) && any)
        r = argand_scene_context_fail(c, "sourcePresentation", "Invalid source window presentation");
    return r;
}

/* ---- the state of one window ---- */

typedef struct Window {
    double id, slot, position[3], yaw, pitch, roll, anchor_x, anchor_y, overshoot, scatter, bend, folds, seed, duration_us, alpha;
    double from, target, at_us, order, depth_fade, control_width, control_height;
    bool maximized, presentation, content;
    char effect[96], chrome[16], custom_side[8], custom_order[64], custom_glyphs[32];
    double c_from, c_to, c_duration_us, c_at_us, m_from, m_to, m_at_us, c_source_index;
    char c_effect[96], c_label[72], *c_text;
    bool atelier, rolled;
    double mode, a_vis[4], a_max[4], a_fade[4], a_body[4];
} Window;

/* An Atelier tween: from, to, at and duration in application microseconds. */
static void read_tween(const ArgandJson *s, const char *name, double out[4], double fallback)
{
    out[0] = out[1] = fallback;
    out[2] = out[3] = 0;
    const uint32_t at = s ? argand_json_field(s, 0, name) : ARGAND_JSON_NONE;
    uint32_t i = at != ARGAND_JSON_NONE ? argand_json_first(s, at) : ARGAND_JSON_NONE;
    for (int k = 0; k < 4 && i != ARGAND_JSON_NONE; k++, i = argand_json_after(s, at, i)) out[k] = argand_json_token(s, i)->number;
}

static void read_window(ArgandSceneContext *c, double id, Window *w)
{
    char sid[64];
    state_id(id, sid);
    const ArgandJson *s = catalog_record(c, sid);
    *w = (Window){.id = id};
    w->slot = catalog_number(s, "slot", 0);
    const uint32_t p = s ? argand_json_field(s, 0, "position") : ARGAND_JSON_NONE;
    for (uint32_t i = p != ARGAND_JSON_NONE ? argand_json_first(s, p) : ARGAND_JSON_NONE, k = 0; i != ARGAND_JSON_NONE && k < 3; i = argand_json_after(s, p, i), k++)
        w->position[k] = argand_json_token(s, i)->number;
    w->yaw = catalog_number(s, "yaw", 0);
    w->pitch = catalog_number(s, "pitch", 0);
    w->roll = catalog_number(s, "roll", 0);
    w->anchor_x = catalog_number(s, "anchorX", .5);
    w->anchor_y = catalog_number(s, "anchorY", 1.15);
    w->overshoot = catalog_number(s, "overshoot", .18);
    w->scatter = catalog_number(s, "scatter", 32);
    w->bend = catalog_number(s, "bend", 9);
    w->folds = catalog_number(s, "folds", 6);
    w->seed = catalog_number(s, "seed", 2030);
    w->duration_us = catalog_number(s, "durationUs", 600000);
    w->alpha = catalog_number(s, "alpha", .8);
    w->from = catalog_number(s, "from", 0);
    w->target = catalog_number(s, "target", 1);
    w->at_us = catalog_number(s, "atUs", 0);
    w->order = catalog_number(s, "order", 0);
    w->maximized = catalog_bool(s, "maximized", false);
    w->presentation = catalog_bool(s, "presentation", false);
    w->depth_fade = catalog_number(s, "depthFade", .008);
    w->control_width = catalog_number(s, "controlWidth", 10);
    w->control_height = catalog_number(s, "controlHeight", 3);
    catalog_text(s, "effect", w->effect, sizeof w->effect, "window-transition/glass-dissolve");
    catalog_text(s, "chrome", w->chrome, sizeof w->chrome, "mac");
    catalog_text(s, "customSide", w->custom_side, sizeof w->custom_side, "right");
    catalog_text(s, "customOrder", w->custom_order, sizeof w->custom_order, "minimize,maximize,background,close");
    catalog_text(s, "customGlyphs", w->custom_glyphs, sizeof w->custom_glyphs, "\xe2\x88\x92,\xe2\x96\xa1,\xe2\x97\x87,\xc3\x97");
    w->content = catalog_bool(s, "content", false);
    w->c_from = catalog_number(s, "cFrom", 0);
    w->c_to = catalog_number(s, "cTo", 1);
    w->c_duration_us = catalog_number(s, "cDurationUs", 0);
    w->c_at_us = catalog_number(s, "cAtUs", 0);
    w->m_from = catalog_number(s, "mFrom", 0);
    w->m_to = catalog_number(s, "mTo", 0);
    w->m_at_us = catalog_number(s, "mAtUs", 0);
    w->c_source_index = catalog_number(s, "cSourceIndex", 0);
    catalog_text(s, "cEffect", w->c_effect, sizeof w->c_effect, "window-transition/glass-dissolve");
    catalog_text(s, "cLabel", w->c_label, sizeof w->c_label, "w");
    const uint32_t t = s ? argand_json_field(s, 0, "cText") : ARGAND_JSON_NONE;
    /* Decoded text is never longer than its JSON span. */
    const size_t n = t != ARGAND_JSON_NONE ? argand_json_span(s, t).count : 0;
    w->c_text = calloc(n + 1, 1);
    if (w->c_text && t != ARGAND_JSON_NONE) argand_json_string(s, t, w->c_text, n + 1, NULL);
    w->atelier = catalog_bool(s, "atelier", false);
    w->rolled = catalog_bool(s, "rolled", false);
    w->mode = catalog_number(s, "mode", 0);
    read_tween(s, "aVis", w->a_vis, 1);
    read_tween(s, "aMax", w->a_max, 0);
    read_tween(s, "aFade", w->a_fade, 1);
    read_tween(s, "aBody", w->a_body, 1);
}

static void put_window(CatalogText *t, const Window *w)
{
    char sid[64];
    state_id(w->id, sid);
    catalog_put(t, "{\"op\":\"catalog.window-state\",\"id\":\"%s\",\"parent\":\"shell.records\",\"slot\":%.17g,"
                   "\"position\":[%.17g,%.17g,%.17g],\"yaw\":%.17g,\"pitch\":%.17g,\"roll\":%.17g,\"anchorX\":%.17g,\"anchorY\":%.17g,"
                   "\"overshoot\":%.17g,\"scatter\":%.17g,\"bend\":%.17g,\"folds\":%.17g,\"seed\":%.17g,\"durationUs\":%.17g,\"alpha\":%.17g,"
                   "\"from\":%.17g,\"target\":%.17g,\"atUs\":%.17g,\"order\":%.17g,\"maximized\":%s,\"presentation\":%s,"
                   "\"depthFade\":%.17g,\"controlWidth\":%.17g,\"controlHeight\":%.17g,\"content\":%s,\"cFrom\":%.17g,\"cTo\":%.17g,"
                   "\"cDurationUs\":%.17g,\"cAtUs\":%.17g,\"mFrom\":%.17g,\"mTo\":%.17g,\"mAtUs\":%.17g,\"cSourceIndex\":%.17g",
                sid, w->slot, w->position[0], w->position[1], w->position[2], w->yaw, w->pitch, w->roll, w->anchor_x, w->anchor_y,
                w->overshoot, w->scatter, w->bend, w->folds, w->seed, w->duration_us, w->alpha, w->from, w->target, w->at_us, w->order,
                w->maximized ? "true" : "false", w->presentation ? "true" : "false", w->depth_fade, w->control_width, w->control_height,
                w->content ? "true" : "false", w->c_from, w->c_to, w->c_duration_us, w->c_at_us, w->m_from, w->m_to, w->m_at_us,
                w->c_source_index);
    const char *texts[][2] = {{"effect", w->effect}, {"chrome", w->chrome}, {"customSide", w->custom_side},
                              {"customOrder", w->custom_order}, {"customGlyphs", w->custom_glyphs}, {"cEffect", w->c_effect},
                              {"cLabel", w->c_label}, {"cText", w->c_text ? w->c_text : ""}};
    for (size_t k = 0; k < sizeof texts / sizeof *texts; k++) {
        catalog_put(t, ",\"%s\":", texts[k][0]);
        catalog_put_string(t, texts[k][1], strlen(texts[k][1]));
    }
    catalog_put(t, ",\"atelier\":%s,\"rolled\":%s,\"mode\":%.17g", w->atelier ? "true" : "false", w->rolled ? "true" : "false", w->mode);
    const struct { const char *name; const double *v; } tweens[] = {{"aVis", w->a_vis}, {"aMax", w->a_max}, {"aFade", w->a_fade}, {"aBody", w->a_body}};
    for (size_t k = 0; k < 4; k++)
        catalog_put(t, ",\"%s\":[%.17g,%.17g,%.17g,%.17g]", tweens[k].name, tweens[k].v[0], tweens[k].v[1], tweens[k].v[2], tweens[k].v[3]);
    catalog_put(t, "}");
}

static ArgandResult write_window(ArgandSceneContext *c, const Window *w)
{
    CatalogText t = {0};
    put_window(&t, w);
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}


static double global_number(ArgandSceneContext *c, const char *name, double fallback)
{
    return catalog_number(catalog_record(c, "old.windows"), name, fallback);
}

/* Fields of old.windows: the selection and the application's clock. */
static ArgandResult write_global(ArgandSceneContext *c, const char *members)
{
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.window-state\",\"id\":\"old.windows\",\"parent\":\"shell.records\",%s}", members);
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

/* The application's motion time plus whole
 * milliseconds since it started; the scene time when it is off. */
static double app_now(ArgandSceneContext *c)
{
    const ArgandTimeUs now = argand_scene_context_time(c);
    if (!catalog_bool(catalog_record(c, "old.windows"), "appOn", false)) return (double)now;
    const ArgandTimeUs at = (ArgandTimeUs)global_number(c, "appAtUs", 0);
    const double ms = global_number(c, "appMotionMs", 0) + (double)(now / 1000 - at / 1000) / 1000.0 * 1000;
    return (double)(ArgandTimeUs)(ms * 1000 + .5);
}

/* The windows in slot order; returns how many. */
static size_t windows_of(ArgandSceneContext *c, double ids[MAX_WINDOWS])
{
    size_t n = 0;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *id = argand_scene_context_element_at(c, i, &op);
        if (strcmp(op, "catalog.window-state") || strncmp(id, "old.window-state-", 17) || n >= MAX_WINDOWS) continue;
        ids[n++] = atof(id + 17);
    }
    /* Slot order. */
    double slots[MAX_WINDOWS];
    for (size_t i = 0; i < n; i++) {
        char sid[64];
        state_id(ids[i], sid);
        slots[i] = catalog_number(catalog_record(c, sid), "slot", 0);
    }
    for (size_t i = 1; i < n; i++)
        for (size_t k = i; k > 0 && slots[k - 1] > slots[k]; k--) {
            const double s = slots[k], d = ids[k];
            slots[k] = slots[k - 1]; ids[k] = ids[k - 1];
            slots[k - 1] = s; ids[k - 1] = d;
        }
    return n;
}

/* selectWindow: the selection, and the source order of a presented window. */
static ArgandResult select_window(ArgandSceneContext *c, Window *w)
{
    if (w->presentation || w->atelier) {
        double ids[MAX_WINDOWS], top = 0;
        const size_t n = windows_of(c, ids);
        for (size_t i = 0; i < n; i++) {
            char sid[64];
            state_id(ids[i], sid);
            const double o = catalog_number(catalog_record(c, sid), "order", 0);
            if (o > top) top = o;
        }
        w->order = top + 1;
    }
    char members[64];
    snprintf(members, sizeof members, "\"selected\":%.0f", w->id);
    return write_global(c, members);
}

/* ---- the drawing ---- */

static CatalogMaterialStatic material_color;   /* The core family's: a material slot's ink and alpha. */

static bool windows_of_atelier(const Window *w) { return w->atelier; }

static double smooth(double from, double to, double duration, double at, double now)
{
    const double elapsed = now >= at ? now - at : 0;
    double p = duration ? elapsed / duration : 1;
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    return from + (to - from) * (p * p * (3 - 2 * p));
}

static double opacity_of(const Window *w)
{
    double factor = 1;
    if (w->presentation && -w->position[2] > 0) {
        factor = 1 - -w->position[2] * w->depth_fade;
        if (factor < .2) factor = .2;
    }
    return w->presentation ? w->alpha * factor : w->alpha;
}

/* The prompt's top row: the prompt's rows (glue/prompt.c keeps them in
 * old.prompt-view) and two more, or the whole screen in the canvas
 * presentation with no active prompt. */
static int32_t prompt_top(ArgandSceneContext *c)
{
    const CatalogSize size = catalog_size(c);
    char presentation[16];
    catalog_text(catalog_record(c, "old.environment"), "presentation", presentation, sizeof presentation, "workbench");
    if (!strcmp(presentation, "canvas") && !catalog_bool(catalog_record(c, "old.prompt"), "active", true)) return (int32_t)size.rows;
    const int32_t top = (int32_t)size.rows - (int32_t)catalog_number(catalog_record(c, "old.prompt-view"), "rows", 1) - 2;
    return top < 3 ? 3 : top;
}

/* The rows the scene is projected into (vocabulary.c): under the header the
 * workbench keeps one more row than the prompt. */
static int32_t viewport_rows(ArgandSceneContext *c)
{
    const CatalogSize size = catalog_size(c);
    char presentation[16];
    catalog_text(catalog_record(c, "old.environment"), "presentation", presentation, sizeof presentation, "workbench");
    const ArgandJson *view = catalog_record(c, "old.prompt-view");
    const bool prompt = !view || catalog_bool(view, "active", true), header = strcmp(presentation, "canvas") != 0;
    const int32_t taken = prompt ? (int32_t)catalog_number(view, "rows", 1) : 0;
    const int32_t rows = (int32_t)size.rows - (header ? taken + 3 : prompt ? taken + 2 : 0);
    return rows < 1 ? 1 : rows;
}

/* The prompt document (glue/prompt.c's old.prompt-state) as UTF-8. */
static void put_draft(ArgandSceneContext *c, CatalogText *t)
{
    const ArgandJson *r = catalog_record(c, "old.prompt-state");
    const uint32_t s = r ? argand_json_field(r, 0, "state") : ARGAND_JSON_NONE, g = s != ARGAND_JSON_NONE ? argand_json_field(r, s, "glyphs") : ARGAND_JSON_NONE;
    catalog_put(t, "\"");
    for (uint32_t i = g != ARGAND_JSON_NONE ? argand_json_first(r, g) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE; i = argand_json_after(r, g, i)) {
        const ArgandJsonToken *token = argand_json_token(r, i);
        const uint32_t v = (uint32_t)token->number;
        if (v == '"' || v == '\\') catalog_put(t, "\\%c", (char)v);
        else if (v < 0x20) catalog_put(t, "\\u%04x", v);
        else if (v < 0x80) catalog_put(t, "%c", (char)v);
        else if (v < 0x800) catalog_put(t, "%c%c", (char)(0xc0 | (v >> 6)), (char)(0x80 | (v & 63)));
        else if (v < 0x10000) catalog_put(t, "%c%c%c", (char)(0xe0 | (v >> 12)), (char)(0x80 | ((v >> 6) & 63)), (char)(0x80 | (v & 63)));
        else catalog_put(t, "%c%c%c%c", (char)(0xf0 | (v >> 18)), (char)(0x80 | ((v >> 12) & 63)), (char)(0x80 | ((v >> 6) & 63)), (char)(0x80 | (v & 63)));
    }
    catalog_put(t, "\"");
}

static void put_number_array(CatalogText *t, const ArgandJson *j, const char *name)
{
    const uint32_t at = j ? argand_json_field(j, 0, name) : ARGAND_JSON_NONE;
    if (at == ARGAND_JSON_NONE) return;
    const ArgandByteView span = argand_json_span(j, at);
    catalog_put(t, ",\"%s\":%.*s", name, (int)span.count, span.data);
}

static bool element_exists(ArgandSceneContext *c, const char *id)
{
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++)
        if (!strcmp(argand_scene_context_element_at(c, i, NULL), id)) return true;
    return false;
}

/* As the renderer takes a tween: from, to, duration, start. */
static void put_tween(CatalogText *t, const char *name, const double v[4])
{
    catalog_put(t, ",\"%s\":[%.17g,%.17g,%.17g,%.17g]", name, v[0], v[1], v[3], v[2]);
}

static void put_palette(CatalogText *t, const ArgandJson *content)
{
    catalog_put(t, ",\"palette\":{\"lockLightness\":%s", catalog_bool(content, "lockLightness", true) ? "true" : "false");
    put_number_array(t, content, "colors");
    put_number_array(t, content, "stopWidths");
    static const char *const values[] = {"background", "ink", "lightness", "chroma", "brightness", "hueOffset", "feather",
                                         "textLightness", "textChroma"};
    for (size_t k = 0; k < sizeof values / sizeof *values; k++)
        if (content && argand_json_field(content, 0, values[k]) != ARGAND_JSON_NONE)
            catalog_put(t, ",\"%s\":%.17g", values[k], catalog_number(content, values[k], 0));
    catalog_put(t, "}");
}

/* An Atelier window's strip: profile, side, action order and glyphs (by
 * action minimize maximize fade close), tool size and colors. */
static void put_atelier_chrome(CatalogText *t, const ArgandJson *content)
{
    static const char *const actions[4] = {"minimize", "maximize", "fade", "close"};
    char chrome[16], side[8];
    catalog_text(content, "chrome", chrome, sizeof chrome, "mac");
    catalog_text(content, "customSide", side, sizeof side, "right");
    const int profile = !strcmp(chrome, "windows") ? 1 : !strcmp(chrome, "gnome") ? 2 : !strcmp(chrome, "custom") ? 3 : 0;
    int order[4] = {0, 1, 2, 3};
    uint32_t glyphs[4] = {0x2013, 0x25a1, 0x25cc, 0xd7}, colors[4] = {0xe9bf65, 0x7fd3ab, 0xbb9ae5, 0xef8b99};
    const uint32_t o = content ? argand_json_field(content, 0, "customOrder") : ARGAND_JSON_NONE;
    int k = 0;
    for (uint32_t i = o != ARGAND_JSON_NONE ? argand_json_first(content, o) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE && k < 4; i = argand_json_after(content, o, i), k++)
        for (int a = 0; a < 4; a++) if (argand_json_string_equal(content, i, actions[a])) order[k] = a;
    const uint32_t g = content ? argand_json_field(content, 0, "customGlyphs") : ARGAND_JSON_NONE;
    k = 0;
    for (uint32_t i = g != ARGAND_JSON_NONE ? argand_json_first(content, g) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE && k < 4; i = argand_json_after(content, g, i), k++) {
        char text[8];
        size_t at = 0;
        if (!argand_json_string(content, i, text, sizeof text, NULL)) glyphs[k] = decode_at(text, strlen(text), &at);
    }
    const uint32_t tc = content ? argand_json_field(content, 0, "toolColors") : ARGAND_JSON_NONE;
    for (int a = 0; a < 4 && tc != ARGAND_JSON_NONE; a++) {
        const uint32_t v = argand_json_field(content, tc, actions[a]);
        if (v != ARGAND_JSON_NONE) colors[a] = (uint32_t)argand_json_token(content, v)->number;
    }
    catalog_put(t, ",\"chrome\":{\"profile\":%d,\"left\":%s,\"order\":[%d,%d,%d,%d],\"glyphs\":[%u,%u,%u,%u],"
                   "\"toolWidth\":%.0f,\"toolHeight\":%.0f,\"colors\":[%u,%u,%u,%u]}",
                profile, profile == 3 && !strcmp(side, "left") ? "true" : "false", order[0], order[1], order[2], order[3],
                glyphs[0], glyphs[1], glyphs[2], glyphs[3], catalog_number(content, "toolWidth", 6), catalog_number(content, "toolHeight", 2),
                colors[0], colors[1], colors[2], colors[3]);
}

/* The glass and the readable panel of a window without generated content. */
static void put_panel(CatalogText *t, const ArgandJson *rec, uint32_t ink, double share)
{
    char border[16];
    catalog_text(rec, "border", border, sizeof border, "rounded");
    catalog_put(t, ",\"panel\":{\"ink\":%u,\"glass\":%.17g,\"border\":\"%s\",\"padding\":%.0f,\"toolColumns\":%.0f,\"minColumns\":%.0f,"
                   "\"maxColumns\":%.0f,\"whole\":%.17g,\"gone\":%.17g,\"meshColumns\":%.0f,\"meshRows\":%.0f}",
                ink, share, border, catalog_number(rec, "padding", 1), catalog_number(rec, "chromeSize", 3), catalog_number(rec, "minColumns", 30),
                catalog_number(rec, "maxColumns", 78), catalog_number(rec, "fadeStartRatio", 1), catalog_number(rec, "fadeEndRatio", .22),
                catalog_number(rec, "meshColumns", 12), catalog_number(rec, "meshRows", 8));
    const uint32_t polygon = rec ? argand_json_field(rec, 0, "polygon") : ARGAND_JSON_NONE;
    if (polygon == ARGAND_JSON_NONE) return;
    const ArgandByteView v = argand_json_span(rec, polygon);
    catalog_put(t, ",\"polygon\":%.*s", (int)v.count, v.data);
}

static ArgandResult emit_scene(ArgandSceneContext *c)
{
    double ids[MAX_WINDOWS];
    const size_t n = windows_of(c, ids);
    const CatalogSize size = catalog_size(c);
    const ArgandJson *cam = catalog_record(c, "old.camera");
    const double selected = global_number(c, "selected", 0);
    const bool app = catalog_bool(catalog_record(c, "old.windows"), "appOn", false);
    /* The application draws over the chrome layer; plain windows under it. */
    const char *here = app ? "catalog.window-application" : "catalog.windows", *there = app ? "catalog.windows" : "catalog.window-application";
    CatalogText t = {0};
    if (element_exists(c, there)) catalog_put(&t, "[{\"op\":\"remove\",\"id\":\"%s\"},", there);
    else catalog_put(&t, "[");
    catalog_put(&t, "{\"op\":\"box\",\"id\":\"%s\",\"parent\":\"%s\",\"kind\":\"stack\",", here, app ? "shell.chrome" : "shell.content");
    catalog_put(&t, "\"item\":{\"columns\":{\"min\":%u,\"max\":%u,\"bounded\":true},\"rows\":{\"min\":%u,\"max\":%u,\"bounded\":true}},"
                    "\"paintHook\":{\"callback\":\"window-scene\",\"params\":{\"camera\":{\"position\":",
                size.columns, size.columns, size.rows, size.rows);
    const uint32_t p = cam ? argand_json_field(cam, 0, "position") : ARGAND_JSON_NONE;
    if (p != ARGAND_JSON_NONE) { const ArgandByteView v = argand_json_span(cam, p); catalog_put(&t, "%.*s", (int)v.count, v.data); }
    else catalog_put(&t, "[0,10,48]");
    char profile[16];
    catalog_text(cam, "profile", profile, sizeof profile, "");
    catalog_put(&t, ",\"yaw\":%.17g,\"pitch\":%.17g,\"roll\":%.17g,\"fov\":%.17g,\"near\":%.17g,\"far\":%.17g,"
                    "\"orthographic\":%s,\"span\":%.17g,\"rows\":%d},\"exact\":%s,"
                    "\"promptTop\":%d,\"dockPage\":%.0f,\"windows\":[",
                catalog_number(cam, "yaw", 0), catalog_number(cam, "pitch", -8), catalog_number(cam, "roll", 0), catalog_number(cam, "fov", 65),
                catalog_number(cam, "near", .15), catalog_number(cam, "far", 500), catalog_bool(cam, "orthographic", false) ? "true" : "false",
                catalog_number(cam, "span", 65), (int)viewport_rows(c), !strcmp(profile, "original") ? "true" : "false",
                (int)prompt_top(c), global_number(c, "dockPage", 0));
    ArgandResult r = ARGAND_RESULT_OK;
    bool first = true;
    const Window *chosen = NULL;
    Window windows[MAX_WINDOWS];
    for (size_t i = 0; i < n; i++) read_window(c, ids[i], &windows[i]);
    /* Far to near by camera depth, then by source order;
     * the depth is the renderer's, so it sorts with the camera it has. */
    for (size_t i = 0; i < n; i++) {
        const Window *w = &windows[i];
        if (w->id == selected) chosen = w;
        char rid[64];
        catalog_record_id("window", w->id, rid);
        const ArgandJson *rec = catalog_record(c, rid);
        if (w->atelier) {
            /* The genie's dock anchor: Atelier windows, and this one's rank by source index. */
            int studios = 0, index = 0;
            for (size_t k = 0; k < n; k++)
                if (windows_of_atelier(&windows[k])) { studios++; if (windows[k].c_source_index < w->c_source_index) index++; }
            char rid2[64], shape2[16], cid2[64];
            catalog_text(rec, "shape", shape2, sizeof shape2, "rectangle");
            int shape_index2 = 0;
            for (int k = 0; k < 12; k++) if (!strcmp(shape2, shape_names[k])) shape_index2 = k;
            catalog_record_id("window-content", w->id, cid2);
            (void)rid2;
            const ArgandJson *content2 = catalog_record(c, cid2);
            catalog_put(&t, "%s{\"atelier\":true,\"id\":%.0f,\"effect\":\"%s\",\"shape\":%d,\"width\":%.17g,\"height\":%.17g,"
                            "\"overshoot\":%.17g,\"bend\":%.17g,\"scatter\":%.17g,\"seed\":%.17g,\"position\":[%.17g,%.17g,%.17g],"
                            "\"yaw\":%.17g,\"pitch\":%.17g,\"roll\":%.17g,\"alpha\":%.17g,\"order\":%.17g,\"selected\":%s,"
                            "\"windows\":%d,\"index\":%d",
                        first ? "" : ",", w->id, w->effect + 18, shape_index2, catalog_number(rec, "width", 28), catalog_number(rec, "height", 22),
                        w->overshoot, w->bend, w->scatter, w->seed, w->position[0], w->position[1], w->position[2], w->yaw, w->pitch,
                        w->roll, w->alpha, w->order, w->id == selected ? "true" : "false", studios, index);
            first = false;
            put_tween(&t, "visibility", w->a_vis);
            put_tween(&t, "maximize", w->a_max);
            put_tween(&t, "fade", w->a_fade);
            put_tween(&t, "body", w->a_body);
            char title[1024];
            catalog_text(rec, "title", title, sizeof title, "");
            catalog_put(&t, ",\"title\":");
            catalog_put_string(&t, title, strlen(title));
            put_palette(&t, content2);
            put_atelier_chrome(&t, content2);
            const uint32_t poly = rec ? argand_json_field(rec, 0, "polygon") : ARGAND_JSON_NONE;
            if (poly != ARGAND_JSON_NONE) { const ArgandByteView v = argand_json_span(rec, poly); catalog_put(&t, ",\"polygon\":%.*s", (int)v.count, v.data); }
            else catalog_put(&t, ",\"polygon\":[[0.05,0.2],[0.35,0],[0.9,0.12],[1,0.8],[0.65,1],[0,0.85]]");
            catalog_put(&t, "}");
            continue;
        }
        char shape[16], label[96], cid[64];
        catalog_text(rec, "shape", shape, sizeof shape, "rectangle");
        int shape_index = 0;
        for (int k = 0; k < 12; k++) if (!strcmp(shape, shape_names[k])) shape_index = k;
        snprintf(label, sizeof label, "%s / %s", w->c_label, shape);
        for (char *q = label; *q && *q != ' '; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
        catalog_record_id("window-content", w->id, cid);
        const ArgandJson *content = catalog_record(c, cid);
        uint32_t ink = 0;
        double share = 1;
        if (!w->content && material_color && (r = material_color(c, (int)catalog_number(rec, "material", 2), "material", &ink, &share))) break;
        catalog_put(&t, "%s{\"effect\":\"%s\",\"shape\":%d,\"width\":%.17g,\"height\":%.17g,\"overshoot\":%.17g,\"bend\":%.17g,"
                        "\"scatter\":%.17g,\"anchorX\":%.17g,\"anchorY\":%.17g,\"folds\":%.17g,\"seed\":%.17g,"
                        "\"position\":[%.17g,%.17g,%.17g],\"yaw\":%.17g,\"pitch\":%.17g,\"roll\":%.17g,\"opacity\":%.17g,"
                        "\"order\":%.17g,\"visibility\":[%.17g,%.17g,%.17g,%.17g],\"maximize\":[%.17g,%.17g,%.17g,%.17g],"
                        "\"accentHue\":%.17g,\"title\":",
                    first ? "" : ",", (w->content ? w->c_effect : w->effect) + 18, shape_index, catalog_number(rec, "width", 28),
                    catalog_number(rec, "height", 22), w->overshoot, w->bend, w->scatter, w->anchor_x, w->anchor_y, w->folds, w->seed,
                    w->position[0], w->position[1], w->position[2], w->yaw, w->pitch, w->roll, opacity_of(w), w->order,
                    w->content ? w->c_from : w->from, w->content ? w->c_to : w->target,
                    w->content ? w->c_duration_us : w->duration_us, w->content ? w->c_at_us : w->at_us,
                    w->m_from, w->m_to, w->duration_us, w->m_at_us, w->c_source_index * 80 + 180);
        first = false;
        char title[1024];
        catalog_text(rec, "title", title, sizeof title, "");
        catalog_put_string(&t, title, strlen(title));
        char words[MAX_TEXT * 4 + 1];
        const char *text = w->content ? w->c_text ? w->c_text : "" : words;
        if (!w->content) catalog_text(rec, "text", words, sizeof words, "");
        catalog_put(&t, ",\"text\":");
        catalog_put_string(&t, text, strlen(text));
        catalog_put(&t, ",\"label\":");
        catalog_put_string(&t, label, strlen(label));
        put_palette(&t, content);
        put_number_array(&t, content, "waveform");
        /* A window asked out of the source geometry stands in the camera of the sky. */
        if (!catalog_bool(rec, "sourceGeometry", true)) catalog_put(&t, ",\"scene\":true");
        if (!w->content) put_panel(&t, rec, ink, share);
        catalog_put(&t, "}");
    }
    catalog_put(&t, "],\"dock\":[");
    for (size_t i = 0; !app && i < n; i++) {
        char rid[64], title[1024];
        catalog_record_id("window", windows[i].id, rid);
        catalog_text(catalog_record(c, rid), "title", title, sizeof title, "");
        if (i) catalog_put(&t, ",");
        catalog_put_string(&t, title, strlen(title));
    }
    catalog_put(&t, "]");
    if (app) {
        const ArgandJson *a = catalog_record(c, "old.window-application");
        char style[32], sampling[16], cid[64];
        catalog_text(a, "backgroundStyle", style, sizeof style, "double-axis");
        catalog_text(a, "sampling", sampling, sizeof sampling, "half");
        catalog_record_id("window-content", catalog_number(a, "paletteWindowId", 1), cid);
        catalog_put(&t, ",\"application\":{\"style\":\"%s\",\"sampling\":\"%s\",\"atUs\":%.17g,\"motionMs\":%.17g", style, sampling,
                    global_number(c, "appAtUs", 0), global_number(c, "appMotionMs", 0));
        static const struct { const char *name; double fallback; } numbers[] = {
            {"gradientScreens", .75}, {"gradientAngle", -18}, {"gradientSpeed", .06}, {"gradientPhase", 0}, {"pivotX", .5}, {"pivotY", .5},
            {"axisPitch", 20}, {"rotationSpeed", 4}, {"secondAxisSpeed", 2}, {"starDensity", .035}, {"fps", 60}, {"novaRegularity", 3}};
        for (size_t k = 0; k < sizeof numbers / sizeof *numbers; k++)
            catalog_put(&t, ",\"%s\":%.17g", numbers[k].name, catalog_number(a, numbers[k].name, numbers[k].fallback));
        uint32_t stars[64] = {46, 0xb7, 0x2219, 0x22c5, 0x2801, 0x2802, 0x2804, 0x2840, 0x2808, 0x2810, 0x2820, 0x2880};
        size_t count = 12;
        char glyphs[512];
        if (catalog_text(a, "starGlyphs", glyphs, sizeof glyphs, NULL))
            for (size_t at = 0, len = strlen(glyphs), k = count = 0; at < len && k < 64; k++, count++) stars[k] = decode_at(glyphs, len, &at);
        catalog_put(&t, ",\"starGlyphs\":[");
        for (size_t k = 0; k < count; k++) catalog_put(&t, "%s%u", k ? "," : "", stars[k]);
        catalog_put(&t, "]");
        put_palette(&t, catalog_record(c, cid));
        catalog_put(&t, ",\"draft\":");
        put_draft(c, &t);
        /* Dock tabs: Atelier windows by source index. */
        size_t order[MAX_WINDOWS], tabs = 0;
        for (size_t i = 0; i < n; i++) if (windows[i].atelier) order[tabs++] = i;
        for (size_t i = 1; i < tabs; i++)
            for (size_t k = i; k > 0 && windows[order[k - 1]].c_source_index > windows[order[k]].c_source_index; k--) {
                const size_t s = order[k]; order[k] = order[k - 1]; order[k - 1] = s;
            }
        catalog_put(&t, ",\"tabs\":[");
        for (size_t i = 0; i < tabs; i++) {
            const Window *w = &windows[order[i]];
            char rid[64], title[1024];
            catalog_record_id("window", w->id, rid);
            catalog_text(catalog_record(c, rid), "title", title, sizeof title, "");
            catalog_put(&t, "%s{\"mode\":%.0f,\"selected\":%s,\"title\":", i ? "," : "", w->mode, w->id == selected ? "true" : "false");
            catalog_put_string(&t, title, strlen(title));
            catalog_put(&t, "}");
        }
        catalog_put(&t, "]}");
    } else if (chosen && chosen->presentation) {
        /* The theatre toolbar of the selected window's presentation. */
        static const int mac[4] = {0, 1, 2, 3}, windows_order[4] = {1, 2, 3, 0}, gnome[4] = {3, 1, 2, 0};
        static const uint32_t glyphs_mac[4] = {0x25cf, 0x2212, '+', 0x25c7}, glyphs_windows[4] = {0xd7, '_', 0x25a1, 0x25c7},
                              glyphs_gnome[4] = {0xd7, 0x2304, 0x25a1, 0x25b1};
        const bool is_mac = !strcmp(chosen->chrome, "mac"), is_gnome = !strcmp(chosen->chrome, "gnome"), custom = !strcmp(chosen->chrome, "custom");
        int order[4];
        uint32_t glyphs[4];
        if (custom) {
            action_list((ArgandByteView){chosen->custom_order, strlen(chosen->custom_order)}, order);
            glyph_list((ArgandByteView){chosen->custom_glyphs, strlen(chosen->custom_glyphs)}, glyphs);
        } else {
            memcpy(order, is_mac ? mac : is_gnome ? gnome : windows_order, sizeof order);
            memcpy(glyphs, is_mac ? glyphs_mac : is_gnome ? glyphs_gnome : glyphs_windows, sizeof glyphs);
        }
        catalog_put(&t, ",\"toolbar\":{\"left\":%s,\"custom\":%s,\"width\":%.0f,\"height\":%.0f,\"columns\":%u,\"order\":[%d,%d,%d,%d],"
                        "\"glyphs\":[%u,%u,%u,%u]}",
                    is_mac || (custom && !strcmp(chosen->custom_side, "left")) ? "true" : "false", custom ? "true" : "false",
                    chosen->control_width, chosen->control_height, size.columns, order[0], order[1], order[2], order[3],
                    glyphs[0], glyphs[1], glyphs[2], glyphs[3]);
    }
    catalog_put(&t, "}}}]");
    for (size_t i = 0; i < n; i++) free(windows[i].c_text);
    if (!r) r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

/* An Atelier window is 30 to 120 wide and 16 to 120 tall. */
static ArgandResult atelier_size(ArgandSceneContext *c, double id)
{
    char rid[64];
    catalog_record_id("window", id, rid);
    const ArgandJson *rec = catalog_record(c, rid);
    const double width = catalog_number(rec, "width", 28), height = catalog_number(rec, "height", 22);
    return width >= 30 && width <= 120 && height >= 16 && height <= 120 ? ARGAND_RESULT_OK : argand_scene_context_fail(c, NULL, "State invariant rejected");
}

/* ---- window ---- */

/* The rules between the panel's fields, over everything the window was given. */
static ArgandResult panel_fits(ArgandSceneContext *c, double id)
{
    char rid[64];
    catalog_record_id("window", id, rid);
    const ArgandJson *rec = catalog_record(c, rid);
    const double least = catalog_number(rec, "minColumns", 30), most = catalog_number(rec, "maxColumns", 78);
    if (least > most) return argand_scene_context_fail(c, "minColumns", "minColumns is more than maxColumns");
    if (least <= 2 * (catalog_number(rec, "padding", 1) + 1))
        return argand_scene_context_fail(c, "minColumns", "minColumns leaves no room between the frame and the padding");
    return catalog_number(rec, "fadeEndRatio", .22) < catalog_number(rec, "fadeStartRatio", 1) ? ARGAND_RESULT_OK
        : argand_scene_context_fail(c, "fadeEndRatio", "fadeEndRatio must be below fadeStartRatio");
}

static ArgandResult window_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const double id = argand_scene_number(argand_scene_get(a, "id"));
    char sid[64];
    state_id(id, sid);
    Window w;
    const bool fresh = !catalog_record(c, sid);
    if (fresh) {
        double ids[MAX_WINDOWS];
        const size_t slot = windows_of(c, ids);
        if (slot >= MAX_WINDOWS) return argand_scene_context_fail(c, "id", "Component capacity reached");
        w = (Window){.id = id, .slot = (double)slot, .position = {(double)((int)slot % 3 - 1) * 24, 8 - (double)((int)slot / 3) * 20, 0},
                     .anchor_x = .5, .anchor_y = 1.15, .overshoot = .18, .scatter = 32, .bend = 9, .folds = 6,
                     .seed = catalog_number(catalog_record(c, "old.shell"), "seed", 2030), .duration_us = 600000, .alpha = .8,
                     .from = 0, .target = 1, .at_us = (double)argand_scene_context_time(c), .depth_fade = .008, .control_width = 10,
                     .control_height = 3};
        snprintf(w.effect, sizeof w.effect, "window-transition/glass-dissolve");
        snprintf(w.chrome, sizeof w.chrome, "mac");
        snprintf(w.custom_side, sizeof w.custom_side, "right");
        snprintf(w.custom_order, sizeof w.custom_order, "minimize,maximize,background,close");
        snprintf(w.custom_glyphs, sizeof w.custom_glyphs, "\xe2\x88\x92,\xe2\x96\xa1,\xe2\x97\x87,\xc3\x97");
        w.c_text = NULL;
    } else read_window(c, id, &w);
    if (w.content && choice_of(argand_scene_get(a, "shape"), "cloud polygon") >= 0) {
        free(w.c_text);
        return argand_scene_context_fail(c, "shape", "Textured windows require a source shape");
    }
    const ArgandResult fits = panel_fits(c, id);
    if (fits) { free(w.c_text); return fits; }
    const ArgandSceneArg effect = argand_scene_get(a, "effect");
    if (argand_scene_present(effect)) snprintf(w.effect, sizeof w.effect, "%.*s", (int)argand_scene_text(effect).count, argand_scene_text(effect).data);
    const ArgandSceneArg position = argand_scene_get(a, "position");
    if (argand_scene_present(position)) for (size_t k = 0; k < 3; k++) w.position[k] = argand_scene_number(argand_scene_item(position, k));
    struct { const char *name; double *value; } numbers[] = {
        {"yaw", &w.yaw}, {"pitch", &w.pitch}, {"roll", &w.roll}, {"anchorX", &w.anchor_x}, {"anchorY", &w.anchor_y},
        {"overshoot", &w.overshoot}, {"scatter", &w.scatter}, {"bend", &w.bend}, {"folds", &w.folds}, {"seed", &w.seed}};
    for (size_t k = 0; k < sizeof numbers / sizeof *numbers; k++)
        if (argand_scene_present(argand_scene_get(a, numbers[k].name))) *numbers[k].value = argand_scene_number(argand_scene_get(a, numbers[k].name));
    /* The presentation fields of a window command. */
    const ArgandSceneArg marker = argand_scene_get(a, "sourcePresentation"), alpha = argand_scene_get(a, "alpha");
    if (argand_scene_present(alpha)) w.alpha = argand_scene_number(alpha);
    static const char *const source_fields[] = {"depthFade", "chrome", "controlWidth", "controlHeight", "customSide", "customOrder", "customGlyphs"};
    bool any = false;
    for (size_t k = 0; k < sizeof source_fields / sizeof *source_fields; k++) any |= argand_scene_present(argand_scene_get(a, source_fields[k]));
    if (argand_scene_present(marker) && !argand_scene_bool(marker)) w.presentation = false;
    else if (argand_scene_present(marker) || any || (w.presentation && argand_scene_present(alpha))) {
        if (!w.presentation) {
            w.depth_fade = .008; w.control_width = 10; w.control_height = 3;
            snprintf(w.chrome, sizeof w.chrome, "mac");
            snprintf(w.custom_side, sizeof w.custom_side, "right");
            snprintf(w.custom_order, sizeof w.custom_order, "minimize,maximize,background,close");
            snprintf(w.custom_glyphs, sizeof w.custom_glyphs, "\xe2\x88\x92,\xe2\x96\xa1,\xe2\x97\x87,\xc3\x97");
            if (!argand_scene_present(alpha)) w.alpha = .85;
        }
        w.presentation = true;
        if (argand_scene_present(argand_scene_get(a, "depthFade"))) w.depth_fade = argand_scene_number(argand_scene_get(a, "depthFade"));
        if (argand_scene_present(argand_scene_get(a, "controlWidth"))) w.control_width = argand_scene_number(argand_scene_get(a, "controlWidth"));
        if (argand_scene_present(argand_scene_get(a, "controlHeight"))) w.control_height = argand_scene_number(argand_scene_get(a, "controlHeight"));
        const struct { const char *name; char *out; size_t size; } texts[] = {
            {"chrome", w.chrome, sizeof w.chrome}, {"customSide", w.custom_side, sizeof w.custom_side},
            {"customOrder", w.custom_order, sizeof w.custom_order}, {"customGlyphs", w.custom_glyphs, sizeof w.custom_glyphs}};
        for (size_t k = 0; k < sizeof texts / sizeof *texts; k++) {
            const ArgandSceneArg v = argand_scene_get(a, texts[k].name);
            if (argand_scene_present(v)) snprintf(texts[k].out, texts[k].size, "%.*s", (int)argand_scene_text(v).count, argand_scene_text(v).data);
        }
    }
    if (argand_scene_present(argand_scene_get(a, "durationMs"))) w.duration_us = argand_scene_number(argand_scene_get(a, "durationMs")) * 1000;
    ArgandResult r = select_window(c, &w);
    if (!r && w.atelier) r = atelier_size(c, id);
    if (!r) r = write_window(c, &w);
    free(w.c_text);
    return r ? r : emit_scene(c);
}

/* ---- window-content ---- */

static ArgandResult content_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = integer_in(c, a, "id", 1, 65535);
    if (!r && !argand_scene_present(argand_scene_get(a, "id"))) r = argand_scene_context_fail(c, "id", "Window content id required");
    char sid[64];
    state_id(argand_scene_number(argand_scene_get(a, "id")), sid);
    if (!r && !catalog_record(c, sid)) r = argand_scene_context_fail(c, "id", "Window content requires an existing window");
    if (!r) r = integer_in(c, a, "sourceIndex", 0, 31);
    const ArgandSceneArg label = argand_scene_get(a, "label");
    if (!r && argand_scene_present(label)) {
        const ArgandByteView v = argand_scene_text(label);
        bool ok = v.count >= 1 && v.count <= 64;
        for (size_t i = 0; ok && i < v.count; i++) {
            const char ch = v.data[i];
            ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '.' || ch == '-';
        }
        if (!ok) r = argand_scene_context_fail(c, "label", "Invalid source window document or label");
    }
    const ArgandSceneArg text = argand_scene_get(a, "text");
    if (!r && argand_scene_present(text) && scalars(argand_scene_text(text), 4096, true) < 0)
        r = argand_scene_context_fail(c, "text", "Invalid generated window text");
    if (!r) r = integer_in(c, a, "background", 0, 0xffffff);
    if (!r) r = integer_in(c, a, "ink", 0, 0xffffff);
    const ArgandSceneArg colors = argand_scene_get(a, "colors"), widths = argand_scene_get(a, "stopWidths"), wave = argand_scene_get(a, "waveform");
    if (!r && argand_scene_present(colors)) {
        if (argand_scene_items(colors) < 1 || argand_scene_items(colors) > 32) r = argand_scene_context_fail(c, "colors", "Source palette requires one to 32 colors");
        for (size_t i = 0; !r && i < argand_scene_items(colors); i++) {
            const double v = argand_scene_number(argand_scene_item(colors, i));
            if (!(v >= 0 && v <= 0xffffff && v == floor(v))) r = argand_scene_context_fail(c, "colors", "Invalid source palette RGB");
        }
    }
    if (!r && argand_scene_present(widths) && argand_scene_items(widths) > 32) r = argand_scene_context_fail(c, "stopWidths", "Invalid source stop widths");
    for (size_t i = 0; !r && argand_scene_present(widths) && i < argand_scene_items(widths); i++) {
        const double v = argand_scene_number(argand_scene_item(widths, i));
        if (!(v >= .05 && v <= 16)) r = argand_scene_context_fail(c, "stopWidths", "Source palette option outside domain");
    }
    if (!r) r = number_in(c, a, "lightness", .05, .95);
    if (!r) r = number_in(c, a, "chroma", 0, .4);
    if (!r) r = number_in(c, a, "brightness", 0, 1);
    if (!r) r = number_in(c, a, "hueOffset", -360, 360);
    if (!r) r = number_in(c, a, "feather", 0, 1);
    if (!r) r = number_in(c, a, "textLightness", .35, .95);
    if (!r) r = number_in(c, a, "textChroma", 0, .3);
    if (!r && argand_scene_present(wave) && argand_scene_items(wave) != 128) r = argand_scene_context_fail(c, "waveform", "Source waveform requires 128 samples");
    /* The Atelier fields of a window command: its controls count only with the profile or on an Atelier window. */
    const ArgandSceneArg profile = argand_scene_get(a, "profile");
    if (!r && argand_scene_present(profile) && !is_text(profile, "atelier")) r = argand_scene_context_fail(c, "profile", "Unknown generated window profile");
    Window w;
    read_window(c, argand_scene_number(argand_scene_get(a, "id")), &w);
    free(w.c_text);
    if (r || (!w.atelier && !argand_scene_present(profile))) return r;
    r = choice_in(c, a, "chrome", "mac windows gnome custom");
    if (!r) r = choice_in(c, a, "customSide", "left right");
    if (!r) r = integer_in(c, a, "toolWidth", 5, 10);
    if (!r) r = integer_in(c, a, "toolHeight", 2, 4);
    if (!r) r = number_in(c, a, "fadeFloor", 0, 1);
    const ArgandSceneArg glyphs = argand_scene_get(a, "customGlyphs"), order = argand_scene_get(a, "customOrder"), tools = argand_scene_get(a, "toolColors");
    if (!r && argand_scene_present(glyphs)) {
        bool ok = argand_scene_items(glyphs) == 4;
        for (size_t k = 0; ok && k < 4; k++) {
            const ArgandByteView v = argand_scene_text(argand_scene_item(glyphs, k));
            size_t at = 0;
            const uint32_t g = v.count ? decode_at(v.data, v.count, &at) : 0;
            ok = v.count && at == v.count && ((g >= 32 && g <= 126) || (g >= 161 && g <= 767 && g != 173) || (g >= 880 && g <= 1023) ||
                 (g >= 8208 && g <= 8231) || (g >= 8592 && g <= 8959) || (g >= 9472 && g <= 9724) || (g >= 10240 && g <= 10495) ||
                 g == 8962 || g == 8976 || g == 9733 || g == 9734 || g == 9744 || g == 9745 || g == 10022 || g == 10023 ||
                 g == 10038 || g == 10041);
        }
        if (!ok) r = argand_scene_context_fail(c, "customGlyphs", "Invalid Atelier tool glyph");
    }
    if (!r && argand_scene_present(order)) {
        unsigned seen = 0;
        bool ok = argand_scene_items(order) == 4;
        for (size_t k = 0; ok && k < 4; k++) {
            const int i = choice_of(argand_scene_item(order, k), "minimize maximize fade close");
            ok = i >= 0 && !(seen & (1u << i));
            if (ok) seen |= 1u << i;
        }
        if (!ok) r = argand_scene_context_fail(c, "customOrder", "Invalid Atelier action order");
    }
    if (!r && argand_scene_present(tools)) r = catalog_members(c, tools, "toolColors", "minimize maximize fade close");
    static const char *const actions[4] = {"minimize", "maximize", "fade", "close"};
    for (int k = 0; !r && argand_scene_present(tools) && k < 4; k++) {
        uint32_t token;
        const ArgandJson *j = argand_scene_json(tools, &token);
        const uint32_t v = j ? argand_json_field(j, token, actions[k]) : ARGAND_JSON_NONE;
        if (v == ARGAND_JSON_NONE) continue;
        const double x = argand_json_token(j, v)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, v)->number : -1;
        if (!(x >= 0 && x <= 0xffffff && x == floor(x))) r = argand_scene_context_fail(c, "toolColors", "Invalid Atelier RGB");
    }
    return r;
}

static ArgandResult content_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const double id = argand_scene_number(argand_scene_get(a, "id"));
    Window w;
    read_window(c, id, &w);
    char rid[64], shape[16];
    catalog_record_id("window", id, rid);
    const ArgandJson *rec = catalog_record(c, rid);
    catalog_text(rec, "shape", shape, sizeof shape, "rectangle");
    ArgandResult r = ARGAND_RESULT_OK;
    if ((!strcmp(shape, "cloud") || !strcmp(shape, "polygon")) && !w.atelier && !is_text(argand_scene_get(a, "profile"), "atelier"))
        r = argand_scene_context_fail(c, "id", "Generated windows require an source shape");
    if (!r && !w.content) {
        /* The content takes the window's clocks, text and effect as they are now. */
        w.content = true;
        w.c_source_index = w.slot;
        snprintf(w.c_label, sizeof w.c_label, "w%.0f", id);
        char text[MAX_TEXT * 4 + 1];
        catalog_text(rec, "text", text, sizeof text, "");
        free(w.c_text);
        w.c_text = malloc(strlen(text) + 1);
        if (w.c_text) memcpy(w.c_text, text, strlen(text) + 1);
        w.c_from = w.from; w.c_to = w.target; w.c_duration_us = w.duration_us; w.c_at_us = w.at_us;
        w.m_at_us = (double)argand_scene_context_time(c);
        w.m_from = w.m_to = w.maximized ? 1 : 0;
        snprintf(w.c_effect, sizeof w.c_effect, "%s", w.effect);
    }
    if (!r && argand_scene_present(argand_scene_get(a, "sourceIndex"))) w.c_source_index = argand_scene_number(argand_scene_get(a, "sourceIndex"));
    const ArgandSceneArg label = argand_scene_get(a, "label"), text = argand_scene_get(a, "text");
    if (!r && argand_scene_present(label)) snprintf(w.c_label, sizeof w.c_label, "%.*s", (int)argand_scene_text(label).count, argand_scene_text(label).data);
    if (!r && argand_scene_present(text)) {
        free(w.c_text);
        w.c_text = malloc(argand_scene_text(text).count + 1);
        if (w.c_text) { memcpy(w.c_text, argand_scene_text(text).data, argand_scene_text(text).count); w.c_text[argand_scene_text(text).count] = 0; }
    }
    if (!r && !w.c_text) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && !w.atelier && is_text(argand_scene_get(a, "profile"), "atelier")) {
        /* Atelier content starts shown, at its slot in the source order. */
        w.atelier = true;
        w.mode = 0;
        w.rolled = false;
        const double one[4] = {1, 1, 0, 0}, zero[4] = {0, 0, 0, 0};
        memcpy(w.a_vis, one, sizeof one); memcpy(w.a_fade, one, sizeof one); memcpy(w.a_body, one, sizeof one);
        memcpy(w.a_max, zero, sizeof zero);
        w.order = w.slot + 1;
    }
    if (!r && w.atelier) r = atelier_size(c, id);
    if (!r) r = write_window(c, &w);
    free(w.c_text);
    return r ? r : emit_scene(c);
}

/* ---- window-action ---- */

static ArgandResult action_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = integer_in(c, a, "id", 1, 65535);
    if (!r) r = choice_in(c, a, "action", action_names);
    if (!r) r = effect_in(c, a);
    if (!r) r = duration_in(c, a, "durationMs");
    if (!r) r = number_in(c, a, "dx", -1000, 1000);
    if (!r) r = number_in(c, a, "dy", -1000, 1000);
    if (!r) r = number_in(c, a, "forward", -1000, 1000);
    if (!r) r = number_in(c, a, "yaw", -3600, 3600);
    if (!r) r = number_in(c, a, "pitch", -3600, 3600);
    if (!r) r = number_in(c, a, "roll", -3600, 3600);
    const int action = argand_scene_present(argand_scene_get(a, "action")) ? choice_of(argand_scene_get(a, "action"), action_names) : RESTORE;
    if (!r && (action == VISIT || action == SUMMON || action == MOVE || (action >= READ && action != FADE)))
        r = argand_scene_context_fail(c, "action", "this window action is not drawn by the catalog vocabulary so far");
    return r;
}

static ArgandResult action_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg given = argand_scene_get(a, "id");
    const double id = argand_scene_present(given) ? argand_scene_number(given) : global_number(c, "selected", 0);
    char sid[64];
    state_id(id, sid);
    if (!catalog_record(c, sid)) return argand_scene_context_fail(c, "id", "Window not found");
    const int action = argand_scene_present(argand_scene_get(a, "action")) ? choice_of(argand_scene_get(a, "action"), action_names) : RESTORE;
    Window w;
    read_window(c, id, &w);
    const double now = (double)argand_scene_context_time(c);
    const double current = smooth(w.from, w.target, w.duration_us, w.at_us, now);
    if (action == FADE) {
        if (argand_scene_present(argand_scene_get(a, "durationMs"))) w.duration_us = argand_scene_number(argand_scene_get(a, "durationMs")) * 1000;
        ArgandResult r = w.atelier ? ARGAND_RESULT_OK : argand_scene_context_fail(c, "action", "Fade requires Atelier content");
        if (!r) {
            /* Fade toggles between the content's floor and whole. */
            char cid[64];
            catalog_record_id("window-content", id, cid);
            const double t = app_now(c), to = w.a_fade[1] > .5 ? catalog_number(catalog_record(c, cid), "fadeFloor", .16) : 1;
            w.a_fade[0] = smooth(w.a_fade[0], w.a_fade[1], w.a_fade[3], w.a_fade[2], t);
            w.a_fade[1] = to; w.a_fade[2] = t; w.a_fade[3] = w.duration_us;
            w.target = w.a_vis[1] > 0;
            r = write_window(c, &w);
        }
        free(w.c_text);
        return r ? r : emit_scene(c);
    }
    const ArgandSceneArg effect = argand_scene_get(a, "effect");
    if (argand_scene_present(effect)) snprintf(w.effect, sizeof w.effect, "%.*s", (int)argand_scene_text(effect).count, argand_scene_text(effect).data);
    if (argand_scene_present(argand_scene_get(a, "durationMs"))) w.duration_us = argand_scene_number(argand_scene_get(a, "durationMs")) * 1000;
    bool select = true;
    if (w.atelier && (action == RESTORE || action == MINIMIZE || action == CLOSE || action == MAXIMIZE || action == ROLL_UP || action == ROLL_DOWN)) {
        /* An Atelier window action, on the application clock. */
        const double t = app_now(c), d = w.duration_us;
        #define SET(tw, value) do { const double from_ = smooth((tw)[0], (tw)[1], (tw)[3], (tw)[2], t); \
                                    (tw)[0] = from_; (tw)[1] = (value); (tw)[2] = t; (tw)[3] = d; } while (0)
        if (action == RESTORE) { SET(w.a_vis, 1); SET(w.a_fade, 1); SET(w.a_body, 1); w.mode = 0; w.rolled = false; }
        else if (action == MINIMIZE || action == CLOSE) { SET(w.a_vis, 0); w.mode = action == MINIMIZE ? 1 : 2; }
        else if (action == MAXIMIZE) { SET(w.a_max, w.maximized ? 0 : 1); w.maximized = !w.maximized; SET(w.a_vis, 1); w.mode = 0; }
        else { SET(w.a_body, action == ROLL_UP ? 0 : 1); w.rolled = action == ROLL_UP; }
        #undef SET
        w.target = w.a_vis[1] > 0;
        select = action == RESTORE || action == MAXIMIZE;
    } else if (w.content && (action == RESTORE || action == MINIMIZE || action == CLOSE || action == MAXIMIZE || action == ROLL_UP || action == ROLL_DOWN)) {
        /* A generated-content window action. */
        const double vis = smooth(w.c_from, w.c_to, w.c_duration_us, w.c_at_us, now);
        const double max = smooth(w.m_from, w.m_to, w.duration_us, w.m_at_us, now);
        if (action == MAXIMIZE) {
            if (vis < 1) { w.c_from = vis; w.c_to = 1; w.c_duration_us = w.duration_us * (1 - vis); w.c_at_us = now; snprintf(w.c_effect, sizeof w.c_effect, "%s", w.effect); }
            w.m_from = max; w.m_to = w.maximized ? 0 : 1; w.m_at_us = now; w.maximized = w.m_to != 0; w.target = 1;
        } else {
            if (action == RESTORE) { w.m_from = max; w.m_to = 0; w.m_at_us = now; w.maximized = false; }
            w.c_from = vis;
            w.c_to = action == RESTORE || action == ROLL_DOWN ? 1 : action == ROLL_UP ? .16 : 0;
            w.c_duration_us = w.duration_us * (fabs(w.c_to - vis) > .1 ? fabs(w.c_to - vis) : .1);
            w.c_at_us = now;
            snprintf(w.c_effect, sizeof w.c_effect, "%s", action == ROLL_UP || action == ROLL_DOWN ? "window-transition/scroll-up" : w.effect);
            w.target = w.c_to > 0;
        }
        w.from = vis;
        w.at_us = now;
    } else if (action < MOVE || action >= ROLL_UP) {
        w.from = current;
        w.target = action == RESTORE || action == MAXIMIZE || action == ROLL_DOWN;
        if (action == MAXIMIZE || action == RESTORE) {
            w.m_from = smooth(w.m_from, w.m_to, w.duration_us, w.m_at_us, now);
            w.maximized = action == MAXIMIZE && !w.maximized;
            w.m_to = w.maximized ? 1 : 0;
            w.m_at_us = now;
        }
        w.at_us = now;
    } else if (action == ROTATE) {
        w.yaw += argand_scene_number(argand_scene_get(a, "yaw"));
        w.pitch += argand_scene_number(argand_scene_get(a, "pitch"));
        w.roll += argand_scene_number(argand_scene_get(a, "roll"));
    }
    ArgandResult r = select ? select_window(c, &w) : ARGAND_RESULT_OK;
    if (!r) r = write_window(c, &w);
    free(w.c_text);
    return r ? r : emit_scene(c);
}

/* ---- remove-window-content ---- */

static ArgandResult remove_record(ArgandSceneContext *c, const char *id)
{
    if (!element_exists(c, id)) return ARGAND_RESULT_OK;
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"remove\",\"id\":\"%s\"}", id);
    const ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

static ArgandResult remove_content_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg given = argand_scene_get(a, "id");
    const double id = argand_scene_number(given);
    char sid[64], cid[64];
    state_id(id, sid);
    if (!argand_scene_present(given) || !(id >= 1 && id <= 65535 && id == floor(id))) return argand_scene_context_fail(c, "id", "Window content id required");
    if (!catalog_record(c, sid)) return argand_scene_context_fail(c, "id", "Window content requires an existing window");
    Window w;
    read_window(c, id, &w);
    w.content = w.atelier = w.rolled = false;
    w.mode = 0;
    if (!w.presentation) w.order = 0;
    catalog_record_id("window-content", id, cid);
    ArgandResult r = write_window(c, &w);
    free(w.c_text);
    if (!r) r = remove_record(c, cid);
    return r ? r : emit_scene(c);
}

/* ---- window-application ---- */

static ArgandResult application_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = choice_in(c, a, "scene", "windows shapes atelier-windows observatory");
    if (!r) r = choice_in(c, a, "backgroundStyle", "linear double-axis wave plasma caustics vortex contours aurora woven moire tunnel diamond "
                                                    "bilinear checker warp");
    if (!r) r = choice_in(c, a, "sampling", "half vertical braille cell");
    static const struct { const char *name; double lo, hi; } ranges[] = {
        {"fps", 1, 120}, {"gradientScreens", .05, 8}, {"gradientAngle", -360, 360}, {"gradientSpeed", -2, 2}, {"gradientPhase", -8, 8},
        {"pivotX", -3, 4}, {"pivotY", -3, 4}, {"axisPitch", -180, 180}, {"rotationSpeed", -90, 90}, {"secondAxisSpeed", -90, 90},
        {"starDensity", 0, .3}, {"novaRegularity", 0, 60}};
    for (size_t k = 0; !r && k < sizeof ranges / sizeof *ranges; k++) r = number_in(c, a, ranges[k].name, ranges[k].lo, ranges[k].hi);
    if (!r) r = integer_in(c, a, "paletteWindowId", 1, 65535);
    const ArgandSceneArg glyphs = argand_scene_get(a, "starGlyphs");
    if (!r && argand_scene_present(glyphs) && (scalars(argand_scene_text(glyphs), 64, true) < 1)) r = argand_scene_context_fail(c, "starGlyphs", "Invalid star glyphs");
    const ArgandSceneArg scene = argand_scene_get(a, "scene");
    if (!r && (!argand_scene_present(scene) ? !catalog_record(c, "old.window-application") : !is_text(scene, "atelier-windows")))
        r = argand_scene_context_fail(c, "scene", "only the atelier-windows application is drawn by the catalog vocabulary so far");
    return r;
}

static ArgandResult application_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    const ArgandJson *app = catalog_record(c, "old.window-application");
    char scene[32], sid[64];
    catalog_text(app, "scene", scene, sizeof scene, "windows");
    if (strcmp(scene, "atelier-windows")) return argand_scene_context_fail(c, "scene", "only the atelier-windows application is drawn by the catalog vocabulary so far");
    state_id(catalog_number(app, "paletteWindowId", 1), sid);
    if (!catalog_bool(catalog_record(c, sid), "content", false)) return argand_scene_context_fail(c, "paletteWindowId", "Palette window needs generated content");
    const double now = (double)argand_scene_context_time(c);
    ArgandResult r = ARGAND_RESULT_OK;
    if (!catalog_bool(catalog_record(c, "old.windows"), "appOn", false)) {
        char members[96];
        snprintf(members, sizeof members, "\"appOn\":true,\"appAtUs\":%.0f,\"appMotionMs\":0", now);
        r = write_global(c, members);
    } else if (global_number(c, "appAtUs", 0) != now)
        r = argand_scene_context_fail(c, NULL, "changing a running window application is not drawn by the catalog vocabulary so far");
    return r ? r : emit_scene(c);
}

static ArgandResult remove_application_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    ArgandResult r = write_global(c, "\"appOn\":false");
    if (!r) r = remove_record(c, "old.window-application");
    return r ? r : emit_scene(c);
}

/* After a shell sync: the windows follow the camera, size, environment and prompt. */
static ArgandResult resync(ArgandSceneContext *c)
{
    return element_exists(c, "catalog.windows") || element_exists(c, "catalog.window-application") ? emit_scene(c) : ARGAND_RESULT_OK;
}

ArgandResult catalog_register_window(ArgandScene *scene, CatalogMaterialStatic material_static)
{
    material_color = material_static;
    const ArgandSceneOp state = {.name = "catalog.window-state", .help = "A catalog window's clocks, pose and selection as its commands left them.",
                                 .kind = ARGAND_SCENE_OP_ELEMENT, .fields = state_fields, .field_count = sizeof state_fields / sizeof *state_fields,
                                 .apply = state_realize};
    ArgandResult r = argand_scene_register(scene, &state);
    if (!r) r = catalog_shell_follow(resync);
    const CatalogOp ops[] = {
        {.name = "window",
         .supported = "id title text effect shape polygon position yaw pitch roll width height alpha durationMs anchorX anchorY overshoot "
                      "scatter bend folds seed sourceGeometry sourcePresentation depthFade chrome controlWidth controlHeight customSide "
                      "customOrder customGlyphs material border padding chromeSize minColumns maxColumns fadeStartRatio fadeEndRatio "
                      "meshColumns meshRows",
         .drives = "box paint hook window-scene (glass and a readable panel in the scene camera, or window-content's generated window "
                   "through the source geometry and camera; dock, theatre toolbar)",
         .check = window_check, .apply = window_apply},
        {.name = "window-content",
         .supported = "id label sourceIndex text colors stopWidths background ink lightness chroma brightness hueOffset lockLightness "
                      "feather textLightness textChroma waveform profile chrome toolWidth toolHeight customSide customOrder "
                      "customGlyphs toolColors toolColors.* fadeFloor",
         .drives = "window-scene: generated texture (palette gradient, framed title, document, scope, footer)",
         .check = content_check, .apply = content_apply},
        {.name = "remove-window-content", .supported = "id", .drives = "window-scene: the window loses its generated content",
         .apply = remove_content_apply, .flags = CATALOG_NO_RECORD},
        {.name = "window-application",
         .supported = "paletteWindowId scene fps backgroundStyle sampling gradientScreens gradientAngle gradientSpeed gradientPhase pivotX "
                      "pivotY axisPitch rotationSpeed secondAxisSpeed starDensity starGlyphs novaRegularity",
         .drives = "window-scene application: window-catalog backdrop field, Atelier stars and chrome over the chrome layer",
         .check = application_check, .apply = application_apply, .flags = CATALOG_SINGLETON},
        {.name = "remove-window-application", .supported = "", .drives = "window-scene: the application is removed",
         .apply = remove_application_apply, .flags = CATALOG_NO_RECORD},
        {.name = "window-action", .supported = "id action durationMs effect yaw pitch roll",
         .drives = "window-scene: visibility, maximize and roll clocks of the catalog window actions",
         .check = action_check, .apply = action_apply, .flags = CATALOG_NO_RECORD},
    };
    for (size_t i = 0; !r && i < sizeof ops / sizeof *ops; i++) r = catalog_implement(scene, &ops[i]);
    return r;
}
