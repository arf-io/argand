/* Pictures: limits, the counted object, the clock of a moving one and the
 * cache of its decoded frames. The readers are picture_png.c, picture_jpeg.c
 * and picture_gif.c. */
#include "picture_internal.h"

#include <stdio.h>
#include <string.h>

enum { STOCK_SIDE = 16384, STOCK_FRAMES = 10000, STOCK_PIXELS = 40000000, STOCK_ALL_PIXELS = 1000000000, HIGHEST_SIDE = 65535, STOCK_DELAY_US = 100000 };
#define STOCK_CACHE ((size_t)64 << 20)

ARGAND_DECLARE_ALIGNMENT(ArgandPicture);
ARGAND_DECLARE_ALIGNMENT(ArgandTimeUs);
ARGAND_DECLARE_ALIGNMENT(PictureSource);

ArgandResult argand_picture_refuse(ArgandPictureReport *report, ArgandResult result, const char *reason)
{
    if (report) snprintf(report->reason, sizeof report->reason, "%s", reason);
    return result;
}

ArgandResult argand_picture_admit(const PictureRead *read, uint32_t width, uint32_t height)
{
    ArgandPictureReport *report = read->report;
    if (report) {
        report->width = width;
        report->height = height;
    }
    if (!width || !height) return argand_picture_refuse(report, ARGAND_RESULT_INVALID_ARGUMENT, "The picture has no width or no height.");
    if (width <= read->limits->side && height <= read->limits->side && (uint64_t)width * height <= read->limits->pixels) return ARGAND_RESULT_OK;
    if (report) snprintf(report->reason, sizeof report->reason, "The picture is %lu by %lu pixels; at most %lu on a side and %llu in all are taken.",
                         (unsigned long)width, (unsigned long)height, (unsigned long)read->limits->side, (unsigned long long)read->limits->pixels);
    return ARGAND_RESULT_OUT_OF_RANGE;
}

ArgandResult argand_picture_raster(const PictureRead *read, uint32_t width, uint32_t height, PictureRaster *out)
{
    const size_t bytes = (size_t)width * height * sizeof(ArgandRgba);
    ArgandRgba *pixels = argand_allocate(read->allocator, bytes, sizeof(uint32_t));
    if (!pixels) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(pixels, 0, bytes);
    *out = (PictureRaster){pixels, width, height, false};
    return ARGAND_RESULT_OK;
}

void argand_picture_raster_free(const ArgandAllocator *allocator, PictureRaster *raster)
{
    argand_release(allocator, raster->pixels, (size_t)raster->width * raster->height * sizeof(ArgandRgba), sizeof(uint32_t));
    *raster = (PictureRaster){0};
}

static ArgandPictureLimits limits_of(const ArgandPictureLimits *given)
{
    ArgandPictureLimits limits = given ? *given : (ArgandPictureLimits){0};
    if (!limits.side) limits.side = STOCK_SIDE;
    if (limits.side > HIGHEST_SIDE) limits.side = HIGHEST_SIDE;
    if (!limits.frames) limits.frames = STOCK_FRAMES;
    if (!limits.pixels) limits.pixels = STOCK_PIXELS;
    /* A reader takes at most sixteen bytes a pixel, padding included. */
    if (limits.pixels > SIZE_MAX / 32) limits.pixels = SIZE_MAX / 32;
    if (!limits.all_pixels) limits.all_pixels = STOCK_ALL_PIXELS;
    if (!limits.cache_bytes) limits.cache_bytes = STOCK_CACHE;
    return limits;
}

ArgandPictureFormat argand_picture_sniff(ArgandByteView bytes)
{
    if (!bytes.data) return ARGAND_PICTURE_UNKNOWN;
    if (bytes.count >= 8 && !memcmp(bytes.data, "\x89PNG\r\n\x1a\n", 8)) return ARGAND_PICTURE_PNG;
    if (bytes.count >= 3 && !memcmp(bytes.data, "\xff\xd8\xff", 3)) return ARGAND_PICTURE_JPEG;
    if (bytes.count >= 6 && (!memcmp(bytes.data, "GIF87a", 6) || !memcmp(bytes.data, "GIF89a", 6))) return ARGAND_PICTURE_GIF;
    return ARGAND_PICTURE_UNKNOWN;
}

static ArgandResult read_still(const PictureRead *read, ArgandByteView bytes, bool size_only, PictureRaster *out)
{
    return argand_picture_sniff(bytes) == ARGAND_PICTURE_PNG ? argand_picture_png(read, bytes, size_only, out)
                                                     : argand_picture_jpeg(read, bytes, size_only, out);
}

static void destroy(ArgandPicture *p)
{
    const ArgandAllocator a = p->allocator;
    for (unsigned i = 0; i < PICTURE_FITS; ++i) argand_picture_fit_free(&a, &p->fits[i]);
    const size_t frame_bytes = (size_t)p->width * p->height * sizeof(ArgandRgba);
    if (p->slots) for (uint32_t i = 0; i < p->frames; ++i) argand_release(&a, p->slots[i], frame_bytes, sizeof(uint32_t));
    argand_release(&a, p->slots, p->frames * sizeof *p->slots, sizeof(void *));
    argand_release(&a, p->ends, p->frames * sizeof *p->ends, ARGAND_ALIGNMENT(ArgandTimeUs));
    argand_release(&a, p->sources, p->frames * sizeof *p->sources, ARGAND_ALIGNMENT(PictureSource));
    argand_release(&a, p->bytes, p->byte_count, 1);
    argand_picture_gif_canvas_free(&a, &p->gif, &p->canvas);
    argand_picture_gif_close(&a, &p->gif);
    argand_release(&a, p, sizeof *p, ARGAND_ALIGNMENT(ArgandPicture));
}

static ArgandPicture *create(const ArgandAllocator *allocator, ArgandPictureFormat format, const ArgandPictureLimits *limits, uint32_t width,
                         uint32_t height, uint32_t frames)
{
    static uint64_t serial;
    ArgandPicture *p = argand_allocate(allocator, sizeof *p, ARGAND_ALIGNMENT(ArgandPicture));
    if (!p) return NULL;
    *p = (ArgandPicture){.allocator = *allocator, .id = ++serial, .holders = 1, .format = format, .width = width, .height = height,
                     .frames = frames, .loops = 1, .limits = *limits};
    p->slots = argand_allocate(allocator, frames * sizeof *p->slots, sizeof(void *));
    if (!p->slots) {
        destroy(p);
        return NULL;
    }
    for (uint32_t i = 0; i < frames; ++i) p->slots[i] = NULL;
    return p;
}

/* Take over a decoded frame. */
static void hold(ArgandPicture *p, uint32_t frame, ArgandRgba *pixels)
{
    p->slots[frame] = pixels;
    p->cached += (size_t)p->width * p->height * sizeof(ArgandRgba);
}

static bool still(const ArgandPicture *p) { return p->frames == 1 && !p->gif.frame_count && !p->sources; }

static ArgandResult moving_bytes(ArgandPicture *p, const ArgandPictureFrame *frames, size_t count)
{
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) total += frames[i].bytes.count;
    if (!(p->bytes = argand_allocate(&p->allocator, total, 1))) return ARGAND_RESULT_ALLOCATION_FAILED;
    p->byte_count = total;
    size_t at = 0;
    for (size_t i = 0; i < count; ++i) {
        memcpy(p->bytes + at, frames[i].bytes.data, frames[i].bytes.count);
        if (p->sources) p->sources[i] = (PictureSource){at, frames[i].bytes.count};
        at += frames[i].bytes.count;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult timed(ArgandPicture *p)
{
    p->ends = argand_allocate(&p->allocator, p->frames * sizeof *p->ends, ARGAND_ALIGNMENT(ArgandTimeUs));
    return p->ends ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
}

static ArgandResult read_gif(const PictureRead *read, ArgandByteView bytes, ArgandPicture **out)
{
    GifFile gif;
    ArgandResult result = argand_picture_gif_open(read, bytes, &gif);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandPicture *p = create(read->allocator, ARGAND_PICTURE_GIF, read->limits, gif.width, gif.height, gif.frame_count);
    if (!p) {
        argand_picture_gif_close(read->allocator, &gif);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    p->gif = gif;
    p->loops = gif.loops;
    result = moving_bytes(p, &(ArgandPictureFrame){.bytes = bytes}, 1);
    if (result == ARGAND_RESULT_OK) result = timed(p);
    for (uint32_t i = 0; result == ARGAND_RESULT_OK && i < p->frames; ++i)
        p->ends[i] = p->duration += gif.frames[i].delay_ms > 10 ? (ArgandTimeUs)gif.frames[i].delay_ms * 1000 : STOCK_DELAY_US;
    /* The canvas starts clear, so a frame that does not cover it leaves clear pixels; taking them as possible
     * costs a blend and never a wrong picture. */
    p->transparent = true;
    ArgandImageView first;
    if (result == ARGAND_RESULT_OK) result = argand_picture_pixels(p, 0, &first);
    if (result != ARGAND_RESULT_OK) {
        destroy(p);
        return result;
    }
    *out = p;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_picture_decode(ArgandByteView bytes, const ArgandPictureLimits *given, const ArgandAllocator *provided,
                           ArgandPicture **out, ArgandPictureReport *report)
{
    ArgandAllocator allocator;
    if (report) *report = (ArgandPictureReport){0};
    if (!out || (!bytes.data && bytes.count) || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandPictureLimits limits = limits_of(given);
    ArgandPictureReport unseen = {0};
    const PictureRead read = {&allocator, &limits, report ? report : &unseen};
    const ArgandPictureFormat format = argand_picture_sniff(bytes);
    read.report->format = format;
    if (format == ARGAND_PICTURE_UNKNOWN)
        return argand_picture_refuse(read.report, ARGAND_RESULT_INVALID_ARGUMENT,
                                 bytes.count ? "This is not a PNG, JPEG or GIF file." : "The file is empty.");
    ArgandPicture *p = NULL;
    ArgandResult result;
    if (format == ARGAND_PICTURE_GIF) result = read_gif(&read, bytes, &p);
    else {
        PictureRaster raster = {0};
        result = read_still(&read, bytes, false, &raster);
        if (result == ARGAND_RESULT_OK) {
            p = create(&allocator, format, &limits, raster.width, raster.height, 1);
            if (p) {
                p->transparent = raster.transparent;
                hold(p, 0, raster.pixels);
            } else {
                argand_picture_raster_free(&allocator, &raster);
                result = ARGAND_RESULT_ALLOCATION_FAILED;
            }
        }
    }
    if (result == ARGAND_RESULT_ALLOCATION_FAILED) return argand_picture_refuse(read.report, result, "There is not enough memory for the picture.");
    if (result != ARGAND_RESULT_OK) return result;
    read.report->frames = p->frames;
    *out = p;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_picture_decode_frames(const ArgandPictureFrame *frames, size_t count, uint32_t loops, const ArgandPictureLimits *given,
                                  const ArgandAllocator *provided, ArgandPicture **out, ArgandPictureReport *report)
{
    ArgandAllocator allocator;
    if (report) *report = (ArgandPictureReport){0};
    if (!out || !frames || !count || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandPictureLimits limits = limits_of(given);
    ArgandPictureReport unseen = {0};
    const PictureRead read = {&allocator, &limits, report ? report : &unseen};
    ArgandPictureReport *said = read.report;
    if (count > limits.frames) return argand_picture_refuse(said, ARGAND_RESULT_OUT_OF_RANGE, "There are more frames than are taken.");
    uint32_t width = 0, height = 0;
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        const ArgandPictureFormat format = argand_picture_sniff(frames[i].bytes);
        ArgandResult result = format == ARGAND_PICTURE_PNG || format == ARGAND_PICTURE_JPEG
            ? read_still(&read, frames[i].bytes, true, NULL)
            : argand_picture_refuse(said, ARGAND_RESULT_INVALID_ARGUMENT, "A frame is not a PNG or JPEG file.");
        if (result == ARGAND_RESULT_OK && i && (said->width != width || said->height != height))
            result = argand_picture_refuse(said, ARGAND_RESULT_INVALID_ARGUMENT, "The frames are not all of one size.");
        if (result == ARGAND_RESULT_OK && frames[i].bytes.count > SIZE_MAX - total) result = ARGAND_RESULT_OUT_OF_RANGE;
        if (result != ARGAND_RESULT_OK) return result;
        width = said->width;
        height = said->height;
        total += frames[i].bytes.count;
    }
    ArgandPicture *p = create(&allocator, ARGAND_PICTURE_FRAMES, &limits, width, height, (uint32_t)count);
    ArgandResult result = p ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (p) {
        p->loops = loops;
        if (!(p->sources = argand_allocate(&allocator, count * sizeof *p->sources, ARGAND_ALIGNMENT(PictureSource)))) result = ARGAND_RESULT_ALLOCATION_FAILED;
        if (result == ARGAND_RESULT_OK) result = moving_bytes(p, frames, count);
        if (result == ARGAND_RESULT_OK) result = timed(p);
        for (size_t i = 0; result == ARGAND_RESULT_OK && i < count; ++i) {
            const ArgandTimeUs shown = frames[i].duration_us ? frames[i].duration_us : STOCK_DELAY_US;
            if (shown > UINT64_MAX / 2 - p->duration) result = argand_picture_refuse(said, ARGAND_RESULT_OUT_OF_RANGE, "The frames last too long.");
            else p->ends[i] = p->duration += shown;
            /* A JPEG has no transparency; a PNG may. */
            p->transparent |= argand_picture_sniff(frames[i].bytes) == ARGAND_PICTURE_PNG;
        }
        ArgandImageView first;
        if (result == ARGAND_RESULT_OK) result = argand_picture_pixels(p, 0, &first);
        if (result != ARGAND_RESULT_OK) destroy(p);
    }
    if (result == ARGAND_RESULT_ALLOCATION_FAILED) return argand_picture_refuse(said, result, "There is not enough memory for the picture.");
    if (result != ARGAND_RESULT_OK) return result;
    said->format = ARGAND_PICTURE_FRAMES;
    said->frames = (uint32_t)count;
    *out = p;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_picture_from_pixels(const ArgandImageView *pixels, const ArgandAllocator *provided, ArgandPicture **out)
{
    ArgandAllocator allocator;
    if (!out || !pixels || !pixels->pixels || !pixels->size.columns || !pixels->size.rows || pixels->stride < pixels->size.columns ||
        !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandPictureLimits limits = limits_of(NULL);
    const size_t width = pixels->size.columns, height = pixels->size.rows;
    if ((uint64_t)width * height > limits.pixels) return ARGAND_RESULT_OUT_OF_RANGE;
    if (pixels->stride > (SIZE_MAX - width) / height || (height - 1) * pixels->stride + width > pixels->count) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    const PictureRead read = {&allocator, &limits, NULL};
    PictureRaster raster;
    const ArgandResult result = argand_picture_raster(&read, (uint32_t)width, (uint32_t)height, &raster);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t y = 0; y < height; ++y) memcpy(raster.pixels + y * width, pixels->pixels + y * pixels->stride, width * sizeof(ArgandRgba));
    for (size_t i = 0; i < width * height && !raster.transparent; ++i) raster.transparent = raster.pixels[i].alpha != 255;
    ArgandPicture *p = create(&allocator, ARGAND_PICTURE_PIXELS, &limits, raster.width, raster.height, 1);
    if (!p) {
        argand_picture_raster_free(&allocator, &raster);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    p->transparent = raster.transparent;
    hold(p, 0, raster.pixels);
    *out = p;
    return ARGAND_RESULT_OK;
}

ArgandPicture *argand_picture_retain(ArgandPicture *picture)
{
    if (picture) ++picture->holders;
    return picture;
}

void argand_picture_release(ArgandPicture *picture)
{
    if (picture && !--picture->holders) destroy(picture);
}

ArgandPictureInfo argand_picture_info(const ArgandPicture *p)
{
    if (!p) return (ArgandPictureInfo){0};
    return (ArgandPictureInfo){.id = p->id, .format = p->format, .width = p->width, .height = p->height, .frames = p->frames, .loops = p->loops,
                           .duration_us = p->frames > 1 ? p->duration : 0, .transparent = p->transparent, .holders = p->holders};
}

ArgandResult argand_picture_frame_at(const ArgandPicture *p, ArgandTimeUs elapsed, uint32_t *frame, ArgandTimeUs *remaining)
{
    if (!p) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t shown = 0;
    ArgandTimeUs left = 0;
    if (p->frames > 1) {
        const ArgandTimeUs turn = elapsed / p->duration, at = elapsed % p->duration;
        if (p->loops && turn >= p->loops) shown = p->frames - 1;
        else {
            uint32_t low = 0, high = p->frames - 1;        /* The first frame that ends after `at`. */
            while (low < high) {
                const uint32_t middle = low + (high - low) / 2;
                if (p->ends[middle] > at) high = middle;
                else low = middle + 1;
            }
            shown = low;
            const bool final = shown + 1 == p->frames && p->loops && turn + 1 >= p->loops;
            left = final ? 0 : p->ends[shown] - at;
        }
    }
    if (frame) *frame = shown;
    if (remaining) *remaining = left;
    return ARGAND_RESULT_OK;
}

/* Make room for one more frame, letting go of others in turn. The first
 * frame stays: what shows a still picture may hold its pixels. */
static void make_room(ArgandPicture *p, size_t bytes)
{
    for (uint32_t tried = 0; tried < p->frames && p->cached + bytes > p->limits.cache_bytes; ++tried) {
        const uint32_t at = p->oldest;
        p->oldest = (p->oldest + 1) % p->frames;
        if (!at || !p->slots[at]) continue;
        argand_release(&p->allocator, p->slots[at], bytes, sizeof(uint32_t));
        p->slots[at] = NULL;
        p->cached -= bytes;
    }
}

static ArgandResult decode_frame(ArgandPicture *p, uint32_t frame)
{
    const size_t bytes = (size_t)p->width * p->height * sizeof(ArgandRgba);
    ArgandPictureReport unseen = {0};
    const PictureRead read = {&p->allocator, &p->limits, &unseen};
    PictureRaster raster = {0};
    ArgandResult result = ARGAND_RESULT_OK;
    const bool gif = p->gif.frame_count != 0;
    if (gif) {
        const ArgandByteView file = {p->bytes, p->byte_count};
        if (p->canvas.next > frame) p->canvas.next = 0;
        while (result == ARGAND_RESULT_OK && p->canvas.next <= frame) result = argand_picture_gif_next(&p->allocator, file, &p->gif, &p->canvas);
        if (result != ARGAND_RESULT_OK) p->canvas.next = 0;
    } else {
        result = read_still(&read, (ArgandByteView){p->bytes + p->sources[frame].offset, p->sources[frame].count}, false, &raster);
        if (result != ARGAND_RESULT_OK && result != ARGAND_RESULT_ALLOCATION_FAILED) {
            /* Its header was good and its data is not: the frame shows as clear. */
            result = argand_picture_raster(&read, p->width, p->height, &raster);
            p->transparent = true;
        }
    }
    if (result != ARGAND_RESULT_OK) return result;
    make_room(p, bytes);
    if (gif) {
        result = argand_picture_raster(&read, p->width, p->height, &raster);
        if (result != ARGAND_RESULT_OK) return result;
        memcpy(raster.pixels, p->canvas.pixels, bytes);
    }
    hold(p, frame, raster.pixels);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_picture_pixels(ArgandPicture *p, uint32_t frame, ArgandImageView *out)
{
    if (!p || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (frame >= p->frames) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!p->slots[frame]) {
        const ArgandResult result = still(p) ? ARGAND_RESULT_WRONG_PHASE : decode_frame(p, frame);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = (ArgandImageView){.pixels = p->slots[frame], .size = {p->width, p->height}, .stride = p->width, .count = (size_t)p->width * p->height};
    return ARGAND_RESULT_OK;
}
