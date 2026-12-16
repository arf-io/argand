#ifndef LEVEL_H
#define LEVEL_H

#include <argand/component.h>
#include <argand/event_rules.h>

/* A vertical level gauge drawn at half-cell resolution, with an optional
 * caption on its last row. A zero-initialized record is the stock gauge:
 * empty, in the stock colours, easing over 300 ms. */
typedef struct LevelOptions {
    double value;            /* 0 to 1 */
    ArgandRgba ink, empty;   /* the colour at the top of the fill, and behind it; zero alpha is stock */
    ArgandByteView caption;  /* copied; may be empty */
    ArgandTimeUs ease_us;    /* how long a change takes under full motion; zero is 300 ms */
} LevelOptions;

/* A user action (a key or a press) emits one typed intent of this kind with
 * the new value as LEVEL_FIELD_VALUE (REAL). A programmatic write of the
 * value property emits nothing. */
enum { LEVEL_INTENT = 0x4c564c31, LEVEL_FIELD_VALUE = 1 };

/* The gauge's state is reachable through the tree as typed properties:
 * ARGAND_PROPERTY_VALUE (REAL, 0 to 1), ARGAND_PROPERTY_FOREGROUND (the ink),
 * ARGAND_PROPERTY_BACKGROUND (the empty colour) and ARGAND_PROPERTY_TEXT (the
 * caption). Invalid options are refused and leave nothing mounted. */
ArgandResult level_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                         const LevelOptions *options, ArgandNodeId *out);

#endif
