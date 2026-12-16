#ifndef ARGAND_CONTENT_H
#define ARGAND_CONTENT_H

#include <argand/canvas.h>
#include <argand/paint_sample.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandContentCell {
    ArgandCellPoint position;
    ArgandByteView glyph;
    uint8_t columns;
    ArgandCellStyle style;
    ArgandOwnerToken owner;
} ArgandContentCell;

/* Copy caller-supplied cells into a new owned frame in array order. A
 * background-only cell has zero columns and empty glyph and foreground.
 * Errors leave the caller's output pointer unchanged. */
ArgandResult argand_frame_from_cells(const ArgandAllocator *allocator, ArgandCellSize size,
                              const ArgandContentCell *cells, size_t count, ArgandFrame **out);

typedef struct ArgandImageView {
    const ArgandRgba *pixels;
    ArgandCellSize size;
    size_t stride, count; /* Measured in pixels, with row-major storage. */
} ArgandImageView;

typedef enum ArgandImageFilter { ARGAND_IMAGE_NEAREST, ARGAND_IMAGE_BILINEAR } ArgandImageFilter;

typedef struct ArgandImageSampling {
    ArgandImageFilter filter;
    ArgandPaintAddress horizontal, vertical;
} ArgandImageSampling;

/* Normalized coordinates. Bilinear interpolates between texel centers
 * in premultiplied linear light, and returns straight encoded sRGB. */
ArgandResult argand_image_sample(const ArgandImageView *image, ArgandImageSampling sampling,
                          double u, double v, ArgandRgba *out);

/* Resample the image to a physical sample extent and reduce each 2x4 tile
 * to an independently owned frame. Edge padding is transparent. */
ArgandResult argand_image_rasterize(const ArgandImageView *image, ArgandImageSampling sampling,
                             ArgandCellSize extent, ArgandSamplingMode mode, ArgandOwnerToken owner,
                             const ArgandAllocator *allocator, ArgandFrame **out);

#ifdef __cplusplus
}
#endif
#endif
