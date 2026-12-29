/* The front on a web page: the whole page is this program. It is one window that stays while the page is scrolled, and
 * the page says how far (argand_kit_app_scrolled). The scroll moves the camera over the sand behind everything (desert.glsl, a
 * shader that the SDK draws in cells), and at each stop of story.h there are other words under a heading as large as the window
 * lets it be (letters.c). The exhibits and Argand Stage hang in places this program keeps for them: each is a program of its own, which
 * the page runs beside this one (argand_kit_app_screens), so none of them is in this module.
 *
 * Where the page has no graphics processor to draw with, the sky of the terminal's front is behind it all. */
#include "story.h"
#include "front.h"
#include "letters.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern const char front_desert[], front_face[];
extern const unsigned long front_face_bytes;

enum { HIT_SCREEN = HIT_VIEW, HIT_STEP_IN, HIT_MARK, HIT_LANGUAGE, HIT_COPY, HIT_WAY, HIT_ON, HIT_STYLE, HIT_AGAIN, HIT_WHEN };
enum { MAX_SCREENS = 5, LINES = 9, LANGUAGES = 5, WAYS = sizeof ways / sizeof ways[0], BUILD_LINES = sizeof build_lines / sizeof build_lines[0] };
/* The ground moves in every picture, up to 60 of them a second, also where a display shows more. */
static const ArgandTimeUs GROUND_US = 15500;
/* How long a front that goes on by itself stays at a stop. */
static const ArgandTimeUs TOUR_US = 5000000;

/* A line of text on its way in or out, by one of the SDK's text transitions. */
typedef struct Arrival {
    ArgandTextLayout *layout;
    ArgandTextTransition *show, *hide;
    int index, x, y, w;
} Arrival;

/* How the next picture comes over this one. */
typedef enum Cover { NO_COVER, SWEEP, BANDS, IRIS, RAIN, GRAINS, BLINDS, FROM_BELOW, MOUTH, DIAMONDS, SPIRAL, CURTAIN, TILES } Cover;

static struct {
    double at;                              /* where the page is, in windows */
    ArgandKitSpring followed;               /* the same, with the steps of a wheel taken out */
    int stop;
    ArgandTimeUs since;                     /* when it came to it */
    bool played;                            /* the screen that hangs there has the keys, the wheel and the pointer */
    ArgandKitSpring lift, mark[STOPS];
    int hovered;
    int language;                           /* chosen by hand; -1: the scroll goes through them */
    char *code[LANGUAGES];
    ArgandTimeUs copied;
    int copied_of;                          /* what was: see copy */
    ArgandShader *ground[2];                /* the picture behind it all, and the one that takes its place in a passage */
    ArgandGlyphStyle style[2];
    Cover cover;                            /* how the second comes over the first, and how far it has */
    double covered;
    Arrival lines[LINES];
    ArgandTimeUs painted;
    double painted_at;
    int drawn;                              /* chosen of ways_to_draw; 0: as it was made */
    const char *pieces[STOPS];
    int piece_of[STOPS];
    uint32_t parts;                         /* argand_kit_app_parts_version of what is drawn */
    bool tour;                              /* --tour: no page scrolls it (it hangs in a window of the front): it goes on by itself */
    int picked;                             /* the way at the foot that the arrows are on; -1: none */
    int toured;                             /* the stop it has gone to */
    ArgandTimeUs toured_since;
} page;

/* What everything is drawn with: as each part of the page has it, or one way for all of it, the programs that hang here
 * included. */
static const struct { ArgandGlyphStyle style; const char *label; } ways_to_draw[] = {
    {ARGAND_GLYPHS_AS_DRAWN, "default"}, {ARGAND_GLYPHS_CELL, "cells"}, {ARGAND_GLYPHS_HALF_BLOCK, "blocks"}, {ARGAND_GLYPHS_SEXTANT, "sextants"}, {ARGAND_GLYPHS_OCTANT, "octants"},
    {ARGAND_GLYPHS_WEDGE, "wedges"}, {ARGAND_GLYPHS_GLOW, "braille"}, {ARGAND_GLYPHS_SHADES, "alpha"},
};
enum { WAYS_TO_DRAW = sizeof ways_to_draw / sizeof ways_to_draw[0] };

/* ---- from one stop to the next ------------------------------------------ */

/* Every stop stays for a while, and between two of them there is a passage as long as the stop or longer, which the scroll
 * moves forwards and back. No two that follow are alike: how the heading goes and the next one comes, what becomes of
 * what hangs there, what the camera does, and how the next picture takes the place of this one. */
typedef enum Heading { INTO_INK, INTO_HOLE, PAST, FALL, ASIDE, AFAR } Heading;                     /* RISE is FALL, the other way */
typedef enum Camera { GLIDE, DIVE, ECLIPSE, LIGHTS_OUT, SUNSET, FLY, WHIP, CRANE, NORTHERN, LOOK_UP, WAY_OUT } Camera;
typedef enum Away { DOWN, SIDE, OVER } Away;                                                       /* where what hangs there goes to */
typedef struct Passage { float windows; Heading leaves, comes; Away hangs; Camera camera; Cover cover; } Passage;

static const Passage passages[] = {
    {2.2f, INTO_INK, FALL, DOWN, GLIDE, NO_COVER},      /* ARGAND: into a leg of its second A */
    {1.8f, PAST, FALL, OVER, GLIDE, NO_COVER},          /* the five places go up and away, and there is the sun */
    {1.9f, PAST, FALL, DOWN, DIVE, SWEEP},              /* into the sun, across its face, and out again */
    {1.9f, FALL, AFAR, DOWN, ECLIPSE, IRIS},
    {1.6f, ASIDE, ASIDE, DOWN, GLIDE, BANDS},
    {1.8f, FALL, FALL, DOWN, LIGHTS_OUT, IRIS},
    {1.6f, PAST, AFAR, DOWN, GLIDE, RAIN},
    {2.2f, FALL, FALL, DOWN, SUNSET, GRAINS},           /* the sun goes down, and there is the desert */
    {1.7f, FALL, AFAR, DOWN, GLIDE, CURTAIN},           /* the two lines run off, one each way */
    {1.7f, PAST, AFAR, DOWN, FLY, NO_COVER},
    {1.6f, ASIDE, ASIDE, SIDE, WHIP, NO_COVER},
    {1.7f, FALL, FALL, OVER, CRANE, NO_COVER},
    {1.7f, PAST, ASIDE, DOWN, NORTHERN, NO_COVER},
    {1.8f, FALL, FALL, DOWN, LOOK_UP, NO_COVER},
    {2.2f, INTO_HOLE, AFAR, OVER, GLIDE, NO_COVER},     /* through the O of OBLIQUE */
    {1.6f, FALL, PAST, SIDE, GLIDE, BLINDS},
    {1.7f, ASIDE, FALL, OVER, CRANE, NO_COVER},
    {1.7f, AFAR, ASIDE, DOWN, GLIDE, DIAMONDS},
    {1.7f, PAST, FALL, SIDE, LOOK_UP, RAIN},
    {1.8f, FALL, AFAR, DOWN, GLIDE, SPIRAL},
    {1.9f, ASIDE, PAST, OVER, FLY, NO_COVER},
    {1.8f, PAST, FALL, DOWN, GLIDE, IRIS},              /* the passage opens in the middle of the sky */
    {3.0f, PAST, AFAR, DOWN, WAY_OUT, MOUTH},           /* a light at the end of the passage, which comes nearer until it is all there is */
    {2.1f, INTO_INK, FALL, DOWN, GLIDE, NO_COVER},
    {1.6f, ASIDE, ASIDE, SIDE, WHIP, NO_COVER},
    {2.0f, FALL, FALL, OVER, GLIDE, FROM_BELOW},        /* morning */
    {1.7f, FALL, PAST, SIDE, FLY, NO_COVER},
    {1.9f, AFAR, ASIDE, OVER, GLIDE, TILES},            /* and night again */
    {1.8f, FALL, AFAR, SIDE, FLY, NO_COVER},            /* to the page in a window of itself */
    {2.4f, INTO_INK, FALL, DOWN, GLIDE, NO_COVER},
    {1.5f, FALL, ASIDE, DOWN, GLIDE, NO_COVER},         /* the desert stays as it is, and the glass comes up over it */
};
typedef char every_stop_has_a_passage[sizeof passages / sizeof passages[0] == STOPS - 1 ? 1 : -1];

/* ---- where somebody is ------------------------------------------------ */

/* How long a stop stays. */
static double stays(int stop) { return stop ? stops[stop].windows * (stops[stop].kind == STOP_PICTURE ? 0.75 : 0.85) : 0.1; }
/* Where it has come, whole. */
static double begins(int stop)
{
    double at = 0.0;
    for (int i = 0; i < stop; ++i) at += stays(i) + passages[i].windows;
    return at;
}
static double length(void) { return begins(STOPS - 1) + 0.3; }

/* A place on the page: the stop, and the passage on its way out of it (1) or into it (-1) with how far that is, 0 to 1
 * over all of it; the stops change places half-way. */
typedef struct Where { int stop, way; double part; const Passage *passage; } Where;
static Where where_is(double at, bool still)
{
    double from = 0.0;
    for (int i = 0; i + 1 < STOPS; ++i) {
        const double stay = stays(i), over = passages[i].windows;
        if (at < from + stay) return (Where){.stop = i};
        if (at < from + stay + over) {
            const double part = (at - from - stay) / over;
            const bool out = part < 0.5;
            if (still) return (Where){.stop = out ? i : i + 1};
            return (Where){.stop = out ? i : i + 1, .way = out ? 1 : -1, .part = part, .passage = &passages[i]};
        }
        from += stay + over;
    }
    return (Where){.stop = STOPS - 1};
}
/* How far it has gone through the stay, 0 to 1. */
static double through(int stop, double at) { return argand_kit_clamp((at - begins(stop)) / stays(stop), 0.0, 1.0); }
/* Where to bring somebody who asks for a stop. */
static double place_of(int stop) { return stop ? begins(stop) + fmin(0.06, stays(stop) * 0.2) : 0.0; }
/* A part of a passage, by itself from 0 to 1. */
static double span_of(double part, double from, double to) { return argand_kit_clamp((part - from) / (to - from), 0.0, 1.0); }
/* How much of something that goes in a passage and comes in one is there: gone by `gone`, and back from `back` on. */
static double there(const Where *w, double gone, double back)
{
    return !w->way ? 1.0 : w->way > 0 ? 1.0 - argand_kit_smooth(span_of(w->part, 0.0, gone)) : argand_kit_smooth(span_of(w->part, back, 1.0));
}
/* Near enough to its place that what hangs there can be pressed, and played until it is no longer. */
static bool arrived(const Where *w) { return there(w, 0.2, 0.78) >= 0.98; }

/* What draws this page, said under its name and at its end. */
#define BUILT_SPACED "A R G A N D   I S   B U I L T   W I T H   A R G A N D"
#define BUILT_PLAIN "ARGAND IS BUILT WITH ARGAND"

/* Whose it is, with the year it is now. */
static const char *whose(void)
{
    static char text[160];
    const int year = 1970 + (int)((double)time(NULL) / 31556952.0);
    char until[16] = "";
    if (year > 2026) snprintf(until, sizeof until, "\xe2\x80\x93%d", year);
    snprintf(text, sizeof text, "\xc2\xa9 2026%s Damien Heiser and Augment Research Foundry (arf.io), with contributions by D.L.V.", until);
    return text;
}

typedef struct Plan {
    int w, h;
    bool wide;                              /* the words have a side of their own, beside what is shown */
    int x, words_w;                         /* the words */
    LetterLine line[LETTER_LINES];
    int lines;
    double narrow;                          /* the letters' width for their height, by the face's own measure */
    int text_y, text_rows;
    int px, py, pw, ph;                     /* the place for a screen, a page of code, or whatever else is shown */
    /* What stands under the words, each where there is room for it, or 0: something to press, the lines that make what is
     * shown, and more about it; and the first row that is free again. */
    const Sample *sample;
    int press_y, sample_y, more_y, foot;
    int across, high, each;                 /* the panes at the foot of the page: in a row, their rows, and the rows of each way in them */
    int fetched;                            /* and the rows under them that say when the programs are fetched */
} Plan;

/* How much of a text goes into a line of so many columns: the words that fit, and one that fits no line is cut. */
enum { LINE_BYTES = 160 };
static size_t line_of(const char *text, int columns)
{
    size_t n = 0, cut = 0;
    while (text[n] && n < LINE_BYTES - 1 && n < (size_t)columns) { if (text[n] == ' ') cut = n; ++n; }
    return text[n] && text[n] != ' ' && cut ? cut : n;
}
static int rows_of(const char *text, int columns)
{
    int rows = 0;
    while (*text) {
        text += line_of(text, columns);
        while (*text == ' ') ++text;
        ++rows;
    }
    return rows;
}

static const Sample *sample_of(const Stop *stop)
{
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) if (!strcmp(samples[i].of, stop->heading)) return &samples[i];
    return NULL;
}
/* The rows that the lines of a sample take with their title and the edge under them, and the rows of what more there is to say. */
static int sample_rows(const Sample *sample)
{
    int n = 0;
    while (n < SAMPLE_LINES && sample->lines[n]) ++n;
    return n ? n + 2 : 0;
}
static int more_rows(const Sample *sample, int columns) { return 1 + rows_of(sample->text, columns); }

static int count_of(WayFrom from)
{
    int n = 0;
    for (int i = 0; i < WAYS; ++i) n += ways[i].from == from;
    return n;
}

/* Where everything under the words goes, down to a row above the foot of the window. */
static void set_words(Plan *p, const Stop *stop)
{
    const int end = p->h - 3;
    p->text_rows = rows_of(stop->text, p->words_w);
    if (p->text_y + p->text_rows > p->h - 2) { p->text_rows = 0; p->foot = p->h; return; }      /* a window so small shows the picture alone */
    p->sample = sample_of(stop);
    p->foot = p->text_y + p->text_rows;
    const int doors = count_of(FROM_PEOPLE), press = stop->kind == STOP_BUILD ? BUILD_LINES + 2 : stop->kind == STOP_PEOPLE ? p->foot + 1 + doors * 2 + 1 <= end ? doors * 2 + 1 : doors + 2
                                                   : stop->piece && !strcmp(stop->piece, "studio") ? 1 : 0;
    if (press && p->foot + 1 + press <= end) { p->press_y = p->foot + 1; p->foot = p->press_y + press; }
    if (!p->sample) return;
    const int lines = p->x + SAMPLE_COLUMNS + 1 <= p->w ? sample_rows(p->sample) : 0, more = more_rows(p->sample, p->words_w);
    if (lines && p->foot + 1 + lines <= end) { p->sample_y = p->foot + 1; p->foot = p->sample_y + lines; }
    if (p->foot + 1 + more <= end) { p->more_y = p->foot + 1; p->foot = p->more_y + more; }
}

/* The program in every place: so many side by side, and so many rows of them. */
static int places_across(int wide) { return wide >= 84 ? 3 : wide >= 34 ? 2 : 1; }
static int places_down(int wide) { return (count_of(FROM_WHERE) + places_across(wide) - 1) / places_across(wide); }

/* A heading is one line across a wide window, and as many in a narrow one as it has. */
static void set_heading(Plan *p, const char *heading, bool apart)
{
    enum { MOST = sizeof p->line / sizeof p->line[0] };
    for (p->lines = 0; *heading && p->lines < MOST; ) {
        const size_t n = strcspn(heading, p->wide && !apart ? "" : "\n");
        snprintf(p->line[p->lines++].text, sizeof p->line[0].text, "%.*s", (int)n, heading);
        heading += n + (heading[n] == '\n');
    }
    for (char *c = p->line[0].text; *c; ++c) if (*c == '\n') *c = ' ';
}

/* The foot of the page: three panes, side by side or one over another, as airy as there is room for, and under them whose it is. */
static void set_foot(Plan *p, const Stop *stop)
{
    enum { PANES = 3 };
    static const struct { int high, each; } ways_to_fit[] = {{10, 2}, {8, 2}, {7, 2}, {5, 1}, {4, 1}, {3, 1}};
    p->px = p->w >= 120 ? 8 : 2;
    p->pw = p->w - 2 * p->px;
    p->words_w = (int)argand_kit_clamp(p->w - 2 * p->x, 20, 64);
    p->across = p->pw >= 66 ? PANES : 1;
    p->text_rows = rows_of(stop->text, p->words_w);
    const int under = rows_of(whose(), p->pw - 4) + 1, end = p->h - 3;
    p->fetched = argand_kit_app_parts_when() == ARGAND_KIT_PARTS_UNKNOWN ? 0 : p->h >= 40 ? 4 : 2;     /* what is chosen, what that means, and air */
    for (int words = 1; words >= 0; --words) {
        if (!words) p->text_rows = 0;
        for (size_t i = 0; i < sizeof ways_to_fit / sizeof ways_to_fit[0]; ++i) {
            p->high = ways_to_fit[i].high; p->each = ways_to_fit[i].each;
            p->ph = p->high * (PANES / p->across) + 1 + p->fetched + under;
            p->py = end - p->ph;
            if (p->py > (words ? p->text_y + p->text_rows : p->text_y - 2)) return;
        }
    }
}

static Plan plan_for(int w, int h, const Stop *stop)
{
    static const double READS = 4.0, NARROWEST = 0.6;
    /* A window that is low has no rows for the words under what is shown, so they are beside it there too. */
    const bool low = h < 32;
    Plan p = {.w = w, .h = h, .wide = w >= 92 || (low && w >= 72)};
    p.x = p.wide ? w / 22 + 1 : 3;
    const bool tape = stop->kind == STOP_TAPE;
    set_heading(&p, stop->heading, tape);
    double span = 1.0;
    for (int i = 0; i < p.lines; ++i) span = fmax(span, letters_span(p.line[i].text));
    /* A cell is twice as tall as it is wide: so many rows of capitals fill the width, if the window has them to give. */
    const double room = w - 2.0 * p.x - (p.wide ? low ? -2 : 4 : 0), fits = room / span / 2.0, high = (p.wide ? 0.19 : 0.12) * h, most = fmin(fits, high);
    /* Whole rows: its top and its foot are clean lines. Of three rows and fewer an F is a T and an A an X, so where the
     * width gives no more, the letters are narrower for their height, down to six tenths, and up to four rows tall. */
    const double tall = most < READS ? fmin(fmin(fits / NARROWEST, high), READS) : most;
    const double cap = fmax(1.0, tall < READS ? floor(tall * 3.0) / 3.0 : floor(tall));
    p.narrow = tape ? 1.0 : fmin(1.0, fits / cap);
    const int top = p.wide ? (h >= 40 ? 4 : 3) : 3;
    double foot = top;
    for (int i = 0; i < p.lines; ++i) {
        foot = ceil(foot + cap + (i ? 2.0 : 0.0));
        p.line[i].x = p.x; p.line[i].base = foot; p.line[i].cap = cap;
    }
    p.text_y = (int)ceil(foot) + (h >= 40 ? 3 : 2);
    if (stop->kind == STOP_FOOT) { set_foot(&p, stop); return p; }
    if (tape) {
        /* The lines have the window's width and the upper half of it; the words are under them. Each line fits the
         * width, so it can be read whole: as large as that allows, and no larger than a fifth of the height. Where the
         * lines as written do not fit with capitals of three rows, the smallest that reads, the words are wrapped into as
         * many lines as that takes (a narrow window: a word or two a line). */
        enum { MOST = sizeof p.line / sizeof p.line[0] };
        const double SMALLEST = w < 48 || h < (w < 92 ? 44 : 32) ? 2.0 : 3.0;        /* two rows in a window so narrow that no word of eight letters fits with more, and in a low one, or there is no room for the words */
        char lines[MOST][sizeof p.line[0].text];
        int count = 0;
        for (const char *from = stop->heading; *from && count < MOST;) {
            const size_t n = strcspn(from, "\n");
            if (snprintf(lines[count++], sizeof lines[0], "%.*s", (int)n, from) < 0) lines[count - 1][0] = 0;
            from += n + (from[n] == '\n');
        }
        const double room = w - (w < 40 ? 2.0 : 6.0);
        double widest = 1.0;
        for (int i = 0; i < count; ++i) widest = fmax(widest, letters_span(lines[i]));
        if (room / widest / 2.0 < SMALLEST) {
            char words[MOST * sizeof lines[0]];
            size_t used = 0;
            words[0] = 0;
            for (int i = 0; i < count && used < sizeof words; ++i) {
                const int put = snprintf(words + used, sizeof words - used, "%s%s", i ? " " : "", lines[i]);
                used = put < 0 ? sizeof words : fmin(used + (size_t)put, sizeof words);
            }
            const char *word = words;
            count = 0;
            while (*word && count < MOST) {
                char line[sizeof lines[0]] = "";
                while (*word) {
                    const size_t n = strcspn(word, " ");
                    char tried[sizeof lines[0]];
                    const int made = snprintf(tried, sizeof tried, "%s%s%.*s", line, line[0] ? " " : "", (int)n, word);
                    if (made < 0 || (size_t)made >= sizeof tried || (line[0] && count < MOST - 1 && letters_span(tried) * 2.0 * SMALLEST > room)) break;
                    memcpy(line, tried, (size_t)made + 1);
                    word += n;
                    while (*word == ' ') ++word;
                }
                if (!line[0]) break;
                memcpy(lines[count++], line, sizeof line);
            }
            widest = 1.0;
            for (int i = 0; i < count; ++i) widest = fmax(widest, letters_span(lines[i]));
        }
        /* All the lines in a little over half the height, so the words have room under them. */
        const double fits = floor(h * 0.55 / (count * 1.45)), large = fmax(SMALLEST, fmin(floor(fmin(fmin(h * 0.2, w * 0.1), room / widest / 2.0)), fits));
        p.lines = count;
        for (int i = 0; i < p.lines; ++i) {
            p.line[i] = (LetterLine){.x = 0.0, .base = top + 1.0 + floor(h * 0.05) + large + i * fmax(large + 1.0, floor(large * 1.45)), .cap = large, .to = w};
            memcpy(p.line[i].text, lines[i], sizeof p.line[i].text);
        }
        p.words_w = (int)argand_kit_clamp(w - 2 * p.x, 20, 64);
        const int under = (int)p.line[p.lines - 1].base;
        p.text_y = (int)argand_kit_clamp(h - 3 - rows_of(stop->text, p.words_w), under + 2, under + (h >= 40 ? 5 : 3));
        set_words(&p, stop);
        return p;
    }
    if (p.wide) {
        p.words_w = (int)argand_kit_clamp(w * 0.29, 34, 60);
        const double shape = stop->piece && !strcmp(stop->piece, "studio") ? 1.7 : 1.62;
        const int from = p.x + p.words_w + w / 30 + 2, left = w - from - (w >= 120 ? 8 : 3);
        p.py = p.text_y - 1;
        p.ph = (int)fmin(h - p.py - 4.0, left / (2.0 * shape) + 0.5);
        p.pw = (int)fmin(left, stop->piece ? p.ph * 2.0 * shape * 1.12 + 0.5 : left);
        p.px = from + left - p.pw;
        if (stop->kind == STOP_CODE || stop->kind == STOP_AGENTS || stop->kind == STOP_END || stop->kind == STOP_WHERE) p.ph = h - p.py - 4;
    } else {
        p.words_w = w - 2 * p.x;
        p.px = 2;
        p.pw = w - 4;
        p.ph = (int)fmin(h * 0.42, p.pw / (2.0 * 1.05));
        p.py = p.text_y - 1;
        if (stop->kind == STOP_CODE || stop->kind == STOP_AGENTS || stop->kind == STOP_END || stop->kind == STOP_WHERE) p.ph = h / 2;
        if (stop->kind == STOP_BUILD || stop->kind == STOP_PEOPLE) p.ph = (int)fmin(h * 0.32, p.ph);
        /* What is shown gives rows to the words where they need them, as long as it can be seen in what is left: before that
         * the empty rows go, one over it and one under it. */
        const int foot = h - 3, over = p.py + p.ph + 2 + rows_of(stop->text, p.words_w) - foot;
        const int least = stop->kind == STOP_WHERE ? 3 * places_down(p.pw) : 7;
        const bool close = over > 0 && p.ph - over < least && p.ph - over + 2 >= least;
        if (close) { p.py -= 1; p.ph -= over - 2; }
        else if (over > 0) p.ph = p.ph - over >= least ? p.ph - over : (int)fmin(p.ph, h - p.py - 3);
        p.text_y = p.py + p.ph + (close ? 1 : 2);
        if (stop->kind == STOP_PICTURE || stop->kind == STOP_TOP) {
            /* The words stand at the foot of the picture, with as much under them as leaves the picture its room. */
            const Sample *sample = sample_of(stop);
            int rows = rows_of(stop->text, p.words_w);
            if (sample && rows + 1 + sample_rows(sample) <= h * 0.37) rows += 1 + sample_rows(sample);
            if (sample && rows + 1 + more_rows(sample, p.words_w) <= h * 0.37) rows += 1 + more_rows(sample, p.words_w);
            p.text_y = h - 4 - rows;
        }
    }
    set_words(&p, stop);
    return p;
}

/* ---- the ground ------------------------------------------------------- */

static void mix_shots(const Shot *a, const Shot *b, double t, Shot *out)
{
    const float *from = &a->height, *to = &b->height;
    float *mixed = &out->height;
    for (size_t i = 0; i < sizeof(Shot) / sizeof(float); ++i) mixed[i] = (float)(from[i] + (to[i] - from[i]) * t);
}

/* How far the passages before a stop have taken the camera, forwards and to the side, beyond what the shots say. */
static void travelled(int stop, double *on, double *aside)
{
    *on = *aside = 0.0;
    for (int i = 0; i < stop; ++i) {
        *on += passages[i].camera == FLY ? 26.0 : 7.0;
        if (passages[i].camera == WHIP) *aside += 5.0;
    }
}

typedef struct View { Shot shot; float moon[4]; } View;

/* What the camera sees: at a stop its shot, with a little movement all the time; and in a passage the way from one to the
 * next. Where the next picture covers this one (alone), each has its own shot. */
static void views(const Where *w, double at, View out[2])
{
    double on, aside;
    const int from = w->way < 0 ? w->stop - 1 : w->stop;
    travelled(from, &on, &aside);
    View v = {.shot = stops[from].shot};
    if (w->way) {
        const Shot *next = &stops[from + 1].shot;
        const double t = w->part, eased = argand_kit_smooth(t), half = sin(t * 3.14159265);
        const double middle = half * half;                      /* 0 at both ends, 1 half-way */
        const bool unseen = w->passage->leaves == INTO_INK;     /* the window is inside a letter there */
        mix_shots(&stops[from].shot, next, unseen ? (t < 0.5 ? 0.0 : 1.0) : eased, &v.shot);
        Shot *s = &v.shot;
        on += eased * (w->passage->camera == FLY ? 26.0 : 7.0);
        switch (w->passage->camera) {
        case DIVE: s->sun_x *= (float)(1.0 - middle); s->sun_r += (float)(pow(middle, 1.6) * 2.4); break;
        case ECLIPSE: {
            /* It comes from the right, stands before the sun for a while, and goes on to the left. */
            const double x = t < 0.5 ? 1.0 - argand_kit_smooth(span_of(t, 0.04, 0.44)) : -argand_kit_smooth(span_of(t, 0.56, 0.96));
            s->sun_x *= (float)(1.0 - argand_kit_smooth(span_of(t, 0.0, 0.4)) * (1.0 - argand_kit_smooth(span_of(t, 0.6, 1.0))));
            v.moon[0] = s->sun_x + (float)(x * 1.5); v.moon[1] = s->sun_y + (float)(x * 0.16); v.moon[2] = s->sun_r * 1.02f; v.moon[3] = (float)middle;
            s->light *= (float)(1.0 - 0.35 * pow(middle, 3.0));
            break;
        }
        case LIGHTS_OUT: s->light *= (float)(1.0 - 0.96 * pow(middle, 0.7)); s->sun_r *= (float)(1.0 - 0.5 * middle); break;
        case SUNSET:
            /* One movement, all the way: the sun goes down, and the next stop has it where it is then, with its upper edge
             * over the dunes. The camera comes down to the sand sooner than that. */
            s->sand = (float)argand_kit_smooth(span_of(t, 0.05, 0.35));
            s->pitch = stops[from].shot.pitch + (next->pitch - stops[from].shot.pitch) * (float)argand_kit_smooth(span_of(t, 0.0, 0.7));
            break;
        case FLY: s->height += (float)(middle * 1.6); s->pitch -= (float)(middle * 0.05); s->sun_y -= (float)(middle * 0.05); s->light += (float)(middle * 0.35); break;
        case WHIP: aside += eased * 5.0; s->sun_x += (float)(t < 0.5 ? -eased * 4.4 : (1.0 - eased) * 4.4); s->light += (float)(middle * 0.3); break;
        case CRANE: s->height += (float)(middle * 11.0); s->pitch += (float)(middle * 0.42); s->sun_y += (float)(middle * 0.42); s->light += (float)(middle * 0.4); break;
        case NORTHERN: s->curtains += (float)(middle * 1.5); s->light += (float)(middle * 0.4); s->pitch -= (float)(middle * 0.16); s->sun_y -= (float)(middle * 0.16); break;
        case LOOK_UP: s->pitch -= (float)(middle * 0.75); s->sun_y -= (float)(middle * 0.75); s->light += (float)(middle * 0.38); break;
        case WAY_OUT: on += eased * 34.0; break;
        default: break;
        }
        if (unseen && t >= 0.5) {                               /* Out of the letter the camera comes down to its place. */
            const float above = (float)(1.0 - argand_kit_smooth(span_of(t, 0.5, 1.0)));
            s->height += above * 4.0f; s->gone -= above * 16.0f; s->sun_r *= 1.0f + above * 0.8f;
        }
    }
    v.shot.gone += (float)(on + at * 1.6);
    v.shot.yaw += (float)aside;
    out[0] = out[1] = v;
    if (w->way && (w->passage->cover == FROM_BELOW || w->passage->cover == MOUTH || w->passage->cover >= DIAMONDS || ((w->passage->cover == IRIS || w->passage->cover == BLINDS) && w->passage->camera == GLIDE)))
        for (int i = 0; i < 2; ++i) { out[i].shot = stops[from + i].shot; out[i].shot.gone = v.shot.gone; out[i].shot.yaw += (float)aside; }
    /* Who comes out of the dark is dazzled at first. */
    if (w->way && w->passage->cover == MOUTH) out[1].shot.light += (float)(0.8 * (1.0 - argand_kit_smooth(span_of(w->part, 0.1, 0.97))));
}

static void tell(const char *name, int which, const float *values, size_t count)
{
    if (page.ground[which]) (void)argand_shader_set(page.ground[which], (ArgandByteView){name, strlen(name)}, values, count);
}
static void tell_color(const char *name, int which, ArgandRgba c)
{
    const float values[3] = {c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f};
    tell(name, which, values, 3);
}

static double lot(int x, int y)
{
    uint32_t v = (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu;
    v ^= v >> 15; v *= 0x2c1b3c6du; v ^= v >> 12; v *= 0x297a2d39u; v ^= v >> 15;
    return v / 4294967296.0;
}

/* The mouth of the passage: how far a cell is from its middle, as a part of its radius, which grows as what one goes toward
 * does. */
static double from_mouth(double part, ArgandCellPoint at, ArgandCellSize size)
{
    const double aspect = size.columns / (2.0 * size.rows), dx = ((at.x + 0.5) / size.columns - 0.5) * aspect, dy = (at.y + 0.5) / size.rows - 0.5;
    const double turn = atan2(dy, dx), most = hypot(aspect, 1.0) * 0.56;
    const double radius = 0.014 * exp(part * log(most / 0.014)) * (1.0 + 0.035 * sin(turn * 5.0 + part * 9.0) + 0.02 * sin(turn * 11.0 - part * 14.0));
    return hypot(dx, dy) / radius;
}

/* Whether the next picture is in a cell yet. */
static bool is_covered(Cover cover, double part, ArgandCellPoint at, ArgandCellSize size)
{
    if (part <= 0.0 || part >= 1.0) return part >= 1.0;
    const double x = (at.x + 0.5) / size.columns, y = (at.y + 0.5) / size.rows;
    switch (cover) {
    case SWEEP: return (x + y * 0.3) / 1.3 < part;
    case IRIS: {
        const double aspect = size.columns / (2.0 * size.rows), dx = (x - 0.5) * aspect, dy = y - 0.5;
        return sqrt(dx * dx + dy * dy) < part * sqrt(aspect * aspect + 1.0) * 0.52;
    }
    case MOUTH: return from_mouth(part, at, size) < 1.0;
    case RAIN: return y < part * 2.0 - lot(at.x, 0);
    case GRAINS: return lot(at.x, at.y) * 0.5 + (1.0 - y) * 0.5 < part;
    case BLINDS: return x * 14.0 - floor(x * 14.0) < part;
    case DIAMONDS: {                        /* a lattice of them, which grow from the left until they meet */
        const double u = at.x / 12.0 - floor(at.x / 12.0) - 0.5, v = at.y / 6.0 - floor(at.y / 6.0) - 0.5;
        return fabs(u) + fabs(v) < part * 1.9 - x * 0.9;
    }
    case SPIRAL: {
        const double dx = (x - 0.5) * size.columns / (2.0 * size.rows), dy = y - 0.5, turn = atan2(dy, dx) / 6.2831853 + 0.5, far = hypot(dx, dy);
        return turn * 0.55 + (1.0 - argand_kit_clamp(far / 1.15, 0.0, 1.0)) * 0.45 < part || part > 0.99;
    }
    case CURTAIN: return fabs(x - 0.5) * 2.0 < part + 0.02 * sin(y * 19.0);
    case TILES: return lot(at.x / 10, at.y / 5) * 0.6 + x * 0.4 < part;
    case FROM_BELOW: return 1.0 - y < part * 1.16 - 0.08 + 0.05 * sin(x * 7.0 + part * 5.0);
    default: return part >= 0.5;
    }
}

static ArgandResult ground_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)context;
    ArgandShadeSample styled = *sample;
    int which = 0;
    if (page.cover == BANDS && page.covered > 0.0 && page.covered < 1.0) {
        /* The picture is cut into bands, and they slide apart, one up and one down, with the next picture behind each. */
        const int rows = (int)sample->size.rows, band = (int)((sample->position.x + 0.5) / sample->size.columns * 9.0);
        const int slid = (int)lround(argand_kit_smooth(argand_kit_clamp(page.covered * 1.6 - band * 0.075, 0.0, 1.0)) * rows);
        int y = sample->position.y + (band & 1 ? slid : -slid);
        if (y < 0 || y >= rows) { which = 1; y += y < 0 ? rows : -rows; }
        styled.position.y = y;
    } else which = page.covered > 0.0 && is_covered(page.cover, page.covered, sample->position, sample->size);
    styled.glyphs = page.style[which];
    const ArgandResult result = argand_shader_shade(page.ground[which], &styled, out, keep);
    if (result == ARGAND_RESULT_OK && page.cover == MOUTH && page.covered > 0.0 && page.covered < 1.0) {
        /* Its light falls on the walls around it, and lies over what is right behind it. */
        const double away = from_mouth(page.covered, sample->position, sample->size);
        const double lit = away >= 1.0 ? 0.85 * pow(argand_kit_clamp(1.0 - (away - 1.0) / 0.9, 0.0, 1.0), 2.5) : 0.5 * pow(away, 6.0);
        const ArgandRgba light = argand_kit_mix(argand_kit_now()->c, argand_kit_now()->bright, 0.6);
        out->style.foreground = argand_kit_mix(out->style.foreground, light, lit);
        out->style.background = argand_kit_mix(out->style.background, light, lit);
    }
    return result;
}

/* The lines under the word of the first stop: what they say in a window of that size, and on which row each stands. The sun
 * is the picture there, so no line stands before it: where a window is wider than it is high they begin under the word's own
 * edge and the sun stands beside them, and in a high one they are in the middle and it stands under them. */
typedef struct TopLines {
    const char *claim, *runs, *names, *self, *fun;      /* fun: NULL where there is no room for it */
    int first, then, last, columns;                     /* rows, and how wide the longest is */
    bool beside;
    int left;                                           /* of the longest: where all of them begin if the sun is beside them */
} TopLines;

/* How many rows tall the first stop's word is, and in narrow how wide its letters are for that. Whole rows leave up to a quarter of a
 * telephone's width empty: where that is more than a tenth, it is a row taller and its letters are narrower to fit. */
static double top_capitals(int w, int h, double *narrow)
{
    const bool phone = w < 92;
    const double fits = (w - (phone ? 2 : 10)) / letters_span(FRONT_WORD) / 2.0, high = h * 0.40, more = ceil(fits);
    const bool one_more = phone && more <= high && floor(fits) < fits * 0.9;
    if (narrow) *narrow = one_more ? fits / more : 1.0;
    return fmax(1.0, one_more ? more : floor(fmin(fits, high)));
}

/* The columns it takes. */
static double top_across(int w, int h) { double narrow; const double cap = top_capitals(w, h, &narrow); return cap * 2.0 * letters_span(FRONT_WORD) * narrow; }

static TopLines top_lines(int w, int h, int under)
{
    TopLines l = {
        .claim = w >= 70 ? "Interfaces, charts, 3D and shaders in terminal characters" : "Graphics in terminal characters",
        .runs = w >= 60 ? "In a terminal, over SSH, in a window, in a web page" : "Terminal, SSH, window, web page",
        .names = w >= 60 ? "C  \xc2\xb7  Rust  \xc2\xb7  Go  \xc2\xb7  Python  \xc2\xb7  TypeScript" : "C, Rust, Go, Python, TypeScript",
        .self = w >= 64 ? BUILT_SPACED : BUILT_PLAIN,
        .first = under, .then = under + 9 < h - 6 ? under + 3 : under + 2,      /* a row more between them where there is one */
    };
    l.last = l.then + 2;
    if (l.then + 4 < h - 8 && w > 44) { l.fun = "It's fun, seriously. It's seriously fun."; l.last = l.then + 4; }
    const char *all[] = {l.claim, l.runs, l.names, l.self, l.fun};
    for (size_t i = 0; i < sizeof all / sizeof *all; ++i) if (all[i]) l.columns = (int)fmax(l.columns, argand_kit_measure(all[i], 0));
    l.beside = w > 60 && w >= 2 * h;
    l.left = l.beside ? (int)ceil((w - top_across(w, h)) / 2.0) + 1 : (w - l.columns) / 2;
    return l;
}
static int top_column(const TopLines *l, int w, const char *line) { return l->beside ? l->left : (w - argand_kit_measure(line, 0)) / 2; }

/* Where the sun stands there, all of it clear of the lines. */
static void top_sun(const TopLines *l, int w, int h, Shot *shot)
{
    enum { CLEAR = 4 };                                         /* columns between them, for the light around it */
    const double high = 2.0 * h;                                /* a window's height, in columns: what the shot is measured in */
    if (l->beside) {
        const double from = l->left + l->columns + CLEAR;
        double middle = fmax(w * 0.71, from + shot->sun_r * high);
        /* In a narrow one it goes over the edge of the window, to its middle at most. */
        if (middle > w - 1.0) middle = w - 1.0;
        shot->sun_r = (float)fmin(shot->sun_r, (middle - from) / high);
        shot->sun_x = (float)((middle - w * 0.5) / high);
    } else {
        const double top = 0.5 - (l->last + 2.0) / h;           /* as high as its upper edge may come */
        shot->sun_y = (float)fmin(shot->sun_y, top - shot->sun_r);
    }
}

/* How much of them is there: they come after the word is written, and go with the scroll. */
static double top_said(const ArgandKitInk *ink, const Where *where)
{
    return (ink->still ? 1.0 : argand_kit_smooth(argand_kit_clamp((ink->t - 1.9) / 0.9, 0.0, 1.0))) * there(where, 0.14, 1.0);
}

static ArgandResult paint_ground(const ArgandKitInk *ink, const Plan *p, const Where *where, double at, int under)
{
    const ArgandKitStory *s = argand_kit_now();
    const Stop *here = &stops[where->stop];
    View seen[2];
    views(where, at, seen);
    const double aspect = (double)p->w / (2.0 * p->h);
    const double rows = fmax(9.0, p->foot - p->text_y);
    float hem[] = {0.0f, 0.0f}, quiet[] = {(float)((p->x + p->words_w * 0.5) / p->w), (float)((p->text_y + rows * 0.5 - 0.5) / p->h), (float)(p->words_w * 0.54 / p->w), (float)((rows * 0.5 + 1.2) / p->h)};
    float hushed = (float)(there(where, 0.22, 0.74) * (here->kind == STOP_PICTURE ? 0.7 : 0.8));
    const TopLines l = top_lines(p->w, p->h, under);
    if (!where->stop) {                                         /* Quiet just where they are, and nothing of it a few cells away. */
        quiet[0] = (float)((l.left + l.columns * 0.5) / p->w); quiet[1] = (float)((l.first + l.last + 1) * 0.5 / p->h);
        quiet[2] = (float)(l.columns * 0.5 / p->w); quiet[3] = (float)((l.last + 1 - l.first) * 0.5 / p->h);
        hem[0] = 3.0f / (float)p->w; hem[1] = 2.0f / (float)p->h;
        hushed = (float)(top_said(ink, where) * 0.3);
    }
    for (int i = 0; i < 2; ++i) {
        Shot shot = seen[i].shot;
        float shift = shot.sun_x;
        /* What is to the side of the words stays there in a window of any shape, and goes above them where there is no side. */
        shot.sun_x *= (float)(aspect / 1.65);
        if (!p->wide) {
            if (fabs(shot.sun_x) > 0.05) { shot.sun_x *= 0.35f; shot.sun_y += 0.02f; }
            shot.sun_r *= (float)argand_kit_clamp(aspect * 1.2, 0.4, 1.0);
        }
        if (!where->stop) top_sun(&l, p->w, p->h, &shot);
        shift = shot.sun_x - shift;
        tell_color("ink", i, s->ink); tell_color("hot", i, s->c); tell_color("red", i, s->a);
        tell_color("pink", i, s->d); tell_color("purple", i, s->b); tell_color("violet", i, s->e);
        const float camera[] = {shot.height, shot.pitch, shot.yaw, shot.gone}, sun[] = {shot.sun_x, shot.sun_y, shot.sun_r, shot.sun_face},
                    mood[] = {shot.sand, shot.curtains, shot.passage, shot.light}, moon[] = {seen[i].moon[0] + shift, seen[i].moon[1], seen[i].moon[2] > 0.0f ? shot.sun_r * 1.02f : 0.0f, seen[i].moon[3]};
        tell("camera", i, camera, 4); tell("sun", i, sun, 4); tell("mood", i, mood, 4); tell("moon", i, moon, 4);
        tell("quiet", i, quiet, 4);
        tell("hem", i, hem, 2);
        tell("hush", i, &hushed, 1);
    }
    return argand_paint_shade(ink->paint, (ArgandCellRect){{ink->ox, ink->oy}, {(uint32_t)p->w, (uint32_t)p->h}}, ground_shade, NULL);
}

/* ---- words ------------------------------------------------------------ */

/* Text in as many lines as it takes, each a moment after the one above. Returns the rows it took. */
static int prose(const ArgandKitInk *ink, int x, int y, int w, const char *text, ArgandRgba color, double age)
{
    int rows = 0;
    while (*text) {
        char line[LINE_BYTES];
        const size_t n = line_of(text, w);
        memcpy(line, text, n);
        line[n] = 0;
        const double shown = ink->still ? 1.0 : argand_kit_smooth(argand_kit_clamp((age - rows * 0.06) / 0.35, 0.0, 1.0));
        if (shown > 0.0) argand_kit_text(ink, x, y + rows, line, argand_kit_alpha(color, shown));
        text += n;
        while (*text == ' ') ++text;
        ++rows;
    }
    return rows;
}

/* Something to press: lit as the doors are. */
static void press(Front *front, const ArgandKitInk *ink, int x, int y, const char *label, int id, int data, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    const bool over = front->hover_id == id && front->hover_data == data;
    const int n = argand_kit_measure(label, 0);
    if (shown > 0.5) argand_kit_clear(ink, x, y, n + 4, 1, over ? s->c : s->raised);
    argand_kit_text(ink, x + 2, y, label, argand_kit_alpha(over ? s->ink : s->bright, shown));
    argand_kit_hits_add(&front->hits, ink, x, y, n + 4, 1, id, data);
}

/* ---- the lines that arrive --------------------------------------------- */

static void forget(Arrival *a)
{
    argand_text_transition_destroy(a->show);
    argand_text_transition_destroy(a->hide);
    argand_text_layout_destroy(a->layout);
    *a = (Arrival){.index = -1};
}

typedef struct Spoken { const char *transition, *text; } Spoken;
static const Spoken spoken[] = {
    {"departure-board", "PLATFORM 2   THE NIGHT TRAIN"}, {"cipher-resolve", "Key accepted"}, {"constellation-type", "Found 12 peers"},
    {"elastic-type", "3 changes restored"}, {"ash-type", "Deleted 14 temporary files"}, {"prism-weave", "Merged 2 branches"},
    {"gravity-loom", "Upload finished, 2.4 MB"}, {"curtain-type", "Doors open at 19:30"}, {"ink-tide", "Draft saved at 23:41"},
    {"satellite-type", "Link up, 48 ms"}, {"orbital-type", "Retry in 8 seconds"}, {"zipper-type", "Archive unpacked"},
    {"comet-stitch", "Index rebuilt"}, {"folded-type", "1 unread message"}, {"skyfall-type", "Rain from 16:00"},
    {"iris-type", "Camera ready"}, {"glyph-rain", "Falling back to IPv4"}, {"scanline-type", "Reading sector 1024"},
};
enum { SPOKEN = sizeof spoken / sizeof spoken[0] };

/* One line: it arrives, stays, and leaves by the way it came, and then the next that is not shown elsewhere has its place. */
static void arrival(Front *front, ArgandKitInk *ink, int slot, int x, int y, int w, double age)
{
    (void)front;
    static const double EACH = 6.4, LEAVES = 5.0;
    const ArgandKitStory *s = argand_kit_now();
    Arrival *a = &page.lines[slot];
    const double own = age - slot * 0.22;
    if (own < 0.0) return;
    const int turn = ink->still ? 0 : (int)(own / EACH), index = (slot + turn * LINES) % SPOKEN;
    const double local = ink->still ? EACH * 0.6 : fmod(own, EACH);
    const ArgandByteView text = {spoken[index].text, strlen(spoken[index].text)};
    const int columns = argand_kit_measure(spoken[index].text, 0);
    if (columns > w) return;
    if (!a->layout || a->index != index || a->x != x || a->y != y || a->w != w) {
        forget(a);
        const ArgandTextLayoutOptions lo = {
            .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
            .bounds = {.columns = {.min = 0, .max = (uint32_t)columns, .bounded = true}, .rows = {.min = 0, .max = 1, .bounded = true}},
            .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 8};
        ArgandTextTransitionOptions o = {.position = {ink->ox + x, ink->oy + y}, .width = (uint32_t)columns,
                                         .screen = {(uint32_t)argand_kit_w(ink), (uint32_t)argand_kit_h(ink)}, .ink = s->bright};
        const uint32_t seed = 2030u + (uint32_t)index;
        ArgandResult made = argand_text_layout_create_borrowed(NULL, text, &lo, &a->layout);
        if (made == ARGAND_RESULT_OK) made = argand_text_transition_create(NULL, spoken[index].transition, seed, text, &o, &a->show);
        o.hide = true;
        if (made == ARGAND_RESULT_OK) made = argand_text_transition_create(NULL, spoken[index].transition, seed, text, &o, &a->hide);
        if (made != ARGAND_RESULT_OK) { forget(a); return; }
        a->index = index; a->x = x; a->y = y; a->w = w;
    }
    const bool leaving = !ink->still && local >= LEAVES;
    ArgandTextEffect effect;
    if (argand_text_transition_effect(leaving ? a->hide : a->show, &effect) != ARGAND_RESULT_OK) return;
    const ArgandTextPaintOptions paint = {.base = {.color = {.foreground = s->bright, .background = {0}}},
                                          .elapsed_us = (ArgandTimeUs)((leaving ? local - LEAVES : local) * 1e6),
                                          .motion = ink->still ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL};
    (void)argand_paint_text_effect(ink->paint, (ArgandCellPoint){ink->ox + x, ink->oy + y}, a->layout, &paint, &effect);
    const double shown = ink->still ? 1.0 : argand_kit_smooth(argand_kit_clamp(local / 0.8, 0.0, 1.0)) * (1.0 - argand_kit_smooth(argand_kit_clamp((local - LEAVES) / 0.9, 0.0, 1.0)));
    argand_kit_text(ink, x, y + 1, spoken[index].transition, argand_kit_alpha(s->dim, shown));
}

/* ---- the code in five languages ---------------------------------------- */

static const struct { const char *label, *file; } languages[LANGUAGES] = {
    {"C", "/code/c"}, {"Rust", "/code/rs"}, {"Go", "/code/go"}, {"Python", "/code/py"}, {"TypeScript", "/code/ts"},
};

static int language_now(double at)
{
    return page.language >= 0 ? page.language : (int)argand_kit_clamp(through(page.stop, at) * 1.12 * LANGUAGES, 0, LANGUAGES - 1);
}

/* Whether what is copied by this name (copy) was, a moment ago. */
static bool was_copied(int what, ArgandTimeUs now) { return page.copied && page.copied_of == what && now - page.copied < 1600000; }

static void panel(const ArgandKitInk *ink, const Plan *p, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    const double t = ink->still ? 0.1 : fmod(ink->t * 0.05, 1.0);
    if (shown < 1.0) argand_kit_glass(ink, p->px, p->py, p->pw, p->ph, s->deep, 0.97 * shown);
    else argand_kit_clear(ink, p->px, p->py, p->pw, p->ph, s->deep);
    if (shown > 0.6) argand_kit_frame(ink, p->px, p->py, p->pw, p->ph, &(ArgandKitFrame){.line = argand_kit_alpha(s->c, 0.7), .line_to = argand_kit_alpha(s->b, 0.7), .sheen = s->bright, .sheen_at = t, .sheen_width = 0.1});
}

static void code(Front *front, const ArgandKitInk *ink, const Plan *p, double at, double age)
{
    const ArgandKitStory *s = argand_kit_now();
    const double shown = ink->still ? 1.0 : argand_kit_smooth(argand_kit_clamp(age / 0.4, 0.0, 1.0));
    const int chosen = language_now(at);
    panel(ink, p, shown);
    if (shown < 1.0) return;
    int x = p->px + 2;
    for (int i = 0; i < LANGUAGES; ++i) {
        const int n = argand_kit_measure(languages[i].label, 0);
        const bool over = front->hover_id == HIT_LANGUAGE && front->hover_data == i;
        if (x + n + 2 > p->px + p->pw - 1) break;
        if (i == chosen) argand_kit_fill(ink, x, p->py + 1, n + 2, 1, s->c);
        argand_kit_text(ink, x + 1, p->py + 1, languages[i].label, i == chosen ? s->ink : over ? s->bright : s->text);
        argand_kit_hits_add(&front->hits, ink, x, p->py + 1, n + 2, 1, HIT_LANGUAGE, i);
        x += n + 3;
    }
    const bool told = was_copied(1, ink->now);
    const char *copy = told ? "copied" : "copy";
    const int cx = p->px + p->pw - 2 - argand_kit_measure(copy, 0);
    if (cx > x) {
        argand_kit_text(ink, cx, p->py + 1, copy, told ? s->good : front->hover_id == HIT_COPY ? s->bright : s->dim);
        argand_kit_hits_add(&front->hits, ink, cx - 1, p->py + 1, argand_kit_measure(copy, 0) + 2, 1, HIT_COPY, 1);
    }
    const char *text = page.code[chosen];
    if (!text) { (void)prose(ink, p->px + 2, p->py + 3, p->pw - 4, "The code is in apps/exhibits/signal.", s->dim, 1.0); return; }
    const int rows = p->ph - 4;
    for (int row = 0; row < rows && *text; ++row) {
        const size_t n = strcspn(text, "\n");
        /* The lines come in one after another, from the top. */
        argand_kit_code(ink, p->px + 2, p->py + 3 + row, text, n, p->pw - 4);
        text += n;
        if (*text) ++text;
    }
}

/* The three commands, under the words: a press copies them. */
static void commands(Front *front, const ArgandKitInk *ink, int x, int y, int w, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    if (shown < 1.0) argand_kit_glass(ink, x, y, w, BUILD_LINES + 2, s->deep, 0.97 * shown);
    else argand_kit_clear(ink, x, y, w, BUILD_LINES + 2, s->deep);
    for (int i = 0; i < BUILD_LINES; ++i) {
        const ArgandKitType line = {.fg = argand_kit_alpha(i + 1 == BUILD_LINES ? s->bright : s->text, shown), .max = w - 5};
        argand_kit_text(ink, x + 1, y + 1 + i, "$", argand_kit_alpha(s->c, shown));
        argand_kit_type(ink, x + 3, y + 1 + i, build_lines[i], &line);
    }
    const bool told = was_copied(0, ink->now);
    const char *copy = told ? "copied" : "copy";
    argand_kit_text(ink, x + w - 1 - argand_kit_measure(copy, 0), y + BUILD_LINES, copy, argand_kit_alpha(told ? s->good : front->hover_id == HIT_COPY ? s->bright : s->dim, shown));
    argand_kit_hits_add(&front->hits, ink, x, y, w, BUILD_LINES + 2, HIT_COPY, 0);
}

/* The lines that make what the stop shows: what they are written in, and the lines as they run. A press copies them. */
static void sample(Front *front, const ArgandKitInk *ink, const Plan *p, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    const int x = p->x - 1, y = p->sample_y, w = (int)fmax(p->words_w, SAMPLE_COLUMNS) + 2, rows = sample_rows(p->sample);
    argand_kit_glass(ink, x, y, w, rows, s->deep, 0.94 * shown);
    if (shown < 0.6) return;
    const bool told = was_copied(2, ink->now);
    const char *copy = told ? "copied" : "copy";
    argand_kit_text(ink, x + 1, y, p->sample->made, s->dim);
    argand_kit_text(ink, x + w - 1 - argand_kit_measure(copy, 0), y, copy, told ? s->good : front->hover_id == HIT_COPY ? s->bright : s->dim);
    for (int i = 0; i < rows - 2; ++i) argand_kit_code(ink, x + 1, y + 1 + i, p->sample->lines[i], strlen(p->sample->lines[i]), w - 2);
    argand_kit_hits_add(&front->hits, ink, x, y, w, rows, HIT_COPY, 2);
}

/* Places to go to, a row each: its name, and what it is where there is room. Returns the rows they took. */
static int places(Front *front, const ArgandKitInk *ink, WayFrom from, int x, int y, int w, int each, int names, int most, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    int row = 0, longest = 0;                   /* each with its line, or none */
    for (int i = 0; i < WAYS; ++i) if (ways[i].from == from) longest = (int)fmax(longest, argand_kit_measure(ways[i].line, 0));
    for (int i = 0; i < WAYS; ++i) {
        if (ways[i].from != from || row * each >= most) continue;
        const bool over = front->hover_id == HIT_WAY && front->hover_data == i;
        const int at = y + row++ * each;
        if (over) argand_kit_fill(ink, x, at, w, 1, s->raised);
        argand_kit_text(ink, x + 1, at, ways[i].label, argand_kit_alpha(over ? s->bright : s->c, shown));
        const ArgandKitType line = {.fg = argand_kit_alpha(over ? s->bright : s->text, shown), .max = w - names - 4};
        if (w - names - 4 >= longest) argand_kit_type(ink, x + names, at, ways[i].line, &line);
        argand_kit_text(ink, x + w - 2, at, "\xe2\x86\x92", argand_kit_alpha(over ? s->bright : s->dim, shown));
        argand_kit_hits_add(&front->hits, ink, x, at, w, 1, HIT_WAY, i);
    }
    return row * each;
}

static void agents(Front *front, const ArgandKitInk *ink, const Plan *place)
{
    const ArgandKitStory *s = argand_kit_now();
    Plan p = *place;
    const int skills = count_of(FROM_SKILLS), guides = count_of(FROM_GUIDES), airy = 2 * (skills + guides) + 7, plain = skills + guides + 9;
    const int each = p.ph >= airy ? 2 : 1, gap = p.ph >= plain ? 1 : 0;         /* a small window has no empty rows */
    const bool both = p.ph >= skills + guides + 4;                              /* and a low one has the skills alone */
    p.ph = (int)fmin(p.ph, each == 2 ? airy : gap ? plain : both ? skills + guides + 4 : fmin(p.ph, skills + 3));
    panel(ink, &p, 1.0);
    const ArgandKitType title = {.fg = s->bright, .spacing = 1};
    int y = p.py + 1 + gap;
    argand_kit_type(ink, p.px + 3, y, "SKILLS", &title);
    y += 1 + gap;
    y += places(front, ink, FROM_SKILLS, p.px + 2, y, p.pw - 4, each, 23, p.py + p.ph - 1 - y, 1.0) + (each == 2 ? 0 : gap);
    if (!both) return;
    argand_kit_type(ink, p.px + 3, y, "GUIDES", &title);
    y += 1 + gap;
    (void)places(front, ink, FROM_GUIDES, p.px + 2, y, p.pw - 4, each, 23, p.py + p.ph - 1 - y, 1.0);
}

/* Where it ends: six doors, as large as there is room for. */
static void last(Front *front, const ArgandKitInk *ink, const Plan *p)
{
    const ArgandKitStory *s = argand_kit_now();
    const int doors = count_of(FROM_END), across = p->pw >= 72 ? 2 : 1, down = (doors + across - 1) / across, gap = across == 2 ? 2 : 0;
    const int high = (int)argand_kit_clamp((p->ph - 1) / down, 1, 7), wide = (p->pw - gap) / across;
    int n = 0;
    for (int i = 0; i < WAYS; ++i) {
        if (ways[i].from != FROM_END) continue;
        const int x = p->px + n % across * (wide + gap), y = p->py + n / across * high, rows = high > 3 ? high - 1 : high;
        const bool over = front->hover_id == HIT_WAY && front->hover_data == i;
        const ArgandRgba tint = argand_kit_mix(s->c, s->b, (double)n / (doors - 1));
        ++n;
        argand_kit_clear(ink, x, y, wide, rows, over ? s->raised : s->deep);
        const int middle = y + (rows - (rows >= 4 ? 2 : 1)) / 2;
        if (rows >= 3) argand_kit_frame(ink, x, y, wide, rows, &(ArgandKitFrame){.line = over ? s->bright : argand_kit_alpha(tint, 0.75), .line_to = over ? tint : argand_kit_alpha(s->a, 0.6), .sheen = s->bright, .sheen_at = ink->still ? 0.1 : fmod(ink->t * 0.06 + n * 0.17, 1.0), .sheen_width = 0.08});
        const ArgandKitType name = {.fg = over ? s->bright : tint, .fg_to = over ? tint : s->bright, .gradient = true, .spacing = wide >= 34 && rows >= 4 ? 1 : 0};
        argand_kit_type(ink, x + 3, middle, ways[i].label, &name);
        const ArgandKitType line = {.fg = s->text, .max = wide - 6};
        if (rows >= 4) argand_kit_type(ink, x + 3, middle + 1, ways[i].line, &line);
        else if (wide > 20 + argand_kit_measure(ways[i].line, 0)) argand_kit_type(ink, x + 18, middle, ways[i].line, &line);
        argand_kit_text(ink, x + wide - 4, middle, "\xe2\x86\x92", over ? s->bright : s->dim);
        argand_kit_hits_add(&front->hits, ink, x, y, wide, rows, HIT_WAY, i);
    }
}

/* The small program of the stop that says where it runs: a clock, a wave and how far it is, laid out for the room it gets.
 * It knows the time and nothing of the place it is in. */
static void small_program(const ArgandKitInk *ink, int x, int y, int w, int h)
{
    static const char *const eighths[] = {" ", "\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84", "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87", "\xe2\x96\x88"};
    const ArgandKitStory *s = argand_kit_now();
    const double t = ink->still ? 8.4 : ink->t, part = fmod(t / 12.0, 1.0);
    char clock[16];
    if (h < 1 || w < 8) return;
    snprintf(clock, sizeof clock, "%02d:%04.1f", (int)(t / 60.0) % 100, fmod(floor(t * 10.0) / 10.0, 60.0));
    argand_kit_text(ink, x, y, "tide", s->bright);
    argand_kit_text(ink, x + w - argand_kit_measure(clock, 0), y, clock, s->c);
    const int rows = h > 2 ? h - 2 : h - 1;
    for (int i = 0; i < w && rows > 0; ++i) {
        const double high = (0.5 + 0.30 * sin(i * 0.42 - t * 2.2) + 0.16 * sin(i * 0.17 + t * 1.3)) * rows * 8.0;
        const ArgandRgba color = argand_kit_mix(s->b, s->bright, 0.1 + 0.7 * i / (w - 1));
        for (int row = 0; row < rows; ++row) {
            const int fill = (int)argand_kit_clamp(high - (rows - 1 - row) * 8.0, 0.0, 8.0);
            if (fill) argand_kit_glyph(ink, x + i, y + 1 + row, eighths[fill], color, (ArgandRgba){0});
        }
    }
    if (h > 2) argand_kit_bar(ink, x, y + h - 1, w, part, s->a, s->raised);
}

/* The rows of each of them. */
static int rows_each(const Plan *p)
{
    const int down = places_down(p->pw);
    return (p->ph + (p->ph / down >= 6 ? 1 : 0)) / down;
}

/* One program at one moment in every place there is a host for, each with what is around it there. */
static void everywhere(Front *front, const ArgandKitInk *ink, const Plan *p)
{
    const ArgandKitStory *s = argand_kit_now();
    const int places = count_of(FROM_WHERE), across = places_across(p->pw), down = places_down(p->pw), gap = p->pw >= 60 ? 2 : 1;
    const int high = rows_each(p);
    if (high < 3) return;
    const bool apart = high >= 6;                       /* with a row between them */
    int n = 0;
    for (int i = 0; i < WAYS; ++i) {
        if (ways[i].from != FROM_WHERE) continue;
        const int row = n / across, in_row = row == down - 1 ? places - row * across : across, wide = (p->pw - gap * (in_row - 1)) / in_row;
        const int x = p->px + n % across * (wide + gap), rows = high - (apart ? 1 : 0);
        int y = p->py + row * high;
        const bool over = front->hover_id == HIT_WAY && front->hover_data == i;
        const ArgandRgba name = over ? s->bright : argand_kit_mix(s->c, s->b, (double)n / (places - 1));
        argand_kit_clear(ink, x, y, wide, rows, s->deep);
        argand_kit_hits_add(&front->hits, ink, x, y, wide, rows, HIT_WAY, i);
        /* What it is called, and which host does it. */
        argand_kit_fill(ink, x, y, wide, 1, over ? s->raised : s->ink);
        const int said = argand_kit_type(ink, x + 1, y, ways[i].label, &(ArgandKitType){.fg = name, .max = wide - 2});
        const int more = argand_kit_measure(ways[i].line, 0);
        if (said + more + 5 <= wide) argand_kit_text(ink, x + wide - 1 - more, y, ways[i].line, over ? s->bright : s->dim);
        ++y;
        /* What is around it there. */
        const int inner = wide - 2;
        const ArgandKitType plain = {.fg = s->text, .max = inner};
        switch (n) {
        case 0: argand_kit_type(ink, x + 1, y, "$ yourprogram", &plain); break;
        case 1: argand_kit_type(ink, x + 1, y, inner >= 25 ? "$ ssh -t host yourprogram" : "$ ssh -t host \xe2\x80\xa6", &plain); break;
        case 2:
            argand_kit_fill(ink, x, y, wide, 1, s->raised);
            argand_kit_text(ink, x + 1, y, "\xe2\x80\xb9 \xe2\x80\xba", s->text);
            argand_kit_fill(ink, x + 5, y, wide - 6, 1, s->ink);
            argand_kit_type(ink, x + 6, y, "localhost:8080", &(ArgandKitType){.fg = s->text, .max = wide - 8});
            break;
        case 3:
            argand_kit_fill(ink, x, y, wide, 1, s->raised);
            argand_kit_type(ink, x + 3, y, "yourprogram", &(ArgandKitType){.fg = s->bright, .max = wide - 6, .align = ARGAND_KIT_CENTER});
            argand_kit_text(ink, x + wide - 2, y, "\xc3\x97", s->text);
            break;
        default:
            argand_kit_fill(ink, x, y, wide, 1, s->raised);
            argand_kit_fill(ink, x, y, (int)fmin(15, wide), 1, s->deep);
            argand_kit_type(ink, x + 1, y, "yourprogram \xc3\x97", &plain);
            if (wide >= 28) argand_kit_text(ink, x + 16, y, "+", s->text);
            if (wide >= 28) argand_kit_text(ink, x + wide - 7, y, "- \xe2\x96\xa1 \xc3\x97", s->text);
            break;
        }
        const int room = rows - 2, air = room >= 6 ? 1 : 0;
        small_program(ink, x + 1, y + 1 + air, inner, room - 2 * air);
        ++n;
    }
}

/* A row that says what is chosen and among what, at x of y: all beside each other where the room is enough, or else one between
 * two arrows. The one between them is as wide for each, so that the arrows stay under the finger: a press on it or on the
 * right one takes the next, on the left one the one before. Those two say one before and one after, not which
 * one that is, so that Tab stays on them when it changes. high: the rows of its places, 44 pixels for a finger. */
typedef struct Choices { const char *says; const char *const *labels; int count, chosen, hit; } Choices;

static int one_before(const Choices *c) { return c->count; }
static int one_after(const Choices *c) { return c->count + 1; }
/* Which one a press on such a place takes. */
static int choice_of(int data, int chosen, int count) { return data < count ? data : (chosen + (data == count ? count - 1 : 1)) % count; }

static int choices_wide(const Choices *c, bool *whole, int room)
{
    const int before = argand_kit_measure(c->says, 0) + 1;
    int all = before, widest = 0;
    for (int i = 0; i < c->count; ++i) {
        const int n = argand_kit_measure(c->labels[i], 0);
        all += n + 3; widest = n > widest ? n : widest;
    }
    *whole = all <= room;
    return *whole ? all : before + widest + 6;
}

static void choices(Front *front, const ArgandKitInk *ink, const Choices *c, int x, int y, int room, int high)
{
    const ArgandKitStory *s = argand_kit_now();
    bool whole;
    const int all = choices_wide(c, &whole, room), end = x + all;
    argand_kit_text(ink, x, y, c->says, s->dim);
    x += argand_kit_measure(c->says, 0) + 1;
    if (!whole) {
        const int field = end - x, back = one_before(c), next = one_after(c);
        const bool over = front->hover_id == c->hit;
        const char *label = c->labels[c->chosen];
        argand_kit_clear(ink, x, y, field, 1, s->c);
        argand_kit_text(ink, x + 1, y, "\xe2\x80\xb9", over && front->hover_data == back ? s->bright : s->ink);
        argand_kit_text(ink, x + (field - argand_kit_measure(label, 0)) / 2, y, label, s->ink);
        argand_kit_text(ink, x + field - 2, y, "\xe2\x80\xba", over && front->hover_data == next ? s->bright : s->ink);
        argand_kit_hits_add(&front->hits, ink, x - 3, y + 2 - high, 7, high, c->hit, back);
        argand_kit_hits_add(&front->hits, ink, x + 4, y + 2 - high, field - 2, high, c->hit, next);
        return;
    }
    for (int i = 0; i < c->count; ++i) {
        const bool is = i == c->chosen, over = front->hover_id == c->hit && front->hover_data == i;
        const int n = argand_kit_measure(c->labels[i], 0);
        if (is) argand_kit_clear(ink, x, y, n + 2, 1, s->c);
        else if (over) argand_kit_clear(ink, x, y, n + 2, 1, s->raised);
        argand_kit_text(ink, x + 1, y, c->labels[i], is ? s->ink : over ? s->bright : s->text);
        argand_kit_hits_add(&front->hits, ink, x, y - 1, n + 3, 3, c->hit, i);
        x += n + 3;
    }
}

/* When the programs that hang here are fetched: the visitor's choice, which the page keeps. */
static const char *const whens[] = {"early", "when reached", "only when asked"};
static const char *const whens_mean[] = {"While you read, to be there when you come.", "Each one when you come to its place.", "Nothing of one before you ask for it."};
enum { WHENS = sizeof whens / sizeof whens[0] };
static int when_now(void) { return (int)argand_kit_app_parts_when() - ARGAND_KIT_PARTS_EARLY; }      /* -1: nothing is fetched here */
static void load_when(int when) { argand_kit_app_parts_when_choose((ArgandKitPartsWhen)((when + WHENS) % WHENS + ARGAND_KIT_PARTS_EARLY)); }

/* The foot of the page: a sheet of glass over the desert from one side of the window to the other, and on it three panes,
 * each tinted with a colour of its own. They lie over each other at the edges, where both tints are seen. */
static void foot(Front *front, const ArgandKitInk *ink, const Plan *p)
{
    static const struct { WayFrom from; const char *title; } panes[] = {{FROM_SITE, "PLAY"}, {FROM_BOOKS, "READ"}, {FROM_SOURCE, "TAKE"}};
    enum { PANES = sizeof panes / sizeof panes[0] };
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba tints[PANES] = {s->a, s->b, s->c};
    const int w = argand_kit_w(ink), wide = p->across == 1 ? p->pw : (p->pw + 2 * (PANES - 1)) / PANES;
    argand_kit_glass(ink, 0, p->py - 1, w, p->ph + 1, s->deep, 0.62);
    for (int i = 0; i < PANES; ++i) {
        const int x = p->px + (p->across == 1 ? 0 : i * (wide - 2)), y = p->py + (p->across == 1 ? i * p->high : 0), rows = p->high - (p->across == 1 && (p->high == 10 || p->high == 8 || p->high == 5) ? 1 : 0);
        argand_kit_glass(ink, x, y, wide, rows, tints[i], 0.20);
    }
    for (int i = 0; i < PANES; ++i) {
        const int x = p->px + (p->across == 1 ? 0 : i * (wide - 2)), top = p->py + (p->across == 1 ? i * p->high : 0);
        const bool titled = p->high > 3;
        int y = top + (p->high >= 10 ? 1 : 0);
        if (titled) {
            const ArgandKitType title = {.fg = s->bright, .fg_to = argand_kit_mix(tints[i], s->bright, 0.5), .gradient = true, .spacing = 1};
            argand_kit_type(ink, x + 3, y, panes[i].title, &title);
            y += p->high >= 10 ? 2 : 1;
        }
        for (int j = 0; j < WAYS; ++j) {
            if (ways[j].from != panes[i].from) continue;
            const bool over = page.picked == j || (front->hover_id == HIT_WAY && front->hover_data == j);
            const int inner = wide - 4;
            if (over) argand_kit_clear(ink, x + 2, y, inner, p->each, s->raised);
            argand_kit_text(ink, x + 3, y, ways[j].label, s->bright);
            const int line = argand_kit_measure(ways[j].line, 0);
            if (p->each == 2) argand_kit_text(ink, x + 3, y + 1, ways[j].line, s->text);
            else if (18 + line + 3 <= inner) argand_kit_text(ink, x + 18, y, ways[j].line, over ? s->bright : s->text);
            argand_kit_text(ink, x + wide - 4, y, "\xe2\x86\x92", over ? s->bright : s->text);
            argand_kit_hits_add(&front->hits, ink, x + 2, y, inner, p->each, HIT_WAY, j);
            if (page.picked == j) argand_kit_hits_chosen(&front->hits, ink);
            y += p->each;
        }
    }
    const int room = p->pw - 4, y = p->py + p->ph - rows_of(whose(), room) - 1;
    const char *self = room >= argand_kit_measure(BUILT_SPACED, 0) ? BUILT_SPACED : BUILT_PLAIN;
    const ArgandKitType name = {.fg = s->c, .fg_to = s->bright, .gradient = true};
    if (p->fetched) {
        const Choices c = {"programs load", whens, WHENS, when_now(), HIT_WHEN};
        const int row = y - p->fetched + (p->fetched > 2);
        choices(front, ink, &c, p->px + 2, row, room, p->fetched > 2 ? 4 : 3);
        argand_kit_text(ink, p->px + 2, row + 1, whens_mean[c.chosen], s->text);
    }
    argand_kit_type(ink, p->px + 2, y, self, &name);
    (void)prose(ink, p->px + 2, y + 1, room, whose(), s->text, 1e3);
}

/* ---- the programs that hang here ---------------------------------------- */

/* How far what hangs at a stop is from its place, in cells: it goes out of the window in a passage, and comes into it. */
static void off_its_place(const Where *where, const Plan *p, int *dx, int *dy)
{
    *dx = *dy = 0;
    if (!where->way) return;
    const bool flown = where->way > 0 && (where->passage->leaves == INTO_INK || where->passage->leaves == INTO_HOLE);
    const double out = 1.0 - there(where, flown ? 0.26 : 0.42, where->passage->cover == MOUTH ? 0.82 : 0.58), far = where->way > 0 ? out * out : out;
    switch (where->passage->hangs) {
    case SIDE: *dx = (int)lround(far * (p->w + 4) * (where->way > 0 ? -1 : 1)); break;
    case OVER: *dy = (int)lround(far * (where->way > 0 ? -(p->py + p->ph + 3) : p->h - p->py + 2)); break;
    default: *dy = (int)lround(far * (p->h - p->py + 2)); break;
    }
}

/* A screen: which stop's, where (whole cells, as everything a terminal shows), and how much of it is there. */
typedef struct Screen { int stop, x, y, w, h; double there; } Screen;

static int screens_in_view(const Where *where, int w, int h, Screen out[MAX_SCREENS])
{
    int count = 0;
    /* The one that is next to come is named too, so that the page has it ready. */
    for (int i = where->stop - 1; i <= where->stop + 1; ++i) {
        if (i < 0 || i >= STOPS || !stops[i].piece) continue;
        const Plan p = plan_for(w, h, &stops[i]);
        if (p.ph < 6 || p.pw < 16) continue;
        int dx = 0, dy = h;
        if (i == where->stop) off_its_place(where, &p, &dx, &dy);
        out[count++] = (Screen){i, p.px + 1 + dx, p.py + 1 + dy, p.pw - 2, p.ph - 2, i == where->stop ? 1.0 : 0.0};
    }
    return count;
}

/* For the page: the ground the screens come out of, red, green and blue; whether the one here is being played; what
 * somebody chose to have everything drawn with (ArgandGlyphStyle); then for
 * each its stop, its program, its place in cells, how much of it is there, and whether it is the one that runs. */
static void hand_over_screens(const Screen *screens, int count)
{
    const ArgandRgba ground = argand_kit_now()->ink;
    float numbers[5 + MAX_SCREENS * ARGAND_KIT_SCREEN_NUMBERS] = {(float)ground.red / 255.0f, (float)ground.green / 255.0f, (float)ground.blue / 255.0f, page.played ? 1.0f : 0.0f, (float)ways_to_draw[page.drawn].style};
    size_t n = 5;
    for (int i = 0; i < count; ++i) {
        const Screen *s = &screens[i];
        const double screen[ARGAND_KIT_SCREEN_NUMBERS] = {s->stop, page.piece_of[s->stop], s->x, s->y, s->w, s->h, s->there, s->stop == page.stop};
        for (int j = 0; j < ARGAND_KIT_SCREEN_NUMBERS; ++j) numbers[n++] = (float)screen[j];
    }
    argand_kit_app_screens(numbers, n);
}

/* In the place of a program that is not there yet, or did not come: what is going on with it, how far it is, and what can
 * be done. Once the program has drawn something it lies over this. */
static void awaited(Front *front, const ArgandKitInk *ink, const Plan *p, ArgandKitPart part, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    if (part.state == ARGAND_KIT_PART_UNKNOWN || part.state == ARGAND_KIT_PART_READY) return;
    const bool failed = part.state == ARGAND_KIT_PART_FAILED, loading = part.state == ARGAND_KIT_PART_LOADING, waits = part.state == ARGAND_KIT_PART_WAITING;
    const int room = p->pw - 6, wide = room < 40 ? room : 40;
    char name[64], line[96];
    snprintf(name, sizeof name, "%s", stops[page.stop].heading);
    for (char *c = name; *c; ++c) if (*c == '\n') *c = ' ';
    if (loading && part.percent >= 0) snprintf(line, sizeof line, "Loading, %d%% of it is here", part.percent);
    else snprintf(line, sizeof line, "%s", loading ? "Loading" : part.state == ARGAND_KIT_PART_STARTING ? "Starting" : part.came ? "It did not start. Trying once more." : "It did not load. Trying once more.");
    if (failed) snprintf(line, sizeof line, "%s", part.came ? "It did not start." : "It did not load.");
    if (waits) snprintf(line, sizeof line, "%s", "Its program is fetched when you ask.");
    if (argand_kit_measure(line, 0) > room && loading) snprintf(line, sizeof line, "Loading %d%%", part.percent);
    const int rows = 5, y = p->py + (p->ph - rows) / 2, middle = p->px + p->pw / 2;
    if (p->ph < rows + 2 || room < 12) return;
    const int spaced = argand_kit_measure(name, 0) * 2 - 1;
    const ArgandKitType title = {.fg = argand_kit_alpha(s->bright, shown), .spacing = spaced <= room ? 1 : 0, .max = room};
    const int long_name = spaced <= room ? spaced : (int)fmin(argand_kit_measure(name, 0), room);
    argand_kit_type(ink, middle - long_name / 2, y, name, &title);
    argand_kit_text(ink, middle - argand_kit_measure(line, 0) / 2, y + 2, line, argand_kit_alpha(failed ? s->bright : s->text, shown));
    const char *ask = failed ? "Try again" : "Load it";
    if (failed || waits) press(front, ink, middle - (argand_kit_measure(ask, 0) + 4) / 2, y + 4, ask, HIT_AGAIN, 0, shown);
    else argand_kit_bar(ink, middle - wide / 2, y + 4, wide, loading ? fmax(part.percent, 0) / 100.0 : part.state == ARGAND_KIT_PART_STARTING ? 1.0 : 0.0, argand_kit_alpha(s->c, shown), argand_kit_alpha(s->line, 0.6 * shown));
}

/* How far the program that hangs here is. */
static ArgandKitPart part_here(void) { return argand_kit_app_part((size_t)page.piece_of[page.stop]); }

static void hang(Front *front, const ArgandKitInk *ink, const Plan *p, double shown)
{
    const ArgandKitStory *s = argand_kit_now();
    const bool studio = !strcmp(stops[page.stop].piece, "studio");
    const double lift = argand_kit_spring_at(&page.lift, ink->now), t = ink->still ? 0.1 : fmod(ink->t * 0.05, 1.0);
    if (shown < 1.0) argand_kit_glass(ink, p->px, p->py, p->pw, p->ph, s->ink, shown);
    else argand_kit_clear(ink, p->px, p->py, p->pw, p->ph, s->ink);
    argand_kit_frame(ink, p->px, p->py, p->pw, p->ph, &(ArgandKitFrame){.line = argand_kit_alpha(argand_kit_mix(s->line, s->c, 0.3 + 0.7 * lift), shown), .line_to = argand_kit_alpha(argand_kit_mix(s->line, s->b, 0.3 + 0.7 * lift), shown),
                                                                        .sheen = argand_kit_alpha(s->bright, shown), .sheen_at = t, .sheen_width = 0.1});
    const bool recorded = stops[page.stop].kind == STOP_BUILD, parts = !strncmp(stops[page.stop].piece, "parts/", 6), itself = !strcmp(stops[page.stop].piece, "front");
    const char *open = studio ? "open Argand Stage \xe2\x86\x92" : recorded ? "how to install \xe2\x86\x92" : stops[page.stop].kind == STOP_PEOPLE ? "all components \xe2\x86\x92" : parts ? "their code \xe2\x86\x92" : itself ? "to the top \xe2\x86\x91" : "full window \xe2\x86\x92";
    if (page.tour && p->ph >= 3) {
        /* What hangs here runs only on a page, beside the front: a front in a window of its own has its name instead. */
        char name[64];
        snprintf(name, sizeof name, "%s", stops[page.stop].heading);
        for (char *c = name; *c; ++c) if (*c == '\n') *c = ' ';
        const int n = argand_kit_measure(name, 0);
        if (n < p->pw - 2) argand_kit_text(ink, p->px + (p->pw - n) / 2, p->py + p->ph / 2, name, argand_kit_alpha(s->dim, shown));
    }
    /* What can be done with it, once it can be. */
    const ArgandKitPart part = part_here();
    const char *say = page.tour || part.state == ARGAND_KIT_PART_UNKNOWN ? "" : part.state == ARGAND_KIT_PART_FAILED ? "Click or press Enter to try again." : part.state == ARGAND_KIT_PART_WAITING ? "Click or press Enter to load it." : part.state != ARGAND_KIT_PART_READY ? ""
                    : studio ? "Scripted demo. Click to open." : recorded ? "A recorded build, at its own speed." : page.played ? "Keys and pointer go here. Esc to leave." : "Click to use. Esc leaves.";
    const int y = p->py + p->ph, right = p->px + p->pw - argand_kit_measure(open, 0) - 1;
    if (y < argand_kit_h(ink) - 2) argand_kit_glass(ink, p->px, y, p->pw, 1, s->ink, 0.8 * shown);
    if (p->px + 1 + argand_kit_measure(say, 0) < right - 2) argand_kit_text(ink, p->px + 1, y, say, argand_kit_alpha(page.played ? s->bright : s->dim, shown));
    argand_kit_text(ink, right, y, open, argand_kit_alpha(front->hover_id == HIT_STEP_IN ? s->bright : s->c, shown));
    argand_kit_hits_add(&front->hits, ink, p->px, p->py, p->pw, p->ph, HIT_SCREEN, 0);
    if (!page.tour) awaited(front, ink, p, part, shown);
    argand_kit_hits_add(&front->hits, ink, right - 1, y, argand_kit_measure(open, 0) + 2, 1, HIT_STEP_IN, 0);
}

/* ---- the window --------------------------------------------------------- */

/* A mark for each part of the story, down the side: the one that is here has its name, and one that is pointed at. */
static void marks(Front *front, const ArgandKitInk *ink, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    int count = 0, here = 0;
    for (int i = 0; i < STOPS; ++i) if (stops[i].chapter) { if (i <= page.stop) here = count; ++count; }
    int y = (h - (count * 2 - 1)) / 2, index = 0;
    if (w < 120 || y < 4) return;
    for (int i = 0; i < STOPS; ++i) {
        if (!stops[i].chapter) continue;
        const bool is = index == here;
        const double lit = argand_kit_spring_at(&page.mark[i], ink->now);
        argand_kit_text(ink, w - 4, y, is ? "\xe2\x97\x8f" : "\xc2\xb7", argand_kit_mix(is ? s->c : s->dim, s->bright, is ? 0.0 : lit));
        const int n = argand_kit_measure(stops[i].chapter, 0);
        if (lit > 0.02) argand_kit_text(ink, w - 6 - n, y, stops[i].chapter, argand_kit_alpha(s->bright, lit));
        argand_kit_hits_add(&front->hits, ink, w - 6, y, 5, 2, HIT_MARK, i);
        y += 2;
        ++index;
    }
}

static double ease_out(double t) { return 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t); }

/* The wordmark, as large as the window lets it be. */
static Lettering top_lettering(int w, int h, double t, bool still, int *under)
{
    double narrow;
    const double cap = top_capitals(w, h, &narrow);
    Lettering l = {.lines = 1, .narrow = narrow, .age = t - FRONT_PEN_DOWN, .pace = 1.5, .t = t, .still = still, .sweep = true};
    memcpy(l.line[0].text, FRONT_WORD, strlen(FRONT_WORD) + 1);
    l.line[0].x = (w - top_across(w, h)) / 2.0;
    l.line[0].base = floor(h * (w < 92 ? 0.30 : 0.18)) + cap;
    l.line[0].cap = cap;
    *under = (int)ceil(l.line[0].base + cap * 0.1) + 2;
    return l;
}

/* A heading on its way out of the window or into it. */
static void move_heading(Lettering *l, const Where *where, int w, int h, bool top)
{
    if (!where->way) return;
    const bool out = where->way > 0;
    const Heading how = out ? where->passage->leaves : where->passage->comes;
    /* It is not flown into before what hangs there has gone. */
    const double part = out ? span_of(where->part, top ? 0.03 : how == INTO_INK || how == INTO_HOLE ? 0.16 : 0.03, how == INTO_INK || how == INTO_HOLE ? 0.5 : 0.42) : where->passage->cover == MOUTH ? span_of(where->part, 0.76, 0.98) : span_of(where->part, 0.58, 0.94), gone = out ? part : 1.0 - part;
    const LetterLine *line = &l->line[0];
    const double across = line->cap * 2.0 * (l->narrow > 0.0 ? l->narrow : 1.0), half = hypot(w * 0.5, h);
    size_t letters = 0;
    for (int i = 0; i < l->lines; ++i) letters += strlen(l->line[i].text);
    if (!out && where->passage->leaves == INTO_INK) l->veil = 1.0 - argand_kit_smooth(span_of(where->part, 0.5, 0.62));
    l->focus_x = line->x + letters_span(line->text) * across * 0.5;
    l->focus_y = line->base - line->cap * 0.5;
    switch (how) {
    case INTO_INK: case INTO_HOLE: {
        double x = letters_span("O") * 0.5, up = 0.5, round = 0.06;
        if (how == INTO_INK) letters_inside(line->text, &x, &up, &round);
        if (top) { x = letters_span("ARG") + letters_span("A") * 0.725; up = 0.36; round = 0.11; }
        l->focus_x = line->x + x * across;
        l->focus_y = line->base - up * line->cap;
        l->scale = exp(pow(argand_kit_clamp(part / 0.94, 0.0, 1.0), 1.15) * log(fmax(2.0, half * 1.05 / (round * across))));
        l->by = argand_kit_smooth(argand_kit_clamp(part * 1.25, 0.0, 1.0));
        if (how == INTO_INK) l->veil = part >= 0.94 ? 1.0 : 0.0;
        else l->fade = argand_kit_smooth(span_of(part, 0.8, 1.0));
        break;
    }
    case PAST:                                                  /* It comes at whoever looks, and goes by. */
        l->scale = exp(gone * gone * log(9.0));
        l->by = argand_kit_smooth(gone);
        l->fade = argand_kit_smooth(span_of(gone, 0.45, 1.0));
        break;
    case AFAR:
        l->scale = exp(-gone * log(7.0));
        l->by = argand_kit_smooth(gone) * 0.8;
        l->fade = argand_kit_smooth(span_of(gone, 0.55, 1.0));
        break;
    case ASIDE:
        for (int i = 0; i < l->lines; ++i) l->line[i].x += (out ? -1.0 : 1.0) * (out ? gone * gone : 1.0 - ease_out(1.0 - gone)) * (w + 4.0) * (1.0 + i * 0.25);
        break;
    default:                                                    /* Its letters go down one after another, and come up so. */
        l->pace = 0.5;
        l->age = (1.0 - gone) * ((double)letters * 0.085 + 0.75) * l->pace;
        break;
    }
    if (gone >= 1.0) l->lines = 0;
}

static void paint_top(Front *front, ArgandKitInk *ink, int w, int h, const Where *where, int under)
{
    const ArgandKitStory *s = argand_kit_now();
    const double said = top_said(ink, where);
    if (said <= 0.0) return;
    const TopLines l = top_lines(w, h, under);
    const int then = l.then;
    argand_kit_text(ink, top_column(&l, w, l.claim), l.first, l.claim, argand_kit_alpha(s->bright, said));
    /* Where it runs, right under what it is. */
    argand_kit_text(ink, top_column(&l, w, l.runs), l.first + 1, l.runs, argand_kit_alpha(s->bright, said * 0.9));
    argand_kit_text(ink, top_column(&l, w, l.names), then, l.names, argand_kit_alpha(s->bright, said * 0.8));
    /* What draws this page. */
    argand_kit_text(ink, top_column(&l, w, l.self), then + 2, l.self, argand_kit_alpha(s->bright, said * 0.95));
    if (l.fun) argand_kit_text(ink, top_column(&l, w, l.fun), then + 4, l.fun, argand_kit_alpha(s->bright, said * 0.9));
    const char *on = "scroll";
    const int at = h - 6 > then + 3 ? h - 6 : h - 4;           /* in a low window, right under the lines */
    const double beat = ink->still ? 1.0 : 0.65 + 0.35 * sin(ink->t * 2.4);
    argand_kit_text(ink, (w - argand_kit_measure(on, 0)) / 2, at, on, argand_kit_alpha(s->bright, said * 0.9));
    argand_kit_text(ink, w / 2, at + 1, "\xe2\x86\x93", argand_kit_alpha(s->c, said * beat));
    argand_kit_hits_add(&front->hits, ink, w / 2 - 5, at == h - 4 ? at - 1 : at - 2, 10, at == h - 4 ? 3 : 4, HIT_ON, 1);
}

static void styles(Front *front, const ArgandKitInk *ink, int w, int h)
{
    const char *labels[WAYS_TO_DRAW];
    for (int i = 0; i < WAYS_TO_DRAW; ++i) labels[i] = ways_to_draw[i].label;
    const Choices c = {"drawn with", labels, WAYS_TO_DRAW, page.drawn, HIT_STYLE};
    bool whole;
    const int room = w - 8, all = choices_wide(&c, &whole, room), x = (w - all) / 2, y = h - 2;
    argand_kit_clear(ink, whole ? x - 2 : x - 1, y, whole ? all + 3 : all + 1, 1, argand_kit_now()->ink);
    choices(front, ink, &c, x, y, room, h >= 40 ? 4 : 3);
}

/* Tab goes down the page: the doors, then what can be pressed at each stop, then the marks at the side and the ways to
 * draw it. */
enum { SECTION_DOORS, SECTION_STOP, SECTION_MARKS = SECTION_STOP + STOPS, SECTION_STYLES };

ArgandResult view_layout(Front *front, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)front; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

ArgandResult view_paint(Front *front, ArgandKitInk *ink)
{
    const ArgandKitStory *s = argand_kit_now();
    const int w = argand_kit_w(ink), h = argand_kit_h(ink);
    const double at = ink->still ? page.at : argand_kit_spring_at(&page.followed, ink->now);
    const Where where = where_is(at, ink->still);
    const Stop *stop = &stops[where.stop];
    const Plan p = plan_for(w, h, stop);
    const double age = (double)(ink->now - page.since) / 1e6;
    const bool top = !where.stop;
    int under = 0;
    Lettering heading = {.lines = p.lines, .narrow = p.narrow, .age = 1e3, .pace = 0.5, .t = ink->t, .still = ink->still};
    memcpy(heading.line, p.line, sizeof heading.line);
    if (top) heading = top_lettering(w, h, ink->t, ink->still, &under);
    if (stop->kind == STOP_TAPE) {
        /* They move with the scroll and only with it: one to the left and the next to the right. Each comes in from one
         * side, rests whole in the middle while the stop is in view (drifting a little as the page goes on), and leaves
         * by the other side. One copy of each is drawn, so a line is never seen in two pieces. */
        const double gone = 1.0 - there(&where, 0.5, 0.55), along = through(where.stop, ink->still ? page.at : at) - 0.5;
        heading.tape = true;
        for (int i = 0; i < heading.lines; ++i) {
            LetterLine *line = &heading.line[i];
            const bool left = !(i & 1);
            const double wide = letters_span(line->text) * line->cap * 2.0, away = (w + wide) * 0.5 + 2.0;
            const double side = (left ? 1.0 : -1.0) * (where.way < 0 ? 1.0 : -1.0);
            const double x0 = (w - wide) * 0.5 + (left ? -1.0 : 1.0) * along * w * 0.08 + side * gone * away;
            line->run = -x0;
            line->from = fmax(0.0, x0 - 1.0);
            line->to = fmin((double)w, x0 + wide + line->cap);
        }
    } else move_heading(&heading, &where, w, h, top);
    letters_show(&heading);
    /* Both pictures of a passage, each in the characters of its stop, and one over the other as far as it has come. */
    const int from = where.way < 0 ? where.stop - 1 : where.stop;
    for (int i = 0; i < 2; ++i) page.style[i] = page.drawn ? ways_to_draw[page.drawn].style : stops[where.way ? from + i : from].style;
    page.cover = where.way ? where.passage->cover : NO_COVER;
    page.covered = !where.way ? 0.0 : page.cover == NO_COVER ? (where.way < 0 ? 1.0 : 0.0) : page.cover == BANDS ? span_of(where.part, 0.2, 0.8) : page.cover == MOUTH ? span_of(where.part, 0.06, 0.93) : argand_kit_smooth(span_of(where.part, 0.3, 0.7));
    if (!page.ground[1]) page.covered = 0.0;
    /* A name no shader has: the picture is another one whenever the letters are. */
    const float told[4] = {(float)(letters_moving(&heading) ? heading.age : 0.0), (float)(where.stop * 2 + (heading.lines ? 1 : 0)), (float)(heading.scale + heading.fade * 0.01), (float)heading.veil},
                placed[2] = {(float)(heading.tape ? heading.line[0].run : heading.line[0].x), (float)heading.by};
    if (view_ground(front)) {
        for (int i = 0; i < 2; ++i) { tell("letters", i, told, 4); tell("letters_at", i, placed, 2); }
        const ArgandResult painted = paint_ground(ink, &p, &where, ink->still ? place_of(where.stop) : at, under);
        if (painted != ARGAND_RESULT_OK) return painted;
    } else if (heading.veil > 0.0) argand_kit_glass(ink, 0, 0, w, h, argand_kit_mix(s->c, s->bright, 0.12), heading.veil);
    else if (!letters_paint(ink, &front->strokes)) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (front->pointer_in)
        argand_kit_glow(ink, argand_kit_spring_at(&front->light_x, ink->now), argand_kit_spring_at(&front->light_y, ink->now), 26.0, argand_kit_mix(s->c, s->bright, 0.3), 0.10);

    argand_kit_hits_section(&front->hits, SECTION_STOP + where.stop);
    if (top) paint_top(front, ink, w, h, &where, under);
    else {
        Plan hung = p;
        int dx, dy;
        off_its_place(&where, &p, &dx, &dy);
        if (dx || dy || !arrived(&where)) argand_kit_hits_moving(&front->hits);
        hung.px += dx; hung.py += dy;
        if (hung.py < h && hung.py + hung.ph > 0 && hung.px < w && hung.px + hung.pw > 0) {
            if (stop->piece) hang(front, ink, &hung, 1.0);
            else if (stop->kind == STOP_CODE) code(front, ink, &hung, at, 1e3);
            else if (stop->kind == STOP_AGENTS) agents(front, ink, &hung);
            else if (stop->kind == STOP_END) last(front, ink, &hung);
            else if (stop->kind == STOP_WHERE) everywhere(front, ink, &hung);
            else if (stop->kind == STOP_FOOT) foot(front, ink, &hung);
            else if (stop->kind == STOP_LINES) {
                const int lines = p.wide ? (int)fmin(LINES, (h - p.py - 4) / 2) : 4, each = p.wide ? (h - p.py - 4) / LINES : p.ph / 4;
                ArgandKitInk aside = argand_kit_sub(ink, dx, dy, w, h - dy);
                for (int i = 0; i < lines; ++i)
                    arrival(front, &aside, i, p.px + 2 + (p.wide ? (int)((i * 7 % 5) * (p.pw - 34) / 5.0) : 0), p.py + i * (each < 2 ? 2 : each), p.pw - 2, age);
            }
        }
        /* The words come a line after another, and go so, last of all and first. */
        const double said = there(&where, 0.2, 0.78);
        if (p.text_rows && said > 0.0) {
            (void)prose(ink, p.x, p.text_y, p.words_w, stop->text, s->bright, said * 0.9);
            const int room = p.wide ? p.px - p.x - 3 : p.words_w;
            if (p.press_y && stop->kind == STOP_SCREEN) press(front, ink, p.x, p.press_y, "Open Argand Stage", HIT_STEP_IN, 0, said);
            if (p.press_y && stop->kind == STOP_BUILD) commands(front, ink, p.x - 1, p.press_y, (int)fmin(room + 1, 50), said);
            if (p.press_y && stop->kind == STOP_PEOPLE) {
                const int rows = (p.sample_y ? p.sample_y - 1 : p.more_y ? p.more_y - 1 : p.foot) - p.press_y, wide = (int)fmin(room + 1, 52);
                argand_kit_glass(ink, p.x - 1, p.press_y, wide, rows, s->deep, 0.9 * said);
                (void)places(front, ink, FROM_PEOPLE, p.x - 1, p.press_y + 1, wide, rows > count_of(FROM_PEOPLE) + 2 ? 2 : 1, 14, rows, said);
            }
            if (p.sample_y) sample(front, ink, &p, said);
            if (p.more_y) {
                argand_kit_text(ink, p.x, p.more_y, p.sample->title, argand_kit_alpha(s->c, said));
                (void)prose(ink, p.x, p.more_y + 1, p.words_w, p.sample->text, s->text, said * 0.9);
            }
        }
    }
    argand_kit_hits_section(&front->hits, SECTION_STYLES);
    styles(front, ink, w, h);
    argand_kit_hits_section(&front->hits, SECTION_DOORS);
    front_top(front, ink, w, w >= 60 ? 1 : 0);
    argand_kit_hits_section(&front->hits, SECTION_MARKS);
    marks(front, ink, w, h);
    return ARGAND_RESULT_OK;
}

/* ---- input --------------------------------------------------------------- */

/* A front that no page scrolls goes to a stop by itself; from the last one it is at the top again at once, and not back
 * through all of the page. */
static void tour_to(int stop, ArgandTimeUs now)
{
    page.toured = (stop % STOPS + STOPS) % STOPS;
    page.toured_since = now;
    if (!page.toured) argand_kit_spring_set(&page.followed, 0.0, 0.07, now);
}

/* To a stop: the page is asked to scroll there, or a front that goes on by itself goes there and on from it. */
static void go_to(int stop, ArgandTimeUs now)
{
    stop = (int)argand_kit_clamp(stop, 0, STOPS - 1);
    if (page.tour) tour_to(stop, now);
    else argand_kit_app_scroll_to(place_of(stop));
}

/* Whether a stop has anything to press, in a window of this size. */
static bool pressable(const Stop *stop, ArgandCellSize size)
{
    const Plan p = plan_for((int)size.columns, (int)size.rows, stop);
    return stop->piece || stop->kind == STOP_TOP || stop->kind == STOP_CODE || stop->kind == STOP_AGENTS || stop->kind == STOP_END || stop->kind == STOP_FOOT ||
           (stop->kind == STOP_WHERE ? rows_each(&p) >= 3 : p.sample_y);
}

/* Tab, past the last thing of a stop: on to the next stop that has something to press, or back to the one before. From
 * the doors it goes to the first and from the marks back to the last, wherever the page stands, so that a round has all of it. */
static bool reveal(void *user, const ArgandFocusReveal *how, int32_t *section)
{
    const Front *front = user;
    const int by = how->reverse ? -1 : 1;
    if (how->reverse ? how->from <= SECTION_STOP : how->from >= SECTION_MARKS) return false;
    for (int i = how->reverse ? how->from >= SECTION_MARKS ? STOPS - 1 : how->from - SECTION_STOP - 1
                              : how->from < SECTION_STOP ? 0 : how->from - SECTION_STOP + 1; i >= 0 && i < STOPS; i += by) {
        if (!pressable(&stops[i], front->size)) continue;
        *section = SECTION_STOP + i;
        if (!how->asking) go_to(i, front->now);
        return true;
    }
    return false;
}

/* The next way at the foot of the page, or the one before. */
static void pick(int by)
{
    int at = page.picked < 0 && by < 0 ? WAYS : page.picked;
    do at = (at + by + WAYS) % WAYS; while (ways[at].from < FROM_SITE);
    page.picked = at;
}

static void play(bool played, ArgandTimeUs now)
{
    page.played = played;
    argand_kit_spring_to(&page.lift, played ? 1.0 : 0.0, now);
}

/* The place of a program was pressed, or Enter: it is played, or opened, and one that waits, or did not come, is asked for. */
static void step_in(ArgandTimeUs now);
static void enter(ArgandTimeUs now)
{
    const ArgandKitPartState state = part_here().state;
    if (state == ARGAND_KIT_PART_FAILED || state == ARGAND_KIT_PART_WAITING) argand_kit_app_part_again((size_t)page.piece_of[page.stop]);
    else if (!strcmp(stops[page.stop].piece, "studio") || stops[page.stop].kind == STOP_BUILD) step_in(now);
    else if (state == ARGAND_KIT_PART_READY || state == ARGAND_KIT_PART_UNKNOWN) play(true, now);
}

static void step_in(ArgandTimeUs now)
{
    const char *piece = stops[page.stop].piece;
    char url[96];
    if (!piece) return;
    if (!strcmp(piece, "front")) { go_to(0, now); return; }
    if (!strcmp(piece, "studio")) { argand_kit_app_open("stage/"); return; }
    if (stops[page.stop].kind == STOP_BUILD) { argand_kit_app_open("docs/install/"); return; }
    if (!strncmp(piece, "parts/", 6)) {
        /* The group of the components' page that the screen is made from (packs/components.json). */
        static const struct { const char *piece, *group; } groups[] = {{"text", "#text"}, {"charts", "#charts"}, {"controls", "#controls"}, {"windows", "#windows"}, {"skies", "#sky"}, {"space", "#space"}};
        const char *group = "";
        for (size_t i = 0; i < sizeof groups / sizeof groups[0]; ++i) if (!strcmp(piece + 6, groups[i].piece)) group = groups[i].group;
        snprintf(url, sizeof url, "docs/components/%s", group);
        argand_kit_app_open(url);
        return;
    }
    snprintf(url, sizeof url, "gallery/#%s", piece);
    argand_kit_app_open(url);
}

/* The commands that build it (0), the feed in the language that is shown (1), or the lines of the stop (2). */
static void copy(int what, ArgandTimeUs now)
{
    char all[1024] = "";
    const char *text = all;
    const Sample *of = sample_of(&stops[page.stop]);
    if (what == 1) text = page.code[language_now(page.at)];
    else for (int i = 0; i < (what ? SAMPLE_LINES : BUILD_LINES); ++i) {
        const char *line = !what ? build_lines[i] : of ? of->lines[i] : NULL;
        if (!line) break;
        strcat(all, line); strcat(all, "\n");
    }
    if (text && *text && argand_kit_app_copy(text, strlen(text))) { page.copied = now; page.copied_of = what; }
}

void view_hover(Front *front, int id, int data, ArgandTimeUs now)
{
    (void)front;
    argand_kit_spring_to(&page.lift, page.played || id == HIT_SCREEN || id == HIT_STEP_IN ? 1.0 : 0.0, now);
    for (int i = 0; i < STOPS; ++i) argand_kit_spring_to(&page.mark[i], id == HIT_MARK && data == i ? 1.0 : 0.0, now);
}

void view_press(Front *front, const ArgandKitHit *hit, ArgandTimeUs now)
{
    (void)front;
    if (hit->id != HIT_SCREEN && page.played) play(false, now);
    switch (hit->id) {
    case HIT_SCREEN: case HIT_AGAIN: enter(now); break;
    case HIT_STEP_IN: step_in(now); break;
    case HIT_MARK: go_to(hit->data, now); break;
    case HIT_ON: go_to(1, now); break;
    case HIT_LANGUAGE: page.language = hit->data; break;
    case HIT_STYLE: page.drawn = choice_of(hit->data, page.drawn, WAYS_TO_DRAW); break;
    case HIT_WHEN: load_when(choice_of(hit->data, when_now(), WHENS)); break;
    case HIT_COPY: copy(hit->data, now); break;
    case HIT_WAY: argand_kit_app_open(ways[hit->data].url); break;
    default: break;
    }
}

bool view_key(Front *front, uint32_t key, ArgandTimeUs now)
{
    (void)front;
    const int kind = stops[page.stop].kind;
    switch (key) {
    case 'v': page.drawn = (page.drawn + 1) % WAYS_TO_DRAW; return true;
    case 'V': page.drawn = (page.drawn + WAYS_TO_DRAW - 1) % WAYS_TO_DRAW; return true;
    case 'p': case 'P': if (when_now() < 0) return false; load_when(when_now() + (key == 'p' ? 1 : -1)); return true;
    case ARGAND_KEY_ESCAPE: if (!page.played) return false; play(false, now); return true;
    case ARGAND_KEY_ENTER:
        if (kind == STOP_FOOT && page.picked >= 0) { argand_kit_app_open(ways[page.picked].url); return true; }
        if (!stops[page.stop].piece) return false;
        enter(now);
        return true;
    case ARGAND_KEY_LEFT: case ARGAND_KEY_RIGHT:
        if (kind == STOP_FOOT && !page.tour) { pick(key == ARGAND_KEY_RIGHT ? 1 : -1); return true; }
        if (kind == STOP_CODE) { page.language = (language_now(page.at) + (key == ARGAND_KEY_RIGHT ? 1 : LANGUAGES - 1)) % LANGUAGES; return true; }
        go_to(page.stop + (key == ARGAND_KEY_RIGHT ? 1 : -1), now);
        return true;
    case ARGAND_KEY_DOWN: case ARGAND_KEY_PAGE_DOWN: case ' ': go_to(page.stop + 1, now); return true;
    case ARGAND_KEY_UP: case ARGAND_KEY_PAGE_UP: go_to(page.stop - 1, now); return true;
    case ARGAND_KEY_HOME: go_to(0, now); return true;
    case ARGAND_KEY_END: if (page.tour) go_to(STOPS - 1, now); else argand_kit_app_scroll_to(length()); return true;
    default: return false;
    }
}

/* ---- every picture --------------------------------------------------- */

void view_frame(Front *front, ArgandTimeUs now, ArgandCellSize size)
{
    const bool still = argand_kit_app_reduced();
    if (page.tour && argand_tree_focus_by_key(front->tree)) page.toured_since = now;        /* somebody goes through it by hand */
    if (page.tour && now - page.toured_since >= TOUR_US) tour_to(page.toured + 1, now);
    page.at = page.tour ? place_of(page.toured) : argand_kit_app_scrolled();
    argand_kit_spring_to(&page.followed, page.at, now);
    const Where where = where_is(still ? page.at : argand_kit_spring_at(&page.followed, now), still);
    if (page.played && (where.stop != page.stop || !arrived(&where))) play(false, now);
    if (where.stop != page.stop) {
        page.stop = where.stop;
        page.since = now;
        page.language = -1;
        page.picked = -1;
        page.copied = 0;
    }
    Screen screens[MAX_SCREENS];
    hand_over_screens(screens, screens_in_view(&where, (int)size.columns, (int)size.rows, screens));

    if (page.parts != argand_kit_app_parts_version() || (still ? page.at < page.painted_at || page.at > page.painted_at || now < 100000 : now - page.painted >= GROUND_US)) {
        page.parts = argand_kit_app_parts_version();
        page.painted = now;
        page.painted_at = page.at;
        (void)argand_tree_invalidate(front->tree, front->node, ARGAND_INVALIDATE_PAINT);
    }
}

bool view_mount(Front *front) { return argand_tree_set_focus_reveal(front->tree, front->node, reveal, front) == ARGAND_RESULT_OK; }

void view_close(Front *front)
{
    (void)front;
    for (int i = 0; i < 2; ++i) argand_shader_destroy(page.ground[i]);
    letters_close();
    for (int i = 0; i < LINES; ++i) forget(&page.lines[i]);
    for (int i = 0; i < LANGUAGES; ++i) free(page.code[i]);
}

bool view_ground(Front *front) { (void)front; return page.ground[0] && argand_shader_drawn(page.ground[0]); }

bool view_open(Front *front, int *argc, char **argv)
{
    for (int i = 1; i < *argc; ++i) if (!strcmp(argv[i], "--tour")) page.tour = true;
    int pieces = 0;
    for (int i = 0; i < STOPS; ++i) if (stops[i].piece) { page.piece_of[i] = pieces; page.pieces[pieces++] = stops[i].piece; }
    argand_kit_app_names(page.pieces, (size_t)pieces);
    argand_kit_app_scroll_length(length());
    argand_kit_spring_set(&page.followed, 0.0, 0.07, 0);
    argand_kit_spring_set(&page.lift, 0.0, 0.10, 0);
    for (int i = 0; i < STOPS; ++i) argand_kit_spring_set(&page.mark[i], 0.0, 0.08, 0);
    for (int i = 0; i < LINES; ++i) page.lines[i].index = -1;
    page.language = page.picked = -1;
    for (int i = 0; i < LANGUAGES; ++i) {
        size_t bytes;
        bool there;
        page.code[i] = argand_kit_file_read(languages[i].file, 65536, &bytes, &there);
    }
    if (!letters_open(front_face, front_face_bytes)) return false;
    const ArgandShaderPainter *painter = argand_kit_app_painter();
    if (painter) {
        static ArgandShaderPainter with_letters;
        with_letters = letters_painter(painter, &front->size);
        char why[ARGAND_SHADER_WHY_BYTES];
        const ArgandShaderOptions options = {.painter = with_letters, .source = {front_desert, strlen(front_desert)}, .still = 12000000};
        for (int i = 0; i < 2; ++i)
            if (argand_shader_create(&options, why, &page.ground[i]) != ARGAND_RESULT_OK) { fprintf(stderr, "the ground of the front: %s\n", why); break; }
    }
    return true;
}
