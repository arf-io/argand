#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <argand/windows_host.h>

#include <argand/clipboard.h>

#include "allocator.h"
#include "component_internal.h"
#include "event_internal.h"
#include "input_internal.h"
#include "present_internal.h"

#include <limits.h>
#include <string.h>

#define BYTES(text) ((ArgandByteView){text, sizeof(text) - 1})

enum { INPUT_WORK_LIMIT = 128, VIRTUAL_KEY_COUNT = 256 };

typedef struct PendingKey {
    ArgandKeyInput input;
    char text[4];
    size_t text_count;
    unsigned count;
    bool text_only;
} PendingKey;

struct ArgandWindowsHost {
    ArgandAllocator allocator;
    ArgandTree *tree;
    ArgandWindowsHostOptions options;
    ArgandAnsiPresenter presenter;
    ArgandTimeUs time;
    ArgandCellSize size;
    SMALL_RECT window;
    DWORD prior_input_mode, prior_output_mode;
    CONSOLE_CURSOR_INFO prior_cursor;
    KEY_EVENT_RECORD high_surrogate[2];
    PendingKey pending_key;
    uint32_t keys[VIRTUAL_KEY_COUNT], pressed;
    int32_t wheel_x, wheel_y;
    bool open, busy, sized, input_changed, output_changed, alternate, cursor_changed;
    bool presentation_started;
};

ARGAND_DECLARE_ALIGNMENT(ArgandWindowsHost);
ARGAND_DECLARE_ALIGNMENT(WCHAR);

static volatile LONG owner;

static bool valid_handle(HANDLE handle)
{
    return handle && handle != INVALID_HANDLE_VALUE;
}

static bool input_console(HANDLE handle, DWORD *mode)
{
    DWORD count;
    return GetConsoleMode(handle, mode) && GetNumberOfConsoleInputEvents(handle, &count);
}

static bool output_console(HANDLE handle, DWORD *mode)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    return GetConsoleMode(handle, mode) && GetConsoleScreenBufferInfo(handle, &info);
}

ArgandResult argand_windows_terminal_probe(void *input_handle, void *output_handle,
                                           ArgandWindowsTerminalReport *out)
{
    if (!out || !valid_handle(output_handle) || (input_handle && !valid_handle(input_handle)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    DWORD input_mode, output_mode;
    const bool input = input_handle && input_console(input_handle, &input_mode);
    const bool output = output_console(output_handle, &output_mode);
    const bool pointer = input && output && (input_mode & ENABLE_EXTENDED_FLAGS);
    /* Windows Terminal shows all four marks. The older console window is only sure of bold and underlined. */
    const uint32_t letters = !output ? 0 : GetEnvironmentVariableW(L"WT_SESSION", NULL, 0) ? ARGAND_LETTERS_ALL : ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE;
    *out = (ArgandWindowsTerminalReport){
        .capabilities = {.color = ARGAND_COLOR_MONO, .interactive = output, .utf8 = output, .letters = letters,
                         .pointer = pointer, .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}},
        .input_console = input, .output_console = output, .host_available = input && output,
    };
    return ARGAND_RESULT_OK;
}

static ArgandResult write_console(void *context, ArgandByteView bytes)
{
    const ArgandWindowsHost *host = context;
    if (!bytes.count) return ARGAND_RESULT_OK;
    if (bytes.count > INT_MAX || bytes.count > SIZE_MAX / sizeof(WCHAR))
        return ARGAND_RESULT_OUT_OF_RANGE;
    WCHAR local[128];
    const size_t storage = bytes.count * sizeof(WCHAR);
    WCHAR *wide = storage <= sizeof(local) ? local :
        argand_allocate(&host->allocator, storage, ARGAND_ALIGNMENT(WCHAR));
    if (!wide) return ARGAND_RESULT_ALLOCATION_FAILED;
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data,
                                          (int)bytes.count, wide, (int)bytes.count);
    ArgandResult result = count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
    for (DWORD offset = 0; offset < (DWORD)count;) {
        DWORD written = 0;
        if (!WriteConsoleW(host->options.output_handle, wide + offset, (DWORD)count - offset,
                           &written, NULL) || !written || written > (DWORD)count - offset) {
            result = ARGAND_RESULT_TRANSPORT_FAILED;
            break;
        }
        offset += written;
    }
    if (wide != local) argand_release(&host->allocator, wide, storage, ARGAND_ALIGNMENT(WCHAR));
    return result;
}

static ArgandResult start_console(ArgandWindowsHost *host)
{
    const ArgandWindowsHostOptions *options = &host->options;
    const DWORD output = (host->prior_output_mode | ENABLE_PROCESSED_OUTPUT |
                          ENABLE_VIRTUAL_TERMINAL_PROCESSING) & ~ENABLE_WRAP_AT_EOL_OUTPUT;
    if (output != host->prior_output_mode) {
        host->output_changed = true;
        if (!SetConsoleMode(options->output_handle, output)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    }
    DWORD input = host->prior_input_mode & ~(ENABLE_PROCESSED_INPUT | ENABLE_LINE_INPUT |
            ENABLE_ECHO_INPUT | ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_MOUSE_INPUT);
    input |= ENABLE_WINDOW_INPUT;
    if (options->capabilities.pointer) {
        input |= ENABLE_MOUSE_INPUT;
        /* Conhost hides the private settings if extended flags were never enabled. */
        if (input & ENABLE_EXTENDED_FLAGS) input &= ~ENABLE_QUICK_EDIT_MODE;
    }
    if (input != host->prior_input_mode) {
        host->input_changed = true;
        if (!SetConsoleMode(options->input_handle, input)) return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (options->alternate_screen) {
        host->alternate = true;
        const ArgandResult result = write_console(host, BYTES("\x1b[?1049h"));
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (options->hide_cursor) {
        host->cursor_changed = true;
        return write_console(host, BYTES("\x1b[?25l"));
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult restore_console(ArgandWindowsHost *host)
{
    ArgandResult result = ARGAND_RESULT_OK;
    if (host->presentation_started && write_console(host, BYTES("\x1b[0m")) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    /* A frame that broke off may have left a link open. */
    if (host->presentation_started && host->options.capabilities.links && write_console(host, BYTES("\x1b]8;;\x1b\\")) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    if (host->alternate && write_console(host, BYTES("\x1b[?1049l")) != ARGAND_RESULT_OK)
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    if (host->cursor_changed && !SetConsoleCursorInfo(host->options.output_handle, &host->prior_cursor))
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    if (host->input_changed && !SetConsoleMode(host->options.input_handle, host->prior_input_mode))
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    if (host->output_changed && !SetConsoleMode(host->options.output_handle, host->prior_output_mode))
        result = ARGAND_RESULT_TRANSPORT_FAILED;
    return result;
}

ArgandResult argand_windows_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *provided,
                                      const ArgandWindowsHostOptions *options, ArgandWindowsHost **out)
{
    ArgandAllocator allocator;
    if (!tree || !out || !options || !argand_allocator_get(provided, &allocator) ||
        !valid_handle(options->input_handle) || !valid_handle(options->output_handle) ||
        (options->motion != ARGAND_MOTION_FULL && options->motion != ARGAND_MOTION_REDUCED) ||
        !argand_ansi_capabilities_valid(options->capabilities, options->palette))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!options->capabilities.interactive || options->capabilities.bracketed_paste)
        return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (InterlockedCompareExchange(&owner, 1, 0)) return ARGAND_RESULT_WRONG_PHASE;

    DWORD input, output;
    CONSOLE_CURSOR_INFO cursor = {0};
    ArgandResult result = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (input_console(options->input_handle, &input) && output_console(options->output_handle, &output) &&
        (!options->hide_cursor || GetConsoleCursorInfo(options->output_handle, &cursor))) {
        ArgandWindowsHost *host = argand_allocate(&allocator, sizeof(*host), ARGAND_ALIGNMENT(ArgandWindowsHost));
        result = ARGAND_RESULT_ALLOCATION_FAILED;
        if (host) {
            *host = (ArgandWindowsHost){.allocator = allocator, .tree = tree, .options = *options,
                .time = now, .prior_input_mode = input, .prior_output_mode = output, .prior_cursor = cursor};
            host->presenter = (ArgandAnsiPresenter){options->capabilities, options->matte, options->palette,
                                               write_console, host};
            const ArgandTerminalColors colors = argand_presenter_colors(&host->presenter);
            result = argand_tree_set_terminal_colors(tree, &colors);
            if (result == ARGAND_RESULT_OK) result = start_console(host);
            /* Last, so that what fails after it has nothing to take back. */
            if (result == ARGAND_RESULT_OK && options->key_release) result = argand_tree_set_key_releases(tree, true);
            if (result == ARGAND_RESULT_OK) {
                host->open = true;
                *out = host;
                return ARGAND_RESULT_OK;
            }
            if (restore_console(host) != ARGAND_RESULT_OK) result = ARGAND_RESULT_TRANSPORT_FAILED;
            argand_release(&allocator, host, sizeof(*host), ARGAND_ALIGNMENT(ArgandWindowsHost));
        }
    }
    InterlockedExchange(&owner, 0);
    return result;
}

/* Copied text goes to the console's terminal, which does not say what it does with it. */
static ArgandResult share_copied(ArgandWindowsHost *host, ArgandWindowsStep *step)
{
    ArgandCopyStatus status;
    if (!host->options.capabilities.clipboard) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_clipboard_to_terminal(argand_tree_copied(host->tree), 0, write_console, host, &status);
    if (result == ARGAND_RESULT_OK) step->copied = status == ARGAND_COPY_SENT ? ARGAND_COPY_UNSURE : status;
    return result;
}

static ArgandResult dispatch_one(ArgandWindowsHost *host, const ArgandEvent *event, ArgandByteView text,
                                 const ArgandDispatchPolicy *policy, ArgandWindowsStep *step)
{
    ArgandDispatchResult delivery;
    ArgandResult result = argand_tree_dispatch(host->tree, event, text, policy, &delivery);
    if (result != ARGAND_RESULT_OK) return result;
    ++step->input_events;
    if (delivery.copied && (result = share_copied(host, step)) != ARGAND_RESULT_OK) return result;
    if (delivery.reserved && host->options.reserved_key) {
        result = host->options.reserved_key(host->options.reserved_context, event, text);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (host->options.after_input) result = host->options.after_input(host->options.input_context, &delivery);
    if (result != ARGAND_RESULT_OK || !host->options.capabilities.clipboard) return result;
    /* A paste key nothing used pastes what this program copied. */
    ArgandEventKind wanted;
    const ArgandEvent paste = {.kind = ARGAND_EVENT_PASTE, .at = event->at, .data.text = argand_tree_copied(host->tree)};
    if (event->kind != ARGAND_EVENT_KEY || delivery.consumed || delivery.reserved || !paste.data.text.count ||
        !argand_clipboard_key(&event->data.key, &wanted) || wanted != ARGAND_EVENT_PASTE) return ARGAND_RESULT_OK;
    return dispatch_one(host, &paste, (ArgandByteView){0}, policy, step);
}

/* An event, and the key it pressed on the screen, as if it had been typed. */
static ArgandResult dispatch(ArgandWindowsHost *host, const ArgandEvent *event, ArgandByteView text,
                             const ArgandDispatchPolicy *policy, ArgandWindowsStep *step)
{
    const ArgandResult result = dispatch_one(host, event, text, policy, step);
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    if (result != ARGAND_RESULT_OK || !argand_tree_take_pressed_key(host->tree, &key.data.key, &text)) return result;
    return dispatch(host, &key, text, policy, step);
}

static ArgandResult cancel(ArgandWindowsHost *host, ArgandCancelReason reason)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_HOST_CANCEL, .at = host->time, .data.reason = reason};
    ArgandDispatchResult delivery;
    return argand_tree_dispatch(host->tree, &event, (ArgandByteView){0}, NULL, &delivery);
}

static ArgandResult close_host(ArgandWindowsHost *host)
{
    host->open = false;
    const ArgandResult restored = restore_console(host);
    const ArgandResult canceled = cancel(host, ARGAND_CANCEL_HOST);
    if (host->options.key_release) (void)argand_tree_set_key_releases(host->tree, false);
    InterlockedExchange(&owner, 0);
    return restored != ARGAND_RESULT_OK ? restored : canceled;
}

ArgandResult argand_windows_host_close(ArgandWindowsHost *host)
{
    if (!host) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (!host->open) return ARGAND_RESULT_OK;
    host->busy = true;
    const ArgandResult result = close_host(host);
    host->busy = false;
    return result;
}

void argand_windows_host_destroy(ArgandWindowsHost *host)
{
    if (!host || host->busy) return;
    (void)argand_windows_host_close(host);
    const ArgandAllocator allocator = host->allocator;
    argand_release(&allocator, host, sizeof(*host), ARGAND_ALIGNMENT(ArgandWindowsHost));
}

static ArgandResult resize_console(ArgandWindowsHost *host, ArgandWindowsStep *step)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(host->options.output_handle, &info))
        return ARGAND_RESULT_TRANSPORT_FAILED;
    host->window = info.srWindow;
    const int columns = info.srWindow.Right - info.srWindow.Left + 1;
    const int rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    if (columns <= 0 || rows <= 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    const ArgandCellSize size = {(uint32_t)columns, (uint32_t)rows};
    if (host->sized && size.columns == host->size.columns && size.rows == host->size.rows)
        return ARGAND_RESULT_OK;
    ArgandResult result = argand_tree_publish(host->tree, size);
    if (result != ARGAND_RESULT_OK) return result;
    host->sized = true;
    host->size = step->size = size;
    step->resized = true;
    const ArgandEvent event = {.kind = ARGAND_EVENT_RESIZE, .at = host->time, .data.resize = size};
    ArgandDispatchResult delivery;
    result = argand_tree_dispatch(host->tree, &event, (ArgandByteView){0}, NULL, &delivery);
    if (result == ARGAND_RESULT_OK && host->options.after_resize)
        result = host->options.after_resize(host->options.resize_context, size);
    return result;
}

static uint32_t modifiers(DWORD state)
{
    uint32_t result = 0;
    if (state & SHIFT_PRESSED) result |= ARGAND_MOD_SHIFT;
    if (state & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) result |= ARGAND_MOD_ALT;
    if (state & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) result |= ARGAND_MOD_CONTROL;
    if (state & CAPSLOCK_ON) result |= ARGAND_MOD_CAPS_LOCK;
    if (state & NUMLOCK_ON) result |= ARGAND_MOD_NUM_LOCK;
    return result;
}

static uint32_t named_key(WORD code)
{
    switch (code) {
        case VK_ESCAPE: return ARGAND_KEY_ESCAPE;
        case VK_RETURN: return ARGAND_KEY_ENTER;
        case VK_TAB: return ARGAND_KEY_TAB;
        case VK_BACK: return ARGAND_KEY_BACKSPACE;
        case VK_INSERT: return ARGAND_KEY_INSERT;
        case VK_DELETE: return ARGAND_KEY_DELETE;
        case VK_HOME: return ARGAND_KEY_HOME;
        case VK_END: return ARGAND_KEY_END;
        case VK_PRIOR: return ARGAND_KEY_PAGE_UP;
        case VK_NEXT: return ARGAND_KEY_PAGE_DOWN;
        case VK_UP: return ARGAND_KEY_UP;
        case VK_DOWN: return ARGAND_KEY_DOWN;
        case VK_LEFT: return ARGAND_KEY_LEFT;
        case VK_RIGHT: return ARGAND_KEY_RIGHT;
        default: return code >= VK_F1 && code <= VK_F12 ? ARGAND_KEY_F1 + (code - VK_F1) : 0;
    }
}

static unsigned key_utf16(ArgandWindowsHost *host, const KEY_EVENT_RECORD *record, WCHAR text[2])
{
    /* Console text injection can interleave a key release after each UTF-16 unit. */
    KEY_EVENT_RECORD *pending = &host->high_surrogate[record->bKeyDown != FALSE];
    const KEY_EVENT_RECORD high = *pending;
    /* Conhost can type Alt+numpad digits between the two Alt releases of
       a pasted surrogate pair. Those digits carry no UTF-16 unit. */
    if (high.wVirtualKeyCode == VK_MENU && !record->bKeyDown &&
        record->wVirtualKeyCode >= VK_NUMPAD0 && record->wVirtualKeyCode <= VK_NUMPAD9 &&
        (record->dwControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) &&
        !record->uChar.UnicodeChar) {
        text[0] = 0;
        return 1;
    }
    *pending = (KEY_EVENT_RECORD){0};
    const WCHAR code = record->uChar.UnicodeChar;
    if (code >= 0xd800 && code <= 0xdbff) {
        *pending = *record;
        return 0;
    }
    if (code >= 0xdc00 && code <= 0xdfff) {
        if (!high.uChar.UnicodeChar || high.wVirtualKeyCode != record->wVirtualKeyCode ||
            high.wVirtualScanCode != record->wVirtualScanCode ||
            high.wRepeatCount != record->wRepeatCount ||
            high.dwControlKeyState != record->dwControlKeyState) return 0;
        text[0] = high.uChar.UnicodeChar;
        text[1] = code;
        return 2;
    }
    text[0] = code;
    return 1;
}

/* The arrows and the keys above them share their numbers with the number pad, which is the one that is not marked. */
static uint32_t place_of(const KEY_EVENT_RECORD *record)
{
    if (!(record->dwControlKeyState & ENHANCED_KEY)) return argand_key_place_scan(record->wVirtualScanCode);
    const uint32_t key = named_key(record->wVirtualKeyCode);
    return key == ARGAND_KEY_ENTER ? 0 : key;
}

static void queue_key(ArgandWindowsHost *host, const KEY_EVENT_RECORD *record)
{
    WCHAR text[2] = {0};
    const unsigned length = key_utf16(host, record, text);
    if (!length) return;
    const uint32_t scalar = length == 2 ?
        0x10000u + ((uint32_t)text[0] - 0xd800u) * 0x400u + ((uint32_t)text[1] - 0xdc00u) : text[0];
    const WORD code = record->wVirtualKeyCode;
    const bool down = record->bKeyDown != FALSE;
    const uint32_t mods = modifiers(record->dwControlKeyState);
    const bool printable = argand_input_printable(scalar);
    PendingKey *pending = &host->pending_key;

    /* A console Alt-numpad sequence commits its character on Alt release. */
    if (!down && code == VK_MENU && printable) {
        *pending = (PendingKey){.count = 1, .text_only = true};
        pending->text_count = (size_t)WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            text, (int)length, pending->text, sizeof pending->text, NULL, NULL);
        if (!pending->text_count) pending->count = 0;
        return;
    }

    const uint32_t previous = code && code < VIRTUAL_KEY_COUNT ? host->keys[code] : 0;
    uint32_t key = named_key(code);
    if (!key && printable) key = scalar;
    if (!key && (mods & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT)) && code >= 'A' && code <= 'Z')
        key = 'a' + (code - 'A');
    if (previous && (!down || code != VK_PACKET)) key = previous;
    if (!key) return;
    if (code && code < VIRTUAL_KEY_COUNT) host->keys[code] = down ? key : 0;
    *pending = (PendingKey){
        .input = {key, mods, !down ? ARGAND_KEY_RELEASE : previous == key ? ARGAND_KEY_REPEAT : ARGAND_KEY_PRESS,
                  place_of(record)},
        .count = down && record->wRepeatCount ? record->wRepeatCount : 1,
    };
    const DWORD raw = record->dwControlKeyState;
    const DWORD chords = raw & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED | LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED);
    /* AltGr is reported as right Alt with left Control by the console. */
    if (down && printable && (!chords || chords == (RIGHT_ALT_PRESSED | LEFT_CTRL_PRESSED))) {
        const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                              text, (int)length, pending->text, sizeof pending->text, NULL, NULL);
        pending->text_count = (size_t)count;
    }
}

static ArgandResult dispatch_key(ArgandWindowsHost *host, const ArgandDispatchPolicy *policy, ArgandWindowsStep *step)
{
    PendingKey *key = &host->pending_key;
    const ArgandByteView text = {key->text, key->text_count};
    --key->count;
    if (key->text_only) {
        const ArgandEvent event = {.kind = ARGAND_EVENT_TEXT, .at = host->time, .data.text = text};
        return dispatch(host, &event, (ArgandByteView){0}, policy, step);
    }
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = host->time, .data.key = key->input};
    key->input.state = ARGAND_KEY_REPEAT;
    return dispatch(host, &event, text, policy, step);
}

static uint32_t buttons(DWORD state)
{
    uint32_t result = 0;
    if (state & FROM_LEFT_1ST_BUTTON_PRESSED) result |= ARGAND_BUTTON_PRIMARY;
    if (state & FROM_LEFT_2ND_BUTTON_PRESSED) result |= ARGAND_BUTTON_MIDDLE;
    if (state & RIGHTMOST_BUTTON_PRESSED) result |= ARGAND_BUTTON_SECONDARY;
    if (state & FROM_LEFT_3RD_BUTTON_PRESSED) result |= ARGAND_BUTTON_8;
    if (state & FROM_LEFT_4TH_BUTTON_PRESSED) result |= ARGAND_BUTTON_9;
    return result;
}

static ArgandResult mouse(ArgandWindowsHost *host, const MOUSE_EVENT_RECORD *record,
                          const ArgandDispatchPolicy *policy, ArgandWindowsStep *step)
{
    const ArgandCellPoint point = {record->dwMousePosition.X - host->window.Left,
                                   record->dwMousePosition.Y - host->window.Top};
    const uint32_t mods = modifiers(record->dwControlKeyState);
    const uint32_t pressed = buttons(record->dwButtonState);
    uint32_t changed = host->pressed ^ pressed;
    while (changed) {
        const uint32_t button = changed & (0u - changed);
        host->pressed ^= button;
        changed ^= button;
        const ArgandEventKind kind = (pressed & button) ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP;
        const ArgandEvent event = {.kind = kind, .at = host->time,
                                   .data.pointer = {.id = 1, .position = point, .button = button, .pressed = host->pressed,
                                                    .has_position = true, .modifiers = mods}};
        const ArgandResult result = dispatch(host, &event, (ArgandByteView){0}, policy, step);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (record->dwEventFlags == MOUSE_MOVED) {
        const ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_MOVE, .at = host->time,
                                   .data.pointer = {.id = 1, .position = point, .pressed = pressed, .has_position = true, .modifiers = mods}};
        return dispatch(host, &event, (ArgandByteView){0}, policy, step);
    }
    if (record->dwEventFlags == MOUSE_WHEELED || record->dwEventFlags == MOUSE_HWHEELED) {
        const bool horizontal = record->dwEventFlags == MOUSE_HWHEELED;
        int32_t *residue = horizontal ? &host->wheel_x : &host->wheel_y;
        const int32_t delta = (SHORT)HIWORD(record->dwButtonState);
        *residue += horizontal ? delta : -delta;
        const int32_t steps = *residue / WHEEL_DELTA;
        *residue %= WHEEL_DELTA;
        if (steps) {
            const ArgandEvent event = {.kind = ARGAND_EVENT_WHEEL, .at = host->time,
                .data.wheel = {.position = point, .dx = horizontal ? steps : 0, .dy = horizontal ? 0 : steps, .modifiers = mods}};
            return dispatch(host, &event, (ArgandByteView){0}, policy, step);
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_console(ArgandWindowsHost *host, const ArgandDispatchPolicy *policy, ArgandWindowsStep *step)
{
    for (unsigned work = 0; work < INPUT_WORK_LIMIT; ++work) {
        ArgandResult result = ARGAND_RESULT_OK;
        if (host->pending_key.count) {
            result = dispatch_key(host, policy, step);
        } else {
            DWORD available;
            const HANDLE handle = host->options.input_handle;
            if (!GetNumberOfConsoleInputEvents(handle, &available)) return ARGAND_RESULT_TRANSPORT_FAILED;
            if (!available) return ARGAND_RESULT_OK;
            INPUT_RECORD record;
            DWORD count;
            if (!ReadConsoleInputW(handle, &record, 1, &count) || count != 1)
                return ARGAND_RESULT_TRANSPORT_FAILED;
            if (record.EventType == KEY_EVENT) {
                queue_key(host, &record.Event.KeyEvent);
            } else if (record.EventType == MOUSE_EVENT && host->options.capabilities.pointer) {
                result = mouse(host, &record.Event.MouseEvent, policy, step);
            } else if (record.EventType == FOCUS_EVENT && !record.Event.FocusEvent.bSetFocus) {
                memset(host->keys, 0, sizeof(host->keys));
                memset(host->high_surrogate, 0, sizeof(host->high_surrogate));
                host->pressed = 0;
                host->wheel_x = host->wheel_y = 0;
                const ArgandEvent event = {.kind = ARGAND_EVENT_HOST_CANCEL, .at = host->time,
                                           .data.reason = ARGAND_CANCEL_FOCUS_LOSS};
                result = dispatch(host, &event, (ArgandByteView){0}, policy, step);
            }
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult drive(ArgandWindowsHost *host, const ArgandDispatchPolicy *given, ArgandWindowsStep *step)
{
    ArgandDispatchPolicy own = given ? *given : (ArgandDispatchPolicy){0};
    own.clipboard = own.clipboard || host->options.capabilities.clipboard;
    const ArgandDispatchPolicy *policy = given || own.clipboard ? &own : NULL;
    ArgandResult result = argand_tree_tick(host->tree, host->time, host->options.motion);
    if (result == ARGAND_RESULT_OK) result = resize_console(host, step);
    if (result == ARGAND_RESULT_OK) result = read_console(host, policy, step);
    /* Copied by the program, outside a dispatch. */
    if (result == ARGAND_RESULT_OK && argand_tree_take_copied(host->tree)) result = share_copied(host, step);
    if (result != ARGAND_RESULT_OK) return result;
    const bool dirty = argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE;
    if (dirty) {
        result = argand_tree_publish(host->tree, host->size);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!dirty && !step->resized) return ARGAND_RESULT_OK;
    host->presentation_started = true;
    result = argand_ansi_present_in_place(&host->presenter, argand_tree_frame(host->tree));
    step->presented = result == ARGAND_RESULT_OK;
    return result;
}

ArgandResult argand_windows_host_step(ArgandWindowsHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy,
                                      ArgandWindowsStep *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (now < host->time) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result = argand_key_policy_check(policy, NULL, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    host->busy = true;
    host->time = now;
    ArgandWindowsStep step = {.size = host->size};
    result = drive(host, policy, &step);
    if (result != ARGAND_RESULT_OK) step.cleanup_result = close_host(host);
    host->busy = false;
    *out = step;
    return result;
}
