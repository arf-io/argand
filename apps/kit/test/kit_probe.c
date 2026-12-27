/* kit-probe: a kit application that reports what the run session did to it.
 *
 *   kit-probe --log FILE [--steps N] [--fixture] [--final PATH] [--copy TEXT] [--url URL]
 *            [--lend 'SHELL COMMAND'] [--lend-from tui|gui|headless] [--lend-at STEP | --lend-on-press]
 *            [--glib | --own-loop] [--attach-gui-at STEP] [--detach-on-x] [kit flags]
 *   kit-probe --available
 *
 * One focusable component asks for an update on every tick and repaints; a
 * post-process counts publishes; the frame hook counts steps. After N steps
 * (default 600) the probe quits and writes, to FILE, one line per thing
 * that happened (harnesses attached and detached, every input the
 * component received, every reserved key and its origin) and a summary.
 * Signal dispositions are compared before the run opens and after it
 * closes.
 *
 * --fixture paints a still frame that exercises what a window must show
 * as a terminal does: 24-bit backgrounds, text, wide glyphs, block
 * elements, braille, box drawing and translucent colours. --final writes
 * the last published frame as cells after the run closes. --available
 * prints the harness kinds this build can open (argand_kit_run_available).
 * --glib runs under a GLib main loop whatever the harnesses (as an
 * application with its own GLib loop does), --own-loop steps the run from
 * a loop of the probe's own, with argand_kit_run_step, argand_kit_run_next_deadline and
 * argand_kit_run_poll_fds (as an application with a loop and no GLib does),
 * --attach-gui-at opens a window
 * at that step, and --detach-on-x closes the window from the reserved-key
 * hook when x is pressed in it. --lend-on-press lends the terminal at the
 * step in which the component has had a pointer press, in place of a
 * counted step: the press is then held when the terminal goes, on a
 * machine of any speed.
 * Used by test_run.py and window.py. */
#include "kit.h"
#include "kit_run.h"
#include "kit_harness.h"

#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

static struct {
    FILE *log;
    unsigned steps, ticks, publishes, limit, lend_at, attach_gui_at;
    const char *copy, *url, *lend;
    ArgandKitHarnessKind lend_from;
    bool lent, done, fixture, glib, own_loop, detach_on_x, lend_on_press, pressed;
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandTimeUs first, last;   /* the run's clock at the first and the last step */
} probe;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)state; (void)context;
    *out = (ArgandCellSize){constraints.columns.min, constraints.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    (void)state;
    ++probe.ticks;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->next = (ArgandDeadline){true, info.now};
    return ARGAND_RESULT_OK;
}

static void put(ArgandPaintContext *context, int x, int y, const char *glyph, uint8_t columns, ArgandRgba fg, ArgandRgba bg)
{
    (void)argand_paint_glyph(context, (ArgandCellPoint){x, y}, (ArgandByteView){glyph, strlen(glyph)}, columns, (ArgandCellStyle){fg, bg});
}

static void text(ArgandPaintContext *context, int x, int y, const char *line, ArgandRgba fg, ArgandRgba bg)
{
    for (size_t i = 0; line[i]; ++i) {
        const char glyph[2] = {line[i], 0};
        put(context, x + (int)i, y, glyph, 1, fg, bg);
    }
}

/* The still frame (rows 0..9 of the first 40 columns). */
static void fixture(ArgandPaintContext *context)
{
    const ArgandRgba white = {230, 232, 240, 255}, ink = {12, 14, 22, 255};
    text(context, 0, 0, "probe fixture", white, (ArgandRgba){30, 40, 90, 255});
    for (int i = 0; i < 16; ++i)   /* a 24-bit ramp, background only */
        put(context, i, 1, " ", 1, white, (ArgandRgba){(uint8_t)(i * 16 + 7), (uint8_t)(250 - i * 13), (uint8_t)(i * 37 % 256), 255});
    put(context, 0, 2, "\xe6\xbc\xa2", 2, white, (ArgandRgba){120, 20, 40, 255});    /* 漢, wide */
    put(context, 2, 2, "\xe5\xad\x97", 2, white, (ArgandRgba){20, 100, 40, 255});    /* 字, wide */
    put(context, 6, 2, "\xe7\x95\x8c", 2, (ArgandRgba){250, 200, 60, 255}, ink);    /* 界, wide */
    const ArgandRgba red = {220, 40, 30, 255}, blue = {30, 60, 200, 255};
    for (int i = 0; i < 4; ++i) put(context, i, 3, "\xe2\x96\x80", 1, red, blue);    /* ▀ upper half */
    for (int i = 4; i < 8; ++i) put(context, i, 3, "\xe2\x96\x84", 1, red, blue);    /* ▄ lower half */
    put(context, 8, 3, "\xe2\x96\x88", 1, red, blue);                                /* █ full */
    put(context, 9, 3, "\xe2\x96\x8c", 1, red, blue);                                /* ▌ left half */
    static const char *const shapes[4] = {"\xf0\x9f\xac\x80", "\xf0\x9c\xb4\x80", "\xf0\x9f\xad\x8a", "\xf0\x9f\xad\xa8"};
    for (int i = 0; i < 4; ++i) put(context, 10 + i, 3, shapes[i], 1, red, blue);    /* a sextant, an octant and two wedges */
    const ArgandRgba green = {80, 230, 120, 255};
    for (int i = 0; i < 4; ++i) put(context, i, 4, "\xe2\xa3\xbf", 1, green, ink);   /* ⣿ all eight dots */
    put(context, 5, 4, "\xe2\xa0\x81", 1, green, ink);                               /* ⠁ dot 1 */
    put(context, 7, 4, "\xe2\xa2\xb8", 1, green, ink);                               /* ⢸ right column */
    for (int i = 0; i < 8; ++i)   /* translucent: flattened over the matte */
        put(context, i, 5, " ", 1, white, (ArgandRgba){255, 255, 255, 96});
    text(context, 9, 5, "half", (ArgandRgba){255, 255, 255, 140}, (ArgandRgba){200, 60, 160, 128});
    put(context, 0, 6, "\xe2\x94\x8c", 1, white, ink);                               /* ┌ */
    put(context, 1, 6, "\xe2\x94\x80", 1, white, ink);                               /* ─ */
    put(context, 2, 6, "\xe2\x94\x90", 1, white, ink);                               /* ┐ */
    put(context, 3, 6, "\xe2\x95\x90", 1, white, ink);                               /* ═ */
    put(context, 4, 6, "\xe2\x95\xad", 1, white, ink);                               /* ╭ */
    text(context, 0, 8, "The quick brown fox jumps", white, ink);
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)state;
    if (probe.fixture) {
        if (size.columns >= 40 && size.rows >= 10) fixture(context);
        return ARGAND_RESULT_OK;
    }
    char line[64];
    snprintf(line, sizeof line, "probe step %u", probe.steps);
    if (size.rows && size.columns > 20) text(context, 0, 0, line, (ArgandRgba){220, 220, 220, 255}, (ArgandRgba){0, 0, 0, 0});
    return ARGAND_RESULT_OK;
}

static const char *kind_name(ArgandKitHarnessKind kind)
{
    return kind == ARGAND_KIT_HARNESS_TUI ? "tui" : kind == ARGAND_KIT_HARNESS_GUI ? "gui" : kind == ARGAND_KIT_HARNESS_WEB ? "web" : "headless";
}

/* Every input the component receives, in one line each. */
static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *ev, ArgandEventReply *reply)
{
    (void)state; (void)context; (void)reply;
    switch (ev->kind) {
    case ARGAND_EVENT_KEY:
        fprintf(probe.log, "event key=%u modifiers=%u\n", (unsigned)ev->data.key.key, (unsigned)ev->data.key.modifiers);
        break;
    case ARGAND_EVENT_TEXT:
        fprintf(probe.log, "event text=%.*s\n", (int)ev->data.text.count, ev->data.text.data);
        break;
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_UP: case ARGAND_EVENT_POINTER_MOVE:
        if (ev->kind == ARGAND_EVENT_POINTER_DOWN) probe.pressed = true;
        fprintf(probe.log, "event pointer=%s id=%u x=%d y=%d button=%u pressed=%u\n",
                ev->kind == ARGAND_EVENT_POINTER_DOWN ? "down" : ev->kind == ARGAND_EVENT_POINTER_UP ? "up" : "move",
                (unsigned)ev->data.pointer.id, (int)ev->data.pointer.position.x, (int)ev->data.pointer.position.y,
                (unsigned)ev->data.pointer.button, (unsigned)ev->data.pointer.pressed);
        break;
    case ARGAND_EVENT_WHEEL:
        fprintf(probe.log, "event wheel x=%d y=%d dx=%d dy=%d\n", (int)ev->data.wheel.position.x, (int)ev->data.wheel.position.y,
                (int)ev->data.wheel.dx, (int)ev->data.wheel.dy);
        break;
    case ARGAND_EVENT_POINTER_CANCEL:
        fprintf(probe.log, "cancel pointer=%u\n", (unsigned)ev->data.pointer_cancel.id);
        break;
    default:
        break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult publish(void *user, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    (void)user; (void)frame; (void)now; (void)motion;
    ++probe.publishes;
    return ARGAND_RESULT_OK;
}

static void lent(void *user, int status)
{
    (void)user;
    fprintf(probe.log, "lend-done step=%u exit=%d attached=%u\n", probe.steps,
            status >= 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1, argand_kit_run_attached(argand_kit_run_current()));
    probe.done = true;
}

static void frame(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    (void)user;
    ArgandKitRun *run = argand_kit_run_current();
    if (!probe.steps) probe.first = now;
    probe.last = now;
    ++probe.steps;
    /* Focus needs a placement: from the first published frame on. */
    if (!argand_tree_focus(probe.tree).tree) (void)argand_tree_set_focus(probe.tree, probe.node);
    if (probe.steps == 1) fprintf(probe.log, "size %ux%u\n", (unsigned)size.columns, (unsigned)size.rows);
    if (probe.steps == 5 && probe.copy)
        fprintf(probe.log, "copy=%d\n", (int)argand_kit_run_copy(run, (ArgandKitOrigin){ARGAND_KIT_HARNESS_TUI, 0}, (ArgandByteView){probe.copy, strlen(probe.copy)}));
    if (probe.steps == 6 && probe.url) {
        fprintf(probe.log, "url-tui=%d\n", (int)argand_kit_run_open_url(run, (ArgandKitOrigin){ARGAND_KIT_HARNESS_TUI, 0}, probe.url));
        fprintf(probe.log, "url-headless=%d\n", (int)argand_kit_run_open_url(run, (ArgandKitOrigin){ARGAND_KIT_HARNESS_HEADLESS, 0}, probe.url));
    }
    if ((probe.lend_on_press ? probe.pressed : probe.steps == probe.lend_at) && probe.lend && !probe.lent) {
        char *argv[] = {"/bin/sh", "-c", (char *)probe.lend, NULL};
        const ArgandResult status = argand_kit_run_lend_terminal(run, (ArgandKitOrigin){probe.lend_from, 0}, argv, lent, NULL);
        fprintf(probe.log, "lend from=%s result=%d\n", kind_name(probe.lend_from), (int)status);
        probe.lent = true;
    }
    if (probe.attach_gui_at && probe.steps == probe.attach_gui_at)
        fprintf(probe.log, "attach-gui result=%d\n", (int)argand_kit_run_attach(run, ARGAND_KIT_HARNESS_GUI));
    if (probe.steps >= probe.limit && (!probe.lent || probe.done || !argand_kit_run_lending(run))) argand_kit_run_quit(run);
}

static ArgandResult after(void *user, ArgandKitOrigin from, const ArgandDispatchResult *dispatch)
{
    (void)user; (void)dispatch;
    fprintf(probe.log, "after from=%s\n", kind_name(from.kind));
    return ARGAND_RESULT_OK;
}

static ArgandResult reserved(void *user, ArgandKitOrigin from, const ArgandEvent *key, ArgandByteView text)
{
    (void)user; (void)text;
    fprintf(probe.log, "key %u from=%s\n", (unsigned)key->data.key.key, kind_name(from.kind));
    if (key->data.key.key == 'q') argand_kit_run_quit(argand_kit_run_current());
    if (key->data.key.key == 'x' && from.kind == ARGAND_KIT_HARNESS_GUI && probe.detach_on_x)
        fprintf(probe.log, "detach-gui result=%d\n", (int)argand_kit_run_detach(argand_kit_run_current(), ARGAND_KIT_HARNESS_GUI));
    return ARGAND_RESULT_OK;
}

static const ArgandDispatchPolicy *policy(void *user)
{
    (void)user;
    static const ArgandKeyChord keys[] = {{'q', 0}, {'x', 0}};
    static const ArgandDispatchPolicy reserve = {.reserved = keys, .reserved_count = 2};
    return &reserve;
}

static void attached(void *user, ArgandKitHarnessKind kind, bool on)
{
    (void)user;
    fprintf(probe.log, "%s %s step=%u\n", on ? "attach" : "detach", kind_name(kind), probe.steps);
}

/* The handler and the flags POSIX defines. glibc adds its own SA_RESTORER
 * bit to an action that has been saved and restored, which changes nothing. */
static bool same(const struct sigaction *a, const struct sigaction *b)
{
    const int flags = SA_NOCLDSTOP | SA_NOCLDWAIT | SA_NODEFER | SA_ONSTACK | SA_RESETHAND | SA_RESTART | SA_SIGINFO;
    return a->sa_handler == b->sa_handler && (a->sa_flags & flags) == (b->sa_flags & flags);
}

/* What an application that owns its loop, and has no GLib loop, does: step
 * the run, then wait on its descriptors until the next step is due. */
static int own_loop(const ArgandKitRunOptions *options, int *argc, char **argv)
{
    ArgandKitRun *run = NULL;
    const ArgandResult opened = argand_kit_run_open(options, argc, argv, &run);
    if (opened != ARGAND_RESULT_OK) return opened == ARGAND_RESULT_INVALID_ARGUMENT ? 2 : 1;
    struct pollfd fds[16];
    const size_t capacity = sizeof fds / sizeof *fds;
    while (!argand_kit_run_done(run)) {
        if (argand_kit_run_step(run, argand_kit_run_clock(run)) != ARGAND_RESULT_OK) break;
        ArgandTimeUs due = 0;
        (void)argand_kit_run_next_deadline(run, &due);
        const ArgandTimeUs after = argand_kit_run_clock(run);
        if (due > after) {
            const size_t n = argand_kit_run_poll_fds(run, fds, capacity);
            (void)poll(fds, (nfds_t)(n < capacity ? n : capacity), (int)((due - after) / 1000));
        }
    }
    const int status = argand_kit_run_failed(run) ? 1 : 0;
    argand_kit_run_close(run);
    return status;
}

int main(int argc, char **argv)
{
    const char *log = NULL, *final = NULL;
    probe.limit = 600;
    probe.lend_at = 10;
    probe.lend_from = ARGAND_KIT_HARNESS_TUI;
    int kept = 1;
    for (int i = 1; i < argc; ++i) {
        const bool value = i + 1 < argc;
        if (!strcmp(argv[i], "--available")) {
            const uint32_t kinds = argand_kit_run_available();
            printf("%s%s%s%s\n", kinds & ARGAND_KIT_HARNESS_TUI ? "tui " : "", kinds & ARGAND_KIT_HARNESS_GUI ? "gui " : "",
                   kinds & ARGAND_KIT_HARNESS_WEB ? "web " : "", kinds & ARGAND_KIT_HARNESS_HEADLESS ? "headless" : "");
            return 0;
        }
        if (!strcmp(argv[i], "--log") && value) log = argv[++i];
        else if (!strcmp(argv[i], "--final") && value) final = argv[++i];
        else if (!strcmp(argv[i], "--fixture")) probe.fixture = true;
        else if (!strcmp(argv[i], "--steps") && value) probe.limit = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--copy") && value) probe.copy = argv[++i];
        else if (!strcmp(argv[i], "--url") && value) probe.url = argv[++i];
        else if (!strcmp(argv[i], "--lend") && value) probe.lend = argv[++i];
        else if (!strcmp(argv[i], "--lend-at") && value) probe.lend_at = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--lend-on-press")) probe.lend_on_press = true;
        else if (!strcmp(argv[i], "--attach-gui-at") && value) probe.attach_gui_at = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--glib")) probe.glib = true;
        else if (!strcmp(argv[i], "--own-loop")) probe.own_loop = true;
        else if (!strcmp(argv[i], "--detach-on-x")) probe.detach_on_x = true;
        else if (!strcmp(argv[i], "--lend-from") && value) {
            const char *k = argv[++i];
            probe.lend_from = !strcmp(k, "gui") ? ARGAND_KIT_HARNESS_GUI : !strcmp(k, "headless") ? ARGAND_KIT_HARNESS_HEADLESS : ARGAND_KIT_HARNESS_TUI;
        } else argv[kept++] = argv[i];
    }
    argc = kept;
    argv[argc] = NULL;
    probe.log = log ? fopen(log, "w") : stderr;
    if (!probe.log) return 3;
    setvbuf(probe.log, NULL, _IOLBF, 0);
    static const int watched[] = {SIGPIPE, SIGINT, SIGTERM, SIGHUP, SIGCHLD, SIGWINCH};
    struct sigaction before[6], after_run[6];
    for (int i = 0; i < 6; ++i) sigaction(watched[i], NULL, &before[i]);

    ArgandTree *tree = NULL;
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .update = update, .paint = paint, .event = event};
    if (argand_tree_create(NULL, &tree) != ARGAND_RESULT_OK ||
        argand_tree_mount(tree, (ArgandNodeId){0}, &ops, NULL, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &probe.node) != ARGAND_RESULT_OK ||
        argand_tree_set_post_process(tree, publish, NULL) != ARGAND_RESULT_OK)
        return 3;
    probe.tree = tree;
    const ArgandKitRunOptions options = {
        .name = "kit-probe", .tree = tree, .matte = {10, 12, 20, 255}, .size = {80, 24},
        .hooks = {.frame = frame, .reserved_key = reserved, .after_input = after, .policy = policy, .attached = attached},
    };
    int status;
#ifdef ARGAND_KIT_HAVE_GTK
    if (probe.glib) {
        ArgandKitRun *run = NULL;
        const ArgandResult opened = argand_kit_run_open(&options, &argc, argv, &run);
        if (opened != ARGAND_RESULT_OK) status = opened == ARGAND_RESULT_INVALID_ARGUMENT ? 2 : 1;
        else {
            status = argand_kit_glib_loop(run);
            argand_kit_run_close(run);
        }
    } else
#endif
    if (probe.own_loop) status = own_loop(&options, &argc, argv);
    else status = argand_kit_run(&options, &argc, argv);
    for (int i = 0; i < 6; ++i) sigaction(watched[i], NULL, &after_run[i]);
    bool unchanged = true;
    for (int i = 0; i < 6; ++i)
        if (!same(&before[i], &after_run[i])) {
            unchanged = false;
            fprintf(probe.log, "signal %d changed: handler %p -> %p\n", watched[i], (void *)(uintptr_t)before[i].sa_handler,
                    (void *)(uintptr_t)after_run[i].sa_handler);
        }
    if (final && !argand_kit_dump_frame(argand_tree_frame(tree), options.matte, final)) fprintf(probe.log, "final dump failed\n");
    fprintf(probe.log, "steps=%u ticks=%u publishes=%u status=%d signals=%s span_us=%lld\n", probe.steps, probe.ticks, probe.publishes,
            status, unchanged ? "unchanged" : "changed", (long long)(probe.last - probe.first));
    argand_tree_destroy(tree);
    if (log) fclose(probe.log);
    return status;
}
