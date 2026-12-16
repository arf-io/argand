/* Three catalogue screens, drawn whole:
 *   atlas/floor  three resting leaves (ovate, maple, lanceolate) over the
 *                half-block floor, orthographic, on the plasma sky
 *   atlas/field  silk-tide and opal-fronts (SDK surface fields) blended into
 *                the plasma samples under 180 stars, with a drafted prompt
 *   atlas/emitter  autumn leaves from the SDK's stepped snow over the floor
 * A leaf is drawn as an outline of 32 strokes
 * and a blade fan (braille body), a midrib and three vein pairs. */
#include "scene.h"

#include "source/look_math.h"

#include <string.h>

/* ---- Leaves --------------------------------------- */

typedef struct Leaf {
    ArgandVec3 position; double size, yaw, roll, pitch, curl, vein, surface; int shape;
    bool on_floor;               /* Lying on the floor: laid into its plane. */
} Leaf;

static ArgandVec3 leaf_vertex(const Leaf *l, double x, double y)
{
    double vx = x * l->size, vy = y * l->size, vz = l->curl * x * x * l->size;
    const double X = vx * look_cos(l->yaw) - vy * look_sin(l->yaw), Y = vx * look_sin(l->yaw) + vy * look_cos(l->yaw);
    vx = X;
    vy = Y * look_cos(l->roll) - vz * look_sin(l->roll);
    vz = Y * look_sin(l->roll) + vz * look_cos(l->roll);
    const double px = vx * look_cos(l->pitch) + vz * look_sin(l->pitch), pz = -vx * look_sin(l->pitch) + vz * look_cos(l->pitch);
    /* The floor's basis: tangent +X, bitangent -Z, normal +Y. */
    if (l->on_floor) return (ArgandVec3){l->position.x + px, l->position.y + pz, l->position.z - vy};
    return (ArgandVec3){l->position.x + px, l->position.y + vy, l->position.z + pz};
}

static ArgandResult draw_leaf(ArgandLayerRaster *r, const ArgandLayerCamera *view, const Leaf *l, uint32_t color, double alpha,
                              uint32_t owner)
{
    const ArgandLayerTag outline = {.owner = owner, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_SAMPLE_BRAILLE};
    const ArgandLayerTag blade = {.owner = owner, .role = ARGAND_LAYER_BLADE, .priority = 2, .sampling = ARGAND_SAMPLE_BRAILLE};
    if (!l->on_floor && look_cos(l->roll) * look_cos(l->pitch) < 0) color = look_mix(color, 0xbcaa7c, .3);
    ArgandVec3 previous = {0, 0, 0};
    ArgandResult s = ARGAND_RESULT_OK;
    for (int k = 0; k <= 32 && s == ARGAND_RESULT_OK; ++k) {
        const double a = k * 360.0 / 32, lobe = l->shape == 1 ? (.8 + .28 * look_cos(a * 5)) : 1;
        double x = look_sin(a) * .48 * look_sin(a * .5) * lobe;
        const double y = look_cos(a);
        if (l->shape == 2) x *= .42;
        const ArgandVec3 v = leaf_vertex(l, x, y);
        if (k) {
            s = argand_layer_raster_line(r, view, previous, v, (ArgandLayerInk){.color = rgb(color), .alpha = alpha, .tag = outline});
            const ArgandVec3 fan[3] = {l->position, previous, v};
            if (s == ARGAND_RESULT_OK)
                s = argand_layer_raster_triangle(r, view, fan, (ArgandLayerInk){.color = rgb(look_mix(color, 0x221712, .4)),
                                                                                .alpha = alpha * l->surface, .tag = blade});
        }
        previous = v;
    }
    if (s == ARGAND_RESULT_OK)
        s = argand_layer_raster_line(r, view, leaf_vertex(l, 0, -1.3), leaf_vertex(l, 0, .85),
                                     (ArgandLayerInk){.color = rgb(look_mix(color, 0xdfcd9c, .2)), .alpha = alpha, .tag = outline});
    for (int k = 0; k < 3 && s == ARGAND_RESULT_OK; ++k) {
        const double y = -.4 + k * .45;
        for (int sign = -1; sign <= 1 && s == ARGAND_RESULT_OK; sign += 2)
            s = argand_layer_raster_line(r, view, leaf_vertex(l, 0, y - .16), leaf_vertex(l, sign * .3, y + .08),
                                         (ArgandLayerInk){.color = rgb(color), .alpha = alpha * l->vein, .tag = outline});
    }
    return s;
}

/* The visible floor: a 21 x 21 grid of lines and two
 * translucent triangles at the floor's height, owner 1, in the floor's
 * sampling. In braille the grid lines own their dot detail below other
 * detail owners; the matte never does. */
ArgandResult floor_draw(ArgandLayerRaster *r, const ArgandLayerCamera *view, double h, double alpha, ArgandSamplingMode sampling)
{
    const ArgandLayerTag tag = {.owner = 1, .role = ARGAND_LAYER_FILL, .priority = 0, .sampling = sampling};
    const ArgandLayerTag grid = sampling == ARGAND_SAMPLE_BRAILLE ? (ArgandLayerTag){.owner = 1, .role = ARGAND_LAYER_DETAIL, .priority = 1, .sampling = sampling} : tag;
    ArgandResult s = ARGAND_RESULT_OK;
    for (int i = -10; i <= 10 && s == ARGAND_RESULT_OK; i++) {
        s = argand_layer_raster_line(r, view, (ArgandVec3){i * 5, h, -50}, (ArgandVec3){i * 5, h, 50}, (ArgandLayerInk){.color = rgb(0x547b77), .alpha = alpha, .tag = grid});
        if (s == ARGAND_RESULT_OK)
            s = argand_layer_raster_line(r, view, (ArgandVec3){-50, h, i * 5}, (ArgandVec3){50, h, i * 5}, (ArgandLayerInk){.color = rgb(0x547b77), .alpha = alpha, .tag = grid});
    }
    const ArgandVec3 a[3] = {{-50, h, -50}, {50, h, -50}, {50, h, 50}}, b[3] = {{-50, h, -50}, {50, h, 50}, {-50, h, 50}};
    if (s == ARGAND_RESULT_OK) s = argand_layer_raster_triangle(r, view, a, (ArgandLayerInk){.color = rgb(0x374238), .alpha = alpha * .18, .tag = tag});
    if (s == ARGAND_RESULT_OK) s = argand_layer_raster_triangle(r, view, b, (ArgandLayerInk){.color = rgb(0x374238), .alpha = alpha * .18, .tag = tag});
    return s;
}

/* ---- atlas/floor ------------------------------------------------------- */

void atlas_floor_setup(Scene *s)
{
    s->size = (ArgandCellSize){160, 52};
    s->camera = (Camera){{0, 8, 40}, 0, -8, 0, 65, .15, 500, true, 50};
    s->env_style = 2;
    s->stars = 0;
    const uint32_t ink = look_lab_color(.76, .08 * look_cos(55), .08 * look_sin(55));
    static const char *const names[3] = {"OVATE / stem, midrib, veins", "MAPLE / stem, midrib, veins",
                                          "LANCEOLATE / stem, midrib, veins"};
    for (int i = 0; i < 3; ++i) {
        s->labels[i].x = 8 + 49 * i;
        s->labels[i].y = 4;
        s->labels[i].text = names[i];
        s->labels[i].color = ink;
    }
    s->label_count = 3;
    s->status_text = "LEAF ANATOMY | Orbit the scene. Blade opacity and veins are separate from the half-block ground";
}

ArgandResult atlas_floor_samples(const Scene *scene, int profile)
{
    (void)profile;
    const ArgandLayerCamera view = scene_layer_view(scene);
    ArgandResult r = floor_draw(scene->raster, &view, 0, .14, ARGAND_SAMPLE_HALF_BLOCK);
    /* Each emitter bears one leaf at the first step and holds it still. */
    const uint64_t step = ((scene->now + 1) * 120 - 1) / 1000000;
    if (step < 1) return r;
    const double age = (step - 1) / 120.0, life = 14400 / 120.0;
    const double fade = look_clamp(age / (0 + .001), 0, 1) * look_clamp((life - age) / (.7 + .001), 0, 1) * .95;
    const uint32_t color = look_lab_color(.76, .08 * look_cos(55), .08 * look_sin(55));
    const double xs[3] = {-14, 0, 14};
    for (int i = 0; i < 3 && r == ARGAND_RESULT_OK; ++i) {
        const uint32_t seed = look_hash(scene->scene_seed ^ (uint32_t)(i + 1));
        const double angle = look_random(seed, 0, 5) * 360;
        Leaf leaf = {{xs[i], 2, 0}, 4.8, angle, look_sin(angle) * 55, 0, 0, 1, .12, i, false};
        r = draw_leaf(scene->raster, &view, &leaf, color, fade, PARTICLE_OWNER | (uint32_t)(i + 1));
    }
    return r;
}

/* ---- atlas/field ------------------------------------------------------- */

void atlas_field_setup(Scene *s)
{
    s->size = (ArgandCellSize){160, 52};
    s->camera = (Camera){{0, 10, 48}, 0, -8, 0, 65, .15, 500, false, 65};
    s->env_style = 2;
    s->stars = 180;
    s->prompt_alpha = .12;
    s->draft = "Every letter keeps the moving background. Type here; data is immediate.";
}

ArgandResult atlas_field_samples(const Scene *scene, int profile)
{
    (void)profile;
    /* silk-tide and opal-fronts as bands: the band curve of each algorithm. */
    ArgandSurfaceField fields[2];
    ArgandResult r = argand_surface_field_stock("silk-tide", ARGAND_SURFACE_FIELD_BAND, &fields[0]);
    if (r == ARGAND_RESULT_OK) r = argand_surface_field_stock("opal-fronts", ARGAND_SURFACE_FIELD_BAND, &fields[1]);
    if (r != ARGAND_RESULT_OK) return r;
    static const double at[2][5] = {{30, 18, 1.7, 9, .68}, {92, 25, 1.2, 7, .52}};
    static const ArgandTimeUs lives[2] = {7000000, 8000000};
    for (int i = 0; i < 2; ++i) {
        fields[i].x = at[i][0];
        fields[i].y = at[i][1];
        fields[i].width = at[i][2];
        fields[i].speed = at[i][3];
        fields[i].strength = at[i][4];
        fields[i].life_us = lives[i];
        fields[i].id = 0;
        fields[i].seed = 0;
    }
    for (int i = 0; i < 2 && r == ARGAND_RESULT_OK; ++i) r = argand_surface_field_blend(&fields[i], scene->now, scene->raster);
    return r;
}

/* ---- atlas/emitter ----------------------------------------------------- */

void atlas_emitter_setup(Scene *s)
{
    s->size = (ArgandCellSize){160, 52};
    s->camera = (Camera){{24, 16, 36}, -33, -12, 0, 67, .15, 500, false, 65};
    s->env_style = 2;
    s->stars = 100;
    s->status_text = "AUTUMN DRIFT | Drag orbit \xc2\xb7 Shift-drag pan \xc2\xb7 Wheel travel \xc2\xb7 "
                     "Floor and wind are independent";
}

/* Material 1 of the autumn recipe: a five-stop OKLCH gradient, each leaf
 * starting 0.071 along it by its particle number and drifting 0.02 a
 * second, looping. */
static uint32_t autumn_color(uint64_t id, ArgandTimeUs now)
{
    static const double stops[5][3] = {{.74, .11, 35}, {.85, .12, 70}, {.63, .13, 22}, {.78, .08, 110}, {.63, .045, 340}};
    const double n = (double)id;
    double v = (0 + .071 * n + .02 * (double)now / 1000000.0 - 0) / 1;
    v -= look_floor(v);
    double phase = look_clamp(v, 0, 1) + n * 1;
    phase -= look_floor(phase);
    phase *= 5;
    const int a = (int)phase, b = (a + 1) % 5;
    const double t = phase - a;
    double c[3];
    for (int k = 0; k < 3; ++k) {
        double d = stops[b][k] - stops[a][k];
        if (k == 2) {
            while (d > 180) d -= 360;
            while (d < -180) d += 360;
        }
        c[k] = stops[a][k] + d * t;
    }
    return look_lab_color(c[0], c[1] * look_cos(c[2]), c[1] * look_sin(c[2]));
}

/* The autumn ink of a settled leaf. */
static ArgandResult autumn_ink(void *user, uint64_t particle, ArgandTimeUs now, ArgandRgba *ink)
{
    (void)user;
    *ink = rgb(autumn_color(particle, now));
    return ARGAND_RESULT_OK;
}

/* The atlas autumn emitter: the SDK's stepped snow carrying 180 leaves over
 * 18 s, living 24 to 40 s, falling at 1 a second under drag 1.4, settling
 * 100 deep in the autumn inks; the leaves are drawn here. */
ArgandResult atlas_emitter_samples(const Scene *scene, int profile)
{
    (void)profile;
    const ArgandLayerCamera view = scene_layer_view(scene);
    ArgandResult r = floor_draw(scene->raster, &view, 0, .16, ARGAND_SAMPLE_HALF_BLOCK);
    ArgandWeatherOptions o = scene_weather_options(scene, "snowglobe");
    o.set |= ARGAND_WEATHER_SET_COUNT | ARGAND_WEATHER_SET_RUNNING | ARGAND_WEATHER_SET_VELOCITY | ARGAND_WEATHER_SET_DRAG |
             ARGAND_WEATHER_SET_DEPOSITS | ARGAND_WEATHER_SET_SETTLE_INK | ARGAND_WEATHER_SET_SEED;
    o.count = 180;
    o.running_ms = 18000;
    o.velocity = (ArgandVec3){0, -1, 0};
    o.drag = 1.4;
    o.deposits = 100;
    o.settle_ink = autumn_ink;
    o.seed = scene->seeded ? scene->seed : scene->scene_seed;
    if (!(o.set & ARGAND_WEATHER_SET_LIFETIME)) {
        o.set |= ARGAND_WEATHER_SET_LIFETIME;
        o.lifetime_min_ms = 24000;
        o.lifetime_max_ms = 40000;
    }
    ArgandWeather *weather = NULL;
    const ArgandLayerViewFrame frame = scene_frame(scene);
    if (r == ARGAND_RESULT_OK) r = argand_weather_create(NULL, "snowglobe", &o, &weather);
    if (r == ARGAND_RESULT_OK) r = argand_weather_simulate(weather, &frame);
    const ArgandParticleEmitter *emitter = argand_weather_emitter(weather);
    if (r == ARGAND_RESULT_OK && scene->particles && !volume_dump(emitter, scene->particles)) r = ARGAND_RESULT_TRANSPORT_FAILED;
    static ArgandParticleState states[4096];
    size_t count = 0;
    if (r == ARGAND_RESULT_OK) r = argand_particle_emitter_states(emitter, states, 4096, &count);
    const uint64_t step = ((scene->now + 1) * 120 - 1) / 1000000;
    for (size_t i = 0; r == ARGAND_RESULT_OK && i < count; ++i) {
        const ArgandParticleState *p = &states[i];
        const double age = (step - p->born_step) / 120.0, life = p->life_steps / 120.0;
        const double fade = look_clamp(age / (.12 + .001), 0, 1) * look_clamp((life - age) / (.7 + .001), 0, 1) * .95;
        const Leaf leaf = {{p->position[0], p->position[1], p->position[2]}, p->size, p->angle + age * 65,
                           look_sin(age * 1.4 * 360 + p->angle) * 55 + age * 90, age * 45, 0, .75, .22, 0, false};
        r = draw_leaf(scene->raster, &view, &leaf, autumn_color(p->serial + 1, scene->now), fade,
                      PARTICLE_OWNER | (p->slot + 1));
    }
    /* Settled leaves lie flat at 0.7, owned as deposits. */
    ArgandDeposits *deposits = argand_weather_deposits(weather);
    size_t slots = 0, tiles = 0;
    if (r == ARGAND_RESULT_OK) r = argand_deposits_capacity(deposits, &slots, &tiles);
    for (uint32_t i = 0; r == ARGAND_RESULT_OK && i < slots; ++i) {
        bool used;
        ArgandDeposit deposit;
        r = argand_deposits_get(deposits, i, &used, &deposit);
        if (r != ARGAND_RESULT_OK || !used) continue;
        const ArgandParticleState *d = &deposit.particle;
        const Leaf leaf = {{d->position[0], d->position[1], d->position[2]}, d->size, d->angle, 0, 0, 0, .75, .22, 0, true};
        r = draw_leaf(scene->raster, &view, &leaf, autumn_color(d->serial + 1, scene->now), .7, DEPOSIT_OWNER | (i + 1));
    }
    /* Past 100 deposits, settled leaves merge into the floor's tiles. */
    if (r == ARGAND_RESULT_OK) r = argand_weather_draw_tiles(weather, scene->raster, &frame);
    argand_weather_destroy(weather);
    return r;
}
