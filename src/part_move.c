/* A part or a screen that comes or goes by one of the stock window transitions: its cells, drawn elsewhere, are laid over
 * what is beneath. */
#include "part_move.h"

#include "component_internal.h"
#include "window_transition_internal.h"

#include <string.h>

/* The place of the part that a cell shows, from 0 to 1 across and down; below 0 while it shows none. */
typedef struct Shown { double u, v; } Shown;
typedef struct Laid { ArgandWindowTransition *transition; Shown *shown; ArgandCellRect viewport; } Laid;

/* The transition's own blend takes every texel for one with a background. A part can have none, all over or in places:
 * there it is drawn on what is beneath, and what it left out altogether is not drawn. */
static ArgandResult blend(const Laid *laid, const ArgandMeshFragment *fragment, ArgandShadeCell *out, bool *keep)
{
    const bool empty = !fragment->source.glyph.count && fragment->source.columns != 2;
    if (fragment->source.style.background.alpha) {
        const ArgandResult result = argand_window_transition_shade(laid->transition, fragment, out, keep);
        /* Where the part has a background and no character, it has none when it moves: the blend writes a space. */
        if (result == ARGAND_RESULT_OK && *keep && empty && out->glyph.count == 1 && *out->glyph.data == ' ')
            *out = (ArgandShadeCell){.style = {.background = out->style.background}};
        /* And the blend knows only whole colours: one that is half seen through becomes that again, the nearer it comes. */
        const double from = fragment->destination.style.background.alpha, to = fragment->source.style.background.alpha;
        const double near = argand_window_transition_opacity_(laid->transition, fragment), there = near < 0 ? 0 : near > 1 ? 1 : near;
        if (to < 255) out->style.background.alpha = (uint8_t)(from + (to - from) * there + .5);
        return result;
    }
    if (empty) { *keep = false; return ARGAND_RESULT_OK; }
    ArgandMeshFragment on = *fragment;
    on.source.style.background = fragment->destination.style.background;
    const ArgandResult result = argand_window_transition_shade(laid->transition, &on, out, keep);
    if (!fragment->destination.style.background.alpha) out->style.background = (ArgandRgba){0};
    return result;
}

/* Two patches of the mesh both cover a cell whose middle is on the edge between them. It is one place of the part, and one
 * coat: a second would make it more solid than the cells beside it. Another place of the part over it is another coat. */
static ArgandResult shade(void *context, const ArgandMeshFragment *fragment, ArgandShadeCell *out, bool *keep)
{
    const Laid *laid = context;
    Shown *shown = &laid->shown[(size_t)(fragment->position.y - laid->viewport.origin.y) * laid->viewport.size.columns +
                                (size_t)(fragment->position.x - laid->viewport.origin.x)];
    const double across = fragment->uv.x - shown->u, down = fragment->uv.y - shown->v;
    if (shown->u >= -.5 && across < 1e-4 && across > -1e-4 && down < 1e-4 && down > -1e-4) { *keep = false; return ARGAND_RESULT_OK; }
    const ArgandResult result = blend(laid, fragment, out, keep);
    if (result == ARGAND_RESULT_OK && *keep) *shown = (Shown){fragment->uv.x, fragment->uv.y};
    return result;
}

ArgandResult argand_move_draw(const ArgandAllocator *allocator, const ArgandMoveLook *look, double visibility,
                              const ArgandFrame *picture, ArgandCellRect region, const ArgandSurfaceView *view,
                              ArgandOwnerToken owner)
{
    const ArgandCellSize size = region.size;
    const ArgandCellRect clip = view->clip;
    ArgandWindowTransitionInfo info;
    ArgandResult result = argand_window_transition_info(look->transition, &info);
    if (result != ARGAND_RESULT_OK) return result;
    if (!size.columns || !size.rows || !clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    /* The camera stands before the middle of the part, a column for each unit and a row for two of them. It stands as far
     * away as the stock one, and farther before a part that is larger than what that one sees. */
    const double across = size.columns / 46.0, down = size.rows / 23.0, most = across > down ? across : down;
    /* The source geometry lays a part's columns over one unit less than it is wide, and one of a single unit has no width
     * at all: such a part gets two units for a column, and all else twice as many. */
    const double unit = size.columns == 1 ? 2 : 1, width = size.columns * unit;
    const double away = 40 * (most > 1 ? most : 1) * unit;
    const ArgandWindowTransitionOptions options = {
        .set = look->set | ARGAND_WINDOW_TRANSITION_SET_ALPHA, .geometry = (ArgandWindowGeometry)look->geometry,
        .shape = (ArgandShape)look->shape, .width = width, .height = size.rows * 2.0 * unit,
        .overshoot = look->overshoot, .bend = look->bend, .scatter = look->scatter,
        .anchor_x = look->anchor_x, .anchor_y = look->anchor_y, .folds = look->folds, .alpha = 1,
        .settle = .06,   /* The last tenth of its time: the way is eased, and slow at its end. */
        .camera = {.position = {0, 0, away}, .fov_degrees = 2 * argand_atan2(width / 2.0, away) * 180 / 3.14159265358979323846,
                   .far_plane = away * 25, .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL, .exact = true, .screen = size}};
    const size_t cells = (size_t)clip.size.columns * clip.size.rows, own = argand_window_transition_size_(&options);
    const size_t before = (own + sizeof(Shown) - 1) / sizeof(Shown);
    if (cells > SIZE_MAX / sizeof(Shown) - before) return ARGAND_RESULT_ALLOCATION_FAILED;
    const size_t bytes = (before + cells) * sizeof(Shown);
    void *memory = argand_allocate(allocator, bytes, 8);
    if (!memory) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandCellRect viewport = {{clip.origin.x - view->bounds.origin.x, clip.origin.y - view->bounds.origin.y}, clip.size};
    Laid laid = {.transition = memory, .shown = (Shown *)memory + before, .viewport = viewport};
    for (size_t i = 0; i < cells; ++i) laid.shown[i] = (Shown){-1, -1};
    ArgandPanelMesh mesh;
    result = argand_window_transition_init_(memory, info.name, look->seed, &options);
    if (result == ARGAND_RESULT_OK) result = argand_window_transition_mesh(laid.transition, visibility, picture, region, viewport, &mesh);
    if (result == ARGAND_RESULT_OK) {
        mesh.shade = shade;
        mesh.shade_context = &laid;
        mesh.owner = owner;
        result = argand_surface_project_meshes(view, &mesh, 1, NULL);
    }
    argand_release(allocator, memory, bytes, 8);
    return result;
}
