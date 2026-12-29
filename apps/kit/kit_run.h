/* The kit's run session: one component tree, shown by several harnesses at
 * once.
 *
 * A harness is a way to show the tree and take input for it: the terminal
 * the program was started in, a native window, browsers through the SDK's
 * web host, or a scripted headless session that writes frame dumps. An
 * application builds one ArgandTree and hands it to an ArgandKitRun; the run decides
 * who ticks and publishes the tree each step, which size is published, and
 * where each input came from. Applications that only call argand_kit_app_run (kit.h)
 * get the same flags without knowing about any of this.
 *
 * Exactly one driver ticks and publishes per step: the terminal's POSIX host
 * when a terminal is attached; otherwise the run itself when a window is
 * attached (or the terminal is lent to a child); otherwise the web host,
 * alone with --web-only. Browsers beside a terminal see what the terminal
 * publishes.
 *
 * Everything runs on the thread that calls argand_kit_run_step. A harness never
 * touches the tree outside a step: it hands events to argand_kit_run_deliver and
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

typedef enum ArgandKitHarnessKind {
    ARGAND_KIT_HARNESS_TUI = 1u, ARGAND_KIT_HARNESS_GUI = 2u, ARGAND_KIT_HARNESS_WEB = 4u, ARGAND_KIT_HARNESS_HEADLESS = 8u
} ArgandKitHarnessKind;
/* Where an input came from. client is reserved for a harness with several
 * clients and is zero today. */
typedef struct ArgandKitOrigin { ArgandKitHarnessKind kind; uint32_t client; } ArgandKitOrigin;

/* Pointer ids each harness puts on its events. Browsers use the web host's. The fingers of a window and of a script
 * (ArgandKitRunOptions.fingers) are numbered on from the last. */
enum { ARGAND_KIT_POINTER_TUI = 0, ARGAND_KIT_POINTER_GUI = 1, ARGAND_KIT_POINTER_HEADLESS = 1, ARGAND_KIT_POINTER_FINGERS = 2 };

typedef struct ArgandKitAppHooks {
    /* Once per step, before the tree is ticked and published, with the
     * size that will be published. */
    void (*frame)(void *user, ArgandTimeUs now, ArgandCellSize size);
    /* A key the dispatch policy reserved. */
    ArgandResult (*reserved_key)(void *user, ArgandKitOrigin from, const ArgandEvent *key, ArgandByteView key_text);
    /* After every dispatched input, reserved or not. A good place to drain intents. */
    ArgandResult (*after_input)(void *user, ArgandKitOrigin from, const ArgandDispatchResult *dispatch);
    /* The policy for the next dispatch. NULL hook, or NULL from it: no reserved chords, and Tab goes through
     * everything that can be clicked, unless the person turned that off (argand_kit_keyboard). */
    const ArgandDispatchPolicy *(*policy)(void *user);
    /* A harness was attached or detached. */
    void (*attached)(void *user, ArgandKitHarnessKind kind, bool attached);
    void *user;
} ArgandKitAppHooks;

typedef struct ArgandKitRunOptions {
    const char *name;           /* window title, page title and messages; copied */
    ArgandTree *tree;           /* borrowed until argand_kit_run_close */
    ArgandRgba matte;
    ArgandCellSize size;        /* headless, web-only and first window size; zero: 132x40 */
    ArgandKitAppHooks hooks;
    uint32_t harnesses;         /* ARGAND_KIT_HARNESS_TUI and ARGAND_KIT_HARNESS_GUI; zero: from the flags */
    bool key_release;           /* ArgandKitAppOptions.key_release (kit.h) */
    bool fingers;               /* ArgandKitAppOptions.fingers */
} ArgandKitRunOptions;

typedef struct ArgandKitRun ArgandKitRun;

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
 *   --color CHOICE         auto, truecolor, 256, 16 or none: the colors that the terminal is sent
 *                          (argand_kit_run_set_colors); auto, which is so without it, is every color
 *                          but for terminals that are known to show fewer (posix_host.h)
 * --gui is refused in a build without GTK 4, and together with --serve or
 * --web-only. On failure *out is NULL and the message has been printed; the
 * return is INVALID_ARGUMENT for a bad flag (exit status 2). */
ArgandResult argand_kit_run_open(const ArgandKitRunOptions *options, int *argc, char **argv, ArgandKitRun **out);

/* Headless runs (--script, --dump, --record) are driven by argand_kit_run_script,
 * which returns the process exit status. */
bool argand_kit_run_headless(const ArgandKitRun *run);
/* The tree of the scene that this frame shows in a component and gave to argand_kit_keyboard_tree; NULL when it shows none.
 * begin forgets the last frame's. For the script steps that say what has the focus and what can be clicked. */
void argand_kit_keyboard_begin(void);
const ArgandTree *argand_kit_keyboard_inner(void);
/* The mark and the ends for the run loop's own tree. */
void argand_kit_keyboard_dress(ArgandTree *tree, bool leaves);
int argand_kit_run_script(ArgandKitRun *run);

/* For an application that owns its loop: the descriptors to wait on
 * (returns the total, which may exceed capacity), when the next step is
 * due, and the step itself. Time is microseconds on the run's own clock.
 * A window has no descriptor here: without a GLib loop, each step takes
 * the window's pending events itself. An application with a GLib loop
 * uses kit_glib.h instead. */
size_t argand_kit_run_poll_fds(const ArgandKitRun *run, struct pollfd *fds, size_t capacity);
bool argand_kit_run_next_deadline(const ArgandKitRun *run, ArgandTimeUs *out);
ArgandTimeUs argand_kit_run_clock(const ArgandKitRun *run);
/* One step. WRONG_PHASE if called from inside a hook. */
ArgandResult argand_kit_run_step(ArgandKitRun *run, ArgandTimeUs now);
bool argand_kit_run_done(const ArgandKitRun *run);
/* The signal that ended the run (SIGINT, SIGTERM, SIGHUP), else zero. */
int argand_kit_run_signal(const ArgandKitRun *run);
/* Detaches every harness and frees the run. */
void argand_kit_run_close(ArgandKitRun *run);
/* Open, loop until done, close. Returns the exit status. */
int argand_kit_run(const ArgandKitRunOptions *options, int *argc, char **argv);

/* ---- services, callable from hooks ------------------------------------ */

void argand_kit_run_quit(ArgandKitRun *run);
/* The run in this process (there is at most one: the terminal is one per
 * process), or NULL. */
ArgandKitRun *argand_kit_run_current(void);
/* A step of a program's own motion, usually so long, as it fits the pictures the run's terminal is given
 * (argand_kit_app_step). `usual` where nothing paces the run, and for no run. */
ArgandTimeUs argand_kit_run_paced(const ArgandKitRun *run, ArgandTimeUs usual);
uint32_t argand_kit_run_attached(const ArgandKitRun *run);    /* ARGAND_KIT_HARNESS_* mask */
uint32_t argand_kit_run_available(void);                      /* harness kinds this build can open */
ArgandCellSize argand_kit_run_size(const ArgandKitRun *run);  /* last published size */
bool argand_kit_run_reduced(const ArgandKitRun *run);
/* The same of the run there is, false without one. Any thread may ask. */
bool argand_kit_run_reduced_now(void);
/* The pixels of a cell of the run's terminal, zero while nobody knows. Any thread may ask. */
ArgandCellSize argand_kit_run_cell_now(void);
ArgandCellSize argand_kit_run_finger_now(void);
void argand_kit_run_set_reduced(ArgandKitRun *run, bool reduced);
/* The colors that the terminal is sent now (TRUECOLOR without a terminal), and why. */
ArgandColorMode argand_kit_run_color_mode(const ArgandKitRun *run);
ArgandColorReason argand_kit_run_color_reason(const ArgandKitRun *run);
/* What the person chose, with --color or since, and another choice, which is seen at once. For a program with settings of its
 * own. In every program F8 goes through the choices, in the terminal, where the program does not use that key. */
ArgandColorChoice argand_kit_run_colors(const ArgandKitRun *run);
ArgandResult argand_kit_run_set_colors(ArgandKitRun *run, ArgandColorChoice colors);
/* The origin of the most recent input. */
ArgandKitOrigin argand_kit_run_last_origin(const ArgandKitRun *run);

/* Put text on a clipboard: the terminal's (clipboard.h says what a terminal
 * takes), the system's for the window, the browser's for a page. At most
 * 1 MiB. Every copy also sets the program's own, argand_tree_copied, which is
 * all that a headless session and a terminal without a clipboard have: there
 * the result is UNSUPPORTED_CAPABILITY. What a component copies (argand_event_copy) goes to the
 * clipboard of where the input came from without this call, and a paste key
 * the application does not consume pastes: in the window the system's
 * clipboard, elsewhere the program's own copy. */
ArgandResult argand_kit_run_copy(ArgandKitRun *run, ArgandKitOrigin to, ArgandByteView text);
/* Open an http: or https: address where the origin can (the window).
 * Any other scheme is INVALID_ARGUMENT; a terminal has nowhere to open
 * one, UNSUPPORTED_CAPABILITY. */
ArgandResult argand_kit_run_open_url(ArgandKitRun *run, ArgandKitOrigin to, const char *url);
/* Attach or detach the terminal or the window while running. Attaching the
 * window needs a GLib loop driving the run (kit_glib.h) and no web host;
 * UNSUPPORTED_CAPABILITY in builds without GTK. A terminal open before the
 * first window reports focus; it is reopened without focus reports at the
 * end of the step that attaches the window. Detaching the window from
 * inside a step closes it at the end of that step; detaching the terminal
 * from inside a step is WRONG_PHASE. */
ArgandResult argand_kit_run_attach(ArgandKitRun *run, ArgandKitHarnessKind kind);
ArgandResult argand_kit_run_detach(ArgandKitRun *run, ArgandKitHarnessKind kind);
/* Give the terminal to a child process (argv[0] is looked up on PATH) and
 * take it back when the child exits; the window stays live meanwhile.
 * The terminal is handed over at the end of the current step. Refused
 * (UNSUPPORTED_CAPABILITY) for a request whose origin is not the terminal
 * or the window, and (WRONG_PHASE) with no terminal attached or a child
 * already running. done, if given, gets the child's wait status. */
ArgandResult argand_kit_run_lend_terminal(ArgandKitRun *run, ArgandKitOrigin from, char *const argv[],
                                          void (*done)(void *user, int status), void *user);
bool argand_kit_run_lending(const ArgandKitRun *run);

/* Hand one input to the tree as if a harness had read it: dispatch with
 * the application's policy, then reserved_key and after_input. */
ArgandResult argand_kit_run_deliver(ArgandKitRun *run, ArgandKitOrigin from, const ArgandEvent *event, ArgandByteView key_text);

#ifdef __cplusplus
}
#endif
#endif
