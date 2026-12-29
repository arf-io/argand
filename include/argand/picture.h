#ifndef ARGAND_PICTURE_H
#define ARGAND_PICTURE_H

#include <argand/content.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pictures: a still or a moving image read from the bytes of a file.
 *
 *   PNG    every color type and bit depth, interlaced or not, with
 *          transparency. An animated PNG shows its still picture.
 *   JPEG   baseline and progressive, gray, color and CMYK, every chroma
 *          layout, turned as its Exif orientation says. Not supported:
 *          arithmetic coding, 12-bit and lossless files.
 *   GIF    every frame, with transparency, disposal, delays and loops.
 *          A delay of 10 ms or less is played as 100 ms, as browsers do.
 *
 * The library never opens a file: the caller reads it. A picture is a file
 * from someone else, so its size is compared with the limits before memory
 * is taken for it, and every offset and count in it is checked when used.
 *
 * A picture is immutable and counted. argand_picture_retain adds a holder and
 * argand_picture_release removes one; the last release frees it. The count and
 * the cache of decoded frames are not atomic: pictures shared by two trees
 * need both trees driven from one thread. */
typedef struct ArgandPicture ArgandPicture;

typedef enum ArgandPictureFormat {
    ARGAND_PICTURE_UNKNOWN, ARGAND_PICTURE_PIXELS, ARGAND_PICTURE_PNG, ARGAND_PICTURE_JPEG, ARGAND_PICTURE_GIF,
    ARGAND_PICTURE_FRAMES          /* Several still files played one after the other. */
} ArgandPictureFormat;

/* Zero members select the stock limits, which are also what a scene's image
 * resource uses: 16384 pixels on a side, 40,000,000 pixels in one frame and
 * 10,000 frames. all_pixels bounds the work one file can ask for (stock
 * 1,000,000,000): every frame of a GIF is drawn over the one before, and
 * every scan of a JPEG goes over its picture again; both are added up.
 * cache_bytes bounds the decoded frames a moving picture keeps (stock
 * 64 MiB); it always keeps the first and the one shown last. */
typedef struct ArgandPictureLimits {
    uint32_t side, frames;
    uint64_t pixels, all_pixels;
    size_t cache_bytes;
} ArgandPictureLimits;

/* What a file is, filled in as far as it was read, also when it is refused.
 * reason says in one sentence why it was refused; after a success it is
 * empty, or says what is missing from a damaged file that still shows. */
typedef struct ArgandPictureReport {
    ArgandPictureFormat format;
    uint32_t width, height, frames;
    char reason[160];
} ArgandPictureReport;

/* The kind of file the first bytes name, or ARGAND_PICTURE_UNKNOWN. */
ArgandPictureFormat argand_picture_sniff(ArgandByteView bytes);

/* Read one file. INVALID_ARGUMENT: not a picture, or damaged beyond use.
 * OUT_OF_RANGE: over a limit. UNSUPPORTED_CAPABILITY: a kind of PNG, JPEG or
 * GIF that is not read. limits and report are optional. The bytes are copied
 * where they are needed later. Failures leave *out unchanged. */
ArgandResult argand_picture_decode(ArgandByteView bytes, const ArgandPictureLimits *limits, const ArgandAllocator *allocator,
                           ArgandPicture **out, ArgandPictureReport *report);

/* A moving picture from still PNG and JPEG files of one size, such as the
 * frames of a film. A duration of zero is 100 ms. loops is how many times it
 * plays; zero plays it for ever. */
typedef struct ArgandPictureFrame { ArgandByteView bytes; ArgandTimeUs duration_us; } ArgandPictureFrame;
ArgandResult argand_picture_decode_frames(const ArgandPictureFrame *frames, size_t count, uint32_t loops,
                                  const ArgandPictureLimits *limits, const ArgandAllocator *allocator,
                                  ArgandPicture **out, ArgandPictureReport *report);

/* A still picture from pixels, which are copied. */
ArgandResult argand_picture_from_pixels(const ArgandImageView *pixels, const ArgandAllocator *allocator, ArgandPicture **out);

ArgandPicture *argand_picture_retain(ArgandPicture *picture);
void argand_picture_release(ArgandPicture *picture);

typedef struct ArgandPictureInfo {
    uint64_t id;               /* Never used again in this process. */
    ArgandPictureFormat format;
    uint32_t width, height;    /* In pixels, after the file's own orientation. */
    uint32_t frames;           /* One for a still picture. */
    uint32_t loops;            /* Zero: for ever. */
    ArgandTimeUs duration_us;      /* Of all the frames once; zero for a still picture. */
    bool transparent;          /* Some pixel may be translucent or clear. */
    uint32_t holders;
} ArgandPictureInfo;
ArgandPictureInfo argand_picture_info(const ArgandPicture *picture);

/* The frame shown `elapsed` after the start, and how long it still shows;
 * *remaining is zero when no other frame follows. Outputs are optional. */
ArgandResult argand_picture_frame_at(const ArgandPicture *picture, ArgandTimeUs elapsed, uint32_t *frame, ArgandTimeUs *remaining);

/* The pixels of one frame, straight RGBA. They belong to the picture and
 * are valid until another frame of it is asked for, or it is released; those
 * of frame 0 as long as the picture is. A frame damaged in
 * the file shows what could be read of it. */
ArgandResult argand_picture_pixels(ArgandPicture *picture, uint32_t frame, ArgandImageView *out);

/* ---- drawing -------------------------------------------------------- */

typedef enum ArgandPictureFit {
    ARGAND_PICTURE_CONTAIN,        /* Whole, as large as fits. */
    ARGAND_PICTURE_COVER,          /* Fills the box; what is over is cut off. */
    ARGAND_PICTURE_STRETCH,        /* Fills the box, not keeping its shape. */
    ARGAND_PICTURE_NONE            /* At its own size: eight pixels to a column, and as many to a row as keep its shape. */
} ArgandPictureFit;

/* Part of a picture, in shares of its width and height from its top left.
 * A width or height of zero reaches the far edge. */
typedef struct ArgandPictureCrop { double x, y, width, height; } ArgandPictureCrop;

/* How a picture sits in a box of cells. Zero is stock: whole, in the
 * middle, opaque, smoothly scaled. */
typedef struct ArgandPictureLook {
    ArgandPictureFit fit;
    double align_x, align_y;   /* -1 left or top, 0 middle, 1 right or bottom. */
    ArgandPictureCrop crop;
    double transparency;       /* 0 opaque to 1 clear. */
    bool nearest;              /* Whole pixels when enlarged, for pixel art. */
} ArgandPictureLook;
ArgandResult argand_picture_look_validate(const ArgandPictureLook *look);

/* The cells a picture of this size takes at its own size, at least one each
 * way. With columns given, the rows that keep its shape at that width. cell
 * is the shape of a cell in pixels; zero is eight by sixteen. */
ArgandCellSize argand_picture_cells(uint32_t width, uint32_t height, ArgandCellSize cell, uint32_t columns);

/* Draw `area` of a box of cells into pixels: cell is the size of one cell in
 * output pixels, and area is in output pixels from the box's top left. Each
 * output pixel is the mean, in linear light, of what it covers. Pixels the
 * picture does not reach are clear. stride and count are in pixels. */
typedef struct ArgandPictureDraw {
    uint32_t frame;
    ArgandPictureLook look;
    ArgandCellSize box, cell;
    ArgandCellRect area;
} ArgandPictureDraw;
ArgandResult argand_picture_draw(ArgandPicture *picture, const ArgandPictureDraw *draw, ArgandRgba *out, size_t stride, size_t count);

#ifdef __cplusplus
}
#endif
#endif
