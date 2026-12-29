/* Inside the kit: what a pixel harness (a window) implements, and what the
 * run offers it. The terminal, the web host and the headless session are
 * built into kit_run.c, because the terminal's POSIX host and the web host
 * drive the tree themselves when they are the driver. */
#ifndef ARGAND_KIT_HARNESS_H
#define ARGAND_KIT_HARNESS_H

#include "kit_run.h"

typedef struct ArgandKitHarness ArgandKitHarness;
typedef struct ArgandKitHarnessOps {
    ArgandKitHarnessKind kind;
    /* Deliver what was queued since the last step, at most 64 events, each
     * through argand_kit_run_deliver. */
    ArgandResult (*input)(ArgandKitHarness *harness, ArgandKitRun *run, ArgandTimeUs now);
    /* Show a frame. The frame is borrowed for the call only. */
    ArgandResult (*present)(ArgandKitHarness *harness, const ArgandFrame *frame, ArgandRgba matte, ArgandTimeUs now);
    /* The size this harness would like published, in cells. */
    bool (*viewport)(const ArgandKitHarness *harness, ArgandCellSize *out);
    ArgandResult (*copy)(ArgandKitHarness *harness, ArgandByteView text);
    /* Deliver the clipboard's text as a paste, now or in a later step. */
    ArgandResult (*paste)(ArgandKitHarness *harness);
    ArgandResult (*open_url)(ArgandKitHarness *harness, const char *url);
    /* The user closed it. */
    bool (*closing)(const ArgandKitHarness *harness);
    void (*close)(ArgandKitHarness *harness);
} ArgandKitHarnessOps;
struct ArgandKitHarness { const ArgandKitHarnessOps *ops; };

/* kit_gtk.c, in builds with GTK 4: TRANSPORT_FAILED when there is no display. */
ArgandResult argand_kit_gtk_open(ArgandKitRun *run, const char *title, ArgandCellSize size, ArgandKitHarness **out);
/* kit_glib.c, in builds with GTK 4: run a GLib main loop until the run ends;
 * returns the exit status. */
int argand_kit_glib_loop(ArgandKitRun *run);
/* True while a GLib loop drives the run (set by kit_glib.c). */
void argand_kit_run_set_glib(ArgandKitRun *run, bool driven);
bool argand_kit_run_glib_driven(const ArgandKitRun *run);
bool argand_kit_run_failed(const ArgandKitRun *run);
/* Counts the times the tree cancelled every press, the window's included,
 * from outside the window: the terminal closed (lent, detached or failed).
 * A harness that counts its buttons held resets them when this changes. */
uint32_t argand_kit_run_cancels(const ArgandKitRun *run);
/* ArgandKitRunOptions.key_release: send releases too. */
bool argand_kit_run_key_release(const ArgandKitRun *run);
/* ArgandKitRunOptions.fingers: each finger a pointer of its own, with the ids from ARGAND_KIT_POINTER_FINGERS on. */
bool argand_kit_run_fingers(const ArgandKitRun *run);
/* The window's frame clock ticked: the next step is due now. While ticks
 * arrive, steps follow the frame clock; when they stop (the window is
 * hidden or unmapped) the run falls back to its own 60 Hz deadline after
 * two frame periods. */
void argand_kit_run_frame_tick(ArgandKitRun *run);
/* The tree the run shows, for a harness that writes it out (a capture). */
ArgandTree *argand_kit_run_tree(const ArgandKitRun *run);

#endif
