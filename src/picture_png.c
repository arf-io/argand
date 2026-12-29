/* PNG (ISO/IEC 15948): the still picture, every color type, bit depth and
 * interlace. Colors are taken as sRGB; gamma and profiles are not applied. */
#include "picture_internal.h"

#include <string.h>

static uint32_t u32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

uint32_t argand_picture_crc32(const unsigned char *data, size_t count)
{
    /* Four bits at a time: a table of sixteen, and no state to set up. */
    static const uint32_t table[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu, 0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu, 0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu};
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < count; ++i) {
        crc ^= data[i];
        crc = crc >> 4 ^ table[crc & 15];
        crc = crc >> 4 ^ table[crc & 15];
    }
    return crc ^ 0xffffffffu;
}

typedef struct Png {
    uint32_t width, height;
    unsigned depth, type, channels;
    bool interlaced;
    unsigned char palette[256][4];
    unsigned palette_count;
    bool keyed;                    /* tRNS names one color as clear. */
    uint16_t key[3];
    const unsigned char *data;     /* The compressed picture, joined. */
    size_t data_count;
} Png;

static unsigned char paeth(unsigned a, unsigned b, unsigned c)
{
    const int p = (int)a + (int)b - (int)c;
    const int pa = p > (int)a ? p - (int)a : (int)a - p, pb = p > (int)b ? p - (int)b : (int)b - p,
              pc = p > (int)c ? p - (int)c : (int)c - p;
    return (unsigned char)(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

static bool unfilter(unsigned filter, unsigned char *row, const unsigned char *above, size_t count, size_t step)
{
    if (filter > 4) return false;
    if (filter == 1) for (size_t i = step; i < count; ++i) row[i] = (unsigned char)(row[i] + row[i - step]);
    else if (filter == 2 && above) for (size_t i = 0; i < count; ++i) row[i] = (unsigned char)(row[i] + above[i]);
    else if (filter == 3) for (size_t i = 0; i < count; ++i)
        row[i] = (unsigned char)(row[i] + ((i >= step ? row[i - step] : 0u) + (above ? above[i] : 0u)) / 2);
    else if (filter == 4) for (size_t i = 0; i < count; ++i)
        row[i] = (unsigned char)(row[i] + paeth(i >= step ? row[i - step] : 0, above ? above[i] : 0, above && i >= step ? above[i - step] : 0));
    return true;
}

static ArgandRgba pixel(const Png *png, const unsigned char *row, uint32_t x)
{
    if (png->depth == 16) {
        const unsigned char *p = row + (size_t)x * png->channels * 2;
        uint16_t v[4];
        for (unsigned c = 0; c < png->channels; ++c) v[c] = (uint16_t)(p[2 * c] << 8 | p[2 * c + 1]);
        /* The nearest byte of a 16-bit value. */
#define BYTE(k) ((uint8_t)((v[k] * 255u + 32895u) >> 16))
        if (png->type == 0) return (ArgandRgba){BYTE(0), BYTE(0), BYTE(0), png->keyed && v[0] == png->key[0] ? 0 : 255};
        if (png->type == 4) return (ArgandRgba){BYTE(0), BYTE(0), BYTE(0), BYTE(1)};
        const bool clear = png->type == 2 && png->keyed && v[0] == png->key[0] && v[1] == png->key[1] && v[2] == png->key[2];
        return (ArgandRgba){BYTE(0), BYTE(1), BYTE(2), png->type == 6 ? BYTE(3) : clear ? 0 : 255};
#undef BYTE
    }
    if (png->depth == 8) {
        const unsigned char *p = row + (size_t)x * png->channels;
        if (png->type == 6) return (ArgandRgba){p[0], p[1], p[2], p[3]};
        if (png->type == 4) return (ArgandRgba){p[0], p[0], p[0], p[1]};
        if (png->type == 2) return (ArgandRgba){p[0], p[1], p[2], png->keyed && p[0] == png->key[0] && p[1] == png->key[1] && p[2] == png->key[2] ? 0 : 255};
        if (png->type == 0) return (ArgandRgba){p[0], p[0], p[0], png->keyed && p[0] == png->key[0] ? 0 : 255};
        const unsigned char *c = png->palette[p[0]];
        return (ArgandRgba){c[0], c[1], c[2], c[3]};
    }
    const unsigned per = 8 / png->depth, mask = (1u << png->depth) - 1;
    const unsigned value = row[x / per] >> (8 - png->depth * (x % per + 1)) & mask;
    if (png->type == 3) {
        const unsigned char *c = png->palette[value];
        return (ArgandRgba){c[0], c[1], c[2], c[3]};
    }
    const uint8_t gray = (uint8_t)(value * (255u / mask));
    return (ArgandRgba){gray, gray, gray, png->keyed && value == png->key[0] ? 0 : 255};
}

static size_t row_bytes(const Png *png, uint32_t width) { return ((size_t)width * png->channels * png->depth + 7) / 8; }

typedef struct Pass { uint32_t x, y, dx, dy; } Pass;
static const Pass adam7[7] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
static const Pass whole = {0, 0, 1, 1};

static uint32_t pass_size(uint32_t size, uint32_t from, uint32_t step) { return size > from ? (size - from + step - 1) / step : 0; }

static ArgandResult draw(const PictureRead *read, const Png *png, PictureRaster *out)
{
    const Pass *passes = png->interlaced ? adam7 : &whole;
    const int pass_count = png->interlaced ? 7 : 1;
    size_t size = 0;
    for (int i = 0; i < pass_count; ++i) {
        const uint32_t w = pass_size(png->width, passes[i].x, passes[i].dx), h = pass_size(png->height, passes[i].y, passes[i].dy);
        if (w) size += (row_bytes(png, w) + 1) * h;
    }
    /* Deflate makes at most 1032 bytes of one: a file of a few bytes cannot fill a large picture, and gets no memory for it. */
    if (size / 1040 > png->data_count) return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG is much too short for its size.");
    unsigned char *lines = argand_allocate(read->allocator, size, 1);
    if (!lines) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t have = 0;
    /* Two bytes of zlib header, checked by the caller. */
    const bool good = argand_picture_inflate((ArgandByteView){(const char *)png->data + 2, png->data_count - 2}, lines, size, &have);
    if (!good || have < size) memset(lines + have, 0, size - have);
    ArgandResult result = have ? argand_picture_raster(read, png->width, png->height, out)
                           : argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG's picture data is damaged.");
    if (result != ARGAND_RESULT_OK) {
        argand_release(read->allocator, lines, size, 1);
        return result;
    }
    const size_t step = png->channels * png->depth >= 8 ? (size_t)png->channels * png->depth / 8 : 1;
    unsigned char *row = lines;
    bool whole_picture = have == size;
    for (int i = 0; i < pass_count; ++i) {
        const uint32_t w = pass_size(png->width, passes[i].x, passes[i].dx), h = pass_size(png->height, passes[i].y, passes[i].dy);
        const size_t count = w ? row_bytes(png, w) : 0;
        const unsigned char *above = NULL;
        for (uint32_t y = 0; w && y < h; ++y, row += count + 1) {
            if ((size_t)(row - lines) >= have) break;              /* Rows that never came stay clear. */
            if (!unfilter(row[0], row + 1, above, count, step)) whole_picture = false;
            ArgandRgba *to = out->pixels + (size_t)(passes[i].y + y * passes[i].dy) * png->width + passes[i].x;
            for (uint32_t x = 0; x < w; ++x, to += passes[i].dx) {
                *to = pixel(png, row + 1, x);
                out->transparent |= to->alpha != 255;
            }
            above = row + 1;
        }
    }
    argand_release(read->allocator, lines, size, 1);
    if (!whole_picture) {
        out->transparent = true;
        (void)argand_picture_refuse(read->report, ARGAND_RESULT_OK, "The PNG is damaged: part of the picture is missing.");
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult header(const PictureRead *read, Png *png, const unsigned char *d, size_t count)
{
    if (count != 13) return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG's header is damaged.");
    png->width = u32(d);
    png->height = u32(d + 4);
    png->depth = d[8];
    png->type = d[9];
    png->interlaced = d[12] == 1;
    static const uint8_t channels[7] = {1, 0, 3, 1, 2, 0, 4};
    const bool depth = png->depth == 8 || (png->depth == 16 && png->type != 3) ||
                       ((png->depth == 1 || png->depth == 2 || png->depth == 4) && (png->type == 0 || png->type == 3));
    if (png->type > 6 || !channels[png->type] || !depth || d[10] || d[11] || d[12] > 1)
        return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG's header names a format that does not exist.");
    png->channels = channels[png->type];
    return argand_picture_admit(read, png->width, png->height);
}

ArgandResult argand_picture_png(const PictureRead *read, ArgandByteView file, bool size_only, PictureRaster *out)
{
    const unsigned char *d = (const unsigned char *)file.data;
    Png png = {0};
    for (unsigned i = 0; i < 256; ++i) png.palette[i][3] = 255;
    unsigned char *joined = NULL;
    size_t joined_size = 0, parts = 0, total = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    /* The first walk reads what comes before the picture data and adds the parts up; they follow each other. */
    size_t at = 8, first = 0;
    for (bool end = false; !end && result == ARGAND_RESULT_OK;) {
        if (file.count < at || file.count - at < 12) break;
        const size_t length = u32(d + at);
        const unsigned char *tag = d + at + 4, *body = tag + 4;
        const bool critical = !(tag[0] & 0x20);
        size_t have = file.count - at - 8;
        const bool cut = length > have || have - length < 4;
        if (cut && memcmp(tag, "IDAT", 4)) break;              /* The file ends inside this chunk. */
        if (length < have) have = length;                      /* Also where only its checksum is cut off. */
        if (!cut && critical && u32(body + length) != argand_picture_crc32(tag, length + 4) && memcmp(tag, "IDAT", 4)) {
            result = argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG is damaged: a checksum is wrong.");
            break;
        }
        if (!png.width && memcmp(tag, "IHDR", 4)) {
            result = argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG does not start with its header.");
        } else if (!memcmp(tag, "IHDR", 4)) {
            result = png.width ? argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG has two headers.")
                               : header(read, &png, body, length);
            if (result == ARGAND_RESULT_OK && size_only) return result;
        } else if (!memcmp(tag, "PLTE", 4)) {
            if (length % 3 || length > 768) result = argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG's palette is damaged.");
            else for (png.palette_count = 0; png.palette_count < length / 3; ++png.palette_count)
                memcpy(png.palette[png.palette_count], body + 3 * png.palette_count, 3);
        } else if (!memcmp(tag, "tRNS", 4)) {
            if (png.type == 3) for (size_t i = 0; i < length && i < 256; ++i) png.palette[i][3] = body[i];
            else if ((png.type == 0 && length == 2) || (png.type == 2 && length == 6)) {
                png.keyed = true;
                for (size_t i = 0; i < length / 2; ++i) png.key[i] = (uint16_t)(body[2 * i] << 8 | body[2 * i + 1]);
            }
        } else if (!memcmp(tag, "IDAT", 4)) {
            if (!parts) first = at;
            ++parts;
            total += have;
        } else if (!memcmp(tag, "IEND", 4)) end = true;
        else if (critical) result = argand_picture_refuse(read->report, ARGAND_RESULT_UNSUPPORTED_CAPABILITY, "The PNG has a part this reader does not know.");
        if (cut) break;
        at += length + 12;
    }
    if (result != ARGAND_RESULT_OK) return result;
    if (!png.width) return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG ends before its header.");
    if (png.type == 3 && !png.palette_count) return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG needs a palette and has none.");
    if (total < 3) return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG ends before its picture.");
    if (parts == 1) {
        png.data = d + first + 8;
    } else {
        joined_size = total;
        if (!(joined = argand_allocate(read->allocator, joined_size, 1))) return ARGAND_RESULT_ALLOCATION_FAILED;
        size_t filled = 0;
        for (at = first; filled < total; at += (size_t)u32(d + at) + 12) {
            if (memcmp(d + at + 4, "IDAT", 4)) continue;
            const size_t length = u32(d + at), have = file.count - at - 8, take = length < have ? length : have;
            memcpy(joined + filled, d + at + 8, take < total - filled ? take : total - filled);
            filled += take < total - filled ? take : total - filled;
        }
        png.data = joined;
    }
    png.data_count = total;
    if ((png.data[0] & 15) != 8 || (png.data[0] << 8 | png.data[1]) % 31 || (png.data[1] & 32))
        result = argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The PNG's picture data is damaged.");
    else result = draw(read, &png, out);
    argand_release(read->allocator, joined, joined_size, 1);
    return result;
}
