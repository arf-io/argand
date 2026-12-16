#ifndef ARGAND_WINDOWS_HOST_H
#define ARGAND_WINDOWS_HOST_H

#include <argand/component.h>
#include <argand/present.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandWindowsHost ArgandWindowsHost;
typedef struct ArgandWindowsTerminalReport {
    ArgandTerminalCapabilities capabilities;
    bool input_console, output_console, host_available;
} ArgandWindowsTerminalReport;

/* Handles are Win32 HANDLE values. Pass NULL for absent input. A probe
 * inspects endpoints without enabling VT mode or querying the terminal. */
ArgandResult argand_windows_terminal_probe(void *input_handle, void *output_handle,
                                           ArgandWindowsTerminalReport *out);

typedef ArgandResult (*ArgandWindowsReservedKey)(void *context, const ArgandEvent *key, ArgandByteView key_text);
typedef ArgandResult (*ArgandWindowsAfterInput)(void *context, const ArgandDispatchResult *dispatch);
typedef ArgandResult (*ArgandWindowsAfterResize)(void *context, ArgandCellSize size);

typedef struct ArgandWindowsHostOptions {
    void *input_handle, *output_handle;
    ArgandTerminalCapabilities capabilities;
    ArgandRgba matte;
    ArgandPaletteView palette;
    ArgandMotionPolicy motion;
    bool alternate_screen, hide_cursor;
    ArgandWindowsReservedKey reserved_key;
    void *reserved_context;
    ArgandWindowsAfterInput after_input;
    void *input_context;
    ArgandWindowsAfterResize after_resize;
    void *resize_context;
} ArgandWindowsHostOptions;

typedef struct ArgandWindowsStep {
    ArgandCellSize size;
    size_t input_events;
    bool resized, presented;
    ArgandResult cleanup_result;
} ArgandWindowsStep;

/* Available from Argand::windows_host. The caller supplies an attached
 * console input buffer and its active screen buffer, and lends the handles,
 * tree, palette and callback contexts until close. One open host per process.
 * The caller serializes use, provides exclusive console I/O, and handles
 * process termination. A console control handler can request close on the
 * thread driving the host. */
ArgandResult argand_windows_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *allocator,
                                      const ArgandWindowsHostOptions *options, ArgandWindowsHost **out);

/* Advance on nondecreasing caller time, publish a changed viewport,
 * dispatch a bounded batch of available records, and present if dirty.
 * Console writes are synchronous. A processing failure closes the host. */
ArgandResult argand_windows_host_step(ArgandWindowsHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy,
                                      ArgandWindowsStep *out);

/* Cancel interaction and restore console settings. Close is idempotent. */
ArgandResult argand_windows_host_close(ArgandWindowsHost *host);
void argand_windows_host_destroy(ArgandWindowsHost *host);

#ifdef __cplusplus
}
#endif
#endif
