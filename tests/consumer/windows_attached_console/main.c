#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <argand/abi.h>
#include <argand/paint.h>
#include <argand/windows_host.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#if ARGAND_ABI_VERSION != 3
#error The attached-console fixture requires Argand ABI 3
#endif

enum StopReason {
    STOP_NONE, STOP_KEY, STOP_BREAK, STOP_CLOSE, STOP_TIMEOUT
};

typedef struct ConsoleState {
    ArgandTree *tree;
    ArgandNodeId node;
    unsigned astral, euro, mouse_down, mouse_move, wheel;
    bool quit_with_num_lock;
} ConsoleState;

static HANDLE stop_requested, cleanup_complete;
static volatile LONG stop_reason;

static void request_stop(enum StopReason reason)
{
    InterlockedCompareExchange(&stop_reason, (LONG)reason, STOP_NONE);
    SetEvent(stop_requested);
}

static BOOL WINAPI console_control(DWORD code)
{
    if (code == CTRL_BREAK_EVENT) {
        request_stop(STOP_BREAK);
        return TRUE;
    }
    if (code == CTRL_CLOSE_EVENT) {
        request_stop(STOP_CLOSE);
        WaitForSingleObject(cleanup_complete, 3500);
        return TRUE;
    }
    return FALSE;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){64, 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)state;
    const char line[] = "Argand console check | paste sample, click, Ctrl+Q to quit";
    const ArgandCellStyle ink = {{255, 255, 255, 255}, {0, 0, 0, 255}};
    for (uint32_t x = 0; x < size.columns && x < sizeof(line) - 1; ++x) {
        ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){(int32_t)x, 0},
                                                 (ArgandByteView){line + x, 1}, 1, ink);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    ConsoleState *fixture = state;
    (void)reply;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (input->kind) {
        case ARGAND_EVENT_TEXT:
            if (input->data.text.count == 4 &&
                memcmp(input->data.text.data, "\xf0\x9f\x92\xbb", 4) == 0) ++fixture->astral;
            if (input->data.text.count == 3 &&
                memcmp(input->data.text.data, "\xe2\x82\xac", 3) == 0) ++fixture->euro;
            break;
        case ARGAND_EVENT_POINTER_DOWN: ++fixture->mouse_down; break;
        case ARGAND_EVENT_POINTER_MOVE: ++fixture->mouse_move; break;
        case ARGAND_EVENT_WHEEL: ++fixture->wheel; break;
        default: break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult resized(void *context, ArgandCellSize size)
{
    ConsoleState *fixture = context;
    const ArgandCellSize actual = argand_frame_size(argand_tree_frame(fixture->tree));
    if (actual.columns != size.columns || actual.rows != size.rows) return ARGAND_RESULT_OUT_OF_RANGE;
    return argand_tree_set_focus(fixture->tree, fixture->node);
}

static ArgandResult reserved(void *context, const ArgandEvent *input, ArgandByteView text)
{
    ConsoleState *fixture = context;
    (void)text;
    if (input->data.key.state == ARGAND_KEY_PRESS) {
        fixture->quit_with_num_lock = (input->data.key.modifiers & ARGAND_MOD_NUM_LOCK) != 0;
        request_stop(STOP_KEY);
    }
    return ARGAND_RESULT_OK;
}

static enum StopReason parse_reason(const char *name)
{
    if (strcmp(name, "input") == 0 || strcmp(name, "scrollback") == 0) return STOP_KEY;
    if (strcmp(name, "break") == 0) return STOP_BREAK;
    if (strcmp(name, "close") == 0) return STOP_CLOSE;
    return STOP_NONE;
}

static ArgandResult mount_fixture(ConsoleState *fixture)
{
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event};
    ArgandResult result = argand_tree_create(NULL, &fixture->tree);
    if (result != ARGAND_RESULT_OK) return result;
    return argand_tree_mount(fixture->tree, (ArgandNodeId){0}, &ops, fixture,
                             (ArgandMountOptions){true, true, true}, &fixture->node);
}

static void write_version(FILE *stream, uint32_t runtime_abi)
{
    fprintf(stream, "source_commit=%s header_abi=%" PRIu32 " runtime_abi=%" PRIu32 "\n",
            ARGAND_FIXTURE_SOURCE_COMMIT, ARGAND_ABI_VERSION, runtime_abi);
}

int main(int argc, char **argv)
{
    const uint32_t runtime_abi = argand_abi_version();
    if (runtime_abi != ARGAND_ABI_VERSION) {
        fprintf(stderr, "Attached console requires ABI %" PRIu32 ", linked ABI is %" PRIu32 "\n",
                ARGAND_ABI_VERSION, runtime_abi);
        return 2;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        write_version(stdout, runtime_abi);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--check-component") == 0) {
        ConsoleState fixture = {0};
        ArgandResult result = mount_fixture(&fixture);
        if (result == ARGAND_RESULT_OK) result = argand_tree_publish(fixture.tree, (ArgandCellSize){80, 24});
        if (fixture.tree) argand_tree_destroy(fixture.tree);
        if (result != ARGAND_RESULT_OK) fprintf(stderr, "Console fixture setup failed (%d)\n", result);
        return result == ARGAND_RESULT_OK ? 0 : 1;
    }
    const enum StopReason expected = argc == 4 ? parse_reason(argv[3]) : STOP_NONE;
    if (expected == STOP_NONE ||
        (strcmp(argv[2], "main") != 0 && strcmp(argv[2], "alternate") != 0)) {
        fprintf(stderr, "Usage: attached_console --version\n"
                        "       attached_console REPORT {main|alternate} {input|scrollback|break|close}\n");
        return 2;
    }
    const bool alternate = strcmp(argv[2], "alternate") == 0;
    const bool input_case = strcmp(argv[3], "input") == 0;
    FILE *report = NULL;
    if (fopen_s(&report, argv[1], "wbx") != 0 || !report) {
        fprintf(stderr, "Cannot create a new report at %s\n", argv[1]);
        return 2;
    }
    const HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    const HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD old_in = 0, old_out = 0, final_in = 0, final_out = 0;
    CONSOLE_CURSOR_INFO old_cursor, final_cursor;
    CONSOLE_SCREEN_BUFFER_INFO old_screen, screen;
    ConsoleState fixture = {0};
    ArgandWindowsHost *host = NULL;
    ArgandWindowsTerminalReport probe = {0};
    unsigned frames = 0, viewport_shifts = 0;
    ArgandResult result = ARGAND_RESULT_INVALID_ARGUMENT, cleanup = ARGAND_RESULT_OK;
    bool modes_restored = false, handler_installed = false;
    bool alternate_restored = !alternate;
    WCHAR old_character = 0, final_character = 0;
    DWORD read = 0;

    stop_requested = CreateEventW(NULL, TRUE, FALSE, NULL);
    cleanup_complete = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (in == INVALID_HANDLE_VALUE || out == INVALID_HANDLE_VALUE || !stop_requested || !cleanup_complete ||
        !GetConsoleMode(in, &old_in) || !GetConsoleMode(out, &old_out) ||
        !GetConsoleCursorInfo(out, &old_cursor) || !GetConsoleScreenBufferInfo(out, &old_screen))
        goto finish;
    const COORD corner = {old_screen.srWindow.Left, old_screen.srWindow.Top};
    if (alternate &&
        (!ReadConsoleOutputCharacterW(out, &old_character, 1, corner, &read) || read != 1))
        goto finish;
    if (!SetConsoleCtrlHandler(console_control, TRUE)) goto finish;
    handler_installed = true;

    result = argand_windows_terminal_probe(in, out, &probe);
    if (result != ARGAND_RESULT_OK || !probe.host_available) goto finish;
    result = mount_fixture(&fixture);
    if (result != ARGAND_RESULT_OK) goto finish;
    const ArgandWindowsHostOptions options = {
        .input_handle = in, .output_handle = out, .capabilities = probe.capabilities,
        .matte = {0, 0, 0, 255}, .motion = ARGAND_MOTION_FULL, .hide_cursor = true,
        .alternate_screen = alternate, .after_resize = resized, .resize_context = &fixture,
        .reserved_key = reserved, .reserved_context = &fixture,
    };
    result = argand_windows_host_open(fixture.tree, 0, NULL, &options, &host);
    if (result != ARGAND_RESULT_OK) goto finish;
    const ArgandKeyChord chords[] = {
        {'q', ARGAND_MOD_CONTROL},
        {'q', ARGAND_MOD_CONTROL | ARGAND_MOD_NUM_LOCK},
        {'q', ARGAND_MOD_CONTROL | ARGAND_MOD_CAPS_LOCK},
        {'q', ARGAND_MOD_CONTROL | ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK},
    };
    const ArgandDispatchPolicy policy = {.reserved = chords, .reserved_count = sizeof(chords) / sizeof(*chords)};
    const ULONGLONG started = GetTickCount64();
    ULONGLONG next_paint = 1000;

    while (WaitForSingleObject(stop_requested, 10) == WAIT_TIMEOUT) {
        const ULONGLONG elapsed = GetTickCount64() - started;
        if (elapsed > 90000) {
            request_stop(STOP_TIMEOUT);
            break;
        }
        if (elapsed >= next_paint) {
            result = argand_tree_invalidate(fixture.tree, fixture.node, ARGAND_INVALIDATE_PAINT);
            if (result != ARGAND_RESULT_OK) break;
            next_paint = elapsed + 1000;
        }
        ArgandWindowsStep step;
        result = argand_windows_host_step(host, elapsed * 1000, &policy, &step);
        if (result != ARGAND_RESULT_OK) break;
        if (step.presented) {
            ++frames;
            if (!GetConsoleScreenBufferInfo(out, &screen)) {
                result = ARGAND_RESULT_INVALID_ARGUMENT;
                break;
            }
            if (!alternate && (screen.srWindow.Left != corner.X || screen.srWindow.Top != corner.Y))
                ++viewport_shifts;
        }
    }

    cleanup = argand_windows_host_close(host);
    modes_restored = GetConsoleMode(in, &final_in) && GetConsoleMode(out, &final_out) &&
        final_in == old_in && final_out == old_out && GetConsoleCursorInfo(out, &final_cursor) &&
        final_cursor.bVisible == old_cursor.bVisible && final_cursor.dwSize == old_cursor.dwSize;
    if (alternate) {
        alternate_restored = ReadConsoleOutputCharacterW(out, &final_character, 1, corner, &read) &&
            read == 1 && final_character == old_character &&
            GetConsoleScreenBufferInfo(out, &screen) &&
            screen.srWindow.Left == corner.X && screen.srWindow.Top == corner.Y;
    }

finish:
    if (host) argand_windows_host_destroy(host);
    if (fixture.tree) argand_tree_destroy(fixture.tree);
    const LONG observed = InterlockedCompareExchange(&stop_reason, STOP_NONE, STOP_NONE);
    const bool input_pass = !input_case || (fixture.astral == 1 && fixture.euro == 1 &&
        (!probe.capabilities.pointer || fixture.mouse_down > 0));
    const bool success = result == ARGAND_RESULT_OK && cleanup == ARGAND_RESULT_OK &&
        observed == (LONG)expected && frames >= 2 && viewport_shifts == 0 &&
        modes_restored && alternate_restored && input_pass;
    write_version(report, runtime_abi);
    fprintf(report,
        "scenario=%s screen=%s stop=%ld expected=%d result=%d cleanup=%d\n"
        "frames=%u viewport_shifts=%u modes_restored=%d alternate_restored=%d\n"
        "input_mode_before=%lu input_mode_after=%lu pointer_advertised=%d mouse_down=%u mouse_move=%u wheel=%u\n"
        "astral=%u euro=%u quit_with_num_lock=%d\nresult=%s\n",
        argv[3], argv[2], observed, expected, result, cleanup, frames, viewport_shifts,
        modes_restored, alternate_restored, (unsigned long)old_in, (unsigned long)final_in,
        probe.capabilities.pointer, fixture.mouse_down, fixture.mouse_move, fixture.wheel,
        fixture.astral, fixture.euro, fixture.quit_with_num_lock, success ? "pass" : "fail");
    const int report_result = fclose(report);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (handler_installed) SetEvent(cleanup_complete);
    /* Process termination owns the two events while the close callback may be waiting. */
    return success && report_result == 0 ? 0 : 1;
}
