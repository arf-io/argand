#ifndef ARGAND_GTK_HOST_H
#define ARGAND_GTK_HOST_H

#include <argand/component.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Show a tree in a GTK 4 window and take the window's keyboard, pointer,
 * wheel and resize input back. Available from Argand::gtk_host on
 * platforms with GTK 4. The header includes no GTK or GLib header. See
 * docs/areas/gtk-host.md and the "GTK host" section of docs/CONTRACTS.md. */

typedef struct ArgandGtkHost ArgandGtkHost;

/* DRIVE: the window ticks and publishes the tree, sized by the window in
 * cells. MIRROR: another host (a POSIX terminal host, or the web host in
 * DRIVE) ticks and publishes; the window shows that frame, scaled to fit.
 * Zero is DRIVE; a program that also runs a terminal host chooses MIRROR. */
/* The mode is an ArgandHostMode (base.h). */

/* What a close request from the window manager does. REPORT (zero): the
 * step says so and the window stays until the application closes the host.
 * WINDOW: the host closes the window at the end of that step. */
typedef enum ArgandGtkClosePolicy { ARGAND_GTK_CLOSE_REPORT, ARGAND_GTK_CLOSE_WINDOW } ArgandGtkClosePolicy;

/* Where a paste comes from: the clipboard, or the primary selection (what
 * is selected, pasted with the middle button on X11 and Wayland). */
typedef enum ArgandGtkPasteSource { ARGAND_GTK_PASTE_CLIPBOARD, ARGAND_GTK_PASTE_PRIMARY } ArgandGtkPasteSource;

typedef ArgandResult (*ArgandGtkReservedKey)(void *context, const ArgandEvent *key, ArgandByteView key_text);
typedef ArgandResult (*ArgandGtkAfterInput)(void *context, const ArgandDispatchResult *dispatch);
/* Called from inside GLib's main context when a step has become due
 * (input or a close request was queued, or the window is ready for another
 * frame). It must not call the host. It may be NULL. */
typedef void (*ArgandGtkWake)(void *context);

/* Every member is a choice of the application; a zero record is the
 * default listed. */
typedef struct ArgandGtkHostOptions {
    const char *title;          /* the window title; NULL: empty */
    ArgandHostMode mode;
    ArgandGtkClosePolicy close;
    bool view_only;             /* discard the window's input (a close request still counts) */
    bool key_release;           /* also deliver key releases; presses and repeats always are */
    /* Initial window size in cells. DRIVE then follows the window: whatever
     * size the window has is published, in whole cells, at least 1x1.
     * Zero: 80x24. */
    ArgandCellSize size;
    /* Logical pixels of one cell at scale 1, and the font that fills it.
     * Zero: 9 by 19 pixels, 14 pixel "Monospace" (a common terminal
     * cell, not a measurement of the font). Glyphs are sized to 1/1024
     * pixel, so a scale of 1.1 is not rounded to a quarter. Braille, block
     * elements, sextants and box drawing are drawn as cell geometry and do
     * not depend on the font. */
    uint32_t cell_width, cell_height;
    double font_size;
    const char *font_family;
    double scale;               /* multiplies cell and font; zero: 1 */
    /* RGB beneath transparent frame colours and letterbox bars. The alpha is
     * ignored on purpose: the window is opaque (a translucent one needs a
     * compositor the host cannot ask for), so the matte is always drawn at
     * full alpha. */
    ArgandRgba matte;
    ArgandMotionPolicy motion;   /* DRIVE ticks with this policy */
    ArgandPointerId pointer_id;  /* the window's pointer; zero: 2^62, clear of the web host's ids and the terminal's */
    /* Wheel steps per notch (and per unit of smooth scroll); zero: 1. A
     * negative value inverts the wheel. At most 1000000 in magnitude. */
    double wheel_scale;
    /* Pacing. The host presents when the window's frame clock has ticked,
     * so frames follow the display. frame_interval_us is a minimum time
     * between presents (zero: none). While the frame clock is not ticking
     * (the window is not yet shown, or hidden) the host presents every
     * idle_interval_us instead (zero: 16666). */
    ArgandTimeUs frame_interval_us, idle_interval_us;
    /* Input kept between steps; the oldest pointer motion is merged with the
     * newest, anything else beyond the limit is dropped and counted.
     * An event that ends something is never dropped: a pointer release or
     * cancel, a key release, a focus loss. Those are kept past the limit,
     * so the queue can hold more than this many events, by the number of
     * such events. Zero: 1024 events. */
    uint32_t queue_limit;
    /* The most GLib sources one step lets run before it goes on (a source
     * the application attached that is always ready cannot hold a step).
     * Zero: 64. */
    uint32_t pump_limit;
    /* Shaped glyphs the host keeps between frames. When the cache is full it
     * drops what it holds and fills again; it never refuses or stops drawing.
     * Zero: 4096. */
    uint32_t layout_cache;
    /* Pasted text. The largest paste delivered, in bytes (zero: 1 MiB, the
     * terminal decoder's; more than 1 GiB is taken as 1 GiB); a larger one
     * is dropped and counted, as the decoder discards it. no_paste_chords
     * leaves Ctrl+Shift+V, Shift+Insert and Shift+middle button to the
     * application; it can still call argand_gtk_host_paste for any chord of
     * its own. */
    size_t paste_limit;
    bool no_paste_chords;
    /* Each finger on the window is a pointer of its own (fingers.h says what they mean together), numbered on from
     * pointer_id, and every pointer says what it is, how hard it is pressed and how far it went in parts of a cell.
     * Otherwise the first finger is the window's pointer and the others are left out. */
    bool fingers;
    /* Optional, as the POSIX host's: called for a reserved chord, and after
     * each delivered window event. A failure drops that event only. */
    ArgandGtkReservedKey reserved_key;
    void *reserved_context;
    ArgandGtkAfterInput after_input;
    void *input_context;
    ArgandGtkWake wake;
    void *wake_context;
    /* On a touch screen a hint of a key (focus.h) can be pressed this near, in the window's pixels: it is at least so high
     * and so wide for a finger. Zero: 44. 1 is as large as it is drawn. */
    uint32_t finger_pixels;
} ArgandGtkHostOptions;

typedef struct ArgandGtkStep {
    ArgandCellSize size;        /* the size shown: published in DRIVE, the frame's in MIRROR */
    size_t input_events;        /* window events delivered to the tree */
    size_t dropped_events;      /* window events the tree refused, or the queue could not keep */
    bool resized;               /* DRIVE published a new size */
    bool presented;             /* the window was given a changed frame */
    bool close_requested;       /* the user asked to close the window (REPORT) */
    bool closed;                /* the window was closed at the end of this step */
} ArgandGtkStep;

/* Presentation totals since open, readable until destroy. times are in
 * microseconds of the GLib monotonic clock, zero before the first paint. */
typedef struct ArgandGtkPresentStats {
    uint64_t presents;          /* changed frames given to the window */
    uint64_t cells_changed;     /* cells that differed, summed over presents */
    uint64_t bands_drawn;       /* rows of cells drawn again for the window, summed over paints */
    uint64_t present_us;        /* time spent copying frames for the window (not painting them) */
    /* The same two, as processor time of the stepping thread (the host's own
     * cost, not what the machine was doing around it); wall time where the
     * platform has no thread clock. */
    uint64_t present_cpu_us, paint_cpu_us;
    uint64_t paint_failures;    /* paints that could not allocate; the next step reports ALLOCATION_FAILED */
    uint64_t frame_ticks;       /* frame clock ticks the host asked for and saw */
    uint64_t paints;            /* times the window drew itself: the displayed frames */
    uint64_t paint_us;          /* time spent inside those draws */
    uint64_t first_paint_us, last_paint_us;
    size_t last_cells_changed;
    /* From the tree's damage (damage.h): steps whose frame the window showed
     * already, so it was not read, and rows taken as they were because the
     * damage left them alone. */
    uint64_t frames_unread, rows_kept;
} ArgandGtkPresentStats;

/* Descriptors and time for the application's own wait: ArgandPollFd (base.h). */

/* Open a window. The caller lends the tree until close and serializes
 * every call on the host and the tree. A GTK 4 display is needed: the
 * result is UNSUPPORTED_CAPABILITY when GTK cannot open one. GTK is
 * initialised by the first open, in the calling thread, which must be the
 * thread that steps. Refused with OUT_OF_RANGE: a window size, cell size,
 * scale or font size whose pixels cannot be counted in an int, a cell (after
 * the scale) smaller than one pixel in either direction, a size of more than
 * 16777216 cells, a wheel_scale above 1000000 in magnitude, and an interval
 * too long to add to a time.
 *
 * Memory the host owns goes through the allocator; GTK, GLib and Pango
 * allocate their own objects (the window, its textures and layouts) with
 * GLib's, outside it. A frame that cannot get memory is not drawn, the
 * step returns ALLOCATION_FAILED, and the next paint tries again.
 *
 * The allocator's context must outlive the host. The pixels of each row of
 * the window's picture are the allocator's memory, held by a GDK texture,
 * as is the record of a read of the clipboard that GTK has not ended, and
 * GTK releases a texture when it has finished with it: that can be after
 * argand_gtk_host_destroy returns (a renderer may still hold the last frame).
 * Each texture keeps a copy of the allocator and releases its pixels through
 * it then, so the context has to stay valid until GTK has let go: run the
 * default main context once more after destroy before freeing the context,
 * or use the default allocator, which has none. Destroy does not wait for
 * this: GTK decides when it lets go, and the host never waits.
 *
 * Text. Keys pass through the window's input method (dead keys, compose
 * sequences and the input methods of other scripts): what it commits that
 * is not the key's own character arrives as a TEXT event, as the web host
 * delivers composed text. The key itself is still delivered as a KEY event
 * with its own text, as the terminal decoder does. The preedit string (the
 * text still being composed) is not shown or delivered: the tree has no
 * event for it, and the input method's own popup shows it; only the
 * commit reaches the tree. A shortcut chord reports the Latin key on the
 * same physical key when the layout's key is of another script.
 *
 * What is not delivered, and why. Mouse buttons are those the tree names:
 * 1 to 3 and 8 to 11 (other buttons are ignored). Keys are those the tree
 * names: F1 to F12 (F13 and above, media keys and the bare modifiers are
 * not keys and are not delivered; the window system still gets them).
 *
 * If the display connection is lost, GDK ends the process (it calls
 * exit); the host cannot prevent it, and a POSIX terminal host in the
 * same process is not restored by exit unless the application restores
 * it itself (for example from an atexit handler). If something other than
 * the host destroys the window, the next step reports closed. */
ArgandResult argand_gtk_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *allocator,
                                  const ArgandGtkHostOptions *options, ArgandGtkHost **out);

/* Let GTK run what is ready (without waiting), deliver the window's queued
 * input to the tree, then, when a frame is due, tick, publish (DRIVE) and
 * give the window the new frame. The caller's time must not decrease.
 * Never waits. A tree event that fails drops that event only, and is
 * counted; step fails only for the host's own failures (allocation, or a
 * DRIVE tick or publish failure), and the host stays open. The host asks
 * the frame clock for a tick only when a frame is pending or the tree's
 * next update is due within one idle_interval_us; a later deadline wakes
 * the caller's loop (see argand_gtk_host_deadline) and an idle window stays idle.
 *
 * Called from inside a GLib source of the thread's default context (an
 * application that runs a GMainLoop), step does not run the context
 * itself. Give that source a priority lower than G_PRIORITY_HIGH_IDLE + 20
 * (G_PRIORITY_DEFAULT_IDLE is good): at a higher one a source that is
 * always ready keeps the window from painting. */
ArgandResult argand_gtk_host_step(ArgandGtkHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy, ArgandGtkStep *out);

/* What to wait on, in the caller's own loop: fills at most capacity records
 * and returns the total. The descriptors are those of the default GLib
 * main context, so the loop wakes for the window system. Calling it, or
 * argand_gtk_host_deadline, from inside a dispatch of the default context is
 * allowed: they only prepare and query the context, they dispatch nothing,
 * and what they return is a snapshot. */
size_t argand_gtk_host_poll_fds(ArgandGtkHost *host, ArgandPollFd *fds, size_t capacity);
/* The time by which step should run next, on the caller's clock (now is the
 * caller's present time); false when nothing is due and the application
 * can wait on the descriptors alone. In DRIVE the host ticks the tree, so
 * the time includes the tree's next update. In MIRROR it does not: another
 * host ticks the tree, and a loop that wants to wake for the tree's own
 * updates also waits for argand_tree_next_update (examples/gtk-mirror does). */
bool argand_gtk_host_deadline(ArgandGtkHost *host, ArgandTimeUs now, ArgandTimeUs *out);

ArgandResult argand_gtk_host_present_stats(const ArgandGtkHost *host, ArgandGtkPresentStats *out);

/* Deliver the clipboard (or the primary selection) as a paste event, as the
 * terminal decoder delivers a bracketed paste: UTF-8 text up to
 * paste_limit bytes. The text arrives asynchronously, in a later step; a
 * selection that is empty, not text, or too large delivers nothing (a large
 * one is counted in dropped_events, and the host reads no further than one
 * byte past the limit). Text is what the selection offers as UTF-8, or as
 * plain text that names no encoding. It is delivered as it is, a NUL in it
 * included; text that is not UTF-8 is refused by the tree and counted. A
 * selection whose owner sends nothing for five seconds is given up, and
 * counted in dropped_events. While a read is pending argand_gtk_host_deadline
 * asks the loop to come back soon (GDK finishes the read on another
 * thread). The window's own chords call this.
 * With ArgandDispatchPolicy.clipboard in the step's policy, text the tree
 * copies goes on the desktop's clipboard, up to a NUL. The window draws
 * links as the rest and opens none: argand_frame_next_link lists them for
 * an application that does.
 * ALLOCATION_FAILED when the record of the read cannot be allocated. */
ArgandResult argand_gtk_host_paste(ArgandGtkHost *host, ArgandGtkPasteSource source);

/* Cancel the window's held pointer, close the window and, in DRIVE,
 * dispatch a host cancel. Called while a step runs (from a handler for the
 * window's own input, for one), close waits for the end of that step and
 * returns OK; destroy then does the same and frees the host after the
 * step has returned. Close is idempotent. Destroy also closes and frees. */
ArgandResult argand_gtk_host_close(ArgandGtkHost *host);
void argand_gtk_host_destroy(ArgandGtkHost *host);

#ifdef __cplusplus
}
#endif
#endif
