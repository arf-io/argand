#ifndef ARGAND_GO_BRIDGE_H
#define ARGAND_GO_BRIDGE_H

#include <argand/component.h>
#include <argand/paint.h>
#include <argand/picture_ask.h>
#include <argand/present.h>
#include <argand/scene.h>
#include <argand/scene_project.h>
#include <argand/terminal.h>

ArgandResult argand_go_mount(ArgandTree *tree, ArgandNodeId parent, uintptr_t handle,
                             ArgandMountOptions options, ArgandNodeId *out);
ArgandResult argand_go_mount_panel_content(ArgandTree *tree, ArgandNodeId parent, uintptr_t handle,
                                           ArgandMountOptions options, ArgandCellSize preferred,
                                           bool has_update, bool has_event, ArgandNodeId *out);
ArgandResult argand_go_present_ansi(const ArgandFrame *frame, uintptr_t handle, ArgandTerminalCapabilities capabilities,
                                    ArgandRgba matte, ArgandPaletteView palette, ArgandTimeUs now);
ArgandResult argand_go_diff_present(ArgandAnsiDiff *diff, const ArgandFrame *frame, uintptr_t handle, ArgandTerminalCapabilities capabilities,
                                    ArgandRgba matte, ArgandPaletteView palette, bool synchronized);
ArgandResult argand_go_diff_drop_pictures(ArgandAnsiDiff *diff, uintptr_t handle, ArgandTerminalCapabilities capabilities, ArgandRgba matte,
                                          ArgandPaletteView palette);
ArgandResult argand_go_pictures_ask(ArgandInputDecoder *decoder, ArgandTimeUs now, uintptr_t handle);
ArgandResult argand_go_pictures_answered(ArgandInputDecoder *decoder, ArgandTimeUs now, uintptr_t handle, ArgandTerminalAnswer *answer,
                                         ArgandTerminalPictures *out);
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
                                bool traverse_focus, bool clipboard, ArgandDispatchResult *out);
ArgandResult argand_go_scene_dispatch(ArgandScene *scene, const ArgandGoInput *input, ArgandByteView text,
                                      const ArgandKeyChord *reserved, size_t reserved_count,
                                      bool traverse_focus, bool clipboard, ArgandDispatchResult *out);
ArgandResult argand_go_project_create(ArgandByteView document, ArgandSceneProject **out, char *why, size_t capacity);
ArgandResult argand_go_project_dispatch(ArgandSceneProject *project, const ArgandGoInput *input, ArgandByteView text,
                                        const ArgandKeyChord *reserved, size_t reserved_count,
                                        bool traverse_focus, bool clipboard, ArgandDispatchResult *out);
/* copy may be NULL: then only the generation is told. */
ArgandResult argand_go_project_render(ArgandSceneProject *project, ArgandFrame **copy, uint64_t *generation);
ArgandResult argand_go_terminal_event(ArgandTerminal *terminal, const ArgandGoInput *input, ArgandByteView text, bool *used);

#endif
