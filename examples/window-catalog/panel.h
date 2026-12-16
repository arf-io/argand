/* A window without generated content, as the interface draws it: glass in
 * the scene's camera, and over it a panel of stock components with the
 * title, the text and three tools. The panel faces the reader however the
 * window turns, so its words are never stretched. */
#ifndef WINDOW_CATALOG_PANEL_H
#define WINDOW_CATALOG_PANEL_H

#include <argand/skin.h>
#include <argand/weather.h>

#include "content.h"

/* The readable panel: tool_columns is the width of each tool; padding is
 * between the frame and the text; the width follows the longest line from
 * min_columns to max_columns. ink colors the frame, and a dark shade of it
 * fills the panel at opacity. */
typedef struct ReadablePanel {
    const char *title, *text;
    uint32_t ink;
    bool framed;
    ArgandBorderStyle border;
    int padding, tool_columns, min_columns, max_columns;
    double opacity;
    double whole, gone;             /* The share of its size the window shows at which the panel is whole, and gone. */
} ReadablePanel;

/* Draw it centred on a cell, kept above row bottom - 3. columns and rows
 * are what the window covers on the screen: the panel of a window too small
 * for it fades. */
ArgandResult panel_draw(const UiTarget *target, const ReadablePanel *panel, ArgandCellSize screen, int bottom, ArgandPoint center,
                        double columns, double rows, double visibility);

typedef struct PanelWindow {
    ContentGeometry window;              /* Shape: any ArgandWindowShape. */
    const double (*polygon)[2];          /* The POLYGON shape's points. */
    size_t polygon_count;
    Vec3 position;
    double yaw, pitch, roll, visibility, maximized, glass;   /* glass: the opacity of the faces */
    int mesh_columns, mesh_rows;
    ReadablePanel panel;
} PanelWindow;

/* The glass and the panel of one window, above row bottom. */
ArgandResult panel_draw_window(const UiTarget *target, const ContentView *view, int bottom, const PanelWindow *window);

/* ---- A window mesh in the scene's camera ---- */

/* The camera of the sky and the weathers: the field of view spans the
 * height, or span world units the width when orthographic. */
ArgandWeatherView scene_camera_view(const ContentCamera *camera, ArgandCellSize screen);

/* A transition's formula posed and projected by that camera. source reads
 * a SOURCE formula's axes. */
typedef struct ScenePlace {
    const ArgandWindowTransition *transition;
    ArgandWeatherView view;
    Vec3 position, right, up, forward;
    double visibility, alpha;
    bool source;
} ScenePlace;
void scene_place(ScenePlace *place, double yaw, double pitch, double roll, ArgandPanelMesh *mesh);

#endif
