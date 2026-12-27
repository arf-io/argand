/* Deflate (RFC 1951), for PNG. The output never passes the capacity the
 * caller took from the picture's checked size, so a small file cannot ask
 * for more. */
#include "picture_internal.h"

#include <string.h>

enum { MAX_BITS = 15, FAST_BITS = 9, LITERALS = 288, DISTANCES = 30 };

typedef struct Huffman {
    uint16_t fast[1 << FAST_BITS];       /* length << 9 | symbol; zero: a longer code. */
    uint16_t count[MAX_BITS + 1];
    uint16_t symbol[LITERALS];
} Huffman;

typedef struct Inflate {
    const unsigned char *in;
    size_t size, at;
    uint32_t bits;
    unsigned held;
    bool starved;                        /* Bits past the end were used. */
    unsigned char *out;
    size_t capacity, written;
} Inflate;

static void fill(Inflate *s)
{
    while (s->held <= 24) {
        if (s->at < s->size) s->bits |= (uint32_t)s->in[s->at++] << s->held;
        else if (s->at++ - s->size > 4) s->starved = true;
        s->held += 8;
    }
}

static unsigned take(Inflate *s, unsigned n)
{
    if (!n) return 0;
    fill(s);
    const unsigned value = s->bits & ((1u << n) - 1);
    s->bits >>= n;
    s->held -= n;
    return value;
}

/* Build the tables for `n` code lengths. A set that uses more codes than
 * exist is refused, and one that leaves some unused unless it has one code. */
static bool huffman_build(Huffman *h, const uint8_t *lengths, unsigned n)
{
    uint16_t offsets[MAX_BITS + 2] = {0};
    memset(h, 0, sizeof *h);
    for (unsigned i = 0; i < n; ++i) ++h->count[lengths[i]];
    const unsigned used = n - h->count[0];
    h->count[0] = 0;
    int left = 1;
    for (unsigned length = 1; length <= MAX_BITS; ++length) {
        left = left * 2 - h->count[length];
        if (left < 0) return false;
    }
    if (left > 0 && used > 1) return false;
    for (unsigned length = 1; length <= MAX_BITS; ++length) offsets[length + 1] = (uint16_t)(offsets[length] + h->count[length]);
    for (unsigned i = 0; i < n; ++i)
        if (lengths[i]) h->symbol[offsets[lengths[i]]++] = (uint16_t)i;
    unsigned code = 0, index = 0;
    for (unsigned length = 1; length <= FAST_BITS; ++length) {
        for (unsigned k = 0; k < h->count[length]; ++k, ++code, ++index) {
            unsigned reversed = 0;
            for (unsigned b = 0; b < length; ++b) reversed |= (code >> b & 1u) << (length - 1 - b);
            for (unsigned at = reversed; at < 1u << FAST_BITS; at += 1u << length)
                h->fast[at] = (uint16_t)(length << 9 | h->symbol[index]);
        }
        code <<= 1;
    }
    return true;
}

/* The next symbol, or -1. */
static int huffman_next(Inflate *s, const Huffman *h)
{
    fill(s);
    const unsigned quick = h->fast[s->bits & ((1u << FAST_BITS) - 1)];
    if (quick) {
        s->bits >>= quick >> 9;
        s->held -= quick >> 9;
        return (int)(quick & 511);
    }
    int code = 0, first = 0, index = 0;
    for (unsigned length = 1; length <= MAX_BITS; ++length) {
        code |= (int)(s->bits >> (length - 1) & 1u);
        const int count = h->count[length];
        if (code - count < first) {
            s->bits >>= length;
            s->held -= length;
            return h->symbol[index + (code - first)];
        }
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

static bool stored(Inflate *s)
{
    const unsigned drop = s->held & 7u;
    s->bits >>= drop;
    s->held -= drop;
    const unsigned length = take(s, 16), check = take(s, 16);
    if (length != (check ^ 0xffffu) || s->starved) return false;
    size_t left = length;
    /* Whole bytes already read into the bit buffer come first. */
    while (left && s->held) {
        const unsigned char byte = (unsigned char)s->bits;
        s->bits >>= 8;
        s->held -= 8;
        if (s->at > s->size && (s->at - s->size) * 8 > s->held) return false;
        if (s->written < s->capacity) s->out[s->written++] = byte;
        --left;
    }
    if (!left) return true;
    const size_t have = s->at < s->size ? s->size - s->at : 0, copy = left < have ? left : have;
    const size_t room = s->capacity - s->written, keep = copy < room ? copy : room;
    if (keep) memcpy(s->out + s->written, s->in + s->at, keep);
    s->written += keep;
    s->at += copy;
    return copy == left;
}

static bool compressed(Inflate *s, const Huffman *literals, const Huffman *distances)
{
    static const uint16_t length_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
                                             67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t distance_base[DISTANCES] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
                                                      513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    while (!s->starved && s->written < s->capacity) {
        const int symbol = huffman_next(s, literals);
        if (symbol < 0) return false;
        if (symbol < 256) {
            s->out[s->written++] = (unsigned char)symbol;
            continue;
        }
        if (symbol == 256) return !s->starved;
        if (symbol > 285) return false;
        size_t length = length_base[symbol - 257] + take(s, length_extra[symbol - 257]);
        const int d = huffman_next(s, distances);
        if (d < 0 || d >= DISTANCES) return false;
        const size_t distance = distance_base[d] + take(s, d < 4 ? 0 : (unsigned)(d / 2 - 1));
        if (distance > s->written) return false;
        if (length > s->capacity - s->written) length = s->capacity - s->written;
        for (unsigned char *to = s->out + s->written, *end = to + length; to < end; ++to) *to = to[-(ptrdiff_t)distance];
        s->written += length;
    }
    return !s->starved;
}

static bool dynamic(Inflate *s, Huffman *literals, Huffman *distances)
{
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t lengths[LITERALS + 32] = {0}, codes[19] = {0};
    const unsigned n_literals = take(s, 5) + 257, n_distances = take(s, 5) + 1, n_codes = take(s, 4) + 4;
    if (n_literals > 286 || n_distances > DISTANCES) return false;
    for (unsigned i = 0; i < n_codes; ++i) codes[order[i]] = (uint8_t)take(s, 3);
    if (!huffman_build(literals, codes, 19)) return false;
    for (unsigned i = 0; i < n_literals + n_distances;) {
        const int symbol = huffman_next(s, literals);
        if (symbol < 0 || s->starved) return false;
        if (symbol < 16) {
            lengths[i++] = (uint8_t)symbol;
            continue;
        }
        if (symbol == 16 && !i) return false;
        const uint8_t value = symbol == 16 ? lengths[i - 1] : 0;
        unsigned times = symbol == 16 ? 3 + take(s, 2) : symbol == 17 ? 3 + take(s, 3) : 11 + take(s, 7);
        if (times > n_literals + n_distances - i) return false;
        while (times--) lengths[i++] = value;
    }
    if (!lengths[256]) return false;
    return huffman_build(literals, lengths, n_literals) && huffman_build(distances, lengths + n_literals, n_distances);
}

bool argand_picture_inflate(ArgandByteView in, unsigned char *out, size_t capacity, size_t *count)
{
    Inflate s = {.in = (const unsigned char *)in.data, .size = in.count, .out = out, .capacity = capacity};
    Huffman literals, distances;
    bool last = false, good = true;
    while (good && !last && s.written < s.capacity) {
        last = take(&s, 1);
        const unsigned type = take(&s, 2);
        if (type == 0) good = stored(&s);
        else if (type == 1) {
            uint8_t lengths[LITERALS];
            for (unsigned i = 0; i < LITERALS; ++i) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            good = huffman_build(&literals, lengths, LITERALS);
            for (unsigned i = 0; i < 32; ++i) lengths[i] = 5;
            good = good && huffman_build(&distances, lengths, 32) && compressed(&s, &literals, &distances);
        } else good = type == 2 && dynamic(&s, &literals, &distances) && compressed(&s, &literals, &distances);
    }
    *count = s.written;
    return good;
}
