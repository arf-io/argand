/* The prompt catalogue's header fill, and its breathing caret under the
 * name its documents use (the SDK's argand_caret_breathe, also registered by
 * the stock vocabulary as "caret-breathe"). */
#include "streams.h"

#include "../../prompt-catalog/looks.h"

#include <argand/prompt_material.h>

ArgandResult register_prompt_stream(ArgandScene *scene)
{
    const ArgandSceneCallback breathe = {
        .name = "prompt-breathe", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))argand_caret_breathe,
        .signature = "caret-style", .help = "The compact prompt's breathing caret tint."};
    const ArgandSceneCallback header = {
        .name = "prompt-header-fill", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .paint = {.before = prompt_header_fill},
        .help = "0x0b1118 mixed in at 0.9 beneath a node."};
    ArgandResult r = argand_scene_register_callback(scene, &breathe);
    return r ? r : argand_scene_register_callback(scene, &header);
}
