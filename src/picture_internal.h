#ifndef ARGAND_INTERNAL_PICTURE_H
#define ARGAND_INTERNAL_PICTURE_H

#include <argand/picture.h>

#include "allocator.h"

/* Decoded straight RGBA, width times height, owned by whoever holds it. */
typedef struct PictureRaster {
    ArgandRgba *pixels;
    uint32_t width, height;
    bool transparent;
} PictureRaster;

/* What every reader is given. Limits are resolved: no member is zero. */
typedef struct PictureRead {
    const ArgandAllocator *allocator;
    const ArgandPictureLimits *limits;
    ArgandPictureReport *report;
} PictureRead;

typedef struct GifFrame {
    size_t image;                  /* Offset of the image descriptor. */
    uint32_t delay_ms;
    int transparent;               /* Palette index, or -1. */
    uint8_t disposal;
} GifFrame;

typedef struct GifFile {
    uint32_t width, height, frame_count, loops;
    size_t frame_capacity;
    GifFrame *frames;
    bool truncated;
} GifFile;

/* A GIF frame is drawn over the one before it; this is the drawing so far. */
typedef struct GifCanvas {
    ArgandRgba *pixels, *saved;        /* saved: for "restore to previous". */
    uint32_t next;                 /* The frame to draw next; zero starts over. */
    uint32_t undo_x, undo_y, undo_width, undo_height;
    uint8_t undo;                  /* How the last frame is taken away. */
} GifCanvas;

/* A cell whose size nobody has told counts as eight pixels by sixteen. */
enum { ARGAND_PICTURE_CELL_WIDTH = 8, ARGAND_PICTURE_CELL_HEIGHT = 16 };
static inline ArgandCellSize argand_picture_cell(ArgandCellSize cell)
{
    return cell.columns && cell.rows ? cell : (ArgandCellSize){ARGAND_PICTURE_CELL_WIDTH, ARGAND_PICTURE_CELL_HEIGHT};
}

/* A cell of a picture as a character: no bytes where the picture is clear. */
typedef struct PictureCell {
    ArgandRgba ink, paper;
    char glyph[4];
    uint8_t bytes;                 /* Zero: so little of the picture is here that it makes no character. */
    bool covers;                   /* No pixel of it is clear, whatever its few points say. */
    bool touches;                  /* Without a character: a few pixels are here all the same. */
} PictureCell;

/* The characters of one box, for one way of showing it: those of `window`, which is the whole box unless it is far
 * larger than a screen. */
typedef struct PictureFit {
    PictureCell *cells;
    uint64_t used;
    ArgandPictureLook look;
    ArgandCellSize box, shape;
    ArgandCellRect window;
    ArgandGlyphStyle style;
    uint32_t frame;
} PictureFit;

enum { PICTURE_FITS = 4 };

typedef struct PictureSource { size_t offset, count; } PictureSource;

struct ArgandPicture {
    ArgandAllocator allocator;
    uint64_t id;
    uint32_t holders;
    ArgandPictureFormat format;
    uint32_t width, height, frames, loops;
    bool transparent;
    ArgandPictureLimits limits;
    ArgandTimeUs duration;
    ArgandTimeUs *ends;                /* Moving: when each frame ends, from the start. */
    /* Moving pictures keep the file and decode a frame when it is asked for. */
    char *bytes;
    size_t byte_count;
    PictureSource *sources;        /* FRAMES: where each file lies in bytes. */
    GifFile gif;
    GifCanvas canvas;
    ArgandRgba **slots;                /* Decoded frames, or NULL. */
    size_t cached;                 /* Bytes in slots. */
    PictureFit fits[PICTURE_FITS]; /* Drawing the same picture again costs nothing. */
    uint64_t fit_clock;
    uint32_t oldest;               /* Where the search for a frame to let go of starts. */
};

ArgandResult argand_picture_refuse(ArgandPictureReport *report, ArgandResult result, const char *reason);
/* Compare a size with the limits, recording it in the report. */
ArgandResult argand_picture_admit(const PictureRead *read, uint32_t width, uint32_t height);
bool argand_picture_look_equal(const ArgandPictureLook *a, const ArgandPictureLook *b);
/* argand_picture_draw on another grid: a cell of draw->cell pixels gives across times down samples, which need not be
 * whole numbers, and draw->area counts samples. The second takes the pixels of the frame, whoever holds them. */
ArgandResult argand_picture_sample(ArgandPicture *picture, const ArgandPictureDraw *draw, double across, double down, ArgandRgba *out, size_t stride);
void argand_picture_sample_pixels(const ArgandImageView *pixels, const ArgandPictureDraw *draw, double across, double down, ArgandRgba *out, size_t stride);
/* Whether each pixel of a cell of the box is the picture's own, and none lets through what is beneath. */
bool argand_picture_covers(const ArgandImageView *pixels, const ArgandPictureDraw *draw, bool opaque, int32_t column, int32_t row);
/* Whether anything of the picture is to be seen in a cell of the box. */
bool argand_picture_touches(const ArgandImageView *pixels, const ArgandPictureDraw *draw, int32_t column, int32_t row);
/* The picture's characters in a box of cells of `shape` pixels, at least those in `seen`. They belong to the picture until
 * the next call. OUT_OF_RANGE for more cells at once than any screen has. */
ArgandResult argand_picture_fit(ArgandPicture *picture, uint32_t frame, const ArgandPictureLook *look, ArgandCellSize box, ArgandCellSize shape,
                                ArgandGlyphStyle style, ArgandCellRect seen, const PictureFit **out);
void argand_picture_fit_free(const ArgandAllocator *allocator, PictureFit *fit);
ArgandResult argand_picture_raster(const PictureRead *read, uint32_t width, uint32_t height, PictureRaster *out);
void argand_picture_raster_free(const ArgandAllocator *allocator, PictureRaster *raster);

/* Raw deflate (RFC 1951) into at most capacity bytes; *count is what was
 * written. False when the stream is damaged or ends early: what came before
 * stays written. Output past capacity ends the decoding and is not an error. */
bool argand_picture_inflate(ArgandByteView in, unsigned char *out, size_t capacity, size_t *count);

/* The checksum of a PNG chunk. */
uint32_t argand_picture_crc32(const unsigned char *data, size_t count);

/* size_only stops once the size is known and admitted. */
ArgandResult argand_picture_png(const PictureRead *read, ArgandByteView file, bool size_only, PictureRaster *out);
ArgandResult argand_picture_jpeg(const PictureRead *read, ArgandByteView file, bool size_only, PictureRaster *out);
ArgandResult argand_picture_gif_open(const PictureRead *read, ArgandByteView file, GifFile *out);
void argand_picture_gif_close(const ArgandAllocator *allocator, GifFile *gif);
/* Draw the next frame of the canvas; its pixels are then that frame. */
ArgandResult argand_picture_gif_next(const ArgandAllocator *allocator, ArgandByteView file, const GifFile *gif, GifCanvas *canvas);
void argand_picture_gif_canvas_free(const ArgandAllocator *allocator, const GifFile *gif, GifCanvas *canvas);

#endif
