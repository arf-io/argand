/* What a person does, as the bytes the program expects: which ones depends on what the program asked for. */
#include "terminal_internal.h"

#include <argand/text.h>

#include <stdio.h>

enum { DISAMBIGUATE = 1, SAY_HOW = 2, ALL_KEYS = 8, WHEEL_LINES = 3, WHEEL_MOST = 64 };
#define NAMED_MODIFIERS ((uint32_t)(ARGAND_MOD_SHIFT | ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META))

static ArgandResult say(ArgandTerminal *t, const char *text, size_t count) { return argand_term_send(t, (ArgandByteView){text, count}, false); }

/* CSI number ; modifiers u, or ~, or a letter, where 1 and no modifiers are left out. */
static ArgandResult control(ArgandTerminal *t, uint32_t number, uint32_t modifiers, uint32_t how, char final)
{
    char text[48];
    int count;
    if (how) count = snprintf(text, sizeof text, "\033[%u;%u:%u%c", number, modifiers + 1, how + 1, final);
    else if (modifiers) count = snprintf(text, sizeof text, "\033[%u;%u%c", number, modifiers + 1, final);
    else if (number == 1 && final != '~' && final != 'u') count = snprintf(text, sizeof text, "\033[%c", final);
    else count = snprintf(text, sizeof text, "\033[%u%c", number, final);
    return say(t, text, (size_t)count);
}

/* The number or the letter of a key that types nothing. */
static bool named(uint32_t key, uint32_t *number, char *final)
{
    static const struct { uint8_t number; char final; } keys[] = {
        {2, '~'}, {3, '~'}, {1, 'H'}, {1, 'F'}, {5, '~'}, {6, '~'}, {1, 'A'}, {1, 'B'}, {1, 'D'}, {1, 'C'},
        {1, 'P'}, {1, 'Q'}, {1, 'R'}, {1, 'S'}, {15, '~'}, {17, '~'}, {18, '~'}, {19, '~'}, {20, '~'}, {21, '~'}, {23, '~'}, {24, '~'}
    };
    if (key < ARGAND_KEY_INSERT || key > ARGAND_KEY_F12) return false;
    *number = keys[key - ARGAND_KEY_INSERT].number;
    *final = keys[key - ARGAND_KEY_INSERT].final;
    return true;
}

/* The control character a key makes, or -1. */
static int control_of(uint32_t key)
{
    if (key >= 'a' && key <= 'z') return (int)(key - 'a' + 1);
    if (key >= 'A' && key <= 'Z') return (int)(key - 'A' + 1);
    switch (key) {
        case ' ': case '@': case '2': return 0;
        case '[': case '3': case '{': return 27;
        case '\\': case '4': case '|': return 28;
        case ']': case '5': case '}': return 29;
        case '^': case '6': case '~': case '`': return 30;
        case '_': case '7': case '/': case '-': return 31;
        case '?': case '8': return 127;
        default: return -1;
    }
}

/* The number the kitty protocol has for a key whose legacy form is a single character. */
static uint32_t code_of(uint32_t key)
{
    switch (key) {
        case ARGAND_KEY_ESCAPE: return 27;
        case ARGAND_KEY_ENTER: return 13;
        case ARGAND_KEY_TAB: return 9;
        case ARGAND_KEY_BACKSPACE: return 127;
        default: return key >= 'A' && key <= 'Z' ? key - 'A' + 'a' : key;
    }
}

static ArgandResult key_event(ArgandTerminal *t, const ArgandKeyInput *key, ArgandByteView text, bool *used)
{
    const uint8_t flags = t->screen->keyboard[t->screen->keyboards];
    const uint32_t how = flags & SAY_HOW ? (uint32_t)key->state : 0;
    const uint32_t modifiers = key->modifiers & NAMED_MODIFIERS, all = flags ? key->modifiers : modifiers;
    const bool types = key->key < 0x110000, shifted = modifiers == ARGAND_MOD_SHIFT || !modifiers;
    const bool plain_sign = key->key == ARGAND_KEY_ENTER || key->key == ARGAND_KEY_TAB || key->key == ARGAND_KEY_BACKSPACE;
    if (key->state == ARGAND_KEY_RELEASE && (!(flags & SAY_HOW) || (!(flags & ALL_KEYS) && (plain_sign || (types && shifted))))) {
        *used = !types || !shifted;
        return ARGAND_RESULT_OK;
    }
    *used = true;
    uint32_t number;
    char final;
    if (named(key->key, &number, &final)) {
        if (flags && final == 'R') return control(t, 13, all, how, '~');
        const bool letter = final != '~', alone = !all && !how && letter;
        if (alone && (final >= 'P' || (t->modes.application_keys && !flags))) {
            const char sequence[3] = {'\033', 'O', final};
            return say(t, sequence, sizeof sequence);
        }
        return control(t, number, all, how, final);
    }
    if (types && shifted && !(flags & ALL_KEYS)) {
        if (text.count) return say(t, text.data, text.count);
        *used = false;            /* Its text comes by itself. */
        return ARGAND_RESULT_OK;
    }
    if (flags & ALL_KEYS || (flags & DISAMBIGUATE && (key->key == ARGAND_KEY_ESCAPE || (types && !shifted) || (plain_sign && modifiers))))
        return control(t, code_of(key->key), all, how, 'u');

    char bytes[8];
    size_t count = 0;
    if (modifiers & (uint32_t)(ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META)) {
        *used = false;
        return ARGAND_RESULT_OK;
    }
    const bool with_control = (modifiers & ARGAND_MOD_CONTROL) != 0;
    if (t->modes.other_keys && (types || plain_sign) && modifiers && key->key != ARGAND_KEY_BACKSPACE &&
        (t->modes.other_keys == 2 || (with_control && control_of(key->key) < 0) || (plain_sign && key->key != ARGAND_KEY_TAB) || (with_control && plain_sign))) {
        char sequence[48];
        const int length = snprintf(sequence, sizeof sequence, "\033[27;%u;%u~", modifiers + 1,
                                    modifiers & ARGAND_MOD_SHIFT && key->key >= 'a' && key->key <= 'z' ? key->key - 32 : code_of(key->key));
        return say(t, sequence, (size_t)length);
    }
    if (modifiers & ARGAND_MOD_ALT) bytes[count++] = '\033';
    switch (key->key) {
        case ARGAND_KEY_ESCAPE: bytes[count++] = '\033'; break;
        case ARGAND_KEY_ENTER:
            bytes[count++] = '\r';
            if (t->modes.new_line) bytes[count++] = '\n';
            break;
        case ARGAND_KEY_TAB:
            if (modifiers & ARGAND_MOD_SHIFT) return say(t, "\033[Z", 3);
            bytes[count++] = '\t';
            break;
        case ARGAND_KEY_BACKSPACE: bytes[count++] = with_control ? '\b' : 0x7f; break;
        default:
            if (with_control && control_of(key->key) >= 0) bytes[count++] = (char)control_of(key->key);
            else if (modifiers & ARGAND_MOD_SHIFT && key->key >= 'a' && key->key <= 'z') bytes[count++] = (char)(key->key - 32);
            else count += argand_term_encode(key->key, bytes + count);
    }
    return say(t, bytes, count);
}

/* Pasted text, with every line ended as if Enter was pressed, and without the signs that would end the paste or do
 * something else in the program. */
static ArgandResult paste(ArgandTerminal *t, ArgandByteView text)
{
    if (argand_utf8_validate(text, NULL) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!text.count) return ARGAND_RESULT_OK;
    char *bytes = argand_heap_alloc(&t->allocator, text.count + 12);
    if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t count = 0;
    if (t->modes.paste) {
        memcpy(bytes, "\033[200~", 6);
        count = 6;
    }
    for (size_t i = 0; i < text.count; ++i) {
        const unsigned char byte = (unsigned char)text.data[i];
        if (byte == '\n' && i && text.data[i - 1] == '\r') continue;
        if (byte == 0xc2 && i + 1 < text.count && (unsigned char)text.data[i + 1] < 0xa0) {
            ++i;
            continue;
        }
        if ((byte < 0x20 && byte != '\t' && byte != '\n' && byte != '\r') || byte == 0x7f) continue;
        bytes[count++] = byte == '\n' ? '\r' : (char)byte;
    }
    if (t->modes.paste) {
        memcpy(bytes + count, "\033[201~", 6);
        count += 6;
    }
    const ArgandResult result = say(t, bytes, count);
    argand_heap_free(&t->allocator, bytes);
    return result;
}

static uint32_t mouse_modifiers(uint32_t modifiers)
{
    return (modifiers & ARGAND_MOD_SHIFT ? 4u : 0) | (modifiers & ARGAND_MOD_ALT ? 8u : 0) | (modifiers & ARGAND_MOD_CONTROL ? 16u : 0);
}

/* Without the newer reports a cell beyond the 95th cannot be told in signs every reader of UTF-8 takes. */
static ArgandResult report(ArgandTerminal *t, uint32_t code, ArgandCellPoint at, bool release)
{
    char text[48];
    if (t->modes.sgr_mouse) {
        const int count = snprintf(text, sizeof text, "\033[<%u;%d;%d%c", code, at.x + 1, at.y + 1, release ? 'm' : 'M');
        return say(t, text, (size_t)count);
    }
    if (release) code = (code & ~UINT32_C(3)) | 3;
    if (at.x > 94 || at.y > 94 || code > 95) return ARGAND_RESULT_OK;
    const char sequence[6] = {'\033', '[', 'M', (char)(32 + code), (char)(33 + at.x), (char)(33 + at.y)};
    return say(t, sequence, sizeof sequence);
}

static ArgandCellPoint on_screen(const ArgandTerminal *t, ArgandCellPoint at)
{
    if (at.x < 0) at.x = 0;
    if (at.y < 0) at.y = 0;
    if ((uint32_t)at.x >= t->size.columns) at.x = (int32_t)t->size.columns - 1;
    if ((uint32_t)at.y >= t->size.rows) at.y = (int32_t)t->size.rows - 1;
    return at;
}

static uint32_t button_code(uint32_t button)
{
    for (uint32_t i = 0; i < 7; ++i)
        if (button & UINT32_C(1) << i) return i < 3 ? i : 128 + i - 3;
    return 3;
}

static ArgandResult pointer_event(ArgandTerminal *t, const ArgandEvent *event, bool *used)
{
    const ArgandPointerInput *pointer = &event->data.pointer;
    const uint8_t asked = t->modes.mouse;
    if (!asked || !pointer->has_position) return ARGAND_RESULT_OK;
    const ArgandCellPoint at = on_screen(t, pointer->position);
    const uint32_t modifiers = asked == ARGAND_TERMINAL_MOUSE_PRESSES ? 0 : mouse_modifiers(pointer->modifiers);
    *used = true;
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) {
        if (asked < (pointer->pressed ? ARGAND_TERMINAL_MOUSE_DRAGS : ARGAND_TERMINAL_MOUSE_MOVES)) return ARGAND_RESULT_OK;
        if (t->reported_any && t->reported.x == at.x && t->reported.y == at.y) return ARGAND_RESULT_OK;
    } else if (event->kind == ARGAND_EVENT_POINTER_UP && asked == ARGAND_TERMINAL_MOUSE_PRESSES) return ARGAND_RESULT_OK;
    const bool moved = event->kind == ARGAND_EVENT_POINTER_MOVE;
    const uint32_t code = button_code(moved ? pointer->pressed : pointer->button) + modifiers + (moved ? 32 : 0);
    const ArgandResult result = report(t, code, at, event->kind == ARGAND_EVENT_POINTER_UP);
    if (result != ARGAND_RESULT_OK) return result;
    t->reported = at;
    t->reported_any = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult repeat(ArgandTerminal *t, uint32_t count, uint32_t code, ArgandCellPoint at, char key)
{
    ArgandResult result = ARGAND_RESULT_OK;
    for (; count && result == ARGAND_RESULT_OK; --count) {
        const char sequence[3] = {'\033', t->modes.application_keys ? 'O' : '[', key};
        result = key ? say(t, sequence, sizeof sequence) : report(t, code, at, false);
    }
    return result;
}

static uint32_t steps(int32_t by)
{
    const uint32_t count = by < 0 ? (uint32_t)-(int64_t)by : (uint32_t)by;
    return count > WHEEL_MOST ? WHEEL_MOST : count;
}

static ArgandResult wheel_event(ArgandTerminal *t, const ArgandWheelInput *wheel, bool *used)
{
    if (t->modes.mouse > ARGAND_TERMINAL_MOUSE_PRESSES) {
        const uint32_t modifiers = mouse_modifiers(wheel->modifiers);
        const ArgandCellPoint at = on_screen(t, wheel->position);
        *used = true;
        const ArgandResult result = repeat(t, steps(wheel->dy), (wheel->dy < 0 ? 64 : 65) + modifiers, at, 0);
        return result == ARGAND_RESULT_OK ? repeat(t, steps(wheel->dx), (wheel->dx < 0 ? 66 : 67) + modifiers, at, 0) : result;
    }
    if (t->screen != &t->other || !t->modes.wheel_keys || !wheel->dy) return ARGAND_RESULT_OK;
    *used = true;
    return repeat(t, steps(wheel->dy) * (wheel->cells ? 1 : WHEEL_LINES), 0, (ArgandCellPoint){0}, wheel->dy < 0 ? 'A' : 'B');
}

ArgandResult argand_terminal_event(ArgandTerminal *t, const ArgandEvent *event, ArgandByteView key_text, bool *used)
{
    if (!t || !event || (key_text.count && !key_text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_event_validate(event);
    if (result == ARGAND_RESULT_OK && key_text.count) result = argand_utf8_validate(key_text, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    bool mine = false;
    const size_t before = t->output_count;
    switch (event->kind) {
        case ARGAND_EVENT_KEY: result = key_event(t, &event->data.key, key_text, &mine); break;
        case ARGAND_EVENT_TEXT:
            mine = event->data.text.count != 0;
            result = argand_term_send(t, event->data.text, false);
            break;
        case ARGAND_EVENT_PASTE:
            mine = true;
            result = paste(t, event->data.text);
            break;
        case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP: result = pointer_event(t, event, &mine); break;
        case ARGAND_EVENT_WHEEL: result = wheel_event(t, &event->data.wheel, &mine); break;
        case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
            mine = t->modes.focus;
            if (mine) result = say(t, event->kind == ARGAND_EVENT_FOCUS_GAIN ? "\033[I" : "\033[O", 3);
            break;
        default: break;
    }
    if (result != ARGAND_RESULT_OK) {
        t->output_count = before;     /* None of it, or all. */
        return result;
    }
    if (used) *used = mine;
    return ARGAND_RESULT_OK;
}
