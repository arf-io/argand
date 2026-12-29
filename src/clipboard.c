#include "clipboard_internal.h"

#include "allocator.h"
#include "controls_internal.h"
#include "editor_internal.h"
#include "event_internal.h"
#include "focus_internal.h"
#include "text_internal.h"

#include <argand/text.h>

#include <string.h>

#define BYTES(s) ((ArgandByteView){s, sizeof(s) - 1})

bool argand_clipboard_key(const ArgandKeyInput *key, ArgandEventKind *out)
{
    if (!key || !out || key->state == ARGAND_KEY_RELEASE) return false;
    const uint32_t held = key->modifiers & ~(uint32_t)(ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK);
    const uint32_t code = key->key >= 'A' && key->key <= 'Z' ? key->key - 'A' + 'a' : key->key;
    const bool plain = held == ARGAND_MOD_CONTROL || held == ARGAND_MOD_SUPER;
    const bool letter = plain || held == (ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT);
    if ((code == 'c' && letter) || (code == ARGAND_KEY_INSERT && held == ARGAND_MOD_CONTROL)) *out = ARGAND_EVENT_COPY;
    else if ((code == 'x' && letter) || (code == ARGAND_KEY_DELETE && held == ARGAND_MOD_SHIFT)) *out = ARGAND_EVENT_CUT;
    else if ((code == 'v' && letter) || (code == ARGAND_KEY_INSERT && held == ARGAND_MOD_SHIFT)) *out = ARGAND_EVENT_PASTE;
    else if (code == 'a' && plain) *out = ARGAND_EVENT_SELECT_ALL;
    else return false;
    return true;
}

/* ---- The tree's copied text ----------------------------------------------- */

static ArgandResult own_text(const ArgandTree *tree, ArgandByteView text, char **out)
{
    if (!text.count || !text.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult valid = argand_utf8_validate(text,NULL);
    if (valid != ARGAND_RESULT_OK) return valid;
    *out = argand_allocate(&tree->allocator,text.count,1);
    if (!*out) return ARGAND_RESULT_ALLOCATION_FAILED;
    memcpy(*out,text.data,text.count);
    return ARGAND_RESULT_OK;
}

/* The tree takes text, which it releases. */
static void take_text(ArgandTree *tree, char *text, size_t bytes)
{
    /* The event being routed may be a paste of the text this replaces: that one stays until the dispatch ends. */
    if (tree->busy && !tree->retired) {
        tree->retired = tree->copied;
        tree->retired_bytes = tree->copied_bytes;
    } else argand_release(&tree->allocator,tree->copied,tree->copied_bytes,1);
    tree->copied = text;
    tree->copied_bytes = bytes;
    tree->copied_now = true;
}

ArgandResult argand_event_copy(ArgandEventContext *context, ArgandByteView text)
{
    const ArgandResult ready = argand_event_output_ready(context);
    if (ready != ARGAND_RESULT_OK) return ready;
    char *copy;
    const ArgandResult result = own_text(context->tree,text,&copy);
    if (result != ARGAND_RESULT_OK) return context->failure = result;
    argand_release(&context->tree->allocator,context->copy,context->copy_bytes,1);
    context->copy = copy;
    context->copy_bytes = text.count;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_copy(ArgandTree *tree, ArgandByteView text)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    char *copy;
    const ArgandResult result = own_text(tree,text,&copy);
    if (result == ARGAND_RESULT_OK) take_text(tree,copy,text.count);
    return result;
}

bool argand_tree_takes_text(ArgandTree *tree)
{
    if (!tree) return false;
    const ArgandEvent empty = {.kind = ARGAND_EVENT_PASTE, .at = tree->watermark};
    const ArgandDispatchPolicy policy = {.clipboard = true};
    const bool copied = tree->copied_now;    /* Text the program copied is the next real dispatch's to report. */
    ArgandDispatchResult out = {0};
    const bool takes = argand_tree_dispatch(tree,&empty,(ArgandByteView){0},&policy,&out) == ARGAND_RESULT_OK && out.consumed;
    tree->copied_now = tree->copied_now || copied;
    return takes;
}

bool argand_tree_take_copied(ArgandTree *tree)
{
    const bool copied = tree->copied_now;
    tree->copied_now = false;
    return copied;
}

void argand_component_end_copy(ArgandEventContext *context, bool commit)
{
    if (context->presses && commit) argand_focus_press_key(context->tree,context->press);
    context->presses = false;
    if (!context->copy) return;
    if (commit) take_text(context->tree,context->copy,context->copy_bytes);
    else argand_release(&context->tree->allocator,context->copy,context->copy_bytes,1);
    context->copy = NULL;
    context->copy_bytes = 0;
}

void argand_tree_release_retired(ArgandTree *tree)
{
    argand_release(&tree->allocator,tree->retired,tree->retired_bytes,1);
    tree->retired = NULL;
    tree->retired_bytes = 0;
}

void argand_tree_release_copied(ArgandTree *tree)
{
    argand_tree_release_retired(tree);
    argand_release(&tree->allocator,tree->copied,tree->copied_bytes,1);
    tree->copied = NULL;
    tree->copied_bytes = 0;
}

ArgandByteView argand_tree_copied(const ArgandTree *tree)
{
    return tree ? (ArgandByteView){tree->copied,tree->copied_bytes} : (ArgandByteView){0};
}

bool argand_event_clipboard(const ArgandEventContext *context) { return context->tree->clipboard; }

/* ---- Documents ------------------------------------------------------------ */

ArgandResult argand_clipboard_edit(ArgandEventContext *context, ArgandEditor *editor, ArgandModalEditor *modal,
                                   const ArgandEvent *event, ArgandEventReply *reply, ArgandClipboardEdit *out)
{
    *out = (ArgandClipboardEdit){0};
    ArgandResult result = ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_SELECT_ALL) {
        const size_t end = argand_text_bytes(argand_editor_text(editor)).count;
        if (!end) return ARGAND_RESULT_OK;
        result = argand_editor_set_selection(editor,(ArgandEditorSelection){.anchor={.offset=0,.affinity=ARGAND_CARET_LEADING},
                                                                           .active={.offset=end,.affinity=ARGAND_CARET_TRAILING}});
    } else if (event->kind == ARGAND_EVENT_COPY || event->kind == ARGAND_EVENT_CUT) {
        const ArgandByteView text = argand_editor_selected_text(editor);
        const bool cut = event->kind == ARGAND_EVENT_CUT;
        if (!text.count || (cut && argand_editor_is_read_only(editor))) return ARGAND_RESULT_OK;
        /* A private document answers, so that the key does nothing else, and gives no text. */
        if (!argand_editor_private(editor)) {
            result = argand_event_copy(context,text);
            if (result == ARGAND_RESULT_OK && cut) result = argand_control_emit(context,ARGAND_CONTROL_EDITOR_CHANGED,0);
            if (result == ARGAND_RESULT_OK && cut)
                result = modal ? argand_modal_editor_delete_selected(modal) : argand_editor_delete(editor,false);
            out->changed = cut;
        }
    } else return ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK) return result;
    out->handled = true;
    reply->consume = true;
    reply->invalidate = out->changed ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static bool is_control(uint32_t scalar) { return scalar < 0x20 || (scalar >= 0x7f && scalar < 0xa0); }

static bool clean_already(ArgandByteView text, bool single_line)
{
    for (size_t at = 0; at < text.count;) {
        uint32_t scalar;
        if (argand_utf8_decode(text,&at,&scalar) != ARGAND_RESULT_OK) return false;
        const bool keep = scalar == '\t' || (scalar == '\n' && !single_line);
        if (!keep && (is_control(scalar) || (single_line && argand_text_hard_break(scalar)))) return false;
    }
    return true;
}

ArgandResult argand_clipboard_clean(const ArgandAllocator *allocator, bool single_line, ArgandByteView text,
                                    ArgandByteView *out, char **owned)
{
    *owned = NULL;
    *out = text;
    if (clean_already(text,single_line)) return ARGAND_RESULT_OK;
    char *bytes = argand_allocate(allocator,text.count,1);
    if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t count = 0, kept = 0;    /* kept: the length up to the last thing that is not a break. */
    for (size_t at = 0; at < text.count;) {
        const size_t begin = at;
        uint32_t scalar;
        const ArgandResult result = argand_utf8_decode(text,&at,&scalar);
        if (result != ARGAND_RESULT_OK) {
            argand_release(allocator,bytes,text.count,1);
            return result;
        }
        if (argand_text_hard_break(scalar) && (is_control(scalar) || single_line)) {
            if (scalar == '\r' && at < text.count && text.data[at] == '\n') ++at;
            bytes[count++] = single_line ? ' ' : '\n';
        } else if (scalar == '\t' || !is_control(scalar)) {
            memcpy(bytes + count,text.data + begin,at - begin);
            count += at - begin;
            kept = count;
        }
    }
    *owned = bytes;
    *out = (ArgandByteView){bytes,single_line ? kept : count};
    return ARGAND_RESULT_OK;
}

/* ---- Terminals ------------------------------------------------------------ */

ArgandResult argand_clipboard_to_terminal(ArgandByteView text, size_t limit, ArgandOutputWrite write, void *context,
                                          ArgandCopyStatus *out)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!write || !out || (text.count && !text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (text.count > (limit ? limit : ARGAND_CLIPBOARD_TERMINAL_BYTES)) {
        *out = ARGAND_COPY_TOO_LONG;
        return ARGAND_RESULT_OK;
    }
    if (!text.count) {
        *out = ARGAND_COPY_NONE;
        return ARGAND_RESULT_OK;
    }
    char chunk[1024];
    ArgandResult result = write(context,BYTES("\x1b]52;c;"));
    size_t count = 0;
    for (size_t at = 0; at < text.count && result == ARGAND_RESULT_OK; at += 3) {
        const size_t left = text.count - at;
        const uint32_t word = (uint32_t)(unsigned char)text.data[at] << 16 |
            (left > 1 ? (uint32_t)(unsigned char)text.data[at + 1] << 8 : 0) | (left > 2 ? (unsigned char)text.data[at + 2] : 0);
        chunk[count++] = digits[word >> 18];
        chunk[count++] = digits[word >> 12 & 63];
        chunk[count++] = left > 1 ? digits[word >> 6 & 63] : '=';
        chunk[count++] = left > 2 ? digits[word & 63] : '=';
        if (count == sizeof chunk || left <= 3) {
            result = write(context,(ArgandByteView){chunk,count});
            count = 0;
        }
    }
    if (result == ARGAND_RESULT_OK) result = write(context,BYTES("\a"));
    if (result == ARGAND_RESULT_OK) *out = ARGAND_COPY_SENT;
    return result;
}
