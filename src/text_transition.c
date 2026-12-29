/* Stock text transitions: the named schedules, pose formulas, trails and
 * inks of <argand/text_transition.h>, painted by the text effect. */
#include <argand/text.h>
#include <argand/text_transition.h>

#include <argand/animation.h>
#include <argand/color.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "allocator.h"
#include "text_transition_internal.h"
#include "text_transition_wheel.inc"

#define PI 3.14159265358979323846
#define MAX_POINTS 65536
#define MAX_ALPHABET 256

typedef struct Identity { const char *name, *description; int profile, algorithm; } Identity;

/* Each transition is a profile and a formula; formulas shared between the
 * profiles take the profile's own variant. */
static const Identity identities[] = {
    {"direct-ink", "The whole text at once, settled, with no motion.", 0, 0},
    {"ink-dissolve", "Each glyph fades in on its own seeded schedule.", 0, 1},
    {"glyph-rain", "Glyphs fall into place from above with a seeded scatter and a sway of wind.", 0, 2},
    {"cipher-resolve", "Each glyph scrambles through the alphabet, then resolves.", 0, 3},
    {"station-board", "Each glyph flips through the alphabet like a split-flap board until it reaches its letter.", 0, 4},
    {"ribbon-left", "Glyphs strike on one at a time, left to right.", 0, 5},
    {"ribbon-right", "Glyphs strike on one at a time, right to left.", 0, 6},
    {"travelling-line", "Glyphs slide in from the right across the width of the run.", 0, 7},
    {"satellite-type", "Glyphs settle out of seeded orbits around their cells.", 0, 8},
    {"star-map-type", "Glyphs gather from a seeded ring around the middle of the run.", 0, 9},
    {"prism-stitch", "Alternate glyphs stitch in from opposite sides while their hue swings.", 0, 10},
    {"gravity-loom", "Glyphs weave sideways as they rise into place.", 0, 11},
    {"scanline-type", "A rule crosses each cell before its glyph appears, jittering sideways.", 0, 12},
    {"elastic-type", "Glyphs rise into place and wobble on an elastic overshoot.", 0, 13},
    {"keystep", "Glyphs strike on one at a time in typing order.", 0, 14},
    {"curtain-type", "The two halves of the run slide in from both edges like a curtain.", 0, 15},
    {"glyph-fall", "Glyphs drop under gravity with a drift of wind.", 0, 16},
    {"ash-type", "Glyphs drift, crumble into ash and fade.", 0, 17},
    {"instant-ink", "The whole text at once, settled, with no motion.", 1, 0},
    {"velvet-dissolve", "A smooth fade, glyph after glyph.", 1, 1},
    {"skyfall-type", "Glyphs fall in from above in sequence, with scatter, wind and echoes.", 1, 2},
    {"static-resolve", "Glyphs flicker as static through the alphabet, then resolve in sequence.", 1, 3},
    {"departure-board", "A split-flap board: each glyph steps through the alphabet and lands on its letter.", 1, 4},
    {"weft-left", "Glyphs slide in from the left as they fade in.", 1, 5},
    {"weft-right", "Glyphs slide in from the right as they fade in, the last one first.", 1, 6},
    {"rising-ink", "Glyphs rise into place from below.", 1, 18},
    {"falling-ink", "Glyphs descend into place from above.", 1, 16},
    {"ticker-type", "The text slides in from the right like a ticker.", 1, 7},
    {"iris-type", "The text opens out from the middle of the run like an iris.", 1, 19},
    {"constellation-type", "Glyphs spiral in from seeded orbits while their hue settles.", 1, 9},
    {"prism-weave", "Glyphs weave in three phases above and below, with a spread of hue.", 1, 20},
    {"ink-tide", "A wave carries the glyphs in on the wind.", 1, 21},
    {"comet-stitch", "Glyphs arc in from the left like comets, trailing echoes and hue.", 1, 22},
    {"orbital-type", "Glyphs circle into place on a shared orbit.", 1, 8},
    {"folded-type", "Alternate glyphs unfold from opposite sides and drop into place.", 1, 23},
    {"zipper-type", "Alternate glyphs close in from above and below like a zipper.", 1, 24},
};
#define IDENTITY_COUNT (sizeof(identities) / sizeof(*identities))
/* What stands in the place of a formula where the letters follow a path. */
static const Identity path_identity = {NULL, NULL, 1, 0};

typedef struct Glyph { char bytes[4]; uint8_t count; } Glyph;

struct ArgandTextTransition {
    ArgandAllocator allocator;
    size_t bytes;                   /* The whole block; zero when the block is not ours to free. */
    const Identity *identity;
    int count;
    size_t text_bytes;
    uint32_t *points;               /* Code points; '\n' takes an index. */
    int *rank, *point_at_byte, *column, *row;
    int *run, span;                 /* Columns before each code point with every line in one row, and in all. */
    Glyph *shown;                   /* SOURCE_PAINT: each code point's glyph while painting. */
    int x, y, width, easing, batch, trail_length, hide, reverse, random_order, local, phase_model;
    uint32_t seed;
    uint64_t duration_us, stagger_us, jitter_us, delay_us;
    double distance, scatter, variation, wind, overshoot, cycles, scramble_hz, hue_spread;
    ArgandRgba ink;
    Glyph alphabet[MAX_ALPHABET];
    uint32_t alphabet_points[MAX_ALPHABET];
    uint8_t alphabet_columns[MAX_ALPHABET];
    int alphabet_count;
    int screen_columns, screen_rows;
    ArgandTimeUs start_us;
    ArgandTextTransitionInk ink_fn;
    void *ink_user;
    bool keep_spans;
    struct PathRun *path;           /* A transition of text_transition_path.c, or NULL. */
};
typedef struct ArgandTextTransition Run;

struct PathRun {
    size_t index;
    bool inked, scramble;           /* An ink of the options' own; their alphabet runs through the letters. */
    ArgandTextTransitionPathTune tune;
    ArgandTextTransitionPathStore store;
    ArgandByteView alphabet[MAX_ALPHABET];
};

/* ---- text ---- */

static Glyph encode(uint32_t c)
{
    Glyph g = {{0}, 0};
    if (c < 0x80) { g.bytes[0] = (char)c; g.count = 1; }
    else if (c < 0x800) { g.bytes[0] = (char)(0xc0 | c >> 6); g.bytes[1] = (char)(0x80 | (c & 63)); g.count = 2; }
    else if (c < 0x10000) {
        g.bytes[0] = (char)(0xe0 | c >> 12); g.bytes[1] = (char)(0x80 | ((c >> 6) & 63));
        g.bytes[2] = (char)(0x80 | (c & 63)); g.count = 3;
    } else {
        g.bytes[0] = (char)(0xf0 | c >> 18); g.bytes[1] = (char)(0x80 | ((c >> 12) & 63));
        g.bytes[2] = (char)(0x80 | ((c >> 6) & 63)); g.bytes[3] = (char)(0x80 | (c & 63)); g.count = 4;
    }
    return g;
}

/* Lead-byte decoding: continuation bytes are taken on trust, as the layout
 * that clusters the same text decides what a glyph is. */
static int decode(const char *s, size_t n, uint32_t *out, int capacity)
{
    const unsigned char *b = (const unsigned char *)s;
    int count = 0;
    for (size_t i = 0; i < n && (out ? count < capacity : 1);) {
        uint32_t c = b[i];
        const int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        c &= extra == 3 ? 7 : extra == 2 ? 15 : extra == 1 ? 31 : 127;
        for (int k = 1; k <= extra && i + k < n; ++k) c = (c << 6) | (b[i + k] & 63);
        if (out) out[count] = c;
        ++count;
        i += 1 + extra;
    }
    return count;
}

static uint8_t columns_of(ArgandByteView glyph)
{
    const ArgandWidthPolicy policy = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO};
    ArgandGlyphMetrics metrics;
    return argand_glyph_measure(glyph, policy, &metrics) == ARGAND_RESULT_OK && metrics.columns == 2 ? 2 : 1;
}

/* The alphabet's entry k, or the next that is as wide as a cluster; -1 when
 * none is. A glyph of another width cannot stand in the cluster's place. */
static int letter(const struct ArgandTextTransition *q, int k, unsigned columns)
{
    for (int n = 0; n < q->alphabet_count; ++n, k = (k + 1) % q->alphabet_count)
        if (q->alphabet_columns[k] == columns) return k;
    return -1;
}

/* ---- numbers ---- */

/* The seeded unit: lowbias32 of the seed mixed with a golden index. */
static double rnd(uint32_t seed, uint32_t index)
{
    return argand_hash32(seed ^ ((index + 1) * 0x9e3779b9u)) / 4294967296.0;
}

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double dmin(double a, double b) { return a < b ? a : b; }
static double dmax(double a, double b) { return a > b ? a : b; }
static double sind(double degrees) { return argand_table_sin(degrees); }
static double cosd(double degrees) { return argand_table_cos(degrees); }
static double ssin(double degrees) { return argand_series_sin(degrees * PI / 180); }
static double scos(double degrees) { return argand_series_cos(degrees * PI / 180); }

static ArgandRgba hue_shift(ArgandRgba color, double degrees)
{
    if (degrees == 0) return color;
    ArgandColor lab;
    ArgandRgba out = color;
    if (argand_color_convert(argand_color_from_rgba(color), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &lab) != ARGAND_RESULT_OK) return out;
    const double a = lab.channel[1], b = lab.channel[2], c = cosd(degrees), s = sind(degrees);
    lab.channel[1] = a * c - b * s;
    lab.channel[2] = a * s + b * c;
    argand_color_to_rgba_quantized(lab, ARGAND_GAMUT_REDUCE_CHROMA, ARGAND_QUANTIZE_LINEAR, &out);
    return out;
}

static double eased(ArgandEasing easing, double p)
{
    double out = p;
    argand_ease(easing, clamp(p, 0, 1), &out);
    return out;
}

/* Easing by index: linear ease-in ease-out smooth smoother sine step cubic back bounce spring. */
static double ease(const Run *q, double p)
{
    static const ArgandEasing stock[] = {ARGAND_LINEAR, ARGAND_EASE_IN, ARGAND_EASE_OUT, ARGAND_SMOOTH, ARGAND_SMOOTHER,
                                         ARGAND_SINE, ARGAND_STEP_END, ARGAND_CUBIC_IN_OUT, ARGAND_LINEAR, ARGAND_BOUNCE_OUT,
                                         ARGAND_SPRING};
    double out = p;
    if (q->easing == 8) argand_ease_back_out(q->overshoot, clamp(p, 0, 1), &out);
    else out = eased(stock[q->easing], p);
    return out;
}

static int ordered(const Run *q)
{
    const int a = q->identity->algorithm;
    return a == 5 || a == 6 || a == 14;
}

/* Delay and duration in milliseconds. SOURCE_PAINT does not bound a
 * sequenced run's duration variation. */
static void timing(const Run *q, int i, double *delay, double *duration)
{
    const int paint = q->phase_model == ARGAND_TEXT_TRANSITION_SOURCE_PAINT;
    const int profile = q->identity->profile;
    *delay = q->delay_us / 1000.0 + (uint64_t)(q->rank[i] / q->batch) * q->stagger_us / 1000.0;
    if (!profile && !ordered(q)) *delay += rnd(q->seed, (uint32_t)i + 171) * q->jitter_us / 1000.0;
    if (profile) {
        const double variation = 1 + q->variation * (rnd(q->seed, (uint32_t)i * 7 + 3) * 2 - 1);
        *duration = q->duration_us / 1000.0 * (paint ? variation : dmax(.1, variation));
    } else {
        *duration = q->duration_us / 1000.0 /
            (ordered(q) ? 1 : dmax(.1, 1 + (rnd(q->seed, (uint32_t)i + 227) - .5) * 2 * q->variation));
    }
}

static ArgandResult point_index(const Run *q, const ArgandTextEffectSample *sample, int *out)
{
    const size_t begin = sample->cluster.source.begin;
    if (begin >= q->text_bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = q->point_at_byte[begin];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_transition_schedule(void *context, const ArgandTextEffectSample *sample, ArgandTextSlot *slot)
{
    if (!context || !sample || !slot) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (((const Run *)context)->path) return ARGAND_RESULT_INVALID_ARGUMENT;
    int i;
    const ArgandResult r = point_index(context, sample, &i);
    if (r) return r;
    double delay, duration;
    timing(context, i, &delay, &duration);
    *slot = (ArgandTextSlot){.start_us = delay * 1000.0, .duration_us = duration > 0 ? duration * 1000.0 : 0};
    return ARGAND_RESULT_OK;
}

/* ---- CANONICAL and SOURCE poses ---- */

static const Glyph space = {{' '}, 1}, rule = {{'\xe2', '\x94', '\x80'}, 3}, dot = {{'\xc2', '\xb7'}, 2};
static const Glyph ash[4] = {{{'\xc2', '\xb7'}, 2}, {{'\xe2', '\x88', '\x99'}, 3}, {{'\xe2', '\xa0', '\x81'}, 3},
                             {{'\xe2', '\xa0', '\x88'}, 3}};
static const uint32_t ash_points[4] = {0xb7, 0x2219, 0x2801, 0x2808};

/* A mark in the cluster's place. The marks are one column wide: a wide
 * cluster stays itself. */
static void set_mark(const ArgandTextEffectSample *sample, ArgandTextPose *pose, const Glyph *glyph)
{
    if (sample->cluster.columns == 1) pose->glyph = (ArgandByteView){glyph->bytes, glyph->count};
}

/* The alphabet's entry k, if one is as wide as the cluster. Where it is the
 * cluster's own letter without its accents, the cluster stays whole. */
static void set_letter(const Run *q, int i, const ArgandTextEffectSample *sample, ArgandTextPose *pose, int k)
{
    k = letter(q, k, sample->cluster.columns);
    if (k < 0 || (q->alphabet_points[k] == q->points[i] && q->alphabet[k].count != sample->cluster.glyph.count)) return;
    pose->glyph = (ArgandByteView){q->alphabet[k].bytes, q->alphabet[k].count};
}

static ArgandResult ink_of(const Run *q, int i, ArgandTimeUs elapsed, int trail, double hue, ArgandRgba *color, double *alpha)
{
    const ArgandTextTransitionInkSample s = {.index = (size_t)i, .now_us = q->start_us + elapsed, .hue_degrees = hue,
                                             .trail = trail != 0, .model = (ArgandTextTransitionModel)q->phase_model};
    return q->ink_fn(q->ink_user, &s, color, alpha);
}

typedef struct Pose { double x, y, alpha, hue; } Pose;

/* The pose relative to the cluster's settled cell. */
static ArgandResult pose_main(const Run *q, int i, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    const int alg = q->identity->algorithm, profile = q->identity->profile;
    const int hide = q->hide, column = sample->cluster.position.x;
    Pose out = {0, 0, 1, profile ? 0 : i * q->hue_spread};
    pose->offset = (ArgandPoint){0, 0};
    pose->recolor = true;
    pose->color = (ArgandCellStyle){.foreground = hue_shift(q->ink, out.hue), .background = {0}};
    if (q->points[i] == '\n') {
        pose->opacity = 0;
        return ARGAND_RESULT_OK;
    }
    if (q->ink_fn && (q->local || alg == 0 || sample->phase == ARGAND_FINISHED)) {
        double alpha = 1;
        const ArgandResult r = ink_of(q, i, sample->elapsed_us, 0, out.hue, &pose->color.foreground, &alpha);
        if (r != ARGAND_RESULT_OK) return r;
        pose->opacity = clamp((q->local ? 1 : hide ? 0 : 1) * alpha, 0, 1);
        if (q->local || alg == 0 || sample->phase == ARGAND_FINISHED) return ARGAND_RESULT_OK;
    }
    if (q->local || alg == 0 || sample->phase == ARGAND_FINISHED) {
        pose->opacity = q->local ? 1 : hide ? 0 : 1;
        return ARGAND_RESULT_OK;
    }
    const int source = q->phase_model == ARGAND_TEXT_TRANSITION_SOURCE;
    /* Milliseconds since this cluster's start. */
    const double age = sample->age_us / 1000.0, since = dmax(0, age);
    const double raw = sample->progress, p = ease(q, raw), away = hide ? p : 1 - p;
    const double r = rnd(q->seed, profile ? (uint32_t)i * 7 : (uint32_t)i + 811);
    const double b = rnd(q->seed, profile ? (uint32_t)i * 7 + 1 : (uint32_t)i + 1901);
    const bool wide = sample->cluster.columns != 1;
    bool gone = false;                  /* A wide cluster where a narrow one would be a space. */
    out.alpha = hide ? 1 - p : p;
    if (profile) {
        const double visibility = hide ? 1 - raw : raw, sign = hide ? 1 : -1;
        out.alpha = visibility;
        switch (alg) {
        case 1: out.alpha = eased(ARGAND_SMOOTH, visibility); break;
        case 2:
            out.x += (r - .5) * q->scatter * away + sind(raw * 180) * (b - .5) * q->wind;
            out.y += sign * q->distance * (.4 + b * .6) * away;
            out.alpha = hide ? dmin(1, (1 - raw) * 2) : dmin(1, raw * 3);
            break;
        case 3:
            if (age >= 0)
                set_letter(q, i, sample, pose, (int)(rnd(q->seed ^ (uint32_t)i,
                    (uint32_t)(since * q->scramble_hz / 1000)) * q->alphabet_count));
            out.alpha = hide ? 1 - raw : dmin(1, raw * 5);
            break;
        case 4: {
            const uint32_t target_glyph = hide ? ' ' : q->points[i];
            int target = -1, n = q->alphabet_count;
            for (int k = 0; k < n; k++) if (q->alphabet_points[k] == target_glyph) { target = k; break; }
            if (target < 0) { target = n; n++; }
            int total = (int)(sample->span_us / 1000.0 * q->scramble_hz / 1000 + .999999);
            if (total < 1) total = 1;
            const int steps = (int)(since * q->scramble_hz / 1000);
            const int start = ((target - total) % n + n) % n;
            const int index = (start + (steps < total ? steps : total)) % n;
            if (index != q->alphabet_count) set_letter(q, i, sample, pose, index);
            else if (hide) { set_mark(sample, pose, &space); gone = wide; }
            out.y += sind(since * q->scramble_hz * .18) * away * .35;
            out.alpha = hide ? 1 - raw : dmin(1, raw * 7);
            break;
        }
        case 5: case 6: out.x += (alg == 5 ? -1 : 1) * q->scatter * away; out.alpha = eased(ARGAND_SMOOTH, visibility); break;
        case 18: case 16:
            out.y += (alg == 18 ? 1 : -1) * q->distance * away * (hide ? -1 : 1);
            out.alpha = eased(ARGAND_SMOOTH, visibility);
            break;
        case 7: out.x += (hide ? -1 : 1) * (q->span + q->scatter) * away; break;
        case 19: out.x = (q->span - 1) * .5 + (column - (q->span - 1) * .5) * (1 - away) - column; break;
        case 9: {
            const double a = r * 360 + away * q->cycles * 360;
            out.x += cosd(a) * q->scatter * away;
            out.y += sind(a) * q->distance * away;
            out.hue = q->hue_spread * away;
            break;
        }
        case 20:
            out.x += sind((i % 3) * 120 + away * 360) * q->scatter * away;
            out.y += (i % 2 ? 1 : -1) * q->distance * away;
            out.hue = (i % 3 - 1) * q->hue_spread * away;
            break;
        case 21:
            out.y += sind(i * .55 * 180 / PI - away * 360) * q->distance * away;
            out.x += q->wind * away;
            break;
        case 22:
            out.x -= q->scatter * away;
            out.y -= sind(raw * 180) * q->distance * (.4 + r * .6);
            out.hue = away * q->hue_spread;
            break;
        case 8:
            out.x += sind(away * q->cycles * 360) * q->scatter * away;
            out.y += cosd(away * q->cycles * 360) * q->distance * away;
            break;
        case 23: out.x += (i % 2 ? 1 : -1) * q->scatter * away; out.y -= q->distance * sind(away * 90); break;
        case 24:
            out.x += (i % 2 ? 1 : -1) * q->scatter * away * .4;
            out.y += (i % 2 ? 1 : -1) * q->distance * away;
            break;
        default: break;
        }
    } else {
        switch (alg) {
        case 2:
            out.x += (r - .5) * q->scatter * 2 * away + sind(raw * 180) * q->wind * (b - .5);
            out.y -= q->distance * (.4 + .6 * b) * away;
            out.alpha = hide ? 1 - p : dmin(1, p * 2);
            break;
        case 16: {
            const double travel = source ? p : hide ? p : 1 - p;
            out.x += (r - .5) * q->scatter * travel + q->wind * travel * travel;
            out.y += q->distance * (.45 + .55 * b) * travel * travel;
            out.alpha = source ? 1 - p : hide ? 1 - p : p;
            break;
        }
        case 3: {
            const uint32_t tick = (uint32_t)(since * q->scramble_hz / 1000);
            set_letter(q, i, sample, pose, (int)(rnd(q->seed ^ ((uint32_t)(i + 1) * 919u), tick) * q->alphabet_count));
            out.alpha = hide ? 1 - p : dmin(1, p * 4);
            break;
        }
        case 4: {
            const int n = q->alphabet_count, start = (int)(r * n);
            const uint32_t glyph = hide ? ' ' : q->points[i];
            int target = 0;
            for (int k = 0; k < n; k++) if (q->alphabet_points[k] == glyph) { target = k; break; }
            const double steps = n * q->cycles + (target - start + n) % n, pos = start + raw * steps;
            set_letter(q, i, sample, pose, (int)pos % n);
            const double flip = .18 + .82 * fabs(cosd((pos - floor(pos)) * 180));
            out.alpha = (hide ? 1 - p : dmin(1, p * 4)) * (.65 + .35 * flip);
            break;
        }
        case 5: case 6: case 14: out.alpha = age < 0 ? (hide ? 1 : 0) : (hide ? 0 : 1); break;
        case 7: out.x += (hide ? -1 : 1) * (q->width + q->scatter) * away; out.alpha = hide ? 1 - p : dmin(1, p * 3); break;
        case 8: {
            const double a = r * 360 + raw * 360 * q->cycles;
            out.x += cosd(a) * q->scatter * away;
            out.y += sind(a) * q->distance * away * .5;
            out.alpha = hide ? 1 - p : dmin(1, p * 2);
            break;
        }
        case 9:
            out.x += (cosd(r * 360) * q->width * .7 + q->width * .5 - column) * away;
            out.y += sind(r * 360) * q->distance * away;
            out.alpha = hide ? 1 - p : dmin(1, p * 3);
            break;
        case 17: {
            const double travel = source ? p : hide ? p : 1 - p;
            out.x += (r - .5) * q->scatter * travel + sind((travel * 7 + b * 5) * 180 / PI) * travel;
            out.y += -q->distance * travel * (.3 + .7 * b) + q->distance * travel * travel * .8;
            if (travel > .3) set_mark(sample, pose, &ash[i % 4]);
            out.alpha = source ? 1 - p : hide ? 1 - p : p;
            break;
        }
        case 10:
            out.x += (i % 2 ? -1 : 1) * q->scatter * away;
            out.y += (i % 2 ? 1 : -1) * q->distance * away * .3;
            out.hue += sind(raw * 180) * 80;
            break;
        case 11:
            out.x += sind(raw * 180 * (2 + q->cycles) + r * 360) * q->scatter * away + q->wind * away;
            out.y += (hide ? 1 : -1) * q->distance * (.5 + .5 * b) * (hide ? p * p : 1 - p);
            out.alpha = hide ? 1 - p : dmin(1, p * 2.5);
            break;
        case 12:
            out.x += (i % 2 ? 1 : -1) * 2 * away;
            if (raw < .18) set_mark(sample, pose, &rule);
            out.alpha = hide ? 1 - p : dmin(1, p * 5);
            break;
        case 13:
            out.y += (hide ? 1 : -1) * q->distance * away + sind(raw * 540) * q->overshoot * q->distance * (1 - raw);
            break;
        case 15:
            out.x += (column < q->width * .5 ? -1 : 1) * q->scatter * away;
            out.alpha = hide ? 1 - p : dmin(1, p * 2);
            break;
        default: break;
        }
    }
    if (sample->phase == ARGAND_DELAYED) {
        if (profile) {
            out.alpha = hide ? 1 : 0;
            if (hide) { out.x = 0; out.y = 0; pose->glyph = sample->cluster.glyph; }
            else if (alg == 4) { set_mark(sample, pose, &space); gone = wide; }
        } else if (!hide) out.alpha = 0;
    }
    if (gone) out.alpha = 0;
    pose->offset = (ArgandPoint){out.x, out.y};
    pose->opacity = clamp(out.alpha, 0, 1);
    pose->color.foreground = hue_shift(q->ink, out.hue);
    if (q->ink_fn) {
        double alpha = 1;
        const ArgandResult r = ink_of(q, i, sample->elapsed_us, 0, out.hue, &pose->color.foreground, &alpha);
        if (r != ARGAND_RESULT_OK) return r;
        pose->opacity = clamp(pose->opacity * alpha, 0, 1);
    }
    return ARGAND_RESULT_OK;
}

static int has_trails(int alg) { return alg == 2 || alg == 22 || alg == 9 || alg == 8 || alg == 20; }

/* A same-time echo of a visible pose, behind its glyph. */
static ArgandResult pose_echo(const Run *q, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    const int alg = q->identity->algorithm, profile = q->identity->profile;
    if (!has_trails(alg) || (int)sample->trail > q->trail_length || (profile && sample->phase == ARGAND_FINISHED)) {
        pose->opacity = 0;
        return ARGAND_RESULT_OK;
    }
    const double raw = sample->progress, progress = profile ? ease(q, raw) : raw;
    const double away = q->hide ? progress : 1 - progress, ordinal = sample->trail;
    pose->offset.x -= q->wind * ordinal * .15;
    pose->offset.y -= (q->hide ? 1 : -1) * ordinal * .45;
    pose->opacity = clamp(pose->opacity * away / (ordinal + 2), 0, 1);
    return ARGAND_RESULT_OK;
}

/* ---- SOURCE_PAINT ---- */

static double ease_paint(const Run *q, double p)
{
    return q->easing == 5 ? (1 - argand_series_cos(PI * clamp(p, 0, 1))) / 2 : ease(q, p);
}

typedef struct PaintPose { double x, y, alpha, hue; uint32_t glyph; } PaintPose;

static uint32_t paint_glyph(const Run *q, uint32_t g)
{
    return g < 32 || (g >= 127 && g <= 159) ? (q->identity->profile || g == 10 ? 32 : '?') : g;
}

/* The alphabet's entry k as set_letter takes it, or the cluster's own point. */
static uint32_t paint_letter(const Run *q, int k, unsigned columns, uint32_t own)
{
    k = letter(q, k, columns);
    return k < 0 ? own : q->alphabet_points[k];
}

/* The pose in screen cells, of a cluster that begins at code point i and is
 * so many columns wide. glyph is its own first point or a mark of its width. */
static PaintPose paint_pose(const Run *q, int i, unsigned columns, double age, int reduced)
{
    const int alg = q->identity->algorithm, profile = q->identity->profile, hide = q->hide;
    PaintPose out = {q->x + q->column[i], q->y + q->row[i], 1, 0, q->points[i]};
    if (profile) { out.x = q->x + q->run[i]; out.y = q->y; }
    double delay, duration;
    timing(q, i, &delay, &duration);
    const double raw = age < delay ? 0 : duration == 0 ? 1 : clamp((age - delay) / duration, 0, 1);
    const double p = ease_paint(q, raw), away = hide ? p : 1 - p;
    if (!profile) out.hue = i * q->hue_spread;
    out.glyph = paint_glyph(q, out.glyph);
    if (q->local || reduced || alg == 0) { out.alpha = q->local ? 1 : hide ? 0 : 1; return out; }
    if (raw >= 1) { out.alpha = hide ? 0 : 1; return out; }
    const double r = rnd(q->seed, profile ? (uint32_t)i * 7 : (uint32_t)i + 811);
    const double b = rnd(q->seed, profile ? (uint32_t)i * 7 + 1 : (uint32_t)i + 1901);
    const double tx = out.x, ty = out.y;
    out.alpha = hide ? 1 - p : p;
    if (profile) {
        const double visibility = hide ? 1 - raw : raw, sign = hide ? 1 : -1;
        out.alpha = visibility;
        switch (alg) {
        case 1: out.alpha = eased(ARGAND_SMOOTH, visibility); break;
        case 2:
            out.x += (r - .5) * q->scatter * away + ssin(raw * 180) * (b - .5) * q->wind;
            out.y += sign * q->distance * (.4 + b * .6) * away;
            out.alpha = hide ? dmin(1, (1 - raw) * 2) : dmin(1, raw * 3);
            break;
        case 3:
            if (age >= delay)
                out.glyph = paint_letter(q, (int)(rnd(q->seed ^ (uint32_t)i, (uint32_t)((age - delay) * q->scramble_hz / 1000)) * q->alphabet_count), columns, out.glyph);
            out.alpha = hide ? 1 - raw : dmin(1, raw * 5);
            break;
        case 4: {
            const uint32_t target_glyph = hide ? ' ' : out.glyph;
            int target = -1, n = q->alphabet_count;
            for (int k = 0; k < n; k++) if (q->alphabet_points[k] == target_glyph) { target = k; break; }
            if (target < 0) { target = n; n++; }
            int total = (int)(duration * q->scramble_hz / 1000 + .999999);
            if (total < 1) total = 1;
            const int steps = (int)(dmax(0, age - delay) * q->scramble_hz / 1000), start = ((target - total) % n + n) % n;
            const int index = (start + (steps < total ? steps : total)) % n;
            out.glyph = index == q->alphabet_count ? target_glyph : paint_letter(q, index, columns, out.glyph);
            out.y += ssin(dmax(0, age - delay) * q->scramble_hz * .18) * away * .35;
            out.alpha = hide ? 1 - raw : dmin(1, raw * 7);
            break;
        }
        case 5: case 6: out.x += (alg == 5 ? -1 : 1) * q->scatter * away; out.alpha = eased(ARGAND_SMOOTH, visibility); break;
        case 18: case 16: out.y += (alg == 18 ? 1 : -1) * q->distance * away * (hide ? -1 : 1); out.alpha = eased(ARGAND_SMOOTH, visibility); break;
        case 7: out.x += (hide ? -1 : 1) * (q->span + q->scatter) * away; break;
        case 19: out.x = q->x + (q->span - 1) * .5 + (q->run[i] - (q->span - 1) * .5) * (1 - away); break;
        case 9: {
            const double a = r * 360 + away * q->cycles * 360;
            out.x += scos(a) * q->scatter * away;
            out.y += ssin(a) * q->distance * away;
            out.hue = q->hue_spread * away;
            break;
        }
        case 20:
            out.x += ssin((i % 3) * 120 + away * 360) * q->scatter * away;
            out.y += (i % 2 ? 1 : -1) * q->distance * away;
            out.hue = (i % 3 - 1) * q->hue_spread * away;
            break;
        case 21: out.y += ssin(i * .55 * 180 / PI - away * 360) * q->distance * away; out.x += q->wind * away; break;
        case 22:
            out.x -= q->scatter * away;
            out.y -= ssin(raw * 180) * q->distance * (.4 + r * .6);
            out.hue = away * q->hue_spread;
            break;
        case 8:
            out.x += ssin(away * q->cycles * 360) * q->scatter * away;
            out.y += scos(away * q->cycles * 360) * q->distance * away;
            break;
        case 23: out.x += (i % 2 ? 1 : -1) * q->scatter * away; out.y -= q->distance * ssin(away * 90); break;
        case 24: out.x += (i % 2 ? 1 : -1) * q->scatter * away * .4; out.y += (i % 2 ? 1 : -1) * q->distance * away; break;
        default: break;
        }
    } else {
        switch (alg) {
        case 2:
            out.x += (r - .5) * q->scatter * 2 * away + ssin(raw * 180) * q->wind * (b - .5);
            out.y -= q->distance * (.4 + .6 * b) * away;
            out.alpha = hide ? 1 - p : dmin(1, p * 2);
            break;
        case 16:
            out.x += (r - .5) * q->scatter * p + q->wind * p * p;
            out.y += q->distance * (.45 + .55 * b) * p * p;
            out.alpha = 1 - p;
            break;
        case 3: {
            const uint32_t tick = (uint32_t)(dmax(0, age - delay) * q->scramble_hz / 1000);
            out.glyph = paint_letter(q, (int)(rnd(q->seed ^ ((uint32_t)(i + 1) * 919u), tick) * q->alphabet_count), columns, out.glyph);
            out.alpha = hide ? 1 - p : dmin(1, p * 4);
            break;
        }
        case 4: {
            const int n = q->alphabet_count, start = (int)(r * n);
            const uint32_t glyph = hide ? ' ' : out.glyph;
            int target = 0;
            for (int k = 0; k < n; k++) if (q->alphabet_points[k] == glyph) { target = k; break; }
            const double steps = n * q->cycles + (target - start + n) % n, pos = start + raw * steps;
            out.glyph = paint_letter(q, (int)pos % n, columns, out.glyph);
            const double flip = .18 + .82 * fabs(scos((pos - floor(pos)) * 180));
            out.alpha = (hide ? 1 - p : dmin(1, p * 4)) * (.65 + .35 * flip);
            break;
        }
        case 5: case 6: case 14: out.alpha = age < delay ? (hide ? 1 : 0) : (hide ? 0 : 1); break;
        case 7: out.x += (hide ? -1 : 1) * (q->width + q->scatter) * away; out.alpha = hide ? 1 - p : dmin(1, p * 3); break;
        case 8: {
            const double a = r * 360 + raw * 360 * q->cycles;
            out.x += scos(a) * q->scatter * away;
            out.y += ssin(a) * q->distance * away * .5;
            out.alpha = hide ? 1 - p : dmin(1, p * 2);
            break;
        }
        case 9:
            out.x += (scos(r * 360) * q->width * .7 + q->width * .5 - q->column[i]) * away;
            out.y += ssin(r * 360) * q->distance * away;
            out.alpha = hide ? 1 - p : dmin(1, p * 3);
            break;
        case 17:
            out.x += (r - .5) * q->scatter * p + ssin((p * 7 + b * 5) * 180 / PI) * p;
            out.y += -q->distance * p * (.3 + .7 * b) + q->distance * p * p * .8;
            if (p > .3 && columns == 1) out.glyph = ash_points[i % 4];
            out.alpha = 1 - p;
            break;
        case 10:
            out.x += (i % 2 ? -1 : 1) * q->scatter * away;
            out.y += (i % 2 ? 1 : -1) * q->distance * away * .3;
            out.hue += ssin(raw * 180) * 80;
            break;
        case 11:
            out.x += ssin(raw * 180 * (2 + q->cycles) + r * 360) * q->scatter * away + q->wind * away;
            out.y += (hide ? 1 : -1) * q->distance * (.5 + .5 * b) * (hide ? p * p : 1 - p);
            out.alpha = hide ? 1 - p : dmin(1, p * 2.5);
            break;
        case 12: out.x += (i % 2 ? 1 : -1) * 2 * away; if (raw < .18 && columns == 1) out.glyph = 0x2500; out.alpha = hide ? 1 - p : dmin(1, p * 5); break;
        case 13: out.y += (hide ? 1 : -1) * q->distance * away + ssin(raw * 540) * q->overshoot * q->distance * (1 - raw); break;
        case 15: out.x += (i % q->width < q->width * .5 ? -1 : 1) * q->scatter * away; out.alpha = hide ? 1 - p : dmin(1, p * 2); break;
        default: break;
        }
    }
    if (age < delay) {
        if (profile) {
            out.alpha = hide ? 1 : 0;
            if (hide) { out.x = tx; out.y = ty; out.glyph = paint_glyph(q, q->points[i]); out.hue = 0; }
            else if (alg == 4) out.glyph = ' ';
        } else if (!hide) out.alpha = 0;
    }
    if (columns != 1 && out.glyph == ' ') out.alpha = 0;
    out.alpha = clamp(out.alpha, 0, 1);
    return out;
}

/* A trail layer of a sequenced run: false when the layer does not exist. */
static int paint_trail(const Run *q, int i, unsigned columns, int trail, double age, PaintPose *out)
{
    const int alg = q->identity->algorithm, profile = q->identity->profile;
    if (trail >= q->trail_length || q->local || !has_trails(alg)) return 0;
    double delay, duration;
    timing(q, i, &delay, &duration);
    const double raw = age < delay ? 0 : duration == 0 ? 1 : clamp((age - delay) / duration, 0, 1);
    if (profile && raw >= 1) return 0;
    const double progress = profile ? ease(q, raw) : raw, away = q->hide ? progress : 1 - progress;
    *out = paint_pose(q, i, columns, age, 0);
    const int ordinal = trail + 1;
    out->x -= q->wind * ordinal * .15;
    out->y -= (q->hide ? 1 : -1) * ordinal * .45;
    out->alpha = clamp(out->alpha * away / (ordinal + 2), 0, 1);
    return 1;
}

static ArgandResult wheel(double lightness, double chroma, double hue, ArgandRgba *out);

static ArgandResult paint_ink(const Run *q, int index, ArgandTimeUs elapsed, int trail, double hue, ArgandRgba *color, double *alpha)
{
    const ArgandTimeUs now_us = q->start_us + elapsed;
    const ArgandResult stock = wheel(.83, .1, index * 13 + (trail ? 0 : (double)(now_us * 12) / 1000000.0) + hue, color);
    *alpha = 1;
    if (q->ink_fn) {
        if (stock) *color = q->ink;
        return ink_of(q, index, elapsed, trail, hue, color, alpha);
    }
    return stock;
}

static ArgandResult paint_transform(Run *q, int i, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    const int reduced = sample->motion == ARGAND_MOTION_REDUCED;
    const double age = (double)sample->elapsed_us / 1000.0;
    const unsigned columns = sample->cluster.columns;
    PaintPose p;
    pose->opacity = 0;
    pose->stamp = false;
    pose->placed = true;
    if (sample->trail) {
        if (reduced || !q->identity->profile || columns != 1 ||
            !paint_trail(q, i, columns, (int)sample->trail - 1, age, &p)) return ARGAND_RESULT_OK;
        p.glyph = 0xb7;
    } else {
        p = paint_pose(q, i, columns, age, reduced);
        if (!(p.alpha > 0)) return ARGAND_RESULT_OK;
    }
    if (q->identity->profile && q->screen_columns && q->screen_rows) {
        int wrap = q->screen_columns - 10;
        if (wrap < 10) wrap = 10;
        const int run = q->run[i];
        p.x = p.x - run + run % wrap;
        p.y += (run / wrap) * 3;
        if (p.y < 5 || p.y >= q->screen_rows - 8) return ARGAND_RESULT_OK;
    }
    double alpha = 1;
    ArgandRgba color;
    const ArgandResult r = paint_ink(q, i, sample->elapsed_us, sample->trail != 0, p.hue, &color, &alpha);
    if (r != ARGAND_RESULT_OK) return r;
    const Glyph *shown = sample->trail ? &dot : &q->shown[i];
    if (!sample->trail) q->shown[i] = encode(p.glyph);
    pose->glyph = (ArgandByteView){shown->bytes, shown->count};
    /* A cluster of several code points is drawn whole, not as its first. */
    if (!sample->trail && p.glyph == q->points[i] && p.glyph >= 32 && shown->count != sample->cluster.glyph.count)
        pose->glyph = sample->cluster.glyph;
    pose->offset = (ArgandPoint){p.x, p.y};
    pose->opacity = clamp(p.alpha * alpha, 0, 1);
    pose->stamp = true;
    pose->recolor = true;
    pose->color = (ArgandCellStyle){.foreground = color, .background = {0}};
    return ARGAND_RESULT_OK;
}

/* ---- letters on a path ---- */

/* The path is the effect's own; what is left to lay on is an ink or a hue of the options, and the text's own colors over a span's. */
static ArgandResult path_ink(const Run *q, int i, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    const double hue = q->hue_spread * sample->travel;
    if (!q->path->inked) {
        pose->hue_degrees += hue;
        pose->own_style = true;
        return ARGAND_RESULT_OK;
    }
    pose->recolor = true;
    pose->color = (ArgandCellStyle){.foreground = hue_shift(q->ink, hue), .background = {0}};
    if (!q->ink_fn) return ARGAND_RESULT_OK;
    double alpha = 1;
    const ArgandResult r = ink_of(q, i, sample->elapsed_us, 0, hue, &pose->color.foreground, &alpha);
    if (r == ARGAND_RESULT_OK) pose->opacity = clamp(pose->opacity * alpha, 0, 1);
    return r;
}

static void path_effect(Run *q, ArgandTextEffect *effect)
{
    *effect = (ArgandTextEffect){.visibility = q->hide ? ARGAND_TEXT_HIDE : ARGAND_TEXT_REVEAL, .seed = q->seed, .hue = ARGAND_TEXT_HUE_OKLAB,
                                 .transform = argand_text_transition_transform, .context = q, .transform_all = true};
    if (q->local) {
        effect->visibility = ARGAND_TEXT_VISIBLE;
        return;
    }
    effect->delay_us = q->delay_us;
    effect->schedule = (ArgandTrackSchedule){.jitter_us = q->jitter_us, .batch_size = (uint64_t)q->batch, .seed = q->seed};
    effect->order_reverse = q->reverse;
    effect->trails = (ArgandTextTrails){.count = (uint32_t)q->trail_length, .spacing_us = 40000, .decay = .5};
    if (q->path->scramble)
        effect->glyphs = (ArgandTextGlyphEffect){.kind = ARGAND_TEXT_SCRAMBLE, .alphabet = q->path->alphabet, .count = (size_t)q->alphabet_count,
                                                 .interval_us = (ArgandTimeUs)(1000000 / q->scramble_hz)};
    argand_text_transition_path_lay_(q->path->index, &q->path->tune, &q->path->store, effect);
}

/* What the options change in the stock's data; what they leave alone stays the stock's. */
static void tune_path(Run *q, const ArgandTextTransitionOptions *o)
{
    static const ArgandEasing easings[] = {ARGAND_LINEAR, ARGAND_LINEAR, ARGAND_EASE_IN, ARGAND_EASE_OUT, ARGAND_SMOOTHER, ARGAND_SINE,
                                           ARGAND_STEP_END, ARGAND_CUBIC_IN_OUT, ARGAND_SPRING, ARGAND_BOUNCE_OUT, ARGAND_SPRING};
    const uint32_t set = o->set;
    ArgandTextTransitionPathTune *tune = &q->path->tune;
    *tune = (ArgandTextTransitionPathTune){.across = q->scatter / 8, .down = q->distance / 13,
        .turned = set & ARGAND_TEXT_TRANSITION_SET_CYCLES, .turns = (int32_t)floor(q->cycles + .5),
        .eased = o->easing != ARGAND_TEXT_TRANSITION_EASE_SMOOTH, .easing = easings[o->easing],
        .timed = set & ARGAND_TEXT_TRANSITION_SET_DURATION, .duration_us = q->duration_us ? q->duration_us : 1,
        .staggered = set & ARGAND_TEXT_TRANSITION_SET_STAGGER, .stagger_us = q->stagger_us, .random = o->random_order};
    /* The formulas' stock is not a path's. */
    if (set & ARGAND_TEXT_TRANSITION_SET_WIND) tune->wind = q->wind;
    if (set & ARGAND_TEXT_TRANSITION_SET_VARIATION) tune->variation = q->variation;
    if (!(set & ARGAND_TEXT_TRANSITION_SET_HUE_SPREAD)) q->hue_spread = 0;
    if (!(set & ARGAND_TEXT_TRANSITION_SET_TRAILS)) q->trail_length = 0;
    q->path->inked = o->ink.alpha || o->ink_at;
    q->path->scramble = (o->alphabet.count || set & ARGAND_TEXT_TRANSITION_SET_SCRAMBLE) && q->scramble_hz > 0;
    for (int k = 0; k < q->alphabet_count; ++k)
        q->path->alphabet[k] = (ArgandByteView){q->alphabet[k].bytes, q->alphabet[k].count};
}

ArgandResult argand_text_transition_transform(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    if (!context || !sample || !pose) return ARGAND_RESULT_INVALID_ARGUMENT;
    Run *q = context;
    int i;
    const ArgandResult r = point_index(q, sample, &i);
    if (r) return r;
    pose->keep_spans = q->keep_spans;
    if (q->path) return path_ink(q, i, sample, pose);
    if (q->phase_model == ARGAND_TEXT_TRANSITION_SOURCE_PAINT) return paint_transform(q, i, sample, pose);
    return sample->trail ? pose_echo(q, sample, pose) : pose_main(q, i, sample, pose);
}

ArgandResult argand_text_transition_effect(ArgandTextTransition *q, ArgandTextEffect *effect)
{
    if (!q || !effect) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (q->path) {
        path_effect(q, effect);
        return ARGAND_RESULT_OK;
    }
    const int paint = q->phase_model == ARGAND_TEXT_TRANSITION_SOURCE_PAINT;
    *effect = (ArgandTextEffect){
        .visibility = q->hide ? ARGAND_TEXT_HIDE : ARGAND_TEXT_REVEAL,
        .seed = q->seed,
        .trails = {.count = paint && !q->identity->profile ? 0 : (uint32_t)q->trail_length, .decay = 1,
                   .mode = paint ? ARGAND_TEXT_TRAIL_ECHO_RISING : ARGAND_TEXT_TRAIL_ECHO},
        .transform = argand_text_transition_transform, .context = q, .schedule_hook = argand_text_transition_schedule,
        .transform_all = true, .ink = ARGAND_TEXT_INK_FLATTEN, .rounding = paint ? ARGAND_TEXT_ROUND_FLOOR : ARGAND_TEXT_ROUND_HALF_UP,
        .mix = paint ? (ArgandMixRules){.rounding = ARGAND_MIX_ROUND_WEIGHTED, .flatten = ARGAND_FLATTEN_HALF_BLOCKS} : (ArgandMixRules){0},
    };
    return ARGAND_RESULT_OK;
}

/* ---- enumeration ---- */

size_t argand_text_transition_count(void) { return IDENTITY_COUNT + argand_text_transition_path_count_(); }

ArgandResult argand_text_transition_info(size_t index, ArgandTextTransitionInfo *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_text_transition_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    if (index >= IDENTITY_COUNT) {
        *out = (ArgandTextTransitionInfo){.profile = ARGAND_TEXT_TRANSITION_SEQUENCED, .path = true};
        argand_text_transition_path_info_(index - IDENTITY_COUNT, &out->name, &out->description);
        return ARGAND_RESULT_OK;
    }
    const Identity *d = &identities[index];
    *out = (ArgandTextTransitionInfo){.name = d->name, .description = d->description,
                                      .profile = d->profile ? ARGAND_TEXT_TRANSITION_SEQUENCED : ARGAND_TEXT_TRANSITION_SCATTERED,
                                      .trails = has_trails(d->algorithm) != 0,
                                      .source_travel = !d->profile && (d->algorithm == 16 || d->algorithm == 17)};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_transition_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandTextTransitionInfo info;
    for (size_t i = 0; argand_text_transition_info(i, &info) == ARGAND_RESULT_OK; ++i)
        if (!strcmp(name, info.name)) {
            *index = i;
            return ARGAND_RESULT_OK;
        }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

/* ---- creation ---- */

static int finite_in(double v, double lo, double hi) { return v == v && v >= lo && v <= hi; }

static ArgandResult validate(const ArgandTextTransitionOptions *o)
{
    if (o->set & ~(uint32_t)0xfff) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((unsigned)o->easing > ARGAND_TEXT_TRANSITION_EASE_SPRING || (unsigned)o->model > ARGAND_TEXT_TRANSITION_SOURCE_PAINT)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((o->alphabet.count && !o->alphabet.data) || (o->ink_user && !o->ink_at)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->duration_us > 60000000 || o->delay_us > 60000000 || o->stagger_us > 10000000 || o->jitter_us > 10000000 ||
        !finite_in(o->distance, 0, 100) || !finite_in(o->scatter, 0, 120) || !finite_in(o->variation, 0, 2) ||
        !finite_in(o->wind, -100, 100) || !finite_in(o->overshoot, 0, 3) || !finite_in(o->cycles, 0, 50) ||
        !finite_in(o->scramble_hz, 0, 120) || !finite_in(o->hue_spread, -360, 360) || o->trail_length > 8 ||
        o->batch > 128 || o->width > INT32_MAX || o->screen.columns > INT32_MAX || o->screen.rows > INT32_MAX ||
        o->start_us > INT64_MAX)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (o->alphabet.count) {
        const int n = decode(o->alphabet.data, o->alphabet.count, NULL, 0);
        if (n > MAX_ALPHABET) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    return ARGAND_RESULT_OK;
}

/* Block layout: the record, then each array, 8-byte aligned. */
static size_t up8(size_t n) { return (n + 7) & ~(size_t)7; }

typedef struct Layout { size_t points, rank, at_byte, column, row, run, shown, order, keys, path, total; } Layout;

static Layout layout_of(size_t count, size_t text_bytes, bool path)
{
    Layout l;
    size_t at = up8(sizeof(Run));
    l.points = at; at += up8(count * sizeof(uint32_t));
    l.rank = at; at += up8(count * sizeof(int));
    l.at_byte = at; at += up8((text_bytes + 1) * sizeof(int));
    l.column = at; at += up8(count * sizeof(int));
    l.row = at; at += up8(count * sizeof(int));
    l.run = at; at += up8(count * sizeof(int));
    l.shown = at; at += up8(count * sizeof(Glyph));
    l.order = at; at += up8(count * 2 * sizeof(int));
    l.keys = at; at += up8(count * sizeof(double));
    l.path = at; at += path ? up8(sizeof(struct PathRun)) : 0;
    l.total = at;
    return l;
}

ArgandResult argand_text_transition_measure_(const char *name, ArgandByteView text, const ArgandTextTransitionOptions *options, size_t *bytes)
{
    size_t index;
    if (!bytes || (text.count && !text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = argand_text_transition_find(name, &index);
    if (r) return r;
    const ArgandTextTransitionOptions stock = {0};
    if ((r = validate(options ? options : &stock))) return r;
    if (text.count > (size_t)MAX_POINTS * 4) return ARGAND_RESULT_OUT_OF_RANGE;
    const int count = decode(text.data, text.count, NULL, 0);
    if (count > MAX_POINTS) return ARGAND_RESULT_OUT_OF_RANGE;
    *bytes = layout_of((size_t)count, text.count, index >= IDENTITY_COUNT).total;
    return ARGAND_RESULT_OK;
}

/* Rank keys sort by value, then index: the rank of i is how many keys sort before it. */
static void sort_by_key(int *order, int *scratch, const double *keys, int n)
{
    for (int width = 1; width < n; width *= 2) {
        for (int lo = 0; lo < n; lo += 2 * width) {
            const int mid = lo + width < n ? lo + width : n, hi = lo + 2 * width < n ? lo + 2 * width : n;
            int a = lo, b = mid, k = lo;
            while (a < mid && b < hi) {
                const int x = order[a], y = order[b];
                scratch[k++] = keys[y] < keys[x] || (keys[y] == keys[x] && y < x) ? order[b++] : order[a++];
            }
            while (a < mid) scratch[k++] = order[a++];
            while (b < hi) scratch[k++] = order[b++];
        }
        memcpy(order, scratch, (size_t)n * sizeof *order);
    }
}

/* Give every code point the place of its cluster: a letter and its accents
 * share one, and a wide cluster takes two columns. Text that is not UTF-8
 * is laid out a code point a column. */
static void lay_out(Run *q, ArgandByteView text)
{
    ArgandGraphemeIterator it;
    bool clusters = argand_grapheme_iterator_init(&it, text) == ARGAND_RESULT_OK;
    for (int i = 0, row = 0, col = 0; i < q->count;) {
        ArgandByteSpan span = {0};
        int points = 1, columns = 1;
        if (clusters && (argand_grapheme_iterator_next(&it, &span, &clusters) != ARGAND_RESULT_OK)) clusters = false;
        if (clusters) {
            points = (span.end < text.count ? q->point_at_byte[span.end] : q->count) - i;
            if (points < 1) points = 1;
            columns = columns_of((ArgandByteView){text.data + span.begin, span.end - span.begin});
        }
        const bool line = q->points[i + points - 1] == '\n';
        if (line) columns = points;                 /* A line's end takes an index, as any point does. */
        if (col && col + (line ? 1 : columns) > q->width) { row++; col = 0; }
        for (int k = 0; k < points; ++k, ++i) { q->column[i] = col; q->row[i] = row; q->run[i] = q->span; }
        q->span += columns;
        if (line) { row++; col = 0; } else col += columns;
    }
}

ArgandResult argand_text_transition_build_(void *memory, size_t bytes, const char *name, uint32_t seed, ArgandByteView text,
                                           const ArgandTextTransitionOptions *options)
{
    size_t need = 0, index = 0;
    ArgandResult r = argand_text_transition_measure_(name, text, options, &need);
    if (r) return r;
    if (!memory || bytes < need) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    argand_text_transition_find(name, &index);
    const ArgandTextTransitionOptions stock = {0};
    const ArgandTextTransitionOptions *o = options ? options : &stock;
    const int count = decode(text.data, text.count, NULL, 0);
    const bool path = index >= IDENTITY_COUNT;
    const Layout l = layout_of((size_t)count, text.count, path);
    char *base = memory;
    memset(base, 0, l.total);
    Run *q = memory;
    const Identity *identity = path ? &path_identity : &identities[index];
    const int p = identity->profile;
    q->identity = identity;
    q->points = (uint32_t *)(void *)(base + l.points);
    q->rank = (int *)(void *)(base + l.rank);
    q->point_at_byte = (int *)(void *)(base + l.at_byte);
    q->column = (int *)(void *)(base + l.column);
    q->row = (int *)(void *)(base + l.row);
    q->run = (int *)(void *)(base + l.run);
    q->shown = (Glyph *)(void *)(base + l.shown);
    q->seed = seed;
    q->x = o->position.x;
    q->y = o->position.y;
    q->width = o->width ? (int)o->width : 100;
    q->batch = o->batch ? (int)o->batch : 1;
    static const int easings[] = {3, 0, 1, 2, 4, 5, 6, 7, 8, 9, 10};
    q->easing = easings[o->easing];
    const uint32_t set = o->set;
#define PICK(bit, member, stock_value) ((set & ARGAND_TEXT_TRANSITION_SET_##bit) ? (o->member) : (stock_value))
    q->duration_us = PICK(DURATION, duration_us, 1200000);
    q->stagger_us = PICK(STAGGER, stagger_us, p ? 28000 : 24000);
    q->jitter_us = PICK(JITTER, jitter_us, p ? 0 : 360000);
    q->delay_us = o->delay_us;
    q->distance = PICK(DISTANCE, distance, p ? 13 : 18);
    q->scatter = PICK(SCATTER, scatter, p ? 8 : 5);
    q->variation = PICK(VARIATION, variation, p ? .55 : .4);
    q->wind = PICK(WIND, wind, p ? 2 : 1.3);
    q->cycles = PICK(CYCLES, cycles, p ? 1.5 : 3);
    q->overshoot = PICK(OVERSHOOT, overshoot, p ? 1.2 : .2);
    q->scramble_hz = PICK(SCRAMBLE, scramble_hz, p ? 18 : 24);
    q->hue_spread = PICK(HUE_SPREAD, hue_spread, p ? 110 : 10);
    q->trail_length = (int)PICK(TRAILS, trail_length, p ? 2u : 0u);
#undef PICK
    q->hide = o->hide;
    q->reverse = o->reverse_order;
    q->random_order = o->random_order;
    q->local = o->local;
    q->phase_model = (int)o->model;
    q->screen_columns = (int)o->screen.columns;
    q->screen_rows = (int)o->screen.rows;
    q->start_us = o->start_us;
    q->ink = o->ink.alpha ? o->ink : (ArgandRgba){0x71, 0xc2, 0xbc, 255};
    q->ink_fn = o->ink_at;
    q->ink_user = o->ink_user;
    q->keep_spans = o->keep_spans;
    if (o->alphabet.count) q->alphabet_count = decode(o->alphabet.data, o->alphabet.count, q->alphabet_points, MAX_ALPHABET);
    else
        for (const char *a = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; *a; ++a) q->alphabet_points[q->alphabet_count++] = (uint8_t)*a;
    for (int k = 0; k < q->alphabet_count; ++k) {
        q->alphabet[k] = encode(q->alphabet_points[k]);
        q->alphabet_columns[k] = columns_of((ArgandByteView){q->alphabet[k].bytes, q->alphabet[k].count});
    }
    if (path) {
        q->path = (struct PathRun *)(void *)(base + l.path);
        q->path->index = index - IDENTITY_COUNT;
        tune_path(q, o);
    }
    /* Code points, the point of each byte, the layout and the ranks. */
    q->text_bytes = text.count;
    q->count = decode(text.data, text.count, q->points, count);
    for (size_t at = 0, i = 0; at < text.count; ++i) {
        const unsigned char c = (unsigned char)text.data[at];
        const size_t n = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        for (size_t k = 0; k < n && at + k <= text.count; ++k) q->point_at_byte[at + k] = (int)i;
        at += n;
    }
    lay_out(q, text);
    if (q->random_order) {
        int *order = (int *)(void *)(base + l.order), *scratch = order + q->count;
        double *keys = (double *)(void *)(base + l.keys);
        for (int i = 0; i < q->count; ++i) { order[i] = i; keys[i] = rnd(q->seed, (uint32_t)i); }
        sort_by_key(order, scratch, keys, q->count);
        for (int k = 0; k < q->count; ++k) q->rank[order[k]] = k;
    } else
        for (int i = 0; i < q->count; ++i) q->rank[i] = identity->algorithm == 6 ? q->count - 1 - i : i;
    if (q->reverse)
        for (int i = 0; i < q->count; ++i) q->rank[i] = q->count - 1 - q->rank[i];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_transition_create(const ArgandAllocator *allocator, const char *name, uint32_t seed, ArgandByteView text,
                                           const ArgandTextTransitionOptions *options, ArgandTextTransition **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    size_t bytes;
    ArgandResult r = argand_text_transition_measure_(name, text, options, &bytes);
    if (r) return r;
    void *memory = argand_allocate(&a, bytes, 8);
    if (!memory) return ARGAND_RESULT_ALLOCATION_FAILED;
    if ((r = argand_text_transition_build_(memory, bytes, name, seed, text, options))) {
        argand_release(&a, memory, bytes, 8);
        return r;
    }
    ArgandTextTransition *t = memory;
    t->allocator = a;
    t->bytes = bytes;
    *out = t;
    return ARGAND_RESULT_OK;
}

void argand_text_transition_destroy(ArgandTextTransition *transition)
{
    if (!transition || !transition->bytes) return;
    const ArgandAllocator a = transition->allocator;
    argand_release(&a, transition, transition->bytes, 8);
}

/* ---- color ---- */

ArgandResult argand_text_transition_hue(ArgandRgba color, double degrees, ArgandRgba *out)
{
    if (!out || !(degrees == degrees) || degrees > 1e15 || degrees < -1e15) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = hue_shift(color, degrees);
    return ARGAND_RESULT_OK;
}

/* floor for |value| below 2^53, larger values as they are. */
static double floor_number(double value)
{
    if (value >= 9007199254740992.0 || value <= -9007199254740992.0) return value;
    const int64_t integer = (int64_t)value;
    return (double)(integer - (value < (double)integer));
}

static ArgandResult wheel(double lightness, double chroma, double hue, ArgandRgba *out)
{
    if (!(lightness >= 0 && lightness <= 1) || !(chroma >= 0 && chroma <= .4) || !(hue >= -9007199254740991.0 && hue <= 9007199254740991.0))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    double rounded = floor_number(hue + .5);
    rounded -= 360 * floor_number(rounded / 360);
    if (rounded < 0) rounded += 360;
    if (rounded >= 360) rounded = 0;
    const uint32_t rgb = wheel_oklch((int32_t)floor_number(lightness * 1000 + .5), (int32_t)floor_number(chroma * 10000 + .5),
                                     (int32_t)rounded * 1000);
    *out = (ArgandRgba){(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, 255};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_transition_wheel(double lightness, double chroma, double hue_degrees, ArgandRgba *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    return wheel(lightness, chroma, hue_degrees, out);
}
