#ifndef ARGAND_POSIX_HOST_H
#define ARGAND_POSIX_HOST_H

#include <argand/clipboard.h>
#include <argand/component.h>
#include <argand/input.h>
#include <argand/present.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandPosixHost ArgandPosixHost;

typedef struct ArgandPosixTerminalHints {
    const char *term, *color_term, *locale;
    bool no_color;
    ArgandColorChoice colors;                       /* What the person wants; it counts before all else. */
    const char *term_program, *term_program_version;
} ArgandPosixTerminalHints;

typedef struct ArgandPosixTerminalReport {
    ArgandTerminalCapabilities capabilities;
    bool input_tty, output_tty, host_available;
    bool extensions;    /* The terminal is of a family that knows sequences beyond the basic ones. */
    ArgandColorReason color_reason;                 /* Why capabilities.color is what it is. */
    bool ask_color;     /* Whether it is worth asking: every color is sent, and nobody chose that. For the options of the host. */
} ArgandPosixTerminalReport;

/* Inspect descriptors without changing tty state or sending a query. Pass
 * -1 for absent input. NULL hints use TERM, COLORTERM, TERM_PROGRAM, the locale environment,
 * NO_COLOR and ARGAND_COLORS as defaults. The caller can override the suggested settings.
 * Every terminal gets every color, whatever its name, but for those that are known to show fewer:
 * the consoles of Linux and BSD, ansi, cygwin and names that end in -16color get sixteen, the VT
 * terminals and names that end in -mono none, and Apple's Terminal up to version 466 256. A name
 * that ends in -256color says nothing: nearly every terminal with every color has one. What the
 * person chose with ARGAND_COLORS (present.h) counts before all this, NO_COLOR after that, and
 * COLORTERM before the names.
 * capabilities.clipboard, .links and .pictures stay off: a program asks for them, where `extensions` is set.
 * capabilities.letters names the marks the kind of terminal is known to show: all four for most, bold and the line
 * under it for the plainer ones, bold alone for the Linux console, none where output is no terminal. */
ArgandResult argand_posix_terminal_probe(int input_fd, int output_fd, const ArgandPosixTerminalHints *hints,
                                         ArgandPosixTerminalReport *out);

typedef ArgandResult (*ArgandReservedKey)(void *context, const ArgandEvent *key, ArgandByteView key_text);
typedef ArgandResult (*ArgandPosixAfterInput)(void *context, const ArgandDispatchResult *dispatch);
typedef ArgandResult (*ArgandPosixAfterResize)(void *context, ArgandCellSize size);

/* Whether a program that crashes gives the terminal back: SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGABRT. A crash while the
 * keys are told in full leaves a shell in which no key types, so then it does, if nothing else is said. The program goes
 * on to crash as it would have, through a handler of its own if one was there before the host opened. */
typedef enum ArgandPosixCrash {
    ARGAND_POSIX_CRASH_WITH_KEYS,   /* Once key releases were asked for. */
    ARGAND_POSIX_CRASH_RESTORE, ARGAND_POSIX_CRASH_LEAVE
} ArgandPosixCrash;

/* Whether the terminal tells when keys are let go. */
typedef enum ArgandKeyReleases {
    ARGAND_KEY_RELEASES_OFF,        /* Nobody asked. */
    ARGAND_KEY_RELEASES_ASKED,      /* The terminal has not answered yet. */
    ARGAND_KEY_RELEASES_NONE,       /* It cannot. A program can go by the repeats (argand_tree_set_key_hold). */
    ARGAND_KEY_RELEASES_COME
} ArgandKeyReleases;

typedef struct ArgandPosixHostOptions {
    int input_fd, output_fd;
    ArgandTerminalCapabilities capabilities;
    ArgandRgba matte;
    ArgandPaletteView palette;          /* For indexed colour; none: the reference xterm palette. */
    const ArgandInputOptions *input;
    ArgandMotionPolicy motion;
    int output_timeout_ms;
    bool alternate_screen, hide_cursor, report_focus, catch_signals;
    ArgandReservedKey reserved_key;
    void *reserved_context;
    /* Optional. Called after each successful dispatch and reserved-key callback,
     * before the next event or frame. May drain intents and mutate the tree. */
    ArgandPosixAfterInput after_input;
    void *input_context;
    ArgandColorReason color_reason;     /* Why capabilities.color is what it is, for the steps to tell; as the probe says it. */
    bool ask_color;                     /* Ask the terminal whether it shows every color, as the probe says it. */
    bool key_release;                   /* Ask for the releases of keys (argand_posix_host_set_key_release). */
    ArgandPosixCrash crash;
} ArgandPosixHostOptions;

typedef struct ArgandPosixStep {
    ArgandCellSize size;
    size_t input_events;
    bool resized, presented;
    int signal_number;
    ArgandResult cleanup_result;
    ArgandCopyStatus copied;    /* What became of copied text, when this step learned it. */
    ArgandPictureWay pictures;  /* How pictures go out now; ASK until the terminal has answered. */
    ArgandColorMode color;      /* The colors that go out now, */
    ArgandColorReason color_reason;     /* and why. */
    ArgandKeyReleases key_releases;
} ArgandPosixStep;

/* With capabilities.clipboard every dispatch has ArgandDispatchPolicy.clipboard, and copied text goes to the
 * terminal's clipboard with OSC 52. A paste key that nothing used pastes the program's own copied text; what
 * other programs copied comes when the terminal pastes, with capabilities.bracketed_paste. The first copy also
 * asks the terminal what it can do (argand_input_expect_attributes). A step reports SENT, and TAKEN or UNSURE
 * when the terminal answered or stayed silent for a second. Inside tmux, tmux answers, and passes copied text
 * on only with its option set-clipboard on. Closing waits up to a fifth of a second for an answer still on its
 * way, so that it does not end up in the shell. */

/* With capabilities.pictures.way ARGAND_PICTURES_ASK the terminal is asked when the host opens (picture_ask.h), and
 * pictures are characters until it has answered. With any way but CHARACTERS the tree learns how many pixels a cell has
 * (argand_tree_set_cell_pixels), from capabilities.pictures.cell, the terminal's answer or the size it reports, so that
 * a picture keeps its shape. Sixels need a cell that is exact: the terminal is asked for it if nobody said, and until it
 * is known they are characters. When a cell changes, by another font say, the terminal is asked again. While a picture is
 * on its way argand_posix_host_input_deadline asks for a step about sixty times a second. Closing takes the pictures
 * back. */

/* The tree learns what the terminal shows (argand_tree_set_terminal_colors) from the capabilities, the matte and the
 * palette, as the host opens and when the colors change; a set of your own after that counts. */

/* With ask_color and capabilities.color TRUECOLOR, on the alternate screen, the terminal is asked as the host opens
 * whether it shows every color. Every color is sent meanwhile. One that says that it shows fewer gets 256 from then on;
 * one that does not know the question, or is silent, gets every color as before. No key is held back for this, and
 * closing within a second of the question waits up to a fifth of a second for the answer, so that it does not end up in
 * the shell. tmux takes every color and shows the nearest that the terminal around it has. */

/* Available from Argand::posix_host. One open adapter per process. The
 * caller serializes access and lends the tree, terminal descriptors and
 * palette until close. Options and input options are copied during open. */
ArgandResult argand_posix_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *allocator,
                                    const ArgandPosixHostOptions *options, ArgandPosixHost **out);

/* Ask the terminal to tell when keys are let go, or to stop it. Terminals with the kitty keyboard protocol can: kitty,
 * foot, Ghostty, WezTerm, Alacritty and others. The question is open for a second at most, and keys go on meanwhile as
 * they do without. Once they come (ArgandPosixStep.key_releases) the tree knows which keys are down
 * (argand_tree_keys_down). A key has the name it has without this, '!' for Shift and 1 on a US keyboard, and its place
 * besides; only keys that a plain terminal cannot tell apart are apart then: Tab and Ctrl+I, Enter and Ctrl+M,
 * Backspace and Ctrl+H, Escape and Ctrl+[. When the terminal loses the keyboard the keys are let go, with report_focus
 * and without. What the terminal did before is put back on close, and on a crash as ArgandPosixHostOptions.crash says. */
ArgandResult argand_posix_host_set_key_release(ArgandPosixHost *host, bool on);

/* Set an optional callback after the first size or a changed size is
 * published and dispatched, before the input batch. A NULL callback clears
 * it. The host borrows context until the callback is replaced or closed. */
ArgandResult argand_posix_host_set_after_resize(ArgandPosixHost *host, ArgandPosixAfterResize callback, void *context);

/* Drive one update, terminal size check, bounded input batch and presentation
 * using nondecreasing caller time. The input check uses no wait. Output can
 * wait up to output_timeout_ms for each blocked write: when the terminal took
 * nothing for so long, it counts as gone. A connection that carries pictures
 * can stand still for a second or more; the Gallery waits five seconds.
 * A processing failure
 * or caught signal closes the adapter before returning. On those paths the
 * report also gives the cleanup result. */
ArgandResult argand_posix_host_step(ArgandPosixHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy,
                                    ArgandPosixStep *out);
/* When the host wants its next step although nothing in the tree is due: a lone Escape, an answer of the terminal that
 * may not come, or a picture on its way to it. */
bool argand_posix_host_input_deadline(const ArgandPosixHost *host, ArgandTimeUs *out);

typedef enum ArgandPosixPresentMode { ARGAND_POSIX_PRESENT_DIFFERENTIAL, ARGAND_POSIX_PRESENT_FULL } ArgandPosixPresentMode;
typedef struct ArgandPosixHostTuning {
    ArgandPosixPresentMode present;  /* zero: differential */
    bool unsynchronized;             /* zero: bracket each frame with synchronized output (DEC 2026) */
    bool hover;                      /* report pointer motion with no button held (DEC 1003 instead of 1002) */
    uint8_t color_tolerance;         /* argand_ansi_diff_set_tolerance, while the picture moves; zero: every color exactly */
    size_t clipboard_bytes;          /* The longest text sent to the terminal's clipboard; zero: ARGAND_CLIPBOARD_TERMINAL_BYTES */
    bool keep_up;                    /* leave out pictures while the terminal is behind; zero: every picture is sent, however late it is seen */
    ArgandColorChoice colors;        /* zero: as the host was opened, and as the terminal answered; another is sent at once, also where the terminal said no */
} ArgandPosixHostTuning;
/* An open host behaves as a zero tuning: each frame is one write of the
 * cells that changed, bracketed by DEC 2026, and pointer reporting needs a
 * held button. Full presentation clears and repaints every frame, also in
 * one write. Hover applies when capabilities.pointer is set.
 * With a color_tolerance, a step that finds nothing to draw a quarter of a
 * second after the last frame writes the exact colors of what was let be.
 * More than ARGAND_ANSI_TOLERANCE_LIMIT is INVALID_ARGUMENT.
 * With keep_up the terminal is asked after each picture whether it is ready
 * (ESC [ 5 n), and while answers are late, as over a slow connection, no
 * picture is made; the next one shows how things are then. A step that was
 * held back leaves out->presented false, and argand_posix_host_input_deadline
 * says when it is worth another. A terminal that has never answered a second
 * after it was asked is sent everything, as without keep_up. Close waits for
 * answers that are under way, at most two seconds.
 * May be called any time while open; mode changes are written to the terminal and restored on close.
 * Each call also makes the next frame a full repaint: call it after
 * anything else drew on the terminal. A failed mode write returns
 * TRANSPORT_FAILED and keeps the previous tuning; close then disables both
 * tracking modes. Calls on a closed host return WRONG_PHASE. */
ArgandResult argand_posix_host_tune(ArgandPosixHost *host, const ArgandPosixHostTuning *tuning);
/* Presentation totals since open, in either mode. Readable until destroy. */
ArgandResult argand_posix_host_present_stats(const ArgandPosixHost *host, ArgandAnsiDiffStats *out);

/* Cancel the current interaction and restore terminal settings. Close is
 * idempotent. Destroy also closes and releases storage. */
ArgandResult argand_posix_host_close(ArgandPosixHost *host);
void argand_posix_host_destroy(ArgandPosixHost *host);

#ifdef __cplusplus
}
#endif
#endif
