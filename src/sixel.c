#include "sixel.h"

#include "allocator.h"

#include <string.h>

enum {
    COLORS = 255, CLEAR = 255,     /* The number that is left says that a pixel is not drawn. */
    CACHE = 4096, BAND = 6, GRAIN = 8,
    SPARE = 16,                    /* Colors set aside for what the samples missed. */
    FAR = 9 * 16 * 16              /* So far from any color of the palette is missed: 16 levels in each channel. */
};
#define NOWHERE UINT32_MAX

typedef struct Known { uint32_t key; uint8_t index; } Known;
/* One column of a color in a band: which of its six pixels have it. */
typedef struct Dot { uint32_t x, next; uint8_t bits; } Dot;

struct SixelWriter {
    ArgandAllocator allocator;
    ArgandRgba colors[COLORS];
    unsigned count, chosen, most;  /* Of `most`, those above `chosen` are only for what is far from all others. */
    bool exact;                    /* Every color of the samples is there: nothing is mixed. */
    Known known[CACHE];            /* Colors looked for lately. */
    uint32_t width, height, row;
    ArgandCellPoint at;
    uint8_t *band;                 /* The numbers of the colors of up to six rows. */
    Dot *dots;
    size_t capacity;               /* Columns there is room for. */
    bool said[COLORS];             /* The terminal knows this color in this image. */
};

ARGAND_DECLARE_ALIGNMENT(SixelWriter);
ARGAND_DECLARE_ALIGNMENT(Dot);

ArgandResult argand_sixel_open(const ArgandAllocator *allocator, SixelWriter **out)
{
    SixelWriter *w = argand_allocate(allocator, sizeof *w, ARGAND_ALIGNMENT(SixelWriter));
    if (!w) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(w, 0, sizeof *w);
    w->allocator = *allocator;
    *out = w;
    return ARGAND_RESULT_OK;
}

static void free_band(SixelWriter *w)
{
    argand_release(&w->allocator, w->band, w->capacity * BAND, 1);
    argand_release(&w->allocator, w->dots, w->capacity * BAND * sizeof *w->dots, ARGAND_ALIGNMENT(Dot));
    w->band = NULL;
    w->dots = NULL;
    w->capacity = 0;
}

void argand_sixel_close(SixelWriter *w)
{
    if (!w) return;
    free_band(w);
    const ArgandAllocator allocator = w->allocator;
    argand_release(&allocator, w, sizeof *w, ARGAND_ALIGNMENT(SixelWriter));
}

/* ---- colors ---- */

static unsigned channel(ArgandRgba c, unsigned which) { return which == 0 ? c.red : which == 1 ? c.green : c.blue; }

/* A sixel color is said in hundredths; this is the byte that comes out. */
static uint8_t percent(uint8_t v) { return (uint8_t)((v * 100u + 127u) / 255u); }
static ArgandRgba sayable(ArgandRgba c)
{
    return (ArgandRgba){(uint8_t)((percent(c.red) * 255u + 50u) / 100u), (uint8_t)((percent(c.green) * 255u + 50u) / 100u), (uint8_t)((percent(c.blue) * 255u + 50u) / 100u), 255};
}

typedef struct Group { size_t first, count; unsigned widest, range; } Group;

static void measure(const ArgandRgba *samples, Group *g)
{
    g->range = 0;
    g->widest = 0;
    for (unsigned c = 0; c < 3; ++c) {
        unsigned low = 255, high = 0;
        for (size_t i = g->first; i < g->first + g->count; ++i) {
            const unsigned v = channel(samples[i], c);
            if (v < low) low = v;
            if (v > high) high = v;
        }
        /* Green counts most, and blue least. */
        const unsigned range = (high - low) * (c == 1 ? 4 : c == 0 ? 3 : 2);
        if (range > g->range) g->range = range, g->widest = c;
    }
}

/* The samples of a group in two halves, darker and lighter in its widest channel: returns where the second begins. */
static size_t halve(ArgandRgba *samples, const Group *g)
{
    size_t counts[256] = {0}, below = 0;
    ArgandRgba *s = samples + g->first;
    for (size_t i = 0; i < g->count; ++i) ++counts[channel(s[i], g->widest)];
    unsigned middle = 0;
    while (below + counts[middle] <= g->count / 2) below += counts[middle++];
    /* Those of the middle value go to the side that leaves the halves more even, but never all to one side. */
    if (!below || (below + counts[middle] < g->count && g->count - below - counts[middle] > below)) ++middle;
    size_t low = 0;
    for (size_t i = 0; i < g->count; ++i) {
        if (channel(s[i], g->widest) >= middle) continue;
        const ArgandRgba swap = s[i];
        s[i] = s[low];
        s[low++] = swap;
    }
    return g->first + low;
}

static bool few_colors(SixelWriter *w, const ArgandRgba *samples, size_t count)
{
    w->count = 0;
    for (size_t i = 0; i < count; ++i) {
        const ArgandRgba c = sayable(samples[i]);
        unsigned at = 0;
        while (at < w->count && memcmp(&w->colors[at], &c, sizeof c)) ++at;
        if (at < w->count) continue;
        if (w->count == w->most) return false;
        w->colors[w->count++] = c;
    }
    return true;
}

static void forget(SixelWriter *w)
{
    for (size_t i = 0; i < CACHE; ++i) w->known[i].key = NOWHERE;
}

void argand_sixel_colors(SixelWriter *w, ArgandRgba *samples, size_t all, unsigned most)
{
    size_t count = 0;
    for (size_t i = 0; i < all; ++i) if (samples[i].alpha) samples[count++] = samples[i];
    forget(w);
    w->most = most < 2 ? 2 : most > COLORS ? COLORS : most;
    w->chosen = w->most > 4 * SPARE ? w->most - SPARE : w->most;
    w->exact = few_colors(w, samples, count);
    if (w->exact) return;
    Group groups[COLORS] = {{.count = count}};
    measure(samples, &groups[0]);
    /* First the colors that most of the picture has, and then those that lie farthest apart, however few have them. */
    for (w->count = 1; w->count < w->chosen; ++w->count) {
        unsigned most = 0;
        uint64_t weight = 0;
        for (unsigned i = 0; i < w->count; ++i) {
            const uint64_t is = (uint64_t)groups[i].range * groups[i].range * (w->count < w->chosen / 2 ? groups[i].count : 1);
            if (is > weight) weight = is, most = i;
        }
        if (!weight) break;
        Group *g = &groups[most], *other = &groups[w->count];
        const size_t half = halve(samples, g);
        *other = (Group){.first = half, .count = g->first + g->count - half};
        g->count = half - g->first;
        measure(samples, g);
        measure(samples, other);
    }
    for (unsigned i = 0; i < w->count; ++i) {
        uint64_t sum[3] = {0};
        for (size_t k = groups[i].first; k < groups[i].first + groups[i].count; ++k)
            for (unsigned c = 0; c < 3; ++c) sum[c] += channel(samples[k], c);
        const uint64_t n = groups[i].count;
        w->colors[i] = sayable((ArgandRgba){(uint8_t)((sum[0] + n / 2) / n), (uint8_t)((sum[1] + n / 2) / n), (uint8_t)((sum[2] + n / 2) / n), 255});
    }
}

/* The number of the color nearest to `key`, which was `c` before it was grained. Where the colors are exact, that is c's. */
static uint8_t nearest(SixelWriter *w, uint32_t key, ArgandRgba c)
{
    Known *known = &w->known[key * UINT32_C(0x9e3779b1) >> 20];
    if (known->key == key) return known->index;
    const ArgandRgba own = sayable(c);
    const int red = w->exact ? own.red : (int)(key >> 16), green = w->exact ? own.green : (int)(key >> 8 & 255), blue = w->exact ? own.blue : (int)(key & 255);
    int least = INT32_MAX;
    unsigned best = 0;
    for (unsigned i = 0; i < w->count; ++i) {
        const int r = w->colors[i].red - red, g = w->colors[i].green - green, b = w->colors[i].blue - blue, apart = 3 * r * r + 4 * g * g + 2 * b * b;
        if (apart < least) least = apart, best = i;
    }
    if (w->count < w->most && least > (w->exact && w->count < w->chosen ? 0 : FAR)) {
        /* It takes the place of the nearest one from here on, for this color and for those like it. */
        best = w->count++;
        w->colors[best] = own;
        forget(w);
    }
    *known = (Known){key, (uint8_t)best};
    return (uint8_t)best;
}

static unsigned grained(unsigned value, int grain)
{
    /* The last bits make no difference to the eye, and all to how often a color is found again. */
    const int v = (int)value + grain + 2;
    return v < 0 ? 0 : v > 255 ? 255 : (unsigned)v & ~3u;
}

static uint8_t number_of(SixelWriter *w, ArgandRgba c, uint32_t x, uint32_t y)
{
    static const uint8_t order[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
                                        {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25}, {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};
    if (!c.alpha) return CLEAR;
    if (w->exact) return nearest(w, (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue, c);
    const int grain = (order[y & 7][x & 7] * GRAIN + GRAIN / 2) / 64 - GRAIN / 2;
    return nearest(w, grained(c.red, grain) << 16 | grained(c.green, grain) << 8 | grained(c.blue, grain), c);
}

/* ---- an image ---- */

static ArgandResult text(ArgandAnsiBuffer *out, const char *s) { return argand_ansi_buffer_append(out, (ArgandByteView){s, strlen(s)}); }

ArgandResult argand_sixel_begin(SixelWriter *w, uint32_t width, uint32_t height, ArgandCellPoint at, ArgandAnsiBuffer *out)
{
    if (!width || !height || width > 1u << 20 || height > 1u << 20) return ARGAND_RESULT_OUT_OF_RANGE;
    if (width > w->capacity) {
        free_band(w);
        w->band = argand_allocate(&w->allocator, (size_t)width * BAND, 1);
        w->dots = argand_allocate(&w->allocator, (size_t)width * BAND * sizeof *w->dots, ARGAND_ALIGNMENT(Dot));
        w->capacity = width;
        if (!w->band || !w->dots) {
            free_band(w);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
    }
    w->width = width;
    w->height = height;
    w->row = 0;
    w->at = at;
    memset(w->said, 0, sizeof w->said);
    char head[48], *end = head;
    /* Pixels not said stay as they are, a pixel is square, and this is the size. */
    memcpy(end, "\x1bP0;1;0q\"1;1;", 13);
    end = argand_ansi_put_decimal(end + 13, width);
    *end++ = ';';
    end = argand_ansi_put_decimal(end, height);
    return argand_ansi_buffer_append(out, (ArgandByteView){head, (size_t)(end - head)});
}

static char *put_run(char *at, uint32_t count, char c)
{
    if (count > 3) {
        *at++ = '!';
        at = argand_ansi_put_decimal(at, count);
        count = 1;
    }
    while (count--) *at++ = c;
    return at;
}

/* The columns of the band sorted by color, then each color on its own, from the left again and again. */
static ArgandResult put_band(SixelWriter *w, uint32_t rows, ArgandAnsiBuffer *out)
{
    uint32_t first[COLORS], last[COLORS], used = 0;
    uint8_t order[COLORS];
    memset(first, 0xff, sizeof first);
    for (uint32_t x = 0; x < w->width; ++x)
        for (uint32_t y = 0; y < rows; ++y) {
            const uint8_t c = w->band[(size_t)y * w->width + x];
            const uint8_t bit = (uint8_t)(1u << y);
            if (c == CLEAR) continue;
            if (first[c] != NOWHERE && w->dots[last[c]].x == x) {
                w->dots[last[c]].bits |= bit;
                continue;
            }
            const uint32_t dot = x * BAND + y;
            w->dots[dot] = (Dot){.x = x, .next = NOWHERE, .bits = bit};
            if (first[c] == NOWHERE) {
                first[c] = dot;
                order[used++] = c;
            } else w->dots[last[c]].next = dot;
            last[c] = dot;
        }
    /* Nothing in these rows: on to the next. */
    if (!used && w->row < w->height) return text(out, "-");
    for (uint32_t i = 0; i < used; ++i) {
        const uint8_t c = order[i];
        /* A run takes at most eleven bytes and there are at most two to a column; it is far fewer. */
        size_t dots = 0;
        for (uint32_t d = first[c]; d != NOWHERE; d = w->dots[d].next) ++dots;
        char *at = argand_ansi_buffer_reserve(out, 48 + dots * 24);
        if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
        char *const start = at;
        *at++ = '#';
        at = argand_ansi_put_decimal(at, c);
        if (!w->said[c]) {
            const uint8_t parts[3] = {percent(w->colors[c].red), percent(w->colors[c].green), percent(w->colors[c].blue)};
            *at++ = ';';
            *at++ = '2';
            for (unsigned k = 0; k < 3; ++k) {
                *at++ = ';';
                at = argand_ansi_put_decimal(at, parts[k]);
            }
            *at++ = '#';
            at = argand_ansi_put_decimal(at, c);
            w->said[c] = true;
        }
        uint32_t x = 0;
        for (uint32_t d = first[c]; d != NOWHERE;) {
            const uint32_t from = w->dots[d].x;
            const uint8_t bits = w->dots[d].bits;
            uint32_t run = 0;
            for (; d != NOWHERE && w->dots[d].x == from + run && w->dots[d].bits == bits; d = w->dots[d].next) ++run;
            if (from > x) at = put_run(at, from - x, '?');
            at = put_run(at, run, (char)('?' + bits));
            x = from + run;
        }
        if (i + 1 < used) *at++ = '$';
        else if (w->row < w->height) *at++ = '-';
        out->count += (size_t)(at - start);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sixel_rows(SixelWriter *w, const ArgandRgba *pixels, uint32_t rows, ArgandAnsiBuffer *out)
{
    if (rows > w->height - w->row) return ARGAND_RESULT_OUT_OF_RANGE;
    for (uint32_t y = 0; y < rows; ++y) {
        const uint32_t in_band = w->row % BAND;
        uint8_t *line = w->band + (size_t)in_band * w->width;
        for (uint32_t x = 0; x < w->width; ++x) line[x] = number_of(w, pixels[(size_t)y * w->width + x], (uint32_t)w->at.x + x, (uint32_t)w->at.y + w->row);
        ++w->row;
        if (in_band + 1 < BAND && w->row < w->height) continue;
        const ArgandResult result = put_band(w, in_band + 1, out);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return w->row == w->height && rows ? text(out, ARGAND_ANSI_STRING_END) : ARGAND_RESULT_OK;
}
