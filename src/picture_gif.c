/* GIF (87a and 89a). Opening a file walks its blocks and lists the frames;
 * drawing decodes one frame over the canvas the frames before it left. */
#include "picture_internal.h"

#include <string.h>

enum { MAX_CODES = 4096 };

static unsigned u16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }

/* The offset after a run of data sub-blocks, or the file's size when it ends inside them. */
static size_t skip_blocks(ArgandByteView file, size_t at, bool *cut)
{
    const unsigned char *d = (const unsigned char *)file.data;
    while (at < file.count) {
        const size_t length = d[at++];
        if (!length) return at;
        if (length > file.count - at) break;
        at += length;
    }
    *cut = true;
    return file.count;
}

static ArgandResult add_frame(const PictureRead *read, GifFile *gif, GifFrame frame)
{
    if (gif->frame_count >= read->limits->frames)
        return argand_picture_refuse(read->report, ARGAND_RESULT_OUT_OF_RANGE, "The GIF has more frames than are taken.");
    if (gif->frame_count == gif->frame_capacity) {
        const size_t capacity = gif->frame_capacity ? gif->frame_capacity * 2 : 16;
        GifFrame *grown = argand_allocate(read->allocator, capacity * sizeof *grown, sizeof(size_t));
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (gif->frame_count) memcpy(grown, gif->frames, gif->frame_count * sizeof *grown);
        argand_release(read->allocator, gif->frames, gif->frame_capacity * sizeof *grown, sizeof(size_t));
        gif->frames = grown;
        gif->frame_capacity = capacity;
    }
    gif->frames[gif->frame_count++] = frame;
    return ARGAND_RESULT_OK;
}

void argand_picture_gif_close(const ArgandAllocator *allocator, GifFile *gif)
{
    argand_release(allocator, gif->frames, gif->frame_capacity * sizeof *gif->frames, sizeof(size_t));
    *gif = (GifFile){0};
}

ArgandResult argand_picture_gif_open(const PictureRead *read, ArgandByteView file, GifFile *out)
{
    const unsigned char *d = (const unsigned char *)file.data;
    GifFile gif = {.loops = 1};
    if (file.count < 13) return argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The GIF ends before its header.");
    gif.width = u16(d + 6);
    gif.height = u16(d + 8);
    ArgandResult result = argand_picture_admit(read, gif.width, gif.height);
    if (result != ARGAND_RESULT_OK) return result;
    size_t at = 13 + (d[10] & 0x80 ? (size_t)3 << ((d[10] & 7) + 1) : 0);
    GifFrame next = {.transparent = -1};
    uint64_t drawn = 0;
    while (result == ARGAND_RESULT_OK && !gif.truncated) {
        if (at >= file.count) { gif.truncated = true; break; }
        const unsigned char kind = d[at];
        if (kind == 0x3b) break;
        if (kind == 0x21 && file.count - at >= 3) {
            const unsigned char label = d[at + 1];
            const unsigned char *block = d + at + 2;
            const size_t have = file.count - at - 2;
            if (label == 0xf9 && have >= 6 && block[0] == 4) {
                next.disposal = block[1] >> 2 & 7;
                next.delay_ms = u16(block + 2) * 10;
                next.transparent = block[1] & 1 ? block[4] : -1;
            } else if (label == 0xff && have >= 17 && block[0] == 11 && block[12] == 3 && block[13] == 1 &&
                       (!memcmp(block + 1, "NETSCAPE2.0", 11) || !memcmp(block + 1, "ANIMEXTS1.0", 11))) {
                /* The file says how often to repeat after the first time; zero is for ever. */
                const unsigned again = u16(block + 14);
                gif.loops = again ? again + 1 : 0;
            }
            at = skip_blocks(file, at + 2, &gif.truncated);
        } else if (kind == 0x2c) {
            if (file.count - at < 11) { gif.truncated = true; break; }
            next.image = at;
            /* A frame may be larger than the picture, and its data a few bytes: what it draws is counted, not what shows. */
            const uint64_t area = (uint64_t)u16(d + at + 5) * u16(d + at + 7), kept = next.disposal == 3 ? (uint64_t)gif.width * gif.height : 0;
            drawn += area + kept;
            result = area <= read->limits->pixels && drawn <= read->limits->all_pixels ? add_frame(read, &gif, next)
                : argand_picture_refuse(read->report, ARGAND_RESULT_OUT_OF_RANGE, "The GIF's frames hold more pixels than are taken.");
            next = (GifFrame){.transparent = -1};
            at += 10 + (d[at + 9] & 0x80 ? (size_t)3 << ((d[at + 9] & 7) + 1) : 0) + 1;
            if (at >= file.count) gif.truncated = true;
            else at = skip_blocks(file, at, &gif.truncated);
        } else gif.truncated = true;      /* Not a block: what came before it still shows. */
    }
    if (result == ARGAND_RESULT_OK && !gif.frame_count)
        result = argand_picture_refuse(read->report, ARGAND_RESULT_INVALID_ARGUMENT, "The GIF has no picture in it.");
    if (result != ARGAND_RESULT_OK) {
        argand_picture_gif_close(read->allocator, &gif);
        return result;
    }
    if (gif.truncated) (void)argand_picture_refuse(read->report, ARGAND_RESULT_OK, "The GIF is damaged: frames may be missing at its end.");
    *out = gif;
    return ARGAND_RESULT_OK;
}

typedef struct Lzw {
    uint16_t prefix[MAX_CODES];
    unsigned char suffix[MAX_CODES], stack[MAX_CODES + 1];
} Lzw;

typedef struct Target {
    ArgandRgba *pixels;
    uint32_t canvas_width, canvas_height, x, y, width, height;
    const unsigned char *palette;
    unsigned colors;
    int transparent;
    bool interlaced;
    uint32_t column, line;         /* The next pixel, in the frame's own order. */
} Target;

static uint32_t line_of(const Target *t, uint32_t line)
{
    if (!t->interlaced) return line;
    static const uint8_t from[4] = {0, 4, 2, 1}, step[4] = {8, 8, 4, 2};
    for (int pass = 0; pass < 4; ++pass) {
        const uint32_t count = t->height > from[pass] ? (t->height - from[pass] + step[pass] - 1) / step[pass] : 0;
        if (line < count) return from[pass] + line * step[pass];
        line -= count;
    }
    return t->height;
}

static void put(Target *t, unsigned index)
{
    if (t->line >= t->height) return;
    const uint32_t x = t->x + t->column, y = t->y + line_of(t, t->line);
    if ((int)index != t->transparent && index < t->colors && x < t->canvas_width && y < t->canvas_height) {
        const unsigned char *c = t->palette + 3 * index;
        t->pixels[(size_t)y * t->canvas_width + x] = (ArgandRgba){c[0], c[1], c[2], 255};
    }
    if (++t->column == t->width) {
        t->column = 0;
        ++t->line;
    }
}

static void lzw(ArgandByteView file, size_t at, Lzw *table, Target *target)
{
    const unsigned char *d = (const unsigned char *)file.data;
    const unsigned minimum = d[at++];
    if (minimum < 1 || minimum > 8) return;
    const unsigned clear = 1u << minimum, stop = clear + 1;
    unsigned size = minimum + 1, next = stop + 1, held = 0, first = 0;
    int previous = -1;
    uint32_t bits = 0;
    size_t left = 0;
    for (unsigned i = 0; i < clear; ++i) {
        table->prefix[i] = 0;
        table->suffix[i] = (unsigned char)i;
    }
    while (target->line < target->height) {
        while (held < size) {
            if (!left) {
                if (at >= file.count || !(left = d[at++])) return;
            }
            if (at >= file.count) return;
            bits |= (uint32_t)d[at++] << held;
            held += 8;
            --left;
        }
        const unsigned code = bits & ((1u << size) - 1);
        bits >>= size;
        held -= size;
        if (code == stop) return;
        if (code == clear) {
            size = minimum + 1;
            next = stop + 1;
            previous = -1;
            continue;
        }
        if (previous < 0) {
            if (code >= clear) return;
            first = code;
            put(target, code);
            previous = (int)code;
            continue;
        }
        if (code > next) return;
        unsigned count = 0, walk = code;
        if (code == next) {
            table->stack[count++] = (unsigned char)first;
            walk = (unsigned)previous;
        }
        while (walk >= clear) {
            if (walk <= stop || count > MAX_CODES - 1) return;
            table->stack[count++] = table->suffix[walk];
            walk = table->prefix[walk];
        }
        first = walk;
        table->stack[count++] = (unsigned char)first;
        while (count) put(target, table->stack[--count]);
        if (next < MAX_CODES) {
            table->prefix[next] = (uint16_t)previous;
            table->suffix[next] = (unsigned char)first;
            if (++next == 1u << size && size < 12) ++size;
        }
        previous = (int)code;
    }
}

static void undo(const GifFile *gif, GifCanvas *canvas)
{
    for (uint32_t y = canvas->undo_y; y < canvas->undo_y + canvas->undo_height && y < gif->height; ++y) {
        if (canvas->undo_x >= gif->width) break;
        const uint32_t room = gif->width - canvas->undo_x, width = canvas->undo_width < room ? canvas->undo_width : room;
        const size_t row = (size_t)y * gif->width + canvas->undo_x;
        if (canvas->undo == 2) memset(canvas->pixels + row, 0, width * sizeof *canvas->pixels);
        else if (canvas->undo == 3) memcpy(canvas->pixels + row, canvas->saved + row, width * sizeof *canvas->pixels);
    }
    canvas->undo = 0;
}

void argand_picture_gif_canvas_free(const ArgandAllocator *allocator, const GifFile *gif, GifCanvas *canvas)
{
    const size_t bytes = (size_t)gif->width * gif->height * sizeof(ArgandRgba);
    argand_release(allocator, canvas->pixels, bytes, sizeof(uint32_t));
    argand_release(allocator, canvas->saved, bytes, sizeof(uint32_t));
    *canvas = (GifCanvas){0};
}

ArgandResult argand_picture_gif_next(const ArgandAllocator *allocator, ArgandByteView file, const GifFile *gif, GifCanvas *canvas)
{
    const size_t bytes = (size_t)gif->width * gif->height * sizeof(ArgandRgba);
    if (!canvas->pixels && !(canvas->pixels = argand_allocate(allocator, bytes, sizeof(uint32_t)))) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (canvas->next >= gif->frame_count) canvas->next = 0;
    if (!canvas->next) {
        memset(canvas->pixels, 0, bytes);
        canvas->undo = 0;
    }
    const GifFrame *frame = &gif->frames[canvas->next];
    if (frame->disposal == 3 && !canvas->saved && !(canvas->saved = argand_allocate(allocator, bytes, sizeof(uint32_t))))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    Lzw *table = argand_allocate(allocator, sizeof *table, sizeof(uint16_t));
    if (!table) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (canvas->undo) undo(gif, canvas);
    const unsigned char *d = (const unsigned char *)file.data, *image = d + frame->image;
    Target target = {.pixels = canvas->pixels, .canvas_width = gif->width, .canvas_height = gif->height,
                     .x = u16(image + 1), .y = u16(image + 3), .width = u16(image + 5), .height = u16(image + 7),
                     .transparent = frame->transparent, .interlaced = (image[9] & 0x40) != 0};
    size_t at = frame->image + 10;
    if (image[9] & 0x80) {
        target.palette = d + at;
        target.colors = 2u << (image[9] & 7);
        at += (size_t)3 * target.colors;
    } else if (d[10] & 0x80) {
        target.palette = d + 13;
        target.colors = 2u << (d[10] & 7);
    }
    if (frame->disposal == 2 || frame->disposal == 3) {
        canvas->undo = frame->disposal;
        canvas->undo_x = target.x;
        canvas->undo_y = target.y;
        canvas->undo_width = target.width;
        canvas->undo_height = target.height;
        if (frame->disposal == 3) memcpy(canvas->saved, canvas->pixels, bytes);
    }
    if (target.palette && target.width && at < file.count) {
        memset(table, 0, sizeof *table);
        lzw(file, at, table, &target);
    }
    argand_release(allocator, table, sizeof *table, sizeof(uint16_t));
    ++canvas->next;
    return ARGAND_RESULT_OK;
}
