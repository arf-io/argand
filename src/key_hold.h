#ifndef ARGAND_KEY_HOLD_H
#define ARGAND_KEY_HOLD_H

#include "component_internal.h"

typedef enum ArgandKeyFate {
    ARGAND_KEY_AS_IT_IS,    /* A press, or a release of a key nobody saw pressed. */
    ARGAND_KEY_WAS_DOWN,    /* Its release, now with the key and place of its press. */
    ARGAND_KEY_WAS_GONE     /* The release of a key that was let go before. */
} ArgandKeyFate;
/* Count a key event in. */
ArgandKeyFate argand_keys_note(ArgandKeysDown *keys, ArgandKeyInput *input, ArgandTimeUs at);
bool argand_keys_is_down(const ArgandKeysDown *keys, const ArgandKeyInput *input);
/* All that are down, which are down no more. */
size_t argand_keys_take(ArgandKeysDown *keys, ArgandHeldKey out[ARGAND_KEYS_DOWN_LIMIT]);
bool argand_keys_drop(ArgandKeysDown *keys, size_t at, ArgandHeldKey *out);
/* When a key that repeats no more counts as let go, and which one. */
ArgandDeadline argand_keys_deadline(const ArgandKeysDown *keys, size_t *at);
/* Send the releases that are due (component_input.c). */
void argand_tree_expire_keys(ArgandTree *tree, ArgandTimeUs now);
bool argand_tree_has_focus_in(const ArgandTree *tree, uint32_t slot);

#endif
