#include "event_internal.h"
#include "key_hold.h"

#include <string.h>

enum { FIRST_REPEAT_US = 700000, NEXT_REPEAT_US = 150000 };

bool argand_keys_have(ArgandKeysView keys, uint32_t key)
{
    for (size_t i = 0; i < keys.count; ++i)
        if (keys.keys[i].key == key) return true;
    return false;
}

static uint32_t place_of(ArgandHeldKey key)
{
    return key.place ? key.place : key.key;
}

bool argand_keys_have_place(ArgandKeysView keys, uint32_t place)
{
    for (size_t i = 0; i < keys.count; ++i)
        if (place_of(keys.keys[i]) == place) return true;
    return false;
}

ArgandKeysView argand_tree_keys_down(const ArgandTree *tree)
{
    return tree ? (ArgandKeysView){tree->keys.down, tree->keys.count} : (ArgandKeysView){0};
}

ArgandKeysView argand_event_keys_down(const ArgandEventContext *context)
{
    return argand_tree_keys_down(context ? context->tree : NULL);
}

bool argand_tree_key_releases(const ArgandTree *tree)
{
    return tree && tree->keys.releases;
}

ArgandKeyHold argand_tree_key_hold(const ArgandTree *tree)
{
    return tree ? tree->keys.hold : (ArgandKeyHold){0};
}

/* The same key: where both are known by their place that decides, for what a key types changes with Shift. */
static size_t find(const ArgandHeldKey *keys, size_t count, const ArgandKeyInput *input)
{
    size_t i = 0;
    while (i < count && (input->place && keys[i].place ? keys[i].place != input->place : keys[i].key != input->key)) ++i;
    return i;
}

static void forget(ArgandHeldKey *keys, size_t *count, size_t at)
{
    --*count;
    memmove(keys + at, keys + at + 1, (*count - at) * sizeof(*keys));
}

bool argand_keys_drop(ArgandKeysDown *keys, size_t at, ArgandHeldKey *out)
{
    if (at >= keys->count) return false;
    *out = keys->down[at];
    memmove(keys->due + at, keys->due + at + 1, (keys->count - at - 1) * sizeof(*keys->due));
    forget(keys->down, &keys->count, at);
    return true;
}

static void press(ArgandKeysDown *keys, const ArgandKeyInput *input, ArgandTimeUs at)
{
    const size_t gone = find(keys->gone, keys->gone_count, input);
    if (gone < keys->gone_count) forget(keys->gone, &keys->gone_count, gone);
    const size_t i = find(keys->down, keys->count, input);
    const bool again = i < keys->count || input->state == ARGAND_KEY_REPEAT;
    if (i == ARGAND_KEYS_DOWN_LIMIT) return;
    if (i == keys->count) {
        keys->down[i] = (ArgandHeldKey){input->key, input->place, at};
        ++keys->count;
    }
    const ArgandTimeUs wait = again ? (keys->hold.next_us ? keys->hold.next_us : NEXT_REPEAT_US)
                                    : (keys->hold.first_us ? keys->hold.first_us : FIRST_REPEAT_US);
    keys->due[i] = at > UINT64_MAX - wait ? UINT64_MAX : at + wait;
}

ArgandKeyFate argand_keys_note(ArgandKeysDown *keys, ArgandKeyInput *input, ArgandTimeUs at)
{
    if (!keys->releases && !keys->hold.repeats) return ARGAND_KEY_AS_IT_IS;
    if (input->state != ARGAND_KEY_RELEASE) {
        press(keys, input, at);
        return ARGAND_KEY_AS_IT_IS;
    }
    ArgandHeldKey held;
    if (argand_keys_drop(keys, find(keys->down, keys->count, input), &held)) {
        input->key = held.key;
        input->place = held.place;
        return ARGAND_KEY_WAS_DOWN;
    }
    const size_t gone = find(keys->gone, keys->gone_count, input);
    if (gone == keys->gone_count) return ARGAND_KEY_AS_IT_IS;
    forget(keys->gone, &keys->gone_count, gone);
    return ARGAND_KEY_WAS_GONE;
}

bool argand_keys_is_down(const ArgandKeysDown *keys, const ArgandKeyInput *input)
{
    return find(keys->down, keys->count, input) < keys->count;
}

size_t argand_keys_take(ArgandKeysDown *keys, ArgandHeldKey out[ARGAND_KEYS_DOWN_LIMIT])
{
    const size_t count = keys->count;
    memcpy(out, keys->down, count * sizeof(*out));
    /* Without releases nothing comes for them, and with too many the oldest are not waited for. */
    if (keys->releases) {
        if (count > ARGAND_KEYS_DOWN_LIMIT - keys->gone_count) keys->gone_count = ARGAND_KEYS_DOWN_LIMIT - count;
        memcpy(keys->gone + keys->gone_count, out, count * sizeof(*out));
        keys->gone_count += count;
    }
    keys->count = 0;
    return count;
}

ArgandDeadline argand_keys_deadline(const ArgandKeysDown *keys, size_t *at)
{
    ArgandDeadline next = {0};
    if (keys->releases) return next;
    for (size_t i = 0; i < keys->count; ++i) {
        if (next.scheduled && next.at <= keys->due[i]) continue;
        next = (ArgandDeadline){.scheduled = true, .at = keys->due[i]};
        if (at) *at = i;
    }
    return next;
}
