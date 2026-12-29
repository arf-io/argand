/* argand_app.h: run a project of several screens as a terminal application.
 *
 * One header on the plain SDK, with no other code behind it. Argand Stage's C
 * export of such a project writes it beside main.c (in the SDK's sources it is
 * apps/players/c/argand_project.h; a project of one screen gets the smaller
 * argand_app.h beside it there).
 *
 *   #define ARGAND_APP_IMPLEMENTATION
 *   #include "argand_app.h"
 *   static void on_event(ArgandApp *app, const ArgandAppEvent *event, void *user)
 *   { if (!strcmp(event->name, "/out/silence")) argand_app_set(app, "alarm-is-off", "true"); }
 *   int main(int argc, char **argv)
 *   { return argand_app_main(argc, argv, &(ArgandAppOptions){.title = "Harbour desk", .document = DOCUMENT, .on_event = on_event}); }
 *
 * DOCUMENT is an argand.screens.v1 document (<argand/scene_project.h>): the
 * screens, what they share and how one goes to another. It is drawn at its
 * designed size, centred in the terminal. Keys, text, paste, the pointer and
 * the wheel go to the screen in view. Ctrl+C copies what is selected in it;
 * with nothing selected it leaves, and so does Ctrl+Q. In a terminal that says
 * it knows more than the least (ArgandPosixTerminalReport.extensions), a copy
 * goes to its clipboard and the document's links can be opened; one that
 * answers that it has pixels gets the document's pictures with them.
 *
 * Headless, as every Argand Stage export in every language runs:
 *
 *   program [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]
 *
 * frame k is run at round(k * 1e6 / N) microseconds (N defaults to 60) while
 * that is within S. FILE says what happens at which time, a line each, such as
 * "at 1200 key b" and "at 1400 dump in-the-move.cells" (docs/PROJECTS.md, "The
 * same cells, twice"); without --seconds the run then ends with its last line.
 * The clocks show midnight, 1 January 1970, plus the project's time, and the
 * last frame is written to PATH, one line per cell: x y scalar fg bg lead,
 * colours flattened over black, and the marks of its letters where it has any
 * (argand/frame.h). Argand Stage writes the same cells for the same project
 * and the same FILE.
 *
 * --mock makes up what the program's connections would bring: the same values
 * for the same --seed, in every language. --case NAME shows them empty, missing,
 * late, much too large and so on (docs/PROJECTS.md, "Mock data"). Either of
 * the two turns it on. The window's title and a line after the end then say
 * that it was mock data. In a terminal as in a run without one.
 *
 * Link Argand::posix_host; define ARGAND_APP_GRAPH, ARGAND_APP_SPATIAL or
 * ARGAND_APP_SIMULATION (and link the library) when the document uses those
 * vocabularies. */
#ifndef ARGAND_APP_H
#define ARGAND_APP_H

#include <argand/blend.h>
#include <argand/scene_project.h>

typedef struct ArgandApp ArgandApp;

/* Something that happened in the project, once, in order. /out/<name> is what
 * the document says to its program; /project/moved and /project/refused are
 * the player's own (<argand/scene_project.h>). The text stays for the call. */
typedef struct ArgandAppEvent {
    const char *name;       /* The path, such as /out/called. */
    const char *screen;     /* The screen it came from; "" for the rules of any screen. */
    const char *payload;    /* JSON, or "". */
    double value;
    ArgandTimeUs at;        /* The project's time. */
} ArgandAppEvent;

/* Members left out are zero. on_frame, if given, is called before every frame
 * with the project's time: the place for data of your own that changes. */
typedef struct ArgandAppOptions {
    const char *title, *document;
    void (*on_event)(ArgandApp *app, const ArgandAppEvent *event, void *user);
    void (*on_frame)(ArgandApp *app, ArgandTimeUs now, void *user);
    void *user;
} ArgandAppOptions;

/* Returns a process exit status. */
int argand_app_main(int argc, char **argv, const ArgandAppOptions *options);

/* From on_event and on_frame; each takes effect in the next frame. */
/* A shared field that the program sets, as JSON of its kind: "14.2", "true", "\"text\"". "null": it has none now. */
ArgandResult argand_app_set(ArgandApp *app, const char *field, const char *json);
/* An event for the rules of the screen in view and of any screen. payload is JSON or NULL. */
ArgandResult argand_app_raise(ArgandApp *app, const char *event, double value, const char *payload);
/* A move by its id, a screen by its id, or "back". */
ArgandResult argand_app_go(ArgandApp *app, const char *move_or_screen);
/* The player itself, for all else <argand/scene_project.h> can do. */
ArgandSceneProject *argand_app_project(ArgandApp *app);
/* End the program after this frame. */
void argand_app_quit(ArgandApp *app);

#endif

#ifdef ARGAND_APP_IMPLEMENTATION

#include <argand/clipboard.h>
#include <argand/focus.h>
#include <argand/panel_transform.h>
#include <argand/posix_host.h>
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

struct ArgandApp {
    ArgandAppOptions options;
    ArgandSceneProject *project;
    ArgandFrame *frame;         /* a copy of the last one, so that it can be painted while the project goes on */
    uint64_t generation;        /* which one it is: the terminal is written to only when there is another */
    ArgandCellPoint origin;     /* where the project sits in the window */
    bool quit;
};

ArgandResult argand_app_set(ArgandApp *app, const char *field, const char *json)
{
    return argand_scene_project_set(app->project, field, (ArgandByteView){json, json ? strlen(json) : 0});
}

ArgandResult argand_app_raise(ArgandApp *app, const char *event, double value, const char *payload)
{
    return argand_scene_project_raise(app->project, event, value, (ArgandByteView){payload, payload ? strlen(payload) : 0});
}

ArgandResult argand_app_go(ArgandApp *app, const char *move_or_screen) { return argand_scene_project_go(app->project, move_or_screen); }

ArgandSceneProject *argand_app_project(ArgandApp *app) { return app->project; }

void argand_app_quit(ArgandApp *app) { app->quit = true; }

/* ---- the frame in the terminal -------------------------------------------- */

static ArgandResult argand_app_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    const ArgandCellSize design = argand_scene_project_size(((const ArgandApp *)state)->project);
    (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : design.columns,
                                  constraints.rows.bounded ? constraints.rows.max : design.rows};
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

/* An event for the project, and what a screen copied for the host. */
static bool argand_app_give(ArgandApp *app, ArgandEventContext *context, const ArgandEvent *event)
{
    ArgandDispatchResult result = {0};
    const ArgandDispatchPolicy policy = {.traverse_focus = true, .clipboard = true};
    if (argand_scene_project_dispatch(app->project, event, (ArgandByteView){0}, &policy, &result) != ARGAND_RESULT_OK) return false;
    if (result.copied) (void)argand_event_copy(context, argand_scene_project_copied(app->project));
    /* A hint that was pressed: its key comes as if it had been typed. */
    ArgandKeyInput key;
    if (argand_scene_project_take_pressed_key(app->project, &key, NULL)) (void)argand_event_press_key(context, &key);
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
    /* The tree delivers a key's text only when the key was not consumed, so a
     * key that types a character is left for its text to follow, unless the
     * screen has used the key itself (a rule for it, an editor with modes). */
    const uint32_t chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    const bool types = event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && !(event->data.key.modifiers & chord) &&
                       event->data.key.key >= 0x20 && event->data.key.key != 0x7f && event->data.key.key < 0x110000;
    /* A paste key that nothing used is the host's, which pastes. */
    ArgandEventKind asks;
    const bool pastes = event->kind == ARGAND_EVENT_KEY && argand_clipboard_key(&event->data.key, &asks) && asks == ARGAND_EVENT_PASTE;
    reply->consume = used || !(types || pastes);
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs argand_app_clock(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (ArgandTimeUs)now.tv_sec * 1000000 + (ArgandTimeUs)now.tv_nsec / 1000;
}

/* ---- the dump --------------------------------------------------------------- */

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
    if (!frame || snprintf(temporary, sizeof temporary, "%s.tmp", path) >= (int)sizeof temporary) return false;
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

/* ---- a frame ------------------------------------------------------------------ */

static char *argand_app_text(ArgandByteView view)
{
    char *text = malloc(view.count + 1);
    if (!text) return NULL;
    if (view.count) memcpy(text, view.data, view.count);
    text[view.count] = 0;
    return text;
}

static bool argand_app_fail(const ArgandApp *app, ArgandTimeUs now, const char *why)
{
    fprintf(stderr, "%s: at %.3f s: %s\n", app->options.title, (double)now / 1e6, why);
    return false;
}

/* What happened, for the program. */
static bool argand_app_events(ArgandApp *app, ArgandTimeUs now)
{
    for (;;) {
        ArgandSceneProjectEvent event;
        bool present = false;
        if (argand_scene_project_next_event(app->project, &event, &present) != ARGAND_RESULT_OK)
            return argand_app_fail(app, now, argand_scene_project_error(app->project));
        if (!present) return true;
        if (!app->options.on_event) continue;
        /* Copied: what the program does in on_event ends what the event lends. */
        char *name = argand_app_text(event.name), *screen = argand_app_text(event.screen), *payload = argand_app_text(event.payload);
        const bool made = name && screen && payload;
        if (made) app->options.on_event(app, &(ArgandAppEvent){name, screen, payload, event.value, event.at}, app->options.user);
        free(name);
        free(screen);
        free(payload);
        if (!made) return argand_app_fail(app, now, "out of memory");
    }
}

/* One frame at now. A rule that is refused ends a headless run, and in a terminal stops nothing else. */
static bool argand_app_frame(ArgandApp *app, ArgandTimeUs now, bool strict)
{
    if (app->options.on_frame) app->options.on_frame(app, now, app->options.user);
    if (argand_scene_project_advance(app->project, now, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK && strict)
        return argand_app_fail(app, now, argand_scene_project_error(app->project));
    const ArgandFrame *drawn = NULL;
    uint64_t generation = 0;
    if (argand_scene_project_render(app->project, &drawn, &generation) != ARGAND_RESULT_OK)
        return argand_app_fail(app, now, argand_scene_project_error(app->project));
    if (!app->frame || generation != app->generation) {
        ArgandFrame *copy = NULL;
        if (argand_frame_copy(NULL, drawn, &copy) != ARGAND_RESULT_OK) return argand_app_fail(app, now, "out of memory");
        argand_frame_destroy(app->frame);
        app->frame = copy;
        app->generation = generation;
    }
    /* The frames that the file of events asks for. */
    for (;;) {
        ArgandByteView wanted;
        bool present = false;
        if (argand_scene_project_script_dump(app->project, &wanted, &present) != ARGAND_RESULT_OK)
            return argand_app_fail(app, now, argand_scene_project_error(app->project));
        if (!present) break;
        char *path = argand_app_text(wanted);
        const bool written = path && argand_app_dump(app->frame, path);
        if (!written) fprintf(stderr, "%s: cannot write %s\n", app->options.title, path ? path : "a dump");
        free(path);
        if (!written) return false;
    }
    return argand_app_events(app, now);
}

/* The program without a terminal on an exact clock: frame k at round(k * 1e6 / fps), up to seconds or, when that is
 * negative, to the last line of the file of events. */
static int argand_app_headless(ArgandApp *app, double seconds, double fps, const char *path)
{
    const ArgandTimeUs end = (ArgandTimeUs)((seconds < 0.0 ? 0.0 : seconds) * 1e6 + 0.5);
    for (unsigned k = 0; !app->quit; ++k) {
        const ArgandTimeUs now = (ArgandTimeUs)((double)k * 1e6 / fps + 0.5);
        if (seconds >= 0.0 && now > end) break;
        if (!argand_app_frame(app, now, true)) return 1;
        if (seconds < 0.0 && !argand_scene_project_script_left(app->project)) break;
    }
    if (path && !argand_app_dump(app->frame, path)) {
        fprintf(stderr, "%s: cannot write %s\n", app->options.title, path);
        return 1;
    }
    return 0;
}

/* The file of events, whole, handed to the player, which reads it. */
static bool argand_app_script(ArgandApp *app, const char *path)
{
    enum { MOST = 16 << 20 };
    FILE *file = fopen(path, "rb");
    char *text = file ? malloc(MOST + 1) : NULL;
    const size_t count = text ? fread(text, 1, MOST + 1, file) : 0;
    const bool read = text && !ferror(file) && count <= MOST;
    if (file) fclose(file);
    if (!read) fprintf(stderr, "%s: cannot read %s\n", app->options.title, path);
    const bool taken = read && argand_scene_project_script(app->project, (ArgandByteView){text, count}) == ARGAND_RESULT_OK;
    if (read && !taken) fprintf(stderr, "%s: %s: %s\n", app->options.title, path, argand_scene_project_error(app->project));
    free(text);
    return taken;
}

static ArgandResult argand_app_prepare(void *context, ArgandScene *scene, const char *screen)
{
    ArgandResult result = ARGAND_RESULT_OK;
    (void)context; (void)scene; (void)screen;
#ifdef ARGAND_APP_GRAPH
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_graph(scene);
#endif
#ifdef ARGAND_APP_SPATIAL
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_spatial(scene);
#endif
#ifdef ARGAND_APP_SIMULATION
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_simulation(scene);
#endif
    return result;
}

/* The window's title says that the values are made up; its own comes back at the end. */
static void argand_app_titled(const char *title, bool on)
{
    if (on) {
        fputs("\x1b[22;2t\x1b]2;", stdout);
        for (const char *c = title; *c; ++c)
            if ((unsigned char)*c >= 0x20 && *c != 0x7f) fputc(*c, stdout);
        fputs(", mock data\x1b\\", stdout);
    } else fputs("\x1b[23;2t", stdout);
    fflush(stdout);
}

/* The program in the terminal, until it is left. */
static int argand_app_terminal(ArgandApp *app)
{
    static const ArgandComponentOps ops = {.measure = argand_app_measure, .layout = argand_app_layout,
                                           .paint = argand_app_paint, .event = argand_app_event};
    ArgandTree *tree = NULL;
    ArgandNodeId stage;
    ArgandPosixHost *host = NULL;
    ArgandPosixTerminalReport terminal;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &terminal) != ARGAND_RESULT_OK || !terminal.host_available) {
        fprintf(stderr, "%s needs a terminal on stdin and stdout (or --dump PATH)\n", app->options.title);
        return 1;
    }
    terminal.capabilities.clipboard = terminal.capabilities.links = terminal.extensions;
    /* Pictures: with its own pixels where the terminal says it can, else with characters. */
    terminal.capabilities.pictures.way = terminal.extensions ? ARGAND_PICTURES_ASK : ARGAND_PICTURES_CHARACTERS;
    int status = 1;
    const char *failed = "could not open the terminal";
    const bool titled = terminal.extensions && argand_scene_project_mocking(app->project);
    if (titled) argand_app_titled(app->options.title, true);
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &ops, app, (ArgandMountOptions){true, true, true}, &stage) != ARGAND_RESULT_OK) goto done;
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
    const ArgandPosixHostTuning tuning = {.hover = true, .color_tolerance = 1, .unsynchronized = getenv("TMUX") != NULL};
    (void)argand_posix_host_tune(host, &tuning);
    /* Placed and focused before any input is read: what is typed before the first picture reaches the screen. */
    if (argand_tree_publish(tree, argand_scene_project_size(app->project)) == ARGAND_RESULT_OK) (void)argand_tree_set_focus(tree, stage);
    const ArgandDispatchPolicy policy = {.clipboard = true};
    const ArgandTimeUs epoch = argand_app_clock();
    uint64_t shown = app->generation + 1;
    status = 0;
    while (!app->quit) {
        const ArgandTimeUs wall = argand_app_clock(), now = wall - epoch;
        /* Pictures on the screens keep their shape by the cells of this terminal. */
        (void)argand_scene_project_set_cell_pixels(app->project, argand_tree_cell_pixels(tree));
        failed = NULL;      /* a frame says itself what is wrong with it */
        if (!argand_app_frame(app, now, false)) { status = 1; break; }
        if (!argand_tree_focus(tree).tree) (void)argand_tree_set_focus(tree, stage);
        /* Only another picture is painted again. */
        if (app->generation != shown) (void)argand_tree_invalidate(tree, stage, ARGAND_INVALIDATE_PAINT);
        shown = app->generation;
        ArgandPosixStep step;
        if (argand_posix_host_step(host, now, &policy, &step) != ARGAND_RESULT_OK) { status = 1; failed = "the terminal failed"; break; }
        if (step.signal_number) { status = 128 + step.signal_number; break; }
        const ArgandTimeUs spent = argand_app_clock() - wall;
        if (spent < 16666) {
            struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN};
            (void)poll(&input, 1, (int)((16666 - spent) / 1000));
        }
    }
done:
    if (host) argand_posix_host_destroy(host);
    if (tree) argand_tree_destroy(tree);
    if (titled) argand_app_titled("", false);
    if (status == 1 && failed) fprintf(stderr, "%s: %s\n", app->options.title, failed);
    return status;
}

/* A seed, 1 to 4294967295; 0 when it is none. */
static uint32_t argand_app_seed(const char *text)
{
    const size_t digits = strspn(text, "0123456789");
    const unsigned long long seed = digits && !text[digits] && digits <= 10 ? strtoull(text, NULL, 10) : 0;
    return seed <= UINT32_MAX ? (uint32_t)seed : 0;
}

int argand_app_main(int argc, char **argv, const ArgandAppOptions *options)
{
    ArgandApp app = {.options = *options};
    const char *title = options->title, *dump = NULL, *events = NULL, *mock = NULL;    /* The case, "" for the document's. */
    double seconds = -1.0, fps = 60.0;
    uint32_t seed = 0;
    for (int i = 1; i < argc; i += 2) {
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;
        char *rest = NULL;
        if (!strcmp(argv[i], "--dump") && value) dump = value;
        else if (!strcmp(argv[i], "--events") && value) events = value;
        else if (!strcmp(argv[i], "--seconds") && value) seconds = strtod(value, &rest);
        else if (!strcmp(argv[i], "--fps") && value) fps = strtod(value, &rest);
        else if (!strcmp(argv[i], "--mock")) { mock = mock ? mock : ""; --i; }
        else if (!strcmp(argv[i], "--case") && value) mock = value;
        else if (!strcmp(argv[i], "--seed") && value) {
            mock = mock ? mock : "";
            seed = argand_app_seed(value);
            if (!seed) { fprintf(stderr, "%s: --seed is 1 to 4294967295\n", title); return 2; }
            continue;
        }
        else {
            fprintf(stderr, "usage: %s [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]\n", argv[0]);
            return 2;
        }
        if (rest && (rest == value || *rest || (argv[i][2] == 's' && !(seconds >= 0.0 && seconds <= 3600.0)) ||
                     (argv[i][2] == 'f' && !(fps >= 1.0 && fps <= 1000.0)))) {
            fprintf(stderr, "%s: --seconds is 0 to 3600 and --fps 1 to 1000\n", title);
            return 2;
        }
    }
    const bool headless = dump || events || seconds >= 0.0;
    /* As long as was asked for, or as the file of events takes, or four seconds. */
    if (headless && seconds < 0.0 && !events) seconds = 4.0;
    const ArgandSceneProjectOptions prepared = {.prepare = argand_app_prepare};
    char why[512];
    if (argand_scene_project_create(NULL, (ArgandByteView){options->document, strlen(options->document)}, &prepared, &app.project, why, sizeof why) != ARGAND_RESULT_OK) {
        fprintf(stderr, "%s: %s\n", title, why);
        return 1;
    }
    if (mock && argand_scene_project_mock(app.project, mock, seed) != ARGAND_RESULT_OK) {
        fprintf(stderr, "%s: %s\n", title, argand_scene_project_error(app.project));
        argand_scene_project_destroy(app.project);
        return 2;
    }
    int status = 1;
    if (!headless) {
        /* Clocks show the time of day; headless runs show midnight, 1 January 1970, plus the project's time. */
        const time_t wall = time(NULL);
        struct tm utc;
        if (gmtime_r(&wall, &utc)) {
            utc.tm_isdst = -1;
            (void)argand_scene_project_set_clock(app.project, (int64_t)wall, (int32_t)difftime(wall, mktime(&utc)));
        }
    }
    /* The first screen at time zero, drawn once: as Argand Stage opens it. */
    if ((!events || argand_app_script(&app, events)) && argand_app_frame(&app, 0, headless))
        status = headless ? argand_app_headless(&app, seconds, fps, dump) : argand_app_terminal(&app);
    if (app.frame && argand_scene_project_mocking(app.project)) fprintf(stderr, "%s: that was mock data, made up by the program\n", title);
    argand_frame_destroy(app.frame);
    argand_scene_project_destroy(app.project);
    return status;
}

#endif
