/* Argand Front: the first thing a visitor sees.
 *
 * A wordmark drawn stroke by stroke, a line about what the SDK is, and some of
 * the Gallery's exhibits, running. It is the top of the project's web page
 * (site/), where the page hosts this program compiled to WebAssembly, and it
 * is an ordinary terminal program too:
 *
 *   argand-front
 *   argand-front --show departures,radio     these, and no others
 *
 * Everything is cells. In a terminal two exhibits run in this program
 * (wall.c); a web page runs each exhibit as a program of its own, in the place
 * this one keeps for it (page.c, argand_kit_app_screens).
 *
 * Doors (gallery, studio, docs, source) ask the host to open an address;
 * a terminal has nowhere to go, so there they only light up. */
#include "front.h"

#include <argand/prompt_material.h>
#include <argand/sky.h>
#include <argand/text_effect.h>
#include <argand/text_layout.h>
#include <argand/weather.h>
#include <argand/window_transition.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char FRONT_WORD[] = "ARGAND";

typedef struct Door { const char *label, *url; uint32_t key; } Door;
static const Door doors[DOOR_COUNT] = {
    {"gallery", "gallery/", 'g'},
    {"stage", "stage/", 's'},
    {"docs", "docs/", 'd'},
    {"source", "https://github.com/arf-io/argand", 'o'},
};

/* A line that keeps changing: what is in the SDK, each statement arriving
 * by one of the SDK's stock text transitions and leaving by the same one.
 * These six keep to their own row, so the lines above stay readable. */
typedef struct Notice { const char *transition, *text; size_t (*first)(void), (*second)(void); } Notice;
static const Notice notices[] = {
    {"departure-board", "A line of text can arrive in %zu ways.", argand_text_transition_count, NULL},
    {"curtain-type", "A window can open and close in %zu ways.", argand_window_transition_count, NULL},
    {"cipher-resolve", "There are %zu kinds of weather and %zu skies.", argand_weather_count, argand_sky_count},
    {"iris-type", "There are %zu prompts to type into.", argand_prompt_material_count, NULL},
    {"weft-left", "You pick an effect by its name.", NULL, NULL},
    {"static-resolve", "You can add an effect of your own.", NULL, NULL},
};
enum { NOTICE_COUNT = sizeof notices / sizeof notices[0] };

/* A statement with its numbers, which are the SDK's own counts. The text stays where it is: a layout borrows it. */
static const char *notice_text(int index)
{
    static char said[NOTICE_COUNT][64];
    const Notice *n = &notices[index];
    if (!n->first) return n->text;
    if (!said[index][0]) snprintf(said[index], sizeof said[index], n->text, n->first(), n->second ? n->second() : 0);
    return said[index];
}

/* ---- the wordmark ---------------------------------------------------- */

static void line(Path *p, double x0, double y0, double x1, double y1)
{
    if (p->n < 40) p->s[p->n++] = (Segment){x0, y0, x1, y1};
}

/* An elliptical arc; angles in degrees, counter-clockwise from the right. */
static void arc(Path *p, double cx, double cy, double rx, double ry, double from, double to, int steps)
{
    double px = cx + rx * cos(from * PI / 180.0), py = cy - ry * sin(from * PI / 180.0);
    for (int i = 1; i <= steps; ++i) {
        const double a = (from + (to - from) * i / steps) * PI / 180.0;
        const double x = cx + rx * cos(a), y = cy - ry * sin(a);
        line(p, px, py, x, y);
        px = x; py = y;
    }
}

Path front_letter(char c)
{
    Path p = {0};
    switch (c) {
    case 'A': line(&p, 0, 1, 0.5, 0); line(&p, 0.5, 0, 1, 1); line(&p, 0.19, 0.62, 0.81, 0.62); break;
    case 'G': arc(&p, 0.5, 0.5, 0.5, 0.5, 42, 360, 32); line(&p, 1, 0.5, 0.56, 0.5); break;
    case 'D': line(&p, 0, 1, 0, 0); line(&p, 0, 0, 0.5, 0); arc(&p, 0.5, 0.5, 0.5, 0.5, 90, -90, 24); line(&p, 0.5, 1, 0, 1); break;
    case 'N': line(&p, 0, 1, 0, 0); line(&p, 0, 0, 1, 1); line(&p, 1, 1, 1, 0); break;
    case 'O': arc(&p, 0.5, 0.5, 0.5, 0.5, 90, 450, 36); break;
    case 'C': arc(&p, 0.5, 0.5, 0.5, 0.5, 42, 318, 28); break;
    case 'M': line(&p, 0, 1, 0, 0); line(&p, 0, 0, 0.5, 0.62); line(&p, 0.5, 0.62, 1, 0); line(&p, 1, 0, 1, 1); break;
    case 'T': line(&p, 0, 0, 1, 0); line(&p, 0.5, 0, 0.5, 1); break;
    case 'U': line(&p, 0, 0, 0, 0.55); arc(&p, 0.5, 0.55, 0.5, 0.45, 180, 360, 18); line(&p, 1, 0.55, 1, 0); break;
    case 'R': line(&p, 0, 1, 0, 0); line(&p, 0, 0, 0.56, 0); arc(&p, 0.56, 0.25, 0.44, 0.25, 90, -90, 16);
              line(&p, 0.56, 0.5, 0, 0.5); line(&p, 0.48, 0.5, 1, 1); break;
    case 'E': line(&p, 1, 0, 0, 0); line(&p, 0, 0, 0, 1); line(&p, 0, 1, 1, 1); line(&p, 0, 0.5, 0.78, 0.5); break;
    default: break;
    }
    return p;
}

double front_sweep(double t) { return fmod(t * 0.11, 1.6) - 0.3; }

/* Draw the word as strokes. progress is seconds since the pen went
 * down; each letter starts a beat after the one before it. Returns how many
 * pen tips are still moving and where they are (in points). */
static int wordmark(Front *front, const char *word, int points_w, int points_h, double progress, bool still,
                    double tips[][2], double t)
{
    const ArgandKitStory *s = argand_kit_now();
    const int count = (int)strlen(word);
    /* count letters and the gaps between them fill the width. */
    const double lw = points_w / (count + (count - 1) * LETTER_GAP), gap = lw * LETTER_GAP;
    /* An even number of points, so that an upright or level stroke ends where the parts of an octant do. */
    const int pen = lw >= 44 ? 6 : lw >= 24 ? 4 : 2;
    int moving = 0;
    /* A slow light crossing the finished word. */
    const double sweep = front_sweep(t);
    for (int i = 0; i < count; ++i) {
        Path p = front_letter(word[i]);
        /* Whole parts of a cell for the sides of the letter's box, for the same reason. */
        const double left = 2.0 * floor(i * (lw + gap) / 2.0 + 0.5), w = 2.0 * floor((lw - pen) / 2.0), h = points_h - pen;
        const double ox = left + pen / 2.0, oy = pen / 2.0;
        double total = 0;
        for (int k = 0; k < p.n; ++k)
            total += hypot((p.s[k].x1 - p.s[k].x0) * w, (p.s[k].y1 - p.s[k].y0) * h);
        const double drawn = still ? 1.0 : argand_kit_smooth(argand_kit_clamp((progress - i * LETTER_DELAY) / LETTER_TIME, 0.0, 1.0));
        double budget = total * drawn, tip_x = 0, tip_y = 0;
        for (int k = 0; k < p.n && budget > 0; ++k) {
            double x0 = ox + p.s[k].x0 * w, y0 = oy + p.s[k].y0 * h, x1 = ox + p.s[k].x1 * w, y1 = oy + p.s[k].y1 * h;
            if (x0 == x1) x0 = x1 = ox + 2.0 * floor((x0 - ox) / 2.0 + 0.5);
            if (y0 == y1) y0 = y1 = oy + 2.0 * floor((y0 - oy) / 2.0 + 0.5);
            const double length = hypot(x1 - x0, y1 - y0), part = length <= budget ? 1.0 : budget / length;
            const int pieces = (int)(length * part / 4.0) + 1;
            for (int j = 0; j < pieces; ++j) {
                const double a = part * j / pieces, b = part * (j + 1) / pieces;
                const double ax = x0 + (x1 - x0) * a, ay = y0 + (y1 - y0) * a, bx = x0 + (x1 - x0) * b, by = y0 + (y1 - y0) * b;
                const double across = (ax + bx) * 0.5 / points_w;
                ArgandRgba color = argand_kit_mix(s->c, s->b, argand_kit_clamp(across * 1.15 - 0.05, 0.0, 1.0));
                const double light = 1.0 - argand_kit_clamp(fabs(across - sweep) / 0.14, 0.0, 1.0);
                color = argand_kit_mix(color, s->bright, still ? 0.15 : 0.15 + 0.7 * argand_kit_smooth(light));
                argand_kit_stroke(&front->strokes, ax, ay, bx, by, pen, color);
            }
            tip_x = x0 + (x1 - x0) * part; tip_y = y0 + (y1 - y0) * part;
            budget -= length;
        }
        if (drawn > 0.0 && drawn < 1.0 && moving < 8) { tips[moving][0] = tip_x; tips[moving][1] = tip_y; ++moving; }
    }
    return moving;
}

bool front_word(Front *front, ArgandKitInk *ink, int x, int y, int w, int h, double pen)
{
    if (!argand_kit_strokes_init(&front->strokes, w, h)) return false;
    front->strokes.glow = true;         /* The word in braille, lit over a blurred copy. */
    double tips[8][2];
    const int moving = wordmark(front, FRONT_WORD, w * ARGAND_KIT_POINTS_ACROSS, h * ARGAND_KIT_POINTS_DOWN, pen, ink->still, tips, ink->t);
    for (int i = 0; i < moving; ++i)
        argand_kit_glow(ink, x + tips[i][0] / ARGAND_KIT_POINTS_ACROSS, y + tips[i][1] / ARGAND_KIT_POINTS_DOWN, 5.0, argand_kit_now()->bright, 0.38);
    argand_kit_strokes_draw(&front->strokes, ink, x, y);
    return true;
}

/* ---- the changing line ------------------------------------------------ */

void front_notice_free(Front *front)
{
    argand_text_transition_destroy(front->notice_show);
    argand_text_transition_destroy(front->notice_hide);
    argand_text_layout_destroy(front->notice_layout);
    front->notice_show = front->notice_hide = NULL;
    front->notice_layout = NULL;
    front->notice_index = -1;
}

/* The statement of the moment at row y, centred, and under it the name of
 * the transition that is carrying it. A failure leaves the row empty: the
 * line is decoration, the page is not. */
void front_notice(Front *front, ArgandKitInk *ink, int w, int h, int y)
{
    const ArgandKitStory *s = argand_kit_now();
    if (ink->now < NOTICE_FIRST_US || y + 1 >= h - 2) return;
    const ArgandTimeUs since = ink->now - NOTICE_FIRST_US, local = since % NOTICE_TURN_US;
    const int index = ink->still ? 0 : (int)(since / NOTICE_TURN_US % NOTICE_COUNT);
    const Notice *n = &notices[index];
    const char *words = notice_text(index);
    const ArgandByteView text = {words, strlen(words)};
    const int columns = argand_kit_measure(words, 0), x = (w - columns) / 2;
    if (x < 2) return;
    if (index != front->notice_index || x != front->notice_x || y != front->notice_y || w != front->notice_w) {
        front_notice_free(front);
        const ArgandTextLayoutOptions lo = {
            .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
            .bounds = {.columns = {.min = 0, .max = (uint32_t)columns, .bounded = true}, .rows = {.min = 0, .max = 1, .bounded = true}},
            .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 8};
        ArgandTextTransitionOptions o = {.position = {ink->ox + x, ink->oy + y}, .width = (uint32_t)columns,
                                         .screen = {(uint32_t)w, (uint32_t)h}, .ink = s->bright};
        if (argand_text_layout_create_borrowed(NULL, text, &lo, &front->notice_layout) != ARGAND_RESULT_OK ||
            argand_text_transition_create(NULL, n->transition, 2030u + (uint32_t)index, text, &o, &front->notice_show) != ARGAND_RESULT_OK) {
            front_notice_free(front);
            return;
        }
        o.hide = true;
        if (argand_text_transition_create(NULL, n->transition, 2030u + (uint32_t)index, text, &o, &front->notice_hide) != ARGAND_RESULT_OK) {
            front_notice_free(front);
            return;
        }
        front->notice_index = index; front->notice_x = x; front->notice_y = y; front->notice_w = w;
    }
    const bool leaving = !ink->still && local >= NOTICE_LEAVE_US;
    ArgandTextEffect effect;
    if (argand_text_transition_effect(leaving ? front->notice_hide : front->notice_show, &effect) != ARGAND_RESULT_OK) return;
    const ArgandTextPaintOptions paint = {.base = {.color = {.foreground = s->bright, .background = {0}}},
                                          .elapsed_us = leaving ? local - NOTICE_LEAVE_US : local,
                                          .motion = ink->still ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL};
    (void)argand_paint_text_effect(ink->paint, (ArgandCellPoint){ink->ox + x, ink->oy + y}, front->notice_layout, &paint, &effect);
    if (ink->still) return;
    /* The caption fades with the turn: up as the line arrives, down as it leaves. */
    const double turn = (double)local / 1e6, shown = argand_kit_smooth(argand_kit_clamp(turn / 0.8, 0.0, 1.0)) *
                        (1.0 - argand_kit_smooth(argand_kit_clamp((turn - (double)NOTICE_LEAVE_US / 1e6) / 0.9, 0.0, 1.0)));
    char caption[64];
    snprintf(caption, sizeof caption, "this line: %s", n->transition);
    argand_kit_text(ink, (w - argand_kit_measure(caption, 0)) / 2, y + 1, caption, argand_kit_alpha(s->dim, shown));
}

/* ---- the lines that stay ---------------------------------------------- */

double front_claim(const ArgandKitInk *ink, int w, int y, double pen)
{
    const ArgandKitStory *s = argand_kit_now();
    const double said = ink->still ? 1.0 : argand_kit_clamp((pen - 1.7) / 1.1, 0.0, 1.0);
    const ArgandKitType claim = {.fg = s->bright, .fg_to = argand_kit_mix(s->bright, s->b, 0.55), .gradient = true, .max = w - 6, .align = ARGAND_KIT_CENTER,
                                 .reveal = said, .reveal_on = said < 1.0};
    argand_kit_type(ink, 3, y, w >= 70 ? "Make terminal programs that look and move like this one" : "Make terminal programs like this one", &claim);
    const double after = ink->still ? 1.0 : argand_kit_smooth(argand_kit_clamp((pen - 2.6) / 0.9, 0.0, 1.0));
    const ArgandKitType detail = {.fg = argand_kit_alpha(s->text, after), .max = w - 6, .align = ARGAND_KIT_CENTER};
    if (after > 0.0) argand_kit_type(ink, 3, y + 1, w >= 60 ? "C  \xc2\xb7  Rust  \xc2\xb7  Go  \xc2\xb7  Python  \xc2\xb7  TypeScript" : "C, Rust, Go, Python, TypeScript", &detail);
    return after;
}

void front_top(Front *front, const ArgandKitInk *ink, int w, int spacing)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandKitType mark = {.fg = s->c, .fg_to = s->b, .gradient = true, .spacing = spacing};
    const bool close = !spacing && w < 52, tight = !spacing && w < 49;  /* all four doors, on the narrowest phone */
    const int left = tight ? 1 : 3, door_left = spacing ? 22 : left + 7;
    int x = left + argand_kit_type(ink, left, 1, "ARGAND", &mark);
    if (w >= 84) {
        x += argand_kit_text(ink, x + 2, 1, "/", s->faint) + 4;
        const ArgandKitType sub = {.fg = s->text, .spacing = 1};
        argand_kit_type(ink, x, 1, "SDK", &sub);
    }
    int door_x = w - (close ? 1 : 3);
    for (int i = DOOR_COUNT - 1; i >= 0; --i) {
        const int n = argand_kit_measure(doors[i].label, 0);
        door_x -= n + 2;
        if (door_x < door_left) break;
        const double lit = argand_kit_spring_at(&front->door_glow[i], ink->now);
        if (lit > 0.01) argand_kit_fill(ink, door_x, 1, n + 2, 1, argand_kit_alpha(s->raised, 0.9 * lit));
        argand_kit_text(ink, door_x + 1, 1, doors[i].label, argand_kit_mix(s->text, s->bright, lit));
        if (lit > 0.01) {
            /* An underline that draws itself out from the left. */
            static const char rule[] = "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80";
            char part[sizeof rule];
            const int cells = (int)(n * lit + 0.5) > 10 ? 10 : (int)(n * lit + 0.5);
            memcpy(part, rule, (size_t)cells * 3);
            part[cells * 3] = 0;
            argand_kit_text(ink, door_x + 1, 2, part, argand_kit_mix(s->ink, s->c, lit));
        }
        /* For a finger: with the gap beside it, and with the row under it, more than 44 pixels each way. */
        argand_kit_hits_add(&front->hits, ink, door_x, 0, n + 3, 4, HIT_DOOR, i);
        door_x -= 1;
    }
}

/* ---- painting -------------------------------------------------------- */

static ArgandResult front_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 160,
                                  constraints.rows.bounded ? constraints.rows.max : 48};
    /* A view places its own parts (view_layout), and each has to have been measured first, at the size it likes. */
    ArgandNodeId part = {0};
    constraints.columns.min = constraints.rows.min = 0;
    while (argand_measure_child_after(context, part, &part) == ARGAND_RESULT_OK && part.tree) {
        ArgandCellSize size;
        const ArgandResult result = argand_measure_child(context, part, constraints, &size);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult front_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    return view_layout((Front *)state, context, assigned);
}

static ArgandResult front_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Front *front = (Front *)state;
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    argand_kit_hits_clear(&front->hits);
    return view_paint(front, &ink);
}

/* ---- input ----------------------------------------------------------- */

/* Whether the pointer has come to something else. */
static bool hover(Front *front, const ArgandKitHit *hit, ArgandTimeUs now)
{
    const int id = hit ? hit->id : 0, data = hit ? hit->data : -1;
    if (id == front->hover_id && data == front->hover_data) return false;
    front->hover_id = id; front->hover_data = data;
    for (int i = 0; i < DOOR_COUNT; ++i) argand_kit_spring_to(&front->door_glow[i], id == HIT_DOOR && data == i ? 1.0 : 0.0, now);
    view_hover(front, id, data, now);
    return true;
}

static ArgandResult front_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Front *front = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    const ArgandTimeUs now = front->now;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    switch (event->kind) {
    case ARGAND_EVENT_KEY: {
        if (event->data.key.state == ARGAND_KEY_RELEASE) break;
        const uint32_t key = event->data.key.key;
        bool used = true;
        if (key == 'q' || (key == 'c' && (event->data.key.modifiers & ARGAND_MOD_CONTROL))) argand_kit_app_quit();
        else if (key >= '1' && key <= '4') argand_kit_story_set((int)key - '1', now);
        else if (!view_key(front, key, now)) {
            used = false;
            for (int i = 0; i < DOOR_COUNT; ++i)
                if (key == doors[i].key) { argand_kit_app_open(doors[i].url); used = true; }
        }
        /* What it has no use for is the page's, or the terminal's: Escape and then Tab leaves the page's canvas. */
        reply->consume = used;
        if (used) reply->invalidate = ARGAND_INVALIDATE_PAINT;
        break;
    }
    case ARGAND_EVENT_POINTER_DOWN:
    case ARGAND_EVENT_POINTER_MOVE: {
        const ArgandKitHit *hit = positioned ? argand_kit_hits_at(&front->hits, at.x, at.y) : NULL;
        /* The light under the pointer and the sky that turns with it are in every picture as it is. */
        if (hover(front, hit, now) || event->kind == ARGAND_EVENT_POINTER_DOWN) reply->invalidate = ARGAND_INVALIDATE_PAINT;
        if (event->kind == ARGAND_EVENT_POINTER_DOWN && hit) {
            if (hit->id == HIT_DOOR) argand_kit_app_open(doors[hit->data].url);
            else view_press(front, hit, now);
        } else if (event->kind == ARGAND_EVENT_POINTER_DOWN) (void)view_key(front, ARGAND_KEY_ESCAPE, now);
        if (positioned) {
            if (!front->pointer_in) {
                argand_kit_spring_set(&front->light_x, at.x + 0.5, 0.09, now);
                argand_kit_spring_set(&front->light_y, at.y + 0.5, 0.09, now);
            }
            front->pointer_in = true;
            argand_kit_spring_to(&front->light_x, at.x + 0.5, now);
            argand_kit_spring_to(&front->light_y, at.y + 0.5, now);
            const double w = front->size.columns ? (double)front->size.columns : 1.0, h = front->size.rows ? (double)front->size.rows : 1.0;
            if (front->sky) argand_kit_sky_turn(front->sky, (at.x / w - 0.5) * 9.0, (at.y / h - 0.5) * -4.0, now);
        }
        reply->consume = true;
        break;
    }
    default: break;
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps front_ops = {.measure = front_measure, .layout = front_layout, .paint = front_paint, .event = front_event};

static void frame(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    Front *front = user;
    front->now = now;
    front->size = size;
    argand_kit_story_tick(now);
    if (front->sky) argand_kit_sky_update(front->sky, now);
    view_frame(front, now, size);
    if (!argand_tree_focus(front->tree).tree) (void)argand_tree_set_focus(front->tree, front->node);
}

static const char usage[] =
    "argand-front [options]\n"
    "\n"
    "The opening picture: the wordmark, and pieces of the Gallery running under it. Ctrl+Q leaves.\n"
    "\n"
    "  --show NAME,NAME        hang these pieces instead of ones drawn by lot\n";

int main(int argc, char **argv)
{
    static const char *const own[] = {"--show=", NULL};
    const int left = argand_kit_app_options("argand-front", usage, own, argc, argv);
    if (left >= 0) return left;
    static Front front;
    if (argand_tree_create(NULL, &front.tree) != ARGAND_RESULT_OK) return 1;
    ArgandNodeId shell;
    if (argand_kit_shell_mount(front.tree, &shell) != ARGAND_RESULT_OK) return 1;
    if (!view_open(&front, &argc, argv)) return 1;
    if (!view_ground(&front)) {
        front.sky = argand_kit_sky_mount(front.tree, shell, NULL);
        if (!front.sky) return 1;
        /* A full volume of stars streaming past at a slant, 30 degrees to the
         * side of the camera's axis and 26 above it, each leaving a short streak. */
        argand_kit_sky_stars(front.sky, 14.0, 3);
        argand_kit_sky_stream(front.sky, 30.0, 26.0, 7.0, 320000);
        /* Behind them a haze of deep colours that turns through the hues once
         * every 80 seconds, and a camera that pans and banks as it goes. */
        argand_kit_sky_haze(front.sky, 0.72, 80.0);
        argand_kit_sky_roam(front.sky, 7.0);
    }
    if (argand_tree_mount(front.tree, shell, &front_ops, &front, (ArgandMountOptions){true, true, true}, &front.node) != ARGAND_RESULT_OK) return 1;
    if (!view_mount(&front)) return 1;
    (void)argand_tree_set_focus(front.tree, front.node);
    argand_kit_story_set(ARGAND_KIT_STORY_DESERT, 0);
    front.hover_data = -1;
    front.notice_index = -1;
    for (int i = 0; i < DOOR_COUNT; ++i) argand_kit_spring_set(&front.door_glow[i], 0.0, 0.08, 0);

    const ArgandKitAppOptions options = {.name = "Argand", .tree = front.tree, .matte = argand_kit_now()->ink,
                                         .frame = frame, .user = &front, .size = {160, 48}};
    const int status = argand_kit_app_run(&options, &argc, argv);
    view_close(&front);
    argand_tree_destroy(front.tree);
    argand_kit_sky_free(front.sky);
    argand_kit_strokes_free(&front.strokes);
    front_notice_free(&front);
    return status;
}
