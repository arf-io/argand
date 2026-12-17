#include <argand/model_view.h>

#include "canvas_internal.h"
#include "component_internal.h"
#include "model_view_internal.h"
#include "model_shapes_internal.h"
#include "spatial_mesh_internal.h"
#include "spatial_internal.h"

#include <string.h>
#include "argand_math.h"

typedef struct ModelView {
    ArgandPainterUser user;        /* First: in the tree's list, for a scene whose painter changes. */
    ArgandAllocator allocator;
    ArgandModelViewOptions options;
    ArgandVec3 center;             /* Bounds of the posed mesh. */
    double radius;
    ArgandVec3 *edges;             /* Six points per face, for the wire modes; the vertices, for the point mode. */
    ArgandRgba *edge_colors;       /* Their vertex colors, when the mesh has them. */
    size_t edge_points;
    ArgandModelCamera_ camera;     /* In place of the orbit (argand_model_view_camera_); NULL without one. */
    void *camera_user;
    ArgandTimeUs camera_until;
    ArgandTimeUs held;             /* Time at which reduced motion froze that camera. */
    ArgandMotionPolicy motion;
    ArgandSpatialRaster *raster;   /* The last painted frame, kept for hits. */
    /* What that frame was drawn from, when nothing outside the options
     * could have changed it. A paint that would draw the same again (a
     * still camera under a tree that repaints for other reasons) reuses it. */
    bool keyed;
    ArgandCellSize key_samples;
    ArgandSpatialCamera key_camera;
    ArgandSpatialProjection key_projection;
    ArgandOwnerToken key_owner;
    ModelShapes *shapes;           /* The same in the characters of ARGAND_GLYPHS_SHAPES, from a painter of models. */
    bool shaped;                   /* That was the last frame: the raster is made when a hit asks for it. */
} ModelView;

ARGAND_DECLARE_ALIGNMENT(ModelView);
ARGAND_DECLARE_ALIGNMENT(ArgandVec3);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(ArgandSpatialLines);
ARGAND_DECLARE_ALIGNMENT(ArgandSpatialPoints);

ArgandModelViewOptions argand_model_view_options(const ArgandSpatialMesh *mesh)
{
    return (ArgandModelViewOptions){
        .mesh = mesh, .tint = {255,255,255,255}, .azimuth = .7, .elevation = .35,
        .light = {.direction={.35,-.5,-.8},.ambient=.3,.view_space=true}, .sample = {.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_LINEAR}};
}

static bool identity_requested(const ArgandSpatialTransform *transform)
{
    static const ArgandSpatialTransform zero;
    return !memcmp(transform,&zero,sizeof(zero));
}

static ArgandSpatialTransform pose(const ArgandModelViewOptions *options)
{
    return identity_requested(&options->transform) ? argand_spatial_transform_identity() : options->transform;
}

static bool valid_options(const ArgandModelViewOptions *options)
{
    const double pole = 0x1.921fb54442d18p+0;
    return options->mesh && options->draw >= ARGAND_MODEL_FACES && options->draw <= ARGAND_MODEL_POINTS &&
           argand_sampling_valid(options->sample.mode) &&
           argand_average_valid(options->sample.average) &&
           isfinite(options->azimuth) && isfinite(options->elevation) && fabs(options->elevation) <= pole &&
           isfinite(options->distance) && options->distance >= 0 &&
           isfinite(options->field_of_view) && options->field_of_view >= 0 && options->field_of_view < 3 &&
           isfinite(options->turn_per_second) && isfinite(options->point_radius) && options->point_radius >= 0 &&
           (!options->line_count || options->lines) && (!options->point_count || options->points) &&
           options->layers <= 16 && argand_spatial_finite_vec(options->light.direction) &&
           options->light.ambient >= 0 && options->light.ambient <= 1 && argand_model_painter_valid(&options->painter);
}

/* Reject what the raster would refuse on every frame, at set time. */
static ArgandResult valid_inputs(const ArgandModelViewOptions *options)
{
    ArgandResult status = ARGAND_RESULT_OK;
    if (options->custom_camera) {
        ArgandVec3 unused;
        bool visible;
        ArgandSpatialProjected projected;
        status = argand_spatial_camera_to_view(&options->camera,options->camera.position,&unused);
        if (status == ARGAND_RESULT_OK)
            status = argand_spatial_project(&options->projection,(ArgandVec3){0,0,-1},&visible,&projected);
    }
    if (status == ARGAND_RESULT_OK && options->texture) {
        ArgandRgba texel;
        status = argand_image_sample(options->texture,options->texture_sampling,0,0,&texel);
    }
    if (status == ARGAND_RESULT_OK && options->composite) {
        ArgandRgba mixed;
        status = argand_rgba_composite((ArgandRgba){0,0,0,255},(ArgandRgba){255,255,255,128},options->composite,&mixed);
    }
    return status;
}

static void release_geometry(ModelView *view)
{
    argand_release(&view->allocator,view->edges,view->edge_points*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&view->allocator,view->edge_colors,view->edge_points*sizeof(ArgandRgba),ARGAND_ALIGNMENT(ArgandRgba));
    view->edges = NULL;
    view->edge_colors = NULL;
    view->edge_points = 0;
}

/* Bounds of the posed mesh, and the points a wire or point mode draws. */
static ArgandResult prepare(ModelView *view, const ArgandModelViewOptions *options, ModelView *out)
{
    ModelView next = *view;
    next.options = *options;
    next.keyed = false;
    next.camera = NULL;
    next.camera_user = NULL;
    next.edges = NULL;
    next.edge_colors = NULL;
    next.edge_points = 0;
    const ArgandSpatialMesh *mesh = options->mesh;
    const ArgandSpatialTransform transform = pose(options);
    ArgandVec3 low = {0}, high = {0};
    for (size_t i = 0; i < mesh->vertex_count; ++i) {
        ArgandVec3 point;
        const ArgandResult status = argand_spatial_transform_point(&transform,mesh->vertices[i].position,&point);
        if (status != ARGAND_RESULT_OK) return status;
        if (!i) low = high = point;
        low = (ArgandVec3){fmin(low.x,point.x),fmin(low.y,point.y),fmin(low.z,point.z)};
        high = (ArgandVec3){fmax(high.x,point.x),fmax(high.y,point.y),fmax(high.z,point.z)};
    }
    next.center = (ArgandVec3){(low.x+high.x)/2,(low.y+high.y)/2,(low.z+high.z)/2};
    const ArgandVec3 half = {(high.x-low.x)/2,(high.y-low.y)/2,(high.z-low.z)/2};
    next.radius = sqrt(half.x*half.x+half.y*half.y+half.z*half.z);
    if (!isfinite(next.radius)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!(next.radius > 0)) next.radius = 1;
    const bool wire = options->draw == ARGAND_MODEL_WIRE || options->draw == ARGAND_MODEL_FACES_AND_WIRE;
    if (wire && mesh->face_count) {
        if (mesh->face_count > SIZE_MAX/sizeof(ArgandVec3)/6) return ARGAND_RESULT_OUT_OF_RANGE;
        next.edge_points = mesh->face_count*6;
        next.edges = argand_allocate(&view->allocator,next.edge_points*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
        if (mesh->vertex_colors)
            next.edge_colors = argand_allocate(&view->allocator,next.edge_points*sizeof(ArgandRgba),ARGAND_ALIGNMENT(ArgandRgba));
        if (!next.edges || (mesh->vertex_colors && !next.edge_colors)) {
            argand_release(&view->allocator,next.edges,next.edge_points*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
            argand_release(&view->allocator,next.edge_colors,next.edge_points*sizeof(ArgandRgba),ARGAND_ALIGNMENT(ArgandRgba));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        for (size_t f = 0; f < mesh->face_count; ++f)
            for (unsigned j = 0; j < 3; ++j) {
                const uint32_t a = mesh->faces[f].indices[j], b = mesh->faces[f].indices[(j+1)%3];
                next.edges[f*6+j*2] = mesh->vertices[a].position;
                next.edges[f*6+j*2+1] = mesh->vertices[b].position;
                if (next.edge_colors) {
                    next.edge_colors[f*6+j*2] = mesh->vertex_colors[a];
                    next.edge_colors[f*6+j*2+1] = mesh->vertex_colors[b];
                }
            }
    } else if (options->draw == ARGAND_MODEL_POINTS && mesh->vertex_count) {
        next.edges = argand_allocate(&view->allocator,mesh->vertex_count*sizeof(ArgandVec3),ARGAND_ALIGNMENT(ArgandVec3));
        if (!next.edges) return ARGAND_RESULT_ALLOCATION_FAILED;
        next.edge_points = mesh->vertex_count;
        for (size_t i = 0; i < mesh->vertex_count; ++i) next.edges[i] = mesh->vertices[i].position;
    }
    *out = next;
    return ARGAND_RESULT_OK;
}

/* Fill a bounded axis; otherwise take the preferred extent. */
static uint32_t fit_extent(uint32_t value, ArgandExtentRange range)
{
    if (range.bounded) return range.max;
    return value < range.min ? range.min : value;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize wanted = ((const ModelView *)value)->options.preferred;
    *out = (ArgandCellSize){fit_extent(wanted.columns ? wanted.columns : 40,bounds.columns),
                            fit_extent(wanted.rows ? wanted.rows : 20,bounds.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

/* The time at which reduced motion froze the view. A policy changed between
 * two updates reaches a paint first, so both look. */
static void hold(ModelView *view, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    if (motion != ARGAND_MOTION_FULL && view->motion == ARGAND_MOTION_FULL) view->held = now;
    view->motion = motion;
}

static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    ModelView *view = value;
    const ArgandModelViewOptions *options = &view->options;
    hold(view,info.now,info.motion);
    const bool moves = view->camera || (!options->custom_camera && options->turn_per_second);
    if (!moves || info.motion != ARGAND_MOTION_FULL) return ARGAND_RESULT_OK;
    const ArgandTimeUs step = options->frame_us ? options->frame_us : ARGAND_FRAME_US;
    const bool rests = view->camera && info.now > view->camera_until;
    if (!rests && step <= UINT64_MAX-info.now) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now+step};
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static double distance_between(ArgandVec3 a, ArgandVec3 b)
{
    const double x = a.x-b.x, y = a.y-b.y, z = a.z-b.z;
    return sqrt(x*x+y*y+z*z);
}

/* The camera and projection for one frame of a given sample extent. */
static ArgandResult frame_view(const ModelView *view, ArgandCellSize samples, ArgandTimeUs now, ArgandMotionPolicy motion,
                               ArgandSpatialCamera *camera, ArgandSpatialProjection *projection)
{
    const ArgandModelViewOptions *options = &view->options;
    if (options->custom_camera) {
        *camera = options->camera;
        *projection = options->projection;
        return ARGAND_RESULT_OK;
    }
    const double aspect = samples.rows ? (double)samples.columns/samples.rows : 1;
    const double field = options->field_of_view > 0 ? options->field_of_view : .7;
    const double slope = argand_tan(field/2), narrow = aspect < 1 ? aspect : 1;
    const double radius = view->radius;
    double distance, near_depth;
    ArgandResult status;
    if (view->camera) {
        status = view->camera(view->camera_user,motion == ARGAND_MOTION_FULL ? now : view->held,camera);
        if (status != ARGAND_RESULT_OK) return status;
        distance = distance_between(camera->position,view->center);
        near_depth = radius*.001;
    } else {
        distance = options->distance;
        if (!(distance > 0))
            distance = options->orthographic ? radius*3 : radius/argand_sin(argand_atan(slope*narrow))*1.04;
        double azimuth = options->azimuth;
        if (motion == ARGAND_MOTION_FULL) azimuth += options->turn_per_second*((double)now/1e6);
        status = argand_spatial_camera_orbit(view->center,distance,fmod(azimuth,6.283185307179586),
                                             options->elevation,camera);
        if (status != ARGAND_RESULT_OK) return status;
        near_depth = distance > radius*1.5 ? distance-radius*1.5 : distance*.01;
    }
    if (options->orthographic) {
        const double half = radius*1.04/narrow;
        *projection = (ArgandSpatialProjection){.kind=ARGAND_SPATIAL_ORTHOGRAPHIC,.half_width=half*aspect,.half_height=half,
                                                .near_depth=near_depth,.far_depth=distance+radius*1.5};
    } else {
        *projection = (ArgandSpatialProjection){.kind=ARGAND_SPATIAL_PERSPECTIVE,.half_width=slope*aspect,.half_height=slope,
                                                .near_depth=near_depth,.far_depth=distance+radius*1.5};
    }
    return ARGAND_RESULT_OK;
}

static bool same_vec(ArgandVec3 a, ArgandVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

static bool same_view(const ModelView *view, ArgandCellSize samples, const ArgandSpatialCamera *camera,
                      const ArgandSpatialProjection *projection, ArgandOwnerToken owner)
{
    const ArgandSpatialCamera *c = &view->key_camera;
    const ArgandSpatialProjection *p = &view->key_projection;
    return view->key_samples.columns == samples.columns && view->key_samples.rows == samples.rows &&
        view->key_owner == owner && same_vec(c->position,camera->position) && same_vec(c->right,camera->right) &&
        same_vec(c->up,camera->up) && same_vec(c->backward,camera->backward) && c->tolerance == camera->tolerance &&
        p->kind == projection->kind && p->half_width == projection->half_width && p->half_height == projection->half_height &&
        p->near_depth == projection->near_depth && p->far_depth == projection->far_depth;
}

/* Draw the model as exactly as can be, into view->raster. */
static ArgandResult rasterize(ModelView *view, ArgandCellSize samples, const ArgandSpatialCamera *camera, const ArgandSpatialProjection *projection,
                              ArgandOwnerToken owner)
{
    const ArgandModelViewOptions *options = &view->options;
    ArgandSpatialRasterOptions raster = {
        .camera = camera, .projection = *projection, .samples = samples, .background = options->background,
        .light = options->light, .layers = options->layers, .composite = options->composite,
        .shade = options->shade, .shade_user = options->shade_user};
    ArgandResult status = ARGAND_RESULT_OK;
    const ArgandSpatialTransform transform = pose(options);
    const ArgandRgba tint = options->tint.alpha ? options->tint : (ArgandRgba){255,255,255,255};
    const ArgandRgba wire = options->wire.alpha ? options->wire : tint;
    const ArgandSpatialMeshInstance instance = {
        .mesh = options->mesh, .transform = &transform, .object_id = 1, .owner = owner,
        .tint = tint, .texture = options->texture, .sampling = options->texture_sampling};
    enum { EXTRA = 1 };
    const double bias = view->radius*.004;
    ArgandSpatialLines edges = {.points = view->edges, .count = view->edge_points, .color = wire,
        .colors = options->wire.alpha ? NULL : view->edge_colors,
        .depth_bias = options->draw == ARGAND_MODEL_FACES_AND_WIRE ? bias : 0, .transform = &transform,
        .object_id = 1, .owner = owner};
    ArgandSpatialPoints vertices = {.color = wire, .radius = options->point_radius, .transform = &transform,
        .object_id = 1, .owner = owner};
    ArgandSpatialLines *lines = NULL;
    ArgandSpatialPoints *points = NULL;
    const ArgandSpatialMesh *mesh = options->mesh;
    const bool wired = options->draw == ARGAND_MODEL_WIRE || options->draw == ARGAND_MODEL_FACES_AND_WIRE;
    const bool dotted = options->draw == ARGAND_MODEL_POINTS;
    const size_t line_count = options->line_count+(wired ? EXTRA : 0);
    const size_t point_count = options->point_count+(dotted ? EXTRA : 0);
    if (line_count) {
        lines = argand_allocate(&view->allocator,line_count*sizeof(*lines),ARGAND_ALIGNMENT(ArgandSpatialLines));
        if (!lines) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (options->line_count) memcpy(lines,options->lines,options->line_count*sizeof(*lines));
        if (wired) lines[options->line_count] = edges;
    }
    if (point_count) {
        points = argand_allocate(&view->allocator,point_count*sizeof(*points),ARGAND_ALIGNMENT(ArgandSpatialPoints));
        if (!points) status = ARGAND_RESULT_ALLOCATION_FAILED;
        else {
            if (options->point_count) memcpy(points,options->points,options->point_count*sizeof(*points));
            if (dotted) {
                vertices.points = view->edges;
                vertices.count = view->edge_points;
                vertices.colors = options->wire.alpha ? NULL : mesh->vertex_colors;
                points[options->point_count] = vertices;
            }
        }
    }
    raster.lines = lines;
    raster.line_count = line_count;
    raster.points = points;
    raster.point_count = point_count;
    const bool faces = options->draw == ARGAND_MODEL_FACES || options->draw == ARGAND_MODEL_FACES_AND_WIRE;
    if (status == ARGAND_RESULT_OK)
        status = argand_spatial_rasterize(view->allocator.allocate ? &view->allocator : NULL,&raster,&instance,
                                          faces ? 1 : 0,&view->raster);
    argand_release(&view->allocator,points,point_count*sizeof(*points),ARGAND_ALIGNMENT(ArgandSpatialPoints));
    argand_release(&view->allocator,lines,line_count*sizeof(*lines),ARGAND_ALIGNMENT(ArgandSpatialLines));
    return status;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    /* The view is never defined const; paint refreshes its hit cache. */
    ModelView *view = (ModelView *)(uintptr_t)value;
    const ArgandModelViewOptions *options = &view->options;
    ArgandSpatialRaster *kept = view->keyed ? view->raster : NULL;
    if (!kept) argand_spatial_raster_destroy(view->raster);
    view->raster = NULL;
    view->keyed = false;
    view->shaped = false;
    if (!assigned.columns || !assigned.rows) { argand_spatial_raster_destroy(kept); return ARGAND_RESULT_OK; }
    if (assigned.columns > UINT32_MAX/2 || assigned.rows > UINT32_MAX/4) { argand_spatial_raster_destroy(kept); return ARGAND_RESULT_OUT_OF_RANGE; }
    const ArgandCellSize samples = {assigned.columns*2,assigned.rows*4};
    ArgandSpatialCamera camera;
    ArgandSpatialProjection projection;
    hold(view,argand_paint_time(context),argand_paint_motion(context));
    ArgandResult status = frame_view(view,samples,argand_paint_time(context),argand_paint_motion(context),&camera,&projection);
    if (status != ARGAND_RESULT_OK) { argand_spatial_raster_destroy(kept); return status; }
    /* A callback, a texture or caller-owned line and point sets can change
     * without the options changing, so those frames are always drawn. */
    const bool stable = !options->shade && !options->texture && !options->line_count && !options->point_count;
    const ArgandGlyphStyle mode = argand_styled_sample(argand_paint_glyph_style(context),options->sample).mode;
    const bool shaped = argand_sampling_shaped(mode) && argand_model_shapes_draws(options);
    if (kept && stable && !shaped && same_view(view,samples,&camera,&projection,context->owner)) {
        view->raster = kept;
        view->keyed = true;
        return argand_spatial_raster_paint_with(view->raster,context,(ArgandCellPoint){0,0},options->sample);
    }
    argand_spatial_raster_destroy(kept);
    if (shaped) {
        const ArgandSpatialTransform transform = pose(options);
        if (!view->shapes) status = argand_model_shapes_create(&view->allocator,&view->shapes);
        if (status == ARGAND_RESULT_OK) status = argand_model_shapes_paint(view->shapes,options,&transform,&camera,&projection,context,assigned,mode);
        view->shaped = status == ARGAND_RESULT_OK;
    } else {
        status = rasterize(view,samples,&camera,&projection,context->owner);
        view->keyed = status == ARGAND_RESULT_OK && stable;
        if (status == ARGAND_RESULT_OK) status = argand_spatial_raster_paint_with(view->raster,context,(ArgandCellPoint){0,0},options->sample);
    }
    if (status == ARGAND_RESULT_OK) {
        view->key_samples = samples;
        view->key_camera = camera;
        view->key_projection = projection;
        view->key_owner = context->owner;
    }
    return status;
}

static void dispose(void *value)
{
    ModelView *view = value;
    const ArgandAllocator allocator = view->allocator;
    argand_spatial_raster_destroy(view->raster);
    argand_model_shapes_destroy(view->shapes);
    if (view->user.link) {
        *view->user.link = view->user.next;
        if (view->user.next) view->user.next->link = view->user.link;
    }
    release_geometry(view);
    argand_release(&allocator,view,sizeof(*view),ARGAND_ALIGNMENT(ModelView));
}

static void change_painter(ArgandPainterUser *user, const ArgandShaderPainter *painter)
{
    ModelView *view = (ModelView *)user;
    argand_model_shapes_forget(view->shapes);
    view->options.painter = painter ? *painter : (ArgandShaderPainter){0};
}

static const ArgandComponentOps model_ops = {.measure=measure,.layout=layout,.update=update,.paint=paint,.event=NULL,.dispose=dispose};

ArgandResult argand_model_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandModelViewOptions *options, ArgandNodeId *out)
{
    if (!tree || !out || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!valid_options(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult inputs = valid_inputs(options);
    if (inputs != ARGAND_RESULT_OK) return inputs;
    if (!argand_node_null(parent)) {
        const ArgandResult result = argand_node_validate(tree,parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    ModelView *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(ModelView));
    ArgandResult result = state ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (state) {
        *state = (ModelView){.allocator = tree->allocator,.motion = ARGAND_MOTION_FULL};
        result = prepare(state,options,state);
        if (result != ARGAND_RESULT_OK) argand_release(&tree->allocator,state,sizeof(*state),ARGAND_ALIGNMENT(ModelView));
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&model_ops,state,mount,&node);
    if (result == ARGAND_RESULT_OK) {
        *out = node;
        state->user = (ArgandPainterUser){.next = tree->painter_users, .link = &tree->painter_users, .change = change_painter};
        if (state->user.next) state->user.next->link = &state->user.next;
        tree->painter_users = &state->user;
    } else {
        tree->busy = true;
        dispose(state);
        tree->busy = false;
    }
    return result;
}

static ArgandResult model_node(const ArgandTree *tree, ArgandNodeId node, ArgandNode **out)
{
    const ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->ops.paint != paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = mount;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_model_view_set(ArgandTree *tree, ArgandNodeId node, const ArgandModelViewOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandNode *mount;
    ArgandResult result = model_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    if (!valid_options(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    result = valid_inputs(options);
    if (result != ARGAND_RESULT_OK) return result;
    ModelView *state = mount->state, next;
    tree->busy = true;
    result = prepare(state,options,&next);
    if (result == ARGAND_RESULT_OK) {
        release_geometry(state);
        *state = next;
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    mount->updated = false; /* A new turn rate reschedules on the next tick. */
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_model_view_camera_(ArgandTree *tree, ArgandNodeId node, ArgandModelCamera_ camera, void *user, ArgandTimeUs until)
{
    if (!tree || !camera) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandNode *mount;
    const ArgandResult result = model_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    ModelView *state = mount->state;
    if (state->options.custom_camera) return ARGAND_RESULT_INVALID_ARGUMENT;
    state->camera = camera;
    state->camera_user = user;
    state->camera_until = until;
    mount->updated = false;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_model_view_hit(const ArgandTree *tree, ArgandNodeId node, ArgandCellPoint cell, bool *found,
                                   ArgandSpatialCellHit *out)
{
    if (!tree || !found || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandNode *mount;
    const ArgandResult result = model_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    ModelView *state = mount->state;
    if (state->shaped && !state->raster) {
        /* Only a hit needs to know which triangle is where. */
        const ArgandResult drawn = rasterize(state,state->key_samples,&state->key_camera,&state->key_projection,state->key_owner);
        if (drawn != ARGAND_RESULT_OK) return drawn;
    }
    const ArgandCellSize size = argand_spatial_raster_cell_size(state->raster);
    if (!state->raster || cell.x < 0 || cell.y < 0 || (uint32_t)cell.x >= size.columns ||
        (uint32_t)cell.y >= size.rows) {
        *found = false;
        return ARGAND_RESULT_OK;
    }
    return argand_spatial_raster_cell_hit(state->raster,cell,found,out);
}
