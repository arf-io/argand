/* Surface, flow and float: the catalogue screens `surface`, `flow` and
 * `float`, a waterfall assembly and three studies of
 * the flow and foam operations, each an options record of the SDK
 * simulation view (<argand/simulation_view.h>) drawn under SDK chrome.
 *
 *   surface_flow_float <scene> [--time US] [--size WxH] [--dump PATH]
 *       [--state PATH] [--particles PATH] [--bare] [--element PATH]
 *
 * float      the shared ocean: an 8 x 8 water grid lifted by three waves,
 *            curvature and rain foam, three floating spheres, rain.
 * surface    the surface lab: two translucent collectors under leaves,
 *            rain and cinders; leaves settle on them.
 * flow       spray rain collecting on a surface cell, evaporating.
 * waterfall  a waterfall assembly: a channel ribbon, a falling
 *            sheet and a basin, with flow thickness, a sink and spray.
 * channel    a curved channel ribbon whose alpha follows its flow stage,
 *            rate changes, and a pool filling through a sink.
 * thickness  a water volume over a ribbon whose depth follows the flow and
 *            changes of section width and speed.
 * foam       wave foam carried across the ocean grid by a current.
 *
 * The view steps at 120 Hz on the tree's clock to --time and draws at
 * --time. --dump writes "x y scalar fg bg" per cell; --state writes the
 * simulated state; --particles the live particles and deposits; --bare
 * draws the scene without chrome or labels; --element writes the scene as
 * a simulation-view element of a scene document instead. */
#include "scene.h"

#include <argand/json.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const double pi = 3.14159265358979323846;

/* ---- Defaults --------------------------------------------------------- */

static ArgandSimSurface stock_surface(uint32_t id)
{
    return (ArgandSimSurface){.id=id,
        .response={.wetness_gain=.03,.evaporation=.04,.thermal_evaporation=.25,.heat_gain=.02,.cooling=.1},
        .darkening=.35,.heat_strength=.4,.heat_color=RGB(0xff8844),.restitution=.18,.friction=.65,.settle_speed=.6,
        .reentrain_speed=6,.deposits={.max_individual=256,.max_tiles=128,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE}};
}

/* A material's ink: OKLCH tracks at rest, hue looping over 360. */
uint32_t material_color(double l, double c, double h)
{
    double v = h/360.0;
    v -= floor(v);
    const double hue = 0+360*v, chroma = 0+.5*((c-0)/.5);
    return lab_color(l,chroma*argand_table_cos(hue),chroma*argand_table_sin(hue));
}

static Emitter stock_emitter(uint32_t id, int algorithm)
{
    Emitter e = {.sim={.id=id,.seed=argand_hash32(2030u^id),.shape=ARGAND_SIM_SHAPE_BOX,.count=100,.cycles=1,.running_us=8000000,
                       .life_min_us=8000000,.life_max_us=14000000,.position={0,18,0},.extent={28,6,22},.velocity={0,-1,0},
                       .spread={1,1,1},.gravity={0,-4,0},.wind={1.5,0,.8},.wind_variation={.8,.15,1},.shape_weights={1,0,0},
                       .drag=1.4,.lift=.3,.flutter_hz=1.4,.flutter=.5,.size_min=.6,.size_max=1.4,.alpha=.95,.heat=12,.radius=6,
                       .wind_scale=12,.wind_period=6,.collision=true,.deposit=true,.trail_us=120000,.birth_fade_us=120000,
                       .death_fade_us=700000,.sampling=ARGAND_GLYPHS_BRAILLE},
                 .algorithm=algorithm,.tumble={45,65,90},.surface_alpha=.22,.vein=.75,.curl=0,.back_tint=.3,.two_sided=true};
    int material = 1;
    if (algorithm == RAIN) {
        e.sim.count = 800; e.sim.velocity = (ArgandVec3){1,-20,0}; e.sim.gravity = (ArgandVec3){0,-9,0};
        e.sim.size_min = .04; e.sim.size_max = .18; e.sim.drag = .12; e.sim.deposit = false; material = 2;
    } else if (algorithm == SNOW) {
        e.sim.count = 240; e.sim.velocity = (ArgandVec3){0,-.6,0}; e.sim.gravity = (ArgandVec3){0,-1,0}; e.sim.drag = 2.1;
        e.sim.size_min = .16; e.sim.size_max = .55; material = 2;
    } else if (algorithm == CINDER) {
        e.sim.count = 240; e.sim.position = (ArgandVec3){0,.3,0}; e.sim.extent = (ArgandVec3){3,.4,3}; e.sim.velocity = (ArgandVec3){0,7,0};
        e.sim.spread = (ArgandVec3){2,4,2}; e.sim.gravity = (ArgandVec3){0,-6,0}; e.sim.life_min_us = 2000000; e.sim.life_max_us = 9000000;
        e.sim.size_min = .03; e.sim.size_max = .16;
    }
    /* The algorithms as the view's rules: rain wets and splashes,
     * cinders lift, cool and heat, leaves and snow flutter and rest. */
    e.sim.contact = algorithm == RAIN ? ARGAND_SIM_CONTACT_SPLASH : algorithm == CINDER ? ARGAND_SIM_CONTACT_SETTLE : ARGAND_SIM_CONTACT_REST;
    e.sim.wets = algorithm == RAIN;
    e.sim.heats = algorithm == CINDER;
    e.sim.motion = algorithm == LEAF || algorithm == SNOW ? ARGAND_SIM_FLUTTER : algorithm == CINDER ? ARGAND_SIM_THERMAL : 0;
    e.sim.color = RGB(material_color(.76,.08,material == 1 ? 55 : material == 2 ? 190 : 290));
    return e;
}

static void colliders(Emitter *e, uint32_t surface)
{
    e->colliders[0] = surface;
    e->sim.colliders = e->colliders;
    e->sim.collider_count = 1;
}

static void add_triangle(Scene *s, ArgandVec3 a, ArgandVec3 b, ArgandVec3 c, uint32_t color, double alpha, uint32_t surface)
{
    s->triangles[s->sim.triangle_count++] = (ArgandSimTriangle){.vertices={a,b,c},.color=RGB(color),.alpha=alpha,.surface=surface};
}

static void add_ribbon(Scene *s, const ArgandRibbonOptions *o, uint32_t color, double alpha, uint32_t surface)
{
    ArgandVec3 v[MAX_TRIANGLES*3];
    size_t n = 0;
    ArgandRibbonOptions r = *o;
    r.math = &flow_math;
    if (argand_ribbon_triangles(&r,v,MAX_TRIANGLES*3,&n) != ARGAND_RESULT_OK) return;
    for (size_t i = 0; i < n; i += 3) add_triangle(s,v[i],v[i+1],v[i+2],color,alpha,surface);
}

static ArgandSimSurface *surface(Scene *s, uint32_t id)
{
    for (size_t i = 0; i < s->sim.surface_count; ++i) if (s->surfaces[i].id == id) return &s->surfaces[i];
    s->surfaces[s->sim.surface_count] = stock_surface(id);
    return &s->surfaces[s->sim.surface_count++];
}

static void add_emitter(Scene *s, Emitter e)
{
    s->emitters[s->sim.emitter_count++] = e;
}

/* flow-thickness: the surface's triangles become the bottoms of a volume. */
static void add_thickness(Scene *s, uint32_t id, double width, double speed, double maximum, ArgandVec3 direction)
{
    s->thickness[s->sim.thickness_count++] = (ArgandSimThickness){.surface=id,
        .section={.width=width,.speed=speed,.maximum_depth=maximum,.arithmetic=ARGAND_FLOW_SECTION_BINARY64},.direction=direction};
}

static void flow(Scene *s, const ArgandFlowStage *stages, size_t stage_count, const ArgandSimRate *rates, size_t rate_count)
{
    memcpy(s->stages,stages,stage_count*sizeof(ArgandFlowStage));
    memcpy(s->rates,rates,rate_count*sizeof(ArgandSimRate));
    s->flows[0] = (ArgandSimFlow){.id=1,.stages=s->stages,.stage_count=stage_count,.rates=s->rates,.rate_count=rate_count,
                                  .method=ARGAND_FLOW_STEP_EXPONENTIAL};
    s->sim.flow_count = 1;
}

static void bind(Scene *s, uint32_t id, uint32_t stage, double reference)
{
    ArgandSimSurface *q = surface(s,id);
    q->flow = 1;
    q->flow_stage = stage;
    q->reference_flux = reference;
}

static void camera(Scene *s, ArgandVec3 position, double yaw, double pitch, double fov, double span, bool orthographic,
                   uint32_t chrome_rows)
{
    s->sim.camera = (ArgandSimCamera){.position=position,.yaw=yaw,.pitch=pitch,.roll=0,.fov=fov,.span=span,
                                      .orthographic=orthographic,.columns=s->width,.rows=s->height-chrome_rows};
}

/* ---- Scenes ----------------------------------------------------------- */

static void ocean_grid(Scene *s)
{
    ArgandSimSurface *water = surface(s,1);
    water->restitution = .15; water->friction = .15; water->settle_speed = 0; water->response.wetness_gain = .002;
    s->waves[0][0] = (ArgandAngularWave){.amplitude=.18,.kx=.45,.kz=.15,.omega=1.3,.phase=0};
    s->waves[0][1] = (ArgandAngularWave){.amplitude=.09,.kx=-.2,.kz=.6,.omega=.8,.phase=1};
    s->waves[0][2] = (ArgandAngularWave){.amplitude=.04,.kx=.8,.kz=-.35,.omega=2.1,.phase=.4};
    water->waves = s->waves[0];
    water->wave_count = 3;
    water->foam = true;
    water->foam_options = (ArgandFoamOptions){.source_rate=.6,.curvature_threshold=.01,.decay=.5,.impact_gain=.08};
    water->foam_color = RGB(0xe2f2ef);
    for (int z = 0; z < 8; ++z)
        for (int x = 0; x < 8; ++x) {
            const ArgandVec3 a = {-8+x*2,0,-8+z*2}, b = {a.x+2,0,a.z}, c = {a.x,0,a.z+2}, d = {b.x,0,c.z};
            add_triangle(s,a,c,b,0x176786,1,1);
            add_triangle(s,b,c,d,0x176786,1,1);
        }
}

static void build_float(Scene *s)
{
    s->sim.background = RGB(0x081322);
    s->sim.sampling = s->sim.mesh_sampling = ARGAND_GLYPHS_BRAILLE;
    camera(s,(ArgandVec3){0,10,20},0,-27,65,24,true,3);
    s->chrome = (Chrome){.header=true,.node_label="SHARED OCEAN",.node_color=0x83c8e5,
                         .path={{-6,2,-6},{6,2,-6},{6,2,6},{-6,2,6}},.path_count=4,.path_speed=3};
    ocean_grid(s);
    /* The basin rim, a closed one-unit ribbon, and the stone wall. */
    const ArgandVec3 rim[4] = {{-9,1,-9},{9,1,-9},{9,1,9},{-9,1,9}};
    add_ribbon(s,&(ArgandRibbonOptions){.points=rim,.count=4,.width=1,.closed=true},0x79716a,1,0);
    add_triangle(s,(ArgandVec3){-2,0,9},(ArgandVec3){-2,2,9},(ArgandVec3){2,0,9},0x9a8c73,1,0);
    add_triangle(s,(ArgandVec3){2,0,9},(ArgandVec3){-2,2,9},(ArgandVec3){2,2,9},0x9a8c73,1,0);
    const struct { uint32_t id; double x, z, radius; uint32_t color; } bodies[] = {
        {1,-3,-2,.55,0xf5b642},{2,2,-1,.45,0xeb7255},{3,0,3,.65,0xb2c66b}};
    for (size_t i = 0; i < 3; ++i) {
        const double r = bodies[i].radius;
        s->bodies[s->sim.body_count++] = (ArgandSimBody){.id=bodies[i].id,.surface=1,
            .sphere={.radius=r,.mass=1000*2*pi*pow(r,3)/3,.fluid_density=1000,.gravity=9.81,.drag=3},
            .position={bodies[i].x,0,bodies[i].z},.color=RGB(bodies[i].color)};
    }
    Emitter e = stock_emitter(1,RAIN);
    e.sim.count = 80; e.sim.running_us = 4000000; e.sim.position = (ArgandVec3){0,.7,0}; e.sim.extent = (ArgandVec3){12,0,12};
    e.sim.velocity = (ArgandVec3){0,-8,0}; e.sim.spread = e.sim.wind = e.sim.wind_variation = e.tumble = (ArgandVec3){0,0,0};
    e.sim.gravity = (ArgandVec3){0,-9.81,0}; e.sim.drag = e.sim.lift = e.sim.flutter_hz = e.sim.flutter = 0;
    e.sim.size_min = .04; e.sim.size_max = .06; e.sim.life_min_us = e.sim.life_max_us = 1000000; e.sim.deposit = false;
    colliders(&e,1);
    add_emitter(s,e);
}

static void build_surface(Scene *s)
{
    s->sim.background = RGB(0x11151f);
    s->sim.sampling = s->sim.mesh_sampling = ARGAND_GLYPHS_HALF_BLOCK;
    camera(s,(ArgandVec3){22,18,38},-28,-17,65,65,false,1+3);
    s->chrome = (Chrome){.header=true,.prompt=true,
        .status="SURFACE LAB / Left collector visible; right collector invisible. Rain and leaves contact both"};
    for (uint32_t i = 1; i <= 2; ++i) {
        ArgandSimSurface *q = surface(s,i);
        q->hidden = i != 1;
        q->restitution = .25; q->friction = .4;
        q->deposits = (ArgandDepositRules){.max_individual=8,.max_tiles=8,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE};
        q->response = (ArgandSurfaceResponseOptions){.wetness_gain=.05,.evaporation=.025,.thermal_evaporation=.1,.heat_gain=.3,.cooling=.06};
        q->darkening = .55;
        q->heat_strength = .55;
    }
    add_triangle(s,(ArgandVec3){-14,0,-8},(ArgandVec3){-2,3,-8},(ArgandVec3){-2,3,8},0x526f78,.72,1);
    add_triangle(s,(ArgandVec3){-14,0,-8},(ArgandVec3){-2,3,8},(ArgandVec3){-14,0,8},0x526f78,.72,1);
    add_triangle(s,(ArgandVec3){2,0,-8},(ArgandVec3){14,3,-8},(ArgandVec3){14,3,8},0x526f78,.72,2);
    add_triangle(s,(ArgandVec3){2,0,-8},(ArgandVec3){14,3,8},(ArgandVec3){2,0,8},0x526f78,.72,2);
    const uint32_t leaf_ink = material_color(.81,.11,55), rain_ink = material_color(.88,.035,225);
    s->chrome.status_color = rain_ink;
    /* Emitters in command order: leaves 1, rain 3, leaves 2, rain 4, cinders 5. */
    const struct { uint32_t id; int algorithm; double x; uint32_t surface; } list[] = {
        {1,LEAF,-8,1},{3,RAIN,-8,1},{2,LEAF,8,2},{4,RAIN,8,2}};
    for (size_t i = 0; i < 4; ++i) {
        Emitter e = stock_emitter(list[i].id,list[i].algorithm);
        e.sim.running_us = 6000000; e.sim.extent = (ArgandVec3){10,0,10}; e.sim.spread = e.sim.wind = e.sim.wind_variation = (ArgandVec3){0,0,0};
        e.sim.gravity = (ArgandVec3){0,-2,0}; e.sim.drag = e.sim.lift = e.sim.flutter = 0; colliders(&e,list[i].surface);
        e.sim.life_min_us = e.sim.life_max_us = 10000000; e.sim.birth_fade_us = 120000;
        if (list[i].algorithm == LEAF) {
            e.sim.count = 40; e.sim.position = (ArgandVec3){list[i].x,10,0}; e.sim.velocity = (ArgandVec3){0,-9,0};
            e.sim.deposit = true; e.sim.color = RGB(leaf_ink); e.sim.size_min = .65; e.sim.size_max = 1.15;
            e.sim.sampling = ARGAND_GLYPHS_BRAILLE; e.surface_alpha = .12; e.vein = .85; e.tumble = (ArgandVec3){17,33,24};
        } else {
            e.sim.count = 180; e.sim.position = (ArgandVec3){list[i].x,13,0}; e.sim.velocity = (ArgandVec3){0,-18,0};
            e.sim.deposit = false; e.sim.color = RGB(rain_ink); e.sim.size_min = .06; e.sim.size_max = .12;
            e.sim.trail_us = 45000; e.sim.sampling = ARGAND_GLYPHS_HALF_BLOCK;
        }
        add_emitter(s,e);
    }
    Emitter c = stock_emitter(5,CINDER);
    c.sim.count = 30; c.sim.running_us = 6000000; c.sim.position = (ArgandVec3){-8,4,0}; c.sim.extent = (ArgandVec3){8,0,8};
    c.sim.velocity = (ArgandVec3){0,-6,0}; c.sim.spread = c.sim.gravity = c.sim.wind = c.sim.wind_variation = (ArgandVec3){0,0,0};
    c.sim.drag = 0; c.sim.heat = 0; c.sim.deposit = false; c.sim.size_min = .12; c.sim.size_max = .24;
    c.sim.life_min_us = c.sim.life_max_us = 10000000; colliders(&c,1); c.sim.sampling = ARGAND_GLYPHS_HALF_BLOCK;
    c.sim.color = RGB(leaf_ink);
    add_emitter(s,c);
}

/* Spray from a flow onto two cells; the left one collects and evaporates. */
static void build_flow(Scene *s)
{
    s->sim.background = RGB(0x0b1424);
    s->sim.sampling = ARGAND_GLYPHS_BRAILLE;
    s->sim.mesh_sampling = ARGAND_GLYPHS_HALF_BLOCK;
    camera(s,(ArgandVec3){0,9,9},0,-50,65,18,true,3);
    s->chrome = (Chrome){.header=true};
    s->sim.floor.visible = true;
    ArgandSimSurface *q = surface(s,1);
    q->water = true;
    q->water_options = (ArgandWaterCellOptions){.capacity=1,.evaporation_us=500000,.method=ARGAND_FLOW_STEP_EXPONENTIAL};
    add_triangle(s,(ArgandVec3){-5,0,-2},(ArgandVec3){-1,0,-2},(ArgandVec3){-3,0,2},0x76b5bb,1,1);
    add_triangle(s,(ArgandVec3){1,0,-2},(ArgandVec3){5,0,-2},(ArgandVec3){3,0,2},0x76b5bb,1,1);
    flow(s,(const ArgandFlowStage[]){{.transit_us=0,.residence_us=0}},1,(const ArgandSimRate[]){{0,.4}},1);
    Emitter e = stock_emitter(1,RAIN);
    e.sim.count = 0; e.sim.position = (ArgandVec3){-3,1,-.5};
    e.sim.extent = e.sim.spread = e.sim.gravity = e.sim.wind = (ArgandVec3){0,0,0};
    e.sim.velocity = (ArgandVec3){0,-240,0}; e.sim.drag = 0; colliders(&e,1);
    e.sim.life_min_us = e.sim.life_max_us = 10000000;
    e.sim.spray_flow = 1; e.sim.spray_fraction = .5; e.sim.particle_volume = .02;
    add_emitter(s,e);
}

/* The waterfall assembly in its default configuration. */
static void build_waterfall(Scene *s)
{
    s->sim.background = RGB(0x111018);
    s->sim.sampling = ARGAND_GLYPHS_HYBRID;
    s->sim.mesh_sampling = ARGAND_GLYPHS_HALF_BLOCK;
    camera(s,(ArgandVec3){10,7,12},-35,-18,60,0,false,4);
    s->chrome = (Chrome){.header=true,.prompt=true};
    const double x = 0, z = 0, h = 3, width = 4, length = 6, alpha = .8;
    const uint32_t water = 0x65bad6, basin = 0x466675;
    for (uint32_t i = 1; i <= 3; ++i) surface(s,i);
    surface(s,1)->darkening = surface(s,2)->darkening = .25;
    ArgandSimSurface *b = surface(s,3);
    b->restitution = 0; b->friction = .8; b->settle_speed = 1; b->response.wetness_gain = 1; b->darkening = .6;
    const ArgandVec3 channel[2] = {{x,h,z-length},{x,h,z}};
    add_ribbon(s,&(ArgandRibbonOptions){.points=channel,.count=2,.width=width},water,alpha,1);
    flow(s,(const ArgandFlowStage[]){{.transit_us=250000,.residence_us=0},{.transit_us=250000,.residence_us=0}},2,
         (const ArgandSimRate[]){{0,2}},1);
    /* The waterfall: the sheet hangs from the channel's lip, drop units down. */
    const ArgandSimTriangle *a0 = &s->triangles[s->sim.triangle_count-2], *b0 = &s->triangles[s->sim.triangle_count-1];
    const ArgandVec3 left = a0->vertices[2], right = b0->vertices[1], down = {0,-h,0};
    const ArgandVec3 bottom_left = {left.x+down.x,left.y+down.y,left.z+down.z};
    const ArgandVec3 bottom_right = {right.x+down.x,right.y+down.y,right.z+down.z};
    add_triangle(s,left,right,bottom_left,water,alpha,2);
    add_triangle(s,right,bottom_right,bottom_left,water,alpha,2);
    bind(s,1,0,2);
    bind(s,2,1,2);
    const double l = x-width/2-2, r = x+width/2+2, back = z-2, front = z+4;
    add_triangle(s,(ArgandVec3){l,0,back},(ArgandVec3){l,0,front},(ArgandVec3){r,0,back},basin,1,3);
    add_triangle(s,(ArgandVec3){r,0,back},(ArgandVec3){l,0,front},(ArgandVec3){r,0,front},basin,1,3);
    add_thickness(s,1,width,2,1,(ArgandVec3){0,1,0});
    add_thickness(s,2,width,4,1,(ArgandVec3){0,0,-1});
    b = surface(s,3);
    b->water = true;
    b->water_options = (ArgandWaterCellOptions){.capacity=10,.method=ARGAND_FLOW_STEP_EXPONENTIAL};
    s->sinks[s->sim.sink_count++] = (ArgandSimSink){.surface=3,.flow=1,.fraction=.75,.capacity=10};
    Emitter e = stock_emitter(1,RAIN);
    e.sim.count = 0; e.sim.seed = 73; e.sim.shape = ARGAND_SIM_SHAPE_POINT; e.sim.position = (ArgandVec3){x,h/2,z+.1};
    e.sim.extent = (ArgandVec3){0,0,0};
    e.sim.velocity = (ArgandVec3){0,-4,0}; e.sim.spread = (ArgandVec3){.3,.1,.3}; e.sim.gravity = (ArgandVec3){0,-9.8,0};
    e.sim.wind = e.sim.wind_variation = (ArgandVec3){0,0,0}; e.sim.deposit = true; colliders(&e,3);
    e.sim.life_min_us = e.sim.life_max_us = 5000000; e.sim.alpha = alpha;
    e.sim.spray_flow = 1; e.sim.spray_fraction = .25; e.sim.particle_volume = .025;
    add_emitter(s,e);
}

/* A curved channel bound to its flow stage, rate changes at 1 s and 2.5 s,
 * and a pool filling through a sink with 1.5 s evaporation. */
static void build_channel(Scene *s)
{
    s->sim.background = RGB(0x0c1622);
    s->sim.sampling = ARGAND_GLYPHS_HYBRID;
    s->sim.mesh_sampling = ARGAND_GLYPHS_HALF_BLOCK;
    camera(s,(ArgandVec3){0,14,16},0,-40,60,0,false,4);
    s->chrome = (Chrome){.header=true,.prompt=true};
    surface(s,1)->darkening = .25;
    surface(s,2)->darkening = .6;
    const ArgandVec3 path[5] = {{-9,1,-4},{-4,1.5,-1},{0,1,2},{5,.5,0},{9,.3,-3}};
    add_ribbon(s,&(ArgandRibbonOptions){.points=path,.count=5,.width=1.6,.interpolation=ARGAND_RIBBON_CATMULL_ROM,.subdivisions=6},
               0x65bad6,.85,1);
    add_triangle(s,(ArgandVec3){5,0,-6},(ArgandVec3){5,0,0},(ArgandVec3){12,0,-6},0x466675,1,2);
    add_triangle(s,(ArgandVec3){12,0,-6},(ArgandVec3){5,0,0},(ArgandVec3){12,0,0},0x466675,1,2);
    flow(s,(const ArgandFlowStage[]){{.transit_us=300000,.residence_us=400000},{.transit_us=100000,.residence_us=250000}},2,
         (const ArgandSimRate[]){{0,1.5},{1000000,3.5},{2500000,.2}},3);
    bind(s,1,0,2);
    s->sinks[s->sim.sink_count++] = (ArgandSimSink){.surface=2,.flow=1,.fraction=.8,.capacity=3,.evaporation_us=1500000};
}

/* A water volume over a ribbon: rate 1, then 3 from 1.2 s; the section
 * narrows to 2.4 at 2 s and runs at speed 2.5 and width 3 from 3 s. */
static void build_thickness(Scene *s)
{
    s->sim.background = RGB(0x101820);
    s->sim.sampling = ARGAND_GLYPHS_HYBRID;
    s->sim.mesh_sampling = ARGAND_GLYPHS_HALF_BLOCK;
    camera(s,(ArgandVec3){8,9,14},-25,-28,60,0,false,4);
    s->chrome = (Chrome){.header=true,.prompt=true};
    surface(s,1)->darkening = .25;
    add_triangle(s,(ArgandVec3){-10,0,-6},(ArgandVec3){-10,0,6},(ArgandVec3){10,0,-6},0x2a3430,1,0);
    add_triangle(s,(ArgandVec3){10,0,-6},(ArgandVec3){-10,0,6},(ArgandVec3){10,0,6},0x2a3430,1,0);
    const ArgandVec3 path[3] = {{-8,2,-3},{-2,1.5,-1},{4,1,1}};
    add_ribbon(s,&(ArgandRibbonOptions){.points=path,.count=3,.width=3},0x5fb0cf,.8,1);
    flow(s,(const ArgandFlowStage[]){{.transit_us=200000,.residence_us=500000}},1,(const ArgandSimRate[]){{0,1},{1200000,3}},2);
    bind(s,1,0,2);
    add_thickness(s,1,3,1.5,1.2,(ArgandVec3){0,1,0});
    s->changes[0][0] = (ArgandSimSectionChange){2000000,2.4,0};
    s->changes[0][1] = (ArgandSimSectionChange){3000000,3,2.5};
    s->thickness[0].changes = s->changes[0];
    s->thickness[0].change_count = 2;
}

/* Wave foam on the ocean grid carried by a current of (1.5, 0.6). */
static void build_foam(Scene *s)
{
    s->sim.background = RGB(0x081322);
    s->sim.sampling = s->sim.mesh_sampling = ARGAND_GLYPHS_BRAILLE;
    camera(s,(ArgandVec3){0,10,20},0,-27,65,24,true,4);
    s->chrome = (Chrome){.header=true,.prompt=true};
    ocean_grid(s);
    surface(s,1)->current = (ArgandPoint){1.5,.6};
}


/* ---- Studies of the floor and emitters ----------------------------- */

/* The shared stage of the studies: a solid environment, an inactive
 * prompt (header only) and the floor, visible. */
static void study(Scene *s, uint32_t background, ArgandVec3 position, double yaw, double pitch)
{
    s->sim.background = RGB(background);
    s->sim.sampling = ARGAND_GLYPHS_BRAILLE;
    s->sim.mesh_sampling = ARGAND_GLYPHS_HALF_BLOCK;
    camera(s,position,yaw,pitch,60,0,false,3);
    s->chrome = (Chrome){.header=true};
    s->sim.floor.visible = true;
    s->study = true;
}

static void calm(Emitter *e)
{
    e->sim.spread = e->sim.wind = e->sim.wind_variation = (ArgandVec3){0,0,0};
    e->sim.drag = e->sim.lift = e->sim.flutter = 0;
}

static void floor_collider(Emitter *e)
{
    e->sim.floor = true;
    e->sim.collider_count = 0;
}

/* Deposits kept for a while and fading: leaves on a collector (1.5 s,
 * fading over the last 0.8 s, 6 deposits then 4 tiles) and snow on the
 * floor (2 s over the last 1 s, 30 then 10 tiles). */
static void build_retention(Scene *s)
{
    study(s,0x101820,(ArgandVec3){0,14,22},0,-32);
    ArgandSimSurface *q = surface(s,1);
    q->reentrain_speed = 0;
    q->deposits = (ArgandDepositRules){.max_individual=6,.max_tiles=4,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE,.retention_us=1500000,.fade_us=800000};
    add_triangle(s,(ArgandVec3){-12,0,-5},(ArgandVec3){-1,2,-5},(ArgandVec3){-1,2,5},0x526f78,.85,1);
    add_triangle(s,(ArgandVec3){-12,0,-5},(ArgandVec3){-1,2,5},(ArgandVec3){-12,0,5},0x526f78,.85,1);
    s->sim.floor.deposits = (ArgandDepositRules){.max_individual=30,.max_tiles=10,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE,
                                                 .retention_us=2000000,.fade_us=1000000};
    Emitter leaf = stock_emitter(1,LEAF);
    calm(&leaf);
    leaf.sim.count = 40; leaf.sim.running_us = 3000000; leaf.sim.position = (ArgandVec3){-6,10,0}; leaf.sim.extent = (ArgandVec3){8,0,8};
    leaf.sim.velocity = (ArgandVec3){0,-8,0}; leaf.sim.gravity = (ArgandVec3){0,-2,0}; leaf.sim.life_min_us = leaf.sim.life_max_us = 10000000;
    colliders(&leaf,1);
    add_emitter(s,leaf);
    Emitter snow = stock_emitter(2,SNOW);
    calm(&snow);
    snow.sim.count = 60; snow.sim.running_us = 3000000; snow.sim.position = (ArgandVec3){6,8,0}; snow.sim.extent = (ArgandVec3){8,0,8};
    snow.sim.velocity = (ArgandVec3){0,-6,0}; snow.sim.gravity = (ArgandVec3){0,-3,0}; snow.sim.life_min_us = snow.sim.life_max_us = 10000000;
    floor_collider(&snow);
    add_emitter(s,snow);
}

/* Wind lifting leaves off the floor again above 1.5 units a second. */
static void build_relift(Scene *s)
{
    study(s,0x0e1612,(ArgandVec3){0,12,20},0,-30);
    s->sim.floor.reentrain_speed = 1.5;
    s->sim.floor.deposits.max_individual = 40;
    Emitter leaf = stock_emitter(1,LEAF);
    leaf.sim.count = 30; leaf.sim.running_us = 1500000; leaf.sim.position = (ArgandVec3){-3,6,0}; leaf.sim.extent = (ArgandVec3){10,0,6};
    leaf.sim.velocity = (ArgandVec3){0,-6,0}; leaf.sim.gravity = (ArgandVec3){0,-4,0}; leaf.sim.wind = (ArgandVec3){2.5,0,1};
    leaf.sim.wind_variation = (ArgandVec3){.5,0,.5}; leaf.sim.drag = .8; leaf.sim.life_min_us = leaf.sim.life_max_us = 8000000;
    floor_collider(&leaf);
    add_emitter(s,leaf);
}

/* Rain splashing on the floor, cinders bouncing off it and snow settling
 * into floor tiles past 12 deposits. */
static void build_floor(Scene *s)
{
    study(s,0x11151f,(ArgandVec3){0,10,18},0,-28);
    ArgandSimFloor *f = &s->sim.floor;
    f->restitution = .5; f->friction = .3; f->reentrain_speed = 0;
    f->deposits = (ArgandDepositRules){.max_individual=12,.max_tiles=20,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE};
    Emitter rain = stock_emitter(1,RAIN);
    rain.sim.count = 120; rain.sim.running_us = 3000000; rain.sim.position = (ArgandVec3){-6,8,0}; rain.sim.extent = (ArgandVec3){6,0,6};
    rain.sim.wind = rain.sim.wind_variation = (ArgandVec3){0,0,0}; rain.sim.life_min_us = rain.sim.life_max_us = 3000000;
    floor_collider(&rain);
    add_emitter(s,rain);
    Emitter cinder = stock_emitter(2,CINDER);
    cinder.sim.count = 40; cinder.sim.running_us = 2000000; cinder.sim.position = (ArgandVec3){4,1,0}; cinder.sim.deposit = false;
    cinder.sim.wind = cinder.sim.wind_variation = (ArgandVec3){0,0,0};
    floor_collider(&cinder);
    add_emitter(s,cinder);
    Emitter snow = stock_emitter(3,SNOW);
    snow.sim.count = 80; snow.sim.running_us = 3000000; snow.sim.position = (ArgandVec3){2,3,-4}; snow.sim.extent = (ArgandVec3){8,0,4};
    snow.sim.velocity = (ArgandVec3){0,-3,0}; snow.sim.wind = snow.sim.wind_variation = (ArgandVec3){0,0,0}; snow.sim.drag = .5;
    snow.sim.life_min_us = snow.sim.life_max_us = 10000000;
    floor_collider(&snow);
    add_emitter(s,snow);
}

/* Births by rate: 40 a second for 2.5 s, 15 a second for the default
 * running time; and a count emitter of three seeded-jitter cycles 0.4 s apart. */
static void build_rate(Scene *s)
{
    study(s,0x0c1622,(ArgandVec3){0,10,20},0,-25);
    s->sim.floor.enabled = false;
    Emitter rain = stock_emitter(1,RAIN);
    rain.sim.count = 0; rain.sim.rate = 40; rain.sim.running_us = 2500000; rain.sim.position = (ArgandVec3){-6,9,0};
    rain.sim.extent = (ArgandVec3){6,0,4}; rain.sim.wind = rain.sim.wind_variation = (ArgandVec3){0,0,0};
    rain.sim.life_min_us = rain.sim.life_max_us = 1500000; rain.sim.collision = false;
    add_emitter(s,rain);
    Emitter snow = stock_emitter(2,SNOW);
    snow.sim.count = 0; snow.sim.rate = 15; snow.sim.position = (ArgandVec3){5,8,0}; snow.sim.extent = (ArgandVec3){6,0,4};
    snow.sim.life_min_us = snow.sim.life_max_us = 4000000; snow.sim.collision = false;
    add_emitter(s,snow);
    Emitter pulse = stock_emitter(3,RAIN);
    pulse.sim.count = 12; pulse.sim.cycles = 3; pulse.sim.gap_us = 400000; pulse.sim.running_us = 600000; pulse.sim.jitter = true;
    pulse.sim.position = (ArgandVec3){0,6,-4}; pulse.sim.extent = (ArgandVec3){4,0,2}; pulse.sim.wind = pulse.sim.wind_variation = (ArgandVec3){0,0,0};
    pulse.sim.life_min_us = pulse.sim.life_max_us = 1000000; pulse.sim.collision = false;
    add_emitter(s,pulse);
}

/* Each ending after a one-second emission with a 1.5 s tail, and an
 * emitter stopped at 1.5 s with dissolve. */
static void build_endings(Scene *s)
{
    study(s,0x100f18,(ArgandVec3){0,8,26},0,-12);
    s->sim.floor.enabled = false;
    const struct { uint32_t id; int algorithm; ArgandSimEnding ending; double x; } list[] = {
        {1,SNOW,ARGAND_SIM_ENDING_SETTLE,-12},{2,RAIN,ARGAND_SIM_ENDING_DISSOLVE,-7},{3,LEAF,ARGAND_SIM_ENDING_GUST,-2},
        {4,CINDER,ARGAND_SIM_ENDING_QUENCH,3},{5,CINDER,ARGAND_SIM_ENDING_DISPERSE,8}};
    for (size_t i = 0; i < 5; ++i) {
        Emitter e = stock_emitter(list[i].id,list[i].algorithm);
        e.sim.count = 30; e.sim.running_us = 1000000; e.sim.tail_us = 1500000; e.sim.ending = list[i].ending;
        e.sim.position.x = list[i].x; e.sim.collision = false;
        if (list[i].algorithm != CINDER) {
            e.sim.position.y = 9; e.sim.extent = (ArgandVec3){3,0,3};
            e.sim.life_min_us = e.sim.life_max_us = 5000000;
        } else e.sim.extent = (ArgandVec3){2,.4,2};
        add_emitter(s,e);
    }
    Emitter stopped = stock_emitter(6,RAIN);
    stopped.sim.count = 200; stopped.sim.running_us = 4000000; stopped.sim.position = (ArgandVec3){13,9,0};
    stopped.sim.extent = (ArgandVec3){3,0,3}; stopped.sim.collision = false; stopped.sim.life_min_us = stopped.sim.life_max_us = 2000000;
    stopped.sim.ending = ARGAND_SIM_ENDING_DISSOLVE; stopped.sim.tail_us = 1000000; stopped.sim.stop_us = 1500000;
    add_emitter(s,stopped);
}

/* Spawn shapes in the same extent: the uniform ellipsoid beside the
 * sphere, a disc and a line. */
static void build_ellipsoid(Scene *s)
{
    study(s,0x0b1424,(ArgandVec3){0,6,22},0,-8);
    s->sim.floor.enabled = false;
    const struct { uint32_t id; ArgandSimShape shape; double x; } list[] = {
        {1,ARGAND_SIM_SHAPE_ELLIPSOID,-9},{2,ARGAND_SIM_SHAPE_SPHERE,-3},{3,ARGAND_SIM_SHAPE_DISC,3},{4,ARGAND_SIM_SHAPE_LINE,9}};
    for (size_t i = 0; i < 4; ++i) {
        Emitter e = stock_emitter(list[i].id,SNOW);
        calm(&e);
        e.sim.shape = list[i].shape; e.sim.count = 120; e.sim.running_us = 1000000; e.sim.position = (ArgandVec3){list[i].x,5,0};
        e.sim.extent = (ArgandVec3){5,4,4}; e.sim.velocity = (ArgandVec3){0,0,0}; e.sim.gravity = (ArgandVec3){0,-.2,0};
        e.sim.life_min_us = e.sim.life_max_us = 6000000; e.sim.collision = false;
        add_emitter(s,e);
    }
}

/* A flow whose sink is made at 1 s and whose spray begins at 1.5 s. */
static void build_late(Scene *s)
{
    study(s,0x0b1424,(ArgandVec3){0,9,9},0,-50);
    camera(s,(ArgandVec3){0,9,9},0,-50,65,18,true,3);
    s->sim.floor.enabled = false;
    ArgandSimSurface *q = surface(s,1);
    q->water = true;
    q->water_options = (ArgandWaterCellOptions){.capacity=1,.evaporation_us=500000,.method=ARGAND_FLOW_STEP_EXPONENTIAL};
    add_triangle(s,(ArgandVec3){-5,0,-2},(ArgandVec3){-1,0,-2},(ArgandVec3){-3,0,2},0x76b5bb,1,1);
    add_triangle(s,(ArgandVec3){1,0,-2},(ArgandVec3){5,0,-2},(ArgandVec3){3,0,2},0x76b5bb,1,1);
    flow(s,(const ArgandFlowStage[]){{.transit_us=200000,.residence_us=300000}},1,(const ArgandSimRate[]){{0,1}},1);
    s->sinks[s->sim.sink_count++] = (ArgandSimSink){.surface=1,.flow=1,.fraction=.5,.capacity=2,.evaporation_us=800000,.created_us=1000000};
    Emitter e = stock_emitter(1,RAIN);
    e.sim.count = 0; e.sim.position = (ArgandVec3){-3,1,-.5};
    e.sim.extent = e.sim.spread = e.sim.gravity = e.sim.wind = (ArgandVec3){0,0,0};
    e.sim.velocity = (ArgandVec3){0,-240,0}; e.sim.drag = 0; colliders(&e,1);
    e.sim.life_min_us = e.sim.life_max_us = 10000000;
    e.sim.spray_flow = 1; e.sim.spray_fraction = .3; e.sim.particle_volume = .02; e.sim.spray_us = 1500000;
    add_emitter(s,e);
}

/* A flood of 2200 drops over 0.5 s fills the 2048-particle pool: its last
 * births are dropped, and the spray's droplets wait for free slots until
 * the flood expires at 2 s. */
static void build_full(Scene *s)
{
    study(s,0x0b1424,(ArgandVec3){0,10,22},0,-25);
    s->sim.floor.enabled = false;
    flow(s,(const ArgandFlowStage[]){{.transit_us=0,.residence_us=0}},1,(const ArgandSimRate[]){{0,1}},1);
    Emitter flood = stock_emitter(1,RAIN);
    flood.sim.count = 2200; flood.sim.running_us = 500000; flood.sim.position = (ArgandVec3){-5,9,0}; flood.sim.extent = (ArgandVec3){8,0,4};
    flood.sim.wind = flood.sim.wind_variation = (ArgandVec3){0,0,0}; flood.sim.life_min_us = flood.sim.life_max_us = 2000000;
    flood.sim.collision = false; flood.sim.deposit = false;
    add_emitter(s,flood);
    Emitter spray = stock_emitter(2,RAIN);
    spray.sim.count = 0; spray.sim.position = (ArgandVec3){6,7,0}; spray.sim.extent = (ArgandVec3){0,0,0}; spray.sim.spread = (ArgandVec3){.4,0,.4};
    spray.sim.velocity = (ArgandVec3){0,-3,0}; spray.sim.gravity = (ArgandVec3){0,-2,0}; spray.sim.drag = 0;
    spray.sim.wind = spray.sim.wind_variation = (ArgandVec3){0,0,0}; spray.sim.life_min_us = spray.sim.life_max_us = 1500000;
    spray.sim.collision = false; spray.sim.deposit = false;
    spray.sim.spray_flow = 1; spray.sim.spray_fraction = 1; spray.sim.particle_volume = .05;
    add_emitter(s,spray);
}

ArgandResult build_scene(Scene *s, const char *name, uint32_t width, uint32_t height)
{
    memset(s,0,sizeof(*s));
    s->name = name;
    s->width = width;
    s->height = height;
    s->sim.math = table_math;
    s->sim.wave_math = flow_math;
    s->sim.random = flow_random;
    /* The floor: collides, hidden, half blocks, 3-unit tiles. */
    s->sim.floor = (ArgandSimFloor){.enabled=true,.visible=false,.height=0,.restitution=.18,.friction=.65,.settle_speed=.6,
                                    .reentrain_speed=6,.cell_size=3,.alpha=.15,.evaporation=.04,.wetness_gain=.03,
                                    .deposits={.max_individual=256,.max_tiles=128,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE},
                                    .sampling=ARGAND_GLYPHS_HALF_BLOCK,.line_color=RGB(0x547b77),.matte_color=RGB(0x374238)};
    if (!strcmp(name,"float")) build_float(s);
    else if (!strcmp(name,"surface")) build_surface(s);
    else if (!strcmp(name,"flow")) build_flow(s);
    else if (!strcmp(name,"waterfall")) build_waterfall(s);
    else if (!strcmp(name,"channel")) build_channel(s);
    else if (!strcmp(name,"thickness")) build_thickness(s);
    else if (!strcmp(name,"foam")) build_foam(s);
    else if (!strcmp(name,"retention")) build_retention(s);
    else if (!strcmp(name,"relift")) build_relift(s);
    else if (!strcmp(name,"floor")) build_floor(s);
    else if (!strcmp(name,"rate")) build_rate(s);
    else if (!strcmp(name,"endings")) build_endings(s);
    else if (!strcmp(name,"ellipsoid")) build_ellipsoid(s);
    else if (!strcmp(name,"late")) build_late(s);
    else if (!strcmp(name,"full")) build_full(s);
    else return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

void scene_options(Scene *s, ArgandSimulationViewOptions *out)
{
    for (size_t i = 0; i < s->sim.emitter_count; ++i) {
        Emitter *e = &s->emitters[i];
        if (e->sim.collider_count) e->sim.colliders = e->colliders;
        weather_attach(e,&e->sim);
        if (e->algorithm == BURST) s->sim.painters.particles = weather_cores;
        s->emitter_list[i] = e->sim;
    }
    s->sim.triangles = s->triangles;
    s->sim.surfaces = s->surfaces;
    s->sim.thickness = s->thickness;
    s->sim.flows = s->flows;
    s->sim.sinks = s->sinks;
    s->sim.bodies = s->bodies;
    s->sim.emitters = s->emitter_list;
    *out = (ArgandSimulationViewOptions){.simulation=s->sim};
}


/* ---- The scene as a document ------------------------------------------ */

/* The simulation-view element of <argand/scene_simulation.h> holding this
 * scene as data; formulas are named: the float stream's callbacks
 * (examples/scene-json/streams/float.c). */
static void wnum(ArgandJsonWriter *w, const char *key, double v) { argand_json_write_key(w,key); argand_json_write_number(w,v); }
static void wint(ArgandJsonWriter *w, const char *key, uint64_t v) { argand_json_write_key(w,key); argand_json_write_number(w,(double)v); }
static void wbool(ArgandJsonWriter *w, const char *key, bool v) { argand_json_write_key(w,key); argand_json_write_bool(w,v); }
static void wtext(ArgandJsonWriter *w, const char *key, const char *v) { argand_json_write_key(w,key); argand_json_write_text(w,v); }
static void wcolor(ArgandJsonWriter *w, const char *key, ArgandRgba c)
{
    char text[8];
    snprintf(text,sizeof text,"#%02x%02x%02x",c.red,c.green,c.blue);
    wtext(w,key,text);
}
static void wvec(ArgandJsonWriter *w, const char *key, ArgandVec3 v)
{
    if (key) argand_json_write_key(w,key);
    argand_json_write_begin(w,'[');
    argand_json_write_number(w,v.x); argand_json_write_number(w,v.y); argand_json_write_number(w,v.z);
    argand_json_write_end(w);
}
static const char *const samplings[] = {"cell","half-block","braille","hybrid"};
static void wrules(ArgandJsonWriter *w, const char *key, const ArgandDepositRules *r)
{
    argand_json_write_key(w,key);
    argand_json_write_begin(w,'{');
    wint(w,"maxIndividual",r->max_individual); wint(w,"maxTiles",r->max_tiles);
    wtext(w,"overflow",r->overflow == ARGAND_DEPOSIT_MERGE_TO_TILE ? "merge-to-tile" : "reject");
    wint(w,"retentionUs",r->retention_us); wint(w,"fadeUs",r->fade_us);
    if (r->normal_agreement) wnum(w,"normalAgreement",r->normal_agreement);
    argand_json_write_end(w);
}

static int write_element(Scene *s, const char *path)
{
    ArgandSimulationViewOptions v;
    scene_options(s,&v);
    const ArgandSimulationOptions *o = &v.simulation;
    ArgandJsonWriter *w;
    if (argand_json_writer_create(NULL,0,&w) != ARGAND_RESULT_OK) return 1;
    argand_json_write_begin(w,'{');
    argand_json_write_key(w,"size");
    argand_json_write_begin(w,'[');
    argand_json_write_number(w,s->width); argand_json_write_number(w,s->height);
    argand_json_write_end(w);
    const Chrome *ch = &s->chrome;
    argand_json_write_key(w,"chrome");
    argand_json_write_begin(w,'{');
    wbool(w,"header",ch->header); wbool(w,"prompt",ch->prompt);
    if (ch->status) { wtext(w,"status",ch->status); wcolor(w,"statusColor",RGB(ch->status_color ? ch->status_color : 0x71c2bc)); }
    if (ch->node_label) {
        wtext(w,"nodeLabel",ch->node_label); wint(w,"nodeColor",ch->node_color); wnum(w,"pathSpeed",ch->path_speed);
        argand_json_write_key(w,"path");
        argand_json_write_begin(w,'[');
        for (size_t k = 0; k < ch->path_count; ++k) wvec(w,NULL,ch->path[k]);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w,"element");
    argand_json_write_begin(w,'{');
    wtext(w,"op","simulation-view");
    wcolor(w,"background",o->background);
    wtext(w,"sampling",samplings[o->sampling]);
    wtext(w,"meshSampling",samplings[o->mesh_sampling]);
    argand_json_write_key(w,"camera");
    argand_json_write_begin(w,'{');
    wvec(w,"position",o->camera.position); wnum(w,"yaw",o->camera.yaw); wnum(w,"pitch",o->camera.pitch);
    wnum(w,"roll",o->camera.roll); wnum(w,"fov",o->camera.fov); wnum(w,"span",o->camera.span);
    wbool(w,"orthographic",o->camera.orthographic); wint(w,"columns",o->camera.columns); wint(w,"rows",o->camera.rows);
    argand_json_write_end(w);
    const ArgandSimFloor *f = &o->floor;
    argand_json_write_key(w,"floor");
    argand_json_write_begin(w,'{');
    wbool(w,"enabled",f->enabled); wbool(w,"visible",f->visible); wnum(w,"height",f->height);
    wnum(w,"restitution",f->restitution); wnum(w,"friction",f->friction); wnum(w,"settleSpeed",f->settle_speed);
    wnum(w,"reentrainSpeed",f->reentrain_speed); wnum(w,"cellSize",f->cell_size); wnum(w,"alpha",f->alpha);
    wnum(w,"evaporation",f->evaporation); wnum(w,"wetnessGain",f->wetness_gain); wrules(w,"deposits",&f->deposits);
    wtext(w,"sampling",samplings[f->sampling]); wcolor(w,"lineColor",f->line_color); wcolor(w,"matteColor",f->matte_color);
    argand_json_write_end(w);
    argand_json_write_key(w,"triangles");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->triangle_count; ++i) {
        const ArgandSimTriangle *t = &o->triangles[i];
        argand_json_write_begin(w,'{');
        wvec(w,"a",t->vertices[0]); wvec(w,"b",t->vertices[1]); wvec(w,"c",t->vertices[2]);
        wcolor(w,"color",t->color); wnum(w,"alpha",t->alpha); if (t->surface) wint(w,"surface",t->surface);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w,"surfaces");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->surface_count; ++i) {
        const ArgandSimSurface *q = &o->surfaces[i];
        argand_json_write_begin(w,'{');
        wint(w,"id",q->id); wbool(w,"hidden",q->hidden); wbool(w,"passive",q->passive);
        argand_json_write_key(w,"response");
        argand_json_write_begin(w,'{');
        wnum(w,"wetnessGain",q->response.wetness_gain); wnum(w,"evaporation",q->response.evaporation);
        wnum(w,"thermalEvaporation",q->response.thermal_evaporation); wnum(w,"heatGain",q->response.heat_gain);
        wnum(w,"cooling",q->response.cooling);
        argand_json_write_end(w);
        wnum(w,"darkening",q->darkening); wnum(w,"heatStrength",q->heat_strength); wcolor(w,"heatColor",q->heat_color);
        wnum(w,"restitution",q->restitution); wnum(w,"friction",q->friction); wnum(w,"settleSpeed",q->settle_speed);
        wnum(w,"reentrainSpeed",q->reentrain_speed); wrules(w,"deposits",&q->deposits);
        if (q->wave_count) {
            argand_json_write_key(w,"waves");
            argand_json_write_begin(w,'[');
            for (size_t k = 0; k < q->wave_count; ++k) {
                argand_json_write_begin(w,'[');
                argand_json_write_number(w,q->waves[k].amplitude); argand_json_write_number(w,q->waves[k].kx);
                argand_json_write_number(w,q->waves[k].kz); argand_json_write_number(w,q->waves[k].omega);
                argand_json_write_number(w,q->waves[k].phase);
                argand_json_write_end(w);
            }
            argand_json_write_end(w);
        }
        if (q->foam) {
            wbool(w,"foam",true);
            argand_json_write_key(w,"foamOptions");
            argand_json_write_begin(w,'{');
            wnum(w,"sourceRate",q->foam_options.source_rate); wnum(w,"curvatureThreshold",q->foam_options.curvature_threshold);
            wnum(w,"decay",q->foam_options.decay); wnum(w,"impactGain",q->foam_options.impact_gain);
            argand_json_write_end(w);
            wcolor(w,"foamColor",q->foam_color);
            argand_json_write_key(w,"current");
            argand_json_write_begin(w,'[');
            argand_json_write_number(w,q->current.x); argand_json_write_number(w,q->current.y);
            argand_json_write_end(w);
        }
        if (q->water) {
            wbool(w,"water",true);
            argand_json_write_key(w,"waterOptions");
            argand_json_write_begin(w,'{');
            wnum(w,"capacity",q->water_options.capacity); wint(w,"evaporationUs",q->water_options.evaporation_us);
            wtext(w,"method",q->water_options.method == ARGAND_FLOW_STEP_EXPONENTIAL ? "step-exponential" : "uniformized");
            argand_json_write_end(w);
        }
        if (q->flow) { wint(w,"flow",q->flow); wint(w,"flowStage",q->flow_stage); wnum(w,"referenceFlux",q->reference_flux); }
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w,"thickness");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->thickness_count; ++i) {
        const ArgandSimThickness *t = &o->thickness[i];
        argand_json_write_begin(w,'{');
        wint(w,"surface",t->surface); wnum(w,"width",t->section.width); wnum(w,"speed",t->section.speed);
        wnum(w,"maximumDepth",t->section.maximum_depth);
        wtext(w,"arithmetic",t->section.arithmetic == ARGAND_FLOW_SECTION_BINARY64 ? "binary64" : "exact");
        wvec(w,"direction",t->direction);
        argand_json_write_key(w,"changes");
        argand_json_write_begin(w,'[');
        for (size_t k = 0; k < t->change_count; ++k) {
            argand_json_write_begin(w,'{');
            wint(w,"atUs",t->changes[k].at_us); wnum(w,"width",t->changes[k].width); wnum(w,"speed",t->changes[k].speed);
            argand_json_write_end(w);
        }
        argand_json_write_end(w);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w,"flows");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->flow_count; ++i) {
        const ArgandSimFlow *g = &o->flows[i];
        argand_json_write_begin(w,'{');
        wint(w,"id",g->id);
        argand_json_write_key(w,"stages");
        argand_json_write_begin(w,'[');
        for (size_t k = 0; k < g->stage_count; ++k) {
            argand_json_write_begin(w,'{');
            wint(w,"transitUs",g->stages[k].transit_us); wint(w,"residenceUs",g->stages[k].residence_us);
            argand_json_write_end(w);
        }
        argand_json_write_end(w);
        argand_json_write_key(w,"rates");
        argand_json_write_begin(w,'[');
        for (size_t k = 0; k < g->rate_count; ++k) {
            argand_json_write_begin(w,'{');
            wint(w,"atUs",g->rates[k].at_us); wnum(w,"rate",g->rates[k].rate);
            argand_json_write_end(w);
        }
        argand_json_write_end(w);
        wtext(w,"method",g->method == ARGAND_FLOW_STEP_EXPONENTIAL ? "step-exponential" : "uniformized");
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w,"sinks");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->sink_count; ++i) {
        const ArgandSimSink *k = &o->sinks[i];
        argand_json_write_begin(w,'{');
        wint(w,"surface",k->surface); wint(w,"flow",k->flow); wnum(w,"fraction",k->fraction); wnum(w,"capacity",k->capacity);
        wint(w,"evaporationUs",k->evaporation_us); wint(w,"createdUs",k->created_us);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_key(w,"bodies");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->body_count; ++i) {
        const ArgandSimBody *b = &o->bodies[i];
        argand_json_write_begin(w,'{');
        wint(w,"id",b->id); wint(w,"surface",b->surface); wnum(w,"radius",b->sphere.radius); wnum(w,"mass",b->sphere.mass);
        wnum(w,"fluidDensity",b->sphere.fluid_density); wnum(w,"gravity",b->sphere.gravity); wnum(w,"drag",b->sphere.drag);
        wvec(w,"position",b->position); wvec(w,"velocity",b->velocity); wcolor(w,"color",b->color);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    static const char *const shapes[] = {"box","point","sphere","disc","line","ellipsoid"};
    static const char *const contacts[] = {"settle","rest","splash"};
    static const char *const endings[] = {"drain","settle","dissolve","gust","quench","disperse"};
    static const char *const algorithms[] = {"leaf","rain","snow","cinder","burst","nova","arc"};
    argand_json_write_key(w,"emitters");
    argand_json_write_begin(w,'[');
    for (size_t i = 0; i < o->emitter_count; ++i) {
        const ArgandSimEmitter *e = &o->emitters[i];
        const Emitter *look = e->user;
        argand_json_write_begin(w,'{');
        wint(w,"id",e->id); wint(w,"seed",e->seed); wtext(w,"shape",shapes[e->shape]);
        if (e->rate > 0) wnum(w,"rate",e->rate); else wint(w,"count",e->count);
        wint(w,"cycles",e->cycles); wbool(w,"jitter",e->jitter); wint(w,"startUs",e->start_us); wint(w,"runningUs",e->running_us);
        wint(w,"gapUs",e->gap_us); wint(w,"lifeMinUs",e->life_min_us); wint(w,"lifeMaxUs",e->life_max_us);
        wvec(w,"position",e->position); wvec(w,"extent",e->extent); wvec(w,"velocity",e->velocity); wvec(w,"spread",e->spread);
        wvec(w,"gravity",e->gravity); wvec(w,"wind",e->wind); wvec(w,"windVariation",e->wind_variation);
        wvec(w,"shapeWeights",e->shape_weights); wnum(w,"drag",e->drag); wnum(w,"sizeMin",e->size_min); wnum(w,"sizeMax",e->size_max);
        wnum(w,"windScale",e->wind_scale); wnum(w,"windPeriod",e->wind_period);
        wbool(w,"flutter",(e->motion & ARGAND_SIM_FLUTTER) != 0); wbool(w,"thermal",(e->motion & ARGAND_SIM_THERMAL) != 0);
        wnum(w,"flutterHz",e->flutter_hz); wnum(w,"flutterAmount",e->flutter); wnum(w,"lift",e->lift); wnum(w,"heat",e->heat);
        wnum(w,"radius",e->radius); wbool(w,"collision",e->collision); wbool(w,"floor",e->floor); wbool(w,"wets",e->wets);
        wbool(w,"heats",e->heats); wbool(w,"deposit",e->deposit);
        argand_json_write_key(w,"colliders");
        argand_json_write_begin(w,'[');
        for (size_t k = 0; k < e->collider_count; ++k) argand_json_write_number(w,e->colliders[k]);
        argand_json_write_end(w);
        wtext(w,"contact",contacts[e->contact]); wint(w,"splashSteps",e->splash_steps); wtext(w,"ending",endings[e->ending]);
        wint(w,"tailUs",e->tail_us); wint(w,"stopUs",e->stop_us);
        if (e->spray_flow) {
            wint(w,"sprayFlow",e->spray_flow); wnum(w,"sprayFraction",e->spray_fraction);
            wnum(w,"particleVolume",e->particle_volume); wint(w,"sprayUs",e->spray_us);
        }
        wnum(w,"alpha",e->alpha); wint(w,"birthFadeUs",e->birth_fade_us); wint(w,"deathFadeUs",e->death_fade_us);
        wint(w,"trailUs",e->trail_us); wcolor(w,"color",e->color); wtext(w,"sampling",samplings[e->sampling]);
        argand_json_write_key(w,"painter");
        argand_json_write_begin(w,'{');
        wtext(w,"callback","float-weather");
        argand_json_write_key(w,"params");
        argand_json_write_begin(w,'{');
        wtext(w,"algorithm",algorithms[look->algorithm]); wvec(w,"tumble",look->tumble);
        wnum(w,"surfaceAlpha",look->surface_alpha); wnum(w,"vein",look->vein); wnum(w,"curl",look->curl);
        wnum(w,"backTint",look->back_tint); wbool(w,"twoSided",look->two_sided);
        if (look->orientation.x || look->orientation.y || look->orientation.z) wvec(w,"birthOrientation",look->orientation);
        if (look->near_distance || look->far_distance) {
            wnum(w,"nearDistance",look->near_distance); wnum(w,"farDistance",look->far_distance); wnum(w,"farFadeDistance",look->far_fade);
        }
        if (look->algorithm == BURST || look->algorithm == NOVA) wint(w,"topology",(uint64_t)look->topology);
        if (look->algorithm == NOVA) wint(w,"profile",(uint64_t)look->profile);
        if (look->algorithm == BURST) {
            wint(w,"coreUs",look->core_us); wint(w,"residualUs",look->residual_us); wnum(w,"glitterHz",look->glitter_hz);
            wnum(w,"glitterDepth",look->glitter_depth); wnum(w,"coreAlpha",look->core_alpha); wnum(w,"residualAlpha",look->residual_alpha);
        }
        argand_json_write_end(w);
        argand_json_write_end(w);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    wtext(w,"math","float-table-math");
    wtext(w,"waveMath","float-wave-math");
    wtext(w,"random","float-random");
    if (v.simulation.painters.particles == weather_cores) wtext(w,"painters","float-weather-cores");
    argand_json_write_end(w);
    argand_json_write_end(w);
    const ArgandByteView text = argand_json_writer_view(w);
    FILE *out = argand_json_writer_status(w) == ARGAND_RESULT_OK ? fopen(path,"w") : NULL;
    const int failed = !out || fwrite(text.data,1,text.count,out) != text.count;
    if (out && fclose(out)) return 1;
    argand_json_writer_destroy(w);
    return failed;
}

/* ---- Output ----------------------------------------------------------- */

static int dump_frame(const ArgandFrame *frame, const char *path)
{
    FILE *f = fopen(path,"w");
    if (!f) return 1;
    const ArgandCellSize size = argand_frame_size(frame);
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell) != ARGAND_RESULT_OK) { fclose(f); return 1; }
            uint32_t scalar = 32;
            const unsigned char *g = (const unsigned char *)cell.glyph.data;
            if (cell.glyph.count == 1) scalar = g[0];
            else if (cell.glyph.count == 2) scalar = (uint32_t)(g[0]&31)<<6 | (g[1]&63);
            else if (cell.glyph.count == 3) scalar = (uint32_t)(g[0]&15)<<12 | (uint32_t)(g[1]&63)<<6 | (g[2]&63);
            const ArgandRgba fg = cell.style.foreground, bg = cell.style.background;
            fprintf(f,"%u %u %u %u %u\n",x,y,scalar,(unsigned)(fg.red<<16|fg.green<<8|fg.blue),
                    (unsigned)(bg.red<<16|bg.green<<8|bg.blue));
        }
    return fclose(f) != 0;
}

static int dump_state(const ArgandSimulation *sim, const Scene *s, uint64_t time_us, const char *path)
{
    FILE *f = fopen(path,"w");
    if (!f) return 1;
    const unsigned long long t = (unsigned long long)time_us;
    int bad = 0;
    for (size_t b = 0; b < s->sim.body_count; ++b) {
        ArgandFloatSphere q;
        bad |= argand_simulation_body_state(sim,s->bodies[b].id,&q) != ARGAND_RESULT_OK;
        fprintf(f,"%llu body %u %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n",t,s->bodies[b].id,
                q.position.x,q.position.y,q.position.z,q.velocity.x,q.velocity.y,q.velocity.z,q.normal.x,q.normal.y,q.normal.z,
                q.immersion,q.buoyant_force);
    }
    for (uint32_t id = 1; id < MAX_SURFACES; ++id) {
        ArgandSurfaceResponse r;
        if (argand_simulation_surface_state(sim,id,&r) == ARGAND_RESULT_OK) fprintf(f,"%llu surface %u %.17g %.17g\n",t,id,r.wetness,r.heat);
    }
    double floor_wetness;
    bad |= argand_simulation_floor_wetness(sim,&floor_wetness) != ARGAND_RESULT_OK;
    if (s->study && s->sim.floor.enabled) fprintf(f,"%llu floor 0 %.17g\n",t,floor_wetness);
    size_t count = 0;
    bad |= argand_simulation_triangle_count(sim,&count) != ARGAND_RESULT_OK;
    for (size_t i = 0; i < count; ++i) {
        ArgandSimTriangle tri;
        ArgandFoamCell foam;
        ArgandFoamTransfer moved;
        ArgandWaterCell water;
        bad |= argand_simulation_triangle(sim,i,&tri) != ARGAND_RESULT_OK || argand_simulation_cell_state(sim,i,&foam,&moved,&water) != ARGAND_RESULT_OK;
        const ArgandSimSurface *q = NULL;
        for (size_t k = 0; k < s->sim.surface_count; ++k) if (s->surfaces[k].id == tri.surface) q = &s->surfaces[k];
        if (q && q->foam)
            fprintf(f,"%llu foam %zu %.17g %.17g %.17g %.17g %.17g %.17g\n",t,i,foam.density,foam.generated,foam.decayed,
                    foam.saturated,moved.incoming,moved.outgoing);
    }
    for (size_t i = 0; i < count; ++i) {
        ArgandSimTriangle tri;
        ArgandWaterCell water;
        bad |= argand_simulation_triangle(sim,i,&tri) != ARGAND_RESULT_OK || argand_simulation_cell_state(sim,i,NULL,NULL,&water) != ARGAND_RESULT_OK;
        const ArgandSimSurface *q = NULL;
        for (size_t k = 0; k < s->sim.surface_count; ++k) if (s->surfaces[k].id == tri.surface) q = &s->surfaces[k];
        if (!q || !q->water) continue;
        ArgandWaterCellSample w;
        bad |= argand_water_cell_sample(&q->water_options,&water,time_us,&w) != ARGAND_RESULT_OK;
        fprintf(f,"%llu water %zu %.17g %.17g %.17g\n",t,i,w.received,w.stored,w.wetness);
    }
    if (s->sim.flow_count) {
        ArgandFlowPort ports[ARGAND_FLOW_MAX_STAGES + 1];
        double retained[ARGAND_FLOW_MAX_STAGES];
        ArgandFlowSample flow = {.ports = ports, .retained = retained, .capacity = ARGAND_FLOW_MAX_STAGES};
        bad |= argand_simulation_flow_state(sim,1,time_us,&flow) != ARGAND_RESULT_OK;
        for (size_t k = 0; k <= s->flows[0].stage_count; ++k)
            fprintf(f,"%llu port %zu %.17g %.17g\n",t,k,flow.ports[k].volume,flow.ports[k].rate);
    }
    for (uint32_t id = 1; id < MAX_SURFACES; ++id) {
        double rate;
        ArgandFlowSection section;
        ArgandFlowSectionSample depth;
        if (argand_simulation_thickness_state(sim,id,time_us,&rate,&section,&depth) == ARGAND_RESULT_OK) {
            fprintf(f,"%llu thickness %u %.17g %.17g %.17g %.17g\n",t,id,rate,depth.depth,section.width,section.speed);
            for (size_t i = 0; i < count; ++i) {
                ArgandSimTriangle tri;
                bool shown;
                ArgandVec3 v[3];
                bad |= argand_simulation_triangle(sim,i,&tri) != ARGAND_RESULT_OK;
                if (tri.surface != id) continue;
                bad |= argand_simulation_facet(sim,i,time_us,&shown,v) != ARGAND_RESULT_OK;
                if (shown)
                    fprintf(f,"%llu triangle %zu %a %a %a %a %a %a %a %a %a\n",t,i,v[0].x,v[0].y,v[0].z,v[1].x,v[1].y,v[1].z,
                            v[2].x,v[2].y,v[2].z);
            }
        }
        double sink[3];
        if (argand_simulation_sink_state(sim,id,time_us,sink) == ARGAND_RESULT_OK)
            fprintf(f,"%llu sink %u %.17g %.17g %.17g\n",t,id,sink[0],sink[1],sink[2]);
    }
    return (fclose(f) != 0) | bad;
}

/* Live particles: id, emitter, phase, Q16
 * position and velocity, birth step, life; then deposits and tiles. */
static int dump_particles(const ArgandSimulation *sim, const char *path)
{
    FILE *f = fopen(path,"w");
    if (!f) return 1;
    static ArgandSimParticle particles[ARGAND_SIM_MAX_PARTICLES];
    size_t count = 0;
    if (argand_simulation_particles(sim,particles,ARGAND_SIM_MAX_PARTICLES,&count) != ARGAND_RESULT_OK) { fclose(f); return 1; }
    for (size_t i = 0; i < count; ++i) {
        const ArgandSimParticle *p = &particles[i];
        fprintf(f,"particle %u %llu %u %u",p->slot,(unsigned long long)p->id,p->emitter,p->phase);
        fprintf(f," %lld %lld %lld",(long long)llround(p->position.x*65536),(long long)llround(p->position.y*65536),
                (long long)llround(p->position.z*65536));
        fprintf(f," %lld %lld %lld",(long long)llround(p->velocity.x*65536),(long long)llround(p->velocity.y*65536),
                (long long)llround(p->velocity.z*65536));
        fprintf(f," %u %u\n",p->born_step,p->life_steps);
    }
    const ArgandDeposits *deposits = argand_simulation_deposits(sim);
    size_t slots = 0, tiles = 0;
    argand_deposits_capacity(deposits,&slots,&tiles);
    for (size_t i = 0; i < slots; ++i) {
        bool used;
        ArgandDeposit d;
        if (argand_deposits_get(deposits,i,&used,&d) != ARGAND_RESULT_OK) { fclose(f); return 1; }
        if (used) fprintf(f,"deposit %zu %llu %u %u %.17g %.17g %.17g %.17g %.17g %.17g\n",i,(unsigned long long)d.id,
                          d.group,d.surface,d.position.x,d.position.y,d.position.z,d.normal.x,d.normal.y,d.normal.z);
    }
    for (size_t i = 0; i < tiles; ++i) {
        bool used;
        ArgandDepositTile t;
        if (argand_deposits_tile(deposits,i,&used,&t) != ARGAND_RESULT_OK) { fclose(f); return 1; }
        if (!used) continue;
        fprintf(f,"tile %zu %u %u %llu %u",i,t.group,t.surface,(unsigned long long)t.key[0],t.count);
        for (int k = 0; k < 3; ++k) fprintf(f," %.17g %.17g %.17g",t.shape.vertices[k].x,t.shape.vertices[k].y,t.shape.vertices[k].z);
        fputc('\n',f);
    }
    return fclose(f) != 0;
}

typedef struct Outputs { const Scene *scene; ArgandTimeUs time; const char *dump, *state, *particles; } Outputs;

static ArgandResult use_frame(const ArgandFrame *frame, const ArgandSimulation *simulation, void *user)
{
    const Outputs *o = user;
    if (o->state && dump_state(simulation,o->scene,o->time,o->state)) return ARGAND_RESULT_TRANSPORT_FAILED;
    if (o->particles && dump_particles(simulation,o->particles)) return ARGAND_RESULT_TRANSPORT_FAILED;
    return o->dump && dump_frame(frame,o->dump) ? ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}

int main(int argc, char **argv)
{
    static Scene scene;
    const char *dump = NULL, *state = NULL, *particles = NULL, *element = NULL;
    uint64_t time_us = 0;
    uint32_t width = 160, height = 52;
    bool bare = false;
    if (argc == 8 && !strcmp(argv[1],"probe")) {
        /* One impact on fresh state: probe WET_GAIN HEAT_GAIN FOAM_GAIN SIZE SPEED HEAT. */
        const ArgandSurfaceResponseOptions r = {.wetness_gain=atof(argv[2]),.heat_gain=atof(argv[3])};
        const ArgandFoamOptions f = {.impact_gain=atof(argv[4])};
        ArgandSurfaceResponse st = {0};
        ArgandFoamCell foam = {0};
        if (argand_surface_response_wet(&r,&st,atof(argv[5])) != ARGAND_RESULT_OK ||
            argand_surface_response_heat(&r,&st,atof(argv[5]),atof(argv[7])) != ARGAND_RESULT_OK ||
            argand_foam_impact(&f,&foam,atof(argv[5]),atof(argv[6])) != ARGAND_RESULT_OK) return 1;
        printf("%.17g %.17g %.17g\n",st.wetness,st.heat,foam.generated);
        return 0;
    }
    if (argc < 2) goto usage;
    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i],"--bare")) { bare = true; continue; }
        if (i+1 >= argc) goto usage;
        if (!strcmp(argv[i],"--time")) time_us = strtoull(argv[++i],NULL,10);
        else if (!strcmp(argv[i],"--dump")) dump = argv[++i];
        else if (!strcmp(argv[i],"--state")) state = argv[++i];
        else if (!strcmp(argv[i],"--particles")) particles = argv[++i];
        else if (!strcmp(argv[i],"--element")) element = argv[++i];
        else if (!strcmp(argv[i],"--size")) {
            if (sscanf(argv[++i],"%ux%u",&width,&height) != 2 || width < 1 || height < 5) goto usage;
        } else goto usage;
    }
    if (build_scene(&scene,argv[1],width,height) != ARGAND_RESULT_OK) goto usage;
    if (bare) scene.chrome = (Chrome){0};
    if (element) return write_element(&scene,element);
    Outputs outputs = {&scene,time_us,dump,state,particles};
    const ArgandResult drawn = screen_frame(&scene,time_us,use_frame,&outputs);
    if (drawn != ARGAND_RESULT_OK) { fprintf(stderr,"scene failed (%d)\n",(int)drawn); return 1; }
    return 0;
usage:
    fputs("usage: surface_flow_float <float|surface|flow|waterfall|channel|thickness|foam|retention|relift|floor|rate|endings|ellipsoid|late> [--time US]"
          " [--size WxH] [--dump PATH] [--state PATH] [--particles PATH] [--bare] [--element PATH]\n",stderr);
    return 2;
}
