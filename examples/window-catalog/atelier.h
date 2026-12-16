/* Atelier windows: two windows on a 120 x 40 screen, the first scripted. */
#ifndef WINDOW_CATALOG_ATELIER_H
#define WINDOW_CATALOG_ATELIER_H

#include <argand/frame.h>

#include "content.h"

#include <stdbool.h>

typedef enum AtelierAction {
    ATELIER_RESTORE, ATELIER_MINIMIZE, ATELIER_CLOSE, ATELIER_MAXIMIZE, ATELIER_ROLL_UP, ATELIER_ROLL_DOWN, ATELIER_FADE
} AtelierAction;
typedef struct AtelierStep { ArgandTimeUs at; AtelierAction action; } AtelierStep;

/* Tool strip: profile 0 mac, 1 windows, 2 gnome, 3 custom (order of the
 * actions minimize, maximize, fade, close; glyphs by action; side). */
typedef struct AtelierChrome {
    int profile;
    bool left;
    int order[4];
    uint32_t glyphs[4];
    uint32_t tool_width, tool_height;
} AtelierChrome;

int atelier_shape(const char *name);

/* The screen, the camera (exact: the camera profile's libm-exact
 * trigonometry and tangent instead of the source series), and the
 * application clock the tweens and the scope read. */
typedef struct AtelierView { ArgandCellSize screen; ContentCamera camera; bool exact; ArgandTimeUs now; } AtelierView;

/* One Atelier window: id (its hue and, for 1, the
 * live scope), title and focus, pose and size, alpha, the transition (drawn
 * by the SDK as a TEXEL splat panel) and its parameters, the tween values in [0,1], tool strip and colors,
 * palette, shape and polygon (UV points), and the genie's dock anchor
 * (Atelier windows, and this one's rank by source index). */
typedef struct AtelierWindow {
    int id, shape;
    const char *effect;             /* A stock window transition. */
    const char *title;
    bool selected;
    Vec3 position;
    double width, height, yaw, pitch, roll, alpha, overshoot, bend, scatter;
    uint32_t seed;
    double visibility, maximize, fade, body;
    const AtelierChrome *chrome;
    uint32_t tool_colors[4];
    const Palette *palette;
    uint32_t background, ink;
    const double (*polygon)[2];
    size_t polygon_count;
    int windows, index;
} AtelierWindow;

ArgandResult atelier_draw_window(const UiTarget *target, const AtelierView *view, const AtelierWindow *window);
int atelier_render(ArgandFrame *screen, const char *effect, const AtelierChrome *chrome, int shape,
                   const AtelierStep *steps, size_t count, ArgandTimeUs now);

#endif
