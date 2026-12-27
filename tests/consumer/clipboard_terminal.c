/* One prompt in a terminal, for clipboard_terminal.py to drive. Ctrl+C that
 * nothing used ends it, as it ends most terminal programs, and then it prints
 * the document and what it was told about its copies. "private" keeps the
 * document from the clipboard; "reserved" keeps Ctrl+C for the program;
 * "unasked" does not ask for a clipboard; "inside" asks only for its own;
 * "short" sends at most four bytes; "button" copies without a key. */
#define _XOPEN_SOURCE 700
#include <argand/clipboard.h>
#include <argand/posix_host.h>
#include <argand/prompt.h>

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define OK(call) do { const ArgandResult result_ = (call); if (result_ != ARGAND_RESULT_OK) { \
    fprintf(stderr, "clipboard terminal line %d: %d\n", __LINE__, (int)result_); exit(EXIT_FAILURE); } } while (0)

static bool done, key_ends;

static ArgandResult after_input(void *context, const ArgandDispatchResult *dispatch)
{
    (void)context;
    if (key_ends && !dispatch->consumed) done = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult reserved(void *context, const ArgandEvent *key, ArgandByteView text)
{
    (void)context; (void)key; (void)text;
    done = true;
    return ARGAND_RESULT_OK;
}

/* Sees the key before the prompt and remembers whether it was Ctrl+C. A copy key nothing used comes by again as
 * ARGAND_EVENT_COPY, which is still that key. */
static ArgandResult frame_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    (void)state; (void)reply;
    if (argand_event_phase(context) == ARGAND_EVENT_PREVIEW && event->kind != ARGAND_EVENT_COPY)
        key_ends = event->kind == ARGAND_EVENT_KEY && event->data.key.key == 'c' && event->data.key.modifiers == ARGAND_MOD_CONTROL;
    return ARGAND_RESULT_OK;
}

static ArgandResult frame_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state;
    ArgandNodeId child;
    ArgandCellSize ignored;
    *out = (ArgandCellSize){bounds.columns.max, bounds.rows.max};
    OK(argand_measure_child_at(context, 0, &child));
    return argand_measure_child(context, child, bounds, &ignored);
}

static ArgandResult frame_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    ArgandNodeId child;
    OK(argand_layout_child_at(context, 0, &child));
    ArgandCellSize wanted;
    OK(argand_layout_child_size(context, child, &wanted));
    return argand_layout_place(context, child, (ArgandCellRect){{0, 0}, size}, 0, NULL);
}

static ArgandResult frame_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)state; (void)paint; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000u + (ArgandTimeUs)t.tv_nsec / 1000u;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "";
    const bool unasked = !strcmp(mode, "unasked"), inside = !strcmp(mode, "inside");
    static const ArgandComponentOps frame = {.measure = frame_measure, .layout = frame_layout, .update = NULL, .paint = frame_paint,
                                         .event = frame_event, .dispose = NULL};
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId root, node;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor));
    OK(argand_editor_set_private(editor, !strcmp(mode, "private")));
    ArgandPromptOptions o = argand_prompt_options_default();
    o.editor = editor;
    o.keys = argand_editor_stock_keys();
    o.flow = ARGAND_PROMPT_GROW;
    o.min_rows = o.max_rows = 4;
    OK(argand_tree_mount(tree, (ArgandNodeId){0}, &frame, NULL, (ArgandMountOptions){.enabled = true}, &root));
    OK(argand_prompt_mount(tree, root, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &o, &node));

    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO,
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true, .pointer = true, .bracketed_paste = true,
                         .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .clipboard = !unasked && !inside},
        .output_timeout_ms = 1000, .after_input = after_input, .reserved_key = reserved,
    };
    ArgandPosixHost *host;
    OK(argand_posix_host_open(tree, now_us(), NULL, &options, &host));
    if (!strcmp(mode, "short")) OK(argand_posix_host_tune(host, &(ArgandPosixHostTuning){.clipboard_bytes = 4}));
    const ArgandKeyChord chord = {'c', ARGAND_MOD_CONTROL};
    const ArgandDispatchPolicy policy = {.reserved = &chord, .reserved_count = !strcmp(mode, "reserved"), .clipboard = inside};
    bool focused = false;
    char told[256] = "";
    size_t told_count = 0;
    while (!done) {
        ArgandPosixStep step;
        OK(argand_posix_host_step(host, now_us(), &policy, &step));
        static const char *const names[] = {"none", "sent", "taken", "unsure", "long"};
        if (step.copied && told_count < 200) told_count += (size_t)snprintf(told + told_count, sizeof told - told_count, " %s", names[step.copied]);
        if (!focused) {
            OK(argand_tree_set_focus(tree, node));
            if (!strcmp(mode, "button")) OK(argand_tree_copy(tree, (ArgandByteView){"from a button", 13}));
            fputs("READY\n", stderr);
            focused = true;
        }
        struct pollfd in = {.fd = STDIN_FILENO, .events = POLLIN};
        (void)poll(&in, 1, 5);
    }
    argand_posix_host_destroy(host);
    const ArgandByteView text = argand_text_bytes(argand_editor_text(editor));
    for (size_t i = 0; i < text.count; i++) fprintf(stderr, "%02x", (unsigned char)text.data[i]);
    fprintf(stderr, "\n%s\n", told);
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    return EXIT_SUCCESS;
}
