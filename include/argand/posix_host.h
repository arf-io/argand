#ifndef ARGAND_POSIX_HOST_H
#define ARGAND_POSIX_HOST_H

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
} ArgandPosixTerminalHints;

typedef struct ArgandPosixTerminalReport {
    ArgandTerminalCapabilities capabilities;
    bool input_tty, output_tty, host_available;
} ArgandPosixTerminalReport;

/* Inspect descriptors without changing tty state or sending a query. Pass
 * -1 for absent input. NULL hints use TERM, COLORTERM, the locale environment
 * and NO_COLOR as defaults. The caller can override the suggested settings. */
ArgandResult argand_posix_terminal_probe(int input_fd, int output_fd, const ArgandPosixTerminalHints *hints,
                                         ArgandPosixTerminalReport *out);

typedef ArgandResult (*ArgandReservedKey)(void *context, const ArgandEvent *key, ArgandByteView key_text);
typedef ArgandResult (*ArgandPosixAfterInput)(void *context, const ArgandDispatchResult *dispatch);
typedef ArgandResult (*ArgandPosixAfterResize)(void *context, ArgandCellSize size);

typedef struct ArgandPosixHostOptions {
    int input_fd, output_fd;
    ArgandTerminalCapabilities capabilities;
    ArgandRgba matte;
    ArgandPaletteView palette;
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
} ArgandPosixHostOptions;

typedef struct ArgandPosixStep {
    ArgandCellSize size;
    size_t input_events;
    bool resized, presented;
    int signal_number;
    ArgandResult cleanup_result;
} ArgandPosixStep;

/* Available from Argand::posix_host. One open adapter per process. The
 * caller serializes access and lends the tree, terminal descriptors and
 * palette until close. Options and input options are copied during open. */
ArgandResult argand_posix_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *allocator,
                                    const ArgandPosixHostOptions *options, ArgandPosixHost **out);

/* Set an optional callback after the first size or a changed size is
 * published and dispatched, before the input batch. A NULL callback clears
 * it. The host borrows context until the callback is replaced or closed. */
ArgandResult argand_posix_host_set_after_resize(ArgandPosixHost *host, ArgandPosixAfterResize callback, void *context);

/* Drive one update, terminal size check, bounded input batch and presentation
 * using nondecreasing caller time. The input check uses no wait. Output can
 * wait up to output_timeout_ms for each blocked write. A processing failure
 * or caught signal closes the adapter before returning. On those paths the
 * report also gives the cleanup result. */
ArgandResult argand_posix_host_step(ArgandPosixHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy,
                                    ArgandPosixStep *out);
bool argand_posix_host_input_deadline(const ArgandPosixHost *host, ArgandTimeUs *out);

typedef enum ArgandPosixPresentMode { ARGAND_POSIX_PRESENT_DIFFERENTIAL, ARGAND_POSIX_PRESENT_FULL } ArgandPosixPresentMode;
typedef struct ArgandPosixHostTuning {
    ArgandPosixPresentMode present;  /* zero: differential */
    bool unsynchronized;             /* zero: bracket each frame with synchronized output (DEC 2026) */
    bool hover;                      /* report pointer motion with no button held (DEC 1003 instead of 1002) */
    uint8_t color_tolerance;         /* argand_ansi_diff_set_tolerance, while the picture moves; zero: every color exactly */
} ArgandPosixHostTuning;
/* An open host behaves as a zero tuning: each frame is one write of the
 * cells that changed, bracketed by DEC 2026, and pointer reporting needs a
 * held button. Full presentation clears and repaints every frame, also in
 * one write. Hover applies when capabilities.pointer is set.
 * With a color_tolerance, a step that finds nothing to draw a quarter of a
 * second after the last frame writes the exact colors of what was let be.
 * More than ARGAND_ANSI_TOLERANCE_LIMIT is INVALID_ARGUMENT.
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
