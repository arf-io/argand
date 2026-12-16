#ifndef ARGAND_SURFACE_H
#define ARGAND_SURFACE_H

#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandSurfaceMaskKind {
    ARGAND_MASK_RECTANGLE,
    ARGAND_MASK_ELLIPSE,
    ARGAND_MASK_DIAMOND,
    ARGAND_MASK_ROUNDED_RECTANGLE,
    ARGAND_MASK_ALPHA
} ArgandSurfaceMaskKind;

typedef struct ArgandSurfaceMask {
    ArgandSurfaceMaskKind kind;
    ArgandCellRect bounds;
    double radius;              /* Rounded rectangle, in cells. */
    const uint8_t *alpha;       /* Alpha mask, row-major. */
    size_t stride, count;       /* Alpha row stride and buffer size in bytes. */
} ArgandSurfaceMask;

/* A tap is offered every glyph and fill written through a view, or through
 * any view derived from it, before clipping and blending. Positions are
 * relative to origin, a frame position. A callback may change what is
 * drawn or clear *keep to drop it. Either callback may be NULL. Cells that
 * are composited from another frame are not offered again. */
typedef struct ArgandSurfaceGlyph {
    ArgandCellPoint position;
    ArgandByteView glyph;          /* Replacement bytes must outlive the callback. */
    uint8_t columns;
    ArgandCellStyle style;
    ArgandOwnerToken owner;
} ArgandSurfaceGlyph;
typedef struct ArgandSurfaceFill { ArgandCellRect bounds; ArgandRgba color; ArgandOwnerToken owner; } ArgandSurfaceFill;
/* One cell a write is about to change, offered to a tap's compositor after
 * the glyph and fill callbacks. beneath is the cell as composed so far: the
 * glyph covering it (empty for none) with its foreground, and the cell's
 * own background. glyph and style arrive as written: a fill brings the
 * glyph beneath and its foreground with the fill color as background. The
 * compositor sets them to what the cell holds afterwards, and they are
 * stored exactly, without blending. An empty glyph clears the cell's glyph;
 * replacement bytes must outlive the callback. A wide glyph is offered once
 * at its lead and stores its background in both cells. Under a fill, a cell
 * covered by a wide glyph keeps that glyph and its foreground. Only cells
 * inside the clip with positive mask coverage are offered, and a fill of
 * zero alpha offers none. */
typedef struct ArgandSurfaceBlend {
    ArgandCellPoint position;
    bool fill;
    ArgandByteView beneath_glyph;
    ArgandCellStyle beneath;
    ArgandByteView glyph;
    ArgandCellStyle style;
    ArgandOwnerToken owner;
} ArgandSurfaceBlend;
typedef struct ArgandSurfaceTap {
    ArgandResult (*glyph)(void *user, ArgandSurfaceGlyph *glyph, bool *keep);
    ArgandResult (*fill)(void *user, ArgandSurfaceFill *fill, bool *keep);
    void *user;
    ArgandCellPoint origin;
    ArgandResult (*blend)(void *user, ArgandSurfaceBlend *cell);
} ArgandSurfaceTap;

/* Initialize through the functions below. Keep fields and parent views stable
 * while descendants use them. Views borrow the frame and any alpha bytes.
 * A frame may resize between calls. Existing views retain their original
 * bounds and are further clipped to the frame's current extent. */
typedef struct ArgandSurfaceView {
    ArgandFrame *frame;
    const struct ArgandSurfaceView *parent;
    ArgandCellRect bounds, clip;  /* Frame coordinates. */
    bool masked;
    ArgandSurfaceMask mask;       /* Captured bounds in frame coordinates. */
    const ArgandSurfaceTap *tap;  /* Optional and borrowed; inherited by child views. */
} ArgandSurfaceView;

ArgandResult argand_surface_root(ArgandFrame *frame, ArgandSurfaceView *out);

/* Placement is parent-local. Mask bounds are child-local. The descriptor is
 * copied, and alpha bytes are borrowed. A NULL mask has full coverage. */
ArgandResult argand_surface_child(const ArgandSurfaceView *parent, ArgandCellRect placement,
                                  const ArgandSurfaceMask *mask, ArgandSurfaceView *out);
ArgandResult argand_surface_clip(const ArgandSurfaceView *view, ArgandCellRect *out_frame_bounds);
/* A positive mask product stays positive, including after underflow. */
ArgandResult argand_surface_coverage(const ArgandSurfaceView *view, ArgandCellPoint local, double *out);

/* Surface writes use linear-light source-over and byte-quantized coverage
 * for contribution, unless a tap supplies a compositor. Background is independent in each physical cell.
 * The foreground takes the minimum mask coverage of a whole footprint.
 * Replacing or erasing a glyph requires every cell of each affected glyph
 * to be inside the effective clip and have positive mask coverage.
 * A fill lies over the characters of other owners too: their ink takes the color as the ground does, and an opaque fill
 * hides them. An owner's fill is the ground of its own characters. A character that is replaced by another leaves the
 * share of the cell it covered, as ARGAND_FLATTEN_SHAPES has it, in the ground. The layers below do the same. */
ArgandResult argand_surface_fill(const ArgandSurfaceView *view, ArgandCellRect local,
                                 ArgandRgba background, ArgandOwnerToken owner);
ArgandResult argand_surface_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph,
                                  uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner);
ArgandResult argand_surface_erase_glyph(const ArgandSurfaceView *view, ArgandCellPoint local);

typedef enum ArgandSurfaceOwnerPolicy {
    ARGAND_SURFACE_OWNERS_CLEAR,
    ARGAND_SURFACE_OWNERS_SHARED,
    ARGAND_SURFACE_OWNERS_MAP
} ArgandSurfaceOwnerPolicy;

typedef ArgandResult (*ArgandSurfaceMapOwner)(void *context, ArgandOwnerToken source, ArgandOwnerToken *out);

typedef struct ArgandSurfaceLayer {
    const ArgandFrame *source;
    ArgandCellRect region;       /* Source frame coordinates. */
    ArgandCellPoint position;    /* Upper-left in the destination view. */
    double opacity;
    const ArgandSurfaceMask *mask;  /* Relative to the placed region. */
    ArgandSurfaceOwnerPolicy owners;
    ArgandSurfaceMapOwner map_owner;
    void *owner_context;
} ArgandSurfaceLayer;

/* Paint in array order. The entire batch publishes on success. Sources can
 * alias the destination and always read its pre-call state. The mapper is
 * called for contributing nonzero owners and must set its output on success.
 * It may fail the batch. It must not change inputs or reenter these frames. */
ArgandResult argand_surface_compose(const ArgandSurfaceView *view, const ArgandSurfaceLayer *layers, size_t count);

#ifdef __cplusplus
}
#endif
#endif
