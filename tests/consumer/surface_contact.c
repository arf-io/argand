/* Flow stage responses, flow prisms, swept surface contacts, surface
 * and foam transport, checked against reference values recorded for the
 * same input. */
#include <argand/numeric.h>
#include <argand/simulation.h>
#include <argand/spatial_ribbon.h>

#include <math.h>
#include <stdio.h>

/* The Newton square root as an ArgandMath member. */
static double newton(void *user, double value) { (void)user; return argand_newton_sqrt(value); }
static const ArgandMath newton_math = {.square_root = newton};
static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c); ++failures; } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static bool same(ArgandVec3 a, ArgandVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
static bool near(double a, double b, double e) { return fabs(a-b) <= e; }

/* Three reservoirs behind delays, inlet 2, then 0.5 from 0.6 s, then 3
 * from 1.5 s, sampled at 3 s: reference volumes and rates per port. */
static void stage_response(void)
{
    const ArgandFlowStage stages[3] = {{.transit_us=200000,.residence_us=300000},{.transit_us=100000,.residence_us=150000},{.transit_us=0,.residence_us=400000}};
    const ArgandFlowInput inputs[3] = {{.begin_us=0,.end_us=600000,.rate=2},{.begin_us=600000,.end_us=1500000,.rate=.5},{.begin_us=1500000,.end_us=UINT64_MAX,.rate=3}};
    const ArgandFlow flow = {.stages=stages,.stage_count=3,.inputs=inputs,.input_count=3,.method=ARGAND_FLOW_STEP_EXPONENTIAL,.series_terms=0,.scaling_norm=0};
    static const double volume[4] = {0x1.899999999999ap+2,0x1.2a36ea9424e45p+2,0x1.f69d4b55b2a4ep+1,
                                     0x1.764ab19704dbcp+1};
    static const double rate[4] = {0x1.8000000000000p+1,0x1.7be73979b4b90p+1,0x1.74ac12b1be7fbp+1,
                                   0x1.40ce805cb2750p+1};
    ArgandFlowPort s_ports[4], u_ports[4];
    double s_retained[3], u_retained[3];
    ArgandFlowSample s = {.ports=s_ports,.retained=s_retained,.capacity=3};
    OK(argand_flow_sample(&flow,3000000,&s));
    for (int k = 0; k < 4; ++k) CHECK(s.ports[k].volume == volume[k] && s.ports[k].rate == rate[k]);
    /* The stock method agrees to rounding. */
    ArgandFlow stock = flow;
    stock.method = ARGAND_FLOW_UNIFORMIZED;
    ArgandFlowSample u = {.ports=u_ports,.retained=u_retained,.capacity=3};
    OK(argand_flow_sample(&stock,3000000,&u));
    for (int k = 0; k < 4; ++k) CHECK(near(u.ports[k].volume,volume[k],1e-12) && near(u.ports[k].rate,rate[k],1e-12));
    ArgandFlow bad = flow;
    bad.series_terms = 65;
    CHECK(argand_flow_sample(&bad,0,&s) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = flow;
    bad.method = (ArgandFlowMethod)7;
    CHECK(argand_flow_sample(&bad,0,&s) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A water cell evaporating by the same response: about exp(-t/tau). */
    const ArgandWaterCellOptions cell = {.capacity=1,.evaporation_us=500000,.method=ARGAND_FLOW_STEP_EXPONENTIAL};
    ArgandWaterCell water = {0};
    OK(argand_water_cell_receive(&cell,&water,.1,0));
    ArgandWaterCellSample w;
    OK(argand_water_cell_sample(&cell,&water,100000,&w));
    CHECK(near(w.stored,.1*exp(-.2),1e-15) && w.received == .1);
}

/* The reference flow-thickness volume over a two-segment ribbon at 0.7 s:
 * rate from a 0.25 s reservoir, depth = rate / (width * speed), each face
 * equal to the reference. */
static const ArgandWaterTriangle reference_prism[20] = {
    {.vertices={{0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.0000000000000p-1,-0x1.e3779b97f4a7dp-3},{-0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.0000000000000p-1,-0x1.e3779b97f4a7dp-3},{-0x1.0000000000000p+0,0x1.0000000000000p-1,0x1.e3779b97f4a7dp-3}}},
    {.vertices={{0x1.0000000000000p+0,0x1.0000000000000p-1,-0x1.e3779b97f4a7dp-3},{0x1.e4f92e2dff6ecp+0,0x1.999999999999ap-3,0x1.8d8368e90048ap+0},{-0x1.0000000000000p+0,0x1.0000000000000p-1,0x1.e3779b97f4a7dp-3}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0000000000000p-1,0x1.e3779b97f4a7dp-3},{0x1.e4f92e2dff6ecp+0,0x1.999999999999ap-3,0x1.8d8368e90048ap+0},{0x1.b06d1d2009138p-4,0x1.999999999999ap-3,0x1.393e4b8b7fdbbp+1}}},
    {.vertices={{0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1},{-0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,-0x1.e3779b97f4a7dp-3}}},
    {.vertices={{0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{-0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{-0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1}}},
    {.vertices={{0x1.0000000000000p+0,0x1.0000000000000p-1,-0x1.e3779b97f4a7dp-3},{0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,-0x1.e3779b97f4a7dp-3}}},
    {.vertices={{0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1},{0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,-0x1.e3779b97f4a7dp-3}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1},{-0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,0x1.e3779b97f4a7dp-3},{0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,-0x1.e3779b97f4a7dp-3}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0000000000000p+0,-0x1.8000000000000p+1},{-0x1.0000000000000p+0,0x1.0000000000000p-1,0x1.e3779b97f4a7dp-3},{-0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0000000000000p-1,0x1.e3779b97f4a7dp-3},{-0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,0x1.e3779b97f4a7dp-3},{-0x1.0000000000000p+0,0x1.8d6e5315bd492p+0,-0x1.8000000000000p+1}}},
    {.vertices={{0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,-0x1.e3779b97f4a7dp-3},{-0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,0x1.e3779b97f4a7dp-3},{0x1.e4f92e2dff6ecp+0,0x1.81430c91e0f8cp-1,0x1.8d8368e90048ap+0}}},
    {.vertices={{0x1.e4f92e2dff6ecp+0,0x1.999999999999ap-3,0x1.8d8368e90048ap+0},{0x1.0000000000000p+0,0x1.0000000000000p-1,-0x1.e3779b97f4a7dp-3},{0x1.e4f92e2dff6ecp+0,0x1.81430c91e0f8cp-1,0x1.8d8368e90048ap+0}}},
    {.vertices={{0x1.0000000000000p+0,0x1.0000000000000p-1,-0x1.e3779b97f4a7dp-3},{0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,-0x1.e3779b97f4a7dp-3},{0x1.e4f92e2dff6ecp+0,0x1.81430c91e0f8cp-1,0x1.8d8368e90048ap+0}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,0x1.e3779b97f4a7dp-3},{0x1.b06d1d2009138p-4,0x1.81430c91e0f8cp-1,0x1.393e4b8b7fdbbp+1},{0x1.e4f92e2dff6ecp+0,0x1.81430c91e0f8cp-1,0x1.8d8368e90048ap+0}}},
    {.vertices={{-0x1.0000000000000p+0,0x1.0000000000000p-1,0x1.e3779b97f4a7dp-3},{0x1.b06d1d2009138p-4,0x1.999999999999ap-3,0x1.393e4b8b7fdbbp+1},{-0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,0x1.e3779b97f4a7dp-3}}},
    {.vertices={{0x1.b06d1d2009138p-4,0x1.999999999999ap-3,0x1.393e4b8b7fdbbp+1},{0x1.b06d1d2009138p-4,0x1.81430c91e0f8cp-1,0x1.393e4b8b7fdbbp+1},{-0x1.0000000000000p+0,0x1.0d6e5315bd492p+0,0x1.e3779b97f4a7dp-3}}},
    {.vertices={{0x1.b06d1d2009138p-4,0x1.999999999999ap-3,0x1.393e4b8b7fdbbp+1},{0x1.e4f92e2dff6ecp+0,0x1.999999999999ap-3,0x1.8d8368e90048ap+0},{0x1.b06d1d2009138p-4,0x1.81430c91e0f8cp-1,0x1.393e4b8b7fdbbp+1}}},
    {.vertices={{0x1.e4f92e2dff6ecp+0,0x1.999999999999ap-3,0x1.8d8368e90048ap+0},{0x1.e4f92e2dff6ecp+0,0x1.81430c91e0f8cp-1,0x1.8d8368e90048ap+0},{0x1.b06d1d2009138p-4,0x1.81430c91e0f8cp-1,0x1.393e4b8b7fdbbp+1}}},
};

static void prism(void)
{
    const ArgandVec3 path[3] = {{0,1,-3},{0,.5,0},{1,.2,2}};
    const ArgandRibbonOptions ribbon = {.points=path,.count=3,.width=2,.math=&newton_math};
    ArgandVec3 v[12];
    size_t n;
    OK(argand_ribbon_triangles(&ribbon,v,12,&n));
    ArgandWaterTriangle sources[4];
    for (int i = 0; i < 4; ++i) sources[i] = (ArgandWaterTriangle){.vertices={v[3*i],v[3*i+1],v[3*i+2]}};
    const ArgandFlowStage stage = {.transit_us=0,.residence_us=250000};
    const ArgandFlowInput input = {.begin_us=0,.end_us=UINT64_MAX,.rate=1.3};
    const ArgandFlow flow = {.stages=&stage,.stage_count=1,.inputs=&input,.input_count=1,.method=ARGAND_FLOW_STEP_EXPONENTIAL,.series_terms=0,.scaling_norm=0};
    ArgandFlowPort ports[2];
    double retained[1];
    ArgandFlowSample s = {.ports=ports,.retained=retained,.capacity=1};
    OK(argand_flow_sample(&flow,700000,&s));
    const ArgandFlowSection section = {.width=1.7,.speed=1.3,.maximum_depth=.9,.arithmetic=ARGAND_FLOW_SECTION_BINARY64};
    ArgandFlowSectionSample depth;
    OK(argand_flow_section_sample(&section,s.ports[1].rate,&depth));
    CHECK(depth.depth == 0x1.1adca62b7a925p-1);
    ArgandFlowPrismFace faces[32];
    size_t count;
    CHECK(argand_flow_prism(sources,4,(ArgandVec3){0,1,0},.9,NULL,0,&count) == ARGAND_RESULT_INSUFFICIENT_BUFFER && count == 20);
    OK(argand_flow_prism(sources,4,(ArgandVec3){0,1,0},.9,faces,32,&count));
    for (size_t i = 0; i < count; ++i) {
        ArgandVec3 placed[3];
        OK(argand_flow_prism_place(&faces[i],(ArgandVec3){0,1,0},depth.depth,.9,placed));
        for (int k = 0; k < 3; ++k) CHECK(same(placed[k],reference_prism[i].vertices[k]));
    }
    CHECK(faces[0].role == ARGAND_FLOW_PRISM_BOTTOM && faces[4].role == ARGAND_FLOW_PRISM_TOP && faces[5].role == ARGAND_FLOW_PRISM_WALL);
    /* A closed surface has no boundary; a direction in a face plane fails. */
    const ArgandWaterTriangle flat = {.vertices={{0,0,0},{1,0,0},{0,0,1}}};
    CHECK(argand_flow_prism(&flat,1,(ArgandVec3){1,0,0},1,faces,32,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_flow_prism(&flat,1,(ArgandVec3){0,2,0},1,faces,32,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_flow_prism(&flat,1,(ArgandVec3){0,1,0},1,faces,32,&count));
    CHECK(count == 8);
}

static ArgandResult stop_on_second(void *user, const ArgandSurfaceHit *hit, ArgandVec3 velocity, ArgandVec3 resume,
                                   ArgandContactResponse *response)
{
    int *calls = user;
    (void)hit; (void)velocity; (void)resume;
    response->restitution = .5;
    response->friction = .25;
    if (++*calls == 2) response->action = ARGAND_CONTACT_STOP;
    return ARGAND_RESULT_OK;
}

static void contacts(void)
{
    /* A fixed floor and a wave field over it. */
    const ArgandSurfaceCollider floor[2] = {{.vertices={{-10,0,-10},{10,0,-10},{-10,0,10}},.surface=3,.waves=NULL,.wave_count=0},
                                            {.vertices={{10,0,-10},{10,0,10},{-10,0,10}},.surface=3,.waves=NULL,.wave_count=0}};
    ArgandSurfaceSweepOptions o = {.colliders=floor,.count=2,.math=&newton_math};
    bool found;
    ArgandSurfaceHit hit;
    OK(argand_surface_sweep(&o,(ArgandVec3){1,2,1},(ArgandVec3){1,-2,1},0,1,&found,&hit));
    CHECK(found && hit.fraction == .5 && same(hit.normal,(ArgandVec3){0,1,0}) && hit.surface == 3);
    CHECK(same(hit.position,(ArgandVec3){1,0,1}) && same(hit.surface_velocity,(ArgandVec3){0,0,0}));
    OK(argand_surface_sweep(&o,(ArgandVec3){1,2,1},(ArgandVec3){1,1,1},0,1,&found,&hit));
    CHECK(!found);
    /* A standing wave lifting the plane by 0.25 everywhere at t = 0: amplitude
     * 0.25, no spatial phase, omega 1 moving it at -0.25 sin(t). */
    const ArgandAngularWave wave = {.amplitude=.25,.kx=0,.kz=0,.omega=1,.phase=0};
    const ArgandSurfaceCollider lifted[1] = {{.vertices={{-10,0,-10},{10,0,-10},{-10,0,10}},.surface=4,.waves=&wave,.wave_count=1}};
    o = (ArgandSurfaceSweepOptions){.colliders=lifted,.count=1,.math=&newton_math};
    OK(argand_surface_sweep(&o,(ArgandVec3){-1,1,-1},(ArgandVec3){-1,-1,-1},0,1e-6,&found,&hit));
    CHECK(found && near(hit.fraction,.375,1e-9) && near(hit.position.y,.25,1e-8) && hit.surface == 4);
    CHECK(near(hit.normal.y,1,1e-12));
    /* Bounce, then stop on the second contact against two facing floors. */
    const ArgandSurfaceCollider box[2] = {{.vertices={{-10,0,-10},{10,0,-10},{-10,0,10}},.surface=1,.waves=NULL,.wave_count=0},
                                          {.vertices={{-10,1,-10},{-10,1,10},{10,1,-10}},.surface=2,.waves=NULL,.wave_count=0}};
    int calls = 0;
    const ArgandParticleSweepOptions p = {.sweep={.colliders=box,.count=2,.math=&newton_math},.max_contacts=0,.separation=0,.contact=stop_on_second,.user=&calls};
    ArgandParticleSweep result;
    OK(argand_particle_sweep(&p,(ArgandVec3){-2,.5,0},(ArgandVec3){1,-4,0},0,1,&result));
    CHECK(calls == 2 && result.stopped && result.contacts == 2);
    CHECK(near(result.velocity.x,.75,1e-15) && near(result.velocity.y,2,1e-15));
    CHECK(near(result.position.y,1-.001,1e-12));
    /* No contact: the free move. */
    calls = 0;
    OK(argand_particle_sweep(&p,(ArgandVec3){0,.5,0},(ArgandVec3){1,0,0},0,1,&result));
    CHECK(!result.contacts && same(result.position,(ArgandVec3){1,.5,0}));
}

static void foam(void)
{
    /* Two triangles sharing the diagonal of a unit square; current along +x. */
    const ArgandWaterTriangle t[2] = {{.vertices={{0,0,0},{0,0,1},{1,0,0}}},{.vertices={{1,0,0},{0,0,1},{1,0,1}}}};
    ArgandFoamCell cells[2] = {{.density=.5,.generated=.5,.decayed=0,.saturated=0},{.density=0,.generated=0,.decayed=0,.saturated=0}};
    ArgandFoamTransfer moved[2] = {{.incoming=0,.outgoing=0},{.incoming=0,.outgoing=0}};
    OK(argand_foam_transport(t,2,(ArgandPoint){1,0},cells,moved,120));
    /* Rate (1, 0) . (1, 1) / 0.5 = 2 per second through the diagonal. */
    CHECK(near(cells[0].density,.5-.5*2/120,1e-15) && near(cells[1].density,.5*2/120,1e-15));
    CHECK(moved[0].outgoing == moved[1].incoming && near(cells[0].density+cells[1].density,.5,1e-15));
    /* Against the current nothing moves back. */
    ArgandFoamCell back[2] = {{.density=0,.generated=0,.decayed=0,.saturated=0},{.density=.5,.generated=.5,.decayed=0,.saturated=0}};
    OK(argand_foam_transport(t,2,(ArgandPoint){1,0},back,NULL,120));
    CHECK(back[1].density == .5 && back[0].density == 0);
}

/* The facet normal normalized with the chosen square root. */
static void facets(void)
{
    const ArgandWaterFacet f = {.vertices={{0,0,0},{0,.3,1},{1,.7,0}},.vertical_velocity={0,0,0}};
    bool found;
    ArgandWaterSurfacePoint p, q;
    OK(argand_water_facets_sample_with(&f,1,(ArgandPoint){.2,.3},&newton_math,&found,&p));
    CHECK(found);
    OK(argand_water_facets_sample(&f,1,(ArgandPoint){.2,.3},&found,&q));
    const ArgandVec3 n = {.3*0-1*.7,1*1-0*0,0*.7-.3*1};
    const double inverse = 1/argand_newton_sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
    CHECK(p.normal.x == n.x*inverse && p.normal.y == n.y*inverse && p.normal.z == n.z*inverse);
    CHECK(p.height == q.height && near(p.normal.y,q.normal.y,1e-15));
}

int main(void)
{
    facets();
    stage_response();
    prism();
    contacts();
    foam();
    if (failures) fprintf(stderr,"%d failures\n",failures);
    return failures != 0;
}
