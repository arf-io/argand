/* A model that reflects the stars of the backdrop it stands in: where a star is seen, what it follows, and what it
 * leaves alone. */
#include <argand/backdrop.h>
#include <argand/layout.h>
#include <argand/model_view.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"model mirror line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

enum { WIDE = 24, HIGH = 12 };
static const ArgandMountOptions shown = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandCellSize whole = {WIDE,HIGH};

/* ---- one star, a wall and a ball -------------------------------------- */

typedef struct Lone { ArgandVec3 place; } Lone;

static ArgandResult lone(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t index, ArgandStar *out)
{
    const Lone *star = user;
    (void)view; (void)x; (void)y; (void)z; (void)index;
    *out = (ArgandStar){.position=star->place,.luminance=1,.phase=0};
    return ARGAND_RESULT_OK;
}

static ArgandVec3 unit(ArgandVec3 v)
{
    const double length = sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
    return (ArgandVec3){v.x/length,v.y/length,v.z/length};
}

/* Where a star has to be for a surface with this normal to throw it straight at the viewer, who looks along -z: as far
 * from the normal as the viewer is, on its other side. */
static ArgandVec3 thrown(ArgandVec3 normal, double far)
{
    const ArgandVec3 n = unit(normal);
    return (ArgandVec3){far*2*n.z*n.x,far*2*n.z*n.y,far*(2*n.z*n.z-1)};
}

/* A square that fills the view, turned to the normal. */
static ArgandSpatialMesh *wall(ArgandVec3 normal)
{
    const ArgandVec3 n = unit(normal);
    const ArgandSpatialVertex corners[] = {
        {.position={-9,-9,-20+(9*n.x+9*n.y)/n.z}}, {.position={9,-9,-20+(-9*n.x+9*n.y)/n.z}},
        {.position={9,9,-20+(-9*n.x-9*n.y)/n.z}}, {.position={-9,9,-20+(9*n.x-9*n.y)/n.z}}};
    const ArgandSpatialFace faces[] = {{.indices={0,1,2},.primitive_id=1},{.indices={0,2,3},.primitive_id=2}};
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=corners,.vertex_count=4,.faces=faces,.face_count=2,.vertex_colors=NULL,.face_colors=NULL},&mesh));
    return mesh;
}

static ArgandSpatialMesh *ball(void)
{
    enum { ROUND = 72, RINGS = 36 };
    static ArgandSpatialVertex vertices[(RINGS+1)*ROUND];
    static ArgandSpatialFace faces[RINGS*ROUND*2];
    uint32_t count = 0;
    for (uint32_t r = 0; r <= RINGS; ++r) for (uint32_t i = 0; i < ROUND; ++i) {
        const double down = 3.14159265358979*r/RINGS, about = 2*3.14159265358979*i/ROUND;
        vertices[r*ROUND+i] = (ArgandSpatialVertex){.position={sin(down)*sin(about),cos(down),sin(down)*cos(about)}};
        const uint32_t a = r*ROUND+i, b = r*ROUND+(i+1)%ROUND;
        if (r > 0 && r < RINGS) { faces[count] = (ArgandSpatialFace){.indices={a,a+ROUND,b},.primitive_id=count}; ++count; }
        if (r > 0 && r < RINGS-1) { faces[count] = (ArgandSpatialFace){.indices={b,a+ROUND,b+ROUND},.primitive_id=count}; ++count; }
        if (r == 0) { faces[count] = (ArgandSpatialFace){.indices={a,a+ROUND,b+ROUND},.primitive_id=count}; ++count; }
    }
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=vertices,.vertex_count=(RINGS+1)*ROUND,.faces=faces,.face_count=count,.vertex_colors=NULL,.face_colors=NULL},&mesh));
    return mesh;
}

/* ---- the stage: a backdrop, and a model that covers it ----------------- */

typedef struct Stage {
    ArgandTree *tree;
    ArgandNodeId root, sky, node;
    Lone star;
    ArgandBackdropLayer layer;
    ArgandBackdropOptions backdrop;
    ArgandModelViewOptions model;
} Stage;

static ArgandModelViewOptions mirror_of(const ArgandSpatialMesh *mesh, double half)
{
    ArgandModelViewOptions o = {.mesh=mesh,.background={0,0,0,255},.custom_camera=true,
        .camera={.position={0,0,0},.right={1,0,0},.up={0,1,0},.backward={0,0,1}},
        .projection={.kind=ARGAND_SPATIAL_ORTHOGRAPHIC,.half_width=half,.half_height=half,.near_depth=.1,.far_depth=100}};
    o.mirror.strength = 1;
    return o;
}

static void open_stage(Stage *s, const ArgandSpatialMesh *mesh, double half, ArgandVec3 star)
{
    memset(s,0,sizeof *s);
    s->star.place = star;
    s->layer.kind = ARGAND_BACKDROP_LAYER_STARS;
    s->layer.stars = (ArgandStarfield){.source=ARGAND_STARS_LIST,.count=1,.radius=1000,.star=lone,.user=&s->star};
    s->layer.stars.style.color = (ArgandRgba){80,255,120,255};
    s->backdrop = (ArgandBackdropOptions){.layers=&s->layer,.count=1,.view={.background={0,0,0,255}},.repaint_us=0};
    s->model = mirror_of(mesh,half);
    OK(argand_tree_create(NULL,&s->tree));
    const ArgandBoxLayout stack = {.kind=ARGAND_BOX_LAYOUT_STACK,.fallback={.columns={.min=WIDE,.max=WIDE,.bounded=true},.rows={.min=HIGH,.max=HIGH,.bounded=true},.grow_columns=false,.grow_rows=false}};
    OK(argand_box_layout_mount(s->tree,(ArgandNodeId){0},shown,&stack,&s->root));
    OK(argand_backdrop_mount(s->tree,s->root,shown,&s->backdrop,&s->sky));
    OK(argand_model_view_mount(s->tree,s->root,shown,&s->model,&s->node));
}

static void show(Stage *s, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    OK(argand_tree_tick(s->tree,now,motion));
    OK(argand_tree_publish(s->tree,whole));
}

typedef struct Shot { ArgandCellStyle style[WIDE*HIGH]; char glyph[WIDE*HIGH][8]; } Shot;

static Shot shot_of(const Stage *s)
{
    static Shot shot;
    memset(&shot,0,sizeof shot);
    for (int32_t i = 0; i < WIDE*HIGH; ++i) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(s->tree),(ArgandCellPoint){i%WIDE,i/WIDE},&cell));
        CHECK(cell.glyph.count < 8);
        if (cell.glyph.count) memcpy(shot.glyph[i],cell.glyph.data,cell.glyph.count);
        shot.style[i].foreground = cell.style.foreground;
        shot.style[i].background = cell.style.background;
    }
    return shot;
}

static bool same_shot(const Shot *a, const Shot *b) { return !memcmp(a,b,sizeof *a); }

/* How light a cell is, whatever it is drawn with. */
static int light_at(const Shot *shot, int32_t i)
{
    const ArgandRgba front = shot->style[i].foreground, behind = shot->style[i].background;
    const bool inked = shot->glyph[i][0] && shot->glyph[i][0] != ' ';
    const int f = inked ? front.red+front.green+front.blue : 0, b = behind.red+behind.green+behind.blue;
    return f > b ? f : b;
}

static int lightest(const Shot *shot)
{
    int most = 0;
    for (int32_t i = 0; i < WIDE*HIGH; ++i) if (light_at(shot,i) > most) most = light_at(shot,i);
    return most;
}

/* ---- the checks -------------------------------------------------------- */

/* Nothing changes but the time: the star behind the model twinkles, so the model does. */
static void follows_the_time(void)
{
    const ArgandVec3 facing = {.2,.1,1};
    ArgandSpatialMesh *mesh = wall(facing);
    Stage s;
    open_stage(&s,mesh,1,thrown(facing,40));
    s.layer.stars.style.twinkle = (ArgandTwinkle){.shape=ARGAND_TWINKLE_SINE,.period_us=1000000};
    OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
    show(&s,250000,ARGAND_MOTION_FULL);
    const Shot bright = shot_of(&s);
    CHECK(argand_tree_next_update(s.tree).scheduled && argand_tree_next_update(s.tree).at == 250000+ARGAND_FRAME_US);
    show(&s,750000,ARGAND_MOTION_FULL);
    const Shot dim = shot_of(&s);
    CHECK(lightest(&bright) > lightest(&dim)+100);
    show(&s,1250000,ARGAND_MOTION_FULL);
    const Shot again = shot_of(&s);
    CHECK(same_shot(&bright,&again));               /* The same light, the same picture. */

    /* Under reduced motion it stands still, and nothing wakes it. */
    show(&s,1250000,ARGAND_MOTION_REDUCED);
    show(&s,1750000,ARGAND_MOTION_REDUCED);
    CHECK(!argand_tree_next_update(s.tree).scheduled);
    OK(argand_tree_invalidate(s.tree,s.node,ARGAND_INVALIDATE_PAINT));
    show(&s,1750000,ARGAND_MOTION_REDUCED);
    const Shot still = shot_of(&s);
    CHECK(same_shot(&again,&still));
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(mesh);
}

/* A mirror throws a light as far from its normal as it came: known without looking into the source. */
static void sees_where_it_should(void)
{
    const ArgandVec3 facings[] = {{0,0,1},{.3,0,1},{-.3,0,1},{0,.4,1},{0,-.4,1},{.7,.5,1},{-1.4,.2,1},{.1,-1.6,1}};
    for (size_t i = 0; i < sizeof facings/sizeof *facings; ++i) {
        ArgandSpatialMesh *mesh = wall(facings[i]);
        Stage s;
        open_stage(&s,mesh,1,thrown(facings[i],40));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot lit = shot_of(&s);
        /* The whole wall has the star's color, a green one, and not only a part of it. */
        for (int32_t c = 0; c < WIDE*HIGH; ++c) CHECK(light_at(&lit,c) == lightest(&lit));
        CHECK(lightest(&lit) > 300);
        /* The star goes six degrees on: the wall is dark. */
        const ArgandVec3 from = s.star.place;
        s.star.place = (ArgandVec3){from.x*cos(.1)-from.y*sin(.1),from.x*sin(.1)+from.y*cos(.1),from.z};
        if (fabs(from.x)+fabs(from.y) < 20) s.star.place = (ArgandVec3){from.x+.1*from.z,from.y,from.z-.1*from.x};
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot dark = shot_of(&s);
        CHECK(lightest(&dark) == 0);
        argand_tree_destroy(s.tree);
        argand_spatial_mesh_destroy(mesh);
    }
}

/* The backdrop's own camera turns: the star straight behind it is the one a wall that faces the viewer shows. What is
 * straight ahead of it is asked of the projection that draws the backdrop. */
static void turns_with_the_camera(void)
{
    ArgandSpatialMesh *mesh = wall((ArgandVec3){0,0,1});
    const ArgandCameraPose poses[] = {{.yaw=90},{.yaw=-90},{.pitch=90},{.pitch=-90},{.yaw=180},{.yaw=90,.roll=30}};
    const ArgandVec3 ways[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    Stage s;
    open_stage(&s,mesh,1,(ArgandVec3){0,0,40});
    for (size_t i = 0; i < sizeof poses/sizeof *poses; ++i) {
        s.backdrop.view.camera = poses[i];
        s.star.place = (ArgandVec3){0,0,40};
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot before = shot_of(&s);
        CHECK(lightest(&before) == 0);              /* It has turned away from there. */
        const ArgandBackdropView view = {.size=whole,.camera=poses[i],.fov_degrees=60,.near_depth=.1,.far_depth=1000};
        int found = 0;
        for (size_t w = 0; w < 6; ++w) {
            bool visible = false;
            double x = 0, y = 0, depth = 0;
            OK(argand_backdrop_project(NULL,&view,&poses[i],(ArgandVec3){ways[w].x*40,ways[w].y*40,ways[w].z*40},&visible,&x,&y,&depth));
            if (!visible) continue;
            ++found;
            s.star.place = (ArgandVec3){-ways[w].x*40,-ways[w].y*40,-ways[w].z*40};
        }
        CHECK(found == 1);
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot lit = shot_of(&s);
        CHECK(lightest(&lit) > 300);
    }
    /* And the way it turns about: a wall turned to the right shows what is to the right of the turned camera. */
    ArgandSpatialMesh *side = wall((ArgandVec3){1,0,1});
    s.model.mesh = side;
    s.backdrop.view.camera = (ArgandCameraPose){.yaw=90};
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    int lit = 0;
    for (int way = -1; way <= 1; way += 2) {
        const ArgandBackdropView view = {.size=whole,.camera={.yaw=90},.fov_degrees=60,.near_depth=.1,.far_depth=1000};
        ArgandVec3 ahead = {40,0,0};
        bool visible = false;
        double x = 0, y = 0, depth = 0;
        OK(argand_backdrop_project(NULL,&view,&view.camera,ahead,&visible,&x,&y,&depth));
        if (!visible) ahead.x = -40;
        OK(argand_backdrop_project(NULL,&view,&view.camera,(ArgandVec3){ahead.x,0,way*5},&visible,&x,&y,&depth));
        CHECK(visible);
        s.star.place = (ArgandVec3){0,0,way*40};
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot shot = shot_of(&s);
        CHECK((lightest(&shot) > 300) == (x > WIDE/2.0));
        lit += lightest(&shot) > 300;
    }
    CHECK(lit == 1);
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(side);
    argand_spatial_mesh_destroy(mesh);
}

/* On a ball in the style that rounds its light the star is one spot, where the ball's normal is half way to it. A curved
 * mirror makes its picture small (here 0.024 of the ball), so the view is close: a tenth of the ball about that place. */
static void runs_over_a_ball(void)
{
    ArgandSpatialMesh *mesh = ball();
    const ArgandVec3 normals[] = {{0,0,1},{.5,0,1},{-.5,0,1},{0,.5,1},{.4,-.4,1}};
    for (size_t i = 0; i < sizeof normals/sizeof *normals; ++i) {
        const ArgandVec3 n = unit(normals[i]);
        Stage s;
        open_stage(&s,mesh,.1,thrown(n,40));
        s.model.camera.position = (ArgandVec3){n.x,n.y,10};
        s.model.sample.mode = ARGAND_GLYPHS_SHAPES;
        OK(argand_model_view_set(s.tree,s.node,&s.model));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot shot = shot_of(&s);
        double x = 0, y = 0, sum = 0;
        for (int32_t c = 0; c < WIDE*HIGH; ++c) {
            const double w = light_at(&shot,c);
            x += w*(c%WIDE+.5);
            y += w*(c/WIDE+.5);
            sum += w;
        }
        CHECK(sum > 50);
        CHECK(fabs(x/sum-WIDE/2.0) < 1 && fabs(y/sum-HIGH/2.0) < .5);
        argand_tree_destroy(s.tree);
    }
    argand_spatial_mesh_destroy(mesh);
}

/* What makes it look hard: in the middle of even a faint star's soft light is a small spark, as bright as can be, with an
 * edge. The view is so close that the light goes over two fifths of it. */
static void sparkles(void)
{
    ArgandSpatialMesh *mesh = ball();
    Stage s;
    open_stage(&s,mesh,.03,thrown((ArgandVec3){0,0,1},40));
    s.layer.stars.style.color = (ArgandRgba){150,150,150,140};
    OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
    s.model.camera.position = (ArgandVec3){0,0,10};
    s.model.sample.mode = ARGAND_GLYPHS_SHAPES;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot shot = shot_of(&s);
    int bright = 0, soft = 0, between = 0;
    for (int32_t c = 0; c < WIDE*HIGH; ++c) {
        const int light = light_at(&shot,c);
        bright += light > 700; soft += light > 60 && light <= 300; between += light > 300 && light <= 700;
    }
    CHECK(bright > 0 && between <= bright*2 && soft > bright*2);
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(mesh);
}

/* Every way of drawing it and every glyph style shows the star, and is dark without it. */
static void in_every_style(void)
{
    const ArgandVec3 facing = {.2,.1,1};
    ArgandSpatialMesh *mesh = ball();
    const ArgandModelDraw draws[] = {ARGAND_MODEL_FACES,ARGAND_MODEL_WIRE,ARGAND_MODEL_FACES_AND_WIRE,ARGAND_MODEL_POINTS};
    for (size_t d = 0; d < 4; ++d) for (int style = ARGAND_GLYPHS_AS_DRAWN; style <= ARGAND_GLYPHS_SHAPES_SEXTANTS; ++style) {
        Stage s;
        open_stage(&s,mesh,1,thrown(facing,40));
        s.model.camera.position.z = 10;
        s.model.draw = draws[d];
        s.model.point_radius = 1;
        /* A wide field of stars about the first, so that some of them meet a vertex or an edge. */
        OK(argand_tree_set_glyph_style(s.tree,(ArgandGlyphStyle)style));
        ArgandBackdropLayer many = s.layer;
        many.stars.star = NULL;
        many.stars.user = NULL;
        many.stars.count = 3000;
        many.stars.radius = 100;
        s.backdrop.layers = &many;
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        OK(argand_model_view_set(s.tree,s.node,&s.model));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot lit = shot_of(&s);
        CHECK(lightest(&lit) > 60);
        /* The same once more is the same picture. */
        OK(argand_tree_invalidate(s.tree,s.node,ARGAND_INVALIDATE_PAINT));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot again = shot_of(&s);
        CHECK(same_shot(&lit,&again));
        /* Other stars, other tiles. */
        s.backdrop.view.camera.yaw = 25;
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot turned = shot_of(&s);
        CHECK(!same_shot(&lit,&turned));
        s.backdrop.count = 0;
        OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
        show(&s,0,ARGAND_MOTION_FULL);
        const Shot dark = shot_of(&s);
        CHECK(lightest(&dark) == 0);
        argand_tree_destroy(s.tree);
    }
    argand_spatial_mesh_destroy(mesh);
}

/* The light of the view makes a glint in it, half way between it and the viewer, and nowhere else. */
static void has_a_glint(void)
{
    ArgandSpatialMesh *facing = wall((ArgandVec3){0,0,1}), *aside = wall((ArgandVec3){.6,0,1});
    Stage s;
    open_stage(&s,facing,1,(ArgandVec3){0,0,-40});  /* The star is behind the wall. */
    s.model.light = (ArgandSpatialLight){.direction={0,0,-1},.ambient=0,.view_space=true};
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot lit = shot_of(&s);
    CHECK(lightest(&lit) > 600);
    s.model.mesh = aside;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot past = shot_of(&s);
    CHECK(lightest(&past) < 60);
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(facing);
    argand_spatial_mesh_destroy(aside);
}

/* Which backdrop it reflects, and that none of it is there with none. */
static void of_which_backdrop(void)
{
    const ArgandVec3 facing = {.2,.1,1};
    ArgandSpatialMesh *mesh = wall(facing);
    Stage s;
    open_stage(&s,mesh,1,thrown(facing,40));
    s.model.tint = (ArgandRgba){90,60,30,255};
    s.model.mirror.strength = 0;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot plain = shot_of(&s);
    CHECK(plain.style[0].background.red == 90 || plain.style[0].foreground.red == 90);

    s.model.mirror.strength = 1;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot own = shot_of(&s);
    CHECK(!same_shot(&plain,&own));
    /* Half a mirror lies between. */
    s.model.mirror.strength = .5;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot half = shot_of(&s);
    CHECK(!same_shot(&plain,&half) && !same_shot(&own,&half));

    /* Named: another one with no star at all, and then the first again by name. */
    ArgandNodeId empty;
    ArgandBackdropOptions nothing = s.backdrop;
    nothing.count = 0;
    OK(argand_backdrop_mount(s.tree,s.root,shown,&nothing,&empty));      /* Over the model, so it is not the one beneath. */
    OK(argand_tree_remove(s.tree,empty));
    ArgandNodeId box, beneath;
    OK(argand_box_layout_mount(s.tree,s.root,shown,&(ArgandBoxLayout){.kind=ARGAND_BOX_LAYOUT_STACK,.fallback={.columns={.min=WIDE,.max=WIDE,.bounded=true},.rows={.min=HIGH,.max=HIGH,.bounded=true},.grow_columns=false,.grow_rows=false}},&box));
    OK(argand_tree_remove(s.tree,s.node));
    s.model.mirror.strength = 1;
    OK(argand_model_view_mount(s.tree,box,shown,&s.model,&s.node));      /* Deeper: it finds the one beneath its box. */
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot deeper = shot_of(&s);
    CHECK(same_shot(&own,&deeper));
    OK(argand_tree_remove(s.tree,s.node));
    OK(argand_backdrop_mount(s.tree,box,shown,&nothing,&beneath));
    OK(argand_model_view_mount(s.tree,box,shown,&s.model,&s.node));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot nearest = shot_of(&s);
    CHECK(lightest(&nearest) == 0);
    s.model.mirror.backdrop = s.sky;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot named = shot_of(&s);
    CHECK(same_shot(&own,&named));

    /* The one it names goes: it is drawn as if it were no mirror, and goes on. */
    OK(argand_tree_remove(s.tree,s.sky));
    show(&s,0,ARGAND_MOTION_FULL);
    const Shot gone = shot_of(&s);
    CHECK(same_shot(&plain,&gone));
    show(&s,1000000,ARGAND_MOTION_FULL);
    CHECK(argand_model_view_set(s.tree,s.node,&s.model) != ARGAND_RESULT_OK);        /* It cannot be named again. */

    /* What cannot be. */
    s.model.mirror.backdrop = box;
    CHECK(argand_model_view_set(s.tree,s.node,&s.model) == ARGAND_RESULT_INVALID_ARGUMENT);     /* A box has no stars. */
    s.model.mirror.backdrop = (ArgandNodeId){0};
    const double wrong[] = {-.01,1.01,NAN,INFINITY};
    for (size_t i = 0; i < 4; ++i) {
        s.model.mirror.strength = wrong[i];
        CHECK(argand_model_view_set(s.tree,s.node,&s.model) == ARGAND_RESULT_INVALID_ARGUMENT);
        ArgandNodeId refused;
        CHECK(argand_model_view_mount(s.tree,box,shown,&s.model,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    const Shot kept = shot_of(&s);
    CHECK(same_shot(&plain,&kept));
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(mesh);
}

/* A backdrop that starts to move later wakes the model that was mounted before it. */
static void hears_of_it_later(void)
{
    const ArgandVec3 facing = {.2,.1,1};
    ArgandSpatialMesh *mesh = wall(facing);
    Stage s;
    open_stage(&s,mesh,1,thrown(facing,40));
    show(&s,0,ARGAND_MOTION_FULL);
    CHECK(!argand_tree_next_update(s.tree).scheduled);      /* Nothing moves. */
    s.layer.stars.drift.velocity = (ArgandVec3){12,0,0};
    OK(argand_backdrop_set(s.tree,s.sky,&s.backdrop));
    show(&s,1000,ARGAND_MOTION_FULL);
    CHECK(argand_tree_next_update(s.tree).scheduled);
    const Shot here = shot_of(&s);
    show(&s,1001000,ARGAND_MOTION_FULL);
    const Shot there = shot_of(&s);
    CHECK(lightest(&here) > 300 && lightest(&there) == 0);
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(mesh);
}

typedef struct Purse { size_t live; int left; } Purse;
static void *purse_allocate(void *context, size_t size, size_t alignment)
{
    Purse *purse = context;
    (void)alignment;
    if (!purse->left) return NULL;
    if (purse->left > 0) --purse->left;
    void *memory = malloc(size);
    if (memory) ++purse->live;
    return memory;
}
static void purse_release(void *context, void *memory, size_t size, size_t alignment)
{
    Purse *purse = context;
    (void)size; (void)alignment;
    if (memory) --purse->live;
    free(memory);
}

/* Without memory at any one point it fails, and keeps nothing. */
static void gives_back_what_it_took(void)
{
    ArgandSpatialMesh *mesh = wall((ArgandVec3){.2,.1,1});
    const ArgandModelDraw draws[] = {ARGAND_MODEL_FACES,ARGAND_MODEL_WIRE,ARGAND_MODEL_POINTS};
    const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_BRAILLE,ARGAND_GLYPHS_SHAPES};
    for (size_t kind = 0; kind < 6; ++kind) {
        bool done = false;
        for (int left = 0; left < 400 && !done; ++left) {
            Purse purse = {.live=0,.left=-1};
            const ArgandAllocator allocator = {.context=&purse,.allocate=purse_allocate,.release=purse_release};
            Lone star = {thrown((ArgandVec3){.2,.1,1},40)};
            ArgandBackdropLayer layer = {.kind=ARGAND_BACKDROP_LAYER_STARS};
            layer.stars = (ArgandStarfield){.source=ARGAND_STARS_LIST,.count=1,.radius=1000,.star=lone,.user=&star};
            const ArgandBackdropOptions sky = {.layers=&layer,.count=1,.view={.background={0,0,0,255}},.repaint_us=0};
            ArgandModelViewOptions model = mirror_of(mesh,1);
            model.draw = draws[kind%3];
            model.sample.mode = styles[kind/3];
            model.wire = (ArgandRgba){200,200,200,255};
            ArgandTree *tree;
            ArgandNodeId root, below, node;
            OK(argand_tree_create(&allocator,&tree));
            const ArgandBoxLayout stack = {.kind=ARGAND_BOX_LAYOUT_STACK,.fallback={.columns={.min=WIDE,.max=WIDE,.bounded=true},.rows={.min=HIGH,.max=HIGH,.bounded=true},.grow_columns=false,.grow_rows=false}};
            OK(argand_box_layout_mount(tree,(ArgandNodeId){0},shown,&stack,&root));
            OK(argand_backdrop_mount(tree,root,shown,&sky,&below));
            OK(argand_model_view_mount(tree,root,shown,&model,&node));
            purse.left = left;
            const ArgandResult result = argand_tree_publish(tree,whole);
            CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
            done = result == ARGAND_RESULT_OK;
            purse.left = -1;
            if (!done) OK(argand_tree_publish(tree,whole));
            argand_tree_destroy(tree);
            CHECK(purse.live == 0);
        }
        CHECK(done);
    }
    argand_spatial_mesh_destroy(mesh);
}

/* A hand that turns the model or brings it nearer changes what it reflects as the options themselves would. */
static void turned_by_a_hand(void)
{
    ArgandSpatialMesh *mesh = ball();
    static Shot at_rest, by_hand, by_options;
    Stage s;
    open_stage(&s,mesh,1,(ArgandVec3){12,16,40});
    s.model.custom_camera = false;
    s.model.azimuth = .3;
    s.model.distance = 4;
    s.model.gestures = ARGAND_MODEL_GESTURE_TURN|ARGAND_MODEL_GESTURE_ZOOM;
    s.model.field_of_view = .7;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    at_rest = shot_of(&s);
    OK(argand_model_view_set_orbit(s.tree,s.node,&(ArgandModelOrbit){.azimuth=.5,.elevation=.25,.zoom=2}));
    show(&s,0,ARGAND_MOTION_FULL);
    by_hand = shot_of(&s);
    CHECK(!same_shot(&at_rest,&by_hand));
    OK(argand_model_view_set_orbit(s.tree,s.node,&(ArgandModelOrbit){.zoom=1}));
    s.model.azimuth += .5;
    s.model.elevation += .25;
    s.model.distance /= 2;
    OK(argand_model_view_set(s.tree,s.node,&s.model));
    show(&s,0,ARGAND_MOTION_FULL);
    by_options = shot_of(&s);
    CHECK(same_shot(&by_options,&by_hand));
    argand_tree_destroy(s.tree);
    argand_spatial_mesh_destroy(mesh);
}

int main(void)
{
    follows_the_time();
    sees_where_it_should();
    turns_with_the_camera();
    runs_over_a_ball();
    sparkles();
    turned_by_a_hand();
    in_every_style();
    has_a_glint();
    of_which_backdrop();
    hears_of_it_later();
    gives_back_what_it_took();
    puts("model mirror: the stars are where a mirror shows them, in every style, and move with theirs");
    return 0;
}
