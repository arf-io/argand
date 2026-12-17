/* The window-catalog example's scenes, compiled from its own source
 * (main.c, with its entry point renamed): a stock window transition placed
 * in one of the example's scenes, and the SDK's glass. The panel-mesh op's
 * own "transition" field and the shade op's "glass" and "background" fields
 * select the stock looks without a callback.
 *
 * "window-transition" provides a panel-mesh's place and shade (the SDK's
 * argand_window_transition_place and _shade). Params:
 * transition (a name), source (bool: the source-profile mesh), enter
 * (bool), scene (axis, posed or pair) and window (moving or still). The
 * time comes from the element's clock field, in microseconds, as the
 * example takes it from its command line.
 * "window-glass" is a cell shade. Params: color, alpha, lines (any number of
 * strings, one a row), ink (one colour per line) and indent.
 * "window-glass-content" is a panel-content provider (the content op): the
 * dock tab glass of the example, over what lies beneath.
 *
 * "window-scene" is a paint hook drawing generated windows over what is
 * beneath the node, as the example's window pass does: the windows in
 * the order given (far to near) into one depth buffer, the dock, then the
 * theatre toolbar. Params: camera {position, yaw, pitch, roll, fov, near,
 * far, orthographic, span, rows}; promptTop; windows [{effect, shape, width, height, overshoot,
 * bend, scatter, anchorX, anchorY, folds, seed, position, yaw, pitch,
 * roll, opacity, visibility and maximize as [from, to, durationUs, atUs]
 * (smoothstep on the paint clock), title, text, label, accentHue, palette
 * {colors, stopWidths, background, ink, lightness, chroma, brightness,
 * hueOffset, feather, textLightness, textChroma, lockLightness},
 * waveform (128), scene (bool: in the camera of the sky, whose field of
 * view spans the height)}]; dock (titles) and dockPage; toolbar {left, custom,
 * order (four of close minimize maximize background as 0..3), glyphs
 * (four scalars), width, height, columns}.
 * A window without generated content is {panel {ink, border (none, rounded,
 * square, double or heavy), padding, toolColumns, minColumns, maxColumns,
 * glass (the faces' share of the opacity), whole and gone (the share of its
 * size at which the panel is whole, and gone), meshColumns, meshRows},
 * polygon ([u, v] points)} with the members above: glass in the scene's
 * camera and a readable panel over it.
 * An Atelier window is {atelier: true, id, effect, shape, width, height,
 * overshoot, bend, scatter, seed, position, yaw, pitch, roll, alpha,
 * order, visibility, maximize, fade and body tweens, title, selected,
 * chrome {profile, left, order, glyphs, toolWidth, toolHeight, colors},
 * palette, polygon ([u, v] points), windows, index}; it sorts by -z.
 * application {style, sampling, gradientScreens, gradientAngle,
 * gradientSpeed, gradientPhase, pivotX, pivotY, axisPitch, rotationSpeed,
 * secondAxisSpeed, starDensity, starGlyphs, fps, atUs, motionMs, palette,
 * draft, tabs [{title, mode, selected}]} draws the Spatial Atelier around
 * the windows, whose tweens then run on the application clock. */
#include "streams.h"

#define main window_catalog_main
#include "../../window-catalog/main.c"
#undef main

#include "../../window-catalog/application.h"
#include "../../window-catalog/panel.h"

#include <float.h>

/* A stock window transition (<argand/window_transition.h>) placed as the
 * example's scene places it, at the visibility of the element's clock. */
typedef struct Transition { ArgandWindowTransition *transition; double visibility; } Transition;

static ArgandResult fill_mesh(void *instance, void *record)
{
    Transition *t = instance;
    ArgandPanelMesh *mesh = record, program;
    const ArgandResult r = argand_window_transition_mesh(t->transition, t->visibility, mesh->source, mesh->region, mesh->viewport, &program);
    if (r) return r;
    mesh->place = program.place;
    mesh->place_context = program.place_context;
    mesh->shade = program.shade;
    mesh->shade_context = program.shade_context;
    return ARGAND_RESULT_OK;
}

static bool param_flag(const ArgandJson *params, uint32_t at, const char *name)
{
    const uint32_t field = argand_json_field(params, at, name);
    return field != ARGAND_JSON_NONE && argand_json_token(params, field)->type == ARGAND_JSON_TRUE;
}

/* A stock transition's name, without the catalogue's "window-transition/"
 * prefix, as the SDK's own string; NULL when it names none. */
static const char *transition_name(const char *name)
{
    size_t index;
    ArgandWindowTransitionInfo info;
    if (!strncmp(name, "window-transition/", 18)) name += 18;
    return argand_window_transition_find(name, &index) || argand_window_transition_info(index, &info) ? NULL : info.name;
}

static ArgandResult make_transition(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user;
    char name[64], which[16], scene_name[16];
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    const char *transition = transition_name(param_text(params, at, "transition", name, sizeof name));
    const bool source = param_flag(params, at, "source"), enter = param_flag(params, at, "enter");
    param_text(params, at, "scene", scene_name, sizeof scene_name);
    const Scene *scene = NULL;
    for (size_t i = 0; i < sizeof(scenes) / sizeof(*scenes); ++i) if (!strcmp(scene_name, scenes[i].name)) scene = &scenes[i];
    if (!transition || !scene) return ARGAND_RESULT_INVALID_ARGUMENT;
    const bool still = !strcmp(param_text(params, at, "window", which, sizeof which), "still");
    const double t = look_clamp(argand_scene_number(argand_scene_get(element, "clock")) / 1e6, 0, 1), eased = t * t * (3 - 2 * t);
    Transition *x = calloc(1, sizeof *x);
    if (!x) return ARGAND_RESULT_ALLOCATION_FAILED;
    /* The still window of the pair is a whole glass-dissolve. */
    x->visibility = still ? 1 : enter ? eased : 1 - eased;
    const ArgandResult r = scene_window(still ? "glass-dissolve" : transition, source, scene, still, &x->transition);
    if (r) { free(x); return r; }
    *instance = x;
    return ARGAND_RESULT_OK;
}

static void release_transition(void *user, void *instance)
{
    (void)user;
    Transition *t = instance;
    if (t) argand_window_transition_destroy(t->transition);
    free(t);
}

/* The SDK's glass (argand_window_glass_shade) with the lines and inks it
 * borrows, and the lines' text, in one block. */
typedef struct GlassPanel { ArgandWindowGlass glass; ArgandByteView *lines; ArgandRgba *ink; char *text; } GlassPanel;

static size_t list_count(const ArgandJson *params, uint32_t list)
{
    size_t n = 0;
    for (uint32_t i = list != ARGAND_JSON_NONE ? argand_json_first(params, list) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE;
         i = argand_json_after(params, list, i)) n++;
    return n;
}

static ArgandResult make_glass(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t lines = argand_json_field(params, at, "lines"), ink = argand_json_field(params, at, "ink");
    const size_t count = list_count(params, lines);
    size_t text = 0;
    for (uint32_t i = lines != ARGAND_JSON_NONE ? argand_json_first(params, lines) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE;
         i = argand_json_after(params, lines, i)) {
        const ArgandJsonToken *token = argand_json_token(params, i);
        text += token->end - token->start + 1; /* Decoding never lengthens a string. */
    }
    GlassPanel *g = calloc(1, sizeof *g + count * (sizeof(ArgandByteView) + sizeof(ArgandRgba)) + text);
    if (!g) return ARGAND_RESULT_ALLOCATION_FAILED;
    g->lines = (ArgandByteView *)(g + 1);
    g->ink = (ArgandRgba *)(g->lines + count);
    g->text = (char *)(g->ink + count);
    double v;
    if (param_number(params, at, "color", &v)) g->glass.color = RGB((uint32_t)v);
    if (param_number(params, at, "alpha", &v)) g->glass.alpha = v;
    if (param_number(params, at, "indent", &v)) g->glass.indent = (int32_t)v;
    size_t k = 0;
    char *out = g->text;
    for (uint32_t i = lines != ARGAND_JSON_NONE ? argand_json_first(params, lines) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE;
         i = argand_json_after(params, lines, i), k++) {
        size_t length = 0;
        if (argand_json_string(params, i, out, g->text + text - out, &length) != ARGAND_RESULT_OK) length = 0;
        g->lines[k] = (ArgandByteView){out, length};
        out += length + 1;
    }
    k = 0;
    for (uint32_t i = ink != ARGAND_JSON_NONE ? argand_json_first(params, ink) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE && k < count;
         i = argand_json_after(params, ink, i), k++)
        g->ink[k] = RGB((uint32_t)argand_json_token(params, i)->number);
    g->glass.lines = g->lines;
    g->glass.ink = g->ink;
    g->glass.line_count = count;
    *instance = g;
    return ARGAND_RESULT_OK;
}

static void release(void *user, void *instance) { (void)user; free(instance); }

/* The catalogue's dock tab glass, as caller-drawn content. */
static const ArgandByteView dock_lines[] = {{"", 0}, {"F6: full reader", 15}};
static const ArgandRgba dock_ink[] = {RGB(0xbad9cdu), RGB(0x8ba5b0u)};
static const ArgandWindowGlass dock_glass = {.color = RGB(0x1b2830u), .alpha = .95, .lines = dock_lines, .ink = dock_ink,
                                             .line_count = 2, .indent = 1};

static ArgandResult paint_glass_content(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    return argand_paint_shade(paint, (ArgandCellRect){{0, 0}, assigned}, argand_window_glass_shade, (void *)context);
}

static const ArgandPanelContentProvider *glass_content(void *user, const char *element)
{
    (void)user; (void)element;
    static ArgandPanelContentProvider provider;
    provider = (ArgandPanelContentProvider){.context = (void *)&dock_glass, .preferred = {18, 2}, .paint = paint_glass_content};
    return &provider;
}
/* ---- window-scene ---- */

typedef struct Tween { double from, to, duration_us, at_us; } Tween;

typedef struct SceneWindow {
    ContentWindow content;
    bool atelier;
    AtelierWindow studio;
    AtelierChrome chrome;
    Tween fade, body;
    double polygon[32][2];
    const char *effect;             /* The SDK's name string. */
    Tween visibility, maximize;
    double order, depth;
    bool plain, scene;              /* Without generated content; in the scene's camera. */
    PanelWindow panel;
    char *title, *text, *label;
    Palette palette;
    double waveform[128];
} SceneWindow;

typedef struct WindowScene {
    ContentCamera camera;
    bool exact, application;
    Application app;
    Palette app_palette;
    ArgandWindowBackground *background;
    double app_at_us, app_motion_ms, nova_regularity;
    uint32_t star_glyphs[64];
    char *draft;
    ApplicationTab *tabs;
    int32_t prompt_top;
    SceneWindow *windows;
    size_t count;
    char **dock;
    size_t docked;
    int dock_page;
    ArgandTree *toolbar;
    double *depth;
    size_t depth_count;
} WindowScene;

/* The tweens: smoothstep of the elapsed fraction, whole at once
 * when the duration is zero. */
static double tween_at(const Tween *t, ArgandTimeUs now)
{
    const double elapsed = (double)now >= t->at_us ? (double)now - t->at_us : 0;
    const double p = t->duration_us ? look_clamp(elapsed / t->duration_us, 0, 1) : 1;
    return t->from + (t->to - t->from) * (p * p * (3 - 2 * p));
}

static double json_number(const ArgandJson *j, uint32_t at, const char *name, double fallback)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static bool json_flag(const ArgandJson *j, uint32_t at, const char *name)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_TRUE;
}

static size_t json_numbers(const ArgandJson *j, uint32_t at, const char *name, double *out, size_t capacity)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    size_t n = 0;
    if (f == ARGAND_JSON_NONE || argand_json_token(j, f)->type != ARGAND_JSON_ARRAY) return 0;
    for (uint32_t i = argand_json_first(j, f); i != ARGAND_JSON_NONE && n < capacity; i = argand_json_after(j, f, i))
        out[n++] = argand_json_token(j, i)->number;
    return n;
}

static char *json_text(const ArgandJson *j, uint32_t token)
{
    /* Decoded text is never longer than its JSON span. */
    const size_t n = token != ARGAND_JSON_NONE ? argand_json_span(j, token).count : 0;
    char *s = malloc(n + 1);
    if (!s) return NULL;
    s[0] = 0;
    if (token != ARGAND_JSON_NONE) argand_json_string(j, token, s, n + 1, NULL);
    return s;
}

static char *json_dup(const ArgandJson *j, uint32_t at, const char *name)
{
    return json_text(j, at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name));
}

static Tween json_tween(const ArgandJson *j, uint32_t at, const char *name, double fallback)
{
    double v[4] = {fallback, fallback, 0, 0};
    json_numbers(j, at, name, v, 4);
    return (Tween){v[0], v[1], v[2], v[3]};
}

static void scene_free(WindowScene *s)
{
    for (size_t i = 0; i < s->count; i++) { free(s->windows[i].title); free(s->windows[i].text); free(s->windows[i].label); }
    for (size_t i = 0; i < s->docked; i++) free(s->dock[i]);
    for (size_t i = 0; i < s->app.tab_count; i++) free((char *)s->tabs[i].title);
    free(s->tabs);
    free(s->draft);
    free(s->windows);
    free(s->dock);
    free(s->depth);
    if (s->toolbar) argand_tree_destroy(s->toolbar);
    argand_window_background_destroy(s->background);
    free(s);
}

static void release_scene(void *user, void *instance) { (void)user; scene_free(instance); }

/* A palette document as the SDK's palette options, into storage that holds
 * the arrays it points at. */
typedef struct PaletteReading { ArgandWindowPaletteOptions options; ArgandRgba colors[32]; double weights[32]; } PaletteReading;

static void read_palette(const ArgandJson *j, uint32_t p, PaletteReading *out)
{
    memset(out, 0, sizeof *out);
    ArgandWindowPaletteOptions *o = &out->options;
    if (p == ARGAND_JSON_NONE) return;
    double v[32];
    const size_t n = json_numbers(j, p, "colors", v, 32);
    for (size_t k = 0; k < n; k++) out->colors[k] = RGB((uint32_t)v[k]);
    if (n) { o->colors = out->colors; o->color_count = n; }
    if (argand_json_field(j, p, "stopWidths") != ARGAND_JSON_NONE) {
        o->weight_count = json_numbers(j, p, "stopWidths", out->weights, 32);
        o->weights = out->weights;
    }
#define READ(name, bit, member, stock) \
    if (argand_json_field(j, p, name) != ARGAND_JSON_NONE) { o->member = json_number(j, p, name, stock); o->set |= bit; }
    READ("lightness", ARGAND_WINDOW_PALETTE_SET_LIGHTNESS, lightness, .62)
    READ("chroma", ARGAND_WINDOW_PALETTE_SET_CHROMA, chroma, .14)
    READ("brightness", ARGAND_WINDOW_PALETTE_SET_BRIGHTNESS, brightness, .28)
    READ("feather", ARGAND_WINDOW_PALETTE_SET_FEATHER, feather, 1)
    READ("textLightness", ARGAND_WINDOW_PALETTE_SET_TEXT_LIGHTNESS, text_lightness, .83)
    READ("textChroma", ARGAND_WINDOW_PALETTE_SET_TEXT_CHROMA, text_chroma, .10)
#undef READ
    o->hue_offset = json_number(j, p, "hueOffset", 0);
    if (argand_json_field(j, p, "background") != ARGAND_JSON_NONE) {
        o->background = RGB((uint32_t)json_number(j, p, "background", 0x101319));
        o->set |= ARGAND_WINDOW_PALETTE_SET_BACKGROUND;
    }
    if (argand_json_field(j, p, "ink") != ARGAND_JSON_NONE) {
        o->ink = RGB((uint32_t)json_number(j, p, "ink", 0xdfd8cc));
        o->set |= ARGAND_WINDOW_PALETTE_SET_INK;
    }
    if (argand_json_field(j, p, "lockLightness") != ARGAND_JSON_NONE) {
        o->lock_lightness = json_flag(j, p, "lockLightness");
        o->set |= ARGAND_WINDOW_PALETTE_SET_LOCK_LIGHTNESS;
    }
}

static uint32_t packed_rgb(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

static void read_polygon(const ArgandJson *j, uint32_t at, SceneWindow *w, size_t *points)
{
    const uint32_t polygon = argand_json_field(j, at, "polygon");
    *points = 0;
    for (uint32_t i = polygon != ARGAND_JSON_NONE ? argand_json_first(j, polygon) : ARGAND_JSON_NONE; i != ARGAND_JSON_NONE && *points < 32;
         i = argand_json_after(j, polygon, i), ++*points) {
        const uint32_t u = argand_json_first(j, i);
        w->polygon[*points][0] = argand_json_token(j, u)->number;
        w->polygon[*points][1] = argand_json_token(j, argand_json_after(j, i, u))->number;
    }
}

/* A window without generated content: the parts it shares with the others are in w->content. */
static void read_panel(const ArgandJson *j, uint32_t at, uint32_t panel, SceneWindow *w)
{
    static const char *const borders[] = {"none", "square", "rounded", "double", "heavy"};
    static const ArgandBorderStyle styles[] = {ARGAND_BORDER_SQUARE, ARGAND_BORDER_SQUARE, ARGAND_BORDER_ROUNDED, ARGAND_BORDER_DOUBLE, ARGAND_BORDER_HEAVY};
    char border[16];
    param_text(j, panel, "border", border, sizeof border);
    size_t style = 2;
    for (size_t k = 0; k < sizeof borders / sizeof *borders; k++) if (!strcmp(border, borders[k])) style = k;
    w->plain = true;
    size_t points;
    read_polygon(j, at, w, &points);
    w->panel = (PanelWindow){
        .window = w->content.window, .polygon = (const double (*)[2])w->polygon, .polygon_count = points,
        .position = w->content.position, .yaw = w->content.yaw, .pitch = w->content.pitch, .roll = w->content.roll,
        .glass = w->content.opacity * json_number(j, panel, "glass", 1), .mesh_columns = (int)json_number(j, panel, "meshColumns", 12),
        .mesh_rows = (int)json_number(j, panel, "meshRows", 8),
        .panel = {.title = w->title, .text = w->text, .ink = (uint32_t)json_number(j, panel, "ink", 0x7cc3b8), .framed = style > 0,
                  .border = styles[style], .padding = (int)json_number(j, panel, "padding", 1),
                  .tool_columns = (int)json_number(j, panel, "toolColumns", 3), .min_columns = (int)json_number(j, panel, "minColumns", 30),
                  .max_columns = (int)json_number(j, panel, "maxColumns", 78), .opacity = w->content.opacity,
                  .whole = json_number(j, panel, "whole", 1), .gone = json_number(j, panel, "gone", .22)}};
}

static ArgandResult read_atelier(const ArgandJson *j, uint32_t at, SceneWindow *w)
{
    PaletteReading config;
    read_palette(j, argand_json_field(j, at, "palette"), &config);
    const ArgandResult made = argand_window_palette_prepare(&config.options, &w->palette);
    if (made) return made;
    w->fade = json_tween(j, at, "fade", 1);
    w->body = json_tween(j, at, "body", 1);
    w->maximize = json_tween(j, at, "maximize", 0);
    w->order = json_number(j, at, "order", 0);
    w->title = json_dup(j, at, "title");
    if (!w->title) return ARGAND_RESULT_ALLOCATION_FAILED;
    const uint32_t chrome = argand_json_field(j, at, "chrome");
    double order[4] = {0, 1, 2, 3}, glyphs[4] = {0x2013, 0x25a1, 0x25cc, 0xd7}, colors[4] = {0xe9bf65, 0x7fd3ab, 0xbb9ae5, 0xef8b99};
    json_numbers(j, chrome, "order", order, 4);
    json_numbers(j, chrome, "glyphs", glyphs, 4);
    json_numbers(j, chrome, "colors", colors, 4);
    w->chrome = (AtelierChrome){.profile = (int)json_number(j, chrome, "profile", 0), .left = json_flag(j, chrome, "left"),
                                .tool_width = (uint32_t)json_number(j, chrome, "toolWidth", 6),
                                .tool_height = (uint32_t)json_number(j, chrome, "toolHeight", 2)};
    for (int k = 0; k < 4; k++) { w->chrome.order[k] = (int)order[k]; w->chrome.glyphs[k] = (uint32_t)glyphs[k]; }
    size_t points;
    read_polygon(j, at, w, &points);
    double position[3] = {0, 0, 0};
    json_numbers(j, at, "position", position, 3);
    w->studio = (AtelierWindow){
        .id = (int)json_number(j, at, "id", 1), .effect = w->effect, .shape = (int)json_number(j, at, "shape", 0),
        .title = w->title, .selected = json_flag(j, at, "selected"), .position = {position[0], position[1], position[2]},
        .width = json_number(j, at, "width", 28), .height = json_number(j, at, "height", 22), .yaw = json_number(j, at, "yaw", 0),
        .pitch = json_number(j, at, "pitch", 0), .roll = json_number(j, at, "roll", 0), .alpha = json_number(j, at, "alpha", .8),
        .overshoot = json_number(j, at, "overshoot", .18), .bend = json_number(j, at, "bend", 9),
        .scatter = json_number(j, at, "scatter", 32), .seed = (uint32_t)json_number(j, at, "seed", 2030), .chrome = &w->chrome,
        .palette = &w->palette, .background = packed_rgb(w->palette.background), .ink = packed_rgb(w->palette.ink),
        .polygon = (const double (*)[2])w->polygon, .polygon_count = points,
        .windows = (int)json_number(j, at, "windows", 1), .index = (int)json_number(j, at, "index", 0)};
    for (int k = 0; k < 4; k++) w->studio.tool_colors[k] = (uint32_t)colors[k];
    w->content.position = w->studio.position;
    return ARGAND_RESULT_OK;
}

static ArgandResult read_window(const ArgandJson *j, uint32_t at, SceneWindow *w)
{
    char name[64];
    w->visibility = json_tween(j, at, "visibility", 1);
    w->effect = transition_name(param_text(j, at, "effect", name, sizeof name));
    if (!w->effect) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((w->atelier = json_flag(j, at, "atelier"))) return read_atelier(j, at, w);
    PaletteReading config;
    read_palette(j, argand_json_field(j, at, "palette"), &config);
    const ArgandResult made = argand_window_palette_prepare(&config.options, &w->palette);
    if (made) return made;
    json_numbers(j, at, "waveform", w->waveform, 128);
    double position[3] = {0, 0, 0};
    json_numbers(j, at, "position", position, 3);
    w->maximize = json_tween(j, at, "maximize", 0);
    w->order = json_number(j, at, "order", 0);
    w->title = json_dup(j, at, "title");
    w->text = json_dup(j, at, "text");
    w->label = json_dup(j, at, "label");
    if (!w->title || !w->text || !w->label) return ARGAND_RESULT_ALLOCATION_FAILED;
    w->content = (ContentWindow){
        .window = {.effect = w->effect, .width = json_number(j, at, "width", 28), .height = json_number(j, at, "height", 22),
                   .overshoot = json_number(j, at, "overshoot", .18), .bend = json_number(j, at, "bend", 9),
                   .scatter = json_number(j, at, "scatter", 32), .anchor_x = json_number(j, at, "anchorX", .5),
                   .anchor_y = json_number(j, at, "anchorY", 1.15), .folds = (int)json_number(j, at, "folds", 6),
                   .shape = (int)json_number(j, at, "shape", 0), .seed = (uint32_t)json_number(j, at, "seed", 2030)},
        .position = {position[0], position[1], position[2]},
        .yaw = json_number(j, at, "yaw", 0), .pitch = json_number(j, at, "pitch", 0), .roll = json_number(j, at, "roll", 0),
        .opacity = json_number(j, at, "opacity", .8),
        .title = w->title, .text = w->text, .label = w->label, .palette = &w->palette,
        .background = packed_rgb(w->palette.background), .ink = packed_rgb(w->palette.ink),
        .accent = palette_ink(&w->palette, json_number(j, at, "accentHue", 180)), .waveform = w->waveform};
    w->scene = json_flag(j, at, "scene");
    const uint32_t panel = argand_json_field(j, at, "panel");
    if (panel != ARGAND_JSON_NONE) read_panel(j, at, panel, w);
    return ARGAND_RESULT_OK;
}

static ArgandResult make_scene(void *user, const ArgandSceneArgs *element, const ArgandJson *params, uint32_t at, void **instance)
{
    (void)user; (void)element;
    if (!params) return ARGAND_RESULT_INVALID_ARGUMENT;
    WindowScene *s = calloc(1, sizeof *s);
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    const uint32_t camera = argand_json_field(params, at, "camera");
    double position[3] = {0, 10, 48};
    json_numbers(params, camera, "position", position, 3);
    s->camera = (ContentCamera){{position[0], position[1], position[2]}, json_number(params, camera, "yaw", 0),
                                json_number(params, camera, "pitch", -8), json_number(params, camera, "roll", 0),
                                json_number(params, camera, "fov", 65), json_number(params, camera, "near", .15),
                                json_number(params, camera, "far", 500), .orthographic = json_flag(params, camera, "orthographic"),
                                .span = json_number(params, camera, "span", 65), .rows = (int32_t)json_number(params, camera, "rows", 0)};
    s->prompt_top = (int32_t)json_number(params, at, "promptTop", 0);
    s->dock_page = (int)json_number(params, at, "dockPage", 0);
    ArgandResult r = ARGAND_RESULT_OK;
    const uint32_t windows = argand_json_field(params, at, "windows");
    const size_t count = windows != ARGAND_JSON_NONE ? argand_json_token(params, windows)->count : 0;
    if (count && !(s->windows = calloc(count, sizeof *s->windows))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t i = count ? argand_json_first(params, windows) : ARGAND_JSON_NONE; !r && i != ARGAND_JSON_NONE; i = argand_json_after(params, windows, i))
        r = read_window(params, i, &s->windows[s->count++]);
    /* Far to near along the camera (an Atelier window by -z), then by
     * source order (the example's painter order). */
    for (size_t i = 0; !r && i < s->count; i++)
        s->windows[i].depth = s->windows[i].atelier ? -s->windows[i].content.position.z : content_depth(&s->camera, s->windows[i].content.position);
    for (size_t i = 1; !r && i < s->count; i++)
        for (size_t k = i; k > 0; k--) {
            const SceneWindow *a = &s->windows[k - 1], *b = &s->windows[k];
            if (a->depth > b->depth || (a->depth == b->depth && a->order <= b->order)) break;
            const SceneWindow swap = s->windows[k];
            s->windows[k] = s->windows[k - 1];
            s->windows[k - 1] = swap;
        }
    const uint32_t dock = argand_json_field(params, at, "dock");
    const size_t docked = dock != ARGAND_JSON_NONE ? argand_json_token(params, dock)->count : 0;
    if (!r && docked && !(s->dock = calloc(docked, sizeof *s->dock))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t i = docked ? argand_json_first(params, dock) : ARGAND_JSON_NONE; !r && i != ARGAND_JSON_NONE; i = argand_json_after(params, dock, i))
        if (!(s->dock[s->docked++] = json_text(params, i))) r = ARGAND_RESULT_ALLOCATION_FAILED;
    s->exact = json_flag(params, at, "exact");
    const uint32_t app = argand_json_field(params, at, "application");
    if (!r && app != ARGAND_JSON_NONE) {
        s->application = true;
        PaletteReading config;
        read_palette(params, argand_json_field(params, app, "palette"), &config);
        r = argand_window_palette_prepare(&config.options, &s->app_palette);
        char style[32], sampling[16];
        param_text(params, app, "style", style, sizeof style);
        size_t found;
        static const char *const samplings[4] = {"half", "vertical", "braille", "cell"};
        ArgandWindowBackgroundOptions b = {.stars = ARGAND_WINDOW_BACKGROUND_NO_STARS, .palette = &s->app_palette};
        param_text(params, app, "sampling", sampling, sizeof sampling);
        for (int m = 0; m < 4; m++) if (!strcmp(sampling, samplings[m])) b.sampling = (ArgandGlyphStyle)m;
#define READ(name, bit, member, stock) \
        if (argand_json_field(params, app, name) != ARGAND_JSON_NONE) { b.member = json_number(params, app, name, stock); b.set |= bit; }
        READ("gradientScreens", ARGAND_WINDOW_BACKGROUND_SET_SCREENS, gradient_screens, .75)
        READ("gradientAngle", ARGAND_WINDOW_BACKGROUND_SET_ANGLE, gradient_angle, -18)
        READ("gradientSpeed", ARGAND_WINDOW_BACKGROUND_SET_SPEED, gradient_speed, .06)
        READ("pivotX", ARGAND_WINDOW_BACKGROUND_SET_PIVOT_X, pivot_x, .5)
        READ("pivotY", ARGAND_WINDOW_BACKGROUND_SET_PIVOT_Y, pivot_y, .5)
        READ("axisPitch", ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH, axis_pitch, 20)
        READ("rotationSpeed", ARGAND_WINDOW_BACKGROUND_SET_ROTATION, rotation_speed, 4)
        READ("secondAxisSpeed", ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS, second_axis_speed, 2)
#undef READ
        b.gradient_phase = json_number(params, app, "gradientPhase", 0);
        if (!r) r = argand_window_background_create(NULL, argand_window_background_find(style, &found) ? "double-axis" : style, &b, &s->background);
        s->app = (Application){.background = s->background, .star_density = json_number(params, app, "starDensity", .035),
                               .fps = json_number(params, app, "fps", 60), .hue_offset = config.options.hue_offset,
                               .star_glyphs = s->star_glyphs};
        double glyphs[64];
        const size_t n = json_numbers(params, app, "starGlyphs", glyphs, 64);
        for (size_t g = 0; g < n; g++) s->star_glyphs[g] = (uint32_t)glyphs[g];
        s->app.star_glyph_count = n;
        s->app_at_us = json_number(params, app, "atUs", 0);
        s->app_motion_ms = json_number(params, app, "motionMs", 0);
        s->nova_regularity = json_number(params, app, "novaRegularity", 0);
        if (!(s->draft = json_dup(params, app, "draft"))) r = ARGAND_RESULT_ALLOCATION_FAILED;
        s->app.draft = s->draft;
        const uint32_t tabs = argand_json_field(params, app, "tabs");
        const size_t count = tabs != ARGAND_JSON_NONE ? argand_json_token(params, tabs)->count : 0;
        if (!r && count && !(s->tabs = calloc(count, sizeof *s->tabs))) r = ARGAND_RESULT_ALLOCATION_FAILED;
        s->app.tabs = s->tabs;
        for (uint32_t t = count ? argand_json_first(params, tabs) : ARGAND_JSON_NONE; !r && t != ARGAND_JSON_NONE; t = argand_json_after(params, tabs, t)) {
            ApplicationTab *tab = &s->tabs[s->app.tab_count];
            if (!(tab->title = json_dup(params, t, "title"))) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
            tab->mode = (int)json_number(params, t, "mode", 0);
            tab->selected = json_flag(params, t, "selected");
            s->app.tab_count++;
        }
    }
    const uint32_t bar = argand_json_field(params, at, "toolbar");
    if (!r && bar != ARGAND_JSON_NONE) {
        Profile p = {"toolbar", {0, 1, 2, 3}, {0, 0, 0, 0}, json_flag(params, bar, "left")};
        double order[4] = {0, 1, 2, 3}, glyphs[4] = {0, 0, 0, 0};
        json_numbers(params, bar, "order", order, 4);
        json_numbers(params, bar, "glyphs", glyphs, 4);
        for (int k = 0; k < 4; k++) { p.order[k] = (int)order[k]; p.glyphs[k] = (uint32_t)glyphs[k]; }
        r = toolbar_tree(&p, json_flag(params, bar, "custom"), (uint32_t)json_number(params, bar, "width", 10),
                         (uint32_t)json_number(params, bar, "height", 3), (uint32_t)json_number(params, bar, "columns", 80), &s->toolbar);
    }
    if (r) { scene_free(s); return r; }
    *instance = s;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_scene(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    WindowScene *s = user;
    const ArgandTimeUs now = argand_paint_time(paint);
    const size_t cells = (size_t)size.columns * size.rows;
    if (s->count && s->depth_count < cells) {
        double *grown = realloc(s->depth, cells * sizeof *grown);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        s->depth = grown;
        s->depth_count = cells;
    }
    for (size_t i = 0; s->count && i < cells; i++) s->depth[i] = DBL_MAX;
    /* The application clock: its motion time, then whole milliseconds since it started. */
    ArgandTimeUs clock = now;
    if (s->application) {
        const double ms = s->app_motion_ms + (double)(now / 1000 - (ArgandTimeUs)s->app_at_us / 1000) / 1000.0 * 1000;
        clock = (ArgandTimeUs)(ms * 1000 + .5);
        s->app.now = clock;
    }
    const UiTarget target = {.paint = paint, .now = now};
    ContentView view = {.screen = size, .camera = s->camera, .clock_ms = (double)clock / 1000.0, .depth = s->depth};
    const AtelierView studio = {.screen = size, .camera = s->camera, .exact = s->exact, .now = clock};
    ArgandResult r = s->application ? application_backdrop(&target, &s->app, size) : ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < s->count; i++) {
        SceneWindow *w = &s->windows[i];
        if (w->atelier) {
            w->studio.visibility = tween_at(&w->visibility, clock);
            w->studio.maximize = tween_at(&w->maximize, clock);
            w->studio.fade = tween_at(&w->fade, clock);
            w->studio.body = tween_at(&w->body, clock);
            r = atelier_draw_window(&target, &studio, &w->studio);
            continue;
        }
        view.camera.scene = w->scene || w->plain;
        if (w->plain) {
            w->panel.visibility = tween_at(&w->visibility, now);
            w->panel.maximized = tween_at(&w->maximize, now);
            r = panel_draw_window(&target, &view, s->prompt_top > 0 && s->prompt_top < (int32_t)size.rows ? s->prompt_top : (int)size.rows, &w->panel);
            continue;
        }
        w->content.visibility = tween_at(&w->visibility, clock);
        w->content.maximized = tween_at(&w->maximize, clock);
        r = content_draw_window(&target, &view, &w->content);
    }
    if (!r && s->docked) r = ui_dock_on(&target, (const char *const *)s->dock, s->docked, s->prompt_top, (int)size.columns, s->dock_page);
    if (!r && s->toolbar) r = toolbar_draw(&target, s->toolbar);
    /* The Atelier's periodic novas are not drawn: a frame showing one fails. */
    if (!r && s->application && s->nova_regularity > 0) {
        const double ms = (double)clock / 1000.0, period = 60000 / s->nova_regularity, n = look_floor(ms / period);
        for (double i = n > 1 ? n - 1 : 1; i <= n; i++) if (ms - i * period < 4200) r = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    }
    if (!r && s->application) r = application_chrome(&target, &s->app, size);
    return r;
}


ArgandResult register_window_stream(ArgandScene *scene)
{
    look_math_init();
    const ArgandSceneCallback transition = {
        .name = "window-transition", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))fill_mesh,
        .signature = "panel-mesh", .make = make_transition, .release = release_transition,
        .help = "A stock window transition placed in one of the window catalogue's scenes: params {transition, source, enter, scene, window}."};
    const ArgandSceneCallback glass_shade = {
        .name = "window-glass", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))argand_window_glass_shade,
        .signature = "cell-shade", .make = make_glass, .release = release,
        .help = "Translucent interface glass with a line of text per row: params {color, alpha, lines, ink, indent}."};
    const ArgandSceneCallback glass_panel = {
        .name = "window-glass-content", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))glass_content,
        .signature = "panel-content",
        .help = "Caller-drawn content: the window catalogue's dock tab glass with its reader caption."};
    const ArgandSceneCallback window_scene = {
        .name = "window-scene", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = {.before = paint_scene, .repaint_us = 10000},
        .make = make_scene, .release = release_scene,
        .help = "Generated windows over what is beneath, the dock and the theatre toolbar: params {camera, promptTop, windows, dock, dockPage, toolbar}."};
    ArgandResult r = argand_scene_register_callback(scene, &transition);
    if (!r) r = argand_scene_register_callback(scene, &glass_panel);
    if (!r) r = argand_scene_register_callback(scene, &window_scene);
    return r ? r : argand_scene_register_callback(scene, &glass_shade);
}
