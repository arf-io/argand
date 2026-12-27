/* Pictures read by the library: the pixels of small files as another reader
 * sees them, what is refused and why, memory that runs out, drawing into a
 * box, and (with --fuzz) files damaged at random. */
#include <argand/picture.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "picture_files.inc"
enum { FILES = sizeof files / sizeof *files };

static int failures;
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

/* Counts what is held, and fails one allocation when asked to. */
typedef struct Meter { size_t held, peak; long until_failure; } Meter;
static void *meter_allocate(void *context, size_t bytes, size_t alignment)
{
    Meter *m = context;
    (void)alignment;
    if (m->until_failure >= 0 && m->until_failure-- == 0) return NULL;
    m->held += bytes;
    if (m->held > m->peak) m->peak = m->held;
    return malloc(bytes ? bytes : 1);
}
static void meter_release(void *context, void *address, size_t bytes, size_t alignment)
{
    Meter *m = context;
    (void)alignment;
    if (bytes > m->held) { fprintf(stderr, "more released than taken\n"); abort(); }
    m->held -= bytes;
    free(address);
}

static ArgandByteView bytes_of(const File *file) { return (ArgandByteView){(const char *)file->bytes, file->count}; }
static bool near(int a, int b, int tolerance) { return a - b <= tolerance && b - a <= tolerance; }

static void check_files(void)
{
    for (size_t i = 0; i < FILES; ++i) {
        const File *f = &files[i];
        ArgandPicture *picture = NULL;
        ArgandPictureReport report;
        const ArgandResult result = argand_picture_decode(bytes_of(f), NULL, NULL, &picture, &report);
        if (result != ARGAND_RESULT_OK || report.reason[0]) {
            fprintf(stderr, "%s: %d %s\n", f->name, (int)result, report.reason);
            ++failures;
            argand_picture_release(picture);
            continue;
        }
        const ArgandPictureInfo info = argand_picture_info(picture);
        CHECK(info.width == f->width && info.height == f->height && info.frames == f->frames && info.holders == 1 && info.id);
        CHECK(report.width == f->width && report.height == f->height && report.frames == f->frames && report.format == info.format);
        /* The last frame first: a moving picture must be able to go back. */
        for (size_t p = f->probe_count; p--;) {
            const Probe *probe = &f->probes[p];
            ArgandImageView view;
            if (argand_picture_pixels(picture, probe->frame, &view) != ARGAND_RESULT_OK) { CHECK(!"pixels"); break; }
            const ArgandRgba is = view.pixels[(size_t)probe->y * view.stride + probe->x], want = probe->color;
            const bool same = is.alpha == want.alpha && (!want.alpha || (near(is.red, want.red, f->tolerance) &&
                              near(is.green, want.green, f->tolerance) && near(is.blue, want.blue, f->tolerance)));
            if (!same) {
                fprintf(stderr, "%s frame %lu at %lu,%lu: %d %d %d %d, not %d %d %d %d\n", f->name, (unsigned long)probe->frame,
                        (unsigned long)probe->x, (unsigned long)probe->y, is.red, is.green, is.blue, is.alpha, want.red, want.green, want.blue, want.alpha);
                ++failures;
            }
        }
        argand_picture_release(picture);
    }
}

static const File *named(const char *name)
{
    for (size_t i = 0; i < FILES; ++i) if (!strcmp(files[i].name, name)) return &files[i];
    abort();
}

static void check_motion(void)
{
    ArgandPicture *picture = NULL;
    CHECK(argand_picture_decode(bytes_of(named("gif_kept")), NULL, NULL, &picture, NULL) == ARGAND_RESULT_OK);
    const ArgandPictureInfo info = argand_picture_info(picture);
    /* 0 ms is played as 100; 20, 40 and 250 as they are. Looping twice more makes three times in all. */
    CHECK(info.duration_us == 410000 && info.loops == 3 && info.transparent);
    uint32_t frame = 9;
    ArgandTimeUs left = 9;
    CHECK(argand_picture_frame_at(picture, 0, &frame, &left) == ARGAND_RESULT_OK && frame == 0 && left == 100000);
    CHECK(argand_picture_frame_at(picture, 99999, &frame, &left) == ARGAND_RESULT_OK && frame == 0 && left == 1);
    CHECK(argand_picture_frame_at(picture, 100000, &frame, &left) == ARGAND_RESULT_OK && frame == 1 && left == 20000);
    CHECK(argand_picture_frame_at(picture, 410000 + 130000, &frame, &left) == ARGAND_RESULT_OK && frame == 2 && left == 30000);
    CHECK(argand_picture_frame_at(picture, 2 * 410000 + 200000, &frame, &left) == ARGAND_RESULT_OK && frame == 3 && left == 0);
    CHECK(argand_picture_frame_at(picture, UINT64_MAX, &frame, &left) == ARGAND_RESULT_OK && frame == 3 && left == 0);
    ArgandImageView view;
    CHECK(argand_picture_pixels(picture, 4, &view) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_picture_retain(picture) == picture && argand_picture_info(picture).holders == 2);
    argand_picture_release(picture);
    argand_picture_release(picture);

    /* A cache that holds one frame still shows every frame, in any order, and stays small. */
    Meter meter = {.until_failure = -1};
    const ArgandAllocator allocator = {&meter, meter_allocate, meter_release};
    const ArgandPictureLimits limits = {.cache_bytes = 1};
    CHECK(argand_picture_decode(bytes_of(named("gif_restored")), &limits, &allocator, &picture, NULL) == ARGAND_RESULT_OK);
    const size_t start = meter.held;
    for (uint32_t i = 0; i < 40; ++i) CHECK(argand_picture_pixels(picture, i * 7 % 4, &view) == ARGAND_RESULT_OK && view.count == 240);
    CHECK(meter.held <= start + 2 * 240 * sizeof(ArgandRgba));
    argand_picture_release(picture);
    CHECK(!meter.held);
}

static void check_frames(void)
{
    const File *a = named("png_rgba"), *b = named("jpeg_420"), *other = named("jpeg_inks");
    ArgandPictureFrame frames[3] = {{bytes_of(a), 40000}, {bytes_of(b), 0}, {bytes_of(a), 60000}};
    ArgandPicture *picture = NULL;
    ArgandPictureReport report;
    CHECK(argand_picture_decode_frames(frames, 3, 0, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK && report.frames == 3);
    const ArgandPictureInfo info = argand_picture_info(picture);
    CHECK(info.format == ARGAND_PICTURE_FRAMES && info.frames == 3 && info.duration_us == 200000 && !info.loops && info.width == 21);
    uint32_t frame = 0;
    CHECK(argand_picture_frame_at(picture, 10 * 200000 + 150000, &frame, NULL) == ARGAND_RESULT_OK && frame == 2);
    ArgandImageView first, second;
    CHECK(argand_picture_pixels(picture, 0, &first) == ARGAND_RESULT_OK && first.pixels[0].alpha == 0);
    CHECK(argand_picture_pixels(picture, 1, &second) == ARGAND_RESULT_OK && second.pixels[0].alpha == 255);
    argand_picture_release(picture);
    picture = NULL;
    frames[1].bytes = bytes_of(other);
    CHECK(argand_picture_decode_frames(frames, 3, 0, NULL, NULL, &picture, &report) == ARGAND_RESULT_INVALID_ARGUMENT && !picture);
    CHECK(strstr(report.reason, "one size"));
    frames[1].bytes = bytes_of(named("gif_kept"));
    CHECK(argand_picture_decode_frames(frames, 3, 0, NULL, NULL, &picture, &report) == ARGAND_RESULT_INVALID_ARGUMENT && report.reason[0]);
    const ArgandPictureLimits two = {.frames = 2};
    CHECK(argand_picture_decode_frames(frames, 3, 0, &two, NULL, &picture, &report) == ARGAND_RESULT_OUT_OF_RANGE && report.reason[0]);
    CHECK(argand_picture_decode_frames(frames, 0, 0, NULL, NULL, &picture, &report) == ARGAND_RESULT_INVALID_ARGUMENT && !picture);
}

static void refused(const unsigned char *bytes, size_t count, const ArgandPictureLimits *limits, ArgandResult want, const char *reason)
{
    Meter meter = {.until_failure = -1};
    const ArgandAllocator allocator = {&meter, meter_allocate, meter_release};
    ArgandPicture *picture = NULL;
    ArgandPictureReport report;
    const ArgandResult result = argand_picture_decode((ArgandByteView){(const char *)bytes, count}, limits, &allocator, &picture, &report);
    if (result != want || picture || !strstr(report.reason, reason) || meter.held) {
        fprintf(stderr, "refused with %d \"%s\", not %d \"%s\" (%lu bytes held)\n", (int)result, report.reason, (int)want, reason, (unsigned long)meter.held);
        ++failures;
    }
    argand_picture_release(picture);
    /* A refusal of a size comes before the memory for it: what is held by then follows the file's own length. */
    if (want == ARGAND_RESULT_OUT_OF_RANGE) CHECK(meter.peak < 65536 + 4 * count);
}

static uint32_t crc32(const unsigned char *data, size_t count)
{
    uint32_t crc = 0xffffffffu;
    while (count--) {
        crc ^= *data++;
        for (int k = 0; k < 8; ++k) crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0);
    }
    return ~crc;
}

static void be32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }

static void check_refusals(void)
{
    unsigned char copy[4096];
    const File *png = named("png_rgba"), *jpeg = named("jpeg_420"), *gif = named("gif_kept");
    refused((const unsigned char *)"", 0, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "empty");
    refused((const unsigned char *)"%PDF-1.7", 8, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "not a PNG, JPEG or GIF");
    refused(png->bytes, 20, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "ends before its header");
    refused(jpeg->bytes, 30, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "ends before its picture");
    refused(gif->bytes, 10, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "ends before its header");
    refused(gif->bytes, 13, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "no picture in it");
    memcpy(copy, png->bytes, png->count);
    copy[20] ^= 1;
    refused(copy, png->count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "checksum");
    /* A header that promises four thousand million pixels. */
    be32(copy + 16, 65535);
    be32(copy + 20, 65535);
    be32(copy + 29, crc32(copy + 12, 17));
    refused(copy, png->count, NULL, ARGAND_RESULT_OUT_OF_RANGE, "65535 by 65535 pixels");
    be32(copy + 16, 0);
    be32(copy + 29, crc32(copy + 12, 17));
    refused(copy, png->count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "no width");
    const ArgandPictureLimits side = {.side = 20}, area = {.pixels = 272}, one = {.frames = 1};
    refused(png->bytes, png->count, &side, ARGAND_RESULT_OUT_OF_RANGE, "at most 20 on a side");
    refused(jpeg->bytes, jpeg->count, &area, ARGAND_RESULT_OUT_OF_RANGE, "272 in all");
    refused(gif->bytes, gif->count, &one, ARGAND_RESULT_OUT_OF_RANGE, "more frames");
    /* Arithmetic coding and twelve bits, by the frame header alone. */
    memcpy(copy, jpeg->bytes, jpeg->count);
    for (size_t i = 2; i + 10 < jpeg->count; ++i) if (copy[i] == 0xff && copy[i + 1] == 0xc0) {
        copy[i + 1] = 0xc9;
        refused(copy, jpeg->count, NULL, ARGAND_RESULT_UNSUPPORTED_CAPABILITY, "arithmetic");
        copy[i + 1] = 0xc1;
        copy[i + 4] = 12;
        refused(copy, jpeg->count, NULL, ARGAND_RESULT_UNSUPPORTED_CAPABILITY, "12 bits");
        break;
    }
    /* Cut short, each still shows what is there and says that some is missing. */
    const File *const cut[] = {png, jpeg, gif, named("jpeg_progressive")};
    for (size_t i = 0; i < sizeof cut / sizeof *cut; ++i) {
        ArgandPicture *picture = NULL;
        ArgandPictureReport report;
        CHECK(argand_picture_decode((ArgandByteView){(const char *)cut[i]->bytes, cut[i]->count - 60}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK);
        CHECK(strstr(report.reason, "damaged") && report.width == cut[i]->width);
        argand_picture_release(picture);
    }
    ArgandPicture *picture = NULL;
    CHECK(argand_picture_decode((ArgandByteView){NULL, 4}, NULL, NULL, &picture, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && !picture);
    CHECK(argand_picture_decode(bytes_of(png), NULL, NULL, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* ---- hostile files ---- */

typedef struct Bytes { unsigned char data[1 << 18]; size_t count; } Bytes;
static void add(Bytes *b, const void *data, size_t count)
{
    if (count > sizeof b->data - b->count) abort();
    memcpy(b->data + b->count, data, count);
    b->count += count;
}
static void add_byte(Bytes *b, unsigned value) { const unsigned char byte = (unsigned char)value; add(b, &byte, 1); }
static void add_le16(Bytes *b, unsigned value) { add_byte(b, value & 255); add_byte(b, value >> 8); }
static void add_be16(Bytes *b, unsigned value) { add_byte(b, value >> 8); add_byte(b, value & 255); }
static void add_chunk(Bytes *b, const char *tag, const void *data, size_t count)
{
    unsigned char length[4], crc[4];
    be32(length, (uint32_t)count);
    add(b, length, 4);
    const size_t from = b->count;
    add(b, tag, 4);
    add(b, data, count);
    be32(crc, crc32(b->data + from, count + 4));
    add(b, crc, 4);
}

static void gif_start(Bytes *b, unsigned width, unsigned height)
{
    b->count = 0;
    add(b, "GIF89a", 6);
    add_le16(b, width);
    add_le16(b, height);
    add(b, "\x80\0\0" "\0\0\0" "\xff\xff\xff", 9);
}
/* A frame without a delay, whose data is one white pixel. */
static void gif_frame(Bytes *b, unsigned width, unsigned height, unsigned disposal)
{
    add(b, "\x21\xf9\x04", 3);
    add_byte(b, disposal << 2);
    add(b, "\0\0\0\0" "\x2c\0\0\0\0", 9);
    add_le16(b, width);
    add_le16(b, height);
    add(b, "\0" "\x02\x02\x4c\x01\0", 6);
}

static void png_start(Bytes *b, uint32_t width, uint32_t height, unsigned depth, unsigned type)
{
    unsigned char header[13] = {0};
    be32(header, width);
    be32(header + 4, height);
    header[8] = (unsigned char)depth;
    header[9] = (unsigned char)type;
    b->count = 0;
    add(b, "\x89PNG\r\n\x1a\n", 8);
    add_chunk(b, "IHDR", header, 13);
}

/* A progressive JPEG of one color whose code tables hold the one symbol given, so that a scan of two bytes covers a run of blocks. */
static void jpeg_start(Bytes *b, unsigned width, unsigned height, unsigned symbol)
{
    b->count = 0;
    add(b, "\xff\xd8\xff\xdb\0\x43\0", 7);
    for (int i = 0; i < 64; ++i) add_byte(b, 1);
    for (unsigned kind = 0; kind < 2; ++kind) {
        add(b, "\xff\xc4\0\x14", 4);
        add_byte(b, kind << 4);
        add_byte(b, 1);
        for (int i = 0; i < 15; ++i) add_byte(b, 0);
        add_byte(b, kind ? symbol : 0);
    }
    add(b, "\xff\xc2\0\x0b\x08", 5);
    add_be16(b, height);
    add_be16(b, width);
    add(b, "\x01\x01\x11\0", 4);
}
static void jpeg_scan(Bytes *b, unsigned from, unsigned to, unsigned bits, const void *data, size_t count)
{
    add(b, "\xff\xda\0\x08\x01\x01\0", 7);
    add_byte(b, from);
    add_byte(b, to);
    add_byte(b, bits);
    add(b, data, count);
}

/* Small files that ask for much. ctest stops the test when one of them gets the time it wants. */
static void check_hostile(void)
{
    static Bytes b;
    ArgandPicture *picture = NULL;
    ArgandPictureReport report;
    ArgandImageView view;

    /* Ten thousand frames without a delay: a hundred ms each, and any of them at once. One more is refused. */
    gif_start(&b, 3, 2);
    for (int i = 0; i < 10000; ++i) gif_frame(&b, 3, 2, (unsigned)i % 4);
    add_byte(&b, 0x3b);
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK && !report.reason[0]);
    ArgandPictureInfo info = argand_picture_info(picture);
    CHECK(info.frames == 10000 && info.duration_us == UINT64_C(1000000000));
    CHECK(argand_picture_pixels(picture, 9999, &view) == ARGAND_RESULT_OK && view.pixels[0].red == 255 && view.pixels[0].alpha == 255);
    CHECK(argand_picture_pixels(picture, 1, &view) == ARGAND_RESULT_OK && view.count == 6);
    argand_picture_release(picture);
    --b.count;
    gif_frame(&b, 3, 2, 0);
    refused(b.data, b.count, NULL, ARGAND_RESULT_OUT_OF_RANGE, "more frames");
    /* Frames far larger than the picture, and many that each keep a copy of a large one. */
    gif_start(&b, 3, 2);
    gif_frame(&b, 65535, 65535, 0);
    refused(b.data, b.count, NULL, ARGAND_RESULT_OUT_OF_RANGE, "more pixels");
    gif_start(&b, 5000, 5000);
    for (int i = 0; i < 50; ++i) gif_frame(&b, 1, 1, 3);
    refused(b.data, b.count, NULL, ARGAND_RESULT_OUT_OF_RANGE, "more pixels");
    /* Lengths that point past the end, of a block, of a palette and of the picture itself. */
    gif_start(&b, 3, 2);
    gif_frame(&b, 3, 2, 0);
    b.data[b.count - 4] = 200;
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK && strstr(report.reason, "damaged"));
    argand_picture_release(picture);
    b.data[10] = 0x87;
    refused(b.data, b.count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "no picture in it");

    /* A picture of 36 million pixels, eight bytes each, in a file of a hundred bytes: refused before the memory for it. */
    static const unsigned char nothing[10] = {0x78, 0x9c, 0x63, 0, 0, 0, 1, 0, 1};
    Meter meter = {.until_failure = -1};
    const ArgandAllocator allocator = {&meter, meter_allocate, meter_release};
    png_start(&b, 6000, 6000, 16, 6);
    add_chunk(&b, "IDAT", nothing, sizeof nothing);
    picture = NULL;
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, &allocator, &picture, &report) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!picture && strstr(report.reason, "too short") && meter.peak < 65536);
    /* A chunk as long as a number can say, before and in the picture data; and a size whose bytes do not fit 32 bits. */
    png_start(&b, 2, 2, 8, 6);
    add(&b, "\xff\xff\xff\xff" "gAMA" "\0\0\0\0", 12);
    refused(b.data, b.count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "ends before its picture");
    memcpy(b.data + b.count - 8, "IDAT", 4);
    refused(b.data, b.count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "damaged");
    const ArgandPictureLimits open = {.side = UINT32_MAX, .pixels = UINT64_MAX};
    png_start(&b, 65535, 65535, 16, 6);
    add_chunk(&b, "IDAT", nothing, sizeof nothing);
    meter.peak = 0;
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, &open, &allocator, &picture, &report) == ARGAND_RESULT_INVALID_ARGUMENT && meter.peak < 65536);

    /* Picture data in two parts, cut off at every length: also between the last part and its checksum. */
    static const unsigned char dot[] = {0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0, 0x05, 0, 0x01, 0xff};
    png_start(&b, 1, 1, 8, 6);
    add_chunk(&b, "IDAT", dot, 5);
    add_chunk(&b, "IDAT", dot + 5, sizeof dot - 5);
    for (size_t n = b.count; n; --n) {
        unsigned char *exact = malloc(n);
        if (!exact) abort();
        memcpy(exact, b.data, n);
        picture = NULL;
        const ArgandResult result = argand_picture_decode((ArgandByteView){(char *)exact, n}, NULL, NULL, &picture, &report);
        free(exact);
        if (n == b.count) CHECK(result == ARGAND_RESULT_OK && argand_picture_pixels(picture, 0, &view) == ARGAND_RESULT_OK && view.pixels[0].red == 255 && !view.pixels[0].green);
        CHECK(result == ARGAND_RESULT_OK ? picture != NULL : !picture && report.reason[0]);
        argand_picture_release(picture);
    }

    jpeg_start(&b, 6000, 6000, 0xe0);
    jpeg_scan(&b, 0, 0, 0, "\0\0", 2);
    meter.peak = 0;
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, &allocator, &picture, &report) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!picture && strstr(report.reason, "too short") && meter.peak < 65536);
    /* Scans of 19 bytes that go over 16 million pixels: a thousand million pixels are the end of it. Each code is a zero,
     * then fourteen bits that say how many blocks have nothing new. */
    unsigned char runs[19] = {0};
    for (unsigned i = 0; i < 150; ++i) if (i % 15 % 2) runs[i / 8] |= (unsigned char)(0x80 >> i % 8);
    static const unsigned char zeros[1 << 16];
    jpeg_start(&b, 4000, 4000, 0xe0);
    jpeg_scan(&b, 0, 0, 0, zeros, sizeof zeros);
    for (int i = 0; i < 100; ++i) jpeg_scan(&b, 1, 63, i ? 0x10 : 1, runs, sizeof runs);
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!picture && strstr(report.reason, "more often"));
    /* Restarts that never come: the rest of the interval is skipped, not guessed. */
    jpeg_start(&b, 4000, 4000, 0);
    add(&b, "\xff\xdd\0\x04\xff\xff", 6);
    for (int i = 0; i < 60; ++i) jpeg_scan(&b, 0, 0, i ? 0x10 : 0, zeros, i ? 0 : 1 << 15);
    CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK && strstr(report.reason, "damaged"));
    argand_picture_release(picture);

    /* Wrong tables: three codes of one bit, more symbols than there are, a number and a kind that do not exist,
     * a table cut off, a scan whose table never came. */
    static const struct { size_t at; unsigned value; const char *reason; } wrong[] = {
        {76, 3, "code table"}, {91, 255, "code table"}, {75, 0x04, "code table"}, {75, 0x20, "code table"}, {74, 0x12, "code table"},
        {75, 0x01, "missing"}, {5, 0x42, "quantizer"}, {6, 0x04, "quantizer"}, {6, 0x10, "quantizer"},
    };
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; ++i) {
        jpeg_start(&b, 8, 8, 0);
        jpeg_scan(&b, 0, 0, 0, "\0\0\xff\xd9", 4);
        if (!i) {
            CHECK(argand_picture_decode((ArgandByteView){(char *)b.data, b.count}, NULL, NULL, &picture, &report) == ARGAND_RESULT_OK && !report.reason[0]);
            argand_picture_release(picture);
        }
        b.data[wrong[i].at] = (unsigned char)wrong[i].value;
        refused(b.data, b.count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, wrong[i].reason);
    }

    b.count = 0;
    add(&b, "\xff\xd8\xff\xc4\0\x16\0\x03\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x01\x02\x03\xff\xd9", 28);
    refused(b.data, b.count, NULL, ARGAND_RESULT_INVALID_ARGUMENT, "code table");

    /* Every file cut off at every length: read or refused with a reason, and nothing is held. */
    for (size_t i = 0; i < FILES; ++i) for (size_t n = 0; n < files[i].count; ++n) {
        unsigned char *exact = malloc(n ? n : 1);
        if (!exact) abort();
        memcpy(exact, files[i].bytes, n);
        meter = (Meter){.until_failure = -1};
        picture = NULL;
        const ArgandResult result = argand_picture_decode((ArgandByteView){(char *)exact, n}, NULL, &allocator, &picture, &report);
        free(exact);
        CHECK(result == ARGAND_RESULT_OK ? picture != NULL : !picture && report.reason[0]);
        for (uint32_t frame = result == ARGAND_RESULT_OK ? argand_picture_info(picture).frames : 0; frame--;) CHECK(argand_picture_pixels(picture, frame, &view) == ARGAND_RESULT_OK);
        argand_picture_release(picture);
        CHECK(!meter.held);
    }
}

/* Every allocation fails in turn; each failure is reported and leaves nothing behind. */
static void check_memory(void)
{
    for (size_t i = 0; i < FILES; ++i) {
        bool done = false;
        for (long at = 0; !done && at < 200; ++at) {
            Meter meter = {.until_failure = at};
            const ArgandAllocator allocator = {&meter, meter_allocate, meter_release};
            ArgandPicture *picture = NULL;
            ArgandPictureReport report;
            ArgandResult result = argand_picture_decode(bytes_of(&files[i]), NULL, &allocator, &picture, &report);
            if (result == ARGAND_RESULT_OK) {
                ArgandImageView view;
                for (uint32_t frame = 0; result == ARGAND_RESULT_OK && frame < files[i].frames; ++frame) result = argand_picture_pixels(picture, frame, &view);
                /* A picture that ran out of memory once works when there is some. */
                if (result == ARGAND_RESULT_ALLOCATION_FAILED) CHECK(argand_picture_pixels(picture, files[i].frames - 1, &view) == ARGAND_RESULT_OK);
                argand_picture_release(picture);
            } else CHECK(!picture && strstr(report.reason, "memory"));
            CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
            CHECK(!meter.held);
            done = meter.until_failure >= 0;
        }
        CHECK(done);
    }
}

static void check_drawing(void)
{
    const ArgandRgba red = {255, 0, 0, 255}, blue = {0, 0, 255, 255}, black = {0, 0, 0, 255}, white = {255, 255, 255, 255};
    /* Four columns by two rows: red | blue over black | white, two wide each. */
    const ArgandRgba pixels[8] = {red, red, blue, blue, black, black, white, white};
    ArgandPicture *picture = NULL;
    const ArgandImageView view = {pixels, {4, 2}, 4, 8};
    CHECK(argand_picture_from_pixels(&view, NULL, &picture) == ARGAND_RESULT_OK);
    CHECK(argand_picture_info(picture).format == ARGAND_PICTURE_PIXELS && !argand_picture_info(picture).transparent);
#define IS(p, q) (!memcmp(&(p), &(q), sizeof(ArgandRgba)))
    const ArgandRgba clear = {0};
    ArgandRgba out[16 * 16];
    /* At its own size, one to one: the same bytes. */
    ArgandPictureDraw draw = {.box = {4, 2}, .cell = {1, 1}, .area = {{0, 0}, {4, 2}}};
    CHECK(argand_picture_draw(picture, &draw, out, 4, 8) == ARGAND_RESULT_OK && !memcmp(out, pixels, sizeof pixels));
    /* Whole in a square of eight: two clear rows above and below; aligned to the top, four below. */
    draw = (ArgandPictureDraw){.box = {2, 2}, .cell = {4, 4}, .area = {{0, 0}, {8, 8}}, .look.nearest = true};
    CHECK(argand_picture_draw(picture, &draw, out, 8, 64) == ARGAND_RESULT_OK);
    CHECK(IS(out[8], clear) && IS(out[16], red) && IS(out[23], blue) && IS(out[40], black) && IS(out[47], white) && IS(out[48], clear));
    draw.look.align_y = -1.0;
    CHECK(argand_picture_draw(picture, &draw, out, 8, 64) == ARGAND_RESULT_OK && IS(out[0], red) && IS(out[31], white) && IS(out[32], clear));
    /* Covering it cuts the sides; stretching keeps every color; a part of it shows only that part. */
    draw.look = (ArgandPictureLook){.fit = ARGAND_PICTURE_COVER, .nearest = true};
    CHECK(argand_picture_draw(picture, &draw, out, 8, 64) == ARGAND_RESULT_OK && IS(out[0], red) && IS(out[7], blue) && IS(out[63], white));
    draw.look.align_x = 1.0;
    CHECK(argand_picture_draw(picture, &draw, out, 8, 64) == ARGAND_RESULT_OK && IS(out[0], blue) && IS(out[56], white));
    draw.look = (ArgandPictureLook){.fit = ARGAND_PICTURE_STRETCH, .nearest = true, .crop = {0.5, 0.5, 0.5, 0.5}, .transparency = 0.5};
    CHECK(argand_picture_draw(picture, &draw, out, 8, 64) == ARGAND_RESULT_OK);
    const ArgandRgba half_white = {255, 255, 255, 128};
    CHECK(IS(out[0], half_white) && IS(out[63], half_white));
    /* Three and a half rows of seven: a smooth picture ends in a quarter of a row, whole pixels end at a whole one. */
    draw = (ArgandPictureDraw){.box = {1, 1}, .cell = {7, 7}, .area = {{0, 0}, {7, 7}}};
    CHECK(argand_picture_draw(picture, &draw, out, 7, 49) == ARGAND_RESULT_OK && out[7].alpha == 64 && out[14].alpha == 255 && out[35].alpha == 64);
    draw.look.nearest = true;
    CHECK(argand_picture_draw(picture, &draw, out, 7, 49) == ARGAND_RESULT_OK && IS(out[7], clear) && IS(out[14], red) && IS(out[34], white) && IS(out[35], clear));
    /* Shrunk to one pixel: the mean of red, blue, black and white in linear light. */
    draw = (ArgandPictureDraw){.box = {1, 1}, .cell = {1, 1}, .area = {{0, 0}, {1, 1}}, .look.fit = ARGAND_PICTURE_STRETCH};
    CHECK(argand_picture_draw(picture, &draw, out, 1, 1) == ARGAND_RESULT_OK && out[0].red == 188 && out[0].green == 137 && out[0].blue == 188 && out[0].alpha == 255);
    /* Part of the box drawn alone is the same as that part of the whole. */
    draw = (ArgandPictureDraw){.box = {2, 1}, .cell = {8, 16}, .area = {{0, 0}, {16, 16}}};
    ArgandRgba part[5 * 3];
    CHECK(argand_picture_draw(picture, &draw, out, 16, 256) == ARGAND_RESULT_OK);
    draw.area = (ArgandCellRect){{6, 5}, {5, 3}};
    CHECK(argand_picture_draw(picture, &draw, part, 5, 15) == ARGAND_RESULT_OK);
    for (size_t y = 0; y < 3; ++y) CHECK(!memcmp(part + 5 * y, out + 16 * (y + 5) + 6, 5 * sizeof *part));
    /* Outside the box on either side there is nothing. */
    draw.area = (ArgandCellRect){{-5, -3}, {5, 3}};
    CHECK(argand_picture_draw(picture, &draw, part, 5, 15) == ARGAND_RESULT_OK && IS(part[0], clear) && IS(part[14], clear));
    /* Its own size is 8 by 16 pixels to a cell, whatever the cell is. */
    draw = (ArgandPictureDraw){.box = {2, 1}, .cell = {8, 16}, .area = {{0, 0}, {16, 16}}, .look.fit = ARGAND_PICTURE_NONE};
    CHECK(argand_picture_draw(picture, &draw, out, 16, 256) == ARGAND_RESULT_OK && IS(out[16 * 7 + 6], red) && IS(out[16 * 8 + 9], white) && IS(out[0], clear));
    draw.look.align_x = 1.5;
    CHECK(argand_picture_draw(picture, &draw, out, 16, 256) == ARGAND_RESULT_OUT_OF_RANGE);
    draw.look = (ArgandPictureLook){.crop = {0.6, 0, 0.6, 0}};
    CHECK(argand_picture_draw(picture, &draw, out, 16, 256) == ARGAND_RESULT_OUT_OF_RANGE);
    draw.look = (ArgandPictureLook){0};
    CHECK(argand_picture_draw(picture, &draw, out, 16, 255) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    draw.cell.columns = 1u << 30;
    CHECK(argand_picture_draw(picture, &draw, out, 16, 256) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_picture_release(picture);
    ArgandCellSize cells = argand_picture_cells(640, 480, (ArgandCellSize){0}, 0);
    CHECK(cells.columns == 80 && cells.rows == 30);
    cells = argand_picture_cells(640, 480, (ArgandCellSize){10, 10}, 40);
    CHECK(cells.columns == 40 && cells.rows == 30);
    cells = argand_picture_cells(640, 480, (ArgandCellSize){0}, 40);
    CHECK(cells.columns == 40 && cells.rows == 15);
    cells = argand_picture_cells(1, 1, (ArgandCellSize){0}, 0);
    CHECK(cells.columns == 1 && cells.rows == 1);
    ArgandImageView wrong = view;
    wrong.count = 7;
    picture = NULL;
    CHECK(argand_picture_from_pixels(&wrong, NULL, &picture) == ARGAND_RESULT_INSUFFICIENT_BUFFER && !picture);
}

/* Write another size where the file says its own. */
static void set_size(unsigned char *bytes, size_t count, unsigned width, unsigned height)
{
    const ArgandPictureFormat format = argand_picture_sniff((ArgandByteView){(char *)bytes, count});
    if (format == ARGAND_PICTURE_PNG && count > 24) {
        be32(bytes + 16, width);
        be32(bytes + 20, height);
    } else if (format == ARGAND_PICTURE_GIF && count > 10) {
        bytes[6] = (unsigned char)width;
        bytes[7] = (unsigned char)(width >> 8);
        bytes[8] = (unsigned char)height;
        bytes[9] = (unsigned char)(height >> 8);
    } else if (format == ARGAND_PICTURE_JPEG) {
        for (size_t i = 2; i + 9 < count; ++i) if (bytes[i] == 0xff && (bytes[i + 1] == 0xc0 || bytes[i + 1] == 0xc2)) {
            bytes[i + 5] = (unsigned char)(height >> 8);
            bytes[i + 6] = (unsigned char)height;
            bytes[i + 7] = (unsigned char)(width >> 8);
            bytes[i + 8] = (unsigned char)width;
            return;
        }
    }
}

static uint64_t fuzz_state;
static uint64_t fuzz_next(void)
{
    fuzz_state ^= fuzz_state << 13;
    fuzz_state ^= fuzz_state >> 7;
    fuzz_state ^= fuzz_state << 17;
    return fuzz_state;
}

/* Give every part of a damaged PNG a right checksum, so the damage is read. */
static void mend_png(unsigned char *bytes, size_t count)
{
    for (size_t at = 8; count >= at + 12;) {
        const size_t length = (size_t)bytes[at] << 24 | (size_t)bytes[at + 1] << 16 | (size_t)bytes[at + 2] << 8 | bytes[at + 3];
        if (length > count - at - 12) return;
        be32(bytes + at + 8 + length, crc32(bytes + at + 4, length + 4));
        at += length + 12;
    }
}

/* Damaged files, from fixed seeds. Each lies in a buffer of its exact length;
 * it is read or refused with a reason, within a bound on memory, and what is
 * read can be drawn. */
static void fuzz(unsigned long rounds, unsigned long seed)
{
    enum { CAPACITY = 1 << 13 };
    static unsigned char work[CAPACITY];
    const ArgandPictureLimits limits = {.side = 512, .pixels = 1 << 16, .frames = 64, .cache_bytes = 1 << 20};
    unsigned long read = 0, whole = 0;
    size_t peak = 0;
    fuzz_state = 88172645463325252ull + seed;
    for (unsigned long round = 0; round < rounds; ++round) {
        const File *from = &files[fuzz_next() % FILES];
        size_t n = from->count;
        memcpy(work, from->bytes, n);
        for (unsigned changes = 1 + (unsigned)(fuzz_next() % 6); changes--;) {
            const size_t at = fuzz_next() % n;
            switch (fuzz_next() % 6) {
                case 0: work[at] = (unsigned char)fuzz_next(); break;
                case 1: work[at] ^= (unsigned char)(1u << fuzz_next() % 8); break;
                case 2: work[at] = fuzz_next() & 1 ? 0xff : 0; break;
                case 3: if (fuzz_next() % 4 == 0 && at > 16) n = at; break;
                case 4: {
                    const size_t length = 1 + fuzz_next() % 16;
                    if (at + length < n) { memmove(work + at, work + at + length, n - at - length); n -= length; }
                    break;
                }
                default: {
                    const File *other = &files[fuzz_next() % FILES];
                    const size_t source = fuzz_next() % other->count, room = other->count - source, length = 1 + fuzz_next() % (room < 80 ? room : 80);
                    if (n + length < CAPACITY) { memmove(work + at + length, work + at, n - at); memcpy(work + at, other->bytes + source, length); n += length; }
                    break;
                }
            }
        }
        if (fuzz_next() % 8) memcpy(work, from->bytes, 8 < n ? 8 : n);
        if (fuzz_next() % 4 == 0) set_size(work, n, (unsigned)(fuzz_next() % 600), (unsigned)(fuzz_next() % 300));
        if (fuzz_next() % 8 && argand_picture_sniff((ArgandByteView){(char *)work, n}) == ARGAND_PICTURE_PNG) mend_png(work, n);
        unsigned char *exact = malloc(n);
        if (!exact) abort();
        memcpy(exact, work, n);
        Meter meter = {.until_failure = fuzz_next() % 16 ? -1 : (long)(fuzz_next() % 12)};
        const ArgandAllocator allocator = {&meter, meter_allocate, meter_release};
        ArgandPicture *picture = NULL;
        ArgandPictureReport report;
        const ArgandResult result = argand_picture_decode((ArgandByteView){(char *)exact, n}, &limits, &allocator, &picture, &report);
        free(exact);
        if (result == ARGAND_RESULT_OK) {
            ++read;
            whole += !report.reason[0];
            const ArgandPictureInfo info = argand_picture_info(picture);
            CHECK(info.width <= 512 && info.height <= 512 && info.frames <= 64);
            ArgandRgba out[64];
            for (uint32_t frame = info.frames; frame--;) {
                const ArgandPictureDraw draw = {.frame = frame, .box = {8, 4}, .cell = {1, 2}, .area = {{0, 0}, {8, 8}}, .look.fit = (ArgandPictureFit)(round % 4)};
                const ArgandResult drawn = argand_picture_draw(picture, &draw, out, 8, 64);
                CHECK(drawn == ARGAND_RESULT_OK || drawn == ARGAND_RESULT_ALLOCATION_FAILED);
            }
            argand_picture_release(picture);
        } else CHECK(!picture && report.reason[0]);
        CHECK(!meter.held);
        if (meter.peak > peak) peak = meter.peak;
    }
    /* The bound is of the readers' own making: file, unpacked lines, planes and pictures of 65,536 pixels, and the cache. */
    CHECK(peak < 4u << 20);
    printf("%lu damaged files: %lu read, %lu of them whole; at most %lu KiB held\n", rounds, read, whole, (unsigned long)(peak >> 10));
    CHECK(read > rounds / 10 && read < rounds);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--fuzz")) fuzz(argc > 2 ? strtoul(argv[2], NULL, 10) : 60000, argc > 3 ? strtoul(argv[3], NULL, 10) : 0);
    else {
        check_files();
        check_motion();
        check_frames();
        check_refusals();
        check_hostile();
        check_memory();
        check_drawing();
    }
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures != 0;
}
