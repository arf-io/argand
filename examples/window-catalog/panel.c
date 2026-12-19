/* Windows without generated content: the glass goes through a stock window
 * transition posed in the scene's camera, and the readable panel is stock
 * components laid over it with the interface blend. */
#include "panel.h"

#include <argand/layout.h>
#include <argand/widgets.h>
#include <argand/window_chrome.h>

#include <float.h>
#include <math.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

/* ---- The readable panel ---- */

static ArgandLabelStyle label(uint32_t color)
{
    return (ArgandLabelStyle){.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 4,
                              .color = {.foreground = RGB(color), .background = {0}}};
}

/* An empty text takes no rows. */
static ArgandCellSize text_size_of(const char *text, int columns) { return *text ? ui_text_size(text, columns) : (ArgandCellSize){0, 0}; }

static ArgandResult publish(ArgandTree *tree, ArgandCellSize size) { const ArgandResult r = argand_tree_tick(tree, 0, ARGAND_MOTION_FULL); return r ? r : argand_tree_publish(tree, size); }

static ArgandBoxItem row_item(int columns, int rows)
{
    return (ArgandBoxItem){.columns = {.min = 0, .max = (uint32_t)columns, .bounded = true},
                           .rows = {.min = (uint32_t)rows, .max = (uint32_t)rows, .bounded = true}};
}

ArgandResult panel_draw(const UiTarget *target, const ReadablePanel *panel, ArgandCellSize screen, int bottom, ArgandPoint center,
                        double columns, double rows, double visibility)
{
    if (visibility < .002) return ARGAND_RESULT_OK;
    const int pad = panel->padding + 1;
    ArgandResult r;
    ArgandCellSize title_size = text_size_of(panel->title, 0), text_size = text_size_of(panel->text, 0);
    int width = panel->min_columns;
    if ((int64_t)text_size.columns + 2 * pad > width) width = text_size.columns > 4096 ? 4096 : (int)text_size.columns + 2 * pad;
    if ((int64_t)title_size.columns + 2 * pad > width) width = title_size.columns > 4096 ? 4096 : (int)title_size.columns + 2 * pad;
    if (3 * panel->tool_columns + 6 > width) width = 3 * panel->tool_columns + 6;
    if (width > panel->max_columns) width = panel->max_columns;
    if (width > (int)screen.columns - 4) width = (int)screen.columns - 4;
    const int inner = width - 2 * pad;
    if (inner < 1) return ARGAND_RESULT_OK;
    title_size = text_size_of(panel->title, inner);
    text_size = text_size_of(panel->text, inner);
    /* A text taller than the room there is loses its last rows. */
    const int room = bottom - 4 - 2 * pad, title_rows = (int)title_size.rows, gap = title_rows && text_size.rows ? 1 : 0;
    const int body_rows = (int)text_size.rows > room - title_rows - gap ? room - title_rows - gap : (int)text_size.rows;
    if (title_rows > room || body_rows < 0) return ARGAND_RESULT_OK;
    const int height = body_rows + title_rows + gap + 2 * pad;
    double ratio = columns / width;
    if (rows / height < ratio) ratio = rows / height;
    const double alpha = visibility * look_ease((ratio - panel->gone) / (panel->whole - panel->gone), 3);
    if (alpha < .01) return ARGAND_RESULT_OK;
    int x = (int)center.x - width / 2, y = (int)center.y - height / 2;
    if (x < 1) x = 1;
    if (x + width >= (int)screen.columns) x = (int)screen.columns - width - 1;
    if (y < 1) y = 1;
    if (y + height > bottom - 3) y = bottom - 3 - height;
    if (y < 1) y = 1;

    /* Stock components: a framed panel holding the title and the body, and
     * the three tools as window chrome on the frame's top row. */
    ArgandTree *panel_tree = NULL, *tool_tree = NULL;
    ArgandNodeId frame_node, column, node;
    const uint32_t inset = (uint32_t)panel->padding + (panel->framed ? 0 : 1);
    const ArgandPanelOptions frame = {.fill = RGB(look_lerp(panel->ink, 0x10131d, .78)), .framed = panel->framed,
                                      .border = {.foreground = RGB(panel->ink), .background = {0}},
                                      .padding = {.left = inset, .top = inset, .right = inset, .bottom = inset},
                                      .glyphs = argand_border_glyphs(panel->border)};
    ArgandBoxItem items[2];
    size_t count = 0;
    if (title_rows) items[count++] = row_item(inner, title_rows);
    if (body_rows) items[count++] = row_item(inner, body_rows);
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .gap = 1, .items = items, .item_count = count};
    const ArgandLabelOptions title_label = {.text = {panel->title, strlen(panel->title)}, .style = label(0xd7dcca)};
    const ArgandLabelOptions body_label = {.text = {panel->text, strlen(panel->text)}, .style = label(0xe0dcd0)};
    const uint32_t tool_colors[3] = {0xddbf88, 0xa0d2b2, 0xeb989a}, tool_glyphs[3] = {'-', '+', 'x'};
    const ArgandWindowAction actions[3] = {ARGAND_WINDOW_ACTION_MINIMIZE, ARGAND_WINDOW_ACTION_MAXIMIZE, ARGAND_WINDOW_ACTION_CLOSE};
    ArgandWindowControl controls[3];
    const ArgandWindowChrome chrome = {.controls = controls, .count = 3, .side = ARGAND_WINDOW_CHROME_RIGHT,
                                       .control = {(uint32_t)panel->tool_columns, 1}, .inset = 1, .gap = 1,
                                       .placement = ARGAND_WINDOW_CHROME_TEXT_CENTERED};
    for (int i = 0; i < 3; ++i)
        controls[i] = (ArgandWindowControl){.action = actions[i], .glyph = argand_glyph_scalar(tool_glyphs[i]),
                                                   .ink = {.foreground = RGB(tool_colors[i]), .background = RGB(tool_colors[i])}};
    const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
    r = argand_tree_create(NULL, &panel_tree);
    if (!r) r = argand_panel_mount(panel_tree, (ArgandNodeId){0}, plain, &frame, &frame_node);
    if (!r && count) r = argand_box_layout_mount(panel_tree, frame_node, plain, &stack, &column);
    if (!r && title_rows) r = argand_label_mount(panel_tree, column, plain, &title_label, &node);
    if (!r && body_rows) r = argand_label_mount(panel_tree, column, plain, &body_label, &node);
    if (!r) r = publish(panel_tree, (ArgandCellSize){(uint32_t)width, (uint32_t)height});
    if (!r) r = argand_tree_create(NULL, &tool_tree);
    if (!r) r = argand_window_chrome_mount(tool_tree, (ArgandNodeId){0}, plain, &chrome, &node);
    if (!r) r = publish(tool_tree, (ArgandCellSize){(uint32_t)width, 1});
    if (!r) r = ui_overlay(target, (ArgandCellRect){{x, y}, {(uint32_t)width, (uint32_t)height}}, argand_tree_frame(panel_tree),
                           argand_tree_frame(tool_tree), panel->opacity * alpha, alpha);
    if (panel_tree) argand_tree_destroy(panel_tree);
    if (tool_tree) argand_tree_destroy(tool_tree);
    return r;
}

/* ---- The scene's camera ---- */

ArgandWeatherView scene_camera_view(const ContentCamera *c, ArgandCellSize screen)
{
    return (ArgandWeatherView){.size = screen, .viewport_rows = c->rows ? c->rows : (int32_t)screen.rows,
                               .camera = {.pose = {.position = {c->position.x, c->position.y, c->position.z}, .yaw = c->yaw, .pitch = c->pitch,
                                                   .roll = c->roll},
                                          .fov_degrees = c->fov, .near_depth = c->near_plane, .far_depth = c->far_plane,
                                          .orthographic = c->orthographic, .span = c->span}};
}

static bool to_cell(const ArgandWeatherView *view, Vec3 world, double *x, double *y, double *depth)
{
    bool visible = false;
    ArgandVec3 at;
    if (argand_weather_view_project(view, ARGAND_WEATHER_TRIG_TABLE, (ArgandVec3){world.x, world.y, world.z}, &visible, &at) || !visible) return false;
    *x = at.x / 2;
    *y = at.y / 4;
    *depth = at.z;
    return true;
}

static ArgandResult place_mesh(void *context, ArgandPoint uv, ArgandMeshVertex *out, bool *visible)
{
    const ScenePlace *p = context;
    ArgandVec3 local;
    double opacity = 0, x, y, depth;
    const ArgandResult r = argand_window_transition_point(p->transition, uv, p->visibility, (ArgandCellSize){0, 0}, &local, &opacity, visible);
    if (r || !*visible) return r;
    const double toward = p->source ? local.z : -local.z;
    const Vec3 world = v3_add(p->position, v3_add(v3_scale(p->right, local.x), v3_add(v3_scale(p->up, local.y), v3_scale(p->forward, toward))));
    if (!to_cell(&p->view, world, &x, &y, &depth)) { *visible = false; return ARGAND_RESULT_OK; }
    /* The mesh reads its texture by the ratios of the depths. Parallel rays
     * need them equal, so the differences are kept but made slight. */
    *out = (ArgandMeshVertex){.position = {x, y}, .depth = p->view.camera.orthographic ? depth + 1e6 : depth, .opacity = opacity * p->alpha};
    return ARGAND_RESULT_OK;
}

void scene_place(ScenePlace *p, double yaw, double pitch, double roll, ArgandPanelMesh *mesh)
{
    look_basis(yaw, p->source ? -pitch : pitch, roll, &p->right, &p->up, &p->forward);
    mesh->place = place_mesh;
    mesh->place_context = p;
}

/* ---- The glass ---- */

typedef struct Glass { const ArgandWindowTransition *outline; uint32_t ink; } Glass;

/* The outline is the transition's own, or that of outline for the two
 * shapes its formula does not draw. The faces are a thin tint, and the
 * edge a stronger one. */
static ArgandResult shade_glass(void *context, const ArgandMeshFragment *f, ArgandShadeCell *out, bool *keep)
{
    const Glass *g = context;
    const double u = f->uv.x, v = f->uv.y, opacity = look_clamp(f->opacity, 0, 1), du = 1.0 / f->region_size.columns, dv = 1.0 / f->region_size.rows;
    if (opacity < .005 || !argand_window_transition_contains(g->outline, u, v)) { *keep = false; return ARGAND_RESULT_OK; }
    const bool edge = !argand_window_transition_contains(g->outline, u - du, v) || !argand_window_transition_contains(g->outline, u + du, v) ||
                      !argand_window_transition_contains(g->outline, u, v - dv) || !argand_window_transition_contains(g->outline, u, v + dv);
    /* Half blocks and braille carry part of the picture beneath in their ink. */
    const ArgandCellStyle below = f->destination.style;
    UiCell c = {ui_decode(f->destination.glyph), packed(below.foreground), packed(below.background)};
    ui_fill(&c, g->ink, opacity * (edge ? .55 : .28));
    *out = f->destination;
    out->style.foreground = RGB(c.fg);
    out->style.background = RGB(c.bg);
    return ARGAND_RESULT_OK;
}

static double clamped(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

ArgandResult panel_draw_window(const UiTarget *target, const ContentView *view, int bottom, const PanelWindow *window)
{
    const double vis = window->visibility, t = window->maximized;
    const ArgandCellSize screen = view->screen;
    if (vis < .002 || bottom < 1) return ARGAND_RESULT_OK;
    const ArgandWeatherView camera = scene_camera_view(&view->camera, screen);
    Vec3 position = window->position;
    double width = window->window.width, height = window->window.height, yaw = window->yaw, pitch = window->pitch, roll = window->roll;
    if (t > 0) {
        /* Maximized: toward a rectangle facing the camera, 34 ahead, nine tenths of the view wide. */
        Vec3 right, up, forward;
        look_basis(view->camera.yaw, view->camera.pitch, view->camera.roll, &right, &up, &forward);
        const double tall = 2 * 34 * look_sin(view->camera.fov * .5) / look_cos(view->camera.fov * .5);
        const double wide = view->camera.orthographic ? view->camera.span : tall * screen.columns / (2.0 * camera.viewport_rows);
        const double w = wide * .9, h = wide * 2 * (bottom > 6 ? bottom - 6 : 1) / screen.columns;
        position = v3_add(v3_scale(position, 1 - t), v3_scale(v3_add(view->camera.position, v3_scale(forward, 34)), t));
        width = width * (1 - t) + w * t;
        height = height * (1 - t) + h * t;
        yaw = yaw * (1 - t) + view->camera.yaw * t;
        pitch = pitch * (1 - t) + view->camera.pitch * t;
        roll = roll * (1 - t) + view->camera.roll * t;
    }
    /* What it covers on the screen: samples a world unit at its centre. */
    double x, y, depth;
    if (!to_cell(&camera, position, &x, &y, &depth)) return ARGAND_RESULT_OK;
    const double half = view->camera.fov * .5;
    const double scale = view->camera.orthographic ? screen.columns * 2 / view->camera.span
                                                   : camera.viewport_rows * 2 * look_cos(half) / look_sin(half) / depth;
    const double columns = width * scale / 2, rows = height * scale / 4;

    const int shape = window->window.shape;
    const bool own = shape > ARGAND_SHAPE_WAVE;
    const ArgandWindowTransitionOptions options = {
        .set = ARGAND_WINDOW_TRANSITION_SET_OVERSHOOT | ARGAND_WINDOW_TRANSITION_SET_BEND | ARGAND_WINDOW_TRANSITION_SET_SCATTER |
               ARGAND_WINDOW_TRANSITION_SET_ANCHOR_X | ARGAND_WINDOW_TRANSITION_SET_ANCHOR_Y,
        .shape = own ? ARGAND_SHAPE_RECTANGLE : (ArgandShape)shape, .width = width, .height = height,
        .overshoot = window->window.overshoot, .bend = window->window.bend, .scatter = window->window.scatter,
        .anchor_x = window->window.anchor_x, .anchor_y = window->window.anchor_y, .folds = (uint32_t)window->window.folds};
    ArgandWindowTransition *transition = NULL, *outline = NULL;
    ArgandFrame *texture = NULL;
    ArgandPanelMesh mesh;
    ArgandResult r = argand_window_transition_create(NULL, window->window.effect, window->window.seed, &options, &transition);
    if (!r && own) {
        ArgandPoint points[ARGAND_WINDOW_POLYGON_MAX];
        ArgandWindowTransitionOptions o = {.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, .shape = (ArgandShape)shape};
        if (shape == ARGAND_SHAPE_POLYGON) {
            for (size_t i = 0; i < window->polygon_count && i < ARGAND_WINDOW_POLYGON_MAX; i++)
                points[i] = (ArgandPoint){window->polygon[i][0], window->polygon[i][1]};
            o.polygon = points;
            o.polygon_count = window->polygon_count;
        }
        r = argand_window_transition_create(NULL, window->window.effect, window->window.seed, &o, &outline);
    }
    /* The faces have one color, so the texture only says how fine the edge is. */
    const ArgandCellSize grid = {(uint32_t)clamped(columns, 4, 512), (uint32_t)clamped(rows, 4, 256)};
    if (!r) r = argand_frame_create(NULL, grid, &texture);
    if (!r) r = argand_window_transition_mesh(transition, vis, texture, (ArgandCellRect){{0, 0}, grid},
                                              (ArgandCellRect){{0, 0}, {screen.columns, (uint32_t)bottom}}, &mesh);
    if (!r) {
        Glass glass = {outline ? outline : transition, window->panel.ink};
        ScenePlace place = {.transition = transition, .view = camera, .position = position, .visibility = vis, .alpha = window->glass};
        scene_place(&place, yaw, pitch, roll, &mesh);
        mesh.columns = (uint32_t)window->mesh_columns;
        mesh.rows = (uint32_t)window->mesh_rows;
        mesh.shade = shade_glass;
        mesh.shade_context = &glass;
        ArgandMeshDepth buffer = {.values = view->depth, .count = (size_t)screen.columns * screen.rows, .tolerance = .001};
        r = ui_meshes(target, &mesh, 1, &buffer);
    }
    argand_window_transition_destroy(transition);
    argand_window_transition_destroy(outline);
    argand_frame_destroy(texture);
    return r ? r : panel_draw(target, &window->panel, screen, bottom, (ArgandPoint){x, y}, columns, rows, vis);
}
