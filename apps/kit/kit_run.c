/* The run session (kit_run.h): the terminal harness, the web host, the
 * headless harness, and the step that drives them and a window.
 *
 * One step (argand_kit_run_step):
 *   1. a child that borrowed the terminal is reaped, and the terminal taken back;
 *   2. the window delivers the input it queued since the last step;
 *   3. the published size is chosen: the terminal's when one is attached,
 *      else the window's, else the last one (the web host's with --web-only);
 *   4. the application's frame hook runs;
 *   5. exactly one driver ticks and publishes: the POSIX host when a
 *      terminal is attached (it also reads and dispatches the terminal's
 *      input and presents), otherwise the run itself when a window is
 *      attached or the terminal is lent, otherwise the web host (--web-only);
 *   6. the web host delivers the browsers' input and sends the frame;
 *   7. the window presents the published frame;
 *   8. deferred work: a terminal lent to a child, a clipboard write, a
 *      window the user closed. */
#include "kit.h"
#include "kit_pace.h"
#include "kit_harness.h"

#include <argand/abi.h>
#include <argand/clipboard.h>
#include <argand/fingers.h>
#include <argand/posix_host.h>
#include <argand/text.h>
#ifdef ARGAND_KIT_WEB_HOST
#include <argand/web_host.h>
enum { WEB_POLL_FDS = ARGAND_WEB_HOST_MAX_POLL_FDS };
#else
enum { WEB_POLL_FDS = 0 };
#endif

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

enum { ARGAND_KIT_FRAME_US = 16666, ARGAND_KIT_IDLE_US = 250000, ARGAND_KIT_COPY_MAX = 1u << 20 };

struct ArgandKitRun {
    ArgandKitRunOptions options;
    char name[128];
    bool quit, in_step, headless, reduced, glib, failed;
    bool send_all;                              /* --behind send: pictures go to the terminal although it is late with the ones before */
    uint32_t script_buttons;            /* the buttons a script holds down */
    struct { bool down; int x, y; } script_fingers[ARGAND_FINGERS_LIMIT];
    bool windowed;                      /* a window was asked for: no focus reports from the terminal */
    bool reopen_tty;                    /* at the end of the step: reopen the terminal without focus reports */
    bool close_gui;                     /* at the end of the step: close the window (argand_kit_run_detach in a step) */
    uint32_t cancels;                   /* times the tree cancelled every press (argand_kit_run_cancels) */
    int signal;
    ArgandTimeUs epoch, now, last_step;
    ArgandKitPace pace;                 /* poll_loop's: when a picture is due */
    bool tty_releases;                  /* the terminal tells when a key is let go */
    bool moved;                         /* the last step sent the terminal a picture, or had one to send */
    ArgandCellSize size;                /* last published */
    ArgandColorMode color;                      /* as the terminal is sent it now, and why */
    ArgandColorReason color_reason;
    ArgandColorChoice colors;                   /* --color, or as the program chose since; the environment where it is AUTO */
    bool ask_color;
    ArgandPictureWay pictures;  /* how a terminal is given them: by asking it, unless */
    bool pictures_named;        /* --pictures says so */
    ArgandKitOrigin last;
    bool heard;                         /* the host being stepped had input: step_begin, step_end */
    ArgandResult why;                   /* what a failed step returned */
    /* terminal */
    ArgandPosixHost *tty;
    ArgandTerminalCapabilities terminal;
    ArgandRgba indexed[ARGAND_XTERM256_COLORS];
    /* window */
    ArgandKitHarness *gui;
    bool frame_due, ticked;
    ArgandTimeUs last_tick;
    /* browsers */
    bool web_only;
#ifdef ARGAND_KIT_WEB_HOST
    ArgandWebHost *web;
    ArgandTimeUs shown_at;              /* when the last address was shown */
#endif
    /* headless */
    const char *script, *dump, *record;
    double fps, seconds;
    unsigned frame_index;
    /* deferred */
    char **lend_argv;
    pid_t child;
    void (*lend_done)(void *user, int status);
    void *lend_user;
    ArgandDispatchPolicy policy;
    ArgandKeyChord keys[32];                    /* what the program keeps for itself in the terminal, and the key for the colors */
    bool colors_key;
    char pressed_link[ARGAND_LINK_TERMINAL_BYTES + 1];  /* what the window's last press was on */
};

static ArgandKitRun *current;
/* What argand_kit_app_reduced answers. An exhibit asks it on a thread of its own (apps/gallery/side.c), so it is not read from the
 * run, which that thread may outlive. */
static int reduced_now;
static bool quit_before_open;

static ArgandTimeUs monotonic(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (ArgandTimeUs)time.tv_sec * 1000000 + (ArgandTimeUs)time.tv_nsec / 1000;
}

ArgandKitRun *argand_kit_run_current(void) { return current; }
ArgandTimeUs argand_kit_run_paced(const ArgandKitRun *run, ArgandTimeUs usual) { return run ? argand_kit_pace_step(&run->pace, usual) : usual; }
void argand_kit_run_quit(ArgandKitRun *run) { if (run) run->quit = true; else quit_before_open = true; }
bool argand_kit_run_done(const ArgandKitRun *run) { return run->quit; }
int argand_kit_run_signal(const ArgandKitRun *run) { return run->signal; }
bool argand_kit_run_headless(const ArgandKitRun *run) { return run->headless; }
bool argand_kit_run_key_release(const ArgandKitRun *run) { return run->options.key_release; }
bool argand_kit_run_fingers(const ArgandKitRun *run) { return run->options.fingers; }
ArgandCellSize argand_kit_run_size(const ArgandKitRun *run) { return run->size; }
bool argand_kit_run_reduced(const ArgandKitRun *run) { return run->reduced; }
bool argand_kit_run_reduced_now(void) { return __atomic_load_n(&reduced_now, __ATOMIC_RELAXED) != 0; }
static void share_reduced(bool reduced) { __atomic_store_n(&reduced_now, reduced, __ATOMIC_RELAXED); }
static uint32_t cell_now;                   /* The same for the pixels of a cell: columns above, rows below. */
ArgandCellSize argand_kit_run_cell_now(void)
{
    const uint32_t cell = __atomic_load_n(&cell_now, __ATOMIC_RELAXED);
    return (ArgandCellSize){cell >> 16, cell & 0xffff};
}
ArgandCellSize argand_kit_run_finger_now(void) { return current ? argand_tree_finger_size(current->options.tree) : (ArgandCellSize){0}; }
static void share_cell(ArgandCellSize cell) { __atomic_store_n(&cell_now, cell.columns << 16 | cell.rows, __ATOMIC_RELAXED); }
void argand_kit_run_set_reduced(ArgandKitRun *run, bool reduced)
{
    run->reduced = reduced;
    if (run == current) share_reduced(reduced);
}
ArgandColorMode argand_kit_run_color_mode(const ArgandKitRun *run) { return run->color; }
ArgandColorReason argand_kit_run_color_reason(const ArgandKitRun *run) { return run->color_reason; }
ArgandColorChoice argand_kit_run_colors(const ArgandKitRun *run) { return run->colors; }
ArgandKitOrigin argand_kit_run_last_origin(const ArgandKitRun *run) { return run->last; }
ArgandTimeUs argand_kit_run_clock(const ArgandKitRun *run) { return monotonic() - run->epoch; }
bool argand_kit_run_lending(const ArgandKitRun *run) { return run->child > 0 || run->lend_argv; }
void argand_kit_run_set_glib(ArgandKitRun *run, bool driven) { run->glib = driven; }
bool argand_kit_run_glib_driven(const ArgandKitRun *run) { return run->glib; }
bool argand_kit_run_failed(const ArgandKitRun *run) { return run->failed; }
uint32_t argand_kit_run_cancels(const ArgandKitRun *run) { return run->cancels; }
ArgandTree *argand_kit_run_tree(const ArgandKitRun *run) { return run->options.tree; }

void argand_kit_run_frame_tick(ArgandKitRun *run)
{
    run->last_tick = argand_kit_run_clock(run);
    run->ticked = true;
    run->frame_due = true;
}

static bool web_attached(const ArgandKitRun *run)
{
#ifdef ARGAND_KIT_WEB_HOST
    return run->web != NULL;
#else
    (void)run;
    return false;
#endif
}

uint32_t argand_kit_run_available(void)
{
    uint32_t kinds = ARGAND_KIT_HARNESS_TUI | ARGAND_KIT_HARNESS_HEADLESS;
#ifdef ARGAND_KIT_HAVE_GTK
    kinds |= ARGAND_KIT_HARNESS_GUI;
#endif
#ifdef ARGAND_KIT_WEB_HOST
    kinds |= ARGAND_KIT_HARNESS_WEB;
#endif
    return kinds;
}

uint32_t argand_kit_run_attached(const ArgandKitRun *run)
{
    return (run->tty ? ARGAND_KIT_HARNESS_TUI : 0u) | (run->gui ? ARGAND_KIT_HARNESS_GUI : 0u) | (web_attached(run) ? ARGAND_KIT_HARNESS_WEB : 0u) |
           (run->headless ? ARGAND_KIT_HARNESS_HEADLESS : 0u);
}

static void announce(ArgandKitRun *run, ArgandKitHarnessKind kind, bool attached)
{
    if (run->options.hooks.attached) run->options.hooks.attached(run->options.hooks.user, kind, attached);
}

/* ---- input ----------------------------------------------------------- */

static const ArgandDispatchPolicy *policy_for(ArgandKitRun *run)
{
    const ArgandDispatchPolicy *policy = run->options.hooks.policy ? run->options.hooks.policy(run->options.hooks.user) : NULL;
    run->policy = policy ? *policy : (ArgandDispatchPolicy){.traverse_focus = !argand_kit_keyboard().tab_off};
    argand_kit_keyboard_dress(run->options.tree, false);
    run->policy.clipboard = true;
    return &run->policy;
}

/* A press and its release on one link open it in the window. A terminal and a page do that themselves. */
static void follow_link(ArgandKitRun *run, const ArgandEvent *event)
{
    if (event->kind != ARGAND_EVENT_POINTER_DOWN && event->kind != ARGAND_EVENT_POINTER_UP) return;
    ArgandCellView cell;
    const ArgandFrame *frame = argand_tree_frame(run->options.tree);
    char link[sizeof run->pressed_link] = "";
    if (event->data.pointer.button == ARGAND_BUTTON_PRIMARY && frame &&
        argand_frame_cell(frame, event->data.pointer.position, &cell) == ARGAND_RESULT_OK && cell.link.count && cell.link.count < sizeof link)
        memcpy(link, cell.link.data, cell.link.count);
    if (event->kind == ARGAND_EVENT_POINTER_UP && link[0] && !strcmp(link, run->pressed_link))
        (void)argand_kit_run_open_url(run, run->last, link);
    memcpy(run->pressed_link, event->kind == ARGAND_EVENT_POINTER_DOWN ? link : "", event->kind == ARGAND_EVENT_POINTER_DOWN ? sizeof link : 1);
}

static ArgandResult deliver_one(ArgandKitRun *run, ArgandKitOrigin from, const ArgandEvent *event, ArgandByteView key_text)
{
    const ArgandKitAppHooks *hooks = &run->options.hooks;
    ArgandDispatchResult result = {0};
    run->last = from;
    ArgandTree *tree = run->options.tree;
    if (from.kind == ARGAND_KIT_HARNESS_GUI) follow_link(run, event);
    ArgandResult status = argand_tree_dispatch(tree, event, key_text, policy_for(run), &result);
    if (status != ARGAND_RESULT_OK) return status;
    if (result.copied && from.kind == ARGAND_KIT_HARNESS_GUI && run->gui) (void)run->gui->ops->copy(run->gui, argand_tree_copied(tree));
    if (result.reserved && hooks->reserved_key && (status = hooks->reserved_key(hooks->user, from, event, key_text)) != ARGAND_RESULT_OK)
        return status;
    if (hooks->after_input && (status = hooks->after_input(hooks->user, from, &result)) != ARGAND_RESULT_OK) return status;
    /* A paste key nothing used. The terminal and the web host do the same in their own steps. */
    ArgandEventKind wanted;
    if (event->kind != ARGAND_EVENT_KEY || result.consumed || result.reserved || !argand_clipboard_key(&event->data.key, &wanted) ||
        wanted != ARGAND_EVENT_PASTE) return ARGAND_RESULT_OK;
    if (from.kind == ARGAND_KIT_HARNESS_GUI) return run->gui ? run->gui->ops->paste(run->gui) : ARGAND_RESULT_OK;
    const ArgandEvent paste = {.kind = ARGAND_EVENT_PASTE, .at = event->at, .data.text = argand_tree_copied(tree)};
    return paste.data.text.count ? deliver_one(run, from, &paste, (ArgandByteView){0}) : ARGAND_RESULT_OK;
}

ArgandResult argand_kit_run_deliver(ArgandKitRun *run, ArgandKitOrigin from, const ArgandEvent *event, ArgandByteView key_text)
{
    ArgandResult status = deliver_one(run, from, event, key_text);
    /* A hint that was pressed: its key, as if it had been typed. The library's hosts do the same. */
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    while (status == ARGAND_RESULT_OK && argand_tree_take_pressed_key(run->options.tree, &key.data.key, &key_text))
        status = deliver_one(run, from, &key, key_text);
    return status;
}

/* A host dispatches from inside its step, and says so only when an event is done: while one is being handled, the origin
 * is the host whose step it is. A step with no input leaves the one before. */
static ArgandKitOrigin step_begin(ArgandKitRun *run, ArgandKitHarnessKind kind)
{
    const ArgandKitOrigin before = run->last;
    run->last = (ArgandKitOrigin){kind, 0};
    run->heard = false;
    return before;
}

static void step_end(ArgandKitRun *run, ArgandKitOrigin before) { if (!run->heard) run->last = before; }

/* The POSIX host and the web host call these from inside their steps. */
static ArgandResult reserved_from(ArgandKitRun *run, ArgandKitHarnessKind kind, const ArgandEvent *key, ArgandByteView key_text)
{
    run->last = (ArgandKitOrigin){kind, 0};
    return run->options.hooks.reserved_key ? run->options.hooks.reserved_key(run->options.hooks.user, run->last, key, key_text) : ARGAND_RESULT_OK;
}

static ArgandResult after_from(ArgandKitRun *run, ArgandKitHarnessKind kind, const ArgandDispatchResult *dispatch)
{
    run->heard = true;
    run->last = (ArgandKitOrigin){kind, 0};
    return run->options.hooks.after_input ? run->options.hooks.after_input(run->options.hooks.user, run->last, dispatch) : ARGAND_RESULT_OK;
}

/* F8 goes through the choices of colors, where nothing in the program uses it. A program that keeps it for itself has it. */
enum { COLORS_KEY = ARGAND_KEY_F8 };

static const ArgandDispatchPolicy *tui_policy(ArgandKitRun *run)
{
    (void)policy_for(run);
    const size_t count = run->policy.reserved_count;
    run->colors_key = count < sizeof run->keys / sizeof *run->keys;
    for (size_t i = 0; run->colors_key && i < count; ++i) run->colors_key = run->policy.reserved[i].key != COLORS_KEY;
    if (!run->colors_key) return &run->policy;
    if (count) memcpy(run->keys, run->policy.reserved, count * sizeof *run->keys);
    run->keys[count] = (ArgandKeyChord){.key = COLORS_KEY};
    run->policy.reserved = run->keys;
    run->policy.reserved_count = count + 1;
    return &run->policy;
}

static ArgandResult tui_colors_key(ArgandKitRun *run, const ArgandEvent *key)
{
    ArgandDispatchResult result = {0};
    const ArgandDispatchPolicy own = {.traverse_focus = run->policy.traverse_focus, .clipboard = true};
    const ArgandResult status = argand_tree_dispatch(run->options.tree, key, (ArgandByteView){0}, &own, &result);
    if (status != ARGAND_RESULT_OK) return status;
    if (result.consumed) return after_from(run, ARGAND_KIT_HARNESS_TUI, &result);
    if (key->data.key.state != ARGAND_KEY_PRESS) return ARGAND_RESULT_OK;
    return argand_kit_run_set_colors(run, (ArgandColorChoice)((run->colors + 1) % (ARGAND_COLORS_NONE + 1)));
}

static ArgandResult tui_reserved(void *context, const ArgandEvent *key, ArgandByteView key_text)
{
    if (((ArgandKitRun *)context)->colors_key && key->data.key.key == COLORS_KEY) return tui_colors_key(context, key);
    return reserved_from(context, ARGAND_KIT_HARNESS_TUI, key, key_text);
}

static ArgandResult tui_after(void *context, const ArgandDispatchResult *dispatch) { return after_from(context, ARGAND_KIT_HARNESS_TUI, dispatch); }

/* ---- the terminal ---------------------------------------------------- */

static bool in_tmux(void) { return getenv("TMUX") != NULL; }

/* What a program writes, as a string, if it ends well and within two seconds. It gets no input. */
static bool program_says(char *const *argv, char *said, size_t room)
{
    int ends[2];
    if (pipe(ends) != 0) return false;
    (void)fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(ends[1], F_SETFD, FD_CLOEXEC);
    pid_t pid = 0;
    posix_spawn_file_actions_t files;
    bool started = posix_spawn_file_actions_init(&files) == 0;
    if (started) {
        started = posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0) == 0 &&
                  posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0) == 0 &&
                  posix_spawn_file_actions_adddup2(&files, ends[1], STDOUT_FILENO) == 0 &&
                  posix_spawnp(&pid, argv[0], &files, NULL, argv, environ) == 0;
        (void)posix_spawn_file_actions_destroy(&files);
    }
    (void)close(ends[1]);
    size_t count = 0;
    bool ended = false;
    const ArgandTimeUs until = monotonic() + 2000000;
    while (started && !ended && count + 1 < room) {
        const ArgandTimeUs now = monotonic();
        struct pollfd poller = {.fd = ends[0], .events = POLLIN};
        const int ready = now < until ? poll(&poller, 1, (int)((until - now) / 1000) + 1) : 0;
        if (ready < 0 && errno == EINTR) continue;
        const ssize_t got = ready > 0 ? read(ends[0], said + count, room - count - 1) : -1;
        if (got < 0) break;
        ended = got == 0;
        count += (size_t)got;
    }
    (void)close(ends[0]);
    said[count] = 0;
    if (!started) return false;
    /* It may have closed its output and still run. */
    int status = 0;
    pid_t gone = 0;
    while (ended && (gone = waitpid(pid, &status, WNOHANG)) == 0 && monotonic() < until) (void)poll(NULL, 0, 2);
    if (gone == pid) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    (void)kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return false;
}

/* Whether tmux passes pictures on and is only in terminals that show them, by its own word. Those terminals are not
 * asked through it: their answers would come back as keys. kitty and Ghostty are the ones that keep a picture in the
 * characters that stand for it, which is all that tmux can move. */
static bool tmux_shows_pictures(void)
{
    char *pane = getenv("TMUX_PANE"), said[1024];
    if (!pane || !*pane) return false;
    char *const argv[] = {"tmux", "show-options", "-Apv", "-t", pane, "allow-passthrough", ";", "list-clients", "-t", pane, "-F", "#{client_termtype}", NULL};
    if (!program_says(argv, said, sizeof said)) return false;
    char *line = said, *end = strchr(line, '\n');
    if (!end || (strncmp(line, "on\n", 3) && strncmp(line, "all\n", 4))) return false;
    bool any = false;
    for (line = end + 1; (end = strchr(line, '\n')) != NULL; line = end + 1) {
        unsigned major = 0, minor = 0;
        const bool kitty = !strncmp(line, "kitty(", 6) && sscanf(line + 6, "%5u.%5u", &major, &minor) == 2 && (major || minor >= 28);
        const bool ghostty = !strncmp(line, "ghostty ", 8) && sscanf(line + 8, "%5u.%5u", &major, &minor) == 2 && major;
        if (!kitty && !ghostty) return false;
        any = true;
    }
    return any;
}

static bool tui_probe(ArgandKitRun *run, bool quiet)
{
    ArgandPosixTerminalReport report;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &report) != ARGAND_RESULT_OK || !report.host_available) {
        if (!quiet)
            fprintf(stderr, "%s needs a terminal on stdin and stdout (or %s--dump PATH)\n", run->name,
                    argand_kit_run_available() & ARGAND_KIT_HARNESS_GUI ? "--gui, or --web-only, or " : "--web-only, or ");
        return false;
    }
    run->terminal = report.capabilities;
    run->terminal.clipboard = run->terminal.links = report.extensions;
    if (report.extensions || run->pictures_named) run->terminal.pictures.way = run->pictures;
    /* tmux throws away a picture that is not wrapped for it. */
    run->terminal.pictures.tmux = in_tmux();
    if (run->terminal.pictures.way == ARGAND_PICTURES_ASK && in_tmux() && tmux_shows_pictures()) run->terminal.pictures.way = ARGAND_PICTURES_KITTY;
    run->color = report.capabilities.color;
    run->color_reason = report.color_reason;
    run->ask_color = report.ask_color && run->colors == ARGAND_COLORS_AUTO;
    return true;
}

/* A step of one level in 255 is not seen, and in a sky or a slow fade most steps are that: without them a picture is
 * a half to a third of the bytes. tmux throws away what it cannot pass on and then shows nothing for a tenth of a
 * second, so it is sent less still. At the end of a synchronized frame tmux (3.8) paints its whole pane again, and
 * sends thirty times what changed to every terminal that shows it: it gets the changes alone. */
static ArgandResult tui_tune(ArgandKitRun *run)
{
#ifdef ARGAND_KIT_POSIX_TUNE
    const bool tmux = in_tmux();
    const ArgandPosixHostTuning tuning = {.hover = true, .color_tolerance = tmux ? 2 : 1, .unsynchronized = tmux, .keep_up = !run->send_all, .colors = run->colors};
    return argand_posix_host_tune(run->tty, &tuning);
#else
    (void)run;
    return ARGAND_RESULT_OK;
#endif
}

static ArgandResult tui_attach(ArgandKitRun *run, bool quiet)
{
    argand_xterm256_palette(run->indexed, ARGAND_XTERM256_COLORS);
    const ArgandPosixHostOptions host_options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = run->terminal,
        .matte = run->options.matte, .palette = {run->indexed, ARGAND_XTERM256_COLORS},
        .motion = run->reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL, .output_timeout_ms = 5000,
        .alternate_screen = true, .hide_cursor = true, .catch_signals = true,
        /* A terminal's focus loss would cancel the browsers' presses and
         * clear the tree's focus under them: do not ask for focus reports
         * while a web host mirrors the terminal. Nor beside a window: the
         * terminal loses focus whenever the user clicks into the window. */
        .report_focus = !web_attached(run) && !run->windowed,
        .reserved_key = tui_reserved, .reserved_context = run,
        .after_input = tui_after, .input_context = run, .key_release = run->options.key_release,
        .color_reason = run->color_reason, .ask_color = run->ask_color,
    };
    if (argand_posix_host_open(run->options.tree, run->now, NULL, &host_options, &run->tty) != ARGAND_RESULT_OK) {
        if (!quiet) fprintf(stderr, "%s could not open the terminal\n", run->name);
        run->tty = NULL;
        return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    (void)tui_tune(run);
    announce(run, ARGAND_KIT_HARNESS_TUI, true);
    return ARGAND_RESULT_OK;
}

static ArgandResult tui_open(ArgandKitRun *run, bool quiet)
{
    return tui_probe(run, quiet) ? tui_attach(run, quiet) : ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

static void tui_close(ArgandKitRun *run)
{
    if (!run->tty) return;
    (void)argand_posix_host_close(run->tty);  /* cancels every press */
    argand_posix_host_destroy(run->tty);
    run->tty = NULL;
    run->tty_releases = false;
    ++run->cancels;
    announce(run, ARGAND_KIT_HARNESS_TUI, false);
}

/* ---- browsers -------------------------------------------------------- */

#ifdef ARGAND_KIT_WEB_HOST
static ArgandResult web_reserved(void *context, const ArgandEvent *key, ArgandByteView key_text)
{
    return reserved_from(context, ARGAND_KIT_HARNESS_WEB, key, key_text);
}

static ArgandResult web_after(void *context, const ArgandDispatchResult *dispatch) { return after_from(context, ARGAND_KIT_HARNESS_WEB, dispatch); }

/* --serve and --web-only take an optional port: a decimal 1..65535. */
static bool parse_port(const char *text, uint16_t *out)
{
    if (!text) { *out = 0; return true; }
    char *end = NULL;
    errno = 0;
    const unsigned long value = strtoul(text, &end, 10);
    if (errno || end == text || *end || text[0] == '-' || text[0] == '+' || value < 1 || value > 65535) return false;
    *out = (uint16_t)value;
    return true;
}

/* The address goes only to a terminal: stdout when it is one, else the
 * controlling terminal. Never stderr or a redirected stdout, which are
 * often kept in a log, where the address would stay usable. */
static int address_fd = -1;

static bool open_address_output(void)
{
    if (isatty(STDOUT_FILENO)) address_fd = STDOUT_FILENO;
    else address_fd = open("/dev/tty", O_WRONLY | O_CLOEXEC);
    return address_fd >= 0;
}

/* An address works once, within 10 minutes of being made. Without a
 * terminal host, a fresh one is shown after an admission, and after 9
 * minutes with no browser connected, so there is always a way in. */
typedef enum AddressReason { ADDRESS_FIRST, ADDRESS_USED, ADDRESS_RENEWED } AddressReason;

static ArgandTimeUs renew_interval(void)
{
#ifdef ARGAND_KIT_TEST_SEAMS
    /* Test builds only (argand_kit_test): a shorter interval for kit_serve. */
    const char *milliseconds = getenv("ARGAND_KIT_TEST_RENEW_MS");
    if (milliseconds && atol(milliseconds) > 0) return (ArgandTimeUs)atol(milliseconds) * 1000;
#endif
    return (ArgandTimeUs)9 * 60 * 1000000;
}

static void show_address(const char *name, const char *url, AddressReason reason)
{
    char line[512];
    const int n = snprintf(line, sizeof line, "%s: %s %s %s\n", name,
                           reason == ADDRESS_RENEWED ? "no browser came; the earlier address expires unused. Open" : "open", url,
                           reason == ADDRESS_FIRST ? "in a browser (it works once, within 10 minutes; that tab can reload)"
                           : reason == ADDRESS_USED ? "in the next browser (the previous address has been used; this one works once, within 10 minutes)"
                           : "instead (it works once, within 10 minutes)");
    if (n <= 0 || (size_t)n >= sizeof line) return;
    fflush(stdout);
    for (size_t at = 0; at < (size_t)n;) {
        const ssize_t written = write(address_fd, line + at, (size_t)n - at);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return;
        at += (size_t)written;
    }
}

/* The web host opens before the terminal, so its address can be shown
 * before the terminal switches to the alternate screen. */
static ArgandResult web_open(ArgandKitRun *run, const char *serve, bool sized)
{
    uint16_t port = 0;
    if (!parse_port(serve, &port)) {
        fprintf(stderr, "%s: the port must be a number from 1 to 65535\n", run->name);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (!open_address_output()) {
        fprintf(stderr, "%s: --web-only needs a terminal to show its address\n", run->name);
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const ArgandKitAppHooks *hooks = &run->options.hooks;
    const ArgandWebHostOptions web_options = {
        .port = port, .title = run->name,
        .mode = run->web_only ? ARGAND_HOST_MODE_DRIVE : ARGAND_HOST_MODE_MIRROR, .matte = run->options.matte,
        .size = run->web_only && sized ? run->size : (ArgandCellSize){0, 0},
        .motion = run->reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL,
        .reserved_key = hooks->reserved_key ? web_reserved : NULL, .reserved_context = run,
        .after_input = web_after, .input_context = run,
        .links = true, .clipboard = true, .key_release = run->options.key_release, .fingers = run->options.fingers,
    };
    const ArgandResult opened = argand_web_host_open(run->options.tree, 0, NULL, &web_options, &run->web);
    if (opened != ARGAND_RESULT_OK) {
        run->web = NULL;
        fprintf(stderr, "%s could not open the web host: %s\n", run->name,
                opened == ARGAND_RESULT_INVALID_ARGUMENT ? "that port cannot be used (80 is refused)"
                : opened == ARGAND_RESULT_TRANSPORT_FAILED ? "the port is busy or cannot be bound"
                : "out of memory");
        return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    show_address(run->name, argand_web_host_url(run->web), ADDRESS_FIRST);
    announce(run, ARGAND_KIT_HARNESS_WEB, true);
    if (!run->web_only && isatty(STDIN_FILENO)) {
        printf("Press Enter to start.\n");
        fflush(stdout);
        char line[64];
        if (!fgets(line, sizeof line, stdin)) return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    return ARGAND_RESULT_OK;
}

static void web_close(ArgandKitRun *run)
{
    if (!run->web) return;
    argand_web_host_destroy(run->web);
    run->web = NULL;
    announce(run, ARGAND_KIT_HARNESS_WEB, false);
}

static ArgandResult web_step(ArgandKitRun *run, ArgandTimeUs now)
{
    ArgandWebStep step;
    const ArgandKitOrigin before = step_begin(run, ARGAND_KIT_HARNESS_WEB);
    const ArgandResult stepped = argand_web_host_step(run->web, now, policy_for(run), &step);
    step_end(run, before);
    /* Beside another driver, only that driver's failures end the application. */
    if (stepped != ARGAND_RESULT_OK && run->web_only) return stepped;
    if (stepped != ARGAND_RESULT_OK) {
        web_close(run);
        return ARGAND_RESULT_OK;
    }
    if (!run->web_only) return ARGAND_RESULT_OK;
    if (step.size.columns) run->size = step.size;
    /* A fresh address for the next browser, to the same terminal: after
     * one is used, and before an unused one expires. */
    if (step.admissions) {
        show_address(run->name, argand_web_host_url(run->web), ADDRESS_USED);
        run->shown_at = now;
    } else if (!step.clients && now - run->shown_at >= renew_interval()) {
        show_address(run->name, argand_web_host_url(run->web), ADDRESS_RENEWED);
        run->shown_at = now;
    }
    return ARGAND_RESULT_OK;
}
#endif

/* ---- services -------------------------------------------------------- */

ArgandResult argand_kit_run_set_colors(ArgandKitRun *run, ArgandColorChoice colors)
{
    if ((unsigned)colors > ARGAND_COLORS_NONE) return ARGAND_RESULT_INVALID_ARGUMENT;
    run->colors = colors;
    return run->tty ? tui_tune(run) : ARGAND_RESULT_OK;
}

ArgandResult argand_kit_run_copy(ArgandKitRun *run, ArgandKitOrigin to, ArgandByteView text)
{
    if (text.count > ARGAND_KIT_COPY_MAX || (text.count && !text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* The tree has the text, and the host of the terminal or the browsers takes it from there. */
    const ArgandResult kept = argand_tree_copy(run->options.tree, text);
    if (kept != ARGAND_RESULT_OK) return kept;
    if (to.kind == ARGAND_KIT_HARNESS_GUI && run->gui) return run->gui->ops->copy(run->gui, text);
    return (to.kind == ARGAND_KIT_HARNESS_TUI && run->tty && run->terminal.clipboard) || (to.kind == ARGAND_KIT_HARNESS_WEB && web_attached(run)) ? ARGAND_RESULT_OK
                                                                                                      : ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

static bool web_scheme(const char *url)
{
    return url && (!strncmp(url, "http://", 7) || !strncmp(url, "https://", 8)) && !strpbrk(url, " \t\r\n\"<>\\");
}

ArgandResult argand_kit_run_open_url(ArgandKitRun *run, ArgandKitOrigin to, const char *url)
{
    if (!web_scheme(url)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (to.kind == ARGAND_KIT_HARNESS_GUI && run->gui) return run->gui->ops->open_url(run->gui, url);
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

ArgandResult argand_kit_run_attach(ArgandKitRun *run, ArgandKitHarnessKind kind)
{
    if (kind == ARGAND_KIT_HARNESS_TUI) {
        if (run->tty) return ARGAND_RESULT_OK;
        if (argand_kit_run_lending(run) || run->headless || run->web_only) return ARGAND_RESULT_WRONG_PHASE;
        return tui_open(run, true);
    }
    if (kind != ARGAND_KIT_HARNESS_GUI) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
#ifdef ARGAND_KIT_HAVE_GTK
    if (run->gui) {
        run->close_gui = false;
        return ARGAND_RESULT_OK;
    }
    /* Without a GLib loop nothing would deliver the window's events. */
    if (run->headless || !run->glib || web_attached(run)) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandCellSize size = run->size.columns ? run->size : run->options.size;
    const ArgandResult status = argand_kit_gtk_open(run, run->name, size, &run->gui);
    if (status != ARGAND_RESULT_OK) return status;
    announce(run, ARGAND_KIT_HARNESS_GUI, true);
    /* A terminal opened before there was a window reports focus, and its
     * focus loss would cancel the window's press: reopen it without, at the
     * end of the step (not inside the terminal's own step). */
    if (!run->windowed && run->tty) run->reopen_tty = true;
    run->windowed = true;
    return ARGAND_RESULT_OK;
#else
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
#endif
}

static void gui_close(ArgandKitRun *run)
{
    if (!run->gui) return;
    run->gui->ops->close(run->gui);
    run->gui = NULL;
    /* Browsers say so again with each step. */
    if (run->options.key_release && !run->tty_releases) (void)argand_tree_set_key_releases(run->options.tree, false);
    run->ticked = run->frame_due = false;
    announce(run, ARGAND_KIT_HARNESS_GUI, false);
}

ArgandResult argand_kit_run_detach(ArgandKitRun *run, ArgandKitHarnessKind kind)
{
    /* Inside a step the window may be delivering its own input: it closes
     * at the end of the step. */
    if (kind == ARGAND_KIT_HARNESS_GUI) {
        if (run->in_step) run->close_gui = run->gui != NULL;
        else gui_close(run);
    } else if (kind == ARGAND_KIT_HARNESS_TUI) {
        if (run->in_step) return ARGAND_RESULT_WRONG_PHASE;
        tui_close(run);
    } else return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    return ARGAND_RESULT_OK;
}

static void free_argv(char **argv)
{
    if (!argv) return;
    for (char **p = argv; *p; ++p) free(*p);
    free(argv);
}

ArgandResult argand_kit_run_lend_terminal(ArgandKitRun *run, ArgandKitOrigin from, char *const argv[], void (*done)(void *user, int status), void *user)
{
    if (from.kind != ARGAND_KIT_HARNESS_TUI && from.kind != ARGAND_KIT_HARNESS_GUI) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (!argv || !argv[0]) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!run->tty || argand_kit_run_lending(run)) return ARGAND_RESULT_WRONG_PHASE;
    size_t n = 0;
    while (argv[n]) ++n;
    char **copy = calloc(n + 1, sizeof *copy);
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < n; ++i)
        if (!(copy[i] = strdup(argv[i]))) { free_argv(copy); return ARGAND_RESULT_ALLOCATION_FAILED; }
    run->lend_argv = copy;
    run->lend_done = done;
    run->lend_user = user;
    return ARGAND_RESULT_OK;
}

/* At the end of a step: the terminal goes to the child. */
static void lend_now(ArgandKitRun *run)
{
    char **argv = run->lend_argv;
    run->lend_argv = NULL;
    tui_close(run);
    pid_t pid = 0;
    if (posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ) != 0) {
        free_argv(argv);
        (void)tui_open(run, true);
        if (run->lend_done) run->lend_done(run->lend_user, -1);
        return;
    }
    free_argv(argv);
    run->child = pid;
}

/* At the start of a step: take the terminal back once the child is gone. */
static void reap(ArgandKitRun *run)
{
    if (run->child <= 0) return;
    int status = 0;
    const pid_t got = waitpid(run->child, &status, WNOHANG);
    if (got == 0 || (got < 0 && errno == EINTR)) return;
    run->child = 0;
    (void)tui_open(run, true);
    if (run->lend_done) run->lend_done(run->lend_user, got < 0 ? -1 : status);
}

/* ---- one step -------------------------------------------------------- */

ArgandResult argand_kit_run_step(ArgandKitRun *run, ArgandTimeUs now)
{
    if (run->in_step) return ARGAND_RESULT_WRONG_PHASE;
    if (run->quit) return ARGAND_RESULT_OK;
    run->in_step = true;
    run->frame_due = false;
    if (now < run->now) now = run->now;
    run->now = now;
    ArgandResult status = ARGAND_RESULT_OK;
    const ArgandKitAppHooks *hooks = &run->options.hooks;
    reap(run);

    if (run->gui && run->options.key_release) (void)argand_tree_set_key_releases(run->options.tree, true);
    if (run->gui && (status = run->gui->ops->input(run->gui, run, now)) != ARGAND_RESULT_OK) goto failed;

    ArgandCellSize size = run->size;
    ArgandCellSize viewport;
    if (!run->tty && run->gui && run->gui->ops->viewport(run->gui, &viewport)) size = viewport;

    if (hooks->frame) hooks->frame(hooks->user, now, size);
    argand_kit_keyboard_dress(run->options.tree, false);    /* The palette moves, and the mark with it. */

    if (run->tty) {
        ArgandPosixStep step;
        const ArgandKitOrigin before = step_begin(run, ARGAND_KIT_HARNESS_TUI);
        status = argand_posix_host_step(run->tty, now, tui_policy(run), &step);
        step_end(run, before);
        if (status != ARGAND_RESULT_OK) {
            /* A failed step has closed the host. */
            argand_posix_host_destroy(run->tty);
            run->tty = NULL;
            run->tty_releases = false;
            ++run->cancels;
            goto failed;
        }
        if (step.signal_number) {
            run->signal = step.signal_number;
            run->quit = true;
        }
        run->tty_releases = step.key_releases == ARGAND_KEY_RELEASES_COME;
        if (step.size.columns) run->size = step.size;
        run->color = step.color;
        run->color_reason = step.color_reason;
        share_cell(argand_tree_cell_pixels(run->options.tree));
        /* One that waits for a slow terminal moves too, and is still owed: a key does not bring it sooner. */
        run->moved = step.presented || argand_tree_pending(run->options.tree) != ARGAND_INVALIDATE_NONE;
    } else if (run->gui || argand_kit_run_lending(run)) {
        const ArgandMotionPolicy motion = run->reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL;
        if ((status = argand_tree_tick(run->options.tree, now, motion)) != ARGAND_RESULT_OK) goto failed;
        if ((status = argand_tree_publish(run->options.tree, size)) != ARGAND_RESULT_OK) goto failed;
        run->size = size;
    }
#ifdef ARGAND_KIT_WEB_HOST
    if (run->web && (status = web_step(run, now)) != ARGAND_RESULT_OK) goto failed;
#endif

    if (run->gui && (status = run->gui->ops->present(run->gui, argand_tree_frame(run->options.tree), run->options.matte, now)) != ARGAND_RESULT_OK)
        goto failed;

    if (run->lend_argv) lend_now(run);
    if (run->gui && (run->close_gui || run->gui->ops->closing(run->gui))) gui_close(run);
    run->close_gui = false;
    if (run->reopen_tty) {
        run->reopen_tty = false;
        if (run->tty && !argand_kit_run_lending(run)) {
            tui_close(run);
            (void)tui_open(run, true);
        }
    }
    if (!run->tty && !run->gui && !argand_kit_run_lending(run) && !(run->web_only && web_attached(run))) run->quit = true;
    run->last_step = now;
    run->in_step = false;
    return ARGAND_RESULT_OK;
failed:
    run->failed = true;
    run->why = status;
    run->quit = true;
    run->in_step = false;
    return status;
}

size_t argand_kit_run_poll_fds(const ArgandKitRun *run, struct pollfd *fds, size_t capacity)
{
    size_t n = 0;
    if (run->tty) {
        if (n < capacity) fds[n] = (struct pollfd){.fd = STDIN_FILENO, .events = POLLIN};
        ++n;
    }
#ifdef ARGAND_KIT_WEB_HOST
    if (run->web) {
        ArgandPollFd wanted[WEB_POLL_FDS];
        const size_t count = argand_web_host_poll_fds(run->web, wanted, WEB_POLL_FDS);
        for (size_t i = 0; i < count && i < WEB_POLL_FDS; ++i, ++n)
            if (n < capacity)
                fds[n] = (struct pollfd){.fd = wanted[i].fd,
                                         .events = (short)((wanted[i].want_read ? POLLIN : 0) | (wanted[i].want_write ? POLLOUT : 0))};
    }
#endif
    return n;
}

bool argand_kit_run_next_deadline(const ArgandKitRun *run, ArgandTimeUs *out)
{
    if (run->quit || run->frame_due) { *out = run->now; return true; }
    /* While the window's frame clock ticks, it paces the steps; two missed
     * frames and the run steps on its own again. */
    if (run->gui && run->ticked && argand_kit_run_clock(run) < run->last_tick + 2 * ARGAND_KIT_FRAME_US) {
        *out = run->last_tick + 2 * ARGAND_KIT_FRAME_US;
        return true;
    }
    const bool presenting = run->tty || run->gui || web_attached(run);
    *out = run->last_step + (presenting ? ARGAND_KIT_FRAME_US : ARGAND_KIT_IDLE_US);
    return true;
}

/* ---- headless -------------------------------------------------------- */

static double profile[3];
static unsigned profile_frames;

static bool headless_frame(ArgandKitRun *run)
{
    const ArgandTimeUs t0 = monotonic();
    const ArgandKitAppHooks *hooks = &run->options.hooks;
    argand_kit_keyboard_begin();
    if (hooks->frame) hooks->frame(hooks->user, run->now, run->size);
    argand_kit_keyboard_dress(run->options.tree, false);    /* The palette moves, and the mark with it. */
    const ArgandTimeUs t1 = monotonic();
    const ArgandResult ticked = argand_tree_tick(run->options.tree, run->now, run->reduced ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL);
    if (ticked != ARGAND_RESULT_OK) { fprintf(stderr, "tick failed: %d\n", (int)ticked); return false; }
    const ArgandTimeUs t2 = monotonic();
    const ArgandResult result = argand_tree_publish(run->options.tree, run->size);
    if (result != ARGAND_RESULT_OK) { fprintf(stderr, "publish failed: %d\n", (int)result); return false; }
    const ArgandTimeUs t3 = monotonic();
    profile[0] += (double)(t1 - t0); profile[1] += (double)(t2 - t1); profile[2] += (double)(t3 - t2);
    ++profile_frames;
    if (run->record) {
        char path[1024];
        snprintf(path, sizeof path, "%s/frame-%04u.cells", run->record, run->frame_index);
        argand_kit_dump_frame(argand_tree_frame(run->options.tree), run->options.matte, path);
    }
    ++run->frame_index;
    return true;
}

/* Frame k is at k * 1000000 / fps exactly, whatever was run before it. */
static bool headless_run(ArgandKitRun *run, double seconds)
{
    const ArgandTimeUs end = run->now + (ArgandTimeUs)(seconds * 1e6 + 0.5);
    while (!run->quit) {
        const ArgandTimeUs next = (ArgandTimeUs)((double)(run->frame_index) * 1e6 / run->fps + 0.5);
        if (next > end) break;
        run->now = next;
        if (!headless_frame(run)) return false;
    }
    return true;
}

static void send(ArgandKitRun *run, const ArgandEvent *event, const char *text)
{
    const ArgandByteView view = {text, text ? strlen(text) : 0};
    const ArgandResult status = argand_kit_run_deliver(run, (ArgandKitOrigin){ARGAND_KIT_HARNESS_HEADLESS, 0}, event, view);
    if (status != ARGAND_RESULT_OK) {
        /* In a terminal the same error ends the program. */
        fprintf(stderr, "%s: input failed: %s\n", run->name, argand_result_name(status));
        run->failed = true;
        run->quit = true;
    }
}

/* A script's pointer is held to what a terminal's and a window's are: a press of a button that is down already and a release of
 * one that is not go no further, and the buttons reported down are the ones that are. */
static bool script_finger;              /* the pointer of a script is a finger, on cells of 9 by 18 pixels as a web page has them */

static void pointer_with(ArgandKitRun *run, ArgandEventKind kind, int x, int y, uint32_t button, uint32_t modifiers)
{
    const uint32_t pixels = argand_kit_keyboard().finger ? argand_kit_keyboard().finger : ARGAND_FINGER_PIXELS;
    (void)argand_tree_set_finger_size(run->options.tree, script_finger ? argand_finger_cells(pixels, 9.0, 18.0) : (ArgandCellSize){0});
    if (kind == ARGAND_EVENT_POINTER_DOWN) {
        if (run->script_buttons & button) return;
        run->script_buttons |= button;
    } else if (kind == ARGAND_EVENT_POINTER_UP) {
        if (!(run->script_buttons & button)) return;
        run->script_buttons &= ~button;
    }
    ArgandEvent event = {.kind = kind, .at = run->now};
    event.data.pointer = (ArgandPointerInput){.id = ARGAND_KIT_POINTER_HEADLESS, .position = {x, y}, .button = button, .pressed = run->script_buttons,
                                              .has_position = true, .modifiers = modifiers};
    send(run, &event, NULL);
}

/* One finger of a script: what a screen would say of it. False for a word it does not know. */
static bool finger(ArgandKitRun *run, int which, const char *does, int x, int y, double pressure)
{
    if (which < 1 || which > ARGAND_FINGERS_LIMIT || !run->options.fingers) return false;
    const bool down = !strcmp(does, "down"), up = !strcmp(does, "up"), gone = !strcmp(does, "gone"), was = run->script_fingers[which - 1].down;
    if (!down && !up && !gone && strcmp(does, "move")) return false;
    if (was == down) return true;                                   /* as with a button: nothing to press or to let go */
    const ArgandPointerId id = (ArgandPointerId)(ARGAND_KIT_POINTER_FINGERS + which - 1);
    ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_CANCEL, .at = run->now, .data.pointer_cancel = {id, ARGAND_CANCEL_HOST}};
    if (!gone) {
        event.kind = down ? ARGAND_EVENT_POINTER_DOWN : up ? ARGAND_EVENT_POINTER_UP : ARGAND_EVENT_POINTER_MOVE;
        event.data.pointer = (ArgandPointerInput){.id = id, .position = {x, y}, .has_position = true, .button = down || up ? ARGAND_BUTTON_PRIMARY : 0,
                                                  .pressed = up ? 0 : ARGAND_BUTTON_PRIMARY, .kind = ARGAND_POINTER_FINGER, .pressure = (float)pressure,
                                                  .dx = down ? 0 : (float)(x - run->script_fingers[which - 1].x),
                                                  .dy = down ? 0 : (float)(y - run->script_fingers[which - 1].y)};
        run->script_fingers[which - 1].x = x;
        run->script_fingers[which - 1].y = y;
    }
    run->script_fingers[which - 1].down = !up && !gone;
    send(run, &event, NULL);
    return true;
}

static void pointer(ArgandKitRun *run, ArgandEventKind kind, int x, int y, uint32_t button)
{
    pointer_with(run, kind, x, y, button, 0);
}

/* Modifier words after a step's numbers: ctrl, shift, alt; "right" uses the secondary button. */
static uint32_t modifier_words(const char *rest, uint32_t *button)
{
    uint32_t modifiers = 0;
    if (strstr(rest, "ctrl")) modifiers |= ARGAND_MOD_CONTROL;
    if (strstr(rest, "shift")) modifiers |= ARGAND_MOD_SHIFT;
    if (strstr(rest, "alt")) modifiers |= ARGAND_MOD_ALT;
    if (button) *button = strstr(rest, "right") ? ARGAND_BUTTON_SECONDARY : ARGAND_BUTTON_PRIMARY;
    return modifiers;
}

static uint32_t named_key(const char *name)
{
    static const struct { const char *name; uint32_t key; } keys[] = {
        {"escape", ARGAND_KEY_ESCAPE}, {"enter", ARGAND_KEY_ENTER}, {"tab", ARGAND_KEY_TAB}, {"backspace", ARGAND_KEY_BACKSPACE},
        {"delete", ARGAND_KEY_DELETE}, {"home", ARGAND_KEY_HOME}, {"end", ARGAND_KEY_END}, {"pageup", ARGAND_KEY_PAGE_UP},
        {"pagedown", ARGAND_KEY_PAGE_DOWN}, {"up", ARGAND_KEY_UP}, {"down", ARGAND_KEY_DOWN}, {"left", ARGAND_KEY_LEFT},
        {"right", ARGAND_KEY_RIGHT}, {"space", ' '}, {"f1", ARGAND_KEY_F1}, {"f2", ARGAND_KEY_F2}, {"f3", ARGAND_KEY_F3},
        {"f4", ARGAND_KEY_F4}, {"f5", ARGAND_KEY_F5}, {"f6", ARGAND_KEY_F6},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        if (!strcmp(name, keys[i].name)) return keys[i].key;
    size_t offset = 0;
    uint32_t scalar = 0;
    (void)argand_utf8_decode((ArgandByteView){name, strlen(name)}, &offset, &scalar);
    return scalar;
}

/* Where text is drawn in the frame: the n-th match (1-based) within
 * columns [from, to), as the cell its first character is in. A cell's
 * glyph is read as its bytes, an empty cell as a space. */
static bool find_text(const ArgandFrame *frame, ArgandCellSize size, const char *text, int n, int from, int to, int top, int *x, int *y)
{
    static char row[16384];
    static int column[16384];
    for (int r = top; r < (int)size.rows; ++r) {
        size_t used = 0;
        for (int c = 0; c < (int)size.columns && used + 8 < sizeof row; ++c) {
            ArgandCellView cell;
            const bool drawn = argand_frame_cell(frame, (ArgandCellPoint){c, r}, &cell) == ARGAND_RESULT_OK && cell.glyph.count;
            const size_t k = drawn ? cell.glyph.count : 1;
            if (k > 7) continue;
            memcpy(row + used, drawn ? (const char *)cell.glyph.data : " ", k);
            for (size_t i = 0; i < k; ++i) column[used + i] = c;
            used += k;
        }
        row[used] = 0;
        for (const char *p = row; (p = strstr(p, text)) != NULL; ++p) {
            const int c = column[p - row];
            if (c < from || c >= to) continue;
            if (--n == 0) { *x = c; *y = r; return true; }
        }
    }
    return false;
}

/* A line in path with what has the focus, for the step "stop". */
static void tell_tree(const ArgandTree *tree, FILE *file)
{
    ArgandNodeId node = argand_tree_focus(tree);
    ArgandFocusStop stop;
    ArgandNodeGeometry place = {0};
    const bool marked = argand_tree_focus_stop(tree, &node, &stop);
    if (!node.tree || argand_tree_geometry(tree, node, &place) != ARGAND_RESULT_OK) { fprintf(file, "none\n"); return; }
    const ArgandCellRect at = place.bounds;
    if (marked)
        fprintf(file, "stop %d %d %d %d %d %u %u in %u\n", (int)stop.id, (int)stop.data, (int)stop.section, (int)(at.origin.x + stop.bounds.origin.x),
                (int)(at.origin.y + stop.bounds.origin.y), stop.bounds.size.columns, stop.bounds.size.rows, node.slot);
    else fprintf(file, "node %u %d %d %u %u\n", node.slot, (int)at.origin.x, (int)at.origin.y, at.size.columns, at.size.rows);
}

static bool tell_stop(ArgandKitRun *run, const char *path)
{
    FILE *file = fopen(path, "a");
    if (!file) return false;
    const ArgandTree *tree = run->options.tree, *inner = argand_kit_keyboard_inner();
    /* A piece in a room has a focus of its own, which counts while the keys go to it. */
    if (inner && !argand_tree_focus_stop(tree, NULL, NULL) && argand_tree_focus_by_key(inner)) { fprintf(file, "inner "); tree = inner; }
    tell_tree(tree, file);
    return fclose(file) == 0;
}

/* Each component of the piece within that a press comes to, with the cells of it that no other one covers: "node SLOT CELLS X Y",
 * where X Y is one of these. One that says where it can be pressed has a line for each such place instead, as the step "stop"
 * has it: "stop ID DATA SECTION X Y W H in SLOT CELLS X Y". */
static void tell_inner(const ArgandTree *tree, ArgandCellSize size, FILE *file)
{
    enum { MOST = 1024 };
    static struct { ArgandNodeId node; ArgandFocusStop stop; int32_t cells; ArgandCellPoint at; } seen[MOST];
    int count = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandNodeId node;
            ArgandFocusStop stop;
            if (!argand_tree_stop_at(tree, (ArgandCellPoint){x, y}, &node, &stop)) continue;
            int i = 0;
            while (i < count && (seen[i].node.slot != node.slot || seen[i].node.generation != node.generation || seen[i].stop.id != stop.id ||
                                 seen[i].stop.data != stop.data || seen[i].stop.section != stop.section)) ++i;
            if (i == MOST) continue;
            if (i == count) { seen[count].node = node; seen[count].stop = stop; seen[count].cells = 0; seen[count++].at = (ArgandCellPoint){x, y}; }
            ++seen[i].cells;
        }
    for (int i = 0; i < count; ++i) {
        const ArgandFocusStop *stop = &seen[i].stop;
        ArgandNodeGeometry place = {0};
        (void)argand_tree_geometry(tree, seen[i].node, &place);
        if (stop->bounds.size.columns)
            fprintf(file, "stop %d %d %d %d %d %u %u in", (int)stop->id, (int)stop->data, (int)stop->section, (int)(place.bounds.origin.x + stop->bounds.origin.x),
                    (int)(place.bounds.origin.y + stop->bounds.origin.y), stop->bounds.size.columns, stop->bounds.size.rows);
        else fprintf(file, "node");
        fprintf(file, " %u %d %d %d\n", seen[i].node.slot, (int)seen[i].cells, (int)seen[i].at.x, (int)seen[i].at.y);
    }
}

/* One step per line:
 *   wait MS: that much of the program's time, which passes as fast as it draws
 *   sleep MS: that much of real time, for what reads the machine's own clock; the program's stands still
 *   key NAME [ctrl] [shift] [alt] [held] [down] [up] | text WORDS... | paste TEXT | move X Y | up X Y
 *   down X Y [ctrl] [shift] [alt] [right]: the button stays down, and the moves drag, until up; held: the key repeats
 *       a program that asks for releases (key_release) gets one with each key; down: the key stays down; up: only the release
 *   click X Y [ctrl] [shift] [alt] [right] [finger] | drag X0 Y0 X1 Y1 [MS] [ctrl] [shift] [alt] [right]
 *   finger N down X Y [PRESSURE] | finger N move X Y [PRESSURE] | finger N up X Y | finger N gone
 *       the fingers 1 to 10, for a program that asks for them (fingers); gone: the system took it away
 *   wheel X Y DY [ctrl] [shift] [alt] | size C R | dump PATH | # comment
 *   click-on [@dx=N] [@dy=N] [@n=N] [@from=X] [@to=X] [@top=Y] [@right] [@finger] TEXT
 *       click where TEXT is drawn (its first cell, moved by dx and dy): the
 *       n-th match between columns from and to, from row top; fails when it is not drawn
 *   drag-on @by=DX,DY [@ms=N] [@dx=N] [@dy=N] [@n=N] [@from=X] [@to=X] [@right] TEXT
 *       drag from where TEXT is drawn by DX, DY cells
 *   stop PATH: add a line to PATH with what has the focus: "stop ID DATA SECTION X Y W H", "node N" or "none"
 *   clickables PATH: everything the program draws that can be clicked, a line each (argand_kit_hits_tell)
 *   tab on|off | focus-mark HOW: as the options of these names, while it runs */
static bool run_script(ArgandKitRun *run, const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file) { fprintf(stderr, "cannot read script %s\n", path); return false; }
    char line[2048];
    bool ok = true;
    uint32_t held = 0;
    while (ok && !run->quit && fgets(line, sizeof line, file)) {
        line[strcspn(line, "\r\n")] = 0;
        char *word = line + strspn(line, " \t");
        if (!*word || *word == '#') continue;
        char *rest = word + strcspn(word, " \t");
        if (*rest) { *rest++ = 0; rest += strspn(rest, " \t"); }
        int a = 0, b = 0, c = 0, d = 0, ms = 0;
        if (!strcmp(word, "wait")) ok = headless_run(run, atof(rest) / 1000.0);
        else if (!strcmp(word, "sleep")) {
            const long real = (long)argand_kit_clamp(atof(rest), 0, 60000);
            struct timespec left = {real / 1000, real % 1000 * 1000000};
            while (nanosleep(&left, &left) && errno == EINTR) { }
        }
        else if (!strcmp(word, "key")) {
            char name[64] = "";
            uint32_t modifiers = 0;
            sscanf(rest, "%63s", name);
            if (strstr(rest, " ctrl")) modifiers |= ARGAND_MOD_CONTROL;
            if (strstr(rest, " shift")) modifiers |= ARGAND_MOD_SHIFT;
            if (strstr(rest, " alt")) modifiers |= ARGAND_MOD_ALT;
            ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = run->now};
            const bool up = strstr(rest, " up"), repeats = strstr(rest, " held"), stays = repeats || strstr(rest, " down");
            event.data.key = (ArgandKeyInput){.key = named_key(name), .modifiers = modifiers, .state = repeats ? ARGAND_KEY_REPEAT : ARGAND_KEY_PRESS};
            const bool printable = event.data.key.key < 0x110000 && event.data.key.key >= 0x20 && !(modifiers & ~(uint32_t)ARGAND_MOD_SHIFT);
            if (!up) send(run, &event, printable ? name[1] || !strcmp(name, "space") ? (!strcmp(name, "space") ? " " : name) : name : NULL);
            if (run->options.key_release && (up || !stays)) {
                event.data.key.state = ARGAND_KEY_RELEASE;
                send(run, &event, NULL);
            }
            ok = headless_run(run, 0.05);
        } else if (!strcmp(word, "text")) {
            for (const char *p = rest; *p && ok;) {
                size_t offset = 0;
                uint32_t scalar = 0;
                const ArgandByteView remaining = {p, strlen(p)};
                if (argand_utf8_decode(remaining, &offset, &scalar) != ARGAND_RESULT_OK || !offset) break;
                char cluster[8] = {0};
                memcpy(cluster, p, offset < 7 ? offset : 7);
                ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = run->now};
                event.data.key = (ArgandKeyInput){.key = scalar};
                send(run, &event, cluster);
                event.data.key.state = ARGAND_KEY_RELEASE;
                if (run->options.key_release) send(run, &event, NULL);
                p += offset;
                ok = headless_run(run, 0.06);
            }
        } else if (!strcmp(word, "paste")) {
            /* What a terminal sends when text is pasted or a file is dragged onto it. */
            ArgandEvent event = {.kind = ARGAND_EVENT_PASTE, .at = run->now};
            event.data.text = (ArgandByteView){rest, strlen(rest)};
            send(run, &event, NULL);
            ok = headless_run(run, 0.05);
        } else if (!strcmp(word, "move") && sscanf(rest, "%d %d", &a, &b) == 2) {
            pointer(run, ARGAND_EVENT_POINTER_MOVE, a, b, 0);
            ok = headless_run(run, 0.03);
        } else if (!strcmp(word, "down") && sscanf(rest, "%d %d", &a, &b) == 2) {
            uint32_t button;
            const uint32_t modifiers = modifier_words(rest, &button);
            pointer_with(run, ARGAND_EVENT_POINTER_DOWN, a, b, button, modifiers);
            held = button;                      /* the moves until "up" drag */
        } else if (!strcmp(word, "up") && sscanf(rest, "%d %d", &a, &b) == 2) {
            pointer(run, ARGAND_EVENT_POINTER_UP, a, b, held ? held : ARGAND_BUTTON_PRIMARY);
            held = 0;
        } else if (!strcmp(word, "finger")) {
            char does[8] = "";
            double pressure = 0;
            const int said = sscanf(rest, "%d %7s %d %d %lf", &a, does, &b, &c, &pressure);
            if ((said < 4 && strcmp(does, "gone")) || !finger(run, a, does, b, c, argand_kit_clamp(pressure, 0, 1))) {
                fprintf(stderr, run->options.fingers ? "script: finger N down|move|up X Y, or finger N gone, not 'finger %s'\n"
                                                     : "script: this program does not ask for fingers: 'finger %s'\n", rest);
                ok = false;
            }
            ok = ok && headless_run(run, 0.03);
        } else if (!strcmp(word, "click") && sscanf(rest, "%d %d", &a, &b) == 2) {
            uint32_t button;
            const uint32_t modifiers = modifier_words(rest, &button);
            script_finger = strstr(rest, " finger") != NULL;
            pointer_with(run, ARGAND_EVENT_POINTER_MOVE, a, b, 0, modifiers);
            pointer_with(run, ARGAND_EVENT_POINTER_DOWN, a, b, button, modifiers);
            ok = headless_run(run, 0.05);
            pointer_with(run, ARGAND_EVENT_POINTER_UP, a, b, button, modifiers);
            script_finger = false;
            ok = ok && headless_run(run, 0.05);
        } else if (!strcmp(word, "drag") && sscanf(rest, "%d %d %d %d %d", &a, &b, &c, &d, &ms) >= 4) {
            uint32_t button;
            const uint32_t modifiers = modifier_words(rest, &button);
            if (ms <= 0) ms = 400;
            pointer_with(run, ARGAND_EVENT_POINTER_MOVE, a, b, 0, modifiers);
            pointer_with(run, ARGAND_EVENT_POINTER_DOWN, a, b, button, modifiers);
            const int steps = ms / 33 > 1 ? ms / 33 : 2;
            for (int i = 1; i <= steps && ok; ++i) {
                const double t = argand_kit_smooth((double)i / (double)steps);
                pointer_with(run, ARGAND_EVENT_POINTER_MOVE, a + (int)((c - a) * t + 0.5), b + (int)((d - b) * t + 0.5), 0, modifiers);
                ok = headless_run(run, 0.033);
            }
            pointer_with(run, ARGAND_EVENT_POINTER_UP, c, d, button, modifiers);
            ok = ok && headless_run(run, 0.05);
        } else if (!strcmp(word, "wheel") && sscanf(rest, "%d %d %d", &a, &b, &c) == 3) {
            ArgandEvent event = {.kind = ARGAND_EVENT_WHEEL, .at = run->now};
            event.data.wheel = (ArgandWheelInput){.position = {a, b}, .dy = c, .modifiers = modifier_words(rest, NULL)};
            send(run, &event, NULL);
            ok = headless_run(run, 0.03);
        } else if (!strcmp(word, "scroll") && *rest) {
            /* What the page does that a program hangs in: to a place in windows, or with a sign so far on or back from here. */
            const double windows = atof(rest);
            argand_kit_app_scroll_to(*rest == '+' || *rest == '-' ? argand_kit_app_scrolled() + windows : windows);
            ok = headless_frame(run);
        } else if (!strcmp(word, "size") && sscanf(rest, "%d %d", &a, &b) == 2) {
            run->size = (ArgandCellSize){(uint32_t)a, (uint32_t)b};
            ok = headless_frame(run);
        } else if (!strcmp(word, "click-on") || !strcmp(word, "drag-on")) {
            const bool drag = word[0] == 'd';
            int dx = 0, dy = 0, nth = 1, from = 0, to = 1 << 30, top = 0, by_x = 0, by_y = 0, duration = 400;
            uint32_t button = ARGAND_BUTTON_PRIMARY;
            while (*rest == '@') {
                if (sscanf(rest, "@by=%d,%d", &a, &b) == 2) { by_x = a; by_y = b; }
                else if (sscanf(rest, "@ms=%d", &a) == 1) duration = a;
                else if (sscanf(rest, "@dx=%d", &a) == 1) dx = a;
                else if (sscanf(rest, "@dy=%d", &a) == 1) dy = a;
                else if (sscanf(rest, "@n=%d", &a) == 1) nth = a;
                else if (sscanf(rest, "@from=%d", &a) == 1) from = a;
                else if (sscanf(rest, "@to=%d", &a) == 1) to = a;
                else if (sscanf(rest, "@top=%d", &a) == 1) top = a;
                else if (!strncmp(rest, "@right", 6)) button = ARGAND_BUTTON_SECONDARY;
                else if (!strncmp(rest, "@finger", 7)) script_finger = true;
                rest += strcspn(rest, " \t");
                rest += strspn(rest, " \t");
            }
            int x = 0, y = 0;
            ok = headless_frame(run);
            if (ok && !find_text(argand_tree_frame(run->options.tree), run->size, rest, nth, from, to, top, &x, &y)) {
                fprintf(stderr, "script: %s: \"%s\" is not drawn\n", word, rest);
                ok = false;
            }
            /* ARGAND_KIT_SCRIPT_TRACE: where each step landed, for demos written in fixed cells. */
            if (ok && getenv("ARGAND_KIT_SCRIPT_TRACE")) fprintf(stderr, "%s %s -> %d %d\n", word, rest, x + dx, y + dy);
            if (ok && drag) {
                a = x + dx; b = y + dy; c = a + by_x; d = b + by_y;
                pointer_with(run, ARGAND_EVENT_POINTER_MOVE, a, b, 0, 0);
                pointer_with(run, ARGAND_EVENT_POINTER_DOWN, a, b, button, 0);
                const int steps = duration / 33 > 1 ? duration / 33 : 2;
                for (int i = 1; i <= steps && ok; ++i) {
                    const double t = argand_kit_smooth((double)i / (double)steps);
                    pointer_with(run, ARGAND_EVENT_POINTER_MOVE, a + (int)((c - a) * t + 0.5), b + (int)((d - b) * t + 0.5), 0, 0);
                    ok = headless_run(run, 0.033);
                }
                pointer_with(run, ARGAND_EVENT_POINTER_UP, c, d, button, 0);
                ok = ok && headless_run(run, 0.05);
            } else if (ok) {
                pointer_with(run, ARGAND_EVENT_POINTER_MOVE, x + dx, y + dy, 0, 0);
                pointer_with(run, ARGAND_EVENT_POINTER_DOWN, x + dx, y + dy, button, 0);
                ok = headless_run(run, 0.05);
                pointer_with(run, ARGAND_EVENT_POINTER_UP, x + dx, y + dy, button, 0);
                script_finger = false;
                ok = ok && headless_run(run, 0.05);
            }
        } else if (!strcmp(word, "dump")) {
            ok = headless_frame(run) && argand_kit_dump_frame(argand_tree_frame(run->options.tree), run->options.matte, rest);
        } else if (!strcmp(word, "tab") || !strcmp(word, "focus-mark")) {
            if (!(ok = argand_kit_keyboard_take(word, rest))) fprintf(stderr, "script: %s: there is no %s\n", word, rest);
        } else if (!strcmp(word, "stop")) {
            /* What has the focus: a stop, a node, or nothing. */
            ok = headless_frame(run) && tell_stop(run, rest);
        } else if (!strcmp(word, "clickables")) {
            FILE *list = headless_frame(run) ? fopen(rest, "w") : NULL;
            argand_kit_hits_tell(list);
            ok = list && argand_tree_publish(run->options.tree, run->size) == ARGAND_RESULT_OK;
            argand_kit_hits_tell(NULL);
            if (ok && argand_kit_keyboard_inner()) tell_inner(argand_kit_keyboard_inner(), run->size, list);
            if (list) ok = fclose(list) == 0 && ok;
        } else if (!strcmp(word, "dump-whole")) {
            /* The moment of the dump before it, with every node painted again: no frame is run, and a publish with
             * nothing invalidated paints the tree. A cell that differs belongs to a node that changed and was not
             * named in an invalidation. */
            ok = argand_tree_publish(run->options.tree, run->size) == ARGAND_RESULT_OK &&
                 argand_kit_dump_frame(argand_tree_frame(run->options.tree), run->options.matte, rest);
        } else {
            fprintf(stderr, "script: unknown step '%s'\n", word);
            ok = false;
        }
        ok = ok && !run->failed;
    }
    fclose(file);
    return ok;
}

int argand_kit_run_script(ArgandKitRun *run)
{
    if (!run->headless) return 2;
    run->in_step = false;
    bool ok = headless_frame(run);
    if (ok && run->script) ok = run_script(run, run->script);
    else if (ok) ok = headless_run(run, run->seconds);
    if (ok && run->dump) ok = argand_kit_dump_frame(argand_tree_frame(run->options.tree), run->options.matte, run->dump);
    if (getenv("ARGAND_KIT_PROFILE") && profile_frames)
        fprintf(stderr, "%u frames: update %.2f ms, tick %.2f ms, publish %.2f ms per frame\n", profile_frames,
                profile[0] / profile_frames / 1000.0, profile[1] / profile_frames / 1000.0, profile[2] / profile_frames / 1000.0);
    return ok && !run->failed ? 0 : 1;
}

/* ---- flags ----------------------------------------------------------- */

/* What is drawn for a file or a script is the same for everybody, so nothing of the person's own is read then. */
static bool quiet_flags(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) if (!strcmp(argv[i], "--script") || !strcmp(argv[i], "--dump") || !strcmp(argv[i], "--record")) return true;
    return false;
}

static int take_flag(int *argc, char **argv, const char *name, const char **value, bool optional_value)
{
    for (int i = 1; i < *argc; ++i) {
        if (strcmp(argv[i], name)) continue;
        int used = 1;
        if (value) {
            *value = NULL;
            if (i + 1 < *argc && argv[i + 1][0] != '-') { *value = argv[i + 1]; used = 2; }
            else if (!optional_value) { fprintf(stderr, "%s needs a value\n", name); return -1; }
        }
        for (int j = i; j + used <= *argc; ++j) argv[j] = argv[j + used];
        *argc -= used;
        return 1;
    }
    return 0;
}

/* Undo a half-opened run. */
static ArgandResult open_failed(ArgandKitRun *run, ArgandResult status)
{
    if (run->gui) run->gui->ops->close(run->gui);
    tui_close(run);
#ifdef ARGAND_KIT_WEB_HOST
    if (run->web) argand_web_host_destroy(run->web);
    if (address_fd > STDERR_FILENO) close(address_fd);
    address_fd = -1;
#endif
    if (current == run) { current = NULL; share_reduced(false); share_cell((ArgandCellSize){0}); }
    free(run);
    return status;
}

ArgandResult argand_kit_run_open(const ArgandKitRunOptions *options, int *argc, char **argv, ArgandKitRun **out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    if (!options || !options->tree || !argc || !argv) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (current) return ARGAND_RESULT_WRONG_PHASE;
    ArgandKitRun *run = calloc(1, sizeof *run);
    if (!run) return ARGAND_RESULT_ALLOCATION_FAILED;
    run->options = *options;
    snprintf(run->name, sizeof run->name, "%s", options->name ? options->name : "argand");
    run->options.name = run->name;
    run->options.size = options->size.columns && options->size.rows ? options->size : (ArgandCellSize){132, 40};
    run->size = run->options.size;
    run->fps = 60.0;
    run->seconds = 4.0;
    run->color = ARGAND_COLOR_TRUECOLOR;
    run->pictures = ARGAND_PICTURES_ASK;
    run->quit = quit_before_open;
    quit_before_open = false;

    const char *value = NULL, *serve = NULL;
    bool sized = false, want_serve = false, want_tui = false, want_gui = false;
    int took = 0;
#define FLAG(name, valuep, optional) \
    if ((took = take_flag(argc, argv, name, valuep, optional)) < 0) return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT)
    FLAG("--reduced", NULL, false);
    run->reduced = took;
    argand_kit_keyboard_open(!quiet_flags(*argc, argv));
    for (int i = 0; i < 3; ++i) {
        static const char *const names[] = {"--tab", "--focus-mark", "--finger"}, *const words[] = {"on or off", "calm, strong, fill or none", "1 to 400"};
        FLAG(names[i], &value, false);
        if (took && !argand_kit_keyboard_take(names[i] + 2, value)) { fprintf(stderr, "%s %s\n", names[i], words[i]); return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT); }
    }
    FLAG("--size", &value, false);
    if (took) {
        unsigned c = 0, r = 0;
        if (sscanf(value, "%ux%u", &c, &r) != 2 || !c || !r) { fprintf(stderr, "--size CxR\n"); return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT); }
        run->size = run->options.size = (ArgandCellSize){c, r};
        sized = true;
    }
    FLAG("--script", &run->script, false);
    FLAG("--dump", &run->dump, false);
    FLAG("--record", &run->record, false);
    FLAG("--fps", &value, false);
    if (took) run->fps = atof(value);
    if (run->fps <= 0) run->fps = 60.0;
    FLAG("--seconds", &value, false);
    if (took) run->seconds = atof(value);
    FLAG("--serve", &serve, true);
    want_serve = took;
    {
        const char *only = NULL;
        FLAG("--web-only", &only, true);
        if (took) { want_serve = run->web_only = true; serve = only; }
    }
    FLAG("--color", &value, false);
    if (took) {
        if (argand_color_choice_parse(value, &run->colors) != ARGAND_RESULT_OK) {
            fprintf(stderr, "--color auto, truecolor, 256, 16 or none\n");
            return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT);
        }
        /* Without a terminal it is what the program is told that is shown. */
        static const ArgandColorMode modes[] = {ARGAND_COLOR_TRUECOLOR, ARGAND_COLOR_TRUECOLOR, ARGAND_COLOR_INDEXED, ARGAND_COLOR_SIXTEEN, ARGAND_COLOR_MONO};
        run->color = modes[run->colors];
    }
    FLAG("--pictures", &value, false);
    if (took) {
        if (argand_picture_way_parse(value, &run->pictures) != ARGAND_RESULT_OK) { fprintf(stderr, "--pictures ask, characters, kitty, iterm or sixel\n"); return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT); }
        run->pictures_named = true;
    }
    FLAG("--behind", &value, false);
    if (took) {
        if (strcmp(value, "skip") && strcmp(value, "send")) { fprintf(stderr, "--behind skip or send\n"); return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT); }
        run->send_all = !strcmp(value, "send");
    }
    FLAG("--tui", NULL, false);
    want_tui = took;
    FLAG("--gui", NULL, false);
    want_gui = took;
#undef FLAG
    want_tui = want_tui || (options->harnesses & ARGAND_KIT_HARNESS_TUI);
    want_gui = want_gui || (options->harnesses & ARGAND_KIT_HARNESS_GUI);

    run->epoch = monotonic();
    current = run;
    share_reduced(run->reduced);
    if (run->script || run->dump || run->record) {
        run->headless = true;
        if (run->options.key_release) (void)argand_tree_set_key_releases(run->options.tree, true);
        *out = run;
        return ARGAND_RESULT_OK;
    }
    if (want_gui && !(argand_kit_run_available() & ARGAND_KIT_HARNESS_GUI)) {
        fprintf(stderr, "%s: --gui is not available: this build has no window harness (GTK 4 was not found)\n", run->name);
        return open_failed(run, ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    }
    if (want_gui && want_serve) {
        fprintf(stderr, "%s: --gui cannot be combined with --serve or --web-only\n", run->name);
        return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT);
    }
    if (want_tui && run->web_only) {
        fprintf(stderr, "%s: --web-only runs without the terminal; --serve shows both\n", run->name);
        return open_failed(run, ARGAND_RESULT_INVALID_ARGUMENT);
    }
    if (!want_gui && !run->web_only) want_tui = true;
#ifndef ARGAND_KIT_WEB_HOST
    (void)serve; (void)sized;
    if (run->web_only) { fprintf(stderr, "this build has no web host\n"); return open_failed(run, ARGAND_RESULT_UNSUPPORTED_CAPABILITY); }
#endif
    if (want_tui && !tui_probe(run, false)) return open_failed(run, ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    ArgandResult status = ARGAND_RESULT_OK;
#ifdef ARGAND_KIT_WEB_HOST
    if (want_serve && (status = web_open(run, serve, sized)) != ARGAND_RESULT_OK) return open_failed(run, status);
#endif
#ifdef ARGAND_KIT_HAVE_GTK
    run->windowed = want_gui;
#endif
    if (want_tui && (status = tui_attach(run, false)) != ARGAND_RESULT_OK) return open_failed(run, status);
#ifdef ARGAND_KIT_HAVE_GTK
    if (want_gui) {
        if ((status = argand_kit_gtk_open(run, run->name, run->size, &run->gui)) != ARGAND_RESULT_OK) {
            run->gui = NULL;
            fprintf(stderr, "%s: the window could not open (no display?)\n", run->name);
            return open_failed(run, status);
        }
        announce(run, ARGAND_KIT_HARNESS_GUI, true);
    }
#endif
    *out = run;
    return ARGAND_RESULT_OK;
}

void argand_kit_run_close(ArgandKitRun *run)
{
    if (!run) return;
    if (run->child > 0) {
        /* The child has the terminal; leave it running and stop waiting. */
        run->child = 0;
    }
    gui_close(run);
    tui_close(run);
#ifdef ARGAND_KIT_WEB_HOST
    /* After the terminal, as the web host's MIRROR contract asks. */
    web_close(run);
    if (address_fd > STDERR_FILENO) close(address_fd);
    address_fd = -1;
#endif
    free_argv(run->lend_argv);
    if (current == run) { current = NULL; share_reduced(false); share_cell((ArgandCellSize){0}); }
    free(run);
}

/* ---- the loop -------------------------------------------------------- */

/* Wait for `due`, or until there is input. While the picture in the terminal moves, a key waits for the next one, which is
 * never long: drawn at once, each movement of the mouse would put a picture between two others. poll counts in whole
 * milliseconds, and what is left of the last one is slept. */
static void wait_until(ArgandKitRun *run, ArgandTimeUs due)
{
    struct pollfd fds[1 + WEB_POLL_FDS];
    const size_t capacity = sizeof fds / sizeof *fds, wanted = argand_kit_run_poll_fds(run, fds, capacity);
    const bool beat_only = run->tty && run->moved && !web_attached(run);
    const nfds_t n = beat_only ? 0 : (nfds_t)(wanted < capacity ? wanted : capacity);
    for (ArgandTimeUs now; (now = argand_kit_run_clock(run)) < due;) {
        const ArgandTimeUs left = due - now;
        if (left >= 1000) {
            if (poll(fds, n, (int)(left / 1000))) return;       /* input, or a signal */
        } else {
            if (n && poll(fds, n, 0)) return;
            const struct timespec rest = {.tv_nsec = (long)left * 1000};
            if (nanosleep(&rest, NULL)) return;
        }
    }
}

static int poll_loop(ArgandKitRun *run)
{
    while (!argand_kit_run_done(run)) {
        const ArgandTimeUs began = argand_kit_run_clock(run);
        if (argand_kit_run_step(run, argand_kit_pace_at(&run->pace, began)) != ARGAND_RESULT_OK) break;
        argand_kit_pace_done(&run->pace, began, argand_kit_run_clock(run));
        ArgandTimeUs due = 0;
        (void)argand_kit_run_next_deadline(run, &due);
        /* A step that is wanted at once, and the slow ones of a run that shows nobody anything, are not on the beat. */
        if (due > run->now && due < run->last_step + ARGAND_KIT_IDLE_US) due = argand_kit_pace_due(&run->pace);
        wait_until(run, due);
    }
    return run->failed ? 1 : 0;
}

int argand_kit_run(const ArgandKitRunOptions *options, int *argc, char **argv)
{
    ArgandKitRun *run = NULL;
    const ArgandResult opened = argand_kit_run_open(options, argc, argv, &run);
    if (opened != ARGAND_RESULT_OK) return opened == ARGAND_RESULT_INVALID_ARGUMENT ? 2 : 1;
    int status;
    if (run->headless) status = argand_kit_run_script(run);
#ifdef ARGAND_KIT_HAVE_GTK
    else if (run->gui) status = argand_kit_glib_loop(run);
#endif
    else status = poll_loop(run);
    const ArgandResult why = run->why;
    char name[sizeof run->name];
    memcpy(name, run->name, sizeof name);
    argand_kit_run_close(run);
    /* Once the terminal is itself again. */
    if (why != ARGAND_RESULT_OK) fprintf(stderr, "%s stopped on an error: %s\n", name, argand_result_name(why));
    return status;
}
