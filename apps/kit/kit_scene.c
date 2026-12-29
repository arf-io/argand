/* Input for a scene shown inside a component: what the host is left to do
 * when the scene does not use it, and the text the scene copies. */
#include "kit.h"

#include <argand/clipboard.h>

bool argand_kit_key_pastes(const ArgandEvent *event)
{
    ArgandEventKind wanted;
    return event->kind == ARGAND_EVENT_KEY && argand_clipboard_key(&event->data.key, &wanted) && wanted == ARGAND_EVENT_PASTE;
}

void argand_kit_scene_key(ArgandScene *scene, ArgandEventContext *context)
{
    ArgandKeyInput key;
    if (argand_tree_take_pressed_key(argand_scene_tree(scene), &key, NULL)) (void)argand_event_press_key(context, &key);
}

bool argand_kit_scene_dispatch(ArgandScene *scene, ArgandEventContext *context, const ArgandEvent *event, const ArgandDispatchPolicy *policy)
{
    ArgandDispatchPolicy own = policy ? *policy : (ArgandDispatchPolicy){0};
    ArgandDispatchResult result = {0};
    own.clipboard = true;
    if (scene) (void)argand_tree_set_finger_size(argand_scene_tree(scene), argand_kit_app_finger());
    if (!scene || argand_scene_dispatch(scene, event, (ArgandByteView){0}, &own, &result) != ARGAND_RESULT_OK) return false;
    if (result.copied) (void)argand_event_copy(context, argand_tree_copied(argand_scene_tree(scene)));
    argand_kit_scene_key(scene, context);
    return result.consumed;
}

bool argand_kit_scene_copied(ArgandScene *scene, ArgandEventContext *context, const ArgandEvent *event)
{
    ArgandEventKind wanted;
    if (event->kind != ARGAND_EVENT_KEY || !argand_clipboard_key(&event->data.key, &wanted) || wanted != ARGAND_EVENT_COPY) return false;
    const ArgandEvent copy = {.kind = ARGAND_EVENT_COPY, .at = event->at};
    return argand_kit_scene_dispatch(scene, context, &copy, NULL);
}
