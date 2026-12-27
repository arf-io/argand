#ifndef ARGAND_PICTURE_VIEW_H
#define ARGAND_PICTURE_VIEW_H

#include <argand/component.h>
#include <argand/picture.h>
#include <argand/surface.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A picture on the screen. It is drawn with characters, which every host
 * shows. The cells also say which part of which picture they are, so that a
 * host that can draw pixels puts the picture itself in their place. */

typedef struct ArgandPicturePaint {
    uint32_t frame;
    ArgandPictureLook look;
    ArgandGlyphStyle sampling;         /* AS_DRAWN is QUADRANT. The tree's own style, where it has one, comes first.
                                        * HALF_COLUMNS, SAMPLES and DITHER are refused. */
    bool characters;                   /* Always characters, also where the host could draw pixels. */
} ArgandPicturePaint;

/* Draw a picture over bounds, in local coordinates. Where it is clear, what
 * is beneath stays; everywhere else it takes the place of the character
 * there, and a translucent part mixes with its color. A cell counts as the
 * tree's cells do (argand_tree_set_cell_pixels), so a round picture is round. */
ArgandResult argand_surface_picture(const ArgandSurfaceView *view, ArgandCellRect bounds, ArgandPicture *picture,
                                    const ArgandPicturePaint *options, ArgandOwnerToken owner);
ArgandResult argand_paint_picture(ArgandPaintContext *paint, ArgandCellRect bounds, ArgandPicture *picture, const ArgandPicturePaint *options);

/* The picture a cell of a frame is a part of. False, leaving *out alone, for
 * a cell that is none: also for one that was drawn with a picture and has
 * been written to, recolored or blended since, for a box of more than 65,535
 * cells across or down, and in a panel that is turned or scaled.
 *
 * argand_picture_draw with `box` and `cell` draws what the characters stand
 * for, and tile times cell is where this cell lies in it. The picture
 * belongs to the frame: retain it to keep it longer. */
typedef struct ArgandPicturePlace {
    ArgandPicture *picture;
    uint32_t frame;
    ArgandPictureLook look;
    ArgandCellSize box;                /* The box the picture was drawn in, in cells. */
    ArgandCellSize cell;               /* The pixels of a cell it was laid out by. */
    ArgandCellPoint tile;              /* This cell's place in the box. */
    ArgandRgba ground;                 /* What is seen through it; zero where it is opaque. */
} ArgandPicturePlace;
bool argand_frame_picture(const ArgandFrame *frame, ArgandCellPoint at, ArgandPicturePlace *out);

/* The component. It holds the picture until it is set to another one or
 * removed. It measures to preferred; with one side zero, to the size that
 * keeps the picture's shape; with both zero, to the picture's own size,
 * made smaller to fit where there is less room.
 *
 * A moving picture plays from start_us, in the tree's time, at speed (zero:
 * 1), and wakes the tree only when its frame changes. Without full motion
 * it shows its first frame. */
typedef enum ArgandPicturePlay {
    ARGAND_PICTURE_PLAY_AS_FILE,       /* As often as the file says. */
    ARGAND_PICTURE_PLAY_FOREVER,
    ARGAND_PICTURE_PLAY_ONCE,
    ARGAND_PICTURE_PLAY_STILL          /* Does not move; shows paint.frame. */
} ArgandPicturePlay;

typedef struct ArgandPictureViewOptions {
    ArgandPicture *picture;            /* NULL: nothing but the background is drawn. */
    ArgandPicturePaint paint;          /* paint.frame is for PLAY_STILL. */
    ArgandRgba background;             /* Filled first; zero alpha leaves what is beneath. */
    ArgandPicturePlay play;
    double speed;                      /* Up to a million. */
    ArgandTimeUs start_us;
    ArgandCellSize preferred;
} ArgandPictureViewOptions;

ArgandResult argand_picture_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                       const ArgandPictureViewOptions *options, ArgandNodeId *out);
ArgandResult argand_picture_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandPictureViewOptions *options);

/* The frame a picture shows this long after it started, played this way,
 * and how long until the next one; zero when none follows. */
ArgandResult argand_picture_play(const ArgandPicture *picture, ArgandPicturePlay play, double speed, ArgandTimeUs elapsed,
                                 uint32_t *frame, ArgandTimeUs *remaining);

#ifdef __cplusplus
}
#endif
#endif
