#include "letters.h"

#include <argand/outline_font.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The height of the face's capitals, as a share of its em. */
#define CAPITALS 0.778
/* The side of a block, as a share of its height. */
#define DEPTH 0.085
/* A letter begins to rise so long after the one before, and takes so long. */
#define EACH 0.085
#define RISE 0.75
enum { MOST_LETTERS = 48, MOST_DEPTH = 22 };

/* A line that runs: the words once, and the gap after them. */
typedef struct Tape { char text[32]; double size; uint8_t *face, *side; int across, down, depth; } Tape;

/* What a lettering covers of a picture, found once for each size and place: how much of a point is face, and how far
 * into the side it is. */
static struct {
    ArgandOutlineFont *font;
    Lettering now;
    uint8_t *face, *side;
    size_t room;
    int across, down, depth;
    Lettering made;
    double edge[MOST_LETTERS + 1];      /* where each letter ends, in points */
    int line_of[MOST_LETTERS], count;
    double top[LETTER_LINES], foot[LETTER_LINES], cap[LETTER_LINES];
    const ArgandShaderPainter *under;
    const ArgandCellSize *window;
    Tape tape[LETTER_LINES];
} set;

bool letters_open(const char *font, size_t bytes) { return argand_outline_font_decode((ArgandByteView){font, bytes}, NULL, &set.font) == ARGAND_RESULT_OK; }

void letters_close(void)
{
    argand_outline_font_destroy(set.font);
    free(set.face);
    free(set.side);
    for (int i = 0; i < LETTER_LINES; ++i) { free(set.tape[i].face); free(set.tape[i].side); }
    memset(&set, 0, sizeof set);
}

static double advance(const char *text, size_t n, double size)
{
    double long_ = 0.0;
    const ArgandOutlineTextOptions o = {.size = size, .kerning = true};
    return argand_outline_text_measure(set.font, (ArgandByteView){text, n}, &o, &long_) == ARGAND_RESULT_OK ? long_ : 0.0;
}

double letters_span(const char *text) { return advance(text, strlen(text), 1.0 / CAPITALS); }

void letters_inside(const char *text, double *x, double *up, double *round)
{
    enum { CAP = 40, MARGIN = 2, DOWN = CAP + 2 * MARGIN };
    const int across = (int)ceil(letters_span(text) * CAP) + 2 * MARGIN;
    ArgandCanvas *canvas = NULL;
    int *far = calloc((size_t)across * DOWN, sizeof *far);
    *x = letters_span(text) * 0.5; *up = 0.5; *round = 0.1;
    if (far && argand_canvas_create(NULL, (ArgandCellSize){(uint32_t)across, DOWN}, &canvas) == ARGAND_RESULT_OK) {
        const ArgandOutlineTextOptions o = {.size = CAP / CAPITALS, .x = MARGIN, .y = MARGIN + CAP, .ink = {.color = {255, 255, 255, 255}}, .coverage_alpha = true, .oversample = 4, .kerning = true};
        (void)argand_outline_text_draw(set.font, canvas, (ArgandByteView){text, strlen(text)}, &o, NULL);
        /* How many points to the nearest one without ink, in fives: one pass each way. */
        for (int y = 1; y < DOWN - 1; ++y) for (int i = 1; i < across - 1; ++i) {
            ArgandCanvasPixel pixel;
            int *here = far + y * across + i;
            if (argand_canvas_pixel(canvas, (ArgandCellPoint){i, y}, &pixel) != ARGAND_RESULT_OK || !pixel.covered || pixel.color.alpha < 200) continue;
            *here = 1 << 20;
            const int near[4] = {here[-1] + 5, here[-across] + 5, here[-across - 1] + 7, here[-across + 1] + 7};
            for (int k = 0; k < 4; ++k) if (near[k] < *here) *here = near[k];
        }
        double best = 0.0;
        for (int y = DOWN - 2; y > 0; --y) for (int i = across - 2; i > 0; --i) {
            int *here = far + y * across + i;
            const int near[4] = {here[1] + 5, here[across] + 5, here[across + 1] + 7, here[across - 1] + 7};
            for (int k = 0; *here && k < 4; ++k) if (near[k] < *here) *here = near[k];
            /* Near the middle of the line, all else alike. */
            const double value = *here / 5.0 - fabs(i - across * 0.5) / across * 2.0;
            if (*here && value > best) { best = value; *x = (i + 0.5 - MARGIN) / CAP; *up = (MARGIN + CAP - y - 0.5) / CAP; *round = *here / 5.0 / CAP; }
        }
    }
    argand_canvas_destroy(canvas);
    free(far);
}

void letters_show(const Lettering *lettering) { set.now = *lettering; }

bool letters_moving(const Lettering *l)
{
    size_t count = 0;
    if (l->tape) return !l->still && l->lines;
    for (int i = 0; i < l->lines; ++i) count += strlen(l->line[i].text);
    return !l->still && l->age < ((double)count * EACH + RISE) * l->pace + 0.1;
}

static bool same_place(const Lettering *a, const Lettering *b)
{
    if (a->lines != b->lines || fabs(a->scale - b->scale) > 0.0 || fabs(a->by - b->by) + fabs(a->narrow - b->narrow) > 0.0) return false;
    for (int i = 0; i < a->lines; ++i)
        if (strcmp(a->line[i].text, b->line[i].text) || fabs(a->line[i].x - b->line[i].x) + fabs(a->line[i].base - b->line[i].base) + fabs(a->line[i].cap - b->line[i].cap) > 0.0) return false;
    return true;
}

/* The side of the letters, from their face. */
static void find_side(const uint8_t *face, uint8_t *side, int across, int down, int depth)
{
    memset(side, 0, (size_t)across * (size_t)down);
    for (int y = 1; y < down; ++y)
        for (int x = 1; x < across; ++x) {
            const size_t at = (size_t)y * (size_t)across + (size_t)x, before = at - (size_t)across - 1;
            if (face[before] >= 128) side[at] = 1;
            else if (side[before] && side[before] < depth) side[at] = (uint8_t)(side[before] + 1);
        }
}

/* Finds what is covered, where that is not known yet. Points are square: a cell has twice as many down as across. */
static bool cover(int across, int down, int w)
{
    const Lettering *l = &set.now;
    if (set.face && set.across == across && set.down == down && same_place(l, &set.made)) return true;
    const size_t count = (size_t)across * (size_t)down;
    if (count > set.room) {
        uint8_t *face = realloc(set.face, count);
        if (face) set.face = face;
        uint8_t *side = realloc(set.side, count);
        if (side) set.side = side;
        if (!face || !side) return false;
        set.room = count;
    }
    set.across = 0;                         /* until it is all there */
    /* One that grows has another outline in every picture: it is cut half as fine each way. */
    const double a = (double)across / w, scale = l->scale > 0.0 ? l->scale : 1.0;
    const int each = scale > 1.0 || scale < 1.0 ? 2 : 1, wide = (across + each - 1) / each, high = (down + each - 1) / each;
    /* Letters that are narrower than the face has them are cut as wide as it has them, and drawn together afterwards. */
    const double narrow = l->narrow > 0.0 ? l->narrow : 1.0;
    const int cut = (int)ceil(wide / narrow);
    ArgandCanvas *canvas;
    if (argand_canvas_create(NULL, (ArgandCellSize){(uint32_t)cut, (uint32_t)high}, &canvas) != ARGAND_RESULT_OK) return false;
    const double middle_x = l->focus_x * a + (across * 0.5 - l->focus_x * a) * l->by, middle_y = l->focus_y * a * 2.0 + (down * 0.5 - l->focus_y * a * 2.0) * l->by;
    set.count = 0;
    for (int i = 0; i < l->lines; ++i) {
        const LetterLine *line = &l->line[i];
        const double cap = line->cap * a * 2.0 * scale, size = cap / CAPITALS;
        const double x = middle_x + (line->x - l->focus_x) * a * scale, base = middle_y + (line->base - l->focus_y) * a * 2.0 * scale;
        const ArgandOutlineTextOptions o = {.size = size / each, .x = x / each / narrow, .y = base / each, .ink = {.color = {255, 255, 255, 255}}, .coverage_alpha = true, .oversample = each > 1 ? 4 : 8, .kerning = true};
        const size_t n = strlen(line->text);
        if (argand_outline_text_draw(set.font, canvas, (ArgandByteView){line->text, n}, &o, NULL) != ARGAND_RESULT_OK) { argand_canvas_destroy(canvas); return false; }
        set.foot[i] = base; set.top[i] = base - cap; set.cap[i] = cap;
        for (size_t k = 1; k <= n && set.count < MOST_LETTERS; ++k) {
            set.edge[set.count] = x + advance(line->text, k, size) * narrow;
            set.line_of[set.count++] = i;
        }
    }
    for (int y = 0; y < down; ++y) {
        uint8_t *row = set.face + (size_t)y * (size_t)across;
        if (each > 1 && y & 1) { memcpy(row, row - across, (size_t)across); continue; }
        for (int x = 0; x < across; ++x) {
            if (each > 1 && x & 1) { row[x] = row[x - 1]; continue; }
            const double from = x / each / narrow, to = fmin(from + 1.0 / narrow, cut);
            double ink = 0.0;
            for (int k = (int)from; k < to; ++k) {
                ArgandCanvasPixel pixel;
                if (argand_canvas_pixel(canvas, (ArgandCellPoint){k, y / each}, &pixel) == ARGAND_RESULT_OK && pixel.covered)
                    ink += pixel.color.alpha * (fmin(to, k + 1.0) - fmax(from, k));
            }
            row[x] = (uint8_t)(ink * narrow + 0.5);
        }
    }
    argand_canvas_destroy(canvas);
    /* The side goes down and to the right, and ends where the light does not reach it. */
    const double deep = l->lines ? set.cap[0] * DEPTH : 0.0;
    set.depth = (int)argand_kit_clamp(deep + 0.5, 1.0, MOST_DEPTH);
    find_side(set.face, set.side, across, down, set.depth);
    set.across = across;
    set.down = down;
    set.made = *l;
    return true;
}

/* The colours of a heading: along it and slowly through it, there and back, so that no two that follow are far apart. */
static ArgandRgba along(double t)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba way[] = {s->c, s->a, s->d, s->b, s->e, s->b, s->d, s->a};
    t = (t - floor(t)) * 8.0;
    const int i = (int)t % 8;
    return argand_kit_mix(way[i], way[(i + 1) % 8], t - floor(t));
}

static ArgandRgba blend(ArgandRgba a, ArgandRgba b, unsigned part)
{
    const unsigned rest = 255 - part;
    return (ArgandRgba){(uint8_t)((a.red * rest + b.red * part + 127) / 255), (uint8_t)((a.green * rest + b.green * part + 127) / 255),
                        (uint8_t)((a.blue * rest + b.blue * part + 127) / 255), 255};
}

static void put_point(ArgandRgba *point, unsigned face, unsigned side, int depth, ArgandRgba front, ArgandRgba dark, bool edge, unsigned seen, bool through)
{
    if (through && face < 110 && !side) return;
    ArgandRgba c = through ? dark : *point;
    if (side) c = blend(dark, argand_kit_now()->ink, side * 120 / (unsigned)(depth + 1));
    if (face) c = blend(c, edge ? blend(front, argand_kit_now()->bright, 110) : front, face);
    /* The face and the side are surfaces of their own (argand/shader.h), so their outline stands while the colours and the
     * sky behind them move. */
    const uint8_t surface = through || point->alpha < 255 ? point->alpha : face >= 128 ? 0 : side ? 128 : 255;
    *point = seen == 255 ? c : blend(*point, c, seen);
    if (!through && seen > 60) point->alpha = surface;
}

/* The words of a line that runs, cut once for a height: what moves is where they are read from. */
static bool cut_tape(Tape *t, const char *text, double cap)
{
    const double size = cap / CAPITALS;
    if (t->face && !strcmp(t->text, text) && !(fabs(t->size - size) > 0.0)) return true;
    const int depth = (int)argand_kit_clamp(cap * DEPTH + 0.5, 1.0, MOST_DEPTH), across = (int)ceil(advance(text, strlen(text), size) + cap * 0.9), down = (int)ceil(cap * 1.12) + depth + 1;
    uint8_t *face = malloc((size_t)across * (size_t)down), *side = malloc((size_t)across * (size_t)down);
    ArgandCanvas *canvas = NULL;
    const ArgandOutlineTextOptions o = {.size = size, .x = 1.0, .y = cap * 1.04, .ink = {.color = {255, 255, 255, 255}}, .coverage_alpha = true, .oversample = 4, .kerning = true};
    const bool good = face && side && argand_canvas_create(NULL, (ArgandCellSize){(uint32_t)across, (uint32_t)down}, &canvas) == ARGAND_RESULT_OK &&
                      argand_outline_text_draw(set.font, canvas, (ArgandByteView){text, strlen(text)}, &o, NULL) == ARGAND_RESULT_OK;
    for (int y = 0; good && y < down; ++y)
        for (int x = 0; x < across; ++x) {
            ArgandCanvasPixel pixel;
            face[(size_t)y * (size_t)across + (size_t)x] = argand_canvas_pixel(canvas, (ArgandCellPoint){x, y}, &pixel) == ARGAND_RESULT_OK && pixel.covered ? pixel.color.alpha : 0;
        }
    argand_canvas_destroy(canvas);
    if (!good) { free(face); free(side); return false; }
    find_side(face, side, across, down, depth);
    free(t->face);
    free(t->side);
    *t = (Tape){.size = size, .face = face, .side = side, .across = across, .down = down, .depth = depth};
    snprintf(t->text, sizeof t->text, "%s", text);
    return true;
}

static void tapes_into(ArgandRgba *points, int across, int down, int w, bool through)
{
    const Lettering *l = &set.now;
    const ArgandKitStory *s = argand_kit_now();
    const double a = (double)across / w, flow = l->still ? 0.0 : l->t * 0.05;
    for (int i = 0; i < l->lines; ++i) {
        const LetterLine *line = &l->line[i];
        const double cap = line->cap * a * 2.0;
        if (!cut_tape(&set.tape[i], line->text, cap)) continue;
        const Tape *t = &set.tape[i];
        const int from = (int)argand_kit_clamp(line->from * a, 0, across), to = (int)argand_kit_clamp(line->to * a, 0, across), top = (int)(line->base * a * 2.0 - cap * 1.04);
        double run = fmod((line->run - line->x) * a, t->across);
        if (run < 0.0) run += t->across;
        for (int x = from; x < to; ++x) {
            /* The colours stay with the window, each line from another place of them, and the letters run through. */
            const ArgandRgba c = along((double)x / across * 0.62 - flow + i * 0.31), plain = argand_kit_mix(c, s->bright, 0.10), lit = argand_kit_mix(c, s->bright, 0.42), dark = argand_kit_mix(s->ink, c, 0.46);
            const int at = (int)(run + x) % t->across;
            for (int y = top < 0 ? -top : 0; y < t->down && top + y < down; ++y) {
                const size_t here = (size_t)y * (size_t)t->across + (size_t)at;
                const unsigned face = t->face[here], side = t->side[here];
                if (!face && !side) continue;
                const unsigned fall = (unsigned)argand_kit_clamp((cap * 1.04 - y) / cap * 255.0, 0.0, 255.0);
                put_point(points + (size_t)(top + y) * (size_t)across + (size_t)x, face, side, t->depth, blend(plain, lit, fall), dark, y && at && t->face[here - (size_t)t->across - 1] < 100, 255, through);
            }
        }
    }
}

void letters_into(ArgandRgba *points, int across, int down, int w, int h, bool through)
{
    enum { WAY = 256 };
    const Lettering *l = &set.now;
    (void)h;
    if (!set.font || (!l->lines && l->veil <= 0.0)) return;
    const double flow = l->still ? 0.0 : l->t * 0.035, scale = l->scale > 0.0 ? l->scale : 1.0;
    if (l->veil > 0.0) {
        const ArgandRgba inside = argand_kit_mix(along(l->focus_x / w * 0.62 - flow), argand_kit_now()->bright, 0.12);
        const unsigned part = (unsigned)(l->veil * 255.0 + 0.5);
        for (size_t i = 0, n = (size_t)across * (size_t)down; i < n; ++i) points[i] = blend(points[i], inside, part);
        return;
    }
    if (l->tape) { tapes_into(points, across, down, w, through); return; }
    if (l->fade >= 1.0 || !cover(across, down, w)) return;
    const unsigned seen = (unsigned)((1.0 - argand_kit_clamp(l->fade, 0.0, 1.0)) * 255.0 + 0.5);
    const ArgandKitStory *s = argand_kit_now();
    ArgandRgba lit[WAY], plain[WAY], dark[WAY];
    for (int i = 0; i < WAY; ++i) {
        /* Each colour goes with a place of the window, and stays with the letter as it grows. */
        const double x = l->focus_x + ((double)i / (WAY - 1) * w - (l->focus_x + (w * 0.5 - l->focus_x) * l->by)) / scale;
        const ArgandRgba c = along(x / w * 0.62 - flow);
        const double away = fabs(x / w - (fmod(l->t * 0.16, 1.9) - 0.3)), light = l->sweep && !l->still ? argand_kit_smooth(argand_kit_clamp(1.0 - away / 0.10, 0.0, 1.0)) : 0.0;
        plain[i] = argand_kit_mix(c, s->bright, 0.10 + 0.55 * light);
        lit[i] = argand_kit_mix(c, s->bright, 0.42 + 0.5 * light);
        dark[i] = argand_kit_mix(s->ink, c, 0.46);
    }
    double up[MOST_LETTERS];
    for (int i = 0; i < set.count; ++i) {
        const double part = l->still ? 1.0 : argand_kit_clamp((l->age - i * EACH * l->pace) / (RISE * l->pace), 0.0, 1.0), rest = 1.0 - part;
        up[i] = rest * rest * rest * (set.cap[set.line_of[i]] + set.depth) * 1.02;
    }
    for (int line = 0, first = 0; line < l->lines; ++line) {
        int last = first;
        while (last < set.count && set.line_of[last] == line) ++last;
        const int top = (int)argand_kit_clamp(set.top[line] - set.cap[line] * 0.08, 0, down), foot = (int)argand_kit_clamp(set.foot[line] + set.cap[line] * 0.06 + set.depth + 1, 0, down);
        for (int y = top; y < foot; ++y) {
            const unsigned fall = (unsigned)argand_kit_clamp((set.foot[line] - y) / set.cap[line] * 255.0, 0.0, 255.0);
            int letter = first;
            for (int x = 0; x < across; ++x) {
                while (letter + 1 < last && x >= set.edge[letter]) ++letter;
                const int from = y - (int)(up[letter] + 0.5);
                if (from < 0) continue;
                const size_t at = (size_t)from * (size_t)across + (size_t)x;
                const unsigned face = set.face[at], side = set.side[at];
                if (!face && !side) continue;
                const int way = x * (WAY - 1) / (across > 1 ? across - 1 : 1);
                /* The edge the light falls on. */
                const bool edge = from && x && set.face[at - (size_t)across - 1] < 100 && scale < 1.5;
                put_point(points + (size_t)y * (size_t)across + (size_t)x, face, side, set.depth, blend(plain[way], lit[way], fall), dark[way], edge, seen, through);
            }
        }
        first = last;
    }
}

bool letters_paint(const ArgandKitInk *ink, ArgandKitStrokes *strokes)
{
    const int w = argand_kit_w(ink), h = argand_kit_h(ink), across = w * ARGAND_KIT_POINTS_ACROSS, down = h * ARGAND_KIT_POINTS_DOWN;
    if (!argand_kit_strokes_init(strokes, w, h)) return false;
    ArgandRgba *points = calloc((size_t)across * (size_t)down, sizeof *points);
    if (!points) return false;
    letters_into(points, across, down, w, h, true);
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x) {
            const ArgandRgba point = points[(size_t)y * (size_t)across + (size_t)x];
            if (point.alpha < 128) continue;
            const size_t cell = (size_t)(y / ARGAND_KIT_POINTS_DOWN) * (size_t)w + (size_t)(x / ARGAND_KIT_POINTS_ACROSS);
            strokes->points[cell * ARGAND_KIT_POINTS_ACROSS * ARGAND_KIT_POINTS_DOWN + (size_t)(y % ARGAND_KIT_POINTS_DOWN) * ARGAND_KIT_POINTS_ACROSS + (size_t)(x % ARGAND_KIT_POINTS_ACROSS)] = point;
            strokes->drawn[cell] = 1;
        }
    free(points);
    strokes->glow = false;
    argand_kit_strokes_draw(strokes, ink, 0, 0);
    return true;
}

/* ---- in the shader's picture ------------------------------------------- */

static ArgandResult compile(void *context, ArgandByteView source, void **program, char *why, size_t capacity)
{
    const ArgandShaderPainter *under = context;
    return under->compile(under->context, source, program, why, capacity);
}
static ArgandResult draw(void *context, void *program, const ArgandShaderFrame *frame, ArgandRgba *pixels)
{
    const ArgandShaderPainter *under = context;
    const ArgandResult result = under->draw(under->context, program, frame, pixels);
    if (result == ARGAND_RESULT_OK) letters_into(pixels, (int)frame->columns, (int)frame->rows, (int)set.window->columns, (int)set.window->rows, false);
    return result;
}
static void release(void *context, void *program)
{
    const ArgandShaderPainter *under = context;
    under->release(under->context, program);
}

ArgandShaderPainter letters_painter(const ArgandShaderPainter *under, const ArgandCellSize *window)
{
    set.under = under;
    set.window = window;
    return (ArgandShaderPainter){.context = (void *)(uintptr_t)under, .compile = compile, .draw = draw, .release = release};
}
