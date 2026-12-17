#ifndef ARGAND_WINDOW_CHROME_H
#define ARGAND_WINDOW_CHROME_H

#include <argand/component.h>
#include <argand/skin.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A click on a control. The payload is the control's index, eight bytes,
 * least significant first. */
enum { ARGAND_INTENT_WINDOW_CHROME = 0x4e570001 };

typedef enum ArgandWindowAction {
    ARGAND_WINDOW_ACTION_CLOSE, ARGAND_WINDOW_ACTION_MINIMIZE, ARGAND_WINDOW_ACTION_MAXIMIZE,
    ARGAND_WINDOW_ACTION_BACKGROUND, ARGAND_WINDOW_ACTION_CUSTOM
} ArgandWindowAction;
typedef enum ArgandWindowChromeSide { ARGAND_WINDOW_CHROME_RIGHT, ARGAND_WINDOW_CHROME_LEFT } ArgandWindowChromeSide;

/* Where a control's text starts on its middle row.
 *   FRAMED    centered when narrower than the control less two columns,
 *             otherwise two columns in (the stock placement for framed
 *             controls).
 *   CENTERED  centered whenever it fits, otherwise at column zero.
 *   MIDDLE    at the middle column, width / 2 rounded down.
 * Text wraps by cluster from its start column and is clipped to the control. */
typedef enum ArgandWindowChromePlacement {
    ARGAND_WINDOW_CHROME_TEXT_FRAMED, ARGAND_WINDOW_CHROME_TEXT_CENTERED, ARGAND_WINDOW_CHROME_TEXT_MIDDLE
} ArgandWindowChromePlacement;

/* One title-bar control. Its text is the glyph, a space and the label;
 * either may be empty. */
typedef struct ArgandWindowControl {
    ArgandWindowAction action;
    ArgandGlyph glyph;
    ArgandByteView label;
    ArgandCellStyle ink;      /* Text and frame ink; the background fills the face, alpha honored. */
    bool framed;
    ArgandBorderGlyphs border;  /* Empty strokes are light square ones. */
} ArgandWindowControl;

/* Controls run from the chosen side in array order: the first control is
 * nearest the left edge on the left side, and the last is nearest the
 * right edge on the right side. The controls are borrowed during each call;
 * a count with no controls is refused. */
typedef struct ArgandWindowChrome {
    const ArgandWindowControl *controls;
    size_t count;
    ArgandWindowChromeSide side;
    ArgandCellSize control;   /* Every control's size; both nonzero. */
    uint32_t inset, gap, top; /* Columns from the side edge, columns between controls, row. */
    ArgandWindowChromePlacement placement;
} ArgandWindowChrome;

/* Control rectangles within a chrome area of the given width, one for each
 * control, written to out. A row that does not fit starts at the near edge's
 * inset on the left side and at column zero on the right. A capacity below
 * the count is OUT_OF_RANGE and writes nothing. */
ArgandResult argand_window_chrome_layout(const ArgandWindowChrome *chrome, uint32_t width, ArgandCellRect *out,
                                         size_t capacity);
/* *index is the control under the point, or count when none is. */
ArgandResult argand_window_chrome_hit(const ArgandWindowChrome *chrome, uint32_t width, ArgandCellPoint point, size_t *index);
/* A leaf that paints the chrome across its assigned width and emits
 * ARGAND_INTENT_WINDOW_CHROME when a press and release land on one control.
 * The controls and their labels are copied. */
ArgandResult argand_window_chrome_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                        const ArgandWindowChrome *chrome, ArgandNodeId *out);
ArgandResult argand_window_chrome_set(ArgandTree *tree, ArgandNodeId node, const ArgandWindowChrome *chrome);

#ifdef __cplusplus
}
#endif
#endif
