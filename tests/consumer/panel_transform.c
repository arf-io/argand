#include <argand/component.h>
#include <argand/panel_transform.h>

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"%s:%d: %s\n",__func__,__LINE__,#test); exit(EXIT_FAILURE); \
} } while (0)
#define OK(expr) CHECK((expr) == ARGAND_RESULT_OK)
#define P(x,y) ((ArgandCellPoint){(x),(y)})
#define SIZE(w,h) ((ArgandCellSize){(w),(h)})
#define RECT(x,y,w,h) ((ArgandCellRect){P(x,y),SIZE(w,h)})
#define BYTES(s) ((ArgandByteView){(s),sizeof(s)-1})

static const ArgandCellStyle white = {.foreground={255,255,255,255},.background={0,0,0,0}};
static const ArgandPanelPose identity = {.scale={1,1},.opacity=1};
static const char astronaut[] = "👩‍🚀";
static const char accent[] = "e\xcc\x81";

static ArgandFrame *frame(const ArgandAllocator *allocator, ArgandCellSize size, ArgandSurfaceView *root)
{
    ArgandFrame *out;
    OK(argand_frame_create(allocator,size,&out));
    if (root) OK(argand_surface_root(out,root));
    return out;
}

static ArgandCellView cell(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView out;
    OK(argand_frame_cell(frame,P(x,y),&out));
    return out;
}

static ArgandCellBackground background_at(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellBackground out;
    OK(argand_frame_background(frame,P(x,y),&out));
    return out;
}

static void glyph(const ArgandFrame *frame, int32_t x, int32_t y, const char *expected)
{
    const ArgandCellView actual = cell(frame,x,y);
    CHECK(actual.glyph.count == strlen(expected));
    CHECK(!actual.glyph.count || !memcmp(actual.glyph.data,expected,actual.glyph.count));
}

static ArgandPanelLayer layer(const ArgandFrame *source, ArgandCellRect region, ArgandCellRect viewport)
{
    return (ArgandPanelLayer){.source=source,.region=region,.viewport=viewport,
        .pose=identity,.owners=ARGAND_SURFACE_OWNERS_SHARED};
}

static void pose_clock(void)
{
    ArgandPanelPose pose = {.anchor={2,3},.offset={-3,4},.scale={2,.5},.turns=.25,.opacity=.5};
    ArgandPoint projected;
    OK(argand_panel_project_point(&pose,(ArgandPoint){3,5},&projected));
    CHECK(projected.x == -2 && projected.y == 9);
    pose = (ArgandPanelPose){.anchor={1,0},.offset={-.5,0},.scale={0x1p53,1},.opacity=1};
    OK(argand_panel_project_point(&pose,pose.anchor,&projected));
    CHECK(projected.x == .5 && projected.y == 0);
    pose = identity;
    pose.anchor = (ArgandPoint){DBL_MAX,DBL_MAX};
    OK(argand_panel_project_point(&pose,(ArgandPoint){.5,2.5},&projected));
    CHECK(projected.x == .5 && projected.y == 2.5);
    pose.scale.x = -DBL_MAX;
    CHECK(argand_panel_project_point(&pose,(ArgandPoint){.5,2.5},&projected) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(projected.x == .5 && projected.y == 2.5);
    pose.scale = (ArgandPoint){DBL_MAX,-DBL_MAX};
    OK(argand_panel_project_point(&pose,pose.anchor,&projected));
    CHECK(projected.x == DBL_MAX && projected.y == DBL_MAX);
    pose = identity;
    for (int sign = -1; sign <= 1; sign += 2) {
        pose.offset.x = sign*0x1p969;
        const ArgandPoint saved = projected;
        CHECK(argand_panel_project_point(&pose,(ArgandPoint){sign*DBL_MAX,0},&projected) ==
              ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(projected.x == saved.x && projected.y == saved.y);
        OK(argand_panel_project_point(&pose,(ArgandPoint){sign*nextafter(DBL_MAX,0),0},&projected));
    }
    pose = identity;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int side = -1; side <= 1; ++side) {
            pose.anchor.x = -side*0x1p-107;
            pose.offset.x = -pose.anchor.x;
            pose.scale.x = sign*0x1p-1022;
            OK(argand_panel_project_point(&pose,(ArgandPoint){0x1p-53,.5},&projected));
            CHECK(projected.x == (side > 0 ? sign*0x1p-1074 : 0) && projected.y == .5);
        }
    }

    ArgandPanelTransition transition = {.from=identity,.to=identity,.delay_us=9,.duration_us=10,.easing=ARGAND_LINEAR};
    transition.from.scale = (ArgandPoint){0,0};
    transition.from.opacity = 0;
    transition.to.offset = (ArgandPoint){8,4};
    transition.to.turns = 1.5;
    OK(argand_panel_pose_at(&transition,14,ARGAND_MOTION_FULL,&pose));
    CHECK(pose.offset.x == 4 && pose.offset.y == 2 && pose.turns == .75 &&
          pose.scale.x == .5 && pose.opacity == .5);
    OK(argand_panel_pose_at(&transition,0,ARGAND_MOTION_REDUCED,&pose));
    CHECK(pose.opacity == 1 && pose.offset.x == 8 && pose.turns == 1.5);
    transition.duration_us = UINT64_MAX-9;
    transition.easing = ARGAND_STEP_END;
    OK(argand_panel_pose_at(&transition,UINT64_MAX-1,ARGAND_MOTION_FULL,&pose));
    CHECK(pose.scale.x == 0 && pose.opacity == 0);
    OK(argand_panel_pose_at(&transition,UINT64_MAX,ARGAND_MOTION_FULL,&pose));
    CHECK(pose.scale.x == 1 && pose.opacity == 1);
    ++transition.duration_us;
    CHECK(argand_panel_pose_at(&transition,UINT64_MAX,ARGAND_MOTION_FULL,&pose) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(pose.scale.x == 1 && pose.opacity == 1);
    puts("anchored anisotropic rotation, explicit progress, reduced motion and full-width clock endpoints");
}

static void affine_cancellation(void)
{
    ArgandFrame *source = frame(NULL,SIZE(2,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(1,0),BYTES("X"),1,white,7));
    ArgandPanelLayer projected = layer(source,RECT(0,0,2,1),RECT(0,0,1,1));
    projected.pose = (ArgandPanelPose){.anchor={.5,0x1p53},.offset={-0x1p53,-0x1p53},
                                       .scale={1,1},.turns=.25,.opacity=1};
    ArgandPoint location;
    OK(argand_panel_project_point(&projected.pose,(ArgandPoint){1,0},&location));
    CHECK(location.x == .5 && location.y == .5);
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"X");
    CHECK(cell(destination,0,0).owner == 7);
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("large anchor and translation cancellation preserve exact glyph and half-cell placement");
}

static void inverse_cell_boundary(void)
{
    ArgandFrame *source = frame(NULL,SIZE(2,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    OK(argand_frame_set_glyph(source,P(1,0),BYTES("B"),1,white,2));
    ArgandPanelLayer projected = layer(source,RECT(0,0,2,1),RECT(0,0,1,1));
    projected.pose.offset.x = -nextafter(.5,0);
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"A");
    projected.pose.offset.x = -.5;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"B");

    projected.region.size.columns = 1;
    OK(argand_frame_clear_glyph(destination,P(0,0)));
    projected.pose.offset.x = -nextafter(.5,0);
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"A");
    OK(argand_frame_clear_glyph(destination,P(0,0)));
    projected.pose.offset.x = -.5;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"");

    projected.pose.offset.x = nextafter(.5,1);
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"");
    projected.pose.offset.x = .5;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"A");
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("inverse rounding preserves the correct side of half-open source cell and crop boundaries");
}

static ArgandResult tile(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    const double boundary = *(const double *)context;
    const double column = floor(sample->source.x);
    CHECK(column == boundary || column == boundary-1);
    pixel->source.x = column-2*floor(column/2)+.5;
    return ARGAND_RESULT_OK;
}

static void wrapped_boundaries(void)
{
    ArgandFrame *source = frame(NULL,SIZE(2,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    OK(argand_frame_set_glyph(source,P(1,0),BYTES("B"),1,white,2));
    ArgandPanelLayer projected = layer(source,RECT(0,0,2,1),RECT(0,0,1,1));
    projected.pose.scale.x = -1;
    projected.remap = tile;
    double boundary;
    projected.remap_context = &boundary;
    const double boundaries[] = {-0x1p32,-1,0,1,0x1p32};
    const double offsets[] = {nextafter(.5,0),.5,nextafter(.5,1)};
    for (size_t i = 0; i < sizeof(boundaries)/sizeof(boundaries[0]); ++i) {
        boundary = boundaries[i];
        projected.pose.anchor.x = boundary/2;
        for (size_t j = 0; j < sizeof(offsets)/sizeof(offsets[0]); ++j) {
            projected.pose.offset.x = offsets[j];
            OK(argand_surface_project_panels(&root,&projected,1));
            const double expected = j == 0 ? boundary-1 : boundary;
            const bool odd = expected-2*floor(expected/2) != 0;
            glyph(destination,0,0,odd ? "B" : "A");
            CHECK(cell(destination,0,0).owner == (odd ? 2 : 1));
        }
    }
    boundary = -4503599627370490.0;
    projected.pose.anchor.x = 0x1.4p+44;
    projected.pose.scale.x = -0x1.6666666666666p+0;
    projected.pose.offset.x = -0x1.696666666665dp+52;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"A");

    boundary = 0x1.8000000000006p+52;
    projected.pose.anchor.x = 0x1.8000000000003p+52;
    projected.pose.scale.x = 0x1.5555555555556p-3;
    projected.pose.offset.x = -projected.pose.anchor.x;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"B");
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("tiled remaps preserve signed boundaries inside and outside the frame coordinate range");
}

static ArgandResult check_anchor(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    (void)pixel;
    const ArgandPoint *anchor = context;
    CHECK(sample->source.x == anchor->x && sample->source.y == anchor->y);
    return ARGAND_RESULT_OK;
}

static void inverse_anchor(void)
{
    ArgandFrame *source = frame(NULL,SIZE(2,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    OK(argand_frame_set_glyph(source,P(1,0),BYTES("B"),1,white,2));
    ArgandPanelLayer projected = layer(source,RECT(0,0,2,1),RECT(0,0,1,1));
    projected.pose.anchor = (ArgandPoint){1,.5};
    projected.pose.offset.x = -.5;
    projected.pose.scale = (ArgandPoint){.75,1.25};
    projected.remap = check_anchor;
    projected.remap_context = &projected.pose.anchor;
    for (unsigned i = 0; i < 64; ++i) {
        projected.pose.turns = i/64.0;
        ArgandPoint center;
        OK(argand_panel_project_point(&projected.pose,projected.pose.anchor,&center));
        CHECK(center.x == .5 && center.y == .5);
        OK(argand_frame_clear_glyph(destination,P(0,0)));
        OK(argand_surface_project_panels(&root,&projected,1));
        glyph(destination,0,0,"B");
        CHECK(cell(destination,0,0).owner == 2);
    }
    projected.pose.anchor = (ArgandPoint){.75,.25};
    projected.pose.offset = (ArgandPoint){-.25,.25};
    projected.pose.scale = (ArgandPoint){.1,-.2};
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"A");

    projected.pose.anchor = (ArgandPoint){1.5,0};
    projected.pose.offset = (ArgandPoint){-1,0};
    projected.pose.turns = 0;
    projected.pose.scale.y = 1;
    const ArgandPoint along_x_anchor = {1.5,.5};
    projected.remap_context = (void *)&along_x_anchor;
    const double tiny = nextafter(0,1);
    const double scales[] = {1,-1,DBL_MIN,-DBL_MIN,tiny,-tiny,2*tiny,3*tiny,4*tiny};
    for (size_t i = 0; i < sizeof(scales)/sizeof(*scales); ++i) {
        projected.pose.scale.x = scales[i];
        OK(argand_surface_project_panels(&root,&projected,1));
        glyph(destination,0,0,"B");
    }
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("forward and inverse projection agree at the anchor across a full turn and subnormal scales");
}

static void diagonal_boundaries(void)
{
    ArgandFrame *source = frame(NULL,SIZE(1,2),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    OK(argand_frame_set_glyph(source,P(0,1),BYTES("B"),1,white,2));
    ArgandPanelLayer projected = layer(source,RECT(0,0,1,2),RECT(0,0,1,1));
    projected.pose.anchor = (ArgandPoint){0,1};
    projected.pose.scale.y = -1;
    const ArgandPoint offsets[] = {{0,-1},{1,-1},{1,0},{0,0}};
    for (size_t i = 0; i < sizeof(offsets)/sizeof(offsets[0]); ++i) {
        projected.pose.offset = offsets[i];
        projected.pose.turns = (2*i+1)/8.0;
        OK(argand_surface_project_panels(&root,&projected,1));
        glyph(destination,0,0,"B");
        CHECK(cell(destination,0,0).owner == 2);
    }
    projected.pose.turns = .125;
    projected.pose.offset = (ArgandPoint){0,-1-0x1p-44};
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"A");
    projected.pose.offset.y = -1+0x1p-44;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"B");
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("all four exact diagonals and adjacent samples select their correct source cells");
}

static void inverse_rotation_scale(void)
{
    ArgandFrame *source = frame(NULL,SIZE(2,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    OK(argand_frame_set_glyph(source,P(1,0),BYTES("B"),1,white,2));
    ArgandPanelLayer projected = layer(source,RECT(0,0,2,1),RECT(0,0,1,1));
    projected.pose.turns = .125;
    const double diagonal = sqrt(.5);
    const double scales[] = {nextafter(diagonal,0),diagonal,nextafter(diagonal,1)};
    for (size_t i = 0; i < sizeof(scales)/sizeof(scales[0]); ++i) {
        projected.pose.scale.x = scales[i];
        OK(argand_surface_project_panels(&root,&projected,1));
        glyph(destination,0,0,i == 0 ? "B" : "A");
        CHECK(cell(destination,0,0).owner == (i == 0 ? 2 : 1));
    }
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("inverse rotation uses the same scaled matrix as forward projection");
}

static ArgandResult select_cell(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    size_t *calls = context;
    CHECK(isfinite(sample->source.x));
    ++*calls;
    pixel->source.x = .5;
    return ARGAND_RESULT_OK;
}

static void finite_boundaries(void)
{
    ArgandFrame *source = frame(NULL,SIZE(1,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    ArgandPanelLayer projected = layer(source,RECT(0,0,1,1),RECT(0,0,1,1));
    size_t calls = 0;
    projected.remap = select_cell;
    projected.remap_context = &calls;
    for (int sign = -1; sign <= 1; sign += 2) {
        projected.pose.scale.x = sign*0x1p-970;
        projected.pose.anchor.x = sign*DBL_MAX;
        projected.pose.offset.x = -projected.pose.anchor.x;
        OK(argand_frame_set_glyph(destination,P(0,0),BYTES("X"),1,white,9));
        const ArgandCellView before = cell(destination,0,0);
        CHECK(argand_surface_project_panels(&root,&projected,1) == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(!calls && cell(destination,0,0).owner == 9 &&
              cell(destination,0,0).glyph.data == before.glyph.data);

        projected.pose.anchor.x = sign*nextafter(DBL_MAX,0);
        projected.pose.offset.x = -projected.pose.anchor.x;
        OK(argand_surface_project_panels(&root,&projected,1));
        CHECK(calls == 1 && cell(destination,0,0).owner == 1);
        calls = 0;
    }
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("unrounded coordinates outside the finite range fail before callbacks or publication");
}

#if defined(FE_UPWARD) && defined(FE_DOWNWARD) && defined(FE_TOWARDZERO) && !defined(__wasm__)
typedef struct GeometryEnvironment { int mode, flags; } GeometryEnvironment;

static ArgandResult observe_environment(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    const GeometryEnvironment *expected = context;
    CHECK(fegetround() == expected->mode && fetestexcept(FE_ALL_EXCEPT) == expected->flags);
    CHECK(sample->source.x < 1);
    pixel->source.x = .5;
    return ARGAND_RESULT_OK;
}

static void rounding_environment(void)
{
    fenv_t original;
    CHECK(fegetenv(&original) == 0);
    ArgandFrame *source = frame(NULL,SIZE(1,1),NULL);
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    ArgandPanelLayer projected = layer(source,RECT(0,0,1,1),RECT(0,0,1,1));
    const int modes[] = {FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO};
    const double offsets[] = {0x1p-54,0x1p-53,0x1.8p-53};
    const double expected[] = {1,1,0x1.0000000000001p0};
    const double just_inside = -nextafter(.5,0);
    projected.remap = observe_environment;
    GeometryEnvironment environment;
    projected.remap_context = &environment;
    for (size_t i = 0; i < sizeof(modes)/sizeof(modes[0]); ++i) {
        CHECK(fesetround(modes[i]) == 0);
        CHECK(feclearexcept(FE_ALL_EXCEPT) == 0 && feraiseexcept(FE_DIVBYZERO) == 0);
        environment = (GeometryEnvironment){modes[i],fetestexcept(FE_ALL_EXCEPT)};
        for (size_t j = 0; j < sizeof(offsets)/sizeof(offsets[0]); ++j) {
            projected.pose.offset.x = offsets[j];
            ArgandPoint point;
            OK(argand_panel_project_point(&projected.pose,(ArgandPoint){1,.5},&point));
            CHECK(point.x == expected[j] && point.y == .5 && fegetround() == environment.mode);
            CHECK(fetestexcept(FE_ALL_EXCEPT) == environment.flags);
        }
        ArgandPanelTransition transition = {.from=identity,.to=identity,.duration_us=2};
        transition.from.offset.x = 1;
        transition.to.offset.x = expected[2];
        OK(argand_panel_pose_at(&transition,1,ARGAND_MOTION_FULL,&projected.pose));
        CHECK(projected.pose.offset.x == 1 && fegetround() == environment.mode);
        CHECK(fetestexcept(FE_ALL_EXCEPT) == environment.flags);
        projected.pose.offset.x = just_inside;
        OK(argand_surface_project_panels(&root,&projected,1));
        glyph(destination,0,0,"A");
        CHECK(fegetround() == environment.mode);
    }
    CHECK(fesetenv(&original) == 0);
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("geometry uses nearest rounding and preserves the caller environment before callbacks");
}

typedef struct CompositeEnvironment {
    GeometryEnvironment saved;
    size_t samples, resolutions;
    bool refuse;
} CompositeEnvironment;

static ArgandResult composite_sample(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    (void)sample;
    (void)pixel;
    CompositeEnvironment *state = context;
    CHECK(fegetround() == state->saved.mode && fetestexcept(FE_ALL_EXCEPT) == state->saved.flags);
    ++state->samples;
    return state->refuse && state->samples == 2 ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_OK;
}

static ArgandResult composite_owner(void *context, ArgandOwnerToken source, ArgandOwnerToken *out)
{
    CompositeEnvironment *state = context;
    CHECK(fegetround() == state->saved.mode && fetestexcept(FE_ALL_EXCEPT) == state->saved.flags);
    ++state->resolutions;
    *out = source+100;
    return ARGAND_RESULT_OK;
}

static void compositing_environment(void)
{
    fenv_t original;
    CHECK(fegetenv(&original) == 0);
    ArgandFrame *source = frame(NULL,SIZE(1,2),NULL);
    ArgandSurfaceView root, child;
    ArgandFrame *destination = frame(NULL,SIZE(1,2),&root);
    const ArgandCellStyle ink = {.foreground={190,30,78,169},.background={6,110,220,199}};
    for (int32_t y = 0; y < 2; ++y) {
        OK(argand_frame_set_glyph(source,P(0,y),BYTES("A"),1,ink,1));
        OK(argand_frame_set_glyph(destination,P(0,y),BYTES("X"),1,white,9));
    }
    const uint8_t alpha[] = {128,43};
    const ArgandSurfaceMask mask = {.kind=ARGAND_SHAPE_ALPHA,.bounds=RECT(0,0,1,2),
                               .alpha=alpha,.stride=1,.count=2};
    OK(argand_surface_child(&root,RECT(0,0,1,2),&mask,&child));
    ArgandPanelLayer projected = layer(source,RECT(0,0,1,2),RECT(0,0,1,2));
    CompositeEnvironment state = {0};
    projected.remap = composite_sample;
    projected.remap_context = &state;
    projected.owners = ARGAND_SURFACE_OWNERS_MAP;
    projected.map_owner = composite_owner;
    projected.owner_context = &state;
    for (size_t attempt = 0; attempt < 2; ++attempt) {
        CHECK(fesetround(FE_DOWNWARD) == 0);
        CHECK(feclearexcept(FE_ALL_EXCEPT) == 0 && feraiseexcept(FE_DIVBYZERO) == 0);
        state = (CompositeEnvironment){.saved={FE_DOWNWARD,fetestexcept(FE_ALL_EXCEPT)},
                                       .refuse=attempt == 0};
        projected.mask = attempt == 0 ? &mask : NULL;
        const ArgandCellView prior = cell(destination,0,0);
        const ArgandResult result = argand_surface_project_panels(attempt == 0 ? &root : &child,&projected,1);
        CHECK(fegetround() == state.saved.mode && fetestexcept(FE_ALL_EXCEPT) == state.saved.flags);
        CHECK(state.samples == 2);
        if (attempt == 0) {
            CHECK(result == ARGAND_RESULT_OUT_OF_RANGE && state.resolutions == 2);
            CHECK(cell(destination,0,0).glyph.data == prior.glyph.data);
            glyph(destination,0,0,"X");
        } else {
            OK(result);
            CHECK(state.resolutions == 4 && cell(destination,0,0).owner == 101);
            glyph(destination,0,0,"A");
            glyph(destination,0,1,"A");
        }
    }
    CHECK(fesetenv(&original) == 0);
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("mask weights and blends preserve caller flags across remap and owner callbacks");
}
#endif

#if defined(FE_DFL_DISABLE_DENORMS_ENV) && defined(__APPLE__) && defined(__aarch64__)
static ArgandResult observe_denormal_flags(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    (void)sample;
    (void)pixel;
    const fenv_t *expected = context;
    fenv_t observed;
    CHECK(fegetenv(&observed) == 0);
    CHECK(observed.__fpcr == expected->__fpcr && observed.__fpsr == expected->__fpsr);
    return ARGAND_RESULT_OK;
}

static void denormal_environment(void)
{
    fenv_t original;
    CHECK(fegetenv(&original) == 0);
    ArgandSurfaceView root;
    ArgandFrame *source = frame(NULL,SIZE(2,1),NULL);
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("A"),1,white,1));
    OK(argand_frame_set_glyph(source,P(1,0),BYTES("B"),1,white,2));
    const double tiny = 0x1p-1074;
    volatile double caller_input = tiny, caller_multiplier = 0x1p1023;
    CHECK(fesetenv(FE_DFL_DISABLE_DENORMS_ENV) == 0);
    CHECK(caller_input*caller_multiplier == 0);

    ArgandPanelPose pose = identity;
    pose.scale.x = 0x1p1023;
    ArgandPoint point;
    OK(argand_panel_project_point(&pose,(ArgandPoint){tiny,.5},&point));
    CHECK(point.x == 0x1p-51 && point.y == .5);
    CHECK(caller_input*caller_multiplier == 0);

    ArgandPanelLayer projected = layer(source,RECT(0,0,2,1),RECT(0,0,1,1));
    projected.pose.anchor.x = 1.5;
    projected.pose.offset.x = -1;
    projected.pose.scale.x = tiny;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"B");

    projected.pose.anchor.x = -.5;
    projected.pose.offset.x = tiny;
    projected.pose.scale.x = 2;
    OK(argand_frame_set_glyph(destination,P(0,0),BYTES("T"),1,white,9));
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"T");
    projected.pose.opacity = -tiny;
    CHECK(argand_surface_project_panels(&root,&projected,1) == ARGAND_RESULT_INVALID_ARGUMENT);
    glyph(destination,0,0,"T");
    CHECK(caller_input*caller_multiplier == 0);

    CHECK(fesetenv(FE_DFL_DISABLE_DENORMS_ENV) == 0 && feraiseexcept(FE_DIVBYZERO) == 0);
    fenv_t before, after;
    CHECK(fegetenv(&before) == 0);
    pose.scale.x = .5;
    OK(argand_panel_project_point(&pose,(ArgandPoint){0x1p-1022,.5},&point));
    CHECK(fegetenv(&after) == 0);
    CHECK(before.__fpcr == after.__fpcr && before.__fpsr == after.__fpsr);

    projected.pose = identity;
    projected.pose.anchor.x = -tiny;
    projected.pose.offset.x = .5;
    projected.pose.scale.x = 4;
    projected.remap = observe_denormal_flags;
    projected.remap_context = &before;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"T");
    CHECK(fesetenv(FE_DFL_ENV) == 0);
    CHECK(point.x == 0x1p-1023 && point.y == .5);
    CHECK(fesetenv(&original) == 0);
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("geometry supports gradual underflow and restores the caller's denormal mode");
}
#endif

static ArgandResult mapped(void *context, ArgandOwnerToken source, ArgandOwnerToken *out)
{
    const ArgandOwnerToken stop = *(const ArgandOwnerToken *)context;
    if (source == stop) return ARGAND_RESULT_WRONG_PHASE;
    *out = source+100;
    return ARGAND_RESULT_OK;
}

static void affine_projection(void)
{
    ArgandFrame *source = frame(NULL,SIZE(3,2),NULL);
    const char input[] = "ABCDEF";
    for (int32_t i = 0; i < 6; ++i) {
        OK(argand_frame_set_glyph(source,P(i%3,i/3),(ArgandByteView){input+i,1},1,white,(ArgandOwnerToken)(i+1)));
    }
    ArgandSurfaceView root, child;
    ArgandFrame *destination = frame(NULL,SIZE(8,5),&root);
    OK(argand_surface_child(&root,RECT(1,1,6,4),NULL,&child));
    ArgandPanelLayer projected = layer(source,RECT(0,0,3,2),RECT(1,0,2,3));
    projected.pose.turns = .25;
    projected.pose.offset.x = 2;
    const ArgandOwnerToken stop = 0;
    projected.owners = ARGAND_SURFACE_OWNERS_MAP;
    projected.map_owner = mapped;
    projected.owner_context = (void *)&stop;
    OK(argand_surface_project_panels(&child,&projected,1));
    const char rotated[] = "DAEBFC";
    for (int32_t i = 0; i < 6; ++i) {
        const ArgandCellView actual = cell(destination,2+i%2,1+i/2);
        CHECK(actual.glyph.count == 1 && actual.glyph.data[0] == rotated[i]);
        CHECK(actual.owner == 101+(ArgandOwnerToken)(rotated[i]-'A'));
    }
    glyph(destination,1,1,"");

    projected.viewport = RECT(4,0,3,3);
    projected.pose = identity;
    projected.pose.scale = (ArgandPoint){2,1};
    projected.region = RECT(1,0,2,2);
    OK(argand_surface_project_panels(&child,&projected,1));
    glyph(destination,5,1,"B");
    glyph(destination,6,1,"B");
    glyph(destination,7,1,"");
    glyph(destination,5,2,"E");
    glyph(destination,6,2,"E");

    projected = layer(source,RECT(0,0,3,1),RECT(0,0,3,1));
    projected.pose.scale.x = -1;
    projected.pose.offset.x = 3;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"C");
    glyph(destination,1,0,"B");
    glyph(destination,2,0,"A");
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("quarter-turn raster, anchored scale, reflection, nested clips and mapped owners");
}

/* Two viewport bands slip in opposite directions behind a moving aperture. */
static ArgandResult striped_iris(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    const bool fail_late = *(const bool *)context;
    CHECK(sample->viewport_size.columns == 6 && sample->region_size.columns == 5);
    const double row = sample->destination.y;
    if (fail_late && row > 1) return ARGAND_RESULT_WRONG_PHASE;
    const double time = (double)sample->elapsed_us / 100;
    const double side = row < 1 ? -1 : 1;
    pixel->source.x += side*(1-time);
    const double distance = hypot(sample->destination.x-3,row-1);
    pixel->opacity = distance < 2+time ? (row < 1 ? .5 : 1) : 0;
    return ARGAND_RESULT_OK;
}

static void consumer_effect(void)
{
    ArgandFrame *source = frame(NULL,SIZE(5,2),NULL);
    for (int32_t y = 0; y < 2; ++y) {
        for (int32_t x = 0; x < 5; ++x)
            OK(argand_frame_set_glyph(source,P(x,y),BYTES("x"),1,white,(ArgandOwnerToken)(10+x)));
    }
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(7,3),&root);
    OK(argand_frame_set_glyph(destination,P(6,2),BYTES("!"),1,white,99));
    const ArgandCellView before = cell(destination,6,2);
    ArgandPanelLayer projected = layer(source,RECT(0,0,5,2),RECT(0,0,6,2));
    bool fail_late = true;
    projected.remap = striped_iris;
    projected.remap_context = &fail_late;
    projected.pose.offset = (ArgandPoint){1,0};
    CHECK(argand_surface_project_panels(&root,&projected,1) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(cell(destination,6,2).glyph.data == before.glyph.data);
    glyph(destination,2,0,"");
    fail_late = false;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"");
    CHECK(cell(destination,2,0).owner == 10);
    CHECK(cell(destination,2,0).style.foreground.alpha == 128);
    CHECK(cell(destination,2,1).owner == 12);
    CHECK(cell(destination,2,1).style.foreground.alpha == 255);
    glyph(destination,5,1,"");
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("installed consumer composes a striped iris and rolls back on a later callback row");
}

static ArgandResult cut(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    const int column = *(const int *)context;
    if ((int)sample->destination.x == column) pixel->opacity = 0;
    return ARGAND_RESULT_OK;
}

static ArgandResult dim(void *context, const ArgandPanelSample *sample, ArgandPanelPixel *pixel)
{
    (void)sample;
    pixel->opacity = *(const double *)context;
    return ARGAND_RESULT_OK;
}

static void contribution_threshold(void)
{
    ArgandSurfaceView offscreen, root;
    ArgandFrame *source = frame(NULL,SIZE(1,1),&offscreen);
    ArgandFrame *destination = frame(NULL,SIZE(1,1),&root);
    OK(argand_frame_set_glyph(destination,P(0,0),BYTES("I"),1,white,14));
    ArgandCellStyle faint = white;
    faint.foreground.alpha = 1;
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("N"),1,faint,41));
    OK(argand_surface_fill(&offscreen,RECT(0,0,1,1),(ArgandRgba){32,16,8,1},42));
    ArgandPanelLayer projected = layer(source,RECT(0,0,1,1),RECT(0,0,1,1));
    double procedural = 0x1.5555555555555p-1;
    projected.pose.opacity = .75;
    projected.remap = dim;
    projected.remap_context = &procedural;
    const ArgandCellView before = cell(destination,0,0);
    OK(argand_surface_project_panels(&root,&projected,1));
    CHECK(cell(destination,0,0).glyph.data == before.glyph.data);
    CHECK(background_at(destination,0,0).color.alpha == 0);

    procedural = nextafter(procedural,1);
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"N");
    CHECK(cell(destination,0,0).owner == 41);
    CHECK(background_at(destination,0,0).color.alpha == 1 &&
          background_at(destination,0,0).owner == 42);
    argand_frame_destroy(destination);

    destination = frame(NULL,SIZE(1,1),&root);
    faint.foreground.alpha = 2;
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("N"),1,faint,41));
    OK(argand_surface_fill(&offscreen,RECT(0,0,1,1),(ArgandRgba){32,16,8,2},42));
    projected.pose.opacity = procedural = .5;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"N");
    CHECK(cell(destination,0,0).style.foreground.alpha == 1);
    CHECK(background_at(destination,0,0).color.alpha == 1);
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("separate binary opacity factors preserve the exact half-byte contribution threshold");
}

static void whole_glyph(void)
{
    ArgandSurfaceView source_view;
    ArgandFrame *source = frame(NULL,SIZE(4,2),&source_view);
    const ArgandRgba red = {220,20,10,255}, blue = {20,40,200,255};
    OK(argand_frame_set_glyph(source,P(0,0),BYTES(astronaut),2,white,71));
    OK(argand_frame_set_glyph(source,P(2,0),BYTES(accent),1,white,72));
    OK(argand_surface_fill(&source_view,RECT(0,0,1,1),red,81));
    OK(argand_surface_fill(&source_view,RECT(1,0,1,1),blue,82));
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(NULL,SIZE(4,3),&root);
    ArgandPanelLayer projected = layer(source,RECT(0,0,4,2),RECT(0,0,4,2));
    int masked_column = 1;
    projected.remap = cut;
    projected.remap_context = &masked_column;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,"");
    glyph(destination,1,0,"");
    glyph(destination,2,0,accent);
    CHECK(background_at(destination,0,0).owner == 81);
    CHECK(background_at(destination,1,0).color.alpha == 0);

    projected.remap = NULL;
    const uint8_t opacity[] = {255,128,255,255};
    const ArgandSurfaceMask mask = {.kind=ARGAND_SHAPE_ALPHA,.bounds=RECT(0,0,4,1),.alpha=opacity,.stride=4,.count=4};
    projected.mask = &mask;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,0,0,astronaut);
    const ArgandCellView tail = cell(destination,1,0);
    CHECK(tail.glyph_columns == 2 && tail.lead.x == 0 && tail.owner == 71);
    CHECK(tail.style.foreground.alpha == 128 && background_at(destination,1,0).owner == 82);

    projected.region = RECT(2,0,1,1);
    projected.viewport = RECT(1,0,1,1);
    projected.mask = NULL;
    const ArgandByteView prior = cell(destination,0,0).glyph;
    OK(argand_surface_project_panels(&root,&projected,1));
    CHECK(cell(destination,0,0).glyph.data == prior.data);
    CHECK(cell(destination,1,0).lead.x == 0);

    projected = layer(source,RECT(0,0,1,1),RECT(2,2,2,1));
    projected.pose.scale.x = 2;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,2,2,"");
    CHECK(background_at(destination,2,2).owner == 81);

    projected = layer(source,RECT(0,0,2,2),RECT(0,1,2,2));
    projected.pose.turns = .25;
    projected.pose.offset.x = 2;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,1,1,"");
    argand_frame_destroy(destination);
    destination = frame(NULL,SIZE(3,3),&root);
    projected.viewport = RECT(0,0,3,2);
    projected.pose.scale.y = 1.5;
    projected.pose.offset.x = 2.75;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,1,0,astronaut);
    CHECK(cell(destination,2,0).lead.x == 1);
    argand_frame_destroy(destination);

    destination = frame(NULL,SIZE(4,1),&root);
    projected = layer(source,RECT(0,0,4,1),RECT(0,0,4,1));
    projected.pose.scale.x = -1;
    projected.pose.offset.x = 4;
    OK(argand_surface_project_panels(&root,&projected,1));
    glyph(destination,1,0,accent);
    glyph(destination,2,0,astronaut);
    CHECK(cell(destination,3,0).lead.x == 2);
    CHECK(background_at(destination,2,0).owner == 82 && background_at(destination,3,0).owner == 81);
    argand_frame_destroy(destination);
    argand_frame_destroy(source);
    puts("complete ZWJ and combining glyphs across masks, rotation and cropped footprints");
}

typedef struct AllocationLog { size_t calls, live, refuse; } AllocationLog;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(bytes && alignment);
    if (++log->calls == log->refuse) return NULL;
    void *value = malloc(bytes);
    CHECK(value);
    ++log->live;
    return value;
}

static void release(void *context, void *memory, size_t bytes, size_t alignment)
{
    AllocationLog *log = context;
    CHECK(memory && bytes && alignment && log->live);
    --log->live;
    free(memory);
}

/* Glyphs too long to be held in a cell (9 bytes each), so every copy of one is an allocation that can fail. */
#define LONG_A "A\xcc\x81\xcc\x81\xcc\x81\xcc\x81"
#define LONG_B "B\xcc\x81\xcc\x81\xcc\x81\xcc\x81"

static void transactions(void)
{
    AllocationLog log = {0};
    const ArgandAllocator allocator = {.context=&log,.allocate=allocate,.release=release};
    ArgandSurfaceView root;
    ArgandFrame *destination = frame(&allocator,SIZE(3,3),&root);
    OK(argand_frame_set_glyph(destination,P(0,0),BYTES(LONG_A),1,white,11));
    OK(argand_frame_set_glyph(destination,P(1,0),BYTES(LONG_B),1,white,12));
    ArgandPanelLayer layers[] = {
        layer(destination,RECT(0,0,1,1),RECT(1,0,1,1)),
        layer(destination,RECT(1,0,1,1),RECT(0,0,1,1))
    };
    const ArgandCellView before = cell(destination,0,0);
    const size_t live = log.live;
    layers[1].owners = ARGAND_SURFACE_OWNERS_MAP;
    layers[1].map_owner = mapped;
    ArgandOwnerToken stop = 12;
    layers[1].owner_context = &stop;
    CHECK(argand_surface_project_panels(&root,layers,2) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(cell(destination,0,0).glyph.data == before.glyph.data && log.live == live);
    glyph(destination,1,0,LONG_B);
    layers[1].pose.scale.x = NAN;
    CHECK(argand_surface_project_panels(&root,layers,2) == ARGAND_RESULT_INVALID_ARGUMENT);
    glyph(destination,1,0,LONG_B);
    layers[1].pose = identity;
    stop = 0;
    size_t attempt = 1;
    for (;; ++attempt) {
        log.refuse = log.calls+attempt;
        const ArgandResult result = argand_surface_project_panels(&root,layers,2);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && attempt < 25 && log.live == live);
        CHECK(cell(destination,0,0).glyph.data == before.glyph.data);
        glyph(destination,1,0,LONG_B);
    }
    CHECK(attempt >= 6);
    glyph(destination,0,0,LONG_B);
    glyph(destination,1,0,LONG_A);
    CHECK(cell(destination,0,0).owner == 112 && cell(destination,1,0).owner == 11);
    argand_frame_destroy(destination);
    CHECK(log.live == 0);
    puts("all layers read the pre-call source, with rollback on mapper, pose and allocator errors");
}

typedef struct MountedPanel {
    ArgandPanelLayer layer;
    ArgandPanelTransition transition;
} MountedPanel;

static ArgandResult measure(const void *state, ArgandMeasureContext *ctx, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)ctx;
    *out = SIZE(limits.columns.min,limits.rows.min);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    (void)state;
    (void)ctx;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    MountedPanel *panel = state;
    panel->layer.elapsed_us = info.now;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (info.now < 10) reply->next = (ArgandDeadline){.scheduled=true,.at=10};
    return argand_panel_pose_at(&panel->transition,info.now,info.motion,&panel->layer.pose);
}

static ArgandResult paint(const void *state, ArgandPaintContext *ctx, ArgandCellSize size)
{
    const MountedPanel *panel = state;
    ArgandPanelLayer viewport = panel->layer;
    viewport.viewport.size = size;
    return argand_paint_project_panels(ctx,&viewport,1);
}

static void mounted(void)
{
    ArgandSurfaceView source_view;
    ArgandFrame *source = frame(NULL,SIZE(1,1),&source_view);
    OK(argand_frame_set_glyph(source,P(0,0),BYTES("M"),1,white,17));
    const ArgandRgba background = {0,0,255,255};
    OK(argand_surface_fill(&source_view,RECT(0,0,1,1),background,17));  /* The ground of its own character. */
    MountedPanel panel = {.layer=layer(source,RECT(0,0,1,1),RECT(0,0,5,1)),
                          .transition={.from=identity,.to=identity,.duration_us=10}};
    panel.transition.from.offset.x = 3;
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    ArgandNodeId node;
    const ArgandComponentOps ops = {.measure=measure,.layout=layout,.update=update,.paint=paint};
    OK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,&panel,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&node));
    OK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree,SIZE(5,1)));
    const ArgandFrame *visible = argand_tree_frame(tree);
    glyph(visible,3,0,"M");
    CHECK(cell(visible,3,0).owner == argand_node_owner(node));
    CHECK(background_at(visible,3,0).owner == argand_node_owner(node));
    OK(argand_tree_tick(tree,10,ARGAND_MOTION_REDUCED));
    OK(argand_tree_publish(tree,SIZE(2,1)));
    glyph(argand_tree_frame(tree),0,0,"M");
    CHECK(cell(argand_tree_frame(tree),0,0).owner == argand_node_owner(node));
    argand_tree_destroy(tree);
    argand_frame_destroy(source);
    puts("mounted paint owns transformed glyphs and backgrounds through update and resize");
}

int main(void)
{
    pose_clock();
    affine_cancellation();
    inverse_cell_boundary();
    wrapped_boundaries();
    inverse_anchor();
    diagonal_boundaries();
    inverse_rotation_scale();
    finite_boundaries();
#if defined(FE_UPWARD) && defined(FE_DOWNWARD) && defined(FE_TOWARDZERO) && !defined(__wasm__)
    rounding_environment();
    compositing_environment();
#endif
#if defined(FE_DFL_DISABLE_DENORMS_ENV) && defined(__APPLE__) && defined(__aarch64__)
    denormal_environment();
#endif
    affine_projection();
    consumer_effect();
    contribution_threshold();
    whole_glyph();
    transactions();
    mounted();
    return 0;
}
