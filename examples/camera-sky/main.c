/* camera-sky: the SDK's camera rigs, scripted flight and backdrop layers
 * with the example's camera presets, and skies composed from the SDK's.
 *
 *   camera_sky poses [SCRIPT]          run a pose script (see poses.c)
 *   camera_sky sky NAME [options]      render one sky
 *     NAME     solid linear plasma wave caustic contours (sky fields)
 *              stars (the solid field under the study starfield)
 *              source (the solid field under the source starfield; use --flight)
 *              app-STYLE (window backgrounds: linear double-axis
 *              wave plasma caustics vortex contours aurora woven moire tunnel
 *              diamond bilinear checker warp)
 *     --app-sampling half|vertical|braille|cell  --app-scene windows|observatory
 *     --time MS  --size CxR  --seed N  --stars N  --star-far F
 *     --sampling cell|half-block|braille|hybrid  --viewport CxR
 *     --camera X,Y,Z,YAW,PITCH,ROLL  --fov DEG
 *     --flight cruise|banked|flat|climb-roll-dive|eased|aerobatic   camera from a flight plan
 *     --dump PATH     write x, y, scalar, foreground and background per cell
 */
#include "camera_sky.h"
#include "source/look_math.h"

#include <argand/present.h>

#include <stdlib.h>
#include <string.h>

static void usage(void)
{
    fputs("usage: camera_sky poses [SCRIPT]\n"
          "       camera_sky sky NAME [--time MS] [--size CxR] [--seed N] [--stars N] [--star-far F]\n"
          "                [--sampling MODE] [--viewport CxR] [--camera X,Y,Z,YAW,PITCH,ROLL] [--fov DEG]\n"
          "                [--flight cruise|banked|flat|climb-roll-dive|eased|aerobatic] [--app-sampling MODE]\n"
          "                [--app-scene windows|observatory] [--dump PATH]\n", stderr);
    exit(2);
}

/* The Oblique Flight recipes: one origin, four plans; the eased Flight
 * recipe; and an aerobatic plan that repeats. */
static int flight_pose(const char *name, ArgandTimeUs t, ArgandCameraPose *out)
{
    static const ArgandFlightStep banked = {.kind = ARGAND_FLIGHT_TURN, .duration_us = 18000000, .speed = 9, .degrees = -90,
                                            .bank = 32, .coordinated = true};
    static const ArgandFlightStep flat = {.kind = ARGAND_FLIGHT_TURN, .duration_us = 18000000, .speed = 9, .degrees = 90,
                                          .bank = 32, .coordinated = false};
    static const ArgandFlightStep climb_roll_dive[] = {
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 9000000, .speed = 9, .degrees = 22, .bank = 28, .coordinated = true},
        {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 6000000, .speed = 9, .degrees = 60, .bank = 28, .coordinated = true},
        {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 12000000, .speed = 9, .degrees = 35, .bank = 28, .coordinated = true}};
    /* The eased Flight recipe: smoothstep rates, table trigonometry. */
    static const ArgandFlightStep eased[] = {
        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 7000000, .speed = 12},
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 14000000, .speed = 12, .degrees = 90, .bank = 26, .coordinated = true},
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 12000000, .speed = 8, .degrees = 25},
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 15000000, .speed = 10, .degrees = -110}};
    /* Aerobatics, again and again: a climbing coordinated turn that rolls
     * twice, a barrel roll turning back, a loop, and a descending turn. A
     * pass turns 120 - 30 + 47 = 137 degrees and ends level, so the next
     * starts from where it ended on a new heading (a pass of 180 would fly
     * back over the last). No pitch clamp: the loop goes over the top. */
    static const ArgandFlightStep aerobatic[] = {
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 8000000, .speed = 10, .degrees = 120, .pitch = 20, .roll = 720, .bank = 30,
         .coordinated = true},
        {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 4000000, .speed = 12, .degrees = 360, .yaw = -30},
        {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 6000000, .speed = 10, .pitch = 360},
        {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 6000000, .speed = 10, .degrees = 20, .yaw = 47, .bank = 30, .coordinated = true}};
    ArgandFlightPlan plan = {.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = {.position = {0, 0, 0}, .yaw = -18, .pitch = 8, .roll = 12},
                             .look_pitch_min = -90, .look_pitch_max = 90};
    if (!strcmp(name, "eased")) {
        plan.origin = (ArgandCameraPose){.position = {0, 10, 46}, .yaw = -24, .pitch = 4, .roll = 0};
        plan.steps = eased;
        plan.step_count = 4;
        plan.profile = ARGAND_FLIGHT_EASED;
        plan.easing = ARGAND_SMOOTH;
        plan.pitch_min = -89;
        plan.pitch_max = 89;
        return argand_flight_pose(&plan, t, &look_table_math, out) == ARGAND_RESULT_OK;
    }
    if (!strcmp(name, "cruise")) {
        plan.kind = ARGAND_FLIGHT_PLAN_CRUISE;
        plan.cruise_speed = 14;
        plan.heading = true;
        plan.heading_yaw = 28;
        plan.heading_pitch = 12;
    } else if (!strcmp(name, "banked")) { plan.steps = &banked; plan.step_count = 1; }
    else if (!strcmp(name, "flat")) { plan.steps = &flat; plan.step_count = 1; }
    else if (!strcmp(name, "climb-roll-dive")) { plan.steps = climb_roll_dive; plan.step_count = 3; }
    else if (!strcmp(name, "aerobatic")) {
        plan.origin = (ArgandCameraPose){.position = {0, 0, 0}, .yaw = 0, .pitch = 0, .roll = 0};
        plan.steps = aerobatic;
        plan.step_count = 4;
        plan.repeat = true;
        plan.look_pitch_min = plan.look_pitch_max = 0;
    } else return 0;
    return argand_flight_pose(&plan, t, NULL, out) == ARGAND_RESULT_OK;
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

static int dump(const ArgandFrame *frame, const char *path)
{
    FILE *out = fopen(path, "w");
    if (!out) return 0;
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y) for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        ArgandCellView cell;
        if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) { fclose(out); return 0; }
        const ArgandRgba f = cell.style.foreground, b = cell.style.background;
        fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, decode(cell.glyph),
                ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
    }
    return fclose(out) == 0;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static int sky(int argc, char **argv)
{
    if (argc < 3) usage();
    SkyOptions o = {0};
    o.kind = SKY_ENVIRONMENT;
    o.size = (ArgandCellSize){160, 52};
    o.seed = 2030;
    o.background = 0x111018;
    o.sampling = ARGAND_GLYPHS_HYBRID;
    o.star_far = 150;
    o.camera = (ArgandCameraPose){.position = {0, 10, 48}, .yaw = 0, .pitch = -8, .roll = 0};
    o.fov = 65;
    o.near_depth = .15;
    o.far_depth = 500;
    o.sky_density = 9;
    o.sky_radius = 280;
    o.sky_exposure = 6500;
    o.trail_ms = 100;
    o.text_lightness = .83;
    o.text_chroma = .1;
    const char *name = argv[2], *flight = NULL, *dump_path = NULL;
    bool viewport = false;
    if (!strcmp(name, "stars")) { o.style = 0; o.stars = 150; }
    else if (!strcmp(name, "source")) o.kind = SKY_SOURCE;
    else if (!strncmp(name, "app-", 4)) {
        o.kind = SKY_APPLICATION;
        if ((o.app_style = camera_sky_app_style(name + 4)) < 0) usage();
        /* The Kinetic application: palette background, its camera at z 62. */
        o.background = 0x101319;
        o.camera = (ArgandCameraPose){.position = {0, 0, 62}, .yaw = 0, .pitch = 0, .roll = 0};
        o.fov = 67;
        o.near_depth = .1;
        o.far_depth = 100000;
    }
    else if ((o.style = camera_sky_style(name)) < 0) usage();
    for (int i = 3; i < argc; i += 2) {
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
        if (!next) usage();
        if (!strcmp(argv[i], "--time")) o.time_us = strtoull(next, NULL, 10) * 1000;
        else if (!strcmp(argv[i], "--size")) {
            unsigned c, r;
            if (sscanf(next, "%ux%u", &c, &r) != 2 || c < 4 || r < 4 || c > 1024 || r > 512) usage();
            o.size = (ArgandCellSize){c, r};
        } else if (!strcmp(argv[i], "--viewport")) {
            unsigned c, r;
            if (sscanf(next, "%ux%u", &c, &r) != 2 || !c || !r) usage();
            o.viewport = (ArgandCellSize){c, r};
            viewport = true;
        } else if (!strcmp(argv[i], "--seed")) o.seed = (uint32_t)strtoul(next, NULL, 10);
        else if (!strcmp(argv[i], "--stars")) o.stars = (unsigned)strtoul(next, NULL, 10);
        else if (!strcmp(argv[i], "--star-far")) o.star_far = atof(next);
        else if (!strcmp(argv[i], "--fov")) o.fov = atof(next);
        else if (!strcmp(argv[i], "--sampling")) { if (argand_glyph_style_parse(next, &o.sampling) != ARGAND_RESULT_OK) usage(); }
        else if (!strcmp(argv[i], "--camera")) {
            ArgandCameraPose *c = &o.camera;
            if (sscanf(next, "%lf,%lf,%lf,%lf,%lf,%lf", &c->position.x, &c->position.y, &c->position.z, &c->yaw,
                       &c->pitch, &c->roll) != 6) usage();
        } else if (!strcmp(argv[i], "--flight")) flight = next;
        else if (!strcmp(argv[i], "--app-sampling")) {
            static const char *const names[] = {"half", "vertical", "braille", "cell"};
            o.app_sampling = -1;
            for (int k = 0; k < 4; ++k) if (!strcmp(next, names[k])) o.app_sampling = k;
            if (o.app_sampling < 0) usage();
        } else if (!strcmp(argv[i], "--app-scene")) {
            if (!strcmp(next, "observatory")) o.observatory = true;
            else if (strcmp(next, "windows")) usage();
        } else if (!strcmp(argv[i], "--dump")) dump_path = next;
        else usage();
    }
    if (!viewport) o.viewport = (ArgandCellSize){o.size.columns, o.size.rows > 4 ? o.size.rows - 4 : 1};
    if (flight) {
        /* The Oblique Flight lens and its 100 ms trail exposure; the eased
         * flight keeps the default lens at 74 degrees. */
        o.fov = strcmp(flight, "eased") ? 70 : 74;
        o.near_depth = strcmp(flight, "eased") ? .1 : .15;
        o.far_depth = strcmp(flight, "eased") ? 1000 : 500;
        const ArgandTimeUs exposure = (ArgandTimeUs)(o.trail_ms * 1000 + .5);
        if (!flight_pose(flight, o.time_us, &o.camera) ||
            !flight_pose(flight, o.time_us > exposure ? o.time_us - exposure : 0, &o.previous)) usage();
    } else o.previous = o.camera;
    ArgandBackdropView view;
    Sky *scene;
    ArgandFrame *frame = NULL;
    if (!camera_sky_scene(&o, &view, &scene)) return 1;
    int ok = argand_frame_create(NULL, o.size, &frame) == ARGAND_RESULT_OK && camera_sky_render(scene, &view, frame);
    if (ok && dump_path) ok = dump(frame, dump_path);
    else if (ok) {
        ArgandAnsiPresenter presenter = {
            .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                             .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
            .matte = view.background, .write = file_write, .write_context = stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        ok = argand_frame_present(&sink, frame, NULL, o.time_us) == ARGAND_RESULT_OK;
        fputs("\x1b[0m\n", stdout);
    }
    argand_frame_destroy(frame);
    camera_sky_free(scene);
    if (!ok) fputs("camera_sky: render failed\n", stderr);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "poses")) {
        FILE *in = argc >= 3 ? fopen(argv[2], "r") : stdin;
        if (!in) return 1;
        const int ok = camera_sky_poses(in, stdout);
        if (in != stdin) fclose(in);
        return ok ? 0 : 1;
    }
    if (argc >= 2 && !strcmp(argv[1], "sky")) return sky(argc, argv);
    usage();
    return 2;
}
