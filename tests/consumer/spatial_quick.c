/* The 3D raster answers most samples in pairs of doubles and leaves the doubtful ones to exact arithmetic; argand_spatial_pick
 * uses exact arithmetic for every value. This draws random scenes (ordinary ones, ones on a coarse lattice so that rays
 * pass through corners and edges and triangles share planes, slivers, the same triangle twice, and sizes too large or
 * small for pairs) and requires the fragments of every sample, front to back, to be what picking gives: the same
 * triangles in the same order, and the same depth, position, weights and coordinates to the last bit. */
#include <argand/spatial_mesh.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"spatial quick line %d: %s\n",__LINE__,#condition); return 1; \
} } while (0)

enum { SIDE = 16, MOST = 14 };          /* A power of two, so a sample's place on the screen is a double. */
typedef struct Seen { ArgandSpatialFragment fragments[SIDE*SIDE][MOST]; size_t count[SIDE*SIDE]; } Seen;
static Seen seen;
static uint64_t state = 0x9e3779b97f4a7c15u;

static double random_unit(void)
{
    state ^= state << 13; state ^= state >> 7; state ^= state << 17;
    return (double)(state >> 11)/9007199254740992.0;
}
static double between(double a, double b) { return a+(b-a)*random_unit(); }

static ArgandResult note(void *user, const ArgandSpatialFragment *fragment, ArgandRgba *color)
{
    (void)user; (void)color;
    const size_t at = (size_t)fragment->sample.y*SIDE+(size_t)fragment->sample.x;
    if (seen.count[at] == MOST) return ARGAND_RESULT_OUT_OF_RANGE;
    seen.fragments[at][seen.count[at]++] = *fragment;
    return ARGAND_RESULT_OK;
}

enum { ORDINARY, LATTICE, SLIVERS, TWICE, LARGE, SMALL, KINDS };

static ArgandVec3 corner(int kind)
{
    if (kind == LATTICE) return (ArgandVec3){floor(between(-3,4))/2,floor(between(-3,4))/2,-floor(between(1,5))/2};
    const double size = kind == LARGE ? 1e70 : kind == SMALL ? 1e-70 : 1;
    return (ArgandVec3){between(-3,3)*size,between(-3,3)*size,-between(.5,6)*size};
}

static int scene(int kind, ArgandSpatialProjectionKind projection, size_t *fragments, size_t *shared)
{
    ArgandSpatialVertex vertices[3*MOST];
    ArgandSpatialFace faces[MOST];
    ArgandSpatialPickTriangle triangles[MOST];
    const double size = kind == LARGE ? 1e70 : kind == SMALL ? 1e-70 : 1;
    for (uint32_t i = 0; i < MOST; ++i) {
        for (uint32_t j = 0; j < 3; ++j) {
            ArgandVec3 at = corner(kind);
            if (kind == SLIVERS && j) {         /* The other corners nearly on one line from the first. */
                const ArgandVec3 first = vertices[3*i].position;
                const double far = j == 1 ? 1 : between(.2,2);
                if (j == 2) at = vertices[3*i+1].position;
                at = (ArgandVec3){first.x+(at.x-first.x)*far+between(-1,1)*1e-13,first.y+(at.y-first.y)*far,at.z};
            }
            if (kind == LATTICE && i % 2) at.z = -2;     /* Half of them in one plane. */
            if (kind == TWICE && i % 2) at = vertices[3*(i-1)+(j+1)%3].position;
            vertices[3*i+j] = (ArgandSpatialVertex){.position=at,.uv={at.x,at.y}};
            faces[i].indices[j] = 3*i+j;
            triangles[i].view[j] = at;
        }
        faces[i].primitive_id = triangles[i].primitive_id = i;
        triangles[i].object_id = 7;
    }
    ArgandSpatialMesh *mesh;
    CHECK(argand_spatial_mesh_create(NULL,&(ArgandSpatialMeshData){.vertices=vertices,.vertex_count=3*MOST,.faces=faces,
                                                                   .face_count=MOST},&mesh) == ARGAND_RESULT_OK);
    const ArgandSpatialMeshInstance instance = {.mesh=mesh,.object_id=7,.tint={90,120,200,100}};
    ArgandSpatialRasterOptions options = {
        .projection={.kind=projection,.half_width=projection == ARGAND_SPATIAL_PERSPECTIVE ? .75 : 2*size,
                     .half_height=projection == ARGAND_SPATIAL_PERSPECTIVE ? .6 : 1.5*size,
                     .near_depth=.5*size,.far_depth=5*size},
        .samples={SIDE,SIDE},.layers=16,.shade=note,.light={.direction={.3,-1,-.4},.ambient=.2}};
    memset(&seen,0,sizeof(seen));
    ArgandSpatialRaster *raster;
    CHECK(argand_spatial_rasterize(NULL,&options,&instance,1,&raster) == ARGAND_RESULT_OK);
    for (int y = 0; y < SIDE; ++y)
        for (int x = 0; x < SIDE; ++x) {
            const ArgandSpatialScreen screen = {(2*x+1-SIDE)/(double)SIDE,(SIDE-2*y-1)/(double)SIDE};
            const size_t at = (size_t)y*SIDE+(size_t)x;
            ArgandSpatialPickTriangle left[MOST];
            memcpy(left,triangles,sizeof(left));
            size_t count = MOST;
            double before = -1;
            for (size_t k = 0;; ++k) {
                bool hit;
                ArgandSpatialHit want;
                CHECK(argand_spatial_pick(&options.projection,screen,left,count,&hit,&want) == ARGAND_RESULT_OK);
                if (!hit) { CHECK(k == seen.count[at]); break; }
                CHECK(k < seen.count[at]);
                const ArgandSpatialFragment *got = &seen.fragments[at][k];
                CHECK(got->primitive_id == want.primitive_id && got->depth == want.depth);
                CHECK(got->view.x == want.view.x && got->view.y == want.view.y && got->view.z == want.view.z);
                CHECK(got->weights.x == want.weights.x && got->weights.y == want.weights.y && got->weights.z == want.weights.z);
                CHECK(got->uv.x == want.view.x && got->uv.y == want.view.y);
                *shared += want.depth == before;
                before = want.depth;
                ++*fragments;
                for (size_t i = want.triangle_index; i+1 < count; ++i) left[i] = left[i+1];
                --count;
            }
        }
    argand_spatial_raster_destroy(raster);
    argand_spatial_mesh_destroy(mesh);
    return 0;
}

int main(void)
{
    static const char *names[KINDS] = {"ordinary","lattice","slivers","twice","large","small"};
    for (int kind = 0; kind < KINDS; ++kind) {
        size_t fragments = 0, shared = 0;
        for (int round = 0; round < 24; ++round)
            if (scene(kind,round % 3 ? ARGAND_SPATIAL_PERSPECTIVE : ARGAND_SPATIAL_ORTHOGRAPHIC,&fragments,&shared)) {
                fprintf(stderr,"in scene %d of the %s kind\n",round,names[kind]);
                return 1;
            }
        CHECK(fragments > 500);
        printf("spatial quick: %s, %zu fragments are the exact ones, %zu at the depth of the one before\n",names[kind],fragments,shared);
        if (kind == LATTICE || kind == TWICE) CHECK(shared > 100);
    }
    return 0;
}
