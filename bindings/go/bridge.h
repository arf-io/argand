#ifndef ARGAND_GO_BRIDGE_H
#define ARGAND_GO_BRIDGE_H

#include <argand/component.h>
#include <argand/paint.h>
#include <argand/present.h>
#include <argand/scene.h>

ArgandResult argand_go_mount(ArgandTree *tree, ArgandNodeId parent, uintptr_t handle,
                             ArgandMountOptions options, ArgandNodeId *out);
ArgandResult argand_go_mount_panel_content(ArgandTree *tree, ArgandNodeId parent, uintptr_t handle,
                                           ArgandMountOptions options, ArgandCellSize preferred,
                                           bool has_update, bool has_event, ArgandNodeId *out);
ArgandResult argand_go_present_ansi(const ArgandFrame *frame, uintptr_t handle, ArgandTerminalCapabilities capabilities,
                                    ArgandRgba matte, ArgandPaletteView palette, ArgandTimeUs now);
bool argand_go_context_current(const void *context);
const void *argand_go_swap_context(const void *context);
ArgandKeyInput argand_go_event_key(const ArgandEvent *event);
ArgandByteView argand_go_event_text(const ArgandEvent *event);

ArgandPointerInput argand_go_event_pointer(const ArgandEvent *event);
ArgandPointerCancel argand_go_event_cancel(const ArgandEvent *event);
ArgandWheelInput argand_go_event_wheel(const ArgandEvent *event);
ArgandCellSize argand_go_event_size(const ArgandEvent *event);

typedef struct ArgandGoInput {
    ArgandEventKind kind;
    ArgandTimeUs at;
    ArgandKeyInput key;
    ArgandPointerInput pointer;
    ArgandPointerCancel cancel;
    ArgandWheelInput wheel;
    ArgandCellSize size;
} ArgandGoInput;

ArgandResult argand_go_dispatch(ArgandTree *tree, const ArgandGoInput *input, ArgandByteView text,
                                const ArgandKeyChord *reserved, size_t reserved_count,
                                bool traverse_focus, ArgandDispatchResult *out);
ArgandResult argand_go_scene_dispatch(ArgandScene *scene, const ArgandGoInput *input, ArgandByteView text,
                                      const ArgandKeyChord *reserved, size_t reserved_count,
                                      bool traverse_focus, ArgandDispatchResult *out);

#endif
