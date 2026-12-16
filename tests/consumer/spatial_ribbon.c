#include <argand/numeric.h>
#include <argand/spatial_ribbon.h>

#include <math.h>
#include <stdio.h>

static int failures;
/* The Newton square root as an ArgandMath member. */
static double newton(void *user, double value) { (void)user; return argand_newton_sqrt(value); }
static const ArgandMath newton_math = {.square_root = newton};
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#c); ++failures; } } while (0)

static bool near(ArgandVec3 a, double x, double y, double z)
{
    return fabs(a.x-x) < 1e-12 && fabs(a.y-y) < 1e-12 && fabs(a.z-z) < 1e-12;
}

static bool same(ArgandVec3 a, ArgandVec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

/* Reference vertices for this input, bit for bit, with the Newton
 * square root. */
static const struct { size_t index; ArgandVec3 v; } open_curve[] = {
    {1,{-0x1.e7e0b038c09ffp-4,0x0.0p+0,0x1.f1428c39d8057p-2}},
    {7,{0x1.29abb1c02d9fcp-2,0x0.0p+0,0x1.60d01ec9e34e8p-1}},
    {44,{0x1.25ef685e39391p+2,-0x1.26e978d4fdf3bp-5,0x1.5e5bf4f85c652p+1}},
    {89,{0x1.1820b2390bfe2p+3,0x1.0000000000000p-1,0x1.254fb3350508cp+1}},
}, closed_curve[] = {
    {0,{-0x1.0fbd069913817p+2,0x1.0000000000000p+0,-0x1.a58f556b36420p+1}},
    {50,{0x1.436e0bb1e4132p+2,0x1.0000000000000p+0,-0x1.be70e6076fb8dp+0}},
    {121,{-0x1.8b50004513831p+1,0x1.0000000000000p+0,0x1.927fed9f2c01cp+1}},
    {167,{-0x1.0fbd069913817p+2,0x1.0000000000000p+0,-0x1.a58f556b36420p+1}},
};

static void curves(void)
{
    static ArgandVec3 v[512];
    size_t count = 0;
    const ArgandVec3 path[4] = {{0,0,0},{3,0,1},{5,0,4},{9,.5,3}};
    const double widths[4] = {1,2,.5,1.5};
    ArgandRibbonOptions o = {.points=path,.count=4,.widths=widths,.interpolation=ARGAND_RIBBON_CATMULL_ROM,.subdivisions=5,
                             .math=&newton_math};
    CHECK(argand_ribbon_triangles(&o,v,512,&count) == ARGAND_RESULT_OK && count == 90);
    for (size_t i = 0; i < sizeof open_curve/sizeof *open_curve; ++i) CHECK(same(v[open_curve[i].index],open_curve[i].v));
    /* Sample 0 of each segment is the control point; the curve ends on the last point. */
    const ArgandVec3 loop[4] = {{-4,1,-3},{4,1,-3.5},{3.5,1,4},{-4,1,3}};
    ArgandRibbonOptions c = {.points=loop,.count=4,.width=.75,.closed=true,.interpolation=ARGAND_RIBBON_CATMULL_ROM,
                             .subdivisions=7,.math=&newton_math};
    CHECK(argand_ribbon_triangles(&c,v,512,&count) == ARGAND_RESULT_OK && count == 168);
    for (size_t i = 0; i < sizeof closed_curve/sizeof *closed_curve; ++i) CHECK(same(v[closed_curve[i].index],closed_curve[i].v));
    /* Default subdivisions are 8; linear rejects subdivisions; at most 64. */
    c.subdivisions = 0;
    CHECK(argand_ribbon_triangles(&c,NULL,0,&count) == ARGAND_RESULT_INSUFFICIENT_BUFFER && count == 4*8*6);
    c.subdivisions = 65;
    CHECK(argand_ribbon_triangles(&c,NULL,0,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    c.subdivisions = 2;
    c.interpolation = ARGAND_RIBBON_LINEAR;
    CHECK(argand_ribbon_triangles(&c,NULL,0,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A two-point open curve repeats its ends as controls: it stays on the line, eased. */
    const ArgandVec3 straight[2] = {{0,0,0},{4,0,0}};
    ArgandRibbonOptions s = {.points=straight,.count=2,.interpolation=ARGAND_RIBBON_CATMULL_ROM,.subdivisions=4};
    CHECK(argand_ribbon_triangles(&s,v,512,&count) == ARGAND_RESULT_OK && count == 24);
    CHECK(near(v[2],.8125,0,-.5) && near(v[8],2,0,-.5) && near(v[23],4,0,-.5));
}

int main(void)
{
    curves();
    /* A closed square rim, one unit wide: mitred corners at +-9.5 and +-8.5. */
    const ArgandVec3 square[4] = {{-9,1,-9},{9,1,-9},{9,1,9},{-9,1,9}};
    ArgandRibbonOptions o = {.points=square,.count=4,.closed=true};
    size_t count = 0;
    ArgandVec3 v[24];
    CHECK(argand_ribbon_triangles(&o,NULL,0,&count) == ARGAND_RESULT_INSUFFICIENT_BUFFER && count == 24);
    CHECK(argand_ribbon_triangles(&o,v,24,&count) == ARGAND_RESULT_OK);
    CHECK(near(v[0],-9.5,1,-9.5) && near(v[1],-8.5,1,-8.5) && near(v[2],9.5,1,-9.5));
    CHECK(near(v[3],-8.5,1,-8.5) && near(v[4],8.5,1,-8.5) && near(v[5],9.5,1,-9.5));
    CHECK(near(v[18],-9.5,1,9.5) && near(v[20],-9.5,1,-9.5));    /* The last segment closes the loop. */
    /* Open: end points are not mitred; per-point widths. */
    const ArgandVec3 path[3] = {{0,0,0},{2,0,0},{2,0,2}};
    const double widths[3] = {2,1,4};
    ArgandRibbonOptions open = {.points=path,.count=3,.widths=widths};
    CHECK(argand_ribbon_triangles(&open,v,24,&count) == ARGAND_RESULT_OK && count == 12);
    CHECK(near(v[0],0,0,-1) && near(v[1],0,0,1));               /* side = up x tangent = (0,0,-1) */
    CHECK(near(v[2],2.5,0,-.5));                                 /* mitre of half-width .5 at the corner */
    CHECK(near(v[10],0,0,2) && near(v[11],4,0,2));
    /* Failures. */
    const ArgandVec3 vertical[2] = {{0,0,0},{0,3,0}};
    ArgandRibbonOptions bad = {.points=vertical,.count=2};
    CHECK(argand_ribbon_triangles(&bad,v,24,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandVec3 back[3] = {{0,0,0},{2,0,0},{0,0,0}};
    bad = (ArgandRibbonOptions){.points=back,.count=3};
    CHECK(argand_ribbon_triangles(&bad,v,24,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandVec3 sharp[3] = {{0,0,0},{4,0,0},{0,0,.2}};
    bad = (ArgandRibbonOptions){.points=sharp,.count=3};
    CHECK(argand_ribbon_triangles(&bad,v,24,&count) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad.miter_limit = 100;
    CHECK(argand_ribbon_triangles(&bad,v,24,&count) == ARGAND_RESULT_OK);
    if (failures) fprintf(stderr,"%d failures\n",failures);
    return failures != 0;
}
