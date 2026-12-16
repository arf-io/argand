/* The Spatial Atelier application: the SDK's window background over the
 * whole screen with the application's own hashed twinkling stars, then, after the
 * windows, its chrome: header and caption bands, one dock tab per window,
 * the prompt line and the footer, and the stage's glyph set over the whole
 * frame. Art data of the example. */
#ifndef WINDOW_CATALOG_APPLICATION_H
#define WINDOW_CATALOG_APPLICATION_H

#include "palette.h"
#include "ui.h"

#include <stdbool.h>

/* One dock tab: the window's title and mode (0 open, 1 minimized, 2 closed). */
typedef struct ApplicationTab { const char *title; int mode; bool selected; } ApplicationTab;

typedef struct Application {
    ArgandWindowBackground *background; /* the SDK's field, made without stars; its palette is the palette window's */
    double star_density, fps, hue_offset;
    const uint32_t *star_glyphs;
    size_t star_glyph_count;
    ArgandTimeUs now;                /* application time */
    const char *draft;               /* the prompt's text */
    const ApplicationTab *tabs;      /* in source-index order */
    size_t tab_count;
} Application;

/* The field and the stars, replacing every cell of the screen. */
ArgandResult application_backdrop(const UiTarget *target, Application *app, ArgandCellSize screen);
/* The chrome, then '?' for every glyph the stage cannot draw. */
ArgandResult application_chrome(const UiTarget *target, Application *app, ArgandCellSize screen);

#endif
