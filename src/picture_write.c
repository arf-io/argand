#include "picture_write.h"

#include "allocator.h"
#include "picture_internal.h"

#include <string.h>

enum {
    BLOCK = 1 << 15,               /* Bytes packed at a time, each block with codes of its own. */
    HASH_BITS = 12, LONGEST = 258,
    BEFORE = 4,                    /* Zeros in front of a row, for the pixel its first one has no neighbour in. */
    LITERALS = 286, DISTANCES = 30, LENGTH_CODES = 19, END = 256
};

struct PngWriter {
    ArgandAllocator allocator;
    uint32_t width, height, row, channels;
    uint32_t sum_a, sum_b;         /* Adler-32 of what was packed. */
    uint32_t bits;
    unsigned bit_count;
    bool began;                    /* A block went out. */
    size_t line, filled;           /* Bytes in a row, and in the block. */
    uint8_t *rows;                 /* The row before, this one, and the best and the latest way to say it. */
    uint8_t block[BLOCK];
    uint32_t tokens[BLOCK];        /* A byte, or length << 16 | distance. */
    uint16_t seen[1 << HASH_BITS];
};

ARGAND_DECLARE_ALIGNMENT(PngWriter);

static const uint16_t length_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t distance_base[DISTANCES] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                                  4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t distance_extra[DISTANCES] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

typedef struct Code { uint16_t bits[LITERALS]; uint8_t lengths[LITERALS]; } Code;

/* ---- bytes and bits ---- */

static void put_u32(char *at, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) at[i] = (char)(uint8_t)(value >> (24 - 8 * i));
}

/* Room was reserved. */
static void put(PngWriter *w, ArgandAnsiBuffer *out, uint32_t value, unsigned count)
{
    w->bits |= value << w->bit_count;
    w->bit_count += count;
    while (w->bit_count >= 8) {
        out->data[out->count++] = (char)(uint8_t)w->bits;
        w->bits >>= 8;
        w->bit_count -= 8;
    }
}

static ArgandResult chunk(ArgandAnsiBuffer *out, const char *tag, const char *data, uint32_t count)
{
    char *at = argand_ansi_buffer_reserve(out, count + 12u);
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    put_u32(at, count);
    memcpy(at + 4, tag, 4);
    if (count) memcpy(at + 8, data, count);
    put_u32(at + 8 + count, argand_picture_crc32((const unsigned char *)at + 4, count + 4u));
    out->count += count + 12u;
    return ARGAND_RESULT_OK;
}

/* ---- codes ---- */

/* Code lengths of at most `limit` bits for symbols counted so often: Huffman's, then shortened where they are too long. */
static void code_lengths(const uint32_t *counts, unsigned symbols, unsigned limit, uint8_t *lengths)
{
    uint16_t order[LITERALS];
    unsigned used = 0;
    memset(lengths, 0, symbols);
    for (unsigned i = 0; i < symbols; ++i) {
        if (!counts[i]) continue;
        unsigned at = used++;
        for (; at && counts[order[at - 1]] > counts[i]; --at) order[at] = order[at - 1];
        order[at] = (uint16_t)i;
    }
    if (used < 2) {
        lengths[used ? order[0] : 0] = 1;
        return;
    }
    uint32_t weight[2 * LITERALS];
    uint16_t parent[2 * LITERALS], depth[2 * LITERALS];
    for (unsigned i = 0; i < used; ++i) weight[i] = counts[order[i]];
    unsigned leaf = 0, pair = used, end = used;
    while (end < 2 * used - 1) {
        weight[end] = 0;
        for (unsigned i = 0; i < 2; ++i) {
            const unsigned least = leaf < used && (pair == end || weight[leaf] <= weight[pair]) ? leaf++ : pair++;
            weight[end] += weight[least];
            parent[least] = (uint16_t)end;
        }
        ++end;
    }
    unsigned per_length[16] = {0}, longest = 0;
    depth[end - 1] = 0;
    for (unsigned i = end - 1; i-- > 0;) {
        depth[i] = (uint16_t)(depth[parent[i]] + 1);
        if (i < used) ++per_length[depth[i] < limit ? depth[i] : limit];
    }
    /* What was cut to the limit takes more of the code than there is: a shorter one makes room by growing. */
    uint32_t taken = 0;
    for (unsigned i = 1; i <= limit; ++i) taken += per_length[i] << (limit - i);
    while (taken > UINT32_C(1) << limit) {
        --per_length[limit];
        unsigned i = limit - 1;
        while (!per_length[i]) --i;
        --per_length[i];
        per_length[i + 1] += 2;
        --taken;
    }
    for (longest = limit; !per_length[longest];) --longest;
    for (unsigned i = 0; i < used; ++i) {
        while (!per_length[longest]) --longest;
        lengths[order[i]] = (uint8_t)longest;
        --per_length[longest];
    }
}

static void make_code(const uint32_t *counts, unsigned symbols, unsigned limit, Code *code)
{
    code_lengths(counts, symbols, limit, code->lengths);
    unsigned per_length[16] = {0}, next[16] = {0};
    for (unsigned i = 0; i < symbols; ++i) if (code->lengths[i]) ++per_length[code->lengths[i]];
    for (unsigned i = 1; i < 16; ++i) next[i] = (next[i - 1] + per_length[i - 1]) << 1;
    for (unsigned i = 0; i < symbols; ++i) {
        const unsigned length = code->lengths[i];
        unsigned value = length ? next[length]++ : 0, turned = 0;
        for (unsigned bit = 0; bit < length; ++bit, value >>= 1) turned = turned << 1 | (value & 1);
        code->bits[i] = (uint16_t)turned;
    }
}

static unsigned length_code(unsigned length)
{
    unsigned code = 28;
    while (length_base[code] > length) --code;
    return code;
}

static unsigned distance_code(unsigned distance)
{
    unsigned code = DISTANCES - 1;
    while (distance_base[code] > distance) --code;
    return code;
}

/* ---- the block ---- */

/* What repeats, by the latest place that began with the same three bytes. */
static size_t find_repeats(PngWriter *w)
{
    const uint8_t *b = w->block;
    size_t count = 0;
    memset(w->seen, 0, sizeof w->seen);
    for (size_t at = 0; at < w->filled;) {
        size_t length = 0, distance = 0;
        if (at + 3 <= w->filled) {
            const uint32_t three = b[at] | (uint32_t)b[at + 1] << 8 | (uint32_t)b[at + 2] << 16;
            uint16_t *seen = &w->seen[three * UINT32_C(0x9e3779b1) >> (32 - HASH_BITS)];
            if (*seen) {
                const size_t from = (size_t)*seen - 1;
                distance = at - from;
                while (length < LONGEST && at + length < w->filled && b[from + length] == b[at + length]) ++length;
            }
            *seen = (uint16_t)(at + 1);
        }
        if (length > 3 || (length == 3 && distance < 1024)) {
            w->tokens[count++] = (uint32_t)length << 16 | (uint32_t)distance;
            at += length;
        } else {
            w->tokens[count++] = b[at++];
        }
    }
    return count;
}

static void put_codes(PngWriter *w, ArgandAnsiBuffer *out, const Code *literals, const Code *distances)
{
    static const uint8_t order[LENGTH_CODES] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t all[LITERALS + DISTANCES], said[LITERALS + DISTANCES], more[LITERALS + DISTANCES];
    unsigned nl = LITERALS, nd = DISTANCES, count = 0;
    while (nl > 257 && !literals->lengths[nl - 1]) --nl;
    while (nd > 1 && !distances->lengths[nd - 1]) --nd;
    memcpy(all, literals->lengths, nl);
    memcpy(all + nl, distances->lengths, nd);
    uint32_t counts[LENGTH_CODES] = {0};
    for (unsigned at = 0; at < nl + nd;) {
        unsigned run = 1;
        while (at + run < nl + nd && all[at + run] == all[at] && run < (all[at] ? 7u : 138u)) ++run;
        /* A length again three to six times, or zeros three to ten or eleven to 138 times. */
        if (all[at] ? run >= 4 : run >= 3) {
            if (all[at]) {
                said[count] = all[at];
                more[count] = 0;
                ++counts[said[count++]];
                said[count] = 16;
                more[count] = (uint8_t)(run - 4);
            } else {
                said[count] = run < 11 ? 17 : 18;
                more[count] = (uint8_t)(run - (run < 11 ? 3 : 11));
            }
        } else {
            run = 1;
            said[count] = all[at];
            more[count] = 0;
        }
        ++counts[said[count++]];
        at += run;
    }
    Code lengths;
    make_code(counts, LENGTH_CODES, 7, &lengths);
    unsigned kinds = LENGTH_CODES;
    while (kinds > 4 && !lengths.lengths[order[kinds - 1]]) --kinds;
    put(w, out, nl - 257, 5);
    put(w, out, nd - 1, 5);
    put(w, out, kinds - 4, 4);
    for (unsigned i = 0; i < kinds; ++i) put(w, out, lengths.lengths[order[i]], 3);
    for (unsigned i = 0; i < count; ++i) {
        put(w, out, lengths.bits[said[i]], lengths.lengths[said[i]]);
        if (said[i] >= 16) put(w, out, more[i], said[i] == 16 ? 2 : said[i] == 17 ? 3 : 7);
    }
}

/* The block as one piece of the file. */
static ArgandResult pack(PngWriter *w, bool first, bool last, ArgandAnsiBuffer *out)
{
    const size_t count = find_repeats(w);
    uint32_t literal_counts[LITERALS] = {0}, distance_counts[DISTANCES] = {0};
    literal_counts[END] = 1;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t token = w->tokens[i];
        if (token < 256) ++literal_counts[token];
        else {
            ++literal_counts[257 + length_code(token >> 16)];
            ++distance_counts[distance_code(token & 0xffff)];
        }
    }
    Code literals, distances;
    make_code(literal_counts, LITERALS, 15, &literals);
    make_code(distance_counts, DISTANCES, 15, &distances);
    /* A byte takes at most fifteen bits, and what repeats less for each byte; the codes take at most 400 bytes. */
    if (!argand_ansi_buffer_reserve(out, 2 * w->filled + 512)) return ARGAND_RESULT_ALLOCATION_FAILED;
    const size_t start = out->count;
    memcpy(out->data + start + 4, "IDAT", 4);
    out->count += 8;
    if (first) {
        put(w, out, 0x78, 8);
        put(w, out, 0x01, 8);
    }
    put(w, out, last, 1);
    put(w, out, 2, 2);
    put_codes(w, out, &literals, &distances);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t token = w->tokens[i];
        if (token < 256) {
            put(w, out, literals.bits[token], literals.lengths[token]);
            continue;
        }
        const unsigned length = token >> 16, distance = token & 0xffff, l = length_code(length), d = distance_code(distance);
        put(w, out, literals.bits[257 + l], literals.lengths[257 + l]);
        put(w, out, length - length_base[l], length_extra[l]);
        put(w, out, distances.bits[d], distances.lengths[d]);
        put(w, out, distance - distance_base[d], distance_extra[d]);
    }
    put(w, out, literals.bits[END], literals.lengths[END]);
    if (last) {
        put(w, out, 0, (8 - w->bit_count) & 7);
        put_u32(out->data + out->count, w->sum_b << 16 | w->sum_a);
        out->count += 4;
    }
    const uint32_t bytes = (uint32_t)(out->count - start - 8);
    put_u32(out->data + start, bytes);
    put_u32(out->data + out->count, argand_picture_crc32((const unsigned char *)out->data + start + 4, bytes + 4u));
    out->count += 4;
    w->filled = 0;
    return ARGAND_RESULT_OK;
}

/* ---- rows ---- */

static uint8_t nearest_of(int left, int up, int corner)
{
    const int guess = left + up - corner;
    const int a = guess > left ? guess - left : left - guess, b = guess > up ? guess - up : up - guess, c = guess > corner ? guess - corner : corner - guess;
    return (uint8_t)(a <= b && a <= c ? left : b <= c ? up : corner);
}

/* The row as differences from its neighbours, `kind` in front, and how far they are from nothing altogether. In front of
 * a row there are BEFORE zeros. */
static uint64_t filter(const PngWriter *w, unsigned kind, const uint8_t *before, const uint8_t *row, uint8_t *out)
{
    const size_t count = w->line, step = w->channels;
    const uint8_t *left = row - step, *corner = before - step;
    uint64_t sum = 0;
    *out++ = (uint8_t)kind;
    if (kind == 0) memcpy(out, row, count);
    else if (kind == 1) for (size_t i = 0; i < count; ++i) out[i] = (uint8_t)(row[i] - left[i]);
    else if (kind == 2) for (size_t i = 0; i < count; ++i) out[i] = (uint8_t)(row[i] - before[i]);
    else for (size_t i = 0; i < count; ++i) out[i] = (uint8_t)(row[i] - nearest_of(left[i], before[i], corner[i]));
    for (size_t i = 0; i < count; ++i) sum += out[i] < 128 ? out[i] : 256u - out[i];
    return sum;
}

/* Adler-32: the sums stay below 32 bits for this many bytes. */
static void add_up(PngWriter *w, const uint8_t *bytes, size_t count)
{
    while (count) {
        const size_t some = count < 5552 ? count : 5552;
        for (size_t i = 0; i < some; ++i) w->sum_b += w->sum_a += bytes[i];
        w->sum_a %= 65521;
        w->sum_b %= 65521;
        bytes += some;
        count -= some;
    }
}

static ArgandResult put_row(PngWriter *w, const ArgandRgba *pixels, ArgandAnsiBuffer *out)
{
    static const uint8_t kinds[] = {0, 1, 2, 4};
    const size_t size = w->line + 1, stride = w->line + BEFORE;
    uint8_t *before = w->rows + w->row % 2 * stride + BEFORE, *row = w->rows + (w->row + 1) % 2 * stride + BEFORE, *best = w->rows + 2 * stride, *latest = best + stride;
    for (uint32_t x = 0; x < w->width; ++x) {
        const uint8_t bytes[4] = {pixels[x].red, pixels[x].green, pixels[x].blue, pixels[x].alpha};
        memcpy(row + (size_t)x * w->channels, bytes, w->channels);
    }
    uint64_t least = UINT64_MAX;
    for (size_t i = 0; i < sizeof kinds && least; ++i) {
        const uint64_t sum = filter(w, kinds[i], before, row, latest);
        if (sum >= least) continue;
        least = sum;
        uint8_t *const swap = best;
        best = latest;
        latest = swap;
    }
    add_up(w, best, size);
    const bool end = ++w->row == w->height;
    for (size_t at = 0; at < size;) {
        const size_t left = size - at, room = BLOCK - w->filled, take = left < room ? left : room;
        memcpy(w->block + w->filled, best + at, take);
        w->filled += take;
        at += take;
        const bool last = end && at == size;
        if (w->filled < BLOCK && !last) continue;
        const ArgandResult result = pack(w, !w->began, last, out);
        if (result != ARGAND_RESULT_OK) return result;
        w->began = true;
    }
    return end ? chunk(out, "IEND", NULL, 0) : ARGAND_RESULT_OK;
}

ArgandResult argand_png_open(const ArgandAllocator *allocator, uint32_t width, uint32_t height, bool alpha, PngWriter **out)
{
    const uint32_t channels = alpha ? 4 : 3;
    if (!width || !height) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (width > 1u << 24 || height > 1u << 24) return ARGAND_RESULT_OUT_OF_RANGE;
    PngWriter *w = argand_allocate(allocator, sizeof *w, ARGAND_ALIGNMENT(PngWriter));
    if (!w) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(w, 0, sizeof *w);
    w->allocator = *allocator;
    w->width = width;
    w->height = height;
    w->channels = channels;
    w->line = (size_t)width * channels;
    w->sum_a = 1;
    w->rows = argand_allocate(allocator, 4 * (w->line + BEFORE), 1);
    if (!w->rows) {
        argand_png_close(w);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    memset(w->rows, 0, 4 * (w->line + BEFORE));
    *out = w;
    return ARGAND_RESULT_OK;
}

void argand_png_close(PngWriter *w)
{
    if (!w) return;
    const ArgandAllocator allocator = w->allocator;
    if (w->rows) argand_release(&allocator, w->rows, 4 * (w->line + BEFORE), 1);
    argand_release(&allocator, w, sizeof *w, ARGAND_ALIGNMENT(PngWriter));
}

ArgandResult argand_png_rows(PngWriter *w, const ArgandRgba *pixels, uint32_t rows, ArgandAnsiBuffer *out)
{
    if (rows > w->height - w->row) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!w->row && rows) {
        char head[13];
        put_u32(head, w->width);
        put_u32(head + 4, w->height);
        head[8] = 8;
        head[9] = w->channels == 4 ? 6 : 2;
        head[10] = head[11] = head[12] = 0;
        ArgandResult result = argand_ansi_buffer_append(out, (ArgandByteView){"\x89PNG\r\n\x1a\n", 8});
        if (result == ARGAND_RESULT_OK) result = chunk(out, "IHDR", head, sizeof head);
        if (result != ARGAND_RESULT_OK) return result;
    }
    for (uint32_t y = 0; y < rows; ++y) {
        const ArgandResult result = put_row(w, pixels + (size_t)y * w->width, out);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}
