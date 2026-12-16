#include <argand/simulation.h>

#include <math.h>
#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c); ++failures; } } while (0)

static void facets(void)
{
    const ArgandWaterFacet low = {.vertices={{-1,0,-1},{1,0,-1},{-1,0,1}},.vertical_velocity={0,0,0}};
    const ArgandWaterFacet tilted = {.vertices={{-1,1,-1},{1,1,-1},{-1,3,1}},.vertical_velocity={1,2,3}};
    const ArgandWaterFacet both[2] = {low,tilted};
    bool found = true;
    ArgandWaterSurfacePoint p = {0};
    CHECK(argand_water_facets_sample(both,2,(ArgandPoint){5,5},&found,&p) == ARGAND_RESULT_OK && !found);
    CHECK(argand_water_facets_sample(both,2,(ArgandPoint){-.5,0},&found,&p) == ARGAND_RESULT_OK && found);
    CHECK(fabs(p.height-2) < 1e-12);                     /* The higher facet wins. */
    CHECK(p.normal.y > 0 && fabs(p.normal.z+sqrt(.5)) < 1e-12);
    CHECK(fabs(p.vertical_velocity-2.25) < 1e-12);       /* (1-u-v)*1 + u*2 + v*3 at u=.25, v=.5. */
    const ArgandWaterFacet flipped = {.vertices={{-1,0,-1},{-1,0,1},{1,0,-1}},.vertical_velocity={0,0,0}};
    CHECK(argand_water_facets_sample(&flipped,1,(ArgandPoint){-.5,-.5},&found,&p) == ARGAND_RESULT_OK && found && p.normal.y == 1);
    CHECK(argand_water_facets_sample(NULL,1,(ArgandPoint){0,0},&found,&p) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void sphere(void)
{
    /* Half submerged: buoyancy equals the weight of half the sphere. */
    const double r = .5, pi = 3.14159265358979323846;
    const ArgandFloatSphereOptions o = {.radius=r,.mass=1000*2*pi*r*r*r/3,.drag=3};
    const ArgandWaterSurfacePoint calm = {.height=0,.normal={0,1,0},.vertical_velocity=0};
    ArgandFloatSphere s = {.position={1,0,2}};
    CHECK(argand_float_sphere_step(&o,&s,&calm,0) == ARGAND_RESULT_OK);
    CHECK(fabs(s.immersion-.5) < 1e-12);
    CHECK(fabs(s.buoyant_force-o.mass*9.81) < 1e-9);
    CHECK(fabs(s.velocity.y) < 1e-12 && s.position.x == 1 && s.position.z == 2);
    /* Dry: free fall for one step at 60 steps per second. */
    ArgandFloatSphere d = {.position={0,5,0}};
    CHECK(argand_float_sphere_step(&o,&d,NULL,60) == ARGAND_RESULT_OK);
    CHECK(d.immersion == 0 && fabs(d.velocity.y+9.81/60) < 1e-15 && d.normal.y == 1);
    /* Drag pulls toward the surface speed, harder when deeper. */
    const ArgandWaterSurfacePoint rising = {.height=0,.normal={0,1,0},.vertical_velocity=2};
    ArgandFloatSphere a = {.position={0,0,0}}, b = {.position={0,-.4,0}};
    CHECK(argand_float_sphere_step(&o,&a,&rising,0) == ARGAND_RESULT_OK && argand_float_sphere_step(&o,&b,&rising,0) == ARGAND_RESULT_OK);
    CHECK(a.velocity.y > 0 && b.velocity.y > a.velocity.y);
    const ArgandFloatSphereOptions bad = {.radius=-1};
    ArgandFloatSphere keep = s;
    CHECK(argand_float_sphere_step(&bad,&s,&calm,0) == ARGAND_RESULT_INVALID_ARGUMENT && s.position.y == keep.position.y);
    CHECK(argand_float_sphere_step(&o,&s,&calm,-1) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void response(void)
{
    const ArgandSurfaceResponseOptions o = {.wetness_gain=.05,.evaporation=.025,.thermal_evaporation=.1,.heat_gain=.3,.cooling=.06};
    ArgandSurfaceResponse s = {0};
    CHECK(argand_surface_response_wet(&o,&s,2) == ARGAND_RESULT_OK && fabs(s.wetness-.1) < 1e-15);
    CHECK(argand_surface_response_heat(&o,&s,1,.5) == ARGAND_RESULT_OK && fabs(s.heat-.15) < 1e-15);
    CHECK(argand_surface_response_step(&o,&s,0) == ARGAND_RESULT_OK);
    CHECK(fabs(s.wetness-(.1-(.025+.1*.15)/120)) < 1e-15);  /* Evaporation reads the heat before cooling. */
    CHECK(fabs(s.heat-(.15-.06/120)) < 1e-15);
    CHECK(argand_surface_response_add(&s,5,-5) == ARGAND_RESULT_OK && s.wetness == 1 && s.heat == 0);
    for (int i = 0; i < 100000; ++i) argand_surface_response_step(&o,&s,120);
    CHECK(s.wetness == 0 && s.heat == 0);
    CHECK(argand_surface_response_step(NULL,&s,0) == ARGAND_RESULT_INVALID_ARGUMENT);
}

static void foam(void)
{
    const ArgandFoamOptions o = {.source_rate=.6,.curvature_threshold=.01,.decay=.5,.impact_gain=.08};
    ArgandFoamCell c = {0};
    CHECK(argand_foam_impact(&o,&c,.05,-10) == ARGAND_RESULT_OK && fabs(c.density-.08*.05*.05*10) < 1e-15);
    CHECK(argand_foam_add(&c,3) == ARGAND_RESULT_OK && c.density == 1 && c.saturated > 2);
    for (int i = 0; i < 600; ++i) CHECK(argand_foam_step(&o,&c,(i % 2) ? .5 : -.2,0) == ARGAND_RESULT_OK);
    CHECK(c.density > 0 && c.density < 1);
    CHECK(fabs(c.generated-c.density-c.decayed-c.saturated) < 1e-12);
    ArgandFoamCell flat = {0};
    CHECK(argand_foam_step(&o,&flat,.009,0) == ARGAND_RESULT_OK && flat.generated == 0);
}

static void shade(void)
{
    const ArgandSurfaceResponseShade s = {.wetness=.5,.darkening=.5,.wet_color={0,0,0,255},.heat=1,.heat_strength=.5,
                              .heat_color={255,136,68,255},.foam=0};
    ArgandRgba out;
    CHECK(argand_surface_response_shade(&s,(ArgandRgba){200,100,51,184},&out) == ARGAND_RESULT_OK);
    /* 200 -> 150 -> 202.5 rounds to 203; 100 -> 75 -> 105.5 -> 106; 51 -> 38.25 -> 38 -> 53. */
    CHECK(out.red == 203 && out.green == 106 && out.blue == 53 && out.alpha == 184);
    const ArgandSurfaceResponseShade none = {0};
    CHECK(argand_surface_response_shade(&none,(ArgandRgba){1,2,3,4},&out) == ARGAND_RESULT_OK && out.red == 1 && out.blue == 3);
}

static void water(void)
{
    const ArgandWaterCellOptions o = {.capacity=.5,.evaporation_us=500000};
    ArgandWaterCell c = {0};
    ArgandWaterCellSample s;
    CHECK(argand_water_cell_receive(&o,&c,.1,100000) == ARGAND_RESULT_OK && c.stored == .1 && c.at_us == 100000);
    CHECK(argand_water_cell_sample(&o,&c,200000,&s) == ARGAND_RESULT_OK);
    CHECK(fabs(s.stored-.1*exp(-.2)) < 1e-15 && s.received == .1 && fabs(s.wetness-.2*exp(-.2)) < 1e-15);
    CHECK(argand_water_cell_receive(&o,&c,1,200000) == ARGAND_RESULT_OK && fabs(c.received-1.1) < 1e-15);
    CHECK(argand_water_cell_sample(&o,&c,200000,&s) == ARGAND_RESULT_OK && s.wetness == 1);
    CHECK(argand_water_cell_sample(&o,&c,100,&s) == ARGAND_RESULT_WRONG_PHASE);
    const ArgandWaterCellOptions keep = {0};
    ArgandWaterCell k = {.stored=.25};
    CHECK(argand_water_cell_sample(&keep,&k,9000000,&s) == ARGAND_RESULT_OK && s.stored == .25 && s.wetness == .25);
}

int main(void)
{
    water();
    facets();
    sphere();
    response();
    foam();
    shade();
    if (failures) fprintf(stderr,"%d failures\n",failures);
    return failures != 0;
}
