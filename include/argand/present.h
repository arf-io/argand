#ifndef ARGAND_PRESENT_H
#define ARGAND_PRESENT_H

#include <argand/color.h>
#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandColorMode { ARGAND_COLOR_MONO, ARGAND_COLOR_INDEXED, ARGAND_COLOR_TRUECOLOR } ArgandColorMode;

typedef struct ArgandTerminalCapabilities {
    ArgandColorMode color;
    bool interactive, utf8, half_blocks, braille, pointer, bracketed_paste;
    ArgandWidthPolicy width;
} ArgandTerminalCapabilities;

enum { ARGAND_XTERM256_COLORS = 256 };
/* Fill the first 256 entries with the reference xterm palette. A terminal
 * with a custom palette can supply those entries directly instead. */
ArgandResult argand_xterm256_palette(ArgandRgba *colors, size_t count);

typedef struct ArgandFrameSink {
    void *context;
    ArgandResult (*present)(void *context, const ArgandFrame *frame, ArgandTimeUs now);
} ArgandFrameSink;

/* The sink borrows the frame during the call. The caller owns clock and I/O. */
ArgandResult argand_frame_present(const ArgandFrameSink *sink, const ArgandFrame *frame, ArgandTimeUs now);

typedef ArgandResult (*ArgandOutputWrite)(void *context, ArgandByteView bytes);

typedef struct ArgandAnsiPresenter {
    ArgandTerminalCapabilities capabilities;
    ArgandRgba matte;           /* RGB beneath transparent frame colors. */
    ArgandPaletteView palette;  /* Opaque entries in the terminal's index order. */
    ArgandOutputWrite write;
    void *write_context;
} ArgandAnsiPresenter;

/* Compatible with ArgandFrameSink.present. Context points to an ArgandAnsiPresenter.
 * Interactive output clears and addresses the display. Noninteractive
 * output writes plain rows. Write callbacks must consume the entire slice
 * before returning success. Transport failures can leave partial output. */
ArgandResult argand_ansi_present(void *context, const ArgandFrame *frame, ArgandTimeUs now);

/* A differential presenter. It remembers what the terminal shows and writes
 * only the cells that changed, each resolved exactly as argand_ansi_present
 * resolves it, so the terminal ends up showing the same cells. A space is
 * sent without a foreground, which nobody sees. It owns the
 * frame rectangle from the terminal origin and never clears the display:
 * content outside the rectangle is left as it is. The caller serializes
 * access; the differ borrows nothing between calls. */
typedef struct ArgandAnsiDiff ArgandAnsiDiff;
typedef struct ArgandAnsiDiffStats {
    uint64_t frames, bytes, cells_changed, runs;   /* totals since create */
    size_t last_bytes, last_cells_changed;         /* the latest present */
} ArgandAnsiDiffStats;
ArgandResult argand_ansi_diff_create(const ArgandAllocator *allocator, ArgandAnsiDiff **out);
void argand_ansi_diff_destroy(ArgandAnsiDiff *diff);
/* Forget what the terminal shows: the next present repaints every cell. Call after a resize the caller
 * did not present, after another writer drew on the terminal, or after re-entering the alternate screen. */
void argand_ansi_diff_invalidate(ArgandAnsiDiff *diff);
/* Present `frame` through `presenter`, writing only what changed since the last successful present.
 * Interactive output goes to the write callback in one call per frame, as cursor-addressed runs with
 * colour changes only where they change; with `synchronized` it is bracketed by DEC 2026. Nothing
 * changed writes nothing. The first present, and the first after an invalidation, a frame size change
 * or a change of capabilities, matte or palette, rewrites every cell in place after an attribute reset.
 * Attributes stay set between frames. Noninteractive presenters get argand_ansi_present's plain rows in
 * one call. Any failure leaves the statistics unchanged and makes the next present a full repaint. */
ArgandResult argand_ansi_diff_present(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                      bool synchronized);
/* How far a color may be from the cell's own, in levels of 255 in each channel, where that saves a
 * write: a cell that is that near to what it shows already is left, and one that is written takes the
 * color that is set already if that is as near. Zero, as created, shows every color exactly; more than
 * ARGAND_ANSI_TOLERANCE_LIMIT is INVALID_ARGUMENT. It is measured from the cell's own color each time, so it
 * does not add up from frame to frame. In a slow change of many cells most steps are of one level, and a
 * tolerance of 1, which nobody sees, sends a half to a third of the bytes. Truecolor only. The next
 * present after it is set to zero writes the cells that are not exact. */
enum { ARGAND_ANSI_TOLERANCE_LIMIT = 8 };
ArgandResult argand_ansi_diff_set_tolerance(ArgandAnsiDiff *diff, uint8_t levels);
/* Columns the terminal shows within the tolerance and not exactly; zero before the first present and
 * after an invalidation. */
size_t argand_ansi_diff_held(const ArgandAnsiDiff *diff);
ArgandAnsiDiffStats argand_ansi_diff_stats(const ArgandAnsiDiff *diff);

#ifdef __cplusplus
}
#endif
#endif
