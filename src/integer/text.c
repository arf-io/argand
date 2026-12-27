// SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0
/* The stock text transitions of src/text_transition.c (the canonical and
 * SOURCE models) and, for cells, what src/text_effect.c and src/text_paint.c do
 * with their poses. Positions and fractions are Q24, times are microseconds in
 * Q16, hues are thousandths of a degree. */
#include "internal.h"

enum { SCATTERED, SEQUENCED };

/* Argand's identities in its order: the profile and the algorithm. */
static const struct { char name[19]; uint8_t profile, algorithm; } identities[] = {
    {"direct-ink", 0, 0}, {"ink-dissolve", 0, 1}, {"glyph-rain", 0, 2}, {"cipher-resolve", 0, 3},
    {"station-board", 0, 4}, {"ribbon-left", 0, 5}, {"ribbon-right", 0, 6}, {"travelling-line", 0, 7},
    {"satellite-type", 0, 8}, {"star-map-type", 0, 9}, {"prism-stitch", 0, 10}, {"gravity-loom", 0, 11},
    {"scanline-type", 0, 12}, {"elastic-type", 0, 13}, {"keystep", 0, 14}, {"curtain-type", 0, 15},
    {"glyph-fall", 0, 16}, {"ash-type", 0, 17},
    {"instant-ink", 1, 0}, {"velvet-dissolve", 1, 1}, {"skyfall-type", 1, 2}, {"static-resolve", 1, 3},
    {"departure-board", 1, 4}, {"weft-left", 1, 5}, {"weft-right", 1, 6}, {"rising-ink", 1, 18},
    {"falling-ink", 1, 16}, {"ticker-type", 1, 7}, {"iris-type", 1, 19}, {"constellation-type", 1, 9},
    {"prism-weave", 1, 20}, {"ink-tide", 1, 21}, {"comet-stitch", 1, 22}, {"orbital-type", 1, 8},
    {"folded-type", 1, 23}, {"zipper-type", 1, 24},
};
#define IDENTITIES ((uint32_t)(sizeof identities / sizeof *identities))

/* .55 radians and one radian as Q32 turns. */
#define TURN_PER_TIDE_GLYPH UINT32_C(375960902)
#define TURN_PER_RADIAN INT64_C(683565276)

static const char stock_alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

uint32_t argand_int_text_count(void) { return IDENTITIES; }

const char *argand_int_text_name(uint32_t index) { return index < IDENTITIES ? identities[index].name : NULL; }

ArgandIntResult argand_int_text_find(const char *name, uint32_t *index)
{
    if (!name || !index) return ARGAND_INT_INVALID_ARGUMENT;
    for (uint32_t i = 0; i < IDENTITIES; i++) {
        uint32_t n = 0;
        while (identities[i].name[n] && identities[i].name[n] == name[n]) n++;
        if (identities[i].name[n] == name[n]) { *index = i; return ARGAND_INT_OK; }
    }
    return ARGAND_INT_INVALID_ARGUMENT;
}

/* ---- creation ---- */

static int scalar_ok(uint32_t c) { return c <= 0x10ffff && (c < 0xd800 || c > 0xdfff); }

static int options_ok(const ArgandIntTextOptions *o)
{
    return !(o->set & ~0xfffu) && o->duration_us <= 60000000 && o->stagger_us <= 10000000 && o->jitter_us <= 10000000 &&
           o->delay_us <= 60000000 && within(o->distance, 0, 100000) && within(o->scatter, 0, 120000) &&
           within(o->variation, 0, 2000000) && within(o->wind, -100000, 100000) && within(o->overshoot, 0, 3000) &&
           within(o->cycles, 0, 50000) && within(o->scramble_hz, 0, 120000) && within(o->hue_spread, -360000, 360000) &&
           o->trail_length <= 8 && o->batch <= 128 && o->easing <= 9 && o->hide <= 1 && o->reverse_order <= 1 &&
           o->random_order <= 1 && o->local <= 1 && o->source <= 1 && o->width <= 1024 && o->ink <= 0xffffff;
}

/* Which of two glyphs a random order takes first. */
static int before(uint32_t seed, uint32_t a, uint32_t b)
{
    const uint32_t x = argand_int_hash(seed ^ ((a + 1) * 0x9e3779b9u)), y = argand_int_hash(seed ^ ((b + 1) * 0x9e3779b9u));
    return x < y || (x == y && a < b);
}

static void sift(uint32_t seed, uint32_t *order, uint32_t at, uint32_t n)
{
    for (uint32_t child; (child = 2 * at + 1) < n; at = child) {
        if (child + 1 < n && before(seed, order[child], order[child + 1])) child++;
        if (!before(seed, order[at], order[child])) return;
        const uint32_t t = order[at]; order[at] = order[child]; order[child] = t;
    }
}

/* rank[i] = the place of glyph i in the random order, in the one array. */
static void shuffle(uint32_t seed, uint32_t *rank, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) rank[i] = i;
    for (uint32_t i = n / 2; i-- > 0;) sift(seed, rank, i, n);
    for (uint32_t end = n; end-- > 1;) {
        const uint32_t t = rank[0]; rank[0] = rank[end]; rank[end] = t;
        sift(seed, rank, 0, end);
    }
    /* Turn "place k holds glyph i" into "glyph i has place k", cycle by cycle. */
    const uint32_t done = 0x80000000u;
    for (uint32_t i = 0; i < n; i++) {
        if (rank[i] & done) continue;
        uint32_t place = i, glyph = rank[i];
        while (glyph != i) {
            const uint32_t next = rank[glyph];
            rank[glyph] = place | done;
            place = glyph;
            glyph = next;
        }
        rank[i] = place | done;
    }
    for (uint32_t i = 0; i < n; i++) rank[i] &= ~done;
}

ArgandIntResult argand_int_text_init(ArgandIntText *text, uint32_t transition, uint32_t seed, const ArgandIntGlyph *glyphs,
                                     uint32_t count, uint32_t *rank, const ArgandIntTextOptions *options)
{
    if (!text || transition >= IDENTITIES || (count && (!glyphs || !rank))) return ARGAND_INT_INVALID_ARGUMENT;
    if (count > ARGAND_INT_MAX_GLYPHS || (options && !options_ok(options))) return ARGAND_INT_OUT_OF_RANGE;
    if (options && options->alphabet) {
        if (!options->alphabet_count || options->alphabet_count > ARGAND_INT_MAX_ALPHABET) return ARGAND_INT_OUT_OF_RANGE;
        for (uint32_t k = 0; k < options->alphabet_count; k++)
            if (!scalar_ok(options->alphabet[k])) return ARGAND_INT_OUT_OF_RANGE;
    }
    uint32_t span = 0;
    for (uint32_t i = 0; i < count; i++) {
        const ArgandIntGlyph *g = &glyphs[i];
        if (!scalar_ok(g->scalar) || !within(g->column, 0, 4096) || !within(g->row, 0, 4096) || !within(g->columns, 1, 2))
            return ARGAND_INT_OUT_OF_RANGE;
        span += g->columns;
    }
    text->ready = 0;
    static const ArgandIntTextOptions stock;
    const unsigned char *from = (const unsigned char *)(options ? options : &stock);
    unsigned char *to = (unsigned char *)&text->o;
    for (size_t i = 0; i < sizeof text->o; i++) to[i] = from[i];
    ArgandIntTextOptions *o = &text->o;
    const int p = identities[transition].profile;
    const uint32_t set = o->set;
#define STOCK(bit, member, value) if (!(set & ARGAND_INT_TEXT_SET_##bit)) o->member = (value)
    STOCK(DURATION, duration_us, 1200000);
    STOCK(STAGGER, stagger_us, p ? 28000 : 24000);
    STOCK(JITTER, jitter_us, p ? 0 : 360000);
    STOCK(DISTANCE, distance, p ? 13000 : 18000);
    STOCK(SCATTER, scatter, p ? 8000 : 5000);
    STOCK(VARIATION, variation, p ? 550000 : 400000);
    STOCK(WIND, wind, p ? 2000 : 1300);
    STOCK(CYCLES, cycles, p ? 1500 : 3000);
    STOCK(OVERSHOOT, overshoot, p ? 1200 : 200);
    STOCK(SCRAMBLE, scramble_hz, p ? 18000 : 24000);
    STOCK(HUE_SPREAD, hue_spread, p ? 110000 : 10000);
    STOCK(TRAILS, trail_length, p ? 2 : 0);
#undef STOCK
    if (!o->width) o->width = 100;
    if (!o->batch) o->batch = 1;
    if (!o->ink) o->ink = 0x71c2bc;
    if (!o->alphabet) o->alphabet_count = sizeof stock_alphabet - 1;
    text->algorithm = identities[transition].algorithm;
    text->profile = (uint32_t)p;
    text->seed = seed;
    text->count = count;
    text->span = span;
    text->glyphs = glyphs;
    text->rank = rank;
    argand_int_rgb_to_lab(o->ink, text->ink_lab);
    if (o->random_order) shuffle(seed, rank, count);
    else
        for (uint32_t i = 0; i < count; i++) rank[i] = text->algorithm == 6 ? count - 1 - i : i;
    if (o->reverse_order)
        for (uint32_t i = 0; i < count; i++) rank[i] = count - 1 - rank[i];
    text->ready = ARGAND_INT_READY_TEXT;
    return ARGAND_INT_OK;
}

/* ---- numbers ---- */

/* The seeded unit of text_transition.c's rnd(), 0..2^32. */
static uint32_t unit(uint32_t seed, uint32_t index) { return argand_int_hash(seed ^ ((index + 1) * 0x9e3779b9u)); }

/* Q30 sine of a turn count in Q32 that may have gone round, either way. */
static int64_t sine(int64_t turn) { return argand_int_sin((uint32_t)turn); }
static int64_t cosine(int64_t turn) { return argand_int_sin((uint32_t)turn + 0x40000000u); }
/* amount (Q24, to 2^47) times a Q30 sine, in two parts so that it fits. */
static int64_t swing(int64_t amount, int64_t sine_q30)
{
    const int64_t low = amount & 0xffff, high = (amount - low) / 65536;
    return (high * sine_q30 + ((low * sine_q30) >> 16)) >> 14;
}
static int64_t thousandths(int64_t v) { return v * ONE24 / 1000; }

static int64_t smooth24(int64_t t) { return m24(m24(t, t), 3 * ONE24 - 2 * t); }

/* argand_ease by ArgandTextTransitionEasing; t and the result Q24. Only back
 * may leave 0..1. */
static int64_t ease(const ArgandIntTextOptions *o, int64_t t)
{
    const int64_t back = ONE24 - t;
    switch (o->easing) {
    case 1: return t;
    case 2: return m24(t, t);
    case 3: return ONE24 - m24(back, back);
    case 4: return clip(m24(m24(m24(t, t), t), m24(t, 6 * t - 15 * ONE24) + 10 * ONE24), 0, ONE24);
    case 5: return (ONE30 - cosine(t * 128)) >> 7;
    case 6: return t == ONE24 ? ONE24 : 0;
    case 7:
        if (t < ONE24 / 2) return 4 * m24(m24(t, t), t);
        { const int64_t u = 2 * back; return ONE24 - m24(m24(u, u), u) / 2; }
    case 8: {
        const int64_t q = t - ONE24, over = thousandths(o->overshoot), q2 = m24(q, q);
        return ONE24 + m24(over + ONE24, m24(q2, q)) + m24(over, q2);
    }
    case 9: {                                     /* 7.5625 = 121/16, 2.75 = 11/4 */
        int64_t at = t, floor = 0;
        if (11 * t >= 10 * ONE24) { at = t - ONE24 * 21 / 22; floor = ONE24 * 63 / 64; }
        else if (11 * t >= 8 * ONE24) { at = t - ONE24 * 9 / 11; floor = ONE24 * 15 / 16; }
        else if (11 * t >= 4 * ONE24) { at = t - ONE24 * 6 / 11; floor = ONE24 * 3 / 4; }
        return clip(m24(at, at) * 121 / 16 + floor, 0, ONE24);
    }
    default: return smooth24(t);
    }
}

static int ordered(uint32_t a) { return a == 5 || a == 6 || a == 14; }

/* Whether an unfinished progress is still less than one as Argand's doubles
 * have it. Back runs past one; the cubic and smoother curves arrive within
 * half a unit of 1.0 in their last 40 2^24ths. */
static int short_of_one(const ArgandIntTextOptions *o, int64_t raw)
{
    return o->easing != 8 && ((o->easing != 4 && o->easing != 7) || ONE24 - raw >= 40);
}

/* The start and the length of a glyph's movement, microseconds Q16. */
static void timing(const ArgandIntText *t, uint32_t i, int64_t *delay, int64_t *duration)
{
    const ArgandIntTextOptions *o = &t->o;
    *delay = ((int64_t)o->delay_us + (int64_t)(t->rank[i] / o->batch) * o->stagger_us) * ONE16;
    if (t->profile == SCATTERED && !ordered(t->algorithm))
        *delay += (int64_t)(((uint64_t)unit(t->seed, i + 171) * o->jitter_us) >> 16);
    /* The factor in 2^-30: a long movement divided by a small factor must
     * still end within a microsecond or so of Argand's. */
    const int64_t vary = (int64_t)o->variation * ONE30 / 1000000;
    if (t->profile == SEQUENCED) {
        int64_t factor = ONE30 + m30(vary, (int64_t)(unit(t->seed, i * 7 + 3) >> 1) - ONE30);
        if (factor < ONE30 / 10) factor = ONE30 / 10;
        *duration = (int64_t)o->duration_us * factor / (ONE30 / ONE16);
    } else if (ordered(t->algorithm))
        *duration = (int64_t)o->duration_us * ONE16;
    else {
        int64_t factor = ONE30 + 2 * m30(vary, (int64_t)(unit(t->seed, i + 227) >> 2) - ONE30 / 2);
        if (factor < ONE30 / 10) factor = ONE30 / 10;
        const int64_t whole = (int64_t)o->duration_us * ONE30;
        *duration = whole / factor * ONE16 + whole % factor * ONE16 / factor;
    }
}

static uint32_t letter_at(const ArgandIntText *t, uint32_t k)
{
    return t->o.alphabet ? t->o.alphabet[k] : (uint32_t)stock_alphabet[k];
}

static uint32_t ink_at(const ArgandIntText *t, int64_t hue)
{
    if (!hue) return t->o.ink;
    int64_t turned = hue % 360000;
    if (turned < 0) turned += 360000;
    const int64_t angle = (int64_t)(((uint64_t)turned << 32) / 360000u);
    const int64_t c = cosine(angle), s = sine(angle), a = t->ink_lab[1], b = t->ink_lab[2];
    const int64_t lab[3] = {t->ink_lab[0], m30(a, c) - m30(b, s), m30(a, s) + m30(b, c)};
    return argand_int_lab_reduced(lab, 40);
}

/* ---- poses ---- */

enum { DELAYED, RUNNING, FINISHED };

typedef struct Clock { int64_t raw, since_us, span_us; int phase; } Clock;

static Clock clock_of(const ArgandIntText *t, uint32_t i, int64_t elapsed_us)
{
    Clock c;                      /* By member: an initialiser may become a memset. */
    c.raw = c.since_us = 0;
    c.phase = DELAYED;
    int64_t delay, duration;
    timing(t, i, &delay, &duration);
    c.span_us = (delay + duration + ONE16 - 1) / ONE16 - delay / ONE16;
    /* Long after the last glyph of the longest text has settled. */
    const int64_t age = (elapsed_us < INT64_C(1) << 46 ? elapsed_us : INT64_C(1) << 46) * ONE16 - delay;
    if (age < 0) return c;
    c.since_us = age / ONE16;
    c.phase = RUNNING;
    if (age >= duration) { c.raw = ONE24; c.phase = FINISHED; return c; }
    /* Begun is more than nothing and unfinished is less than one, however near:
     * Argand's doubles tell them apart. */
    c.raw = duration >> 8 ? clip((age >> 8) * ONE24 / (duration >> 8), age > 0, ONE24 - 1) : 0;
    return c;
}

/* A settled glyph, or one a transition does not move. */
static void still(const ArgandIntText *t, uint32_t i, ArgandIntPose *out)
{
    out->x = out->y = 0;
    out->scalar = t->glyphs[i].scalar;
    out->alpha = t->o.local || !t->o.hide ? (uint32_t)ONE24 : 0;
    out->color = ink_at(t, t->profile ? 0 : (int64_t)i * t->o.hue_spread);
}

/* A glyph's movement while pose_main works it out: what it starts from, and
 * what each profile's formulas change. Offsets Q24. */
typedef struct Motion {
    const ArgandIntText *t;
    const Clock *clock;
    uint32_t i, alg, r_turn;
    int hide, wide;
    int64_t column, r, b, p, raw, away, distance, scatter, wind, sign, odd, third;
    int64_t x, y, hue, alpha;
    uint32_t glyph;
    int gone;                       /* A wide glyph where a narrow one would be a space. */
} Motion;

#define MARK(c) do { if (!wide) glyph = (c); } while (0)
#define LETTER(k) do { if (!wide) glyph = letter_at(t, (k)); } while (0)

static void move_sequenced(Motion *m)
{
    const ArgandIntText *t = m->t;
    const Clock *clock = m->clock;
    const uint32_t i = m->i;
    const uint32_t alg = m->alg;
    const uint32_t r_turn = m->r_turn;
    const int hide = m->hide;
    const int wide = m->wide;
    const int64_t column = m->column;
    const int64_t r = m->r;
    const int64_t b = m->b;
    const int64_t raw = m->raw;
    const int64_t away = m->away;
    const int64_t distance = m->distance;
    const int64_t scatter = m->scatter;
    const int64_t wind = m->wind;
    const int64_t sign = m->sign;
    const int64_t odd = m->odd;
    const int64_t third = m->third;
    const ArgandIntTextOptions *o = &t->o;
    int64_t x = m->x, y = m->y, hue = m->hue, alpha = m->alpha;
    uint32_t glyph = m->glyph;
    int gone = m->gone;
    const int64_t visibility = hide ? ONE24 - raw : raw;
    alpha = visibility;
    switch (alg) {
    case 1: alpha = smooth24(visibility); break;
    case 2:
        x += m24(m24(r - ONE24 / 2, scatter), away) + swing(m24(b - ONE24 / 2, wind), sine(raw * 128));
        y += sign * m24(m24(distance, ONE24 * 4 / 10 + b * 6 / 10), away);
        alpha = hide ? (ONE24 - raw) * 2 : raw * 3;
        break;
    case 3:
        if (clock->phase != DELAYED) {
            const uint32_t tick = (uint32_t)(clock->since_us * o->scramble_hz / 1000000000);
            LETTER((uint32_t)(((uint64_t)unit(t->seed ^ i, tick) * o->alphabet_count) >> 32));
        }
        alpha = hide ? ONE24 - raw : raw * 5;
        break;
    case 4: {
        const uint32_t target_glyph = hide ? ' ' : glyph;
        int64_t n = o->alphabet_count, target = -1;
        for (uint32_t k = 0; k < o->alphabet_count; k++)
            if (letter_at(t, k) == target_glyph) { target = k; break; }
        if (target < 0) { target = n; n++; }
        /* The + .999999 of the float code: up, but for rounding's sake. */
        int64_t total = (clock->span_us * o->scramble_hz + 999999000) / 1000000000;
        if (total < 1) total = 1;
        const int64_t steps = clock->since_us * o->scramble_hz / 1000000000;
        const int64_t start = ((target - total) % n + n) % n;
        const int64_t index = (start + (steps < total ? steps : total)) % n;
        if (index != o->alphabet_count) LETTER((uint32_t)index);
        else if (hide) { MARK(' '); gone = wide; }
        /* since_ms * hz * .18 degrees = since_us * hz_thousandths / 2e9 turns. */
        const uint64_t phase = (uint64_t)(clock->since_us * o->scramble_hz % 2000000000);
        y += swing(m24(away, ONE24 * 35 / 100), sine((int64_t)((phase << 32) / 2000000000u)));
        alpha = hide ? ONE24 - raw : raw * 7;
        break;
    }
    case 5: case 6: x += (alg == 5 ? -1 : 1) * m24(scatter, away); alpha = smooth24(visibility); break;
    case 18: case 16:
        y += (alg == 18 ? 1 : -1) * m24(distance, away) * (hide ? -1 : 1);
        alpha = smooth24(visibility);
        break;
    case 7: x += (hide ? -1 : 1) * m24((int64_t)t->span * ONE24 + scatter, away); break;
    case 19: {
        const int64_t middle = ((int64_t)t->span - 1) * (ONE24 / 2);
        x = middle + m24(column * ONE24 - middle, ONE24 - away) - column * ONE24;
        break;
    }
    case 9: {
        const int64_t a = (int64_t)r_turn + away * o->cycles / 1000 * 256;
        x += swing(m24(scatter, away), cosine(a));
        y += swing(m24(distance, away), sine(a));
        hue = m24(o->hue_spread, away);
        break;
    }
    case 20:
        x += swing(m24(scatter, away), sine(third * INT64_C(1431655765) + away * 256));
        y += odd * m24(distance, away);
        hue = m24((third - 1) * o->hue_spread, away);
        break;
    case 21:
        y += swing(m24(distance, away), sine((int64_t)(uint32_t)(i * TURN_PER_TIDE_GLYPH) - away * 256));
        x += m24(wind, away);
        break;
    case 22:
        x -= m24(scatter, away);
        y -= swing(m24(distance, ONE24 * 4 / 10 + r * 6 / 10), sine(raw * 128));
        hue = m24(o->hue_spread, away);
        break;
    case 8: {
        const int64_t a = away * o->cycles / 1000 * 256;
        x += swing(m24(scatter, away), sine(a));
        y += swing(m24(distance, away), cosine(a));
        break;
    }
    case 23: x += odd * m24(scatter, away); y -= swing(distance, sine(away * 64)); break;
    case 24:
        x += odd * m24(scatter, away) * 4 / 10;
        y += odd * m24(distance, away);
        break;
    default: break;
    }
    m->x = x; m->y = y; m->hue = hue; m->alpha = alpha; m->glyph = glyph;
    m->gone = gone;
}

static void move_scattered(Motion *m)
{
    const ArgandIntText *t = m->t;
    const Clock *clock = m->clock;
    const uint32_t i = m->i;
    const uint32_t alg = m->alg;
    const uint32_t r_turn = m->r_turn;
    const int hide = m->hide;
    const int wide = m->wide;
    const int64_t column = m->column;
    const int64_t r = m->r;
    const int64_t b = m->b;
    const int64_t p = m->p;
    const int64_t raw = m->raw;
    const int64_t away = m->away;
    const int64_t distance = m->distance;
    const int64_t scatter = m->scatter;
    const int64_t wind = m->wind;
    const int64_t sign = m->sign;
    const int64_t odd = m->odd;
    const ArgandIntTextOptions *o = &t->o;
    int64_t x = m->x, y = m->y, hue = m->hue, alpha = m->alpha;
    uint32_t glyph = m->glyph;
    /* SOURCE turns only glyph-fall and ash-type. */
    const int64_t travel = o->source || hide ? p : ONE24 - p;
    const int64_t fading = o->source || hide ? ONE24 - p : p;
    switch (alg) {
    case 2:
        x += m24(m24(r - ONE24 / 2, scatter) * 2, away) + swing(m24(wind, b - ONE24 / 2), sine(raw * 128));
        y -= m24(m24(distance, ONE24 * 4 / 10 + b * 6 / 10), away);
        alpha = hide ? ONE24 - p : p * 2;
        break;
    case 16: {
        const int64_t square = m24(travel, travel);
        x += m24(m24(r - ONE24 / 2, scatter), travel) + m24(wind, square);
        y += m24(m24(distance, ONE24 * 45 / 100 + b * 55 / 100), square);
        alpha = fading;
        break;
    }
    case 3: {
        const uint32_t tick = (uint32_t)(clock->since_us * o->scramble_hz / 1000000000);
        LETTER((uint32_t)(((uint64_t)unit(t->seed ^ ((i + 1) * 919u), tick) * o->alphabet_count) >> 32));
        alpha = hide ? ONE24 - p : p * 4;
        break;
    }
    case 4: {
        const uint32_t n = o->alphabet_count, start = (uint32_t)(((uint64_t)r_turn * n) >> 32);
        const uint32_t target_glyph = hide ? ' ' : glyph;
        uint32_t target = 0;
        for (uint32_t k = 0; k < n; k++)
            if (letter_at(t, k) == target_glyph) { target = k; break; }
        const int64_t steps = (int64_t)n * thousandths(o->cycles) + (int64_t)((target - start + n) % n) * ONE24;
        const int64_t pos = (int64_t)start * ONE24 + m24(raw, steps);
        LETTER((uint32_t)((pos >> 24) % n));
        const int64_t flip = ONE24 * 18 / 100 + magnitude(cosine((pos & (ONE24 - 1)) * 128)) * 82 / 100 / 64;
        const int64_t in = p * 4 < ONE24 ? p * 4 : ONE24;
        alpha = m24(hide ? ONE24 - p : in, ONE24 * 65 / 100 + flip * 35 / 100);
        break;
    }
    case 5: case 6: case 14: alpha = clock->phase == DELAYED ? (hide ? ONE24 : 0) : (hide ? 0 : ONE24); break;
    case 7:
        x += (hide ? -1 : 1) * m24((int64_t)o->width * ONE24 + scatter, away);
        alpha = hide ? ONE24 - p : p * 3;
        break;
    case 8: {
        const int64_t a = (int64_t)r_turn + raw * o->cycles / 1000 * 256;
        x += swing(m24(scatter, away), cosine(a));
        y += swing(m24(distance, away), sine(a)) / 2;
        alpha = hide ? ONE24 - p : p * 2;
        break;
    }
    case 9:
        x += m24(swing((int64_t)o->width * ONE24 * 7 / 10, cosine(r_turn)) + (int64_t)o->width * (ONE24 / 2) - column * ONE24,
                 away);
        y += swing(m24(distance, away), sine(r_turn));
        alpha = hide ? ONE24 - p : p * 3;
        break;
    case 17:
        x += m24(m24(r - ONE24 / 2, scatter), travel) +
             swing(travel, sine(((travel * 7 + b * 5) * TURN_PER_RADIAN) >> 24));
        y += -m24(m24(distance, travel), ONE24 * 3 / 10 + b * 7 / 10) + m24(m24(distance, travel), travel) * 8 / 10;
        if (travel > ONE24 * 3 / 10) {
            static const uint16_t ash[4] = {0xb7, 0x2219, 0x2801, 0x2808};
            MARK(ash[i % 4]);
        }
        alpha = fading;
        break;
    case 10:
        x -= odd * m24(scatter, away);
        y += odd * m24(distance, away) * 3 / 10;
        hue += (sine(raw * 128) * 80000) >> 30;
        break;
    case 11:
        x += swing(m24(scatter, away), sine(raw * (2000 + o->cycles) / 1000 * 128 + (int64_t)r_turn)) + m24(wind, away);
        y += sign * m24(m24(distance, ONE24 / 2 + b / 2), hide ? m24(p, p) : ONE24 - p);
        alpha = hide ? ONE24 - p : p * 5 / 2;
        break;
    case 12:
        x += odd * 2 * away;
        if (raw * 100 < 18 * ONE24) MARK(0x2500);
        alpha = hide ? ONE24 - p : p * 5;
        break;
    case 13:
        y += sign * m24(distance, away) + swing(m24(m24(thousandths(o->overshoot), distance), ONE24 - raw), sine(raw * 384));
        break;
    case 15:
        x += (column * 2 < o->width ? -1 : 1) * m24(scatter, away);
        alpha = hide ? ONE24 - p : p * 2;
        break;
    default: break;
    }
    m->x = x; m->y = y; m->hue = hue; m->alpha = alpha; m->glyph = glyph;
}

#undef MARK
#undef LETTER

/* pose_main of text_transition.c, branch for branch. */
static void pose_main(const ArgandIntText *t, uint32_t i, const Clock *clock, ArgandIntPose *out)
{
    const ArgandIntTextOptions *o = &t->o;
    const uint32_t alg = t->algorithm;
    const int hide = (int)o->hide, profile = (int)t->profile;
    const int64_t column = t->glyphs[i].column;
    const int wide = t->glyphs[i].columns != 1;
    if (t->glyphs[i].scalar == '\n') {
        still(t, i, out);
        out->alpha = 0;
        return;
    }
    if (o->local || alg == 0 || clock->phase == FINISHED) { still(t, i, out); return; }

    const int64_t raw = clock->raw, p = ease(o, raw), away = hide ? p : ONE24 - p;
    Motion m;
    m.t = t; m.clock = clock; m.i = i; m.alg = alg; m.hide = hide; m.wide = wide; m.column = column;
    m.r_turn = unit(t->seed, profile ? i * 7 : i + 811);
    m.r = m.r_turn >> 8;
    m.b = unit(t->seed, profile ? i * 7 + 1 : i + 1901) >> 8;
    m.p = p; m.raw = raw; m.away = away;
    m.distance = thousandths(o->distance); m.scatter = thousandths(o->scatter); m.wind = thousandths(o->wind);
    m.sign = hide ? 1 : -1; m.odd = i % 2 ? 1 : -1; m.third = (int64_t)(i % 3);
    m.x = m.y = 0; m.hue = profile ? 0 : (int64_t)i * o->hue_spread;
    m.alpha = hide ? ONE24 - p : p;
    m.glyph = t->glyphs[i].scalar; m.gone = 0;
    if (profile) move_sequenced(&m);
    else move_scattered(&m);
    int64_t x = m.x, y = m.y, alpha = m.alpha;
    const int64_t hue = m.hue;
    uint32_t glyph = m.glyph;
    int gone = m.gone;
#define MARK_GLYPH(c) do { if (!wide) glyph = (c); } while (0)
    if (clock->phase == DELAYED) {
        if (profile) {
            alpha = hide ? ONE24 : 0;
            if (hide) { x = y = 0; glyph = t->glyphs[i].scalar; }
            else if (alg == 4) { MARK_GLYPH(' '); gone = wide; }
        } else if (!hide)
            alpha = 0;
    }
#undef MARK_GLYPH
    /* A glyph that has begun to show takes its cell, though its ink is still the
     * ground's: an alpha under one 2^24th is not none. Step and back are exact. */
    if (!alpha && clock->phase == RUNNING && clock->raw &&
        (profile || (!ordered(alg) && o->easing != 6 && (!hide || short_of_one(o, clock->raw))))) alpha = 1;
    out->x = x >> 8;
    out->y = y >> 8;
    out->scalar = glyph;
    out->color = ink_at(t, hue);
    out->alpha = gone ? 0 : (uint32_t)clip(alpha, 0, ONE24);
}

static int has_trails(uint32_t a) { return a == 2 || a == 22 || a == 9 || a == 8 || a == 20; }

/* The echo trail behind a pose, from the pose itself. */
static void pose_echo(const ArgandIntText *t, const Clock *clock, uint32_t trail, ArgandIntPose *pose)
{
    const ArgandIntTextOptions *o = &t->o;
    if (!has_trails(t->algorithm) || trail > o->trail_length || (t->profile && clock->phase == FINISHED)) {
        pose->alpha = 0;
        return;
    }
    const int64_t progress = t->profile ? ease(o, clock->raw) : clock->raw, away = o->hide ? progress : ONE24 - progress;
    pose->x -= (int64_t)o->wind * ONE16 * 15 / 100000 * trail;
    pose->y -= (o->hide ? 1 : -1) * (int64_t)trail * ONE16 * 45 / 100;
    int64_t alpha = m24(pose->alpha, away) / ((int64_t)trail + 2);
    /* As in pose_main: faint is not none. */
    if (!alpha && pose->alpha && clock->phase == RUNNING && clock->raw &&
        (away > 0 || (!away && (!t->profile || (o->hide ? o->easing != 6 : short_of_one(o, clock->raw)))))) alpha = 1;
    pose->alpha = (uint32_t)clip(alpha, 0, ONE24);
}

static int text_ok(const ArgandIntText *t) { return t && t->ready == ARGAND_INT_READY_TEXT; }

ArgandIntResult argand_int_text_pose(const ArgandIntText *text, uint32_t index, int64_t elapsed_us, uint32_t trail,
                                     ArgandIntPose *out)
{
    if (!text_ok(text) || !out || index >= text->count) return ARGAND_INT_INVALID_ARGUMENT;
    if (!within(elapsed_us, 0, ARGAND_INT_MAX_TIME_US) || trail > 8) return ARGAND_INT_OUT_OF_RANGE;
    const Clock clock = clock_of(text, index, elapsed_us);
    pose_main(text, index, &clock, out);
    if (trail) pose_echo(text, &clock, trail, out);
    return ARGAND_INT_OK;
}

ArgandIntResult argand_int_text_end(const ArgandIntText *text, int64_t *out_us)
{
    if (!text_ok(text) || !out_us) return ARGAND_INT_INVALID_ARGUMENT;
    int64_t end = 0;
    for (uint32_t i = 0; i < text->count; i++) {
        int64_t delay, duration;
        timing(text, i, &delay, &duration);
        if ((delay + duration + ONE16 - 1) / ONE16 > end) end = (delay + duration + ONE16 - 1) / ONE16;
    }
    *out_us = end;
    return ARGAND_INT_OK;
}

/* ---- painting ---- */

typedef struct Cells { int64_t column, row, columns, rows; ArgandIntCell *cells; } Cells;
typedef struct Pixels { int64_t column, row; const ArgandIntSurface *s; ArgandIntFont font; void *user; } Pixels;

/* How much of a cell's ink shows through when a glyph covers it: Argand's
 * stock flatten, without the block sextants and wedges. */
static int64_t ink_share(uint32_t scalar)
{
    if (scalar == 0x2588) return ONE24;
    if (scalar == 0x2580 || scalar == 0x2584) return ONE24 / 2;
    if (scalar < 0x2800 || scalar > 0x28ff) return 0;
    int64_t dots = 0;
    for (uint32_t bits = scalar - 0x2800; bits; bits >>= 1) dots += bits & 1;
    return dots * (ONE24 / 8);
}

static void draw_cells(const Cells *c, const ArgandIntText *t, uint32_t i, const ArgandIntPose *pose)
{
    const int width = t->glyphs[i].columns;
    const int64_t x = c->column + t->glyphs[i].column + ((pose->x + ONE16 / 2) >> 16);
    const int64_t y = c->row + t->glyphs[i].row + ((pose->y + ONE16 / 2) >> 16);
    const int64_t begin = x > 0 ? x : 0, end = x + width < c->columns ? x + width : c->columns;
    if (y < 0 || y >= c->rows || begin >= end) return;
    ArgandIntCell *row = c->cells + y * c->columns;
    uint32_t lead = 0;
    for (int64_t px = begin; px < end; px++) {
        ArgandIntCell *cell = &row[px];
        const int narrow = cell->scalar != 0 && !(px + 1 < c->columns && row[px + 1].scalar == 0);
        const uint32_t ground = argand_int_mix(cell->bg, cell->fg, narrow ? ink_share(cell->scalar) : 0);
        /* A wide glyph goes as a whole, from whichever half; an erased cell
         * keeps its background and no foreground. */
        if (cell->scalar == 0 && px > 0) { row[px - 1].scalar = ' '; row[px - 1].fg = 0; }
        if (px + 1 < c->columns && row[px + 1].scalar == 0) { row[px + 1].scalar = ' '; row[px + 1].fg = 0; }
        cell->scalar = ' ';
        cell->fg = 0;
        cell->bg = ground;
        if (px == x) lead = ground;
    }
    if (x < 0 || x + width > c->columns) return;
    if (width == 2) {
        row[x + 1].scalar = 0;
        row[x + 1].fg = argand_int_mix(lead, pose->color, pose->alpha);
    }
    row[x].scalar = pose->scalar;
    row[x].fg = argand_int_mix(lead, pose->color, pose->alpha);
}

static void draw_pixels(const Pixels *p, const ArgandIntText *t, uint32_t i, const ArgandIntPose *pose)
{
    const ArgandIntSurface *s = p->s;
    const int64_t width = (int64_t)t->glyphs[i].columns * s->cell_width, height = s->cell_height;
    const int64_t x = (p->column + t->glyphs[i].column) * s->cell_width + ((pose->x * s->cell_width + ONE16 / 2) >> 16);
    const int64_t y = (p->row + t->glyphs[i].row) * s->cell_height + ((pose->y * s->cell_height + ONE16 / 2) >> 16);
    if (x >= s->width || y >= s->height || x + width <= 0 || y + height <= 0 || pose->scalar == ' ') return;
    const uint8_t *bits = p->font(p->user, pose->scalar, t->glyphs[i].columns);
    if (!bits) return;
    const int64_t bytes = (width + 7) / 8;
    for (int64_t j = y < 0 ? -y : 0; j < height && y + j < s->height; j++) {
        uint32_t *out = s->pixels + (size_t)(y + j) * s->stride;
        for (int64_t k = x < 0 ? -x : 0; k < width && x + k < s->width; k++)
            if (bits[j * bytes + k / 8] & 0x80 >> (k % 8)) out[x + k] = argand_int_mix(out[x + k], pose->color, pose->alpha);
    }
}

/* Each glyph in reading order: its echoes, the furthest first, then itself.
 * One of cells and pixels is the target; the other is null. */
static void each_glyph(const ArgandIntText *t, int64_t elapsed_us, const Cells *cells, const Pixels *pixels)
{
    for (uint32_t i = 0; i < t->count; i++) {
        const Clock clock = clock_of(t, i, elapsed_us);
        ArgandIntPose pose;
        pose_main(t, i, &clock, &pose);
        if (!pose.alpha) continue;
        for (uint32_t k = has_trails(t->algorithm) ? t->o.trail_length + 1 : 1; k-- > 0;) {
            ArgandIntPose drawn;
            drawn.x = pose.x; drawn.y = pose.y; drawn.scalar = pose.scalar; drawn.color = pose.color; drawn.alpha = pose.alpha;
            if (k) pose_echo(t, &clock, k, &drawn);
            if (!drawn.alpha) continue;
            if (cells) draw_cells(cells, t, i, &drawn);
            else draw_pixels(pixels, t, i, &drawn);
        }
    }
}

ArgandIntResult argand_int_text_cells(const ArgandIntText *text, int64_t elapsed_us, int32_t column, int32_t row,
                                      uint32_t columns, uint32_t rows, ArgandIntCell *cells)
{
    if (!text_ok(text) || !cells) return ARGAND_INT_INVALID_ARGUMENT;
    if (!within(elapsed_us, 0, ARGAND_INT_MAX_TIME_US) || !within(columns, 1, ARGAND_INT_MAX_COLUMNS) ||
        !within(rows, 1, ARGAND_INT_MAX_ROWS) || !within(column, -65536, 65536) || !within(row, -65536, 65536))
        return ARGAND_INT_OUT_OF_RANGE;
    const Cells c = {column, row, columns, rows, cells};
    each_glyph(text, elapsed_us, &c, NULL);
    return ARGAND_INT_OK;
}

ArgandIntResult argand_int_text_pixels(const ArgandIntText *text, int64_t elapsed_us, int32_t column, int32_t row,
                                       const ArgandIntSurface *surface, ArgandIntFont font, void *user)
{
    if (!text_ok(text) || !argand_int_surface_ok(surface) || !font) return ARGAND_INT_INVALID_ARGUMENT;
    if (!within(elapsed_us, 0, ARGAND_INT_MAX_TIME_US) || !within(column, -65536, 65536) || !within(row, -65536, 65536))
        return ARGAND_INT_OUT_OF_RANGE;
    const Pixels p = {column, row, surface, font, user};
    each_glyph(text, elapsed_us, NULL, &p);
    return ARGAND_INT_OK;
}
