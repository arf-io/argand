/* The kit's run session: one component tree, shown by several harnesses at
 * once.
 *
 * A harness is a way to show the tree and take input for it: the terminal
 * the program was started in, a native window, browsers through the SDK's
 * web host, or a scripted headless session that writes frame dumps. An
 * application builds one ArgandTree and hands it to an AkRun; the run decides
 * who ticks and publishes the tree each step, which size is published, and
 * where each input came from. Applications that only call ak_app_run (ak.h)
 * get the same flags without knowing about any of this.
 *
 * Exactly one driver ticks and publishes per step: the terminal's POSIX host
 * when a terminal is attached; otherwise the run itself when a window is
 * attached (or the terminal is lent to a child); otherwise the web host,
 * alone with --web-only. Browsers beside a terminal see what the terminal
 * publishes.
 *
 * Everything runs on the thread that calls ak_run_step. A harness never
 * touches the tree outside a step: it hands events to ak_run_deliver and
 * borrows the published frame while presenting. docs/areas/window-harness.md
 * describes the window. */
#ifndef ARGAND_KIT_RUN_H
#define ARGAND_KIT_RUN_H

#include <argand/component.h>
#include <argand/present.h>

#include <poll.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AkHarnessKind {
    AK_HARNESS_TUI = 1u, AK_HARNESS_GUI = 2u, AK_HARNESS_WEB = 4u, AK_HARNESS_HEADLESS = 8u
} AkHarnessKind;
/* Where an input came from. client is reserved for a harness with several
 * clients and is zero today. */
typedef struct AkOrigin { AkHarnessKind kind; uint32_t client; } AkOrigin;

/* Pointer ids each harness puts on its events. Browsers use the web host's. */
enum { AK_POINTER_TUI = 0, AK_POINTER_GUI = 1, AK_POINTER_HEADLESS = 1 };

typedef struct AkAppHooks {
    /* Once per step, before the tree is ticked and published, with the
     * size that will be published. */
    void (*frame)(void *user, ArgandTimeUs now, ArgandCellSize size);
    /* A key the dispatch policy reserved. */
    ArgandResult (*reserved_key)(void *user, AkOrigin from, const ArgandEvent *key, ArgandByteView key_text);
    /* After every dispatched input, reserved or not. A good place to drain intents. */
    ArgandResult (*after_input)(void *user, AkOrigin from, const ArgandDispatchResult *dispatch);
    /* The policy for the next dispatch. NULL hook: no reserved chords, no focus traversal. */
    const ArgandDispatchPolicy *(*policy)(void *user);
    /* A harness was attached or detached. */
    void (*attached)(void *user, AkHarnessKind kind, bool attached);
    void *user;
} AkAppHooks;

typedef struct AkRunOptions {
    const char *name;           /* window title, page title and messages; copied */
    ArgandTree *tree;           /* borrowed until ak_run_close */
    ArgandRgba matte;
    ArgandCellSize size;        /* headless, web-only and first window size; zero: 132x40 */
    AkAppHooks hooks;
    uint32_t harnesses;         /* AK_HARNESS_TUI and AK_HARNESS_GUI; zero: from the flags */
} AkRunOptions;

typedef struct AkRun AkRun;

/* Parses the kit's flags and removes them from argv, then opens the
 * harnesses the flags (or options->harnesses) ask for:
 *   --tui                  the terminal on stdin and stdout
 *   --gui                  a native window (builds with GTK 4)
 *   (neither)              the terminal, unless --web-only
 *   --serve [PORT]         also serve the tree to browsers (builds with the web host)
 *   --web-only [PORT]      browsers only, no terminal
 *   --size CxR             headless, web-only and first window size
 *   --script FILE          headless: run a script of input and dump steps
 *   --dump PATH            headless: write the last frame as cells
 *   --record DIR           headless: write every frame as DIR/frame-NNNN.cells
 *   --fps N --seconds S    headless clock (default 30 fps, 4 s)
 *   --reduced              reduced motion
 *   --color MODE           mono, indexed or truecolor: what the terminal is
 *                          told it can show (ak_run_color_mode)
 * --gui is refused in a build without GTK 4, and together with --serve or
 * --web-only. On failure *out is NULL and the message has been printed; the
 * return is INVALID_ARGUMENT for a bad flag (exit status 2). */
ArgandResult ak_run_open(const AkRunOptions *options, int *argc, char **argv, AkRun **out);

/* Headless runs (--script, --dump, --record) are driven by ak_run_script,
 * which returns the process exit status. */
bool ak_run_headless(const AkRun *run);
int ak_run_script(AkRun *run);

/* For an application that owns its loop: the descriptors to wait on
 * (returns the total, which may exceed capacity), when the next step is
 * due, and the step itself. Time is microseconds on the run's own clock.
 * A window has no descriptor here: without a GLib loop, each step takes
 * the window's pending events itself. An application with a GLib loop
 * uses ak_glib.h instead. */
size_t ak_run_poll_fds(const AkRun *run, struct pollfd *fds, size_t capacity);
bool ak_run_next_deadline(const AkRun *run, ArgandTimeUs *out);
ArgandTimeUs ak_run_clock(const AkRun *run);
/* One step. WRONG_PHASE if called from inside a hook. */
ArgandResult ak_run_step(AkRun *run, ArgandTimeUs now);
bool ak_run_done(const AkRun *run);
/* The signal that ended the run (SIGINT, SIGTERM, SIGHUP), else zero. */
int ak_run_signal(const AkRun *run);
/* Detaches every harness and frees the run. */
void ak_run_close(AkRun *run);
/* Open, loop until done, close. Returns the exit status. */
int ak_run(const AkRunOptions *options, int *argc, char **argv);

/* ---- services, callable from hooks ------------------------------------ */

void ak_run_quit(AkRun *run);
/* The run in this process (there is at most one: the terminal is one per
 * process), or NULL. */
AkRun *ak_run_current(void);
/* A step of a program's own motion, usually so long, as it fits the pictures the run's terminal is given
 * (ak_app_step). `usual` where nothing paces the run, and for no run. */
ArgandTimeUs ak_run_paced(const AkRun *run, ArgandTimeUs usual);
uint32_t ak_run_attached(const AkRun *run);          /* AK_HARNESS_* mask */
uint32_t ak_run_available(void);                     /* harness kinds this build can open */
ArgandCellSize ak_run_size(const AkRun *run);        /* last published size */
bool ak_run_reduced(const AkRun *run);
/* The same of the run there is, false without one. Any thread may ask. */
bool ak_run_reduced_now(void);
void ak_run_set_reduced(AkRun *run, bool reduced);
/* What the terminal can show (TRUECOLOR without a terminal), or --color. */
ArgandColorMode ak_run_color_mode(const AkRun *run);
/* The origin of the most recent input. */
AkOrigin ak_run_last_origin(const AkRun *run);

/* Put text on a clipboard: OSC 52 for the terminal, the system clipboard
 * for the window. At most 1 MiB. UNSUPPORTED_CAPABILITY where the origin
 * has none (headless, browsers). */
ArgandResult ak_run_copy(AkRun *run, AkOrigin to, ArgandByteView text);
/* Open an http: or https: address where the origin can (the window).
 * Any other scheme is INVALID_ARGUMENT; a terminal has nowhere to open
 * one, UNSUPPORTED_CAPABILITY. */
ArgandResult ak_run_open_url(AkRun *run, AkOrigin to, const char *url);
/* Attach or detach the terminal or the window while running. Attaching the
 * window needs a GLib loop driving the run (ak_glib.h) and no web host;
 * UNSUPPORTED_CAPABILITY in builds without GTK. A terminal open before the
 * first window reports focus; it is reopened without focus reports at the
 * end of the step that attaches the window. Detaching the window from
 * inside a step closes it at the end of that step; detaching the terminal
 * from inside a step is WRONG_PHASE. */
ArgandResult ak_run_attach(AkRun *run, AkHarnessKind kind);
ArgandResult ak_run_detach(AkRun *run, AkHarnessKind kind);
/* Give the terminal to a child process (argv[0] is looked up on PATH) and
 * take it back when the child exits; the window stays live meanwhile.
 * The terminal is handed over at the end of the current step. Refused
 * (UNSUPPORTED_CAPABILITY) for a request whose origin is not the terminal
 * or the window, and (WRONG_PHASE) with no terminal attached or a child
 * already running. done, if given, gets the child's wait status. */
ArgandResult ak_run_lend_terminal(AkRun *run, AkOrigin from, char *const argv[],
                                  void (*done)(void *user, int status), void *user);
bool ak_run_lending(const AkRun *run);

/* Hand one input to the tree as if a harness had read it: dispatch with
 * the application's policy, then reserved_key and after_input. */
ArgandResult ak_run_deliver(AkRun *run, AkOrigin from, const ArgandEvent *event, ArgandByteView key_text);

#ifdef __cplusplus
}
#endif
#endif
