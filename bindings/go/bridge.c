#include "bridge.h"
#include <argand/window.h>
#include "_cgo_export.h"
#include <stdlib.h>

typedef struct ArgandGoState { uintptr_t handle; } ArgandGoState;

static _Thread_local const void *current_context;

bool argand_go_context_current(const void *context)
{
    return context != NULL && context == current_context;
}

const void *argand_go_swap_context(const void *context)
{
    const void *previous = current_context;
    current_context = context;
    return previous;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints limits, ArgandCellSize *preferred)
{
    const ArgandGoState *owned = state;
    const void *previous = current_context;
    current_context = context;
    const ArgandResult result = argandGoMeasure(owned->handle, context, limits, preferred);
    current_context = previous;
    return result;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const ArgandGoState *owned = state;
    const void *previous = current_context;
    current_context = context;
    const ArgandResult result = argandGoLayout(owned->handle, context, assigned);
    current_context = previous;
    return result;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const ArgandGoState *owned = state;
    return argandGoUpdate(owned->handle, info, reply);
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    const ArgandGoState *owned = state;
    const void *previous = current_context;
    current_context = context;
    const ArgandResult result = argandGoPaint(owned->handle, context, assigned);
    current_context = previous;
    return result;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    const ArgandGoState *owned = state;
    const void *previous = current_context;
    current_context = context;
    const ArgandResult result = argandGoEvent(owned->handle, context, (ArgandEvent *)input, reply);
    current_context = previous;
    return result;
}

static void dispose(void *state)
{
    ArgandGoState *owned = state;
    argandGoDispose(owned->handle);
    free(owned);
}

ArgandResult argand_go_mount(ArgandTree *tree, ArgandNodeId parent, uintptr_t handle,
                             ArgandMountOptions options, ArgandNodeId *out)
{
    static const ArgandComponentOps ops = {measure, layout, update, paint, event, dispose};
    ArgandGoState *state = malloc(sizeof(*state));
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (ArgandGoState){.handle = handle};
    const ArgandResult result = argand_tree_mount(tree, parent, &ops, state, options, out);
    if (result != ARGAND_RESULT_OK) free(state);
    return result;
}

ArgandResult argand_go_mount_panel_content(ArgandTree *tree, ArgandNodeId parent, uintptr_t handle,
                                           ArgandMountOptions options, ArgandCellSize preferred,
                                           bool has_update, bool has_event, ArgandNodeId *out)
{
    ArgandGoState *state = malloc(sizeof(*state));
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (ArgandGoState){.handle = handle};
    const ArgandPanelContentProvider provider = {
        .context = state, .preferred = preferred, .paint = paint,
        .update = has_update ? update : NULL, .event = has_event ? event : NULL, .dispose = dispose
    };
    const ArgandResult result = argand_panel_content_mount(tree, parent, options, &provider, out);
    if (result != ARGAND_RESULT_OK) free(state);
    return result;
}

static ArgandResult write_ansi(void *context, ArgandByteView bytes)
{
    return argandGoANSIWrite((uintptr_t)context, bytes);
}

ArgandResult argand_go_present_ansi(const ArgandFrame *frame, uintptr_t handle, ArgandTerminalCapabilities capabilities,
                                    ArgandRgba matte, ArgandPaletteView palette, ArgandTimeUs now)
{
    ArgandAnsiPresenter ansi = {.capabilities = capabilities, .matte = matte, .palette = palette,
                                .write = write_ansi, .write_context = (void *)handle};
    const ArgandFrameSink sink = {.context = &ansi, .present = argand_ansi_present};
    return argand_frame_present(&sink, frame, NULL, now);
}

static ArgandAnsiPresenter diff_presenter(uintptr_t handle, ArgandTerminalCapabilities capabilities, ArgandRgba matte, ArgandPaletteView palette)
{
    return (ArgandAnsiPresenter){.capabilities = capabilities, .matte = matte, .palette = palette, .write = write_ansi, .write_context = (void *)handle};
}

ArgandResult argand_go_diff_present(ArgandAnsiDiff *diff, const ArgandFrame *frame, uintptr_t handle, ArgandTerminalCapabilities capabilities,
                                    ArgandRgba matte, ArgandPaletteView palette, bool synchronized)
{
    const ArgandAnsiPresenter ansi = diff_presenter(handle, capabilities, matte, palette);
    return argand_ansi_diff_present(diff, &ansi, frame, NULL, synchronized);
}

ArgandResult argand_go_diff_drop_pictures(ArgandAnsiDiff *diff, uintptr_t handle, ArgandTerminalCapabilities capabilities, ArgandRgba matte,
                                          ArgandPaletteView palette)
{
    const ArgandAnsiPresenter ansi = diff_presenter(handle, capabilities, matte, palette);
    return argand_ansi_diff_drop_pictures(diff, &ansi);
}

ArgandResult argand_go_pictures_ask(ArgandInputDecoder *decoder, ArgandTimeUs now, uintptr_t handle)
{
    return argand_pictures_ask_terminal(decoder, now, write_ansi, (void *)handle);
}

ArgandResult argand_go_pictures_answered(ArgandInputDecoder *decoder, ArgandTimeUs now, uintptr_t handle, ArgandTerminalAnswer *answer,
                                         ArgandTerminalPictures *out)
{
    return argand_pictures_answered(decoder, now, write_ansi, (void *)handle, answer, out);
}

ArgandKeyInput argand_go_event_key(const ArgandEvent *input)
{
    return input->data.key;
}

ArgandByteView argand_go_event_text(const ArgandEvent *input)
{
    return input->data.text;
}

ArgandPointerInput argand_go_event_pointer(const ArgandEvent *input) { return input->data.pointer; }
ArgandPointerCancel argand_go_event_cancel(const ArgandEvent *input) { return input->data.pointer_cancel; }
ArgandWheelInput argand_go_event_wheel(const ArgandEvent *input) { return input->data.wheel; }
ArgandCellSize argand_go_event_size(const ArgandEvent *input) { return input->data.resize; }

static ArgandEvent build_event(const ArgandGoInput *input, ArgandByteView text, ArgandByteView *key_text_out)
{
    ArgandEvent event = {.kind = input->kind, .at = input->at};
    ArgandByteView key_text = {0};
    switch (input->kind) {
    case ARGAND_EVENT_KEY:
        event.data.key = input->key;
        key_text = text;
        break;
    case ARGAND_EVENT_TEXT:
    case ARGAND_EVENT_PASTE:
        event.data.text = text;
        break;
    case ARGAND_EVENT_POINTER_DOWN:
    case ARGAND_EVENT_POINTER_MOVE:
    case ARGAND_EVENT_POINTER_UP:
        event.data.pointer = input->pointer;
        break;
    case ARGAND_EVENT_POINTER_CANCEL:
        event.data.pointer_cancel = input->cancel;
        break;
    case ARGAND_EVENT_WHEEL:
        event.data.wheel = input->wheel;
        break;
    case ARGAND_EVENT_RESIZE:
        event.data.resize = input->size;
        break;
    case ARGAND_EVENT_HOST_CANCEL:
        event.data.reason = input->cancel.reason;
        break;
    default:
        break;
    }
    *key_text_out = key_text;
    return event;
}

ArgandResult argand_go_dispatch(ArgandTree *tree, const ArgandGoInput *input, ArgandByteView text,
                                const ArgandKeyChord *reserved, size_t reserved_count,
                                bool traverse_focus, bool clipboard, ArgandDispatchResult *out)
{
    ArgandByteView key_text;
    const ArgandEvent event = build_event(input, text, &key_text);
    const ArgandDispatchPolicy policy = {.reserved = reserved, .reserved_count = reserved_count,
                                         .traverse_focus = traverse_focus, .clipboard = clipboard};
    return argand_tree_dispatch(tree, &event, key_text, &policy, out);
}

ArgandResult argand_go_scene_dispatch(ArgandScene *scene, const ArgandGoInput *input, ArgandByteView text,
                                      const ArgandKeyChord *reserved, size_t reserved_count,
                                      bool traverse_focus, bool clipboard, ArgandDispatchResult *out)
{
    ArgandByteView key_text;
    const ArgandEvent event = build_event(input, text, &key_text);
    const ArgandDispatchPolicy policy = {.reserved = reserved, .reserved_count = reserved_count,
                                         .traverse_focus = traverse_focus, .clipboard = clipboard};
    return argand_scene_dispatch(scene, &event, key_text, &policy, out);
}

static ArgandResult project_prepare(void *context, ArgandScene *scene, const char *screen)
{
    (void)context;
    (void)screen;
    return argandGoSceneOptional(scene);
}

ArgandResult argand_go_project_create(ArgandByteView document, ArgandSceneProject **out, char *why, size_t capacity)
{
    const ArgandSceneProjectOptions options = {.prepare = project_prepare};
    return argand_scene_project_create(NULL, document, &options, out, why, capacity);
}

ArgandResult argand_go_project_dispatch(ArgandSceneProject *project, const ArgandGoInput *input, ArgandByteView text,
                                        const ArgandKeyChord *reserved, size_t reserved_count,
                                        bool traverse_focus, bool clipboard, ArgandDispatchResult *out)
{
    ArgandByteView key_text;
    const ArgandEvent event = build_event(input, text, &key_text);
    const ArgandDispatchPolicy policy = {.reserved = reserved, .reserved_count = reserved_count,
                                         .traverse_focus = traverse_focus, .clipboard = clipboard};
    return argand_scene_project_dispatch(project, &event, key_text, &policy, out);
}

/* The frame is borrowed: what a caller keeps is a copy. */
ArgandResult argand_go_project_render(ArgandSceneProject *project, ArgandFrame **copy, uint64_t *generation)
{
    const ArgandFrame *frame = NULL;
    const ArgandResult status = argand_scene_project_render(project, &frame, generation);
    return status == ARGAND_RESULT_OK && copy != NULL ? argand_frame_copy(NULL, frame, copy) : status;
}

ArgandResult argand_go_terminal_event(ArgandTerminal *terminal, const ArgandGoInput *input, ArgandByteView text, bool *used)
{
    ArgandByteView key_text;
    const ArgandEvent event = build_event(input, text, &key_text);
    return argand_terminal_event(terminal, &event, key_text, used);
}
