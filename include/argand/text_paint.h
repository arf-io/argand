#ifndef ARGAND_TEXT_PAINT_H
#define ARGAND_TEXT_PAINT_H

#include <argand/paint_sample.h>
#include <argand/surface.h>
#include <argand/text_layout.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandTextPaintStyle {
    ArgandCellStyle color;
    ArgandOwnerToken owner;
    const ArgandPaint *foreground; /* Optional override sampled at the glyph lead. */
    const ArgandPaint *background;
    ArgandByteView link;           /* Where the text leads (argand_frame_link); empty leads where the view's writing does. */
    uint32_t letters;              /* ARGAND_LETTERS_ bits (frame.h), beside those of the view's writing; zero adds none. */
} ArgandTextPaintStyle;

typedef struct ArgandTextPaintSpan {
    ArgandByteSpan source;
    ArgandTextPaintStyle style;
} ArgandTextPaintSpan;

typedef struct ArgandTextPaintOptions {
    ArgandTextPaintStyle base;
    const ArgandTextPaintSpan *spans;
    size_t count;
    ArgandTimeUs elapsed_us;
    ArgandMotionPolicy motion;
    ArgandGamutPolicy gamut;
} ArgandTextPaintOptions;

/* Paint one immutable layout in a single publication. Placement is local to
 * the view. A span applies to the first source byte of a cluster and the
 * last matching span wins. Ellipsis uses the base style. Tabs paint spaces
 * with their logical cluster's style. Any error preserves the destination. */
ArgandResult argand_text_paint(const ArgandSurfaceView *view, ArgandCellPoint position,
                               const ArgandTextLayout *layout, const ArgandTextPaintOptions *options);

#ifdef __cplusplus
}
#endif
#endif
