#include <argand/fingers.h>
#include <argand/model_view.h>

#include "canvas_internal.h"
#include "color_internal.h"
#include "component_internal.h"
#include "event_internal.h"
#include "model_view_internal.h"
#include "model_shapes_internal.h"
#include "model_mirror_internal.h"
#include "pins_internal.h"
#include "spatial_mesh_internal.h"
#include "spatial_internal.h"

#include <string.h>
#include "argand_math.h"
#include "reading_internal.h"

#define POLE 0x1.921fb54442d18p+0
#define NEAREST 8.
#define ALL_GESTURES (ARGAND_MODEL_GESTURE_TURN|ARGAND_MODEL_GESTURE_ZOOM|ARGAND_MODEL_GESTURE_RETURN|ARGAND_MODEL_GESTURE_MOUSE)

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
    uint64_t set;                  /* How often its options were replaced. */
    ArgandModelOrbit orbit;        /* By hand. */
    ArgandFingers fingers;
    const ArgandTree *tree;        /* Where it is mounted, to find what it reflects. */
    ArgandNodeId node;
    ModelMirror *mirror;           /* NULL until it first reflects something. */
    uint64_t key_mirror;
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
    return options->mesh && options->draw >= ARGAND_MODEL_FACES && options->draw <= ARGAND_MODEL_POINTS &&
           argand_sampling_valid(options->sample.mode) &&
           argand_average_valid(options->sample.average) &&
           isfinite(options->azimuth) && isfinite(options->elevation) && fabs(options->elevation) <= POLE && options->gestures <= ALL_GESTURES &&
           isfinite(options->distance) && options->distance >= 0 &&
           isfinite(options->field_of_view) && options->field_of_view >= 0 && options->field_of_view < 3 &&
           isfinite(options->turn_per_second) && isfinite(options->point_radius) && options->point_radius >= 0 &&
           (!options->line_count || options->lines) && (!options->point_count || options->points) &&
           options->layers <= 16 && argand_spatial_finite_vec(options->light.direction) &&
           options->light.ambient >= 0 && options->light.ambient <= 1 && argand_model_painter_valid(&options->painter) &&
           options->mirror.strength >= 0 && options->mirror.strength <= 1;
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

/* A backdrop that is named is there and has lights. */
static ArgandResult valid_mirror(const ArgandTree *tree, const ArgandModelViewOptions *options)
{
    const ArgandNodeId node = options->mirror.backdrop;
    if (argand_node_null(node)) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_node_validate(tree,node);
    return result != ARGAND_RESULT_OK || tree->nodes[node.slot].lights ? result : ARGAND_RESULT_INVALID_ARGUMENT;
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

/* The node whose lights it reflects, or NULL. */
static const ArgandNode *reflected(const ModelView *view, ArgandNodeId *id)
{
    const ArgandTree *tree = view->tree;
    const ArgandModelMirror *mirror = &view->options.mirror;
    if (!(mirror->strength > 0) || !tree) return NULL;
    if (!argand_node_null(mirror->backdrop)) {
        *id = mirror->backdrop;
        return argand_node_validate(tree,*id) == ARGAND_RESULT_OK && tree->nodes[id->slot].lights ? &tree->nodes[id->slot] : NULL;
    }
    for (uint32_t at = view->node.slot; at != ARGAND_NO_SLOT; at = tree->nodes[at].parent)
        for (uint32_t other = tree->nodes[at].previous; other != ARGAND_NO_SLOT; other = tree->nodes[other].previous)
            if (tree->nodes[other].lights) {
                *id = (ArgandNodeId){.tree = view->node.tree, .slot = other, .generation = tree->nodes[other].generation};
                return &tree->nodes[other];
            }
    return NULL;
}

static bool turned_by_hand(const ModelView *view)
{
    return view->options.gestures && !view->options.custom_camera && !view->camera;
}

static ArgandFingersOptions hears(const ModelView *view)
{
    const uint32_t gestures = view->options.gestures;
    const bool turn = gestures & ARGAND_MODEL_GESTURE_TURN;
    return (ArgandFingersOptions){.no_pan=!turn,.no_turn=!turn,.no_pinch=!(gestures & ARGAND_MODEL_GESTURE_ZOOM),
                                  .no_long_press=!(gestures & ARGAND_MODEL_GESTURE_RETURN),.no_swipe=true,
                                  .mouse=(gestures & ARGAND_MODEL_GESTURE_MOUSE) != 0};
}

static double within(double value, double low, double high) { return value < low ? low : value > high ? high : value; }

/* The front of the model goes with the hand: x columns to the right, y rows down. True when that changed the orbit. */
static bool turn(ModelView *view, const ArgandFingersReport *did, double x, double y, uint32_t columns)
{
    const ArgandModelOrbit before = view->orbit;
    ArgandModelOrbit *orbit = &view->orbit;
    const double step = 2*POLE/(columns ? columns : 1);
    orbit->azimuth = remainder(orbit->azimuth-x*step-did->turn,4*POLE);
    orbit->elevation = within(view->options.elevation+orbit->elevation+2*y*step,-POLE,POLE)-view->options.elevation;
    orbit->zoom = within(orbit->zoom*did->pinch,1/NEAREST,NEAREST);
    if (did->long_press) *orbit = (ArgandModelOrbit){.zoom=1};
    return orbit->azimuth != before.azimuth || orbit->elevation != before.elevation || orbit->zoom != before.zoom;
}

static ArgandResult event(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ModelView *view = value;
    if (context->phase != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (!turned_by_hand(view)) {
        view->fingers = (ArgandFingers){0};
        return ARGAND_RESULT_OK;
    }
    const ArgandFingersOptions options = hears(view);
    const ArgandFingers before = view->fingers;
    ArgandFingersReport did;
    const ArgandResult result = argand_fingers_event(&view->fingers,&options,event,&did);
    if (result != ARGAND_RESULT_OK) return result;
    if (view->fingers.count > before.count) {
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->consume = true;
    }
    double x = did.pan_x, y = did.pan_y;
    if (before.count == 1 && view->fingers.count == 1 && !options.no_pan) {
        x = view->fingers.finger[0].x-before.finger[0].x;
        y = view->fingers.finger[0].y-before.finger[0].y;
    }
    const ArgandPlacement *place = argand_tree_placement(context->tree,context->source);
    if (turn(view,&did,x,y,place ? place->surface.bounds.size.columns : 0)) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->next = did.next;
    return ARGAND_RESULT_OK;
}

static ArgandResult animate(ModelView *view, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const ArgandModelViewOptions *options = &view->options;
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

static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    ModelView *view = value;
    hold(view,info.now,info.motion);
    const ArgandResult result = animate(view,info,reply);
    if (result != ARGAND_RESULT_OK || !view->fingers.count || !turned_by_hand(view)) return result;
    const ArgandFingersOptions options = hears(view);
    ArgandFingersReport did;
    const ArgandResult told = argand_fingers_tick(&view->fingers,&options,info.now,&did);
    if (told != ARGAND_RESULT_OK) return told;
    if (turn(view,&did,0,0,0)) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (did.next.scheduled && (!reply->next.scheduled || did.next.at < reply->next.at)) reply->next = did.next;
    return ARGAND_RESULT_OK;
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
        if (!options->orthographic) distance /= view->orbit.zoom;
        double azimuth = options->azimuth+view->orbit.azimuth;
        if (motion == ARGAND_MOTION_FULL) azimuth += options->turn_per_second*((double)now/1e6);
        status = argand_spatial_camera_orbit(view->center,distance,fmod(azimuth,6.283185307179586),
                                             within(options->elevation+view->orbit.elevation,-POLE,POLE),camera);
        if (status != ARGAND_RESULT_OK) return status;
        near_depth = distance > radius*1.5 ? distance-radius*1.5 : distance*.01;
    }
    if (options->orthographic) {
        const double half = radius*1.04/narrow/(view->camera ? 1 : view->orbit.zoom);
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

/* What a surface shows, seen through argand_spatial_rasterize, which gives it the color without the light: the light is put
 * on it here, as there, for the caller's shade callback, and the reflection over what that made of it. */
typedef struct MirrorShade { const ArgandModelViewOptions *options; const ModelMirror *mirror; const ArgandSpatialCamera *camera; } MirrorShade;

static uint8_t dimmed(uint8_t channel, double level) { return argand_srgb_encode_byte(argand_srgb_decode_byte(channel)*level); }

static ArgandResult shade_mirror(void *user, const ArgandSpatialFragment *fragment, ArgandRgba *color)
{
    const MirrorShade *shade = user;
    const ArgandModelViewOptions *options = shade->options;
    const ArgandRgba base = fragment->color;
    ArgandSpatialFragment seen = *fragment;
    if (fragment->kind == ARGAND_SPATIAL_TRIANGLE) {
        ArgandVec3 light = options->light.direction;
        const ArgandSpatialCamera *c = shade->camera;
        if (!options->light.view_space)
            light = (ArgandVec3){light.x*c->right.x+light.y*c->right.y+light.z*c->right.z, light.x*c->up.x+light.y*c->up.y+light.z*c->up.z,
                                 light.x*c->backward.x+light.y*c->backward.y+light.z*c->backward.z};
        const double length = sqrt(light.x*light.x+light.y*light.y+light.z*light.z);
        if (length > 0) {
            const double cosine = -(fragment->normal.x*light.x+fragment->normal.y*light.y+fragment->normal.z*light.z)/length;
            const double level = options->light.ambient+(1-options->light.ambient)*(cosine > 0 ? cosine : 0);
            seen.color = (ArgandRgba){dimmed(base.red,level),dimmed(base.green,level),dimmed(base.blue,level),base.alpha};
        }
    }
    *color = seen.color;
    if (options->shade) {
        const ArgandResult status = options->shade(options->shade_user,&seen,color);
        if (status != ARGAND_RESULT_OK) return status;
    }
    if (fragment->kind == ARGAND_SPATIAL_TRIANGLE && color->alpha)
        *color = argand_model_mirror_color(shade->mirror,fragment->view,fragment->normal,base,*color);
    return ARGAND_RESULT_OK;
}

/* Edges and vertices have no surface of their own: each of their points gets the color of the face it belongs to, or of the
 * faces that meet there. One color for each of view->edges. */
static ArgandResult mirror_edges(const ModelView *view, const ModelMirror *mirror, const ArgandSpatialCamera *camera, ArgandRgba ink,
                                 const ArgandRgba *inks, ArgandRgba *out)
{
    const ArgandSpatialMesh *mesh = view->options.mesh;
    const ArgandSpatialTransform transform = pose(&view->options);
    const bool dotted = view->options.draw == ARGAND_MODEL_POINTS;
    const size_t normals = dotted ? mesh->vertex_count : mesh->face_count, count = mesh->vertex_count+normals;
    ArgandVec3 *at = argand_allocate(&view->allocator,count*sizeof(*at),ARGAND_ALIGNMENT(ArgandVec3));
    if (!at) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandVec3 *normal = at+mesh->vertex_count;
    ArgandResult status = ARGAND_RESULT_OK;
    for (size_t i = 0; i < mesh->vertex_count && status == ARGAND_RESULT_OK; ++i) {
        status = argand_spatial_transform_point(&transform,mesh->vertices[i].position,&at[i]);
        if (status == ARGAND_RESULT_OK) status = argand_spatial_camera_to_view(camera,at[i],&at[i]);
    }
    if (status == ARGAND_RESULT_OK) {
        argand_model_normals(mesh,at,dotted ? NULL : normal,dotted ? normal : NULL);
        for (size_t i = 0; i < view->edge_points; ++i) {
            const size_t vertex = dotted ? i : mesh->faces[i/6].indices[(i%6/2+i%2)%3];
            const ArgandRgba color = inks ? inks[i] : ink;
            out[i] = argand_model_mirror_color(mirror,at[vertex],normal[dotted ? i : i/6],color,color);
        }
    }
    argand_release(&view->allocator,at,count*sizeof(*at),ARGAND_ALIGNMENT(ArgandVec3));
    return status;
}

/* Draw the model as exactly as can be, into view->raster. */
static ArgandResult rasterize(ModelView *view, ArgandCellSize samples, const ArgandSpatialCamera *camera, const ArgandSpatialProjection *projection,
                              ArgandOwnerToken owner, const ModelMirror *mirror)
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
    MirrorShade mirrored = {options,mirror,camera};
    ArgandRgba *thrown = NULL;     /* The edges' and vertices' colors in the mirror. */
    if (mirror) {
        raster.light = (ArgandSpatialLight){0};
        raster.shade = shade_mirror;
        raster.shade_user = &mirrored;
        if (view->edge_points) {
            thrown = argand_allocate(&view->allocator,view->edge_points*sizeof(*thrown),ARGAND_ALIGNMENT(ArgandRgba));
            if (!thrown) return ARGAND_RESULT_ALLOCATION_FAILED;
            const ArgandRgba *inks = options->wire.alpha ? NULL : options->draw == ARGAND_MODEL_POINTS ? mesh->vertex_colors : view->edge_colors;
            status = mirror_edges(view,mirror,camera,wire,inks,thrown);
            if (status != ARGAND_RESULT_OK) goto end;
            edges.colors = thrown;
        }
    }
    if (line_count) {
        lines = argand_allocate(&view->allocator,line_count*sizeof(*lines),ARGAND_ALIGNMENT(ArgandSpatialLines));
        if (!lines) { status = ARGAND_RESULT_ALLOCATION_FAILED; goto end; }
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
                vertices.colors = thrown ? thrown : options->wire.alpha ? NULL : mesh->vertex_colors;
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
end:
    argand_release(&view->allocator,thrown,view->edge_points*sizeof(*thrown),ARGAND_ALIGNMENT(ArgandRgba));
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
    ArgandNodeId id;
    const ArgandNode *behind = status == ARGAND_RESULT_OK ? reflected(view,&id) : NULL;
    const ArgandPlacement *place = behind ? argand_paint_placement(context,id) : NULL;
    const ModelMirror *mirror = NULL;
    if (place) {
        const SeenLights lights = {.size = place->surface.bounds.size,.now = argand_paint_time(context),.motion = argand_paint_motion(context)};
        if (lights.size.columns && lights.size.rows) {
            status = argand_model_mirror_look(&view->mirror,&view->allocator,options,&camera,&projection,behind,lights);
            mirror = view->mirror;
        }
    }
    const uint64_t stamp = argand_model_mirror_stamp(mirror);
    if (status != ARGAND_RESULT_OK) { argand_spatial_raster_destroy(kept); return status; }
    /* A callback, a texture or caller-owned line and point sets can change
     * without the options changing, so those frames are always drawn. */
    const bool stable = !options->shade && !options->texture && !options->line_count && !options->point_count;
    const ArgandGlyphStyle mode = argand_styled_sample(argand_paint_glyph_style(context),options->sample).mode;
    const bool shaped = argand_sampling_shaped(mode) && argand_model_shapes_draws(options);
    if (kept && stable && !shaped && view->key_mirror == stamp && same_view(view,samples,&camera,&projection,context->owner)) {
        view->raster = kept;
        view->keyed = true;
        return argand_spatial_raster_paint_with(view->raster,context,(ArgandCellPoint){0,0},options->sample);
    }
    argand_spatial_raster_destroy(kept);
    if (shaped) {
        const ArgandSpatialTransform transform = pose(options);
        if (!view->shapes) status = argand_model_shapes_create(&view->allocator,&view->shapes);
        if (status == ARGAND_RESULT_OK) status = argand_model_shapes_paint(view->shapes,options,&transform,&camera,&projection,context,assigned,mode,mirror);
        view->shaped = status == ARGAND_RESULT_OK;
    } else {
        status = rasterize(view,samples,&camera,&projection,context->owner,mirror);
        view->keyed = status == ARGAND_RESULT_OK && stable;
        if (status == ARGAND_RESULT_OK) status = argand_spatial_raster_paint_with(view->raster,context,(ArgandCellPoint){0,0},options->sample);
    }
    if (status == ARGAND_RESULT_OK) {
        view->key_samples = samples;
        view->key_camera = camera;
        view->key_projection = projection;
        view->key_owner = context->owner;
        view->key_mirror = stamp;
    }
    return status;
}

/* Whether a face lies between a point and the eye: at `eye`, or, for parallel rays, in that direction without end. What
 * is within `slack` of the point is the surface that the point is on. */
static bool face_between(const ModelView *view, ArgandVec3 p, ArgandVec3 eye, bool parallel, double slack)
{
    const ArgandModelViewOptions *options = &view->options;
    const ArgandSpatialMesh *mesh = options->mesh;
    if (options->draw == ARGAND_MODEL_WIRE || options->draw == ARGAND_MODEL_POINTS || (options->tint.alpha && options->tint.alpha < 255))
        return false;
    const ArgandSpatialTransform transform = pose(options);
    const ArgandVec3 d = parallel ? eye : (ArgandVec3){eye.x-p.x,eye.y-p.y,eye.z-p.z};
    const double length = sqrt(d.x*d.x+d.y*d.y+d.z*d.z), least = length > 0 ? slack/length : 1;
    for (size_t i = 0; i < mesh->face_count; ++i) {
        const ArgandSpatialFace *face = &mesh->faces[i];
        if (mesh->face_colors && mesh->face_colors[i].alpha < 255) continue;
        ArgandVec3 v[3];
        bool open = false;
        for (unsigned k = 0; k < 3; ++k) {
            open = open || (mesh->vertex_colors && mesh->vertex_colors[face->indices[k]].alpha < 255);
            open = open || argand_spatial_transform_point(&transform,mesh->vertices[face->indices[k]].position,&v[k]) != ARGAND_RESULT_OK;
        }
        if (open) continue;
        const ArgandVec3 a = {v[1].x-v[0].x,v[1].y-v[0].y,v[1].z-v[0].z}, b = {v[2].x-v[0].x,v[2].y-v[0].y,v[2].z-v[0].z};
        const ArgandVec3 s = {p.x-v[0].x,p.y-v[0].y,p.z-v[0].z};
        const ArgandVec3 h = {d.y*b.z-d.z*b.y,d.z*b.x-d.x*b.z,d.x*b.y-d.y*b.x};
        const double turn = a.x*h.x+a.y*h.y+a.z*h.z;
        if (turn == 0) continue;
        const double u = (s.x*h.x+s.y*h.y+s.z*h.z)/turn;
        const ArgandVec3 q = {s.y*a.z-s.z*a.y,s.z*a.x-s.x*a.z,s.x*a.y-s.y*a.x};
        const double w = (d.x*q.x+d.y*q.y+d.z*q.z)/turn, along = (b.x*q.x+b.y*q.y+b.z*q.z)/turn;
        if (u >= 0 && w >= 0 && u+w <= 1 && along > least && (parallel || along < 1)) return true;
    }
    return false;
}

/* Where the picture about to be painted shows the pins' points (PinSpots). */
static ArgandResult spots(const void *value, ArgandCellSize assigned, ArgandTimeUs now, ArgandMotionPolicy motion,
                          const ArgandPin *const *pins, PinSpot *const *out, size_t count)
{
    const ModelView *view = value;
    if (!assigned.columns || !assigned.rows || assigned.columns > UINT32_MAX/2 || assigned.rows > UINT32_MAX/4) return ARGAND_RESULT_OK;
    ArgandSpatialCamera camera;
    ArgandSpatialProjection projection;
    ModelView held = *view;        /* The paint that follows will hold it at the same time. */
    hold(&held,now,motion);
    const ArgandResult framed = frame_view(&held,(ArgandCellSize){assigned.columns*2,assigned.rows*4},now,motion,&camera,&projection);
    if (framed != ARGAND_RESULT_OK) return framed;
    const ArgandSpatialTransform transform = pose(&view->options);
    const bool parallel = projection.kind == ARGAND_SPATIAL_ORTHOGRAPHIC;
    const ArgandVec3 eye = parallel ? camera.backward : camera.position;
    for (size_t i = 0; i < count; ++i) {
        PinSpot *spot = out[i];
        spot->state = PIN_SPOT_NONE;
        if (pins[i]->node) continue;
        ArgandVec3 point = pins[i]->point, seen;
        ArgandSpatialProjected on;
        bool visible;
        ArgandResult status = pins[i]->world ? ARGAND_RESULT_OK : argand_spatial_transform_point(&transform,point,&point);
        if (status == ARGAND_RESULT_OK) status = argand_spatial_camera_to_view(&camera,point,&seen);
        if (status == ARGAND_RESULT_OK) status = argand_spatial_project(&projection,seen,&visible,&on);
        if (status != ARGAND_RESULT_OK) return status;
        spot->state = PIN_SPOT_OUTSIDE;
        if (!visible) continue;
        const double x = floor((on.screen.x+1)*assigned.columns/2), y = floor((1-on.screen.y)*assigned.rows/2);
        spot->at = (ArgandCellRect){{(int32_t)fmin(x,assigned.columns-1.),(int32_t)fmin(y,assigned.rows-1.)},{1,1}};
        spot->depth = on.depth;
        if (!spot->behind.known || spot->behind.set != view->set || spot->behind.parallel != parallel ||
            !same_vec(spot->behind.point,point) || !same_vec(spot->behind.eye,eye)) {
            spot->behind.hidden = face_between(view,point,eye,parallel,view->radius*.01);
            spot->behind.known = true;
            spot->behind.set = view->set;
            spot->behind.parallel = parallel;
            spot->behind.point = point;
            spot->behind.eye = eye;
        }
        spot->state = spot->behind.hidden ? PIN_SPOT_BEHIND : PIN_SPOT_SEEN;
    }
    return ARGAND_RESULT_OK;
}

static void dispose(void *value)
{
    ModelView *view = value;
    const ArgandAllocator allocator = view->allocator;
    argand_spatial_raster_destroy(view->raster);
    argand_model_shapes_destroy(view->shapes);
    argand_model_mirror_destroy(view->mirror);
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

static const ArgandComponentOps model_ops = {.measure=measure,.layout=layout,.update=update,.paint=paint,.event=event,.dispose=dispose};

ArgandResult argand_model_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                     const ArgandModelViewOptions *options, ArgandNodeId *out)
{
    if (!tree || !out || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!valid_options(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult inputs = valid_inputs(options);
    if (inputs != ARGAND_RESULT_OK) return inputs;
    const ArgandResult mirrored = valid_mirror(tree,options);
    if (mirrored != ARGAND_RESULT_OK) return mirrored;
    if (!argand_node_null(parent)) {
        const ArgandResult result = argand_node_validate(tree,parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    ModelView *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(ModelView));
    ArgandResult result = state ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (state) {
        *state = (ModelView){.allocator = tree->allocator,.motion = ARGAND_MOTION_FULL,.orbit.zoom = 1};
        result = prepare(state,options,state);
        if (result != ARGAND_RESULT_OK) argand_release(&tree->allocator,state,sizeof(*state),ARGAND_ALIGNMENT(ModelView));
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&model_ops,state,mount,&node);
    if (result == ARGAND_RESULT_OK) {
        *out = node;
        state->tree = tree;
        state->node = node;
        tree->nodes[node.slot].spots = spots;
        argand_tree_describes(tree,node,argand_reading_drawing);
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
    if (result == ARGAND_RESULT_OK) result = valid_mirror(tree,options);
    if (result != ARGAND_RESULT_OK) return result;
    ModelView *state = mount->state, next;
    tree->busy = true;
    result = prepare(state,options,&next);
    if (result == ARGAND_RESULT_OK) {
        const uint64_t set = state->set+1;
        release_geometry(state);
        *state = next;
        state->set = set;
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    mount->updated = false; /* A new turn rate reschedules on the next tick. */
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_model_view_orbit(const ArgandTree *tree, ArgandNodeId node, ArgandModelOrbit *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandNode *mount;
    const ArgandResult result = model_node(tree,node,&mount);
    if (result == ARGAND_RESULT_OK) *out = ((const ModelView *)mount->state)->orbit;
    return result;
}

ArgandResult argand_model_view_set_orbit(ArgandTree *tree, ArgandNodeId node, const ArgandModelOrbit *orbit)
{
    if (!tree || !orbit || !isfinite(orbit->azimuth) || !isfinite(orbit->elevation) || !(orbit->zoom >= 1/NEAREST && orbit->zoom <= NEAREST))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandNode *mount;
    const ArgandResult result = model_node(tree,node,&mount);
    if (result != ARGAND_RESULT_OK) return result;
    ((ModelView *)mount->state)->orbit = *orbit;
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
        const ArgandResult drawn = rasterize(state,state->key_samples,&state->key_camera,&state->key_projection,state->key_owner,NULL);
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
