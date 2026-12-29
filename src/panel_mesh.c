#include <argand/panel_mesh.h>
#include <argand/blend.h>

#include "allocator.h"
#include "component_internal.h"
#include "fp_environment_internal.h"
#include "frame_internal.h"
#include "shade_internal.h"

#include <math.h>
#include <string.h>

/* Fused multiply-add would make coverage and texel choice depend on the
 * target; the raster is specified in separately rounded operations. GCC in
 * ISO mode does not contract and ignores STDC pragmas. */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif
#if defined(__clang__) && !defined(__wasm__)
#pragma STDC FENV_ACCESS ON
#elif defined(_MSC_VER)
#pragma fenv_access(on)
#endif

typedef struct MeshPoint { double x, y, z, u, v, opacity; } MeshPoint;

ARGAND_DECLARE_ALIGNMENT(double);

typedef struct MeshTarget {
    ArgandFrame *stage;
    ArgandCellPoint origin;    /* View origin in the frame. */
    ArgandCellSize bounds;     /* View size, for depth indexing. */
    ArgandCellRect clip;       /* View-local, intersected with the frame and view clip. */
    const ArgandSurfaceView *view;
    ArgandMeshDepth *depth;
    ArgandOwnerToken forced_owner;
    bool forced;
} MeshTarget;

#define right argand_shade_right
#define bottom argand_shade_bottom
#define intersect argand_shade_intersect

static ArgandRgba scaled(ArgandRgba color, double opacity)
{
    color.alpha = (uint8_t)floor(color.alpha*opacity+.5);
    return color;
}

static ArgandResult stock_shade(const ArgandMeshFragment *fragment, ArgandShadeCell *out, bool *keep)
{
    const double opacity = fragment->opacity < 0 ? 0 : fragment->opacity > 1 ? 1 : fragment->opacity;
    if (!(opacity > 0)) {
        *keep = false;
        return ARGAND_RESULT_OK;
    }
    ArgandRgba background;
    ArgandResult result = argand_rgba_composite(fragment->destination.style.background,
                                                scaled(fragment->source.style.background,opacity),NULL,&background);
    if (result != ARGAND_RESULT_OK) return result;
    *out = fragment->destination;
    out->style.background = background;
    if (!fragment->source.glyph.count || !fragment->source.style.foreground.alpha) return ARGAND_RESULT_OK;
    ArgandRgba foreground;
    result = argand_rgba_composite(background,scaled(fragment->source.style.foreground,opacity),NULL,&foreground);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandShadeCell){.glyph=fragment->source.glyph,.columns=fragment->source.columns,.style={.foreground=foreground,.background=background}};
    return ARGAND_RESULT_OK;
}

/* A wide glyph spans two cells that were each drawn, or will be, with their
 * own background: writing the glyph keeps the second cell's. */
static ArgandResult write_cell(const MeshTarget *target, ArgandCellPoint local, const ArgandShadeCell *cell,
                               FrameCarry carried, ArgandOwnerToken owner)
{
    const ArgandCellPoint at = {target->origin.x+local.x,target->origin.y+local.y};
    const int64_t limit = target->origin.x+right(target->clip);
    const bool wide = cell->glyph.count && cell->columns == 2 && (int64_t)at.x+1 < limit;
    FrameCell *second = wide ? &target->stage->cells[argand_frame_index(target->stage,at)+1] : NULL;
    const ArgandCellBackground background = wide ? second->background : (ArgandCellBackground){0};
    const ArgandResult result = argand_shade_write(target->stage,at,limit,cell,carried,owner);
    if (result == ARGAND_RESULT_OK && wide) second->background = background;
    return result;
}

/* A cell as a shade reads it: a continuation has no glyph and two columns,
 * which tells it from an empty cell. */
static ArgandShadeCell cell_at(const ArgandFrame *frame, ArgandCellPoint at)
{
    const size_t index = argand_frame_index(frame,at);
    ArgandShadeCell cell = argand_shade_cell_at(frame,index);
    if (frame->cells[index].continuation) cell.columns = 2;
    return cell;
}

/* What the drawn glyph carries: the source's leads and looks as it does there, the one that was here as it did. */
static ArgandResult carried_by(const MeshTarget *target, const ArgandFrame *source, ArgandCellPoint from, ArgandCellPoint at,
                               const ArgandShadeCell *drawn, const ArgandShadeCell *is, const ArgandShadeCell *was, FrameCarry *out)
{
    if (argand_shade_same_glyph(drawn,is))
        return argand_frame_take(target->stage,source,argand_frame_carried(&source->cells[argand_frame_index(source,from)]),out);
    *out = argand_shade_same_glyph(drawn,was) ? argand_frame_carried(&target->stage->cells[argand_frame_index(target->stage,at)]) : argand_frame_pen(target->stage);
    return ARGAND_RESULT_OK;
}

static void without_glyph(ArgandShadeCell *cell)
{
    *cell = (ArgandShadeCell){.style={.background=cell->style.background}};
}

static bool finite_point(const MeshPoint *p)
{
    return isfinite(p->x) && isfinite(p->y) && isfinite(p->z) && isfinite(p->u) &&
        isfinite(p->v) && isfinite(p->opacity);
}

typedef struct Barycentric { double aa, bb, cc, z, u, v, opacity; } Barycentric;

/* One for a covered center, zero for uncovered and -1 for unusable arithmetic.
 * beyond reads the triangle's plane at a center outside it. */
static int barycentric(const MeshPoint t[3], double denominator, int64_t x, int64_t y, bool beyond, Barycentric *out)
{
    const double px = (double)x+.5, py = (double)y+.5;
    out->aa = ((t[1].y-t[2].y)*(px-t[2].x)+(t[2].x-t[1].x)*(py-t[2].y))/denominator;
    out->bb = ((t[2].y-t[0].y)*(px-t[2].x)+(t[0].x-t[2].x)*(py-t[2].y))/denominator;
    out->cc = 1.0-out->aa-out->bb;
    if (!isfinite(out->aa) || !isfinite(out->bb) || !isfinite(out->cc)) return -1;
    if (!beyond && (out->aa < -0.0001 || out->bb < -0.0001 || out->cc < -0.0001)) return 0;
    const double inverse = out->aa/t[0].z+out->bb/t[1].z+out->cc/t[2].z;
    if (!isfinite(inverse) || inverse == 0.0) return -1;
    out->z = 1.0/inverse;
    out->u = (out->aa*t[0].u/t[0].z+out->bb*t[1].u/t[1].z+out->cc*t[2].u/t[2].z)/inverse;
    out->v = (out->aa*t[0].v/t[0].z+out->bb*t[1].v/t[1].z+out->cc*t[2].v/t[2].z)/inverse;
    out->opacity = out->aa*t[0].opacity+out->bb*t[1].opacity+out->cc*t[2].opacity;
    if (!isfinite(out->z) || !isfinite(out->u) || !isfinite(out->v) || !isfinite(out->opacity)) return -1;
    return 1;
}

static int32_t texel(double coordinate, uint32_t limit)
{
    const double value = floor(coordinate*limit);
    if (value <= 0.0) return 0;
    if (value >= (double)limit) return (int32_t)(limit-1);
    return (int32_t)value;
}

/* Whether the other half of the wide glyph a texel belongs to is drawn at
 * the cell beside this one, so that the glyph can be written whole. side is
 * 1 from the glyph's first cell and -1 from its second. The cell beside may
 * lie in the next triangle, so it is read on this one's plane; in a torn
 * mesh (one with a seam) only within the same quad. */
static bool paired(const MeshTarget *target, const ArgandPanelMesh *mesh, ArgandCellRect clip, const MeshPoint t[3],
                   double denominator, int64_t x, int64_t y, ArgandCellPoint at, int side)
{
    const int64_t other = x+side;
    Barycentric b;
    if (at.x+side < 0 || at.x+side >= (int64_t)mesh->region.size.columns || other < clip.origin.x || other >= right(clip) ||
        barycentric(t,denominator,other,y,true,&b) < 0 || !(b.z > 0) ||
        floor(b.u*mesh->region.size.columns) != at.x+side || floor(b.v*mesh->region.size.rows) != at.y) return false;
    if (mesh->seam > 0) {
        const double left = fmin(t[0].u,fmin(t[1].u,t[2].u)), far = fmax(t[0].u,fmax(t[1].u,t[2].u));
        const double top = fmin(t[0].v,fmin(t[1].v,t[2].v)), low = fmax(t[0].v,fmax(t[1].v,t[2].v));
        if (b.u < left || b.u > far || b.v < top || b.v > low) return false;
    }
    double weight;
    if (argand_surface_coverage(target->view,(ArgandCellPoint){(int32_t)other,(int32_t)y},&weight) != ARGAND_RESULT_OK || !(weight > 0))
        return false;
    if (!target->depth) return true;
    const double stored = target->depth->values[(size_t)y*target->bounds.columns+(size_t)other];
    return !(b.z > stored+target->depth->tolerance+1e-9*b.z);
}

static ArgandResult fragment(const MeshTarget *target, const ArgandPanelMesh *mesh, ArgandCellRect clip, const MeshPoint t3[3],
                             double denominator, int64_t x, int64_t y, const Barycentric *b)
{
    const ArgandCellPoint local = {(int32_t)x,(int32_t)y};
    double *stored = NULL;
    if (target->depth) {
        stored = &target->depth->values[(size_t)y*target->bounds.columns+(size_t)x];
        if (b->z > *stored+target->depth->tolerance) return ARGAND_RESULT_OK;
    }
    double weight;
    ArgandResult result = argand_surface_coverage(target->view,local,&weight);
    if (result != ARGAND_RESULT_OK) return result;
    if (!(weight > 0)) return ARGAND_RESULT_OK;
    const ArgandCellPoint t = {texel(b->u,mesh->region.size.columns),texel(b->v,mesh->region.size.rows)};
    const ArgandCellPoint from = {mesh->region.origin.x+t.x,mesh->region.origin.y+t.y};
    const ArgandCellPoint at = {target->origin.x+local.x,target->origin.y+local.y};
    ArgandMeshFragment f = {
        .position=local, .uv={b->u,b->v}, .depth=b->z, .opacity=b->opacity, .texel=t,
        .region_size=mesh->region.size,
        .source=cell_at(mesh->source,from), .destination=cell_at(target->stage,at)
    };
    if (f.source.columns == 2 && !paired(target,mesh,clip,t3,denominator,x,y,t,f.source.glyph.count ? 1 : -1))
        without_glyph(&f.source);
    ArgandShadeCell out = f.destination;
    bool keep = true;
    result = stock_shade(&f,&out,&keep);
    if (result != ARGAND_RESULT_OK) return result;
    if (mesh->shade) {
        out = keep ? out : f.destination;
        keep = true;
        result = mesh->shade(mesh->shade_context,&f,&out,&keep);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!keep) return ARGAND_RESULT_OK;
    FrameCarry carried;
    result = carried_by(target,mesh->source,from,at,&out,&f.source,&f.destination,&carried);
    if (result == ARGAND_RESULT_OK) result = write_cell(target,local,&out,carried,target->forced ? target->forced_owner : mesh->owner);
    if (result != ARGAND_RESULT_OK) return result;
    if (stored) *stored = b->z;
    return ARGAND_RESULT_OK;
}

static ArgandResult triangle(const MeshTarget *target, const ArgandPanelMesh *mesh, ArgandCellRect clip,
                             const MeshPoint t[3])
{
    for (int i = 0; i < 3; ++i)
        if (!finite_point(&t[i]) || t[i].z <= 0.0) return ARGAND_RESULT_OK;
    const double denominator = (t[1].y-t[2].y)*(t[0].x-t[2].x)+(t[2].x-t[1].x)*(t[0].y-t[2].y);
    if (!isfinite(denominator) || fabs(denominator) < 1e-8) return ARGAND_RESULT_OK;
    double min_x = t[0].x, max_x = t[0].x, min_y = t[0].y, max_y = t[0].y;
    for (int i = 1; i < 3; ++i) {
        min_x = fmin(min_x,t[i].x); max_x = fmax(max_x,t[i].x);
        min_y = fmin(min_y,t[i].y); max_y = fmax(max_y,t[i].y);
    }
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    const double cx0 = clip.origin.x, cy0 = clip.origin.y;
    const double cx1 = (double)right(clip)-1, cy1 = (double)bottom(clip)-1;
    if (max_x < cx0-1 || min_x > cx1+1 || max_y < cy0-1 || min_y > cy1+1) return ARGAND_RESULT_OK;
    const int64_t x0 = min_x <= cx0 ? (int64_t)cx0 : (int64_t)floor(min_x);
    const int64_t y0 = min_y <= cy0 ? (int64_t)cy0 : (int64_t)floor(min_y);
    const int64_t x1 = max_x >= cx1 ? (int64_t)cx1 : (int64_t)ceil(max_x);
    const int64_t y1 = max_y >= cy1 ? (int64_t)cy1 : (int64_t)ceil(max_y);
    if (x0 > x1 || y0 > y1) return ARGAND_RESULT_OK;
    Barycentric b;
    for (int64_t y = y0; y <= y1; ++y)
        for (int64_t x = x0; x <= x1; ++x)
            if (barycentric(t,denominator,x,y,false,&b) < 0) return ARGAND_RESULT_OK;
    for (int64_t y = y0; y <= y1; ++y) {
        for (int64_t x = x0; x <= x1; ++x) {
            if (barycentric(t,denominator,x,y,false,&b) <= 0) continue;
            const ArgandResult result = fragment(target,mesh,clip,t,denominator,x,y,&b);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult place(const ArgandPanelMesh *mesh, double u, double v, MeshPoint *out, bool *visible)
{
    ArgandMeshVertex vertex = {.position={0,0},.depth=1,.opacity=1};
    *visible = true;
    const ArgandResult result = mesh->place(mesh->place_context,(ArgandPoint){u,v},&vertex,visible);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (MeshPoint){vertex.position.x,vertex.position.y,vertex.depth,u,v,vertex.opacity};
    return ARGAND_RESULT_OK;
}

static bool region_fits(const ArgandFrame *source, ArgandCellRect region)
{
    const ArgandCellSize size = argand_frame_size(source);
    return region.origin.x >= 0 && region.origin.y >= 0 && region.size.columns && region.size.rows &&
        right(region) <= size.columns && bottom(region) <= size.rows;
}

static ArgandResult draw_mesh(const MeshTarget *target, const ArgandPanelMesh *mesh)
{
    if (!mesh->source || !mesh->place || !mesh->columns || !mesh->rows ||
        !isfinite(mesh->seam) || mesh->seam < 0 ||
        mesh->seam*2*(mesh->columns > mesh->rows ? mesh->columns : mesh->rows) >= 1)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!region_fits(mesh->source,mesh->region)) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_frame_watch_read(mesh->source);
    const ArgandCellRect clip = intersect(target->clip,mesh->viewport);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    for (uint32_t row = 0; row < mesh->rows; ++row) {
        for (uint32_t column = 0; column < mesh->columns; ++column) {
            const double u = column/(double)mesh->columns, v = row/(double)mesh->rows;
            const double u2 = (column+1)/(double)mesh->columns-mesh->seam;
            const double v2 = (row+1)/(double)mesh->rows-mesh->seam;
            MeshPoint a, b, d, e;
            bool va, vb, vd, ve;
            ArgandResult result = place(mesh,u,v,&a,&va);
            if (result == ARGAND_RESULT_OK) result = place(mesh,u2,v,&b,&vb);
            if (result == ARGAND_RESULT_OK) result = place(mesh,u2,v2,&d,&vd);
            if (result == ARGAND_RESULT_OK) result = place(mesh,u,v2,&e,&ve);
            if (result != ARGAND_RESULT_OK) return result;
            if (!va || !vb || !vd || !ve) continue;
            const MeshPoint first[3] = {a,b,d}, second[3] = {a,d,e};
            result = triangle(target,mesh,clip,first);
            if (result == ARGAND_RESULT_OK) result = triangle(target,mesh,clip,second);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

typedef ArgandResult (*DrawItem)(const MeshTarget *target, const void *items, size_t index);

static ArgandResult draw_mesh_item(const MeshTarget *target, const void *items, size_t index)
{
    return draw_mesh(target, &((const ArgandPanelMesh *)items)[index]);
}

static ArgandResult run(const ArgandSurfaceView *view, const void *items, size_t count, DrawItem draw,
                        ArgandMeshDepth *depth, bool forced, ArgandOwnerToken owner)
{
    if (!view || !view->frame || (count && !items)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize bounds = view->bounds.size;
    if (depth) {
        if (!depth->values || !isfinite(depth->tolerance) || depth->tolerance < 0) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (bounds.rows && bounds.columns > SIZE_MAX/bounds.rows) return ARGAND_RESULT_OUT_OF_RANGE;
        if (depth->count < (size_t)bounds.columns*bounds.rows) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    ArgandCellRect frame_clip;
    ArgandResult result = argand_surface_clip(view,&frame_clip);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect local = {{(int32_t)((int64_t)frame_clip.origin.x-view->bounds.origin.x),
                                   (int32_t)((int64_t)frame_clip.origin.y-view->bounds.origin.y)},frame_clip.size};
    /* Depth and cells publish together, so a failed batch changes neither. */
    const size_t cells = (size_t)bounds.columns*bounds.rows;
    const ArgandAllocator *allocator = &view->frame->allocator;
    ArgandMeshDepth scratch = depth ? *depth : (ArgandMeshDepth){0};
    if (depth && cells) {
        if (cells > SIZE_MAX/sizeof(double)) return ARGAND_RESULT_OUT_OF_RANGE;
        scratch.values = argand_allocate(allocator,cells*sizeof(double),ARGAND_ALIGNMENT(double));
        if (!scratch.values) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(scratch.values,depth->values,cells*sizeof(double));
    }
    ArgandFrame stage;
    result = argand_frame_stage(view->frame,&stage);
    if (result == ARGAND_RESULT_OK) {
        const MeshTarget target = {&stage,view->bounds.origin,bounds,
                                   intersect(local,(ArgandCellRect){{0,0},bounds}),
                                   view,depth ? &scratch : NULL,owner,forced};
        fenv_t saved;
        if (argand_begin_standard_fp(&saved)) {
            for (size_t i = 0; i < count && result == ARGAND_RESULT_OK; ++i) result = draw(&target,items,i);
            if (!argand_finish_standard_fp(&saved) && result == ARGAND_RESULT_OK) result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        } else {
            result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        }
        if (result == ARGAND_RESULT_OK) argand_frame_publish(view->frame,&stage);
        else argand_frame_discard(&stage);
    }
    if (depth && cells) {
        if (result == ARGAND_RESULT_OK) memcpy(depth->values,scratch.values,cells*sizeof(double));
        argand_release(allocator,scratch.values,cells*sizeof(double),ARGAND_ALIGNMENT(double));
    }
    return result;
}

ArgandResult argand_surface_project_meshes(const ArgandSurfaceView *view, const ArgandPanelMesh *meshes, size_t count,
                                           ArgandMeshDepth *depth)
{
    return run(view,meshes,count,draw_mesh_item,depth,false,0);
}

ArgandResult argand_paint_project_meshes(ArgandPaintContext *paint, const ArgandPanelMesh *meshes, size_t count,
                                         ArgandMeshDepth *depth)
{
    return paint ? run(paint->surface,meshes,count,draw_mesh_item,depth,true,paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}

/* ---- Splat panels ---- */

static ArgandResult splat_place(const ArgandPanelSplat *s, double x, double y, bool neighbour, ArgandSplatPoint *out,
                                bool *visible)
{
    *out = (ArgandSplatPoint){.position={0,0},.depth=1,.opacity=1};
    *visible = true;
    const ArgandResult result = s->place(s->place_context,(ArgandPoint){x,y},neighbour,out,visible);
    if (result != ARGAND_RESULT_OK) return result;
    if (*visible && (!isfinite(out->position.x) || !isfinite(out->position.y) || !isfinite(out->depth) ||
                     !isfinite(out->opacity) || fabs(out->position.x) > 1e9 || fabs(out->position.y) > 1e9))
        *visible = false;
    return ARGAND_RESULT_OK;
}

static ArgandResult splat_cell(const MeshTarget *target, const ArgandPanelSplat *s, ArgandSplatPass pass, ArgandCellRect clip,
                               int64_t x, int64_t y, ArgandCellPoint texel, const ArgandSplatPoint *point)
{
    if (x < clip.origin.x || y < clip.origin.y || x >= right(clip) || y >= bottom(clip)) return ARGAND_RESULT_OK;
    const ArgandCellPoint local = {(int32_t)x,(int32_t)y};
    double weight;
    ArgandResult result = argand_surface_coverage(target->view,local,&weight);
    if (result != ARGAND_RESULT_OK || !(weight > 0)) return result;
    const ArgandCellPoint from = {s->region.origin.x+texel.x,s->region.origin.y+texel.y};
    const ArgandCellPoint at = {target->origin.x+local.x,target->origin.y+local.y};
    ArgandSplatFragment f = {.pass=pass,.position=local,.texel=texel,.depth=point->depth,.opacity=point->opacity,
                             .source=cell_at(s->source,from),.destination=cell_at(target->stage,at)};
    /* The stock shade is the mesh's: source-over at the clamped opacity. */
    const ArgandMeshFragment m = {.position=local,.depth=point->depth,.opacity=point->opacity,.texel=texel,
                                  .region_size=s->region.size,.destination=f.destination,
                                  .source=pass == ARGAND_SPLAT_BACKGROUND ?
                                  (ArgandShadeCell){.style={.background=f.source.style.background}} :
                                  (ArgandShadeCell){.glyph=f.source.glyph,.columns=f.source.columns,.style={.foreground=f.source.style.foreground,.background={0}}}};
    ArgandShadeCell out = f.destination;
    bool keep = true;
    result = stock_shade(&m,&out,&keep);
    if (result != ARGAND_RESULT_OK) return result;
    if (pass == ARGAND_SPLAT_GLYPH && !f.source.glyph.count) keep = false;
    if (s->shade) {
        out = keep ? out : f.destination;
        keep = true;
        result = s->shade(s->shade_context,&f,&out,&keep);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!keep) return ARGAND_RESULT_OK;
    FrameCarry carried;
    result = carried_by(target,s->source,from,at,&out,&f.source,&f.destination,&carried);
    if (result == ARGAND_RESULT_OK) result = write_cell(target,local,&out,carried,target->forced ? target->forced_owner : s->owner);
    if (result == ARGAND_RESULT_OK && target->depth && pass == ARGAND_SPLAT_BACKGROUND)
        target->depth->values[(size_t)y*target->bounds.columns+(size_t)x] = point->depth;
    return result;
}

static ArgandResult draw_splat(const MeshTarget *target, const ArgandPanelSplat *s)
{
    if (!s->source || !s->place) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!region_fits(s->source,s->region)) return ARGAND_RESULT_OUT_OF_RANGE;
    argand_frame_watch_read(s->source);
    const ArgandCellRect clip = intersect(target->clip,s->viewport);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    const double max_w = s->max_extent.columns ? s->max_extent.columns : 1;
    const double max_h = s->max_extent.rows ? s->max_extent.rows : 1;
    for (int pass = 0; pass < 2; ++pass)
        for (uint32_t yy = 0; yy < s->region.size.rows; ++yy)
            for (uint32_t xx = 0; xx < s->region.size.columns; ++xx) {
                ArgandSplatPoint p;
                bool visible;
                ArgandResult result = splat_place(s,xx+.5,yy+.5,false,&p,&visible);
                if (result != ARGAND_RESULT_OK) return result;
                if (!visible) continue;
                const ArgandCellPoint texel = {(int32_t)xx,(int32_t)yy};
                if (pass) {
                    const ArgandFrame *source = s->source;
                    const ArgandCellPoint from = {s->region.origin.x+texel.x,s->region.origin.y+texel.y};
                    if (source->cells[argand_frame_index(source,from)].columns == 2) {
                        /* A wide glyph is drawn where its second cell lands beside its first, or past that. */
                        ArgandSplatPoint second;
                        if (xx+1 >= s->region.size.columns || floor(p.position.x)+1 >= (double)right(clip)) continue;
                        result = splat_place(s,xx+1.5,yy+.5,false,&second,&visible);
                        if (result != ARGAND_RESULT_OK) return result;
                        if (!visible || floor(second.position.y) != floor(p.position.y) ||
                            floor(second.position.x) < floor(p.position.x)+1) continue;
                    }
                    result = splat_cell(target,s,ARGAND_SPLAT_GLYPH,clip,(int64_t)floor(p.position.x),
                                        (int64_t)floor(p.position.y),texel,&p);
                    if (result != ARGAND_RESULT_OK) return result;
                    continue;
                }
                ArgandSplatPoint n;
                bool next;
                result = splat_place(s,xx+1.5,yy+1.5,true,&n,&next);
                if (result != ARGAND_RESULT_OK) return result;
                double sx = 1, sy = 1;
                if (next) {
                    sx = fmin(max_w,fabs(n.position.x-p.position.x));
                    sy = fmin(max_h,fabs(n.position.y-p.position.y));
                }
                const double px = p.position.x, py = p.position.y;
                const int64_t y0 = (int64_t)floor(py-sy/2+1e-7), x0 = (int64_t)floor(px-sx/2+1e-7);
                const int64_t y1 = (int64_t)fmax((double)y0,-floor(-(py+sy/2-1e-7))-1);
                const int64_t x1 = (int64_t)fmax((double)x0,-floor(-(px+sx/2-1e-7))-1);
                for (int64_t ry = y0; ry <= y1; ++ry)
                    for (int64_t rx = x0; rx <= x1; ++rx) {
                        result = splat_cell(target,s,ARGAND_SPLAT_BACKGROUND,clip,rx,ry,texel,&p);
                        if (result != ARGAND_RESULT_OK) return result;
                    }
            }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_splat_item(const MeshTarget *target, const void *items, size_t index)
{
    return draw_splat(target,&((const ArgandPanelSplat *)items)[index]);
}

ArgandResult argand_surface_splat_panels(const ArgandSurfaceView *view, const ArgandPanelSplat *splats, size_t count,
                                         ArgandMeshDepth *depth)
{
    return run(view,splats,count,draw_splat_item,depth,false,0);
}

ArgandResult argand_paint_splat_panels(ArgandPaintContext *paint, const ArgandPanelSplat *splats, size_t count,
                                       ArgandMeshDepth *depth)
{
    return paint ? run(paint->surface,splats,count,draw_splat_item,depth,true,paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}
