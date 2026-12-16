/* The catalogue `window` screen, 160 x 52. */
#ifndef WINDOW_CATALOG_ATLAS_H
#define WINDOW_CATALOG_ATLAS_H

#include <argand/frame.h>

/* Draw the scene at the given time into a 160 x 52 frame; zero on success. */
int atlas_render(ArgandFrame *screen, ArgandTimeUs now);

#endif
