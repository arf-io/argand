#include <argand/editor.h>

#include "allocator.h"
#include "editor_internal.h"

#include <string.h>

typedef struct ArgandEditorRegister {
    char *bytes;
    size_t count;
    bool occupied;
} ArgandEditorRegister;

struct ArgandEditorRegisters {
    ArgandAllocator allocator;
    ArgandEditorRegister *entries;
    size_t count;
};

ARGAND_DECLARE_ALIGNMENT(ArgandEditorRegister);
ARGAND_DECLARE_ALIGNMENT(ArgandEditorRegisters);

ArgandResult argand_editor_registers_create(const ArgandAllocator *provided, size_t slots, ArgandEditorRegisters **out)
{
    ArgandAllocator allocator;
    if (!out || !slots || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slots > SIZE_MAX / sizeof(ArgandEditorRegister)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandEditorRegisters *registers = argand_allocate(&allocator, sizeof(*registers), ARGAND_ALIGNMENT(ArgandEditorRegisters));
    if (!registers) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandEditorRegister *entries = argand_allocate(&allocator, slots * sizeof(*entries), ARGAND_ALIGNMENT(ArgandEditorRegister));
    if (!entries) {
        argand_release(&allocator, registers, sizeof(*registers), ARGAND_ALIGNMENT(ArgandEditorRegisters));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < slots; ++i) entries[i] = (ArgandEditorRegister){0};
    *registers = (ArgandEditorRegisters){allocator, entries, slots};
    *out = registers;
    return ARGAND_RESULT_OK;
}

void argand_editor_registers_destroy(ArgandEditorRegisters *registers)
{
    if (!registers) return;
    const ArgandAllocator allocator = registers->allocator;
    for (size_t i = 0; i < registers->count; ++i) {
        const ArgandEditorRegister slot = registers->entries[i];
        argand_release(&allocator, slot.bytes, slot.count, 1);
    }
    argand_release(&allocator, registers->entries, registers->count * sizeof(*registers->entries),
                   ARGAND_ALIGNMENT(ArgandEditorRegister));
    argand_release(&allocator, registers, sizeof(*registers), ARGAND_ALIGNMENT(ArgandEditorRegisters));
}

ArgandResult argand_editor_register_read(const ArgandEditorRegisters *registers, size_t slot, ArgandEditorRegisterValue *out)
{
    if (!registers || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= registers->count) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandEditorRegister entry = registers->entries[slot];
    *out = (ArgandEditorRegisterValue){.text = {entry.bytes, entry.count}, .occupied = entry.occupied};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_editor_register_write(ArgandEditorRegisters *registers, size_t slot, ArgandByteView text)
{
    if (!registers) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (slot >= registers->count) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult result = argand_utf8_validate(text, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandEditorRegister *entry = &registers->entries[slot];
    if (entry->occupied && entry->count == text.count &&
        (!text.count || memcmp(entry->bytes, text.data, text.count) == 0)) return ARGAND_RESULT_OK;
    char *copy = NULL;
    if (text.count) {
        copy = argand_allocate(&registers->allocator, text.count, 1);
        if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(copy, text.data, text.count);
    }
    argand_release(&registers->allocator, entry->bytes, entry->count, 1);
    *entry = (ArgandEditorRegister){copy, text.count, true};
    return ARGAND_RESULT_OK;
}

static ArgandResult register_action(ArgandEditor *editor, const ArgandEditorBinding *binding, ArgandEditorRegisters *registers)
{
    if (!registers) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ArgandEditorRegisterValue slot;
    const ArgandResult result = argand_editor_register_read(registers, binding->slot, &slot);
    if (result != ARGAND_RESULT_OK) return result;
    if (binding->action == ARGAND_EDITOR_ACTION_REGISTER_PASTE)
        return slot.occupied ? argand_editor_replace_selection(editor, slot.text) : ARGAND_RESULT_OK;
    const ArgandByteView selected = argand_editor_selected_text(editor);
    return selected.count ? argand_editor_register_write(registers, binding->slot, selected) : ARGAND_RESULT_OK;
}

#define MOVE(KEY, MODS, MOVE_, EXTEND, REPEAT) \
    {.chord = {.key = (KEY), .modifiers = (MODS)}, .action = ARGAND_EDITOR_ACTION_MOVE, .move = (MOVE_), .extend = (EXTEND), .repeat = (REPEAT)}
#define ACT(KEY, MODS, ACTION, REPEAT) {.chord = {.key = (KEY), .modifiers = (MODS)}, .action = (ACTION), .repeat = (REPEAT)}

const ArgandEditorKeyMap *argand_editor_stock_keys(void)
{
    static const ArgandEditorBinding bindings[] = {
        MOVE(ARGAND_KEY_LEFT, 0, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, false, true),
        MOVE(ARGAND_KEY_RIGHT, 0, ARGAND_TEXT_MOVE_NEXT_CLUSTER, false, true),
        MOVE(ARGAND_KEY_LEFT, ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER, true, true),
        MOVE(ARGAND_KEY_RIGHT, ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_NEXT_CLUSTER, true, true),
        MOVE(ARGAND_KEY_HOME, 0, ARGAND_TEXT_MOVE_LINE_START, false, false),
        MOVE(ARGAND_KEY_END, 0, ARGAND_TEXT_MOVE_LINE_END, false, false),
        MOVE(ARGAND_KEY_HOME, ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_LINE_START, true, false),
        MOVE(ARGAND_KEY_END, ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_LINE_END, true, false),
        MOVE(ARGAND_KEY_HOME, ARGAND_MOD_CONTROL, ARGAND_TEXT_MOVE_DOCUMENT_START, false, false),
        MOVE(ARGAND_KEY_END, ARGAND_MOD_CONTROL, ARGAND_TEXT_MOVE_DOCUMENT_END, false, false),
        MOVE(ARGAND_KEY_HOME, ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_DOCUMENT_START, true, false),
        MOVE(ARGAND_KEY_END, ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_DOCUMENT_END, true, false),
        /* By a word: Control where a terminal sends it, Alt where it sends that (a Mac's Option). */
        MOVE(ARGAND_KEY_LEFT, ARGAND_MOD_CONTROL, ARGAND_TEXT_MOVE_WORD_PREVIOUS, false, true),
        MOVE(ARGAND_KEY_RIGHT, ARGAND_MOD_CONTROL, ARGAND_TEXT_MOVE_WORD_NEXT, false, true),
        MOVE(ARGAND_KEY_LEFT, ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_WORD_PREVIOUS, true, true),
        MOVE(ARGAND_KEY_RIGHT, ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_WORD_NEXT, true, true),
        MOVE(ARGAND_KEY_LEFT, ARGAND_MOD_ALT, ARGAND_TEXT_MOVE_WORD_PREVIOUS, false, true),
        MOVE(ARGAND_KEY_RIGHT, ARGAND_MOD_ALT, ARGAND_TEXT_MOVE_WORD_NEXT, false, true),
        MOVE(ARGAND_KEY_LEFT, ARGAND_MOD_ALT | ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_WORD_PREVIOUS, true, true),
        MOVE(ARGAND_KEY_RIGHT, ARGAND_MOD_ALT | ARGAND_MOD_SHIFT, ARGAND_TEXT_MOVE_WORD_NEXT, true, true),
        ACT(ARGAND_KEY_BACKSPACE, 0, ARGAND_EDITOR_ACTION_DELETE_PREVIOUS, true),
        ACT(ARGAND_KEY_DELETE, 0, ARGAND_EDITOR_ACTION_DELETE_NEXT, true),
        ACT(ARGAND_KEY_BACKSPACE, ARGAND_MOD_CONTROL, ARGAND_EDITOR_ACTION_DELETE_WORD_PREVIOUS, true),
        ACT(ARGAND_KEY_BACKSPACE, ARGAND_MOD_ALT, ARGAND_EDITOR_ACTION_DELETE_WORD_PREVIOUS, true),
        ACT(ARGAND_KEY_DELETE, ARGAND_MOD_CONTROL, ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT, true),
        ACT(ARGAND_KEY_DELETE, ARGAND_MOD_ALT, ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT, true),
        ACT(ARGAND_KEY_ENTER, 0, ARGAND_EDITOR_ACTION_NEWLINE, true),
        ACT(ARGAND_KEY_ENTER, ARGAND_MOD_SHIFT, ARGAND_EDITOR_ACTION_NEWLINE, true),
        ACT('z', ARGAND_MOD_CONTROL, ARGAND_EDITOR_ACTION_UNDO, true),
        ACT('y', ARGAND_MOD_CONTROL, ARGAND_EDITOR_ACTION_REDO, true),
        ACT('z', ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT, ARGAND_EDITOR_ACTION_REDO, true),
        ACT(ARGAND_KEY_UP, 0, ARGAND_EDITOR_ACTION_HISTORY_OLDER, false),
        ACT(ARGAND_KEY_DOWN, 0, ARGAND_EDITOR_ACTION_HISTORY_NEWER, false),
    };
    static const ArgandEditorKeyMap map = {.bindings = bindings, .count = sizeof bindings / sizeof *bindings, .registers = NULL};
    return &map;
}

#undef MOVE
#undef ACT

const ArgandEditorBinding *argand_editor_match_key(const ArgandEditorKeyMap *map, ArgandKeyInput key)
{
    if (!map || key.state == ARGAND_KEY_RELEASE) return NULL;
    for (size_t i = 0; i < map->count; ++i) {
        const ArgandEditorBinding *binding = &map->bindings[i];
        if (binding->chord.key == key.key && binding->chord.modifiers == key.modifiers)
            return key.state != ARGAND_KEY_REPEAT || binding->repeat ? binding : NULL;
    }
    return NULL;
}

static ArgandResult run_binding(ArgandEditor *editor, const ArgandEditorBinding *binding, ArgandEditorRegisters *registers)
{
    switch (binding->action) {
        case ARGAND_EDITOR_ACTION_MOVE: return argand_editor_move(editor, binding->move, binding->extend);
        case ARGAND_EDITOR_ACTION_DELETE_PREVIOUS: return argand_editor_delete(editor, true);
        case ARGAND_EDITOR_ACTION_DELETE_NEXT: return argand_editor_delete(editor, false);
        case ARGAND_EDITOR_ACTION_NEWLINE: return argand_editor_replace_selection(editor, (ArgandByteView){"\n",1});
        case ARGAND_EDITOR_ACTION_UNDO: return argand_editor_undo(editor, NULL);
        case ARGAND_EDITOR_ACTION_REDO: return argand_editor_redo(editor, NULL);
        case ARGAND_EDITOR_ACTION_HISTORY_OLDER: return argand_editor_history_step(editor, true, NULL);
        case ARGAND_EDITOR_ACTION_HISTORY_NEWER: return argand_editor_history_step(editor, false, NULL);
        case ARGAND_EDITOR_ACTION_REGISTER_COPY:
        case ARGAND_EDITOR_ACTION_REGISTER_PASTE: return register_action(editor, binding, registers);
        case ARGAND_EDITOR_ACTION_DELETE_WORD_PREVIOUS: return argand_editor_delete_word(editor, true);
        case ARGAND_EDITOR_ACTION_DELETE_WORD_NEXT: return argand_editor_delete_word(editor, false);
    }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult argand_editor_input(ArgandEditor *editor, const ArgandEvent *event, const ArgandEditorKeyMap *map,
                          bool *handled)
{
    if (!editor || !handled) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_event_validate(event);
    if (result != ARGAND_RESULT_OK) return result;
    if (event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE) {
        result = argand_editor_replace_selection(editor, event->data.text);
        if (result == ARGAND_RESULT_OK) *handled = true;
        return result;
    }
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && map) {
        if (map->count && !map->bindings) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (map->count > SIZE_MAX / sizeof(*map->bindings)) return ARGAND_RESULT_OUT_OF_RANGE;
        const ArgandEditorBinding *binding = argand_editor_match_key(map, event->data.key);
        if (binding) {
            result = run_binding(editor, binding, map->registers);
            if (result == ARGAND_RESULT_OK) *handled = true;
            return result;
        }
    }
    *handled = false;
    return ARGAND_RESULT_OK;
}
