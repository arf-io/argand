/* Model View: load a Wavefront OBJ and show it with one stock component.
 *
 * The whole 3D path is three SDK calls:
 *
 *     argand_spatial_mesh_decode_obj(NULL, bytes, &mesh);
 *     ArgandModelViewOptions options = argand_model_view_options(mesh);
 *     argand_model_view_mount(tree, root, mount, &options, &node);
 *
 * Everything below those calls is command-line handling and presentation.
 *
 *   model_view <file.obj> [options]
 *     --size CxR          cells (default 80x32)
 *     --draw MODE         faces | wire | both | points (default faces)
 *     --time MS           clock for a still frame (default 0)
 *     --turn RATE         orbit speed in radians per second (default 0.6 when animating)
 *     --eye X,Y,Z --target X,Y,Z --fov-x DEG   fixed camera instead of the fitted orbit
 *     --unlit             keep the mesh colors as they are
 *     --average NAME      linear | srgb | srgb-floor | oklab | oklch | hsl | last
 *     --background RRGGBB
 *     --dump PATH         write x, y, scalar, foreground and background per cell
 *     --animate SEC       play in the terminal
 */
#include <argand/model_view.h>
#include <argand/present.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static uint32_t scalar(ArgandByteView glyph)
{
    const unsigned char *b = (const unsigned char *)glyph.data;
    if (glyph.count == 1) return b[0];
    if (glyph.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return glyph.count ? 0xfffd : ' ';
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
        fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, scalar(cell.glyph),
                ((unsigned)f.red << 16) | ((unsigned)f.green << 8) | f.blue,
                ((unsigned)b.red << 16) | ((unsigned)b.green << 8) | b.blue);
    }
    return fclose(out) == 0;
}

static char *read_file(const char *path, size_t *count)
{
    FILE *in = fopen(path, "rb");
    if (!in) return NULL;
    char *bytes = NULL;
    long size = 0;
    if (!fseek(in, 0, SEEK_END) && (size = ftell(in)) >= 0 && !fseek(in, 0, SEEK_SET) &&
        (bytes = malloc((size_t)size + 1)) && fread(bytes, 1, (size_t)size, in) == (size_t)size) {
        *count = (size_t)size;
    } else {
        free(bytes);
        bytes = NULL;
    }
    fclose(in);
    return bytes;
}

static void usage(void)
{
    fputs("usage: model_view <file.obj> [--size CxR] [--draw faces|wire|both|points] [--time MS]\n"
          "       [--turn RATE] [--eye X,Y,Z --target X,Y,Z --fov-x DEG] [--unlit]\n"
          "       [--average linear|srgb|srgb-floor|oklab|oklch|hsl|last] [--background RRGGBB]\n"
          "       [--dump PATH] [--animate SECONDS]\n", stderr);
    exit(2);
}

static int choice(const char *value, const char *const *names, int count)
{
    for (int i = 0; i < count; ++i) if (!strcmp(value, names[i])) return i;
    usage();
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) usage();
    static const char *const draws[] = {"faces", "wire", "both", "points"};
    static const char *const averages[] = {"linear", "srgb", "srgb-floor", "oklab", "oklch", "hsl", "last"};
    ArgandCellSize size = {80, 32};
    ArgandModelDraw draw = ARGAND_MODEL_FACES;
    ArgandSampleAverage average = ARGAND_AVERAGE_LINEAR;
    ArgandVec3 eye = {0}, target = {0};
    double fov_x = 0, turn = -1, animate = 0;
    uint64_t time_ms = 0;
    unsigned background = 0x0b0f16;
    bool unlit = false, fixed = false;
    const char *dump_path = NULL;
    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "--unlit")) { unlit = true; continue; }
        const char *next = i + 1 < argc ? argv[++i] : NULL;
        const char *flag = argv[i - 1];
        if (!next) usage();
        if (!strcmp(flag, "--size")) {
            if (sscanf(next, "%ux%u", &size.columns, &size.rows) != 2 || !size.columns || !size.rows ||
                size.columns > 512 || size.rows > 256) usage();
        } else if (!strcmp(flag, "--draw")) draw = (ArgandModelDraw)choice(next, draws, 4);
        else if (!strcmp(flag, "--average")) average = (ArgandSampleAverage)choice(next, averages, 7);
        else if (!strcmp(flag, "--time")) time_ms = strtoull(next, NULL, 10);
        else if (!strcmp(flag, "--turn")) turn = atof(next);
        else if (!strcmp(flag, "--eye")) { fixed = sscanf(next, "%lf,%lf,%lf", &eye.x, &eye.y, &eye.z) == 3; if (!fixed) usage(); }
        else if (!strcmp(flag, "--target")) { if (sscanf(next, "%lf,%lf,%lf", &target.x, &target.y, &target.z) != 3) usage(); }
        else if (!strcmp(flag, "--fov-x")) fov_x = atof(next);
        else if (!strcmp(flag, "--background")) background = (unsigned)strtoul(next, NULL, 16);
        else if (!strcmp(flag, "--dump")) dump_path = next;
        else if (!strcmp(flag, "--animate")) animate = atof(next);
        else usage();
    }

    size_t count = 0;
    char *source = read_file(argv[1], &count);
    if (!source) { fprintf(stderr, "model_view: cannot read %s\n", argv[1]); return 1; }
    ArgandSpatialMesh *mesh = NULL;
    ArgandResult result = argand_spatial_mesh_decode_obj(NULL, (ArgandByteView){source, count}, &mesh);
    free(source);
    if (result != ARGAND_RESULT_OK) { fprintf(stderr, "model_view: OBJ decode failed (%d)\n", (int)result); return 1; }

    ArgandModelViewOptions options = argand_model_view_options(mesh);
    options.draw = draw;
    options.sample.average = average;
    options.background = (ArgandRgba){(uint8_t)(background >> 16), (uint8_t)(background >> 8), (uint8_t)background, 255};
    options.turn_per_second = turn >= 0 ? turn : animate > 0 ? .6 : 0;
    if (unlit) options.light = (ArgandSpatialLight){.ambient = 0};
    if (fixed) {
        /* A fixed camera with a horizontal field of view. */
        const double half = tan((fov_x > 0 ? fov_x : 60) * 3.14159265358979323846 / 360);
        options.custom_camera = true;
        options.projection = (ArgandSpatialProjection){.kind = ARGAND_SPATIAL_PERSPECTIVE, .half_width = half,
            .half_height = half * (size.rows * 4.0) / (size.columns * 2.0), .near_depth = 1.5, .far_depth = 1e6};
        if (argand_spatial_camera_look_at(eye, target, (ArgandVec3){0, 1, 0}, &options.camera) != ARGAND_RESULT_OK) usage();
    }

    ArgandTree *tree = NULL;
    ArgandNodeId node;
    const ArgandNodeId root = {0};
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_model_view_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = true}, &options, &node) != ARGAND_RESULT_OK) return 1;

    ArgandAnsiPresenter presenter = {
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = animate > 0, .utf8 = true,
                         .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE, .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
        .matte = options.background, .write = file_write, .write_context = stdout};
    const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
    int ok = 1;
    const long frames = animate > 0 ? (long)(animate * 30) : 1;
    for (long n = 0; ok && n < frames; ++n) {
        const ArgandTimeUs now = (ArgandTimeUs)time_ms * 1000 + (ArgandTimeUs)n * 1000000 / 30;
        ok = argand_tree_tick(tree, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK &&
             argand_tree_publish(tree, size) == ARGAND_RESULT_OK;
        if (ok && dump_path) ok = dump(argand_tree_frame(tree), dump_path);
        else if (ok) ok = argand_frame_present(&sink, argand_tree_frame(tree), NULL, now) == ARGAND_RESULT_OK;
        if (animate > 0) {
            fflush(stdout);
#ifdef _WIN32
            Sleep(1000 / 30);
#else
            struct timespec pause = {0, 1000000000L / 30};
            nanosleep(&pause, NULL);
#endif
        }
    }
    if (!dump_path) fputs("\x1b[0m\n", stdout);
    argand_tree_destroy(tree);
    argand_spatial_mesh_destroy(mesh);
    if (!ok) fputs("model_view: render failed\n", stderr);
    return ok ? 0 : 1;
}
