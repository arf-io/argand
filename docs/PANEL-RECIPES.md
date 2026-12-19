# Panel transition recipes

A panel can slide in, open like the aperture of a camera, or come apart in pieces
that each go their own way. To make one do so, first paint it into a frame of its
own, then show that frame, or a part of it, on the screen. A pose moves, scales,
turns and fades it. A remap decides, cell by cell, which part of the panel is
seen there and how strongly. Several pieces of one panel can move on their own
and still be clipped to the same place.

This example opens a centered aperture with a small horizontal slide.
It uses a circular remap through the full viewport. On reduced motion
it draws the settled panel through the rectangular viewport.

```c
#include <argand/panel_transform.h>
#include <math.h>

static ArgandResult iris(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    const double reveal = *(const double *)context;
    const double cx = sample->viewport_size.columns * .5;
    const double cy = sample->viewport_size.rows * .5;
    const double x = sample->destination.x - cx;
    const double y = sample->destination.y - cy;
    pixel->opacity = hypot(x, y) <= reveal * hypot(cx, cy) ? 1 : 0;
    return ARGAND_RESULT_OK;
}

ArgandResult paint_panel_reveal(const ArgandSurfaceView *surface, const ArgandFrame *content,
                            ArgandCellRect viewport, ArgandTimeUs elapsed, ArgandMotionPolicy motion)
{
    const ArgandPanelPose rest = {.scale = {1, 1}, .opacity = 1};
    const ArgandPanelTransition slide = {
        .from = {.offset = {-4, 0}, .scale = {1, 1}, .opacity = 0},
        .to = rest, .duration_us = 200000, .easing = ARGAND_EASE_OUT
    };
    ArgandPanelPose pose;
    const ArgandResult result = argand_panel_pose_at(&slide, elapsed, motion, &pose);
    if (result != ARGAND_RESULT_OK) return result;
    double reveal = pose.opacity;
    const ArgandPanelLayer layer = {
        .source = content, .region = {{0, 0}, argand_frame_size(content)},
        .viewport = viewport, .pose = pose, .elapsed_us = elapsed,
        .remap = motion == ARGAND_MOTION_FULL ? iris : NULL, .remap_context = &reveal
    };
    return argand_surface_project_panels(surface, &layer, 1);
}
```

Affine poses and remaps suit transitions with a closed-form inverse. The
window catalog's transitions move each point of the window forward in
3D, so they are drawn with a panel mesh instead (`<argand/panel_mesh.h>`):
a callback places every grid vertex of the window, and the SDK
rasterizes the quads with perspective-correct texture coordinates, a
shared depth buffer and a per-cell shade. The window catalog draws all 43
of its transitions this way.

```c
#include <argand/panel_mesh.h>
#include <math.h>

typedef struct Fold { double p; ArgandCellRect at; } Fold;

/* Elastic pop: scale about the center with an overshoot, fade in fast. */
static ArgandResult place(void *context, ArgandPoint uv, ArgandMeshVertex *out, bool *visible)
{
    const Fold *f = context;
    const double pi = 3.14159265358979323846, p = f->p;
    const double scale = p + .18 * sin(3 * pi * p) * sin(pi * p);
    const double cx = f->at.origin.x + f->at.size.columns * .5, cy = f->at.origin.y + f->at.size.rows * .5;
    out->position = (ArgandPoint){cx + (uv.x - .5) * f->at.size.columns * scale,
                              cy + (uv.y - .5) * f->at.size.rows * scale};
    out->depth = 1;
    out->opacity = p * 4 < 1 ? p * 4 : 1;
    (void)visible;
    return ARGAND_RESULT_OK;
}

ArgandResult paint_window(const ArgandSurfaceView *surface, const ArgandFrame *content, ArgandCellRect at, double p)
{
    Fold fold = {p, at};
    const ArgandPanelMesh mesh = {
        .source = content, .region = {{0, 0}, argand_frame_size(content)},
        .viewport = at, .columns = 12, .rows = 8,
        .place = place, .place_context = &fold
    };
    return argand_surface_project_meshes(surface, &mesh, 1, NULL);
}
```

`p` below is the visibility in zero through one (entering runs it
up, leaving runs it down, both through smoothstep of elapsed over
duration) and `q = 1 - p`. `u` and `v` are the grid point, across and
down. `W` and `H` are the window's world size; local points are
`x = (u-.5)W` right and `y = (.5-v)H` up, with depth toward the viewer.
Angles marked ° are degrees. The window is then posed in 3D (yaw,
pitch, roll and position) and projected by a perspective camera.

These are the SDK's stock window transitions
(`<argand/window_transition.h>`),
selected by name. They come in two families: "native", drawn with a 12 x 8
mesh, and "source", with an 8 x 12 mesh (6 x 4 for shard-burst); a third,
"texel", moves each texel of a splat panel. The window blend is
`argand_window_transition_shade`: backgrounds mix in encoded sRGB bytes at the
interpolated opacity, ink at 1.2 times it, and a blank texel lets the glyph
beneath show through. The table is
[`recipes/panel.tsv`](recipes/panel.tsv).

| Identity | Algorithm / profile | Formula (native family) |
|---|---:|---|
| `window-transition/glass-dissolve` | 0 / 0 | opacity `p` |
| `window-transition/elastic-pop` | 1 / 0 | scale both axes by `p + overshoot*sin(540p°)*sin(180p°)`; opacity `min(1,4p)` |
| `window-transition/lamp-genie` | 2 / 0 | `x*(p + q(1-v)³·.18) + (anchorX-.5)·W·q(.2+.8v)`, `y*p + (.5-anchorY)·H·q`, depth `sin(180v°)·q·W·.3`; opacity `min(1,5p)` |
| `window-transition/scroll-up` | 3 / 0 | rows roll from the top: `y = H/2 - v·H·p`, depth `2q·sin(360v°)`; opacity `min(1,8p)` |
| `window-transition/scroll-down` | 4 / 0 | rows roll from the bottom: `y = -H/2 + (1-v)·H·p`, depth `2q·sin(360v°)`; opacity `min(1,8p)` |
| `window-transition/rail-left` | 5 / 0 | columns grow from the left: `x = -W/2 + u·W·p`; opacity `min(1,6p)` |
| `window-transition/rail-right` | 6 / 0 | columns grow from the right: `x = W/2 - (1-u)·W·p`; opacity `min(1,6p)` |
| `window-transition/rail-top` | 7 / 0 | rows grow from the top: `y = H/2 - v·H·p`; opacity `min(1,6p)` |
| `window-transition/rail-bottom` | 8 / 0 | rows grow from the bottom: `y = -H/2 + (1-v)·H·p`; opacity `min(1,6p)` |
| `window-transition/center-aperture` | 9 / 0 | scale both axes by `p` about the center; opacity 1 |
| `window-transition/northwest-aperture` | 10 / 0 | grow from the top-left corner: `x = -W/2 + u·W·p`, `y = H/2 - v·H·p`; opacity 1 |
| `window-transition/northeast-aperture` | 11 / 0 | grow from the top-right corner; opacity 1 |
| `window-transition/southwest-aperture` | 12 / 0 | grow from the bottom-left corner; opacity 1 |
| `window-transition/southeast-aperture` | 13 / 0 | grow from the bottom-right corner; opacity 1 |
| `window-transition/circular-iris` | 14 / 0 | opacity `p`; the shade discards cells whose `|(2u-1, 2v-1)|` exceeds `p·√2` |
| `window-transition/shard-burst` | 15 / 0 | 6×4 tiles fly along angle `(71·tu + 113·tv + seed) mod 360` by `q·scatter` (vertical ×.7), depth `12q·((tu+tv) mod 3 - 1)`; opacity `p²` |
| `window-transition/concertina` | 16 / 0 | `y*p`, depth `sin(180·v·folds°)·q·W·.13`; opacity `min(1,5p)` |
| `window-transition/portal-fold` | 17 / 0 | rotate by `360q°` and scale by `p`, depth `30q`; opacity `min(1,3p)` |
| `window-transition/orbital-bloom` | 18 / 0 | rotate by `180q°`, scale by `p`, rise `sin(180q°)·H`, depth `sin(180q°)·W`; opacity `√p` |
| `window-transition/venetian` | 19 / 0 | `folds` stripes close on their centers `m`: `y = (.5-m)H + (m-v)·H·p`, depth `sin(90q°)·(v-m)·2H`; opacity `p` |
| `window-transition/ribbon-unfurl` | 20 / 0 | twist `a = 720q·(u-.5)°`: `x*p`, `y*p + sin(a)·H·q/2`, depth `cos(a)·q·W·.3`; opacity `min(1,4p)` |
| `window-transition/silk-dissolve` | 0 / 1 | opacity `p` |
| `window-transition/center-bloom` | 9 / 1 | scale both axes by `p` about the center; opacity `min(1,2p)` |
| `window-transition/northwest-bloom` | 10 / 1 | scale by `p` about the top-left corner; opacity `min(1,2p)` |
| `window-transition/northeast-bloom` | 11 / 1 | scale by `p` about the top-right corner; opacity `min(1,2p)` |
| `window-transition/southwest-bloom` | 12 / 1 | scale by `p` about the bottom-left corner; opacity `min(1,2p)` |
| `window-transition/southeast-bloom` | 13 / 1 | scale by `p` about the bottom-right corner; opacity `min(1,2p)` |
| `window-transition/circle-bloom` | 14 / 1 | vertices beyond normalized radius `p·√2` get opacity 0 |
| `window-transition/reel-up` | 3 / 1 | rows roll from the top: `y = H/2 - v·H·p`; opacity `min(1,4p)` |
| `window-transition/reel-down` | 4 / 1 | rows roll from the bottom: `y = -H/2 + (1-v)·H·p`; opacity `min(1,4p)` |
| `window-transition/pocket-left` | 5 / 1 | slide in from the left by `W·q`; vertices that leave the window get opacity 0 |
| `window-transition/pocket-right` | 6 / 1 | slide in from the right by `W·q`; vertices that leave the window get opacity 0 |
| `window-transition/pocket-top` | 7 / 1 | slide in from the top by `H·q`; vertices that leave the window get opacity 0 |
| `window-transition/pocket-bottom` | 8 / 1 | slide in from the bottom by `H·q`; vertices that leave the window get opacity 0 |
| `window-transition/spring-pop` | 1 / 1 | scale about the bottom center by `p + sin(180p°)·overshoot`; opacity `min(1,3p)` |
| `window-transition/ribbon-genie` | 2 / 1 | row scale `p^(.5+1.4v)` about the center, bend `sin(180v°)·q·bend`, rise `(1-v)·H·p` from the bottom; opacity `min(1,3p)` |
| `window-transition/fragment-scatter` | 15 / 1 | 3×2-cell blocks with a seeded jitter `r`: `x + (2u-1)q²·scatter + 6q(r-.5)`, `y - (2v-1)q²·scatter/2 - 8q²`; opacity `p` |
| `window-transition/accordion-fold` | 16 / 1 | `x*p`, wave `3q·sin(u·W/2 rad)`; opacity `p` |
| `window-transition/origami` | 21 / 1 | `x·cos(90q°)`, halves lift oppositely by `|2u-1|·sin(180q°)·.35H`; opacity `p` |
| `window-transition/vortex-fold` | 22 / 1 | rotate by `540q°` about the center at 2:1 aspect and scale by `p²`; opacity `p` |
| `window-transition/ribbon-unspool` | 23 / 1 | band reveal `t = clamp(1.6p - .6v)` scales about the center, wave `3q·sin(.55v·H + 4q rad)`; opacity `t` |
| `window-transition/petal-bloom` | 24 / 1 | six-lobe petal `.78 + .22cos(6θ)`: local scale `clamp(p/petal)`; opacity the same |
| `window-transition/gravity-well` | 25 / 1 | rotate by `180q°` about the center at 2:1 aspect and scale by `p²`; opacity `p` |


When a warp folds or lifts parts of a panel past each other (the
window catalog's Atelier windows), draw it as a splat panel instead
(`argand_surface_splat_panels`). A callback places each source cell. Each
cell's background covers the gap to where its diagonal neighbour lands,
up to `max_extent`, and its glyph lands on its own cell, so the panel
cannot tear. The window catalog's `atelier.c` carries the Atelier warp.

For a striped iris combining an affine slide, its own remap,
independent background samples and coverage, see the
[installed C consumer](../tests/consumer/panel_transform.c).
