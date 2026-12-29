/* A scene document on the POSIX terminal host, with a headless mode.
 *
 *   terminal_host SCREEN.json [--reduced]          in a terminal; q, Ctrl+Q or Ctrl+C quits
 *   terminal_host SCREEN.json --dump OUT.cells [--time MS] [--size CxR]
 *
 * The scene is drawn at the terminal's size and follows it when it changes.
 * The scene owns its own tree; the terminal gets an outer tree with one
 * stage component that projects the scene's frame and passes input to the
 * scene's dispatch, so pointer and key input becomes scene events.
 *
 * Headless, the scene is advanced once to MS and its frame is written in
 * the format of scene_json --dump: "x<TAB>y<TAB>scalar<TAB>fg<TAB>bg". */
#include <argand/abi.h>
#include <argand/json.h>
#include <argand/panel_transform.h>
#include <argand/posix_host.h>
#include <argand/scene.h>
#include <argand/text.h>

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct App {
    ArgandScene *scene;
    const ArgandFrame *frame;  /* the scene's last frame; borrowed from the scene's tree */
    ArgandCellSize size;       /* the terminal's size, from the host */
    ArgandMotionPolicy motion;
    bool quit;
} App;

/* ---- the stage: one component that shows the scene ------------------- */

static ArgandResult stage_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 80,
                                  constraints.rows.bounded ? constraints.rows.max : 24};
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const App *app = state;
    if (!app->frame) return ARGAND_RESULT_OK;
    const ArgandCellSize source = argand_frame_size(app->frame);
    const ArgandCellSize shown = {source.columns < assigned.columns ? source.columns : assigned.columns,
                                  source.rows < assigned.rows ? source.rows : assigned.rows};
    const ArgandPanelLayer layer = {.source = app->frame, .region = {{0, 0}, shown}, .viewport = {{0, 0}, shown},
                                    .pose = {.scale = {1.0, 1.0}, .opacity = 1.0}};
    return argand_paint_project_panels(paint, &layer, 1);
}

static bool types_text(const ArgandEvent *event)
{
    const uint32_t chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    return event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && !(event->data.key.modifiers & chord) &&
           event->data.key.key >= 0x20 && event->data.key.key != 0x7f && event->data.key.key < 0x110000;
}

static ArgandResult stage_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    App *app = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state == ARGAND_KEY_PRESS) {
        const ArgandKeyInput key = event->data.key;
        /* The host puts the terminal in raw mode, so Ctrl+C arrives as a key, not as SIGINT. */
        if ((key.modifiers & ARGAND_MOD_CONTROL) && (key.key == 'q' || key.key == 'c')) { app->quit = true; return ARGAND_RESULT_OK; }
        if (key.key == 'q' && !(key.modifiers & ~(uint32_t)ARGAND_MOD_SHIFT)) { app->quit = true; return ARGAND_RESULT_OK; }
    }
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->capture = ARGAND_CAPTURE_TAKE;
    if (event->kind == ARGAND_EVENT_POINTER_UP) reply->capture = ARGAND_CAPTURE_RELEASE;
    ArgandDispatchResult routed;
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    (void)argand_scene_dispatch(app->scene, event, (ArgandByteView){0}, &policy, &routed);
    /* The tree sends a key's text as a following TEXT event only when the key is not consumed. */
    reply->consume = !types_text(event);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps stage_ops = {.measure = stage_measure, .layout = stage_layout, .paint = stage_paint, .event = stage_event};

/* ---- time and size ---------------------------------------------------- */

static ArgandTimeUs monotonic_us(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (ArgandTimeUs)now.tv_sec * 1000000u + (ArgandTimeUs)now.tv_nsec / 1000u;
}

typedef struct Resize { App *app; ArgandTree *tree; ArgandNodeId stage; } Resize;

/* The host has published the outer tree at a new size: draw the scene at it. */
static ArgandResult after_resize(void *context, ArgandCellSize size)
{
    Resize *resize = context;
    resize->app->size = size;
    ArgandResult result = argand_scene_render(resize->app->scene, size, &resize->app->frame);
    if (result == ARGAND_RESULT_OK) result = argand_tree_invalidate(resize->tree, resize->stage, ARGAND_INVALIDATE_PAINT);
    return result;
}

/* ---- the two modes ---------------------------------------------------- */

static int dump(App *app, const char *path, long long time_ms, ArgandCellSize size)
{
    if (argand_scene_advance(app->scene, (ArgandTimeUs)time_ms * 1000u, app->motion) != ARGAND_RESULT_OK ||
        argand_scene_render(app->scene, size, &app->frame) != ARGAND_RESULT_OK) {
        fprintf(stderr, "terminal_host: %s\n", argand_scene_error(app->scene));
        return 1;
    }
    FILE *out = fopen(path, "w");
    if (!out) { fprintf(stderr, "terminal_host: cannot write %s\n", path); return 1; }
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(app->frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) { fclose(out); return 1; }
            uint32_t scalar = 32;
            size_t offset = 0;
            if (cell.glyph.count) (void)argand_utf8_decode(cell.glyph, &offset, &scalar);
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            fprintf(out, "%d\t%d\t%u\t%u\t%u\n", (int)x, (int)y, (unsigned)scalar,
                    (unsigned)f.red << 16 | (unsigned)f.green << 8 | f.blue,
                    (unsigned)b.red << 16 | (unsigned)b.green << 8 | b.blue);
        }
    return fclose(out) == 0 ? 0 : 1;
}

static int run_terminal(App *app)
{
    ArgandPosixTerminalReport report;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &report) != ARGAND_RESULT_OK || !report.host_available) {
        fputs("terminal_host: stdin and stdout must be one terminal (or use --dump)\n", stderr);
        return 1;
    }
    ArgandTree *tree = NULL;
    ArgandNodeId stage;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &stage_ops, app, (ArgandMountOptions){true, true, true}, &stage) != ARGAND_RESULT_OK) {
        fputs("terminal_host: the stage could not be mounted\n", stderr);
        argand_tree_destroy(tree);
        return 1;
    }
    /* The palette is only read for indexed colour; the probe chooses the mode. */
    ArgandRgba palette[ARGAND_XTERM256_COLORS];
    argand_xterm256_palette(palette, ARGAND_XTERM256_COLORS);
    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = report.capabilities,
        .color_reason = report.color_reason, .ask_color = report.ask_color,
        .matte = {12, 13, 22, 255}, .palette = {palette, ARGAND_XTERM256_COLORS}, .motion = app->motion,
        .output_timeout_ms = 250, .alternate_screen = true, .hide_cursor = true, .report_focus = true,
        .catch_signals = true,
    };
    ArgandPosixHost *host = NULL;
    const ArgandTimeUs epoch = monotonic_us();
    if (argand_posix_host_open(tree, 0, NULL, &options, &host) != ARGAND_RESULT_OK) {
        fputs("terminal_host: the terminal could not be opened\n", stderr);
        argand_tree_destroy(tree);
        return 1;
    }
    Resize resize = {app, tree, stage};
    int status = argand_posix_host_set_after_resize(host, after_resize, &resize) == ARGAND_RESULT_OK ? 0 : 1;
    const ArgandDispatchPolicy policy = {.traverse_focus = false};
    int signal_number = 0;
    const char *host_failure = NULL;
    while (!status && !app->quit) {
        const ArgandTimeUs now = monotonic_us() - epoch;
        if (argand_scene_advance(app->scene, now, app->motion) != ARGAND_RESULT_OK ||
            (app->size.columns && argand_scene_render(app->scene, app->size, &app->frame) != ARGAND_RESULT_OK)) {
            status = 1;
            break;
        }
        (void)argand_tree_invalidate(tree, stage, ARGAND_INVALIDATE_PAINT);
        ArgandPosixStep step;
        const ArgandResult stepped = argand_posix_host_step(host, now, &policy, &step);
        if (stepped != ARGAND_RESULT_OK) { host_failure = argand_result_name(stepped); status = 1; break; }
        if (step.signal_number) { signal_number = step.signal_number; break; }
        /* Focus needs a published node: give it to the stage after the first frame. */
        if (!argand_tree_focus(tree).tree) (void)argand_tree_set_focus(tree, stage);
        /* Sleep until input, the decoder's Escape deadline, or the next frame. */
        int wait_ms = 16;
        ArgandTimeUs deadline;
        if (argand_posix_host_input_deadline(host, &deadline)) {
            const ArgandTimeUs at = monotonic_us() - epoch;
            const int until = deadline > at ? (int)((deadline - at) / 1000u) + 1 : 0;
            if (until < wait_ms) wait_ms = until;
        }
        struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN};
        (void)poll(&input, 1, wait_ms);
    }
    /* Destroy closes the host first: the terminal is restored before anything is printed. */
    argand_posix_host_destroy(host);
    argand_tree_destroy(tree);
    if (status) fprintf(stderr, "terminal_host: %s\n", host_failure ? host_failure : argand_scene_error(app->scene));
    if (signal_number) return 128 + signal_number;
    return status;
}

/* ---- the document ----------------------------------------------------- */

static char *slurp(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    char *text = NULL;
    size_t used = 0, capacity = 0, got;
    char chunk[65536];
    while ((got = fread(chunk, 1, sizeof chunk, file)) > 0) {
        if (used + got > capacity) {
            capacity = (used + got) * 2;
            char *grown = realloc(text, capacity);
            if (!grown) { free(text); fclose(file); return NULL; }
            text = grown;
        }
        memcpy(text + used, chunk, got);
        used += got;
    }
    fclose(file);
    *length = used;
    return text ? text : calloc(1, 1);
}

int main(int argc, char **argv)
{
    const char *path = NULL, *dump_path = NULL;
    long long time_ms = 0;
    ArgandCellSize size = {0, 0};
    App app = {.motion = ARGAND_MOTION_FULL};
    for (int i = 1; i < argc; ++i) {
        const bool more = i + 1 < argc;
        if (!strcmp(argv[i], "--dump") && more) dump_path = argv[++i];
        else if (!strcmp(argv[i], "--time") && more) time_ms = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--size") && more) {
            unsigned c = 0, r = 0;
            if (sscanf(argv[++i], "%ux%u", &c, &r) != 2 || !c || !r) { fputs("terminal_host: --size CxR\n", stderr); return 2; }
            size = (ArgandCellSize){c, r};
        } else if (!strcmp(argv[i], "--reduced")) app.motion = ARGAND_MOTION_REDUCED;
        else if (!path && argv[i][0] != '-') path = argv[i];
        else { fprintf(stderr, "terminal_host: unexpected argument %s\n", argv[i]); return 2; }
    }
    if (!path) {
        fputs("usage: terminal_host SCREEN.json [--reduced] [--dump OUT.cells [--time MS] [--size CxR]]\n", stderr);
        return 2;
    }
    size_t length = 0;
    char *text = slurp(path, &length);
    ArgandJson *doc = NULL;
    ArgandJsonError error;
    if (!text || argand_json_parse(NULL, (ArgandByteView){text, length}, NULL, &doc, &error) != ARGAND_RESULT_OK) {
        fprintf(stderr, "terminal_host: cannot read %s%s%s\n", path, text ? ": " : "", text ? error.message : "");
        free(text);
        return 2;
    }
    const uint32_t steps = argand_json_field(doc, 0, "steps"), designed = argand_json_field(doc, 0, "size");
    if (!size.columns && designed != ARGAND_JSON_NONE && argand_json_token(doc, designed)->count == 2)
        size = (ArgandCellSize){(uint32_t)argand_json_token(doc, designed + 1)->number, (uint32_t)argand_json_token(doc, designed + 2)->number};
    if (!size.columns) size = (ArgandCellSize){80, 24};
    int status = 1;
    if (steps == ARGAND_JSON_NONE) fprintf(stderr, "terminal_host: %s has no steps\n", path);
    else if (argand_scene_create(NULL, NULL, &app.scene) != ARGAND_RESULT_OK || argand_scene_register_stock(app.scene) != ARGAND_RESULT_OK)
        fputs("terminal_host: the scene could not be created\n", stderr);
    else if (argand_scene_command(app.scene, argand_json_span(doc, steps)) != ARGAND_RESULT_OK)
        fprintf(stderr, "terminal_host: %s: %s\n", path, argand_scene_error(app.scene));
    else status = dump_path ? dump(&app, dump_path, time_ms, size) : run_terminal(&app);
    argand_scene_destroy(app.scene);
    argand_json_destroy(doc);
    free(text);
    return status;
}
