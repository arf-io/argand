/* The hall: the room the exhibits hang in.
 *
 * Every exhibit is running. The one in front of you is drawn cell for cell;
 * the ones to either side are soft miniatures of their live frames, falling
 * out of focus with distance. Walking pulls focus; stepping in grows the
 * frame until the piece is the whole window and takes your input. */
#include "gallery.h"
#include "side.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HIT_CARD = 1, HIT_LANG };
enum { SIDE_US = 66000 };       /* a piece beside the one in front moves no more often than this */

typedef struct Hall {
    Gallery *gallery;
    ArgandKitHits hits;
    bool pointer_in;
    ArgandKitSpring light_x, light_y;
    ArgandKitSpring focus;      /* which exhibit is in front, as a position along the wall */
    ArgandKitSpring zoom;       /* 0 in the hall, 1 inside the piece */
    ArgandKitSpring sheet;      /* the sheet of source code */
    int target, language, scroll;
    bool inside, sheet_open;
    ArgandTimeUs focus_changed, entered;
    ArgandTimeUs hints_until;   /* inside a piece: how long the ways out stay on the screen */
    unsigned tick;
    size_t side;                /* the piece whose turn on the second thread is next */
} Hall;

static ArgandResult hall_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 132,
                                  constraints.rows.bounded ? constraints.rows.max : 40};
    return ARGAND_RESULT_OK;
}

static ArgandResult hall_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

/* ---- geometry -------------------------------------------------------- */

typedef struct Card { int x, y, w, h; double scale, away; } Card;

static void card_size(int w, int h, int *cw, int *ch)
{
    *ch = h - 15;
    if (*ch > 34) *ch = 34;
    if (*ch < 10) *ch = 10;
    /* Wide enough to read, narrow enough that a neighbour shows whole on each side. */
    *cw = (w - 14) / 2;
    if (*cw < 64) *cw = w - 10 < 64 ? w - 10 : 64;
    if (*cw > *ch * 7 / 2) *cw = *ch * 7 / 2;
    *cw &= ~1;
}

static double lerp(double a, double b, double t) { return a + (b - a) * t; }

/* Where a text that is wider than so many columns goes on in the next row: at its last space before them, or the end. */
enum { WORDS_WIDE = 76 };
static int line_break(const char *text, int columns)
{
    const int length = (int)strlen(text);
    if (length <= columns) return length;
    int cut = columns;
    while (cut > 0 && text[cut] != ' ') --cut;
    return cut ? cut : length;
}

/* Where the exhibit at signed distance d from the focus hangs. */
static Card card_at(double d, int w, int h, double zoom)
{
    int cw, ch;
    card_size(w, h, &cw, &ch);
    const double a = fabs(d);
    double scale, reach;
    const double p1 = cw * 0.5 + 4 + cw * 0.25, p2 = p1 + cw * 0.25 + 3 + cw * 0.17, p3 = p2 + cw * 0.17 + 2 + cw * 0.13;
    if (a <= 1.0) { scale = lerp(1.0, 0.5, a); reach = lerp(0.0, p1, a); }
    else if (a <= 2.0) { scale = lerp(0.5, 0.34, a - 1.0); reach = lerp(p1, p2, a - 1.0); }
    else { scale = lerp(0.34, 0.26, argand_kit_clamp(a - 2.0, 0.0, 1.0)); reach = lerp(p2, p3, a - 2.0); }
    /* Stepping in pushes the neighbours out of the room. */
    reach += zoom * w * 0.6 * (a > 0.02 ? 1.0 : 0.0);
    const double top = 3.0 + (h - 14 - ch) / 2.0;
    Card card;
    card.scale = scale;
    card.away = a;
    card.w = (int)(cw * scale + 0.5);
    card.h = (int)(ch * scale + 0.5);
    card.x = (int)floor(w / 2.0 + (d < 0 ? -reach : reach) - card.w / 2.0 + 0.5);
    card.y = (int)floor(top + (ch - card.h) / 2.0 + a * 0.7 + 0.5);
    if (a < 0.02 && zoom > 0.0) {
        /* The piece in front grows to the window. */
        const double z = argand_kit_smooth(zoom);
        card.x = (int)floor(lerp(card.x, -1, z) + 0.5);
        card.y = (int)floor(lerp(card.y, -1, z) + 0.5);
        card.w = (int)floor(lerp(card.w, w + 2, z) + 0.5);
        card.h = (int)floor(lerp(card.h, h + 2, z) + 0.5);
    }
    return card;
}

/* ---- painting -------------------------------------------------------- */

static void chip(const ArgandKitInk *ink, int *x, int y, const char *text, ArgandRgba fg, ArgandRgba bg)
{
    const int n = argand_kit_measure(text, 0);
    argand_kit_clear(ink, *x, y, n + 2, 1, bg);      /* no letter of the wall behind comes through */
    argand_kit_text(ink, *x + 1, y, text, fg);
    *x += n + 3;
}

static void paint_card(Hall *hall, const ArgandKitInk *ink, int index, double d, int w, int h, double zoom)
{
    const ArgandKitStory *s = argand_kit_now();
    Exhibit *exhibit = &hall->gallery->exhibits[index];
    const Card card = card_at(d, w, h, zoom);
    if (card.x >= w || card.x + card.w <= 0 || card.w < 6 || card.h < 3) return;
    const bool front = card.away < 0.02;
    const double fade_out = front ? 0.0 : argand_kit_clamp(zoom * 1.4, 0.0, 1.0);
    if (fade_out >= 1.0) return;

    /* A shadow under the card lifts it off the wall. */
    if (!front || zoom < 0.5) argand_kit_glass(ink, card.x + 1, card.y + card.h, card.w, 1, argand_kit_shift(s->ink, -0.03), 0.45 * (1.0 - fade_out));

    const int ix = card.x + 1, iy = card.y + 1, iw = card.w - 2, ih = card.h - 2;
    const ArgandFrame *const shown = exhibit_shown(exhibit);
    const bool failed = !exhibit->away && exhibit->failed;
    if (failed || !shown) {
        argand_kit_glass(ink, card.x, card.y, card.w, card.h, s->deep, 0.8);
        const ArgandKitType type = {.fg = s->bad, .max = iw - 2, .align = ARGAND_KIT_CENTER};
        argand_kit_type(ink, ix + 1, iy + ih / 2, failed ? exhibit->error : "opening", &type);
    } else {
        const double sharp = argand_kit_clamp(1.0 - card.away / 0.3, 0.0, 1.0);
        const double veil = argand_kit_clamp(0.16 + 0.22 * card.away, 0.0, 0.7) + fade_out * 0.6;
        /* The piece is opaque: nothing of the sky's own glyphs may show through it. */
        if (sharp < 1.0) argand_kit_thumb(ink, ix, iy, iw, ih, shown, s->ink, argand_kit_clamp(veil, 0.0, 1.0));
        else argand_kit_clear(ink, ix, iy, iw, ih, s->ink);
        if (sharp > 0.0) argand_kit_blit(ink, ix, iy, iw, ih, shown, sharp);
    }
    if (front && zoom >= 1.0) return;

    const double lit = argand_kit_clamp(1.0 - card.away, 0.0, 1.0) * (1.0 - zoom);
    const ArgandKitFrame frame = {
        .line = argand_kit_mix(s->line, s->ink, argand_kit_clamp(card.away * 0.35 + fade_out, 0.0, 0.9)),
        .line_to = argand_kit_mix(argand_kit_mix(s->line, s->b, 0.55 * lit), s->ink, fade_out),
        .sheen = argand_kit_alpha(s->bright, 0.85 * lit), .sheen_at = ink->t * 0.06, .sheen_width = 0.09};
    argand_kit_frame(ink, card.x, card.y, card.w, card.h, &frame);
    if (zoom >= 0.05 || hall->inside || hall->sheet_open) return;
    argand_kit_hits_section(&hall->hits, index);     /* Tab goes along the wall */
    argand_kit_hits_add(&hall->hits, ink, card.x, card.y, card.w, card.h, HIT_CARD, index);
}

static void paint_sheet(Hall *hall, const ArgandKitInk *ink, int w, int h, double open)
{
    const ArgandKitStory *s = argand_kit_now();
    const ExhibitSpec *spec = hall->gallery->exhibits[hall->target].spec;
    const int sheet_h = h - 6, sy = h - (int)(sheet_h * argand_kit_smooth(open) + 0.5);
    const int sx = 6, sw = w - 12;
    if (sy >= h) return;
    argand_kit_glass(ink, sx, sy, sw, h - sy, s->deep, 0.93);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink->t * 0.05};
    argand_kit_frame(ink, sx, sy, sw, h - sy + 1, &frame);
    int x = sx + 3;
    x += argand_kit_spaced(ink, x, sy + 1, "SOURCE CODE", s->dim) + 3;
    for (int i = 0; i < LANG_COUNT; ++i) {
        const bool on = i == hall->language, has = spec->code[i] != NULL;
        const int start = x;
        chip(ink, &x, sy + 1, language_names[i], on ? s->ink : has ? s->text : s->faint, on ? s->c : argand_kit_alpha(s->raised, 0.9));
        argand_kit_hits_add(&hall->hits, ink, start, sy + 1, x - start - 1, 1, HIT_LANG, i);
    }
    const char *note = "one screen \xc2\xb7 the code that supplies its data, in six languages";
    if (sx + sw - 3 - argand_kit_measure(note, 0) > x + 2) argand_kit_text(ink, sx + sw - 3 - argand_kit_measure(note, 0), sy + 1, note, s->dim);
    const char *code = spec->code[hall->language];
    if (!code) {
        const ArgandKitType type = {.fg = s->dim, .max = sw - 6, .align = ARGAND_KIT_CENTER};
        argand_kit_type(ink, sx + 3, sy + 5, "This piece has no code in this language yet.", &type);
        return;
    }
    int line_number = 0, row = sy + 3;
    for (const char *p = code; *p && row < h - 3;) {
        const char *end = strchr(p, '\n');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        if (line_number >= hall->scroll) {
            argand_kit_textf(ink, sx + 2, row, s->faint, "%3d", line_number + 1);
            argand_kit_code(ink, sx + 7, row, p, n, sw - 10);
            ++row;
        }
        ++line_number;
        p += n + (end ? 1 : 0);
    }
}

/* Inside a piece: how much is left of the keys that lead out of it, which go when one has read them. */
static double ways_out(const Hall *hall, ArgandTimeUs now)
{
    return now <= hall->hints_until ? 1.0 : 1.0 - argand_kit_clamp((double)(now - hall->hints_until) / 1000000.0, 0.0, 1.0);
}

/* The keys of the hall, or of the sheet of code over it. */
static void paint_keys(Hall *hall, const ArgandKitInk *ink, int w, int h, double chrome)
{
    static const char *const hints[] = {
        "\xe2\x86\x90 \xe2\x86\x92 walk    enter step in    f4 look    c source    1-9 palette    0 own colours    q leave",
        "\xe2\x86\x90 \xe2\x86\x92 walk   enter step in   f4 look   c source   1-9 palette   q leave", "enter step in   f4 look   q leave"};
    const ArgandKitStory *s = argand_kit_now();
    const char *hint = hall->sheet_open ? "\xe2\x86\x90 \xe2\x86\x92 language    \xe2\x86\x91 \xe2\x86\x93 scroll    c close" : hints[0];
    for (size_t i = 1; i < sizeof hints / sizeof *hints && argand_kit_measure(hint, 0) > w - 4; ++i) hint = hints[i];
    const int x = (w - argand_kit_measure(hint, 0)) / 2;
    argand_kit_hits_section(&hall->hits, (int)hall->gallery->count + 1);
    argand_kit_text(ink, x, h - 2, hint, argand_kit_mix(s->ink, s->dim, chrome));
    argand_kit_key_hints(&hall->hits, ink, x, h - 2, hint);
}

static ArgandResult hall_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Hall *hall = (Hall *)state;
    Gallery *gallery = hall->gallery;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    const double focus = argand_kit_spring_at(&hall->focus, ink.now), zoom = argand_kit_clamp(argand_kit_spring_at(&hall->zoom, ink.now), 0.0, 1.0);
    const double chrome = 1.0 - argand_kit_clamp(zoom * 2.0, 0.0, 1.0);
    argand_kit_hits_clear(&hall->hits);

    if (hall->pointer_in && zoom < 1.0)
        argand_kit_glow(&ink, argand_kit_spring_at(&hall->light_x, ink.now), argand_kit_spring_at(&hall->light_y, ink.now), 30.0,
                        argand_kit_mix(s->b, s->bright, 0.3), 0.20 * chrome);

    /* Farthest first, the one in front last. */
    const int count = (int)gallery->count;
    for (int pass = 3; pass >= 0; --pass)
        for (int i = 0; i < count; ++i) {
            const double d = (double)i - focus;
            if (fabs(d) > 3.4) continue;
            int ring = (int)floor(fabs(d) + 0.5);
            if (ring > 3) ring = 3;
            if (ring == pass) paint_card(hall, &ink, i, fabs(d) < 0.02 ? 0.0 : d, w, h, zoom);
        }

    argand_kit_hits_section(&hall->hits, count);
    if (chrome > 0.0) {
        const ArgandRgba ink_bg = s->ink;
#define FADE(color) argand_kit_mix(ink_bg, (color), chrome)
        const ArgandKitType mark = {.fg = FADE(s->c), .fg_to = FADE(s->b), .gradient = true, .spacing = 1};
        int x = 3 + argand_kit_type(&ink, 3, 1, "ARGAND", &mark);
        x += argand_kit_text(&ink, x + 2, 1, "/", FADE(s->faint)) + 4;
        const ArgandKitType sub = {.fg = FADE(s->text), .spacing = 1};
        argand_kit_type(&ink, x, 1, "GALLERY", &sub);
        char right[96];
        snprintf(right, sizeof right, "%02d / %02d  \xc2\xb7  %s", hall->target + 1, count, s->name);
        argand_kit_text(&ink, w - 3 - argand_kit_measure(right, 0), 1, right, FADE(s->dim));

        /* The title and the lines under the piece in front. */
        const ExhibitSpec *spec = gallery->exhibits[hall->target].spec;
        const Card front = card_at(0.0, w, h, 0.0);
        const int py = front.y + front.h + 2;
        const double arrive = argand_kit_clamp((double)(ink.now - hall->focus_changed) / 550000.0, 0.0, 1.0);
        const ArgandKitType title = {.fg = FADE(s->bright), .fg_to = FADE(argand_kit_mix(s->bright, s->b, 0.6)), .gradient = true, .spacing = 1,
                                     .max = w - 8, .align = ARGAND_KIT_CENTER, .reveal = arrive, .reveal_on = arrive < 1.0};
        argand_kit_type(&ink, 4, py, spec->title, &title);
        /* What it is, on one row or two. */
        const ArgandKitType line = {.fg = argand_kit_mix(ink_bg, s->text, chrome * argand_kit_smooth(arrive)), .max = w - 8, .align = ARGAND_KIT_CENTER};
        char first[160];
        const int cut = line_break(spec->line, w - 8 < WORDS_WIDE ? w - 8 : WORDS_WIDE), more = spec->line[cut] ? 1 : 0;
        snprintf(first, sizeof first, "%.*s", cut, spec->line);
        argand_kit_type(&ink, 4, py + 2, first, &line);
        if (more) argand_kit_type(&ink, 4, py + 3, spec->line + cut + 1, &line);
        const ArgandKitType medium = {.fg = argand_kit_mix(ink_bg, s->dim, chrome * argand_kit_smooth(arrive)), .max = w - 8, .align = ARGAND_KIT_CENTER};
        argand_kit_type(&ink, 4, py + 3 + more, spec->medium, &medium);

        /* Position along the wall. */
        const int dots_x = (w - (count * 2 - 1)) / 2;
        for (int i = 0; i < count; ++i) {
            const double near = argand_kit_clamp(1.0 - fabs((double)i - focus), 0.0, 1.0);
            argand_kit_glyph(&ink, dots_x + i * 2, py + 5 + more, near > 0.5 ? "\xe2\x97\x8f" : "\xc2\xb7", FADE(argand_kit_mix(s->faint, s->c, near)), (ArgandRgba){0, 0, 0, 0});
        }

#undef FADE
    } else if (hall->inside && ways_out(hall, ink.now) > 0.0) {
        const double a = ways_out(hall, ink.now);
        const char *hint = " esc hall   f4 look ";
        const int n = argand_kit_measure(hint, 0);
        argand_kit_glass(&ink, w - n - 3, 1, n, 1, s->raised, 0.85 * a);
        argand_kit_text(&ink, w - n - 3, 1, hint, argand_kit_alpha(s->text, a));
        if (a > 0.25) argand_kit_key_hints(&hall->hits, &ink, w - n - 3, 1, hint);
    }

    const double sheet = argand_kit_spring_at(&hall->sheet, ink.now);
    if (sheet > 0.01) paint_sheet(hall, &ink, w, h, sheet);
    if (chrome > 0.0) paint_keys(hall, &ink, w, h, chrome);
    return ARGAND_RESULT_OK;
}

/* ---- looks ----------------------------------------------------------- */

/* The colours an exhibit is in: those of the whole hall, those of its look, or as it was made. */
static bool colors_of(const Gallery *gallery, const Exhibit *exhibit, LookColors *out)
{
    return gallery->palette >= 0 ? look_colors(1 + (size_t)gallery->palette, out) : look_find(exhibit->look.colors, out, NULL);
}

static void dress(Gallery *gallery, Exhibit *exhibit)
{
    LookColors colors;
    side_take(exhibit);
    (void)exhibit_show(exhibit, colors_of(gallery, exhibit, &colors) ? &colors.page : NULL, exhibit->look.style);
}

/* The hall is drawn in the colours of the piece in front. */
static void follow(Hall *hall, ArgandTimeUs now)
{
    const Exhibit *exhibit = &hall->gallery->exhibits[hall->target];
    LookColors colors;
    size_t page;
    if (!colors_of(hall->gallery, exhibit, &colors)) argand_kit_story_set(exhibit->spec->story, now);
    else if (colors.page.name && argand_page_palette_find(colors.page.name, &page) == ARGAND_RESULT_OK) argand_kit_story_set((int)page, now);
    else {
        colors.page.title = colors.name;
        argand_kit_story_show(&colors.page, now);
    }
}

static void sheet_show(void *user, const Look *look)
{
    Gallery *gallery = user;
    Hall *hall = gallery->hall_state;
    Exhibit *exhibit = &gallery->exhibits[hall->target];
    LookColors colors;
    /* Colours chosen for one piece end the palette that every one of them was in. */
    if (gallery->palette >= 0 && look_colors(1 + (size_t)gallery->palette, &colors) && strcmp(colors.key, look->colors)) {
        gallery->palette = -1;
        for (size_t i = 0; i < gallery->count; ++i) if (&gallery->exhibits[i] != exhibit) dress(gallery, &gallery->exhibits[i]);
    }
    exhibit->look = *look;
    dress(gallery, exhibit);
    follow(hall, gallery->now);
}

static void sheet_closed(void *user)
{
    /* One of the person's own colours may be another one now, or gone. */
    Gallery *gallery = user;
    for (size_t i = 0; i < gallery->count; ++i) if (!strncmp(gallery->exhibits[i].look.colors, "own:", 4)) dress(gallery, &gallery->exhibits[i]);
}

static void open_look(Hall *hall, ArgandTimeUs now)
{
    Gallery *gallery = hall->gallery;
    const Exhibit *exhibit = &gallery->exhibits[hall->target];
    Look look = exhibit->look;
    LookColors colors;
    if (gallery->palette >= 0 && look_colors(1 + (size_t)gallery->palette, &colors)) memcpy(look.colors, colors.key, sizeof look.colors);
    look_sheet_open(gallery->sheet, exhibit->spec, &look, now);
}

/* ---- input ----------------------------------------------------------- */

static void walk_to(Hall *hall, int index, ArgandTimeUs now)
{
    const int count = (int)hall->gallery->count;
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    if (index == hall->target) return;
    hall->target = index;
    hall->focus_changed = now;
    hall->scroll = 0;
    argand_kit_spring_to(&hall->focus, index, now);
    follow(hall, now);
    argand_kit_sky_turn(hall->gallery->sky, index * 7.0, 0.0, now);
}

static void step(Hall *hall, bool in, ArgandTimeUs now)
{
    hall->inside = in;
    /* Inside, Tab goes through the piece. */
    (void)argand_tree_set_tab(hall->gallery->tree, hall->gallery->hall, in ? ARGAND_TAB_INNER : ARGAND_TAB_AUTOMATIC);
    hall->entered = now;
    hall->hints_until = now + 1600000;
    argand_kit_spring_to(&hall->zoom, in ? 1.0 : 0.0, now);
    argand_kit_sky_energy(hall->gallery->sky, in ? 0.35 : 1.0, now);
}

static void toggle_sheet(Hall *hall, ArgandTimeUs now)
{
    hall->sheet_open = !hall->sheet_open;
    argand_kit_spring_to(&hall->sheet, hall->sheet_open ? 1.0 : 0.0, now);
}

/* True when the exhibit consumed the event. */
static bool forward(Hall *hall, ArgandEventContext *context, const ArgandEvent *event, const ArgandCellPoint *local)
{
    Exhibit *exhibit = &hall->gallery->exhibits[hall->target];
    side_take(exhibit);
    ArgandEvent copy = *event;
    if (local) {
        if (event->kind == ARGAND_EVENT_WHEEL) copy.data.wheel.position = *local;
        else if (event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_MOVE || event->kind == ARGAND_EVENT_POINTER_UP)
            copy.data.pointer.position = *local;
    }
    return exhibit_dispatch(exhibit, context, &copy);
}

static ArgandResult hall_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Hall *hall = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    const ArgandTimeUs now = hall->gallery->now;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);

    /* A finger has no keys: it finds the ways out again wherever it touches the piece. The mouse finds them where they were. */
    if (hall->inside && positioned && (argand_kit_app_finger().rows || (at.y < 3 && at.x > (int)hall->gallery->size.columns - 28)))
        hall->hints_until = now + 4000000;

    /* Between the key that opened the sheet and the next picture, the keys still come here. */
    if (look_sheet_is_open(hall->gallery->sheet)) { look_sheet_event(hall->gallery->sheet, event, positioned ? &at : NULL, reply); return ARGAND_RESULT_OK; }
    if (look_key(event)) { open_look(hall, now); reply->consume = true; return ARGAND_RESULT_OK; }

    if (hall->inside) {
        if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && event->data.key.key == ARGAND_KEY_ESCAPE) {
            Exhibit *exhibit = &hall->gallery->exhibits[hall->target];
            side_take(exhibit);
            if (!exhibit->spec->back || !exhibit->spec->back(exhibit)) step(hall, false, now);
            reply->consume = true;
            return ARGAND_RESULT_OK;
        }
        const bool used = forward(hall, context, event, positioned ? &at : NULL);
        if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->capture = ARGAND_CAPTURE_TAKE;
        if (event->kind == ARGAND_EVENT_POINTER_UP) reply->capture = ARGAND_CAPTURE_RELEASE;
        /* A typing key the exhibit did not use stays unconsumed, so its text follows and is forwarded too; a paste key
         * does, so that the host pastes. */
        reply->consume = used || !argand_kit_event_left(event);
        return ARGAND_RESULT_OK;
    }

    switch (event->kind) {
    case ARGAND_EVENT_KEY: {
        if (event->data.key.state == ARGAND_KEY_RELEASE) break;
        const uint32_t key = event->data.key.key;
        if (key == 'q' || (key == 'c' && (event->data.key.modifiers & ARGAND_MOD_CONTROL))) argand_kit_app_quit();
        else if (hall->sheet_open && (key == ARGAND_KEY_LEFT || key == 'h')) { hall->language = (hall->language + LANG_COUNT - 1) % LANG_COUNT; hall->scroll = 0; }
        else if (hall->sheet_open && (key == ARGAND_KEY_RIGHT || key == 'l')) { hall->language = (hall->language + 1) % LANG_COUNT; hall->scroll = 0; }
        else if (hall->sheet_open && (key == ARGAND_KEY_DOWN || key == 'j')) hall->scroll += 3;
        else if (hall->sheet_open && (key == ARGAND_KEY_UP || key == 'k')) hall->scroll = hall->scroll > 3 ? hall->scroll - 3 : 0;
        else if (hall->sheet_open && key == ARGAND_KEY_ESCAPE) toggle_sheet(hall, now);
        else if (key == ARGAND_KEY_LEFT || key == 'h') walk_to(hall, hall->target - 1, now);
        else if (key == ARGAND_KEY_RIGHT || key == 'l') walk_to(hall, hall->target + 1, now);
        else if (key == ARGAND_KEY_HOME) walk_to(hall, 0, now);
        else if (key == ARGAND_KEY_END) walk_to(hall, (int)hall->gallery->count - 1, now);
        else if (key == ARGAND_KEY_ENTER || key == ' ') { if (hall->sheet_open) toggle_sheet(hall, now); step(hall, true, now); }
        else if (key == 'c') toggle_sheet(hall, now);
        else if (key >= '1' && key <= '0' + ARGAND_KIT_STORY_COUNT) hall_palette(hall->gallery, (int)key - '1', now);
        else if (key == '0') hall_palette(hall->gallery, -1, now);
        reply->consume = true;
        break;
    }
    case ARGAND_EVENT_WHEEL:
        if (hall->sheet_open) { hall->scroll += event->data.wheel.dy * 2; if (hall->scroll < 0) hall->scroll = 0; }
        else walk_to(hall, hall->target + (event->data.wheel.dy > 0 || event->data.wheel.dx > 0 ? 1 : -1), now);
        reply->consume = true;
        break;
    case ARGAND_EVENT_POINTER_DOWN:
    case ARGAND_EVENT_POINTER_MOVE:
        if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
            const ArgandKitHit *hit = positioned ? argand_kit_hits_at(&hall->hits, at.x, at.y) : NULL;
            if (hit && hit->id == HIT_LANG) { hall->language = hit->data; hall->scroll = 0; }
            else if (hit && hit->id == HIT_CARD && !hall->sheet_open) {
                if (hit->data == hall->target) step(hall, true, now);
                else walk_to(hall, hit->data, now);
            }
        }
        if (positioned) {
            if (!hall->pointer_in) {
                argand_kit_spring_set(&hall->light_x, at.x + 0.5, 0.09, now);
                argand_kit_spring_set(&hall->light_y, at.y + 0.5, 0.09, now);
            }
            hall->pointer_in = true;
            argand_kit_spring_to(&hall->light_x, at.x + 0.5, now);
            argand_kit_spring_to(&hall->light_y, at.y + 0.5, now);
            const double w = hall->gallery->size.columns ? (double)hall->gallery->size.columns : 1.0;
            const double h = hall->gallery->size.rows ? (double)hall->gallery->size.rows : 1.0;
            argand_kit_sky_turn(hall->gallery->sky, hall->target * 7.0 + (at.x / w - 0.5) * 6.0, (at.y / h - 0.5) * -3.0, now);
        }
        reply->consume = true;
        break;
    default: break;
    }
    return ARGAND_RESULT_OK;
}

/* The piece that Tab comes to is brought to the front, so that Enter steps into it. Inside one, the ways out are shown again. */
static bool hall_reveal(void *user, const ArgandFocusReveal *reveal, int32_t *section)
{
    Hall *hall = user;
    const int32_t count = (int32_t)hall->gallery->count;
    if (hall->sheet_open) return false;
    if (hall->inside) {
        if (ways_out(hall, hall->gallery->now) > 0.25 || (reveal->reverse ? reveal->from <= count : reveal->from >= count)) return false;
        if (!reveal->asking) hall->hints_until = hall->gallery->now + 4000000;
        *section = count;
        return true;
    }
    int32_t next;
    if (reveal->reverse) next = reveal->from > count + 1 ? count : (reveal->from > count ? count : reveal->from) - 1;   /* the last line is count + 1 */
    else next = reveal->from < 0 ? 0 : reveal->from + 1;
    if (next < 0 || next >= count) return false;
    if (!reveal->asking) walk_to(hall, next, hall->gallery->now);
    *section = next;
    return true;
}

static void hall_dispose(void *state) { free(state); }

static const ArgandComponentOps hall_ops = {.measure = hall_measure, .layout = hall_layout, .paint = hall_paint,
                                            .event = hall_event, .dispose = hall_dispose};

bool hall_mount(Gallery *gallery, ArgandNodeId parent)
{
    Hall *hall = calloc(1, sizeof *hall);
    if (!hall) return false;
    hall->gallery = gallery;
    gallery->hall_state = hall;
    argand_kit_spring_set(&hall->focus, 0.0, 0.16, 0);
    argand_kit_spring_set(&hall->zoom, 0.0, 0.13, 0);
    argand_kit_spring_set(&hall->sheet, 0.0, 0.10, 0);
    if (gallery->count) follow(hall, 0);
    if (argand_tree_mount(gallery->tree, parent, &hall_ops, hall, (ArgandMountOptions){true, true, true}, &gallery->hall) != ARGAND_RESULT_OK) return false;
    if (argand_tree_set_focus_reveal(gallery->tree, gallery->hall, hall_reveal, hall) != ARGAND_RESULT_OK) return false;
    gallery->sheet = look_sheet_mount(gallery->tree, parent, &(LookHost){sheet_show, sheet_closed, gallery});
    return gallery->sheet != NULL;
}

void hall_goto(Gallery *gallery, int index, bool inside, ArgandTimeUs now)
{
    Hall *hall = gallery->hall_state;
    walk_to(hall, index, now);
    if (inside) step(hall, true, now);
}

void hall_looks(Gallery *gallery, ArgandTimeUs now)
{
    looks_open();
    for (size_t i = 0; i < gallery->count; ++i) {
        gallery->exhibits[i].look = looks_of(gallery->exhibits[i].spec->id);
        dress(gallery, &gallery->exhibits[i]);
    }
    if (gallery->count) follow(gallery->hall_state, now);
}

void hall_palette(Gallery *gallery, int palette, ArgandTimeUs now)
{
    gallery->palette = palette >= 0 && palette < ARGAND_KIT_STORY_COUNT ? palette : -1;
    for (size_t i = 0; i < gallery->count; ++i) dress(gallery, &gallery->exhibits[i]);
    if (gallery->count) follow(gallery->hall_state, now);
}

void hall_update(Gallery *gallery, ArgandTimeUs now, ArgandCellSize size)
{
    Hall *hall = gallery->hall_state;
    const double focus = argand_kit_spring_at(&hall->focus, now), zoom = argand_kit_clamp(argand_kit_spring_at(&hall->zoom, now), 0.0, 1.0);
    const int w = (int)size.columns, h = (int)size.rows;
    ++hall->tick;
    /* The piece in front runs every frame. The rest take turns on a second thread, so that none of them holds the picture
     * up; a script, whose pictures must not depend on how fast the machine is, and a web page have them here in turn. So
     * does a piece that shows image files, which are for one thread. */
    const bool aside = !argand_kit_app_headless() && side_there();
    bool room = aside && side_free();
    const size_t first = hall->side;
    for (size_t k = 0; k < gallery->count; ++k) {
        const size_t i = (first + k) % gallery->count;
        Exhibit *const exhibit = &gallery->exhibits[i];
        const double d = (double)i - focus;
        if (fabs(d) > 3.4) continue;
        const bool front = (int)i == hall->target;
        const Card card = card_at(0.0, w, h, front ? zoom : 0.0);
        const ArgandCellSize inner = {(uint32_t)(card.w > 10 ? card.w - 2 : 8), (uint32_t)(card.h > 6 ? card.h - 2 : 4)};
        if (front) {
            side_take(exhibit);
            ArgandTree *const within = exhibit->scene ? argand_scene_tree(exhibit->scene) : NULL;
            if (hall->inside && within) argand_kit_keyboard_tree(within, true);
            /* Tab comes to them too, after the piece's own. */
            if (hall->inside && (argand_tree_focus_by_key(gallery->tree) || (within && argand_tree_focus_by_key(within)))) hall->hints_until = now + 4000000;
        }
        else if (exhibit->away) continue;
        else if (exhibit->frame && aside && !exhibit->pictures) {
            if (!room || now - exhibit->moved < SIDE_US) continue;
            exhibit->card = true;
            exhibit->moved = now;
            room = !side_give(exhibit, now, inner);
            hall->side = i + 1;
            continue;
        } else if (exhibit->frame && (hall->tick + i) % 4) continue;
        exhibit->visited = front && hall->inside;
        exhibit->card = !exhibit->visited;
        exhibit->moved = now;
        exhibit_advance(exhibit, now, inner);
    }
}
