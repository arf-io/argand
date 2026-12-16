/* Windows with generated content: one window on a 120 x 40 screen. */
#ifndef WINDOW_CATALOG_CONTENT_H
#define WINDOW_CATALOG_CONTENT_H

#include <argand/frame.h>
#include <argand/window_transition.h>

#include "look_math.h"
#include "palette.h"
#include "ui.h"

typedef enum ContentAction {
    CONTENT_RESTORE, CONTENT_MINIMIZE, CONTENT_CLOSE, CONTENT_MAXIMIZE, CONTENT_ROLL_UP, CONTENT_ROLL_DOWN, CONTENT_READ
} ContentAction;
typedef struct ContentStep { ArgandTimeUs at; ContentAction action; } ContentStep;

int content_shape(const char *name);
/* The window enters already shown with its transition set to effect, then
 * takes the steps in order; 2 for unknown arguments, 1 on failure. */
/* waveform: 128 scope samples in [-1, 1] (zero is flat). */
int content_render(ArgandFrame *screen, const char *effect, const ContentStep *steps, size_t count, int shape,
                   const double waveform[128], ArgandTimeUs now);

/* The source camera of generated windows: horizontal field of view in
 * degrees, cell aspect two, near and far planes. */
typedef struct ContentCamera {
    Vec3 position;
    double yaw, pitch, roll, fov, near_plane, far_plane;
    bool scene;                 /* The scene's camera instead, as the sky has it: fov spans the height. */
    bool orthographic;          /* Parallel rays; span world units across the width. */
    double span;
    int32_t rows;               /* Rows the scene's camera projects into; 0 is the screen's. */
} ContentCamera;

/* A generated window's transition: a stock window transition by name, its
 * size in world units, its parameters and shape (rectangle to wave). */
typedef struct ContentGeometry {
    const char *effect;
    double width, height, overshoot, bend, scatter, anchor_x, anchor_y;
    int folds, shape;
    uint32_t seed;
} ContentGeometry;

/* One generated window: its pose and transition
 * geometry (window.width and height are world units), visibility and
 * maximize tween in [0,1], opacity (the window alpha after its source
 * presentation's depth fade), its document, footer label, palette and
 * accent, and 128 scope samples. */
typedef struct ContentWindow {
    ContentGeometry window;
    Vec3 position;
    double yaw, pitch, roll, visibility, maximized, opacity;
    const char *title, *text, *label;
    const Palette *palette;
    uint32_t background, ink, accent;
    const double *waveform;
} ContentWindow;

/* The screen it lands on, the camera, the texture clock, and a depth
 * buffer of screen columns x rows shared by every window of a frame
 * (cleared to DBL_MAX before the first). */
typedef struct ContentView {
    ArgandCellSize screen;
    ContentCamera camera;
    double clock_ms;
    double *depth;
} ContentView;

/* Draw one window over what target holds, clipped to rows 9 to rows - 11. */
ArgandResult content_draw_window(const UiTarget *target, const ContentView *view, const ContentWindow *window);
/* The depth windows are sorted by, far to near. */
double content_depth(const ContentCamera *camera, Vec3 position);

#endif
