/* argand_app.h: run a scene document as a terminal application.
 *
 * One header on the plain SDK, with no other code behind it. Argand Stage's C
 * export includes it; so can anything else that has a document and wants a
 * window for it.
 *
 *   #define ARGAND_APP_IMPLEMENTATION
 *   #include "argand_app.h"
 *   static void feed(ArgandScene *scene, ArgandTimeUs now, void *user) { ... argand_scene_command ... }
 *   int main(int argc, char **argv)
 *   { return argand_app_main(argc, argv, "Title", STEPS_JSON, LIVE_JSON, 96, 28, feed, NULL); }
 *
 * The document is drawn at its designed size, centred in the terminal.
 * Keys, text, paste, the pointer and the wheel go to the scene. Ctrl+C
 * copies what is selected in it; with nothing selected it leaves, and so
 * does Ctrl+Q. In a terminal that says it knows more than the least
 * (ArgandPosixTerminalReport.extensions), a copy goes to its clipboard and
 * the document's links can be opened; one that answers that it has pixels gets
 * the document's pictures with them. LIVE_JSON (or NULL) is the screen's live
 * data, run by <argand/scene_feed.h> before the feed on every frame.
 *
 * Headless, as every Argand Stage export in every language runs:
 *
 *   program --seconds S [--fps N] [--dump PATH]
 *
 * frame k is run at round(k * 1e6 / N) microseconds (N defaults to 60)
 * while that is within S, the live data's clock showing midnight, 1 January
 * 1970, plus the scene's time, and the last frame is
 * written to PATH, one line per cell: x y scalar fg bg lead, colours
 * flattened over black, and the marks of its letters where it has any
 * (argand/frame.h). Argand Stage writes the same cells for the same
 * screen (argand-stage FILE --scene-dump PATH --scene-seconds S).
 *
 * ARGAND_APP_CHECK=SECONDS in the environment runs the program without a
 * terminal instead: the feed and the clock for that long at 30 frames a
 * second, with keys and pointer presses sent to the scene along the way,
 * and exits 0, or 1 with the scene's error if any command or frame failed.
 *
 * Link Argand::posix_host; define ARGAND_APP_GRAPH,
 * ARGAND_APP_SPATIAL or ARGAND_APP_SIMULATION (and link the library)
 * when the document uses those vocabularies. */
#ifndef ARGAND_APP_H
#define ARGAND_APP_H

#include <argand/blend.h>
#include <argand/scene.h>

/* Called before every frame with the scene's time: send commands to change it. */
typedef void (*ArgandFeed)(ArgandScene *scene, ArgandTimeUs now, void *user);

/* Returns a process exit status. steps is the document's array of commands;
 * live is its live data (a JSON array, see <argand/scene_feed.h>) or NULL. */
int argand_app_main(int argc, char **argv, const char *title, const char *steps, const char *live, unsigned columns,
                    unsigned rows, ArgandFeed feed, void *user);
/* The same without arguments or live data. */
int argand_app_run(const char *title, const char *steps, unsigned columns, unsigned rows, ArgandFeed feed, void *user);

#endif

#ifdef ARGAND_APP_IMPLEMENTATION

#include <argand/clipboard.h>
#include <argand/focus.h>
#include <argand/panel_transform.h>
#include <argand/posix_host.h>
#include <argand/scene_feed.h>
#include <argand/text.h>
#ifdef ARGAND_APP_GRAPH
#include <argand/scene_graph.h>
#endif
#ifdef ARGAND_APP_SPATIAL
#include <argand/scene_spatial.h>
#endif
#ifdef ARGAND_APP_SIMULATION
#include <argand/scene_simulation.h>
#endif

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct ArgandApp {
    ArgandScene *scene;
    ArgandSceneFeeds *live;
    ArgandFeed feed;
    void *user;
    const ArgandFrame *frame;
    ArgandCellSize design;
    ArgandCellPoint origin;     /* where the document sits in the window */
    bool quit;
} ArgandApp;

static ArgandResult argand_app_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    const ArgandApp *app = state;
    (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : app->design.columns,
                                  constraints.rows.bounded ? constraints.rows.max : app->design.rows};
    return ARGAND_RESULT_OK;
}

static ArgandResult argand_app_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult argand_app_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    ArgandApp *app = (ArgandApp *)state;
    if (!app->frame) return ARGAND_RESULT_OK;
    const ArgandCellSize size = argand_frame_size(app->frame);
    const uint32_t columns = size.columns < assigned.columns ? size.columns : assigned.columns;
    const uint32_t rows = size.rows < assigned.rows ? size.rows : assigned.rows;
    app->origin = (ArgandCellPoint){(int32_t)((assigned.columns - columns) / 2), (int32_t)((assigned.rows - rows) / 2)};
    const ArgandPanelLayer layer = {
        .source = app->frame, .region = {{0, 0}, {columns, rows}}, .viewport = {app->origin, {columns, rows}},
        .pose = {.scale = {1.0, 1.0}, .opacity = 1.0},
    };
    return argand_paint_project_panels(paint, &layer, 1);
}

/* An event for the scene, and what the scene copied for the host. */
static bool argand_app_give(ArgandApp *app, ArgandEventContext *context, const ArgandEvent *event)
{
    ArgandDispatchResult result = {0};
    const ArgandDispatchPolicy policy = {.traverse_focus = true, .clipboard = true};
    if (argand_scene_dispatch(app->scene, event, (ArgandByteView){0}, &policy, &result) != ARGAND_RESULT_OK) return false;
    if (result.copied) (void)argand_event_copy(context, argand_tree_copied(argand_scene_tree(app->scene)));
    /* A hint that was pressed: its key comes as if it had been typed. */
    ArgandKeyInput key;
    if (argand_tree_take_pressed_key(argand_scene_tree(app->scene), &key, NULL)) (void)argand_event_press_key(context, &key);
    return result.consumed;
}

static ArgandResult argand_app_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ArgandApp *app = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    ArgandEvent copy = *event;
    if (event->kind == ARGAND_EVENT_KEY) {
        const ArgandKeyInput pressed = event->data.key;
        if (pressed.state != ARGAND_KEY_RELEASE && (pressed.modifiers & ARGAND_MOD_CONTROL) && (pressed.key == 'q' || pressed.key == 'c')) {
            const ArgandEvent selected = {.kind = ARGAND_EVENT_COPY, .at = event->at};
            if (pressed.key == 'q' || !argand_app_give(app, context, &selected)) app->quit = true;
            else reply->consume = true;
            return ARGAND_RESULT_OK;
        }
    } else if (event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_MOVE || event->kind == ARGAND_EVENT_POINTER_UP) {
        copy.data.pointer.position.x -= app->origin.x;
        copy.data.pointer.position.y -= app->origin.y;
        if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->capture = ARGAND_CAPTURE_TAKE;
        if (event->kind == ARGAND_EVENT_POINTER_UP) reply->capture = ARGAND_CAPTURE_RELEASE;
    } else if (event->kind == ARGAND_EVENT_WHEEL) {
        copy.data.wheel.position.x -= app->origin.x;
        copy.data.wheel.position.y -= app->origin.y;
    }
    const bool used = argand_app_give(app, context, &copy);
    /* A press focuses what it lands on, when that takes focus (a prompt, an editor). */
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        ArgandNodeId hit;
        if (argand_tree_hit(argand_scene_tree(app->scene), copy.data.pointer.position, &hit) == ARGAND_RESULT_OK && hit.tree)
            (void)argand_tree_set_focus(argand_scene_tree(app->scene), hit);
    }
    /* The tree delivers a key's text only when the key was not consumed, so a
     * key that types a character is left for its text to follow, unless the
     * screen has used the key itself (an editor with modes inserts from it). */
    const uint32_t chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    const bool types = event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && !(event->data.key.modifiers & chord) &&
                       event->data.key.key >= 0x20 && event->data.key.key != 0x7f && event->data.key.key < 0x110000;
    /* A paste key that nothing used is the host's, which pastes. */
    ArgandEventKind asks;
    const bool pastes = event->kind == ARGAND_EVENT_KEY && argand_clipboard_key(&event->data.key, &asks) && asks == ARGAND_EVENT_PASTE;
    reply->consume = used || !(types || pastes);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs argand_app_clock(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (ArgandTimeUs)now.tv_sec * 1000000 + (ArgandTimeUs)now.tv_nsec / 1000;
}

/* One frame at now: the live data, the feed, the clock and the frame. */
static bool argand_app_frame(ArgandApp *app, ArgandTimeUs now)
{
    if (app->live && argand_scene_feeds_run(app->live, app->scene, now) != ARGAND_RESULT_OK && getenv("ARGAND_APP_CHECK")) return false;
    if (app->feed) app->feed(app->scene, now, app->user);
    return argand_scene_advance(app->scene, now, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK &&
           argand_scene_render(app->scene, app->design, &app->frame) == ARGAND_RESULT_OK;
}

/* Linear-light source-over, as the terminal presenter flattens a cell. False
 * when the composite fails, so a dump is never written from a wrong color. */
static bool argand_app_over(ArgandRgba below, ArgandRgba above, ArgandRgba *out)
{
    *out = below;
    return argand_rgba_composite(below, above, NULL, out) == ARGAND_RESULT_OK;
}

/* The frame, one line per cell: x y scalar fg bg lead, over black, and a seventh
 * number for a cell whose letters are bold, slanted, underlined or struck. It is written to
 * PATH.tmp and renamed over PATH when complete, so a failure leaves no partial
 * file and keeps the dump that was there. */
static bool argand_app_dump(const ArgandFrame *frame, const char *path)
{
    char temporary[4096];
    if (snprintf(temporary, sizeof temporary, "%s.tmp", path) >= (int)sizeof temporary) return false;
    FILE *file = fopen(temporary, "w");
    if (!file) return false;
    const ArgandCellSize size = argand_frame_size(frame);
    const ArgandRgba matte = {0, 0, 0, 255};
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            ArgandCellView cell;
            if (argand_frame_cell(frame, at, &cell) != ARGAND_RESULT_OK) continue;
            ArgandCellBackground background = {0};
            (void)argand_frame_background(frame, at, &background);
            ArgandRgba bg, fg;
            if (!argand_app_over(matte, background.color, &bg) || !argand_app_over(bg, cell.style.foreground, &fg)) {
                fclose(file);
                remove(temporary);
                return false;
            }
            uint32_t scalar = 0x20;
            const bool lead = cell.lead.x == at.x && cell.lead.y == at.y;
            if (cell.glyph.count && cell.style.foreground.alpha && lead) {
                size_t offset = 0;
                (void)argand_utf8_decode(cell.glyph, &offset, &scalar);
            }
            fprintf(file, "%u %u %u %u %u %d", x, y, scalar, (unsigned)(fg.red << 16 | fg.green << 8 | fg.blue),
                    (unsigned)(bg.red << 16 | bg.green << 8 | bg.blue), lead ? 1 : 0);
            /* The marks of its letters, only where it has any. */
            if (cell.letters) fprintf(file, " %u", (unsigned)cell.letters);
            fputc('\n', file);
        }
    /* The data reaches the disk before the name does. */
    const bool written = fflush(file) == 0 && !ferror(file) && fsync(fileno(file)) == 0;
    if (fclose(file) != 0 || !written || rename(temporary, path) != 0) {
        remove(temporary);
        return false;
    }
    return true;
}

/* The program without a terminal on an exact clock: frame k at round(k * 1e6 / fps). */
static int argand_app_headless(ArgandApp *app, const char *title, double seconds, double fps, const char *path)
{
    const ArgandTimeUs end = (ArgandTimeUs)(seconds * 1e6 + 0.5);
    for (unsigned k = 0;; ++k) {
        const ArgandTimeUs now = (ArgandTimeUs)((double)k * 1e6 / fps + 0.5);
        if (now > end) break;
        if (app->live && argand_scene_feeds_run(app->live, app->scene, now) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: live data refused at %.3f s: %s\n", title, (double)now / 1e6, argand_scene_feeds_error(app->live));
            return 1;
        }
        if (app->feed) app->feed(app->scene, now, app->user);
        if (argand_scene_advance(app->scene, now, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
            argand_scene_render(app->scene, app->design, &app->frame) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: at %.3f s: %s\n", title, (double)now / 1e6, argand_scene_error(app->scene));
            return 1;
        }
    }
    if (path && !argand_app_dump(app->frame, path)) {
        fprintf(stderr, "%s: cannot write %s\n", title, path);
        return 1;
    }
    return 0;
}

/* The program without a terminal: time, the feed and input, checked. */
static int argand_app_check(ArgandApp *app, const char *title, double seconds)
{
    static const uint32_t keys[] = {ARGAND_KEY_TAB, ARGAND_KEY_DOWN, ARGAND_KEY_DOWN, ARGAND_KEY_ENTER, ARGAND_KEY_UP, 'a', ARGAND_KEY_TAB, ARGAND_KEY_ENTER, ARGAND_KEY_ESCAPE};
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    const int frames = (int)(seconds * 30.0);
    for (int frame = 0; frame <= frames; ++frame) {
        const ArgandTimeUs now = (ArgandTimeUs)frame * 1000000 / 30;
        if (!argand_app_frame(app, now)) {
            fprintf(stderr, "%s: at %.2f s: %s\n", title, (double)now / 1e6,
                    app->live && argand_scene_feeds_error(app->live)[0] ? argand_scene_feeds_error(app->live) : argand_scene_error(app->scene));
            return 1;
        }
        if (frame % 10 == 5) {
            const int k = frame / 10 % (int)(sizeof keys / sizeof keys[0]);
            ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = now};
            event.data.key = (ArgandKeyInput){.key = keys[k]};
            const char text[2] = {(char)keys[k], 0};
            ArgandDispatchResult result;
            (void)argand_scene_dispatch(app->scene, &event, keys[k] < 0x80 ? (ArgandByteView){text, 1} : (ArgandByteView){0}, &policy, &result);
        } else if (frame % 30 == 20) {
            /* A press and release somewhere new each second. */
            const ArgandCellPoint at = {(int32_t)((uint32_t)(frame * 7) % (app->design.columns ? app->design.columns : 1)),
                                        (int32_t)((uint32_t)(frame * 3) % (app->design.rows ? app->design.rows : 1))};
            ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_DOWN, .at = now};
            event.data.pointer = (ArgandPointerInput){.id = 1, .position = at, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true};
            ArgandDispatchResult result;
            (void)argand_scene_dispatch(app->scene, &event, (ArgandByteView){0}, &policy, &result);
            event.kind = ARGAND_EVENT_POINTER_UP;
            event.data.pointer.pressed = 0;
            (void)argand_scene_dispatch(app->scene, &event, (ArgandByteView){0}, &policy, &result);
        }
    }
    printf("%s: %.1f s, %d frames, no command or frame refused\n", title, seconds, frames + 1);
    return 0;
}

int argand_app_run(const char *title, const char *steps, unsigned columns, unsigned rows, ArgandFeed feed, void *user)
{
    return argand_app_main(0, NULL, title, steps, NULL, columns, rows, feed, user);
}

int argand_app_main(int argc, char **argv, const char *title, const char *steps, const char *live, unsigned columns,
                    unsigned rows, ArgandFeed feed, void *user)
{
    static const ArgandComponentOps ops = {.measure = argand_app_measure, .layout = argand_app_layout,
                                           .paint = argand_app_paint, .event = argand_app_event};
    ArgandApp app = {.design = {columns, rows}, .feed = feed, .user = user};
    const char *dump = NULL;
    double seconds = -1.0, fps = 60.0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--dump") && i + 1 < argc) dump = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--fps") && i + 1 < argc) fps = atof(argv[++i]);
        else {
            fprintf(stderr, "usage: %s [--seconds S] [--fps N] [--dump PATH]\n", argv[0]);
            return 2;
        }
    }
    const bool headless = dump || seconds >= 0.0;
    if (headless && seconds < 0.0) seconds = 4.0;
    if (headless && (!(seconds <= 3600.0) || !(fps >= 1.0 && fps <= 1000.0))) {
        fprintf(stderr, "%s: --seconds is 0 to 3600 and --fps 1 to 1000\n", title);
        return 2;
    }
    ArgandTree *tree = NULL;
    ArgandNodeId stage;
    ArgandPosixHost *host = NULL;
    int status = 1;
    if (argand_scene_create(NULL, NULL, &app.scene) != ARGAND_RESULT_OK) return 1;
    argand_scene_register_stock(app.scene);
#ifdef ARGAND_APP_GRAPH
    argand_scene_register_graph(app.scene);
#endif
#ifdef ARGAND_APP_SPATIAL
    argand_scene_register_spatial(app.scene);
#endif
#ifdef ARGAND_APP_SIMULATION
    argand_scene_register_simulation(app.scene);
#endif
    if (live) {
        /* The clock shows the time of day; headless runs show midnight, 1 January 1970, plus the scene's time. */
        ArgandSceneFeedOptions clock = {0};
        if (!headless && !getenv("ARGAND_APP_CHECK")) {
            const time_t wall = time(NULL);
            struct tm utc;
            if (gmtime_r(&wall, &utc)) {
                utc.tm_isdst = -1;
                clock.utc_offset_seconds = (int32_t)difftime(wall, mktime(&utc));
            }
            clock.wall_seconds = (int64_t)wall;
        }
        if (argand_scene_feeds_create(NULL, (ArgandByteView){live, strlen(live)}, &clock, &app.live) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: the live data is not valid\n", title);
            goto done;
        }
    }
    /* The document, then the scene at time zero, drawn once: as Argand Stage opens it. */
    if (argand_scene_command(app.scene, (ArgandByteView){steps, strlen(steps)}) != ARGAND_RESULT_OK ||
        argand_scene_advance(app.scene, 0, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
        argand_scene_render(app.scene, app.design, &app.frame) != ARGAND_RESULT_OK) {
        fprintf(stderr, "%s: %s\n", title, argand_scene_error(app.scene));
        goto done;
    }
    if (headless) {
        status = argand_app_headless(&app, title, seconds, fps, dump);
        goto done;
    }
    if (getenv("ARGAND_APP_CHECK")) {
        status = argand_app_check(&app, title, atof(getenv("ARGAND_APP_CHECK")));
        goto done;
    }
    ArgandPosixTerminalReport terminal;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &terminal) != ARGAND_RESULT_OK || !terminal.host_available) {
        fprintf(stderr, "%s needs a terminal on stdin and stdout\n", title);
        goto done;
    }
    terminal.capabilities.clipboard = terminal.capabilities.links = terminal.extensions;
    /* Pictures: with its own pixels where the terminal says it can, else with characters. */
    terminal.capabilities.pictures.way = terminal.extensions ? ARGAND_PICTURES_ASK : ARGAND_PICTURES_CHARACTERS;
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &app, (ArgandMountOptions){true, true, true}, &stage) != ARGAND_RESULT_OK) goto done;
    ArgandRgba palette[ARGAND_XTERM256_COLORS];
    argand_xterm256_palette(palette, ARGAND_XTERM256_COLORS);
    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = terminal.capabilities,
        .matte = {0, 0, 0, 255}, .palette = {palette, ARGAND_XTERM256_COLORS}, .output_timeout_ms = 5000,
        .alternate_screen = true, .hide_cursor = true, .report_focus = true, .catch_signals = true,
        .color_reason = terminal.color_reason, .ask_color = terminal.ask_color,
    };
    if (argand_posix_host_open(tree, 0, NULL, &options, &host) != ARGAND_RESULT_OK) goto done;
    /* At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone. */
    const ArgandPosixHostTuning tuning = {.unsynchronized = getenv("TMUX") != NULL};
    (void)argand_posix_host_tune(host, &tuning);
    /* Placed and focused before any input is read: what is typed before the first picture reaches the screen. */
    if (argand_tree_publish(tree, app.design) == ARGAND_RESULT_OK) (void)argand_tree_set_focus(tree, stage);
    const ArgandDispatchPolicy policy = {.clipboard = true};
    const ArgandTimeUs epoch = argand_app_clock();
    status = 0;
    while (!app.quit) {
        const ArgandTimeUs wall = argand_app_clock(), now = wall - epoch;
        /* Pictures in the scene keep their shape by the cells of this terminal. */
        (void)argand_tree_set_cell_pixels(argand_scene_tree(app.scene), argand_tree_cell_pixels(tree));
        if (!argand_app_frame(&app, now)) {
            status = 1;
            break;
        }
        if (!argand_tree_focus(tree).tree) (void)argand_tree_set_focus(tree, stage);
        (void)argand_tree_invalidate(tree, stage, ARGAND_INVALIDATE_PAINT);
        ArgandPosixStep step;
        if (argand_posix_host_step(host, now, &policy, &step) != ARGAND_RESULT_OK) { status = 1; break; }
        if (step.signal_number) break;
        const ArgandTimeUs spent = argand_app_clock() - wall;
        if (spent < 16666) {
            struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN};
            (void)poll(&input, 1, (int)((16666 - spent) / 1000));
        }
    }
    argand_posix_host_destroy(host);
    host = NULL;
    if (status) fprintf(stderr, "%s: %s\n", title, argand_scene_error(app.scene));
done:
    if (host) argand_posix_host_destroy(host);
    if (tree) argand_tree_destroy(tree);
    argand_scene_feeds_destroy(app.live);
    argand_scene_destroy(app.scene);
    return status;
}

#endif
