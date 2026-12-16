/* Inside the kit: what a pixel harness (a window) implements, and what the
 * run offers it. The terminal, the web host and the headless session are
 * built into ak_run.c, because the terminal's POSIX host and the web host
 * drive the tree themselves when they are the driver. */
#ifndef ARGAND_KIT_HARNESS_H
#define ARGAND_KIT_HARNESS_H

#include "ak_run.h"

typedef struct AkHarness AkHarness;
typedef struct AkHarnessOps {
    AkHarnessKind kind;
    /* Deliver what was queued since the last step, at most 64 events, each
     * through ak_run_deliver. */
    ArgandResult (*input)(AkHarness *harness, AkRun *run, ArgandTimeUs now);
    /* Show a frame. The frame is borrowed for the call only. */
    ArgandResult (*present)(AkHarness *harness, const ArgandFrame *frame, ArgandRgba matte, ArgandTimeUs now);
    /* The size this harness would like published, in cells. */
    bool (*viewport)(const AkHarness *harness, ArgandCellSize *out);
    ArgandResult (*copy)(AkHarness *harness, ArgandByteView text);
    ArgandResult (*open_url)(AkHarness *harness, const char *url);
    /* The user closed it. */
    bool (*closing)(const AkHarness *harness);
    void (*close)(AkHarness *harness);
} AkHarnessOps;
struct AkHarness { const AkHarnessOps *ops; };

/* ak_gtk.c, in builds with GTK 4: TRANSPORT_FAILED when there is no display. */
ArgandResult ak_gtk_open(AkRun *run, const char *title, ArgandCellSize size, AkHarness **out);
/* ak_glib.c, in builds with GTK 4: run a GLib main loop until the run ends;
 * returns the exit status. */
int ak_glib_loop(AkRun *run);
/* True while a GLib loop drives the run (set by ak_glib.c). */
void ak_run_set_glib(AkRun *run, bool driven);
bool ak_run_glib_driven(const AkRun *run);
bool ak_run_failed(const AkRun *run);
/* Counts the times the tree cancelled every press, the window's included,
 * from outside the window: the terminal closed (lent, detached or failed).
 * A harness that counts its buttons held resets them when this changes. */
uint32_t ak_run_cancels(const AkRun *run);
/* The window's frame clock ticked: the next step is due now. While ticks
 * arrive, steps follow the frame clock; when they stop (the window is
 * hidden or unmapped) the run falls back to its own 60 Hz deadline after
 * two frame periods. */
void ak_run_frame_tick(AkRun *run);
/* The tree the run shows, for a harness that writes it out (a capture). */
ArgandTree *ak_run_tree(const AkRun *run);

#endif
