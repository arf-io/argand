/* Weather catalog: the SDK's 28 stock weathers and 4 surface fields
 * (<argand/weather.h>), each drawn in the catalogue study, with five
 * electrical-arc studies and three atlas screens composed from SDK
 * components.
 *
 *   weather_catalog --list
 *   weather_catalog <identity> [--time SECONDS] [--size COLSxROWS] [--seed N]
 *                   [--lifetime MIN,MAX] [--dump CELLS.tsv] [--particles STATES.tsv]
 *                   [--wheel table|sdk] [--reemit MS:TILE:COUNT:VX,VY,VZ]
 *
 * The scene is the catalogue study: a 100 x 40 screen, the camera at
 * (24, 16, 36) looking yaw -33, pitch -12 with a 67 degree field of view,
 * and the emitter where the study authors it. A backdrop (x y scalar fg bg
 * per line) supplies the cells under the weather; otherwise the study's
 * solid background is used. */
#include "scene.h"

#include <argand/present.h>
#include <argand/component.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ANCHOR {-0.2430007859470365, 8.97469229831892, -1.3309475280092349}
#define BURST {-6, 17, 0}

/* What draws an identity: an SDK weather or surface field by its name
 * after the prefix, or one of the example's own studies. */
typedef enum Source { WEATHER, FIELD, STUDY } Source;
typedef ArgandResult (*IdentitySamples)(const Scene *scene, int profile);
typedef void (*IdentitySetup)(Scene *scene);
typedef struct Identity {
    const char *name;
    Source source;
    int profile;
    double emitter[3];
    double orientation[3];
    IdentitySamples samples;   /* A study's samples of the scene raster. */
    IdentitySetup setup;       /* Scene other than the catalogue study; may be NULL. */
} Identity;

static const Identity identities[] = {
    {"weather/hearth-spray", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/branchlight", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/chrysanthemum", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/wire-rain", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/pearl-flurry", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/fractured-sun", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/livewire", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/copper-cinders", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/slantfall", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/crystalline-drift", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/rain-threads", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/snow-dust", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/lantern-motes", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/pinfire", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/corona-flare", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/pearl-bloom", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/starburst", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/forked-voltage", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/solar-cinders", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/leaf-ribbon", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/storm-volume", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/snowfall-volume", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/ejecta-shell", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/pressure-shell", WEATHER, 0, ANCHOR, {-12,33,0}, NULL, NULL},
    {"weather/thermal-cinders", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/autumn-drift", WEATHER, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"surface-field/silk-tide", FIELD, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"surface-field/satin-rings", FIELD, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"surface-field/opal-fronts", FIELD, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"surface-field/interference-tide", FIELD, 0, ANCHOR, {0,0,0}, NULL, NULL},
    {"weather/silver-squall", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"weather/snowglobe", WEATHER, 0, BURST, {0,0,0}, NULL, NULL},
    {"electrical/fork", STUDY, 0, ANCHOR, {0,0,0}, electrical_samples, NULL},
    {"electrical/ladder", STUDY, 1, ANCHOR, {0,0,0}, electrical_samples, NULL},
    {"electrical/pair", STUDY, 2, ANCHOR, {0,0,0}, electrical_samples, NULL},
    {"electrical/straight", STUDY, 3, ANCHOR, {0,0,0}, electrical_samples, NULL},
    {"electrical/seeded", STUDY, 4, ANCHOR, {0,0,0}, electrical_samples, NULL},
    {"atlas/floor", STUDY, 0, ANCHOR, {0,0,0}, atlas_floor_samples, atlas_floor_setup},
    {"atlas/field", STUDY, 0, ANCHOR, {0,0,0}, atlas_field_samples, atlas_field_setup},
    {"atlas/emitter", STUDY, 0, BURST, {0,0,0}, atlas_emitter_samples, atlas_emitter_setup},
};

/* The SDK name of a weather or field identity. */
static const char *sdk_name(const Identity *identity)
{
    return strchr(identity->name, '/') + 1;
}

static const Identity *find(const char *name)
{
    for (size_t i = 0; i < sizeof(identities)/sizeof(*identities); ++i)
        if (!strcmp(identities[i].name,name)) return &identities[i];
    return NULL;
}

/* An SDK weather in the scene: the stock emitter is the identity's. */
static ArgandResult weather_make(const Scene *scene, const Identity *identity, ArgandWeather **out)
{
    ArgandWeatherOptions o = scene_weather_options(scene, sdk_name(identity));
    return argand_weather_create(NULL, sdk_name(identity), &o, out);
}

/* A stepped weather's samples, with its particle states written first. */
static ArgandResult weather_samples(const Scene *scene, ArgandWeather *weather)
{
    const ArgandLayerViewFrame frame = scene_frame(scene);
    ArgandResult r = argand_weather_draw(weather, scene->raster, &frame);
    if (r == ARGAND_RESULT_OK && scene->particles && argand_weather_emitter(weather) &&
        !volume_dump(argand_weather_emitter(weather), scene->particles))
        r = ARGAND_RESULT_TRANSPORT_FAILED;
    return r;
}

/* A surface field painted at the study's centre (50, 20). */
static ArgandResult field_paint(const Scene *scene, const Identity *identity, ArgandCellLayer *screen)
{
    ArgandSurfaceField field;
    ArgandResult r = argand_surface_field_stock(sdk_name(identity), ARGAND_SURFACE_FIELD_PAINT, &field);
    if (r) return r;
    field.x = 50;
    field.y = 20;
    if (scene->seeded) field.seed = scene->seed;
    field.inks = scene->inks;
    return argand_surface_field_paint(&field, scene->now, screen);
}

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

static int dump(const ArgandFrame *frame, const char *path)
{
    FILE *out = fopen(path,"w");
    if (!out) return 0;
    const ArgandCellSize size = argand_frame_size(frame);
    int ok = 1;
    for (uint32_t y = 0; ok && y < size.rows; ++y)
        for (uint32_t x = 0; ok && x < size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell) == ARGAND_RESULT_OK;
            if (ok) fprintf(out,"%u\t%u\t%u\t%u\t%u\n",x,y,decode(cell.glyph),packed(cell.style.foreground),
                            packed(cell.style.background));
        }
    return fclose(out) == 0 && ok;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data,1,bytes.count,stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static int usage(void)
{
    fputs("usage: weather_catalog <identity> [--time SECONDS] [--size COLSxROWS] [--seed N]\n"
          "                       [--lifetime MIN,MAX] [--dump CELLS.tsv] [--particles STATES.tsv]\n"
          "                       [--reemit MS:TILE:COUNT:VX,VY,VZ]\n"
          "       weather_catalog --list\n",stderr);
    return 2;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1],"--list")) {
        for (size_t i = 0; i < sizeof(identities)/sizeof(*identities); ++i) puts(identities[i].name);
        return 0;
    }
    if (argc < 2) return usage();
    const Identity *identity = find(argv[1]);
    if (identity && argc == 3 && !strcmp(argv[2],"--commands") && identity->samples == electrical_samples) {
        electrical_commands(identity->profile,stdout);
        return 0;
    }
    if (!identity) {
        fprintf(stderr,"weather_catalog: unknown identity %s (see --list)\n",argv[1]);
        return 2;
    }
    Scene scene = {.size={100,40},.camera={{24,16,36},-33,-12,0,67,.15,500,false,0},.scene_seed=2030,
                   .background=0x111018,.stars=150};
    const char *dump_path = NULL;
    double seconds = 1.2;
    for (int i = 2; i < argc; i += 2) {
        const char *next = i+1 < argc ? argv[i+1] : NULL;
        if (!next) return usage();
        if (!strcmp(argv[i],"--time")) seconds = atof(next);
        else if (!strcmp(argv[i],"--size")) {
            unsigned c, r;
            if (sscanf(next,"%ux%u",&c,&r) != 2 || c < 8 || r < 8 || c > 4000 || r > 4000) return usage();
            scene.size = (ArgandCellSize){c,r};
        } else if (!strcmp(argv[i],"--seed")) {
            scene.seed = (uint32_t)strtoul(next,NULL,10);
            scene.seeded = true;
        } else if (!strcmp(argv[i],"--lifetime")) {
            if (sscanf(next,"%lf,%lf",&scene.life_min_ms,&scene.life_max_ms) != 2 ||
                !(scene.life_min_ms >= 1 && scene.life_max_ms >= scene.life_min_ms)) return usage();
        }
        else if (!strcmp(argv[i],"--dump")) dump_path = next;
        else if (!strcmp(argv[i],"--particles")) scene.particles = next;
        else if (!strcmp(argv[i],"--reemit")) {
            double ms;
            if (sscanf(next,"%lf:%u:%u:%lf,%lf,%lf",&ms,&scene.reemit_tile,&scene.reemit_count,
                       &scene.reemit_velocity[0],&scene.reemit_velocity[1],&scene.reemit_velocity[2]) != 6 ||
                !(ms > 0 && ms < 86400000) || !scene.reemit_count) return usage();
            scene.reemit_us = (ArgandTimeUs)(ms*1000+.5);
        }
        else if (!strcmp(argv[i],"--wheel")) wheel_source = strcmp(next,"sdk") ? WHEEL_TABLE : WHEEL_SDK;
        else return usage();
    }
    if (!(seconds >= 0 && seconds < 86400)) return usage();
    if (identity->setup) identity->setup(&scene);
    scene.now = (ArgandTimeUs)(seconds*1e6+.5);
    scene.viewport_rows = (int32_t)scene.size.rows-4;
    /* The field studies author no camera: the scene keeps its default. */
    if (identity->source == FIELD) scene.camera = (Camera){{0,10,48},0,-8,0,65,.15,500,false,0};
    memcpy(scene.emitter,identity->emitter,sizeof(scene.emitter));
    memcpy(scene.orientation,identity->orientation,sizeof(scene.orientation));
    scene.inks = scene_inks();

    /* Samples: the environment, then simulated weather, resolved by the
     * stock one-owner-per-cell rule into cells. */
    ArgandLayerRaster *raster = NULL;
    ArgandCellLayer *screen = NULL;
    ArgandResult status = argand_layer_raster_create(NULL,&(ArgandLayerRasterOptions){.cells=scene.size,.sampling=ARGAND_GLYPHS_HYBRID},
                                                     &raster);
    ArgandWeather *weather = NULL;
    if (status == ARGAND_RESULT_OK && identity->source == WEATHER) status = weather_make(&scene,identity,&weather);
    if (status == ARGAND_RESULT_OK) status = argand_layer_raster_clear(raster,rgb(scene.background));
    scene.raster = raster;
    if (status == ARGAND_RESULT_OK) status = environment_draw(&scene,raster);
    if (status == ARGAND_RESULT_OK && weather) status = weather_samples(&scene,weather);
    if (status == ARGAND_RESULT_OK && identity->samples) status = identity->samples(&scene,identity->profile);
    if (status == ARGAND_RESULT_OK) status = argand_cell_layer_create(NULL,scene.size,&screen);
    for (int32_t y = 0; status == ARGAND_RESULT_OK && y < (int32_t)scene.size.rows; ++y)
        for (int32_t x = 0; status == ARGAND_RESULT_OK && x < (int32_t)scene.size.columns; ++x) {
            ArgandSampledCell cell;
            status = argand_layer_raster_cell(raster,(ArgandCellPoint){x,y},&cell);
            const ArgandByteView glyph = {cell.glyph,cell.glyph_size};
            if (status == ARGAND_RESULT_OK)
                status = argand_cell_layer_set(screen,(ArgandCellPoint){x,y},
                                               (ArgandDrawnCell){.scalar=decode(glyph),.foreground=cell.style.foreground,.background=cell.style.background});
        }
    /* Cells: the weather's painters, then the chrome above everything. */
    const ArgandLayerViewFrame at = scene_frame(&scene);
    if (status == ARGAND_RESULT_OK && weather) status = argand_weather_paint(weather,screen,&at);
    if (status == ARGAND_RESULT_OK && identity->source == FIELD) status = field_paint(&scene,identity,screen);
    ArgandTree *tree = NULL;
    ArgandEditor *editor = NULL;
    if (status == ARGAND_RESULT_OK) status = chrome_compose(&scene,screen,&tree,&editor);
    if (status != ARGAND_RESULT_OK) {
        fprintf(stderr,"weather_catalog: %s failed (%d)\n",identity->name,(int)status);
        return 1;
    }
    const ArgandFrame *frame = argand_tree_frame(tree);
    int ok;
    if (dump_path) ok = dump(frame,dump_path);
    else {
        ArgandAnsiPresenter presenter = {.capabilities={.color=ARGAND_COLOR_TRUECOLOR,.interactive=false,.utf8=true,
                                                        .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                        .width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
                                         .matte=rgb(0x111018),.write=file_write,.write_context=stdout};
        const ArgandFrameSink sink = {.context=&presenter,.present=argand_ansi_present};
        ok = argand_frame_present(&sink,frame,NULL,0) == ARGAND_RESULT_OK;
    }
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    argand_weather_destroy(weather);
    argand_cell_layer_destroy(screen);
    argand_layer_raster_destroy(raster);
    return ok ? 0 : 1;
}
