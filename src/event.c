#include "input_internal.h"

#include <argand/text.h>

bool argand_input_printable(uint32_t scalar)
{
    return scalar >= 0x20 && (scalar < 0x7f || scalar >= 0xa0) &&
           scalar <= 0x10ffff && !(scalar >= 0xd800 && scalar <= 0xdfff);
}

static bool valid_modifiers(uint32_t modifiers)
{
    return modifiers <= (ARGAND_MOD_NUM_LOCK | (ARGAND_MOD_NUM_LOCK - 1u));
}

static bool valid_reason(ArgandCancelReason reason)
{
    return reason >= ARGAND_CANCEL_HOST && reason <= ARGAND_CANCEL_REMOVED;
}

static bool valid_pointer(ArgandPointerInput pointer, ArgandEventKind kind)
{
    const uint32_t known = ARGAND_BUTTON_11 | (ARGAND_BUTTON_11 - 1u);
    if (!valid_modifiers(pointer.modifiers) || pointer.pressed > known) return false;
    if (kind == ARGAND_EVENT_POINTER_MOVE) return pointer.button == 0;
    if (!pointer.button || pointer.button > known || (pointer.button & (pointer.button - 1)))
        return false;
    const bool down = (pointer.pressed & pointer.button) != 0;
    return down == (kind == ARGAND_EVENT_POINTER_DOWN);
}

ArgandResult argand_event_validate(const ArgandEvent *event)
{
    if (!event) return ARGAND_RESULT_INVALID_ARGUMENT;
    switch (event->kind) {
        case ARGAND_EVENT_KEY: {
            const ArgandKeyInput key = event->data.key;
            const bool known = argand_input_printable(key.key) ||
                (key.key >= ARGAND_KEY_ESCAPE && key.key <= ARGAND_KEY_F12);
            if (known && valid_modifiers(key.modifiers) &&
                key.state >= ARGAND_KEY_PRESS && key.state <= ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
            break;
        }
        case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
            return argand_utf8_validate(event->data.text, NULL);
        case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
            if (valid_pointer(event->data.pointer, event->kind)) return ARGAND_RESULT_OK;
            break;
        case ARGAND_EVENT_WHEEL:
            if (valid_modifiers(event->data.wheel.modifiers) &&
                (event->data.wheel.dx || event->data.wheel.dy)) return ARGAND_RESULT_OK;
            break;
        case ARGAND_EVENT_POINTER_CANCEL:
            if (valid_reason(event->data.pointer_cancel.reason)) return ARGAND_RESULT_OK;
            break;
        case ARGAND_EVENT_FOCUS_LOSS: case ARGAND_EVENT_HOST_CANCEL:
            if (valid_reason(event->data.reason)) return ARGAND_RESULT_OK;
            break;
        case ARGAND_EVENT_FOCUS_GAIN: return ARGAND_RESULT_OK;
        case ARGAND_EVENT_RESIZE: {
            const uint32_t limit = (uint32_t)INT32_MAX + 1u;
            return event->data.resize.columns <= limit && event->data.resize.rows <= limit ?
                ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
        }
    }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}
