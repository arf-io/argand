/* JPEG (ITU-T T.81 and the JFIF, Exif and Adobe conventions): baseline,
 * extended and progressive Huffman files of 8 bits. Integer arithmetic only,
 * so a picture has the same pixels everywhere. */
#include "picture_internal.h"

#include <string.h>

enum { FAST = 9, MAX_COMPONENTS = 4, MAX_SCANS = 200 };

typedef struct Huffman {
    uint16_t fast[1 << FAST];      /* length << 8 | symbol; zero: a longer code. */
    int32_t limit[18];             /* The first code of 16 bits past each length. */
    int32_t delta[17];
    uint8_t symbols[256];
    bool set;
} Huffman;

typedef struct Component {
    unsigned id, h, v, quantizer, dc, ac;
    uint32_t width, height;        /* In samples, without padding. */
    uint32_t columns, rows;        /* In blocks, padded to whole units. */
    int16_t *coefficients;
    unsigned char *samples;
    int previous;
} Component;

typedef struct Jpeg {
    const PictureRead *read;
    const unsigned char *d;
    size_t size, at;
    uint32_t bits;
    int held;
    int ghosts;                    /* Zero bits held that stand in for data past a marker or the end. */
    bool short_of_data;            /* And some of them were used. */
    uint16_t quantizers[4][64];
    Huffman dc[4], ac[4];
    Component components[MAX_COMPONENTS];
    unsigned component_count, h_max, v_max, restart, orientation;
    uint32_t width, height, units_x, units_y;
    bool progressive, framed;
    int adobe;                     /* The color transform an Adobe marker names, or -1. */
    unsigned end_of_band, spectral_start, spectral_end, high, low;
    Component *scan[MAX_COMPONENTS];
    unsigned scan_count, scans;
    uint64_t walked;               /* Pixels of all components the scans went over so far. */
} Jpeg;

static const uint8_t zigzag[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

static unsigned u16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }

static ArgandResult damaged(const Jpeg *j, const char *reason) { return argand_picture_refuse(j->read->report, ARGAND_RESULT_INVALID_ARGUMENT, reason); }
static ArgandResult unread(const Jpeg *j, const char *reason) { return argand_picture_refuse(j->read->report, ARGAND_RESULT_UNSUPPORTED_CAPABILITY, reason); }

/* ---- bits ------------------------------------------------------------ */

static void fill(Jpeg *j)
{
    if (j->ghosts > j->held) {
        j->short_of_data = true;
        j->ghosts = j->held;
    }
    while (j->held <= 24) {
        unsigned byte = 0;
        if (j->at < j->size && !(j->d[j->at] == 0xff && (j->at + 1 >= j->size || j->d[j->at + 1]))) {
            byte = j->d[j->at];
            j->at += byte == 0xff ? 2 : 1;
        } else j->ghosts += 8;
        j->bits |= (uint32_t)byte << (24 - j->held);
        j->held += 8;
    }
}

static int bits(Jpeg *j, int n)
{
    if (!n) return 0;
    if (j->held < n) fill(j);
    const int value = (int)(j->bits >> (32 - n));
    j->bits <<= n;
    j->held -= n;
    return value;
}

/* A value of n bits whose first bit says the sign (T.81, F.2.2.1). */
static int signed_bits(Jpeg *j, int n)
{
    if (!n) return 0;
    const int value = bits(j, n);
    return value < 1 << (n - 1) ? value - (1 << n) + 1 : value;
}

static int symbol(Jpeg *j, const Huffman *h)
{
    if (j->held < 16) fill(j);
    const unsigned quick = h->fast[j->bits >> (32 - FAST)];
    if (quick) {
        j->bits <<= quick >> 8;
        j->held -= (int)(quick >> 8);
        return (int)(quick & 255);
    }
    const int32_t code = (int32_t)(j->bits >> 16);
    int length = 1;
    while (length <= 16 && code >= h->limit[length]) ++length;
    if (length > 16) return -1;
    const int32_t index = (code >> (16 - length)) + h->delta[length];
    j->bits <<= length;
    j->held -= length;
    return index >= 0 && index < 256 ? h->symbols[index] : -1;
}

static bool huffman_build(Huffman *h, const unsigned char *counts, const unsigned char *symbols, unsigned total)
{
    memset(h, 0, sizeof *h);
    memcpy(h->symbols, symbols, total);
    int32_t code = 0, index = 0;
    for (int length = 1; length <= 16; ++length) {
        h->delta[length] = index - code;
        for (unsigned k = 0; k < counts[length - 1]; ++k, ++code, ++index) {
            if (code >= 1 << length) return false;
            if (length > FAST) continue;
            for (int32_t i = code << (FAST - length); i < (code + 1) << (FAST - length); ++i)
                h->fast[i] = (uint16_t)(length << 8 | h->symbols[index]);
        }
        h->limit[length] = code << (16 - length);
        code <<= 1;
    }
    return h->set = true;
}

/* ---- blocks ---------------------------------------------------------- */

static bool block_sequential(Jpeg *j, Component *c, int16_t *block)
{
    const int size = symbol(j, &j->dc[c->dc]);
    if (size < 0 || size > 11) return false;
    c->previous = (int16_t)(c->previous + signed_bits(j, size));
    block[0] = (int16_t)c->previous;
    for (int k = 1; k < 64; ++k) {
        const int rs = symbol(j, &j->ac[c->ac]);
        if (rs < 0) return false;
        const int run = rs >> 4, bit_count = rs & 15;
        if (!bit_count) {
            if (run < 15) break;
            k += 15;
            continue;
        }
        k += run;
        if (k > 63) return false;
        block[zigzag[k]] = (int16_t)signed_bits(j, bit_count);
    }
    return true;
}

static bool block_dc(Jpeg *j, Component *c, int16_t *block)
{
    if (j->high) {
        if (bits(j, 1)) block[0] = (int16_t)(block[0] | 1 << j->low);
        return true;
    }
    const int size = symbol(j, &j->dc[c->dc]);
    if (size < 0 || size > 11) return false;
    c->previous = (int16_t)(c->previous + signed_bits(j, size));
    block[0] = (int16_t)(c->previous * (1 << j->low));
    return true;
}

static bool block_ac_first(Jpeg *j, const Component *c, int16_t *block)
{
    if (j->end_of_band) {
        --j->end_of_band;
        return true;
    }
    for (unsigned k = j->spectral_start; k <= j->spectral_end; ++k) {
        const int rs = symbol(j, &j->ac[c->ac]);
        if (rs < 0) return false;
        const unsigned run = (unsigned)rs >> 4;
        const int bit_count = rs & 15;
        if (!bit_count) {
            if (run < 15) {
                j->end_of_band = (1u << run) - 1 + (unsigned)bits(j, (int)run);
                break;
            }
            k += 15;
            continue;
        }
        k += run;
        if (k > 63) return false;
        block[zigzag[k]] = (int16_t)(signed_bits(j, bit_count) * (1 << j->low));
    }
    return true;
}

/* One more bit for a coefficient that already has some. */
static void refine(Jpeg *j, int16_t *value)
{
    const int step = 1 << j->low;
    if (bits(j, 1) && !(*value & step)) *value = (int16_t)(*value + (*value > 0 ? step : -step));
}

static bool block_ac_refine(Jpeg *j, const Component *c, int16_t *block)
{
    unsigned k = j->spectral_start;
    const int step = 1 << j->low;
    if (!j->end_of_band) {
        for (; k <= j->spectral_end; ++k) {
            const int rs = symbol(j, &j->ac[c->ac]);
            if (rs < 0) return false;
            int run = rs >> 4, value = 0;
            if (rs & 15) {
                if ((rs & 15) != 1) return false;
                value = bits(j, 1) ? step : -step;
            } else if (run < 15) {
                j->end_of_band = (1u << run) + (unsigned)bits(j, run);
                break;
            }
            for (; k <= j->spectral_end; ++k) {
                int16_t *at = &block[zigzag[k]];
                if (*at) refine(j, at);
                else if (!run--) {
                    *at = (int16_t)value;
                    break;
                }
            }
        }
    }
    if (j->end_of_band) {
        for (; k <= j->spectral_end; ++k)
            if (block[zigzag[k]]) refine(j, &block[zigzag[k]]);
        --j->end_of_band;
    }
    return true;
}

/* ---- the inverse cosine transform ------------------------------------ */

/* Loeffler, Ligtenberg and Moschytz' eleven multiplications, in fixed point
 * of 13 bits; the first pass keeps two bits more than the second gives back. */
#define FIX(x) ((int64_t)((x) * 8192.0 + 0.5))

static void transform(int64_t *s, int step, int64_t out[8])
{
    const int64_t z1 = (s[2 * step] + s[6 * step]) * FIX(0.541196100);
    const int64_t even2 = z1 - s[6 * step] * FIX(1.847759065), even3 = z1 + s[2 * step] * FIX(0.765366865);
    const int64_t even0 = (s[0] + s[4 * step]) * 8192, even1 = (s[0] - s[4 * step]) * 8192;
    const int64_t a0 = even0 + even3, a3 = even0 - even3, a1 = even1 + even2, a2 = even1 - even2;
    const int64_t i0 = s[7 * step], i1 = s[5 * step], i2 = s[3 * step], i3 = s[step];
    const int64_t z5 = (i0 + i2 + i1 + i3) * FIX(1.175875602);
    const int64_t y1 = -(i0 + i3) * FIX(0.899976223), y2 = -(i1 + i2) * FIX(2.562915447);
    const int64_t y3 = z5 - (i0 + i2) * FIX(1.961570560), y4 = z5 - (i1 + i3) * FIX(0.390180644);
    const int64_t b0 = i0 * FIX(0.298631336) + y1 + y3, b1 = i1 * FIX(2.053119869) + y2 + y4;
    const int64_t b2 = i2 * FIX(3.072711026) + y2 + y3, b3 = i3 * FIX(1.501321110) + y1 + y4;
    out[0] = a0 + b3; out[7] = a0 - b3;
    out[1] = a1 + b2; out[6] = a1 - b2;
    out[2] = a2 + b1; out[5] = a2 - b1;
    out[3] = a3 + b0; out[4] = a3 - b0;
}

/* Division by a power of two, rounded, for either sign. */
static int64_t scaled(int64_t value, int shift)
{
    const int64_t half = (int64_t)1 << (shift - 1), divisor = (int64_t)1 << shift;
    const int64_t sum = value + half;
    return sum >= 0 ? sum / divisor : -((-sum + divisor - 1) / divisor);
}

static void inverse(const int16_t *block, const uint16_t *quantizer, unsigned char *to, size_t stride)
{
    int64_t work[64], line[8];
    bool flat = true;
    for (int i = 0; i < 64; ++i) {
        work[i] = (int64_t)block[i] * quantizer[i];
        if (i && block[i]) flat = false;
    }
    if (flat) {
        const int64_t value = scaled(work[0], 3) + 128;
        const int byte = value < 0 ? 0 : value > 255 ? 255 : (int)value;
        for (int y = 0; y < 8; ++y) memset(to + (size_t)y * stride, byte, 8);
        return;
    }
    for (int x = 0; x < 8; ++x) {
        transform(work + x, 8, line);
        for (int y = 0; y < 8; ++y) work[8 * y + x] = scaled(line[y], 11);
    }
    for (int y = 0; y < 8; ++y) {
        transform(work + 8 * y, 1, line);
        for (int x = 0; x < 8; ++x) {
            const int64_t value = scaled(line[x], 18) + 128;
            to[(size_t)y * stride + (size_t)x] = (unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value);
        }
    }
}

/* ---- scans ----------------------------------------------------------- */

static bool one_block(Jpeg *j, Component *c, uint32_t column, uint32_t row)
{
    int16_t local[64];
    if (!j->progressive) {
        memset(local, 0, sizeof local);
        const bool good = block_sequential(j, c, local);
        inverse(local, j->quantizers[c->quantizer], c->samples + ((size_t)row * 8 * c->columns * 8 + (size_t)column * 8), (size_t)c->columns * 8);
        return good;
    }
    int16_t *block = c->coefficients + ((size_t)row * c->columns + column) * 64;
    if (!j->spectral_start) return block_dc(j, c, block);
    return j->high ? block_ac_refine(j, c, block) : block_ac_first(j, c, block);
}

static void restart_state(Jpeg *j)
{
    j->bits = 0;
    j->held = 0;
    j->ghosts = 0;
    j->short_of_data = false;
    j->end_of_band = 0;
    for (unsigned i = 0; i < j->component_count; ++i) j->components[i].previous = 0;
}

/* Go to the next marker and take it when it is a restart marker. */
static bool restart_marker(Jpeg *j)
{
    while (j->at + 1 < j->size) {
        if (j->d[j->at] == 0xff && j->d[j->at + 1] && j->d[j->at + 1] != 0xff) {
            if (j->d[j->at + 1] < 0xd0 || j->d[j->at + 1] > 0xd7) return false;
            j->at += 2;
            return true;
        }
        ++j->at;
    }
    return false;
}

/* False when the data of the scan is damaged; what was read stays. */
static bool scan_data(Jpeg *j)
{
    restart_state(j);
    const bool single = j->scan_count == 1;
    Component *const only = j->scan[0];
    const uint32_t across = single ? (only->width + 7) / 8 : j->units_x, down = single ? (only->height + 7) / 8 : j->units_y;
    unsigned until_restart = j->restart;
    bool good = true, empty = false;       /* empty: the data up to the next restart is used up, and its blocks stay as they are. */
    for (uint32_t y = 0; y < down; ++y) {
        for (uint32_t x = 0; x < across; ++x) {
            if (j->restart && !until_restart) {
                if (!restart_marker(j)) return false;
                restart_state(j);
                until_restart = j->restart;
                empty = false;
            }
            if (empty) { --until_restart; continue; }
            if (single) good = one_block(j, only, x, y) && good;
            else for (unsigned i = 0; i < j->scan_count; ++i) {
                Component *c = j->scan[i];
                for (unsigned v = 0; v < c->v; ++v)
                    for (unsigned h = 0; h < c->h; ++h) good = one_block(j, c, x * c->h + h, y * c->v + v) && good;
            }
            /* Without restarts a damaged code leaves nothing to find the way back by. */
            const bool out = j->short_of_data || j->ghosts > j->held;
            if (out) { good = false; empty = true; }
            if (!good && (!j->restart || (out && j->at >= j->size))) return false;
            if (j->restart) --until_restart;
        }
    }
    return good;
}

static ArgandResult scan(Jpeg *j, const unsigned char *body, size_t length, bool *good)
{
    if (!j->framed) return damaged(j, "The JPEG's picture data comes before its size.");
    if (length < 1 || !body[0] || body[0] > j->component_count || length < 4 + 2 * (size_t)body[0]) return damaged(j, "The JPEG is damaged: a scan's header is wrong.");
    if (++j->scans > MAX_SCANS) return damaged(j, "The JPEG has more scans than are taken.");
    j->scan_count = body[0];
    for (unsigned i = 0; i < j->scan_count; ++i) {
        Component *found = NULL;
        for (unsigned k = 0; k < j->component_count; ++k) if (j->components[k].id == body[1 + 2 * i]) found = &j->components[k];
        for (unsigned k = 0; k < i; ++k) if (j->scan[k] == found) found = NULL;
        if (!found || (body[2 + 2 * i] >> 4) > 3 || (body[2 + 2 * i] & 15) > 3) return damaged(j, "The JPEG is damaged: a scan's header is wrong.");
        found->dc = body[2 + 2 * i] >> 4;
        found->ac = body[2 + 2 * i] & 15;
        j->scan[i] = found;
    }
    const unsigned char *tail = body + 1 + 2 * j->scan_count;
    j->spectral_start = j->progressive ? tail[0] : 0;
    j->spectral_end = j->progressive ? tail[1] : 63;
    j->high = j->progressive ? tail[2] >> 4 : 0;
    j->low = j->progressive ? tail[2] & 15 : 0;
    if (j->spectral_start > j->spectral_end || j->spectral_end > 63 || j->high > 13 || j->low > 13 ||
        (j->progressive && !j->spectral_start && j->spectral_end) || (j->spectral_start && j->scan_count != 1))
        return damaged(j, "The JPEG is damaged: a scan's header is wrong.");
    for (unsigned i = 0; i < j->scan_count; ++i) {
        const bool needs_dc = !j->spectral_start && !j->high, needs_ac = j->spectral_end > 0;
        if ((needs_dc && !j->dc[j->scan[i]->dc].set) || (needs_ac && !j->ac[j->scan[i]->ac].set))
            return damaged(j, "The JPEG is damaged: a code table is missing.");
    }
    for (unsigned i = 0; i < j->scan_count; ++i) j->walked += (uint64_t)j->scan[i]->columns * j->scan[i]->rows * 64;
    if (j->walked > j->read->limits->all_pixels) return argand_picture_refuse(j->read->report, ARGAND_RESULT_OUT_OF_RANGE, "The JPEG goes over its picture more often than is taken.");
    *good = scan_data(j) && *good;
    return ARGAND_RESULT_OK;
}

/* ---- headers --------------------------------------------------------- */

static ArgandResult tables(Jpeg *j, const unsigned char *p, size_t length, bool huffman)
{
    while (length) {
        const unsigned kind = p[0] >> 4, index = p[0] & 15;
        size_t used;
        if (huffman) {
            unsigned total = 0;
            if (length < 17 || kind > 1 || index > 3) return damaged(j, "The JPEG is damaged: a code table is wrong.");
            for (unsigned i = 1; i <= 16; ++i) total += p[i];
            used = 17 + (size_t)total;
            if (total > 256 || length < used || !huffman_build(kind ? &j->ac[index] : &j->dc[index], p + 1, p + 17, total))
                return damaged(j, "The JPEG is damaged: a code table is wrong.");
        } else {
            used = 1 + (kind ? 128 : 64);
            if (kind > 1 || index > 3 || length < used) return damaged(j, "The JPEG is damaged: a quantizer is wrong.");
            for (unsigned i = 0; i < 64; ++i) j->quantizers[index][zigzag[i]] = (uint16_t)(kind ? u16(p + 1 + 2 * i) : p[1 + i]);
        }
        p += used;
        length -= used;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult frame(Jpeg *j, const unsigned char *p, size_t length)
{
    if (j->framed) return damaged(j, "The JPEG has two pictures' headers.");
    if (length < 6 || length != 6 + 3 * (size_t)p[5]) return damaged(j, "The JPEG's header is damaged.");
    if (p[0] != 8) return unread(j, "The JPEG has 12 bits a color; 8 are read.");
    j->height = u16(p + 1);
    j->width = u16(p + 3);
    j->component_count = p[5];
    if (!j->height) return unread(j, "The JPEG does not say its height.");
    if (j->component_count != 1 && j->component_count != 3 && j->component_count != 4) return unread(j, "The JPEG has an unusual number of colors.");
    j->h_max = j->v_max = 1;
    for (unsigned i = 0; i < j->component_count; ++i) {
        Component *c = &j->components[i];
        *c = (Component){.id = p[6 + 3 * i], .h = p[7 + 3 * i] >> 4, .v = p[7 + 3 * i] & 15, .quantizer = p[8 + 3 * i]};
        if (!c->h || c->h > 4 || !c->v || c->v > 4 || c->quantizer > 3) return damaged(j, "The JPEG's header is damaged.");
        for (unsigned k = 0; k < i; ++k) if (j->components[k].id == c->id) return damaged(j, "The JPEG's header is damaged.");
        if (j->component_count == 1) c->h = c->v = 1;          /* One color has no unit to share. */
        if (c->h > j->h_max) j->h_max = c->h;
        if (c->v > j->v_max) j->v_max = c->v;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult planes(Jpeg *j)
{
    j->units_x = (j->width + 8 * j->h_max - 1) / (8 * j->h_max);
    j->units_y = (j->height + 8 * j->v_max - 1) / (8 * j->v_max);
    /* Every unit takes a bit at least: a file of a few bytes cannot fill a large picture, and gets no memory for it. */
    if ((uint64_t)j->units_x * j->units_y / 8 > j->size) return damaged(j, "The JPEG is much too short for its size.");
    for (unsigned i = 0; i < j->component_count; ++i) {
        Component *c = &j->components[i];
        c->width = (j->width * c->h + j->h_max - 1) / j->h_max;
        c->height = (j->height * c->v + j->v_max - 1) / j->v_max;
        c->columns = j->units_x * c->h;
        c->rows = j->units_y * c->v;
        const size_t blocks = (size_t)c->columns * c->rows;
        c->samples = argand_allocate(j->read->allocator, blocks * 64, 1);
        if (!c->samples) return ARGAND_RESULT_ALLOCATION_FAILED;
        memset(c->samples, 128, blocks * 64);
        if (!j->progressive) continue;
        c->coefficients = argand_allocate(j->read->allocator, blocks * 64 * sizeof(int16_t), sizeof(int16_t));
        if (!c->coefficients) return ARGAND_RESULT_ALLOCATION_FAILED;
        memset(c->coefficients, 0, blocks * 64 * sizeof(int16_t));
    }
    j->framed = true;
    return ARGAND_RESULT_OK;
}

/* The orientation an Exif block names, 1 to 8. */
static unsigned exif(const unsigned char *p, size_t length)
{
    if (length < 14 || memcmp(p, "Exif\0\0", 6)) return 1;
    p += 6;
    length -= 6;
    const bool little = p[0] == 'I';
    if (p[0] != p[1] || (p[0] != 'I' && p[0] != 'M')) return 1;
#define E16(at) (little ? (unsigned)p[at] | (unsigned)p[(at) + 1] << 8 : u16(p + (at)))
#define E32(at) (little ? E16(at) | (size_t)E16((at) + 2) << 16 : (size_t)E16(at) << 16 | E16((at) + 2))
    const size_t directory = E32(4);
    if (directory > length - 2) return 1;
    const unsigned count = E16(directory);
    for (unsigned i = 0; i < count; ++i) {
        const size_t entry = directory + 2 + 12 * (size_t)i;
        if (entry + 12 > length) return 1;
        if (E16(entry) == 0x0112 && E16(entry + 2) == 3) {
            const unsigned value = E16(entry + 8);
            return value >= 1 && value <= 8 ? value : 1;
        }
    }
#undef E16
#undef E32
    return 1;
}

/* ---- pixels ---------------------------------------------------------- */

/* One line of a component at the picture's size. Halved chroma is drawn
 * back with the usual three to one weights; other ratios repeat, both ways. */
static void component_line(const Jpeg *j, const Component *c, uint32_t y, unsigned char *to)
{
    const size_t stride = (size_t)c->columns * 8;
    const bool half_x = c->h * 2 == j->h_max && (c->v * 2 == j->v_max || c->v == j->v_max);
    const bool half_y = c->v * 2 == j->v_max && (half_x || c->h == j->h_max);
    uint32_t at = (uint32_t)((uint64_t)y * c->v / j->v_max);
    if (at >= c->height) at = c->height - 1;
    const unsigned char *near = c->samples + at * stride, *far = near;
    if (half_y) {
        if (y & 1) far = at + 1 < c->height ? near + stride : near;
        else far = at ? near - stride : near;
    }
    const unsigned near_weight = half_y ? 3 : 4, far_weight = 4 - near_weight;
#define ROW(x) (near_weight * near[x] + far_weight * far[x])
    if (!half_x) {
        if (c->h == j->h_max && near == far) {
            memcpy(to, near, j->width);
            return;
        }
        for (uint32_t x = 0; x < j->width; ++x) {
            uint32_t from = (uint32_t)((uint64_t)x * c->h / j->h_max);
            if (from >= c->width) from = c->width - 1;
            to[x] = (unsigned char)((ROW(from) + 2) >> 2);
        }
        return;
    }
    for (uint32_t x = 0; x < j->width; ++x) {
        const uint32_t from = x / 2 < c->width ? x / 2 : c->width - 1;
        const uint32_t side = x & 1 ? (from + 1 < c->width ? from + 1 : from) : (from ? from - 1 : from);
        to[x] = (unsigned char)((3 * ROW(from) + ROW(side) + (x & 1 ? 7 : 8)) >> 4);
    }
#undef ROW
}

static uint8_t clamp(int value) { return (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value); }

static ArgandRgba from_ycc(int y, int cb, int cr)
{
    cb -= 128;
    cr -= 128;
    /* 1.402, 0.344136, 0.714136 and 1.772 in 1/65536; adding 32768 + 2^24 keeps the shifts of positive numbers. */
    const int bias = 32768 + (1 << 24);
    return (ArgandRgba){clamp(y + ((91881 * cr + bias) >> 16) - 256), clamp(y + ((-22554 * cb - 46802 * cr + bias) >> 16) - 256),
                    clamp(y + ((116130 * cb + bias) >> 16) - 256), 255};
}

static ArgandResult pixels(Jpeg *j, PictureRaster *out)
{
    const ArgandAllocator *a = j->read->allocator;
    if (j->progressive) {
        for (unsigned i = 0; i < j->component_count; ++i) {
            const Component *c = &j->components[i];
            for (uint32_t row = 0; row < c->rows; ++row)
                for (uint32_t column = 0; column < c->columns; ++column)
                    inverse(c->coefficients + ((size_t)row * c->columns + column) * 64, j->quantizers[c->quantizer],
                            c->samples + (size_t)row * 64 * c->columns + (size_t)column * 8, (size_t)c->columns * 8);
        }
    }
    const bool turned = j->orientation > 4;
    ArgandResult result = argand_picture_raster(j->read, turned ? j->height : j->width, turned ? j->width : j->height, out);
    if (result != ARGAND_RESULT_OK) return result;
    const size_t line_bytes = (size_t)j->width * MAX_COMPONENTS;
    unsigned char *lines = argand_allocate(a, line_bytes, 1);
    if (!lines) {
        argand_picture_raster_free(a, out);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    const unsigned char *l0 = lines, *l1 = lines + j->width, *l2 = l1 + j->width, *l3 = l2 + j->width;
    const bool rgb = j->component_count == 3 && (j->adobe == 0 || (j->adobe < 0 && j->components[0].id == 'R' &&
                                                                   j->components[1].id == 'G' && j->components[2].id == 'B'));
    for (uint32_t y = 0; y < j->height; ++y) {
        for (unsigned i = 0; i < j->component_count; ++i) component_line(j, &j->components[i], y, lines + (size_t)i * j->width);
        /* Where the first pixel of this line goes, and the step from one to the next, by the orientation. */
        const ptrdiff_t w = out->width, h = out->height, line = y;
        ptrdiff_t at = 0, step = 1;
        switch (j->orientation) {
            case 2: at = line * w + w - 1; step = -1; break;
            case 3: at = (h - 1 - line) * w + w - 1; step = -1; break;
            case 4: at = (h - 1 - line) * w; break;
            case 5: at = line; step = w; break;
            case 6: at = w - 1 - line; step = w; break;
            case 7: at = (h - 1) * w + w - 1 - line; step = -w; break;
            case 8: at = (h - 1) * w + line; step = -w; break;
            default: at = line * w; break;
        }
        for (uint32_t x = 0; x < j->width; ++x, at += step) {
            ArgandRgba color;
            if (j->component_count == 1) color = (ArgandRgba){l0[x], l0[x], l0[x], 255};
            else if (rgb) color = (ArgandRgba){l0[x], l1[x], l2[x], 255};
            else if (j->component_count == 3) color = from_ycc(l0[x], l1[x], l2[x]);
            else {
                /* Four inks. Adobe writes them inverted, so that 255 is no ink, and may carry the first three as YCC. */
                ArgandRgba ink = j->adobe == 2 ? from_ycc(l0[x], l1[x], l2[x]) : (ArgandRgba){l0[x], l1[x], l2[x], 255};
                unsigned black = l3[x];
                if (j->adobe < 0) {
                    ink = (ArgandRgba){(uint8_t)(255 - ink.red), (uint8_t)(255 - ink.green), (uint8_t)(255 - ink.blue), 255};
                    black = 255 - black;
                }
                color = (ArgandRgba){(uint8_t)((ink.red * black + 127) / 255), (uint8_t)((ink.green * black + 127) / 255),
                                 (uint8_t)((ink.blue * black + 127) / 255), 255};
            }
            out->pixels[at] = color;
        }
    }
    argand_release(a, lines, line_bytes, 1);
    return ARGAND_RESULT_OK;
}

static ArgandResult walk(Jpeg *j, bool size_only, bool *good)
{
    j->at = 2;
    while (j->at + 2 <= j->size) {
        if (j->d[j->at] != 0xff) { ++j->at; continue; }        /* Find the next marker. */
        const unsigned marker = j->d[j->at + 1];
        if (marker == 0xff) { ++j->at; continue; }
        if (!marker || marker == 0x01 || (marker >= 0xd0 && marker <= 0xd8)) { j->at += 2; continue; }
        if (marker == 0xd9) return ARGAND_RESULT_OK;
        const size_t length = j->size - j->at >= 4 ? u16(j->d + j->at + 2) : 0;
        if (length < 2 || length > j->size - j->at - 2) break;
        const unsigned char *body = j->d + j->at + 4;
        const size_t count = length - 2;
        j->at += 2 + length;
        ArgandResult result = ARGAND_RESULT_OK;
        if (marker == 0xc4) result = tables(j, body, count, true);
        else if (marker == 0xdb) result = tables(j, body, count, false);
        else if (marker == 0xc0 || marker == 0xc1 || marker == 0xc2) {
            j->progressive = marker == 0xc2;
            result = frame(j, body, count);
            if (result == ARGAND_RESULT_OK) {
                const bool turned = j->orientation > 4;
                result = argand_picture_admit(j->read, turned ? j->height : j->width, turned ? j->width : j->height);
            }
            if (result == ARGAND_RESULT_OK && size_only) return result;
            if (result == ARGAND_RESULT_OK) result = planes(j);
        } else if (marker >= 0xc3 && marker <= 0xcf) result = unread(j, marker >= 0xc9 ? "The JPEG is packed with arithmetic coding, which is not read."
                                                                                       : "The JPEG is of a lossless or layered kind, which is not read.");
        else if (marker == 0xdd && count >= 2) j->restart = u16(body);
        else if (marker == 0xe1 && !j->framed) { const unsigned turn = exif(body, count); if (turn != 1) j->orientation = turn; }
        else if (marker == 0xee && count >= 12 && !memcmp(body, "Adobe", 5)) j->adobe = body[11];
        else if (marker == 0xda) result = scan(j, body, count, good);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *good = false;         /* The file ends without saying so. */
    return ARGAND_RESULT_OK;
}

ArgandResult argand_picture_jpeg(const PictureRead *read, ArgandByteView file, bool size_only, PictureRaster *out)
{
    Jpeg *j = argand_allocate(read->allocator, sizeof *j, sizeof(size_t));
    if (!j) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(j, 0, sizeof *j);
    j->read = read;
    j->d = (const unsigned char *)file.data;
    j->size = file.count;
    j->adobe = -1;
    j->orientation = 1;
    bool good = true;
    ArgandResult result = walk(j, size_only, &good);
    if (result == ARGAND_RESULT_OK && !j->framed && !(size_only && j->width)) result = damaged(j, "The JPEG ends before its picture.");
    else if (result == ARGAND_RESULT_OK && !size_only) {
        if (!j->scans) result = damaged(j, "The JPEG ends before its picture.");
        else result = pixels(j, out);
        if (result == ARGAND_RESULT_OK && !good)
            (void)argand_picture_refuse(read->report, ARGAND_RESULT_OK, "The JPEG is damaged: part of the picture is missing.");
    }
    for (unsigned i = 0; i < MAX_COMPONENTS; ++i) {
        const Component *c = &j->components[i];
        const size_t samples = (size_t)c->columns * c->rows * 64;
        argand_release(read->allocator, c->samples, samples, 1);
        argand_release(read->allocator, c->coefficients, samples * sizeof(int16_t), sizeof(int16_t));
    }
    argand_release(read->allocator, j, sizeof *j, sizeof(size_t));
    return result;
}
