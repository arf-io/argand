/* The prompt's vim editing, as modal-editor data: three modes (normal,
 * insert, command line), their key maps and labels, and the ex
 * commands as a callback. Included by main.c after the prompt helpers. */
#include <argand/modal_edit.h>

#define KEY(k) {.key = (uint32_t)(k), .modifiers = 0}
#define CTRL(k) {.key = (uint32_t)(k), .modifiers = ARGAND_MOD_CONTROL}
#define SHIFT(k) {.key = (uint32_t)(k), .modifiers = ARGAND_MOD_SHIFT}
#define CTRL_SHIFT(k) {.key = (uint32_t)(k), .modifiers = ARGAND_MOD_CONTROL | ARGAND_MOD_SHIFT}
#define MOVE(c, m) {.chord = c, .action = ARGAND_MODAL_MOVE, .value = m, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = 0}
#define MOVE_BIG(c, m) {.chord = c, .action = ARGAND_MODAL_MOVE, .value = m, .big = true, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = 0}
#define MOVE_TO(c, m, next) {.chord = c, .action = ARGAND_MODAL_MOVE, .value = m, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = next}
#define ARROW(c, m) {.chord = c, .action = ARGAND_MODAL_MOVE, .value = m, .big = false, .extend = false, .collapse = true, .not_after_operator = true, .next_mode = 0}
#define SELECT(c, m) {.chord = c, .action = ARGAND_MODAL_MOVE, .value = m, .big = false, .extend = true, .collapse = false, .not_after_operator = true, .next_mode = 0}
#define DO(c, cmd) {.chord = c, .action = ARGAND_MODAL_COMMAND, .value = cmd, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = 0}
#define DO_TO(c, cmd, next) {.chord = c, .action = ARGAND_MODAL_COMMAND, .value = cmd, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = next}
enum { NORMAL = 1, INSERT, COMMAND_LINE };   /* One-based, as next_mode counts. */

/* Keys every mode shares: arrows, ends, deletion, the Ctrl commands. */
#define SHARED \
    ARROW(KEY(ARGAND_KEY_LEFT), ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER), ARROW(KEY(ARGAND_KEY_RIGHT), ARGAND_TEXT_MOVE_NEXT_CLUSTER), \
    ARROW(KEY(ARGAND_KEY_UP), ARGAND_TEXT_MOVE_ROW_UP), ARROW(KEY(ARGAND_KEY_DOWN), ARGAND_TEXT_MOVE_ROW_DOWN), \
    ARROW(KEY(ARGAND_KEY_HOME), ARGAND_TEXT_MOVE_DOCUMENT_START), ARROW(KEY(ARGAND_KEY_END), ARGAND_TEXT_MOVE_DOCUMENT_END), \
    SELECT(SHIFT(ARGAND_KEY_LEFT), ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER), SELECT(SHIFT(ARGAND_KEY_RIGHT), ARGAND_TEXT_MOVE_NEXT_CLUSTER), \
    SELECT(SHIFT(ARGAND_KEY_UP), ARGAND_TEXT_MOVE_ROW_UP), SELECT(SHIFT(ARGAND_KEY_DOWN), ARGAND_TEXT_MOVE_ROW_DOWN), \
    SELECT(SHIFT(ARGAND_KEY_HOME), ARGAND_TEXT_MOVE_DOCUMENT_START), SELECT(SHIFT(ARGAND_KEY_END), ARGAND_TEXT_MOVE_DOCUMENT_END), \
    DO(KEY(ARGAND_KEY_BACKSPACE), ARGAND_MODAL_DELETE_BACKWARD), DO(KEY(ARGAND_KEY_DELETE), ARGAND_MODAL_DELETE_FORWARD), \
    ARROW(CTRL('a'), ARGAND_TEXT_MOVE_DOCUMENT_START), ARROW(CTRL('e'), ARGAND_TEXT_MOVE_DOCUMENT_END), \
    DO(CTRL('z'), ARGAND_MODAL_UNDO), DO(CTRL('r'), ARGAND_MODAL_REDO), DO(CTRL_SHIFT('z'), ARGAND_MODAL_REDO)

#define NORMAL_KEYS \
    MOVE(KEY('h'), ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER), MOVE(KEY('l'), ARGAND_TEXT_MOVE_NEXT_CLUSTER), \
    MOVE(KEY('j'), ARGAND_TEXT_MOVE_ROW_DOWN), MOVE(KEY('k'), ARGAND_TEXT_MOVE_ROW_UP), \
    MOVE(KEY('w'), ARGAND_TEXT_MOVE_WORD_NEXT), MOVE(KEY('b'), ARGAND_TEXT_MOVE_WORD_PREVIOUS), MOVE(KEY('e'), ARGAND_TEXT_MOVE_WORD_END), \
    MOVE_BIG(KEY('W'), ARGAND_TEXT_MOVE_WORD_NEXT), MOVE_BIG(KEY('B'), ARGAND_TEXT_MOVE_WORD_PREVIOUS), \
    MOVE_BIG(KEY('E'), ARGAND_TEXT_MOVE_WORD_END), \
    MOVE(KEY('0'), ARGAND_TEXT_MOVE_LINE_START), MOVE(KEY('^'), ARGAND_TEXT_MOVE_LINE_FIRST), MOVE(KEY('$'), ARGAND_TEXT_MOVE_LINE_LAST), \
    MOVE_TO(KEY('I'), ARGAND_TEXT_MOVE_LINE_FIRST, INSERT), MOVE_TO(KEY('A'), ARGAND_TEXT_MOVE_LINE_END, INSERT), \
    {.chord = KEY('i'), .action = ARGAND_MODAL_ENTER, .value = 0, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = INSERT}, \
    DO_TO(KEY('a'), ARGAND_MODAL_STEP_RIGHT, INSERT), \
    DO_TO(KEY('o'), ARGAND_MODAL_OPEN_BELOW, INSERT), DO_TO(KEY('O'), ARGAND_MODAL_OPEN_ABOVE, INSERT), \
    DO(KEY('x'), ARGAND_MODAL_DELETE_UNDER), DO(KEY('X'), ARGAND_MODAL_DELETE_BEFORE), \
    DO_TO(KEY('s'), ARGAND_MODAL_DELETE_UNDER, INSERT), DO(KEY('D'), ARGAND_MODAL_DELETE_TO_LINE_END), \
    DO_TO(KEY('C'), ARGAND_MODAL_DELETE_TO_LINE_END, INSERT), \
    {.chord = KEY('d'), .action = ARGAND_MODAL_OPERATOR, .value = ARGAND_MODAL_DELETE, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = 0}, \
    {.chord = KEY('c'), .action = ARGAND_MODAL_OPERATOR, .value = ARGAND_MODAL_CHANGE, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = INSERT}, \
    {.chord = KEY('y'), .action = ARGAND_MODAL_OPERATOR, .value = ARGAND_MODAL_YANK, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = 0}, \
    DO(KEY('p'), ARGAND_MODAL_PUT_AFTER), DO(KEY('P'), ARGAND_MODAL_PUT_BEFORE), DO(KEY('u'), ARGAND_MODAL_UNDO), \
    DO(KEY('.'), ARGAND_MODAL_REPEAT), {.chord = KEY('"'), .action = ARGAND_MODAL_REGISTER, .value = 0, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = 0}, \
    DO(KEY(ARGAND_KEY_ESCAPE), ARGAND_MODAL_ESCAPE)

static const ArgandModalBinding vim_normal[] = {NORMAL_KEYS, SHARED};
/* The framed prompt adds a command line (":" and "/") and search ("n"). */
static const ArgandModalBinding vim_framed_normal[] = {
    NORMAL_KEYS, SHARED,
    {.chord = KEY(':'), .action = ARGAND_MODAL_COMMAND_LINE, .value = 0, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = COMMAND_LINE},
    {.chord = KEY('/'), .action = ARGAND_MODAL_COMMAND_LINE, .value = 0, .big = false, .extend = false, .collapse = false, .not_after_operator = false, .next_mode = COMMAND_LINE},
    DO(KEY('n'), ARGAND_MODAL_SEARCH_NEXT),
};
static const ArgandModalBinding vim_insert[] = {
    SHARED, DO_TO(KEY(ARGAND_KEY_ESCAPE), ARGAND_MODAL_ESCAPE, NORMAL), DO(KEY(ARGAND_KEY_ENTER), ARGAND_MODAL_INSERT_NEWLINE),
};

typedef struct VimLook { ArgandByteView normal, insert, command; } VimLook;
static const VimLook compact_look = {
    TEXT("VIM STYLE / NORMAL: i insert, u undo, arrows move"), TEXT("VIM STYLE / INSERT"), TEXT("")};
static const VimLook framed_look = {
    TEXT(" VIM MODE \xc2\xb7 NORMAL "), TEXT(" VIM MODE \xc2\xb7 INSERT "), TEXT(" VIM MODE \xc2\xb7 COMMAND ")};

/* Ex commands from a finished command line; prompt changes wait until the
 * key has been dispatched. */
typedef struct VimHost { Catalog *c; bool numbers, set_numbers, close; } VimHost;
static VimHost vim_host;

static bool line_is(ArgandByteView line, const char *text)
{
    return line.count == strlen(text) && !memcmp(line.data, text, line.count);
}

static ArgandResult vim_execute(void *user, ArgandModalEditor *modal, ArgandByteView line)
{
    VimHost *host = user;
    ArgandEditor *editor = host->c->editor;
    size_t start = line.count && line.data[0] == ':' ? 1 : 0, end = line.count;
    while (start < end && (line.data[start] == ' ' || line.data[start] == '\t')) ++start;
    while (end > start && (line.data[end - 1] == ' ' || line.data[end - 1] == '\t')) --end;
    const ArgandByteView cmd = {line.data + start, end - start};
    if (line_is(cmd, "q") || line_is(cmd, "q!") || line_is(cmd, "wq") || line_is(cmd, "x")) host->close = true;
    else if (line_is(cmd, "w")) return argand_modal_editor_set_message(modal, TEXT("Checkpoint retained in memory; Export saves to a file."));
    else if (line_is(cmd, "undo")) return argand_modal_editor_history(modal, false, 1);
    else if (line_is(cmd, "redo")) return argand_modal_editor_history(modal, true, 1);
    else if (line_is(cmd, "set number") || line_is(cmd, "set nu")) { host->set_numbers = true; host->numbers = true; }
    else if (line_is(cmd, "set nonumber") || line_is(cmd, "set nonu")) { host->set_numbers = true; host->numbers = false; }
    else if (line_is(cmd, "help"))
        return argand_modal_editor_set_message(modal, TEXT("i a o / h j k l w b e 0 $ gg G / dd yy p x u Ctrl-R / :w :q :set number. "
                                                "Close never discards."));
    else if (cmd.count) {
        uint64_t number = 0;
        bool numeric = true;
        for (size_t i = 0; i < cmd.count && numeric; ++i) {
            numeric = cmd.data[i] >= '0' && cmd.data[i] <= '9';
            number = number * 10 + (uint64_t)(cmd.data[i] - '0');
            if (number > INT32_MAX) number = INT32_MAX;
        }
        if (numeric) {
            /* Jump to the start of a line, clamped to the last. */
            const ArgandByteView text = argand_text_bytes(argand_editor_text(editor));
            size_t at = 0, current = 1;
            if (!number) number = 1;
            for (size_t i = 0; i < text.count && current < number; ++i)
                if (text.data[i] == '\n') { ++current; at = i + 1; }
            if (current < number) at = text.count;
            ArgandEditorSelection s = argand_editor_selection(editor);
            s.anchor.offset = s.active.offset = at;
            return argand_editor_set_selection(editor, s);
        }
        char message[600];
        const int n = snprintf(message, sizeof(message), "Unsupported command: %.*s", (int)cmd.count, cmd.data);
        return argand_modal_editor_set_message(modal, (ArgandByteView){message, (size_t)n});
    } else return argand_modal_editor_set_message(modal, TEXT("Unsupported command: "));
    return ARGAND_RESULT_OK;
}

static ArgandModalEditor *vim_modal;
static ArgandModalMode vim_modes[3];
static bool vim_framed;

static ArgandResult vim_create(Catalog *c, bool boxed, const VimLook *look)
{
    vim_modes[0] = (ArgandModalMode){.label = look->normal, .bindings = boxed ? vim_framed_normal : vim_normal,
                                     .count = boxed ? sizeof(vim_framed_normal) / sizeof(*vim_framed_normal) :
                                          sizeof(vim_normal) / sizeof(*vim_normal),
                                 .inserts = false, .counts = true, .registers = true, .command_line = false, .return_mode = 0, .own_caret = false, .caret = {0}};
    vim_modes[1] = (ArgandModalMode){.label = look->insert, .bindings = vim_insert, .count = sizeof(vim_insert) / sizeof(*vim_insert),
                                     .inserts = true, .counts = false, .registers = false, .command_line = false, .return_mode = 0, .own_caret = false, .caret = {0}};
    vim_modes[2] = (ArgandModalMode){.label = look->command, .bindings = NULL, .count = 0, .inserts = false, .counts = false, .registers = false, .command_line = true, .return_mode = NORMAL, .own_caret = false, .caret = {0}};
    vim_host = (VimHost){c, true, false, false};
    vim_framed = boxed;
    const ArgandModalOptions options = {.modes = vim_modes, .mode_count = boxed ? 3u : 2u, .initial_mode = 0, .count_limit = 9999, .unnamed_register = '"', .discard_register = '_', .search_prefix = '/', .word_class = NULL, .word_user = NULL,
                                        .execute = vim_execute, .execute_user = &vim_host, .not_found = TEXT("Pattern not found")};
    ArgandResult r = argand_editor_set_undo_limit(c->editor, 512);
    return r == ARGAND_RESULT_OK ? argand_modal_editor_create(NULL, c->editor, &options, &vim_modal) : r;
}

/* The compact vim band and the framed vim prompt, hosting the modal editor;
 * their titles and status rows follow the mode. */
static ArgandResult vim_scene(Catalog *c, bool boxed, bool full, const char *text)
{
    ArgandResult r = vim_create(c, boxed, boxed ? &framed_look : &compact_look);
    if (r != ARGAND_RESULT_OK) return r;
    ArgandPromptOptions o;
    int32_t x = 0;
    uint32_t columns = W, bottom = 1;
    if (boxed) {
        Framed f = framed_default();
        f.mode = full ? VIM_FULL : VIM_INLINE;
        ArgandCellSize rect;
        o = framed(c, &f, &rect, &x);
        columns = rect.columns;
        bottom = 2;
        c->labels[0].source = ARGAND_PROMPT_LABEL_MODE;  /* The title follows the mode. */
        c->labels[4].source = ARGAND_PROMPT_LABEL_STATUS;
    } else {
        o = compact(c, full ? VIM_FULL : VIM_INLINE);
        c->labels[1].source = ARGAND_PROMPT_LABEL_MODE;
    }
    o.modal = vim_modal;
    r = mount_prompt(c, &o, x, columns, bottom);
    return r == ARGAND_RESULT_OK ? draft(c, text, strlen(text)) : r;
}

/* After a key: apply the ex requests that change the prompt itself. */
static ArgandResult vim_settle(Catalog *c)
{
    if (!vim_host.set_numbers && !vim_host.close) return ARGAND_RESULT_OK;
    ArgandPromptOptions o = c->options;
    if (vim_host.set_numbers) o.gutter.enabled = vim_host.numbers;
    if (vim_host.close) {
        /* Close returns to the framed marquee, out of vim. */
        Framed f = framed_default();
        ArgandCellSize rect;
        int32_t x;
        o = framed(c, &f, &rect, &x);
        o.keys = &keymap;
        o.modal = NULL;
        argand_modal_editor_set_mode(vim_modal, 1);
    }
    vim_host.set_numbers = vim_host.close = false;
    c->options = o;
    return argand_prompt_set(c->tree, c->prompt, &c->options);
}

/* Key names to events: a printable key is its scalar. */
static ArgandEvent vim_event(const char *name, uint32_t modifiers, ArgandTimeUs at)
{
    static const struct { const char *name; uint32_t key; } named[] = {
        {"Escape", ARGAND_KEY_ESCAPE}, {"Enter", ARGAND_KEY_ENTER}, {"Backspace", ARGAND_KEY_BACKSPACE},
        {"Delete", ARGAND_KEY_DELETE}, {"ArrowLeft", ARGAND_KEY_LEFT}, {"ArrowRight", ARGAND_KEY_RIGHT},
        {"ArrowUp", ARGAND_KEY_UP}, {"ArrowDown", ARGAND_KEY_DOWN}, {"Home", ARGAND_KEY_HOME}, {"End", ARGAND_KEY_END}};
    uint32_t key = 0;
    for (size_t i = 0; i < sizeof(named) / sizeof(*named); ++i) if (!strcmp(name, named[i].name)) key = named[i].key;
    if (!key) {
        size_t at = 0;
        argand_utf8_decode((ArgandByteView){name, strlen(name)}, &at, &key);
    }
    return (ArgandEvent){.kind = ARGAND_EVENT_KEY, .at = at, .data.key = {.key = key, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}};
}

static size_t scalar_index(ArgandByteView text, size_t offset)
{
    size_t n = 0;
    for (size_t i = 0; i < offset && i < text.count; ++i) n += ((unsigned char)text.data[i] & 0xc0) != 0x80;
    return n;
}

static void hex(FILE *out, ArgandByteView bytes)
{
    if (!bytes.count) { fputc('-', out); return; }
    for (size_t i = 0; i < bytes.count; ++i) fprintf(out, "%02x", (unsigned char)bytes.data[i]);
}

static ArgandResult dump_frame(Catalog *c, const char *path);

/* Replay a key file (one key per line: name, then optional modifiers "c",
 * "s" or "cs" after a tab) and write the state and frame after each key. */
static ArgandResult vim_trace(Catalog *c, const char *keys, const char *directory)
{
    FILE *in = fopen(keys, "r");
    char path[1024];
    snprintf(path, sizeof(path), "%s/states.tsv", directory);
    FILE *out = fopen(path, "w");
    if (!in || !out) { if (in) fclose(in); if (out) fclose(out); return ARGAND_RESULT_INVALID_ARGUMENT; }
    char line[256];
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t step = 0; r == ARGAND_RESULT_OK && fgets(line, sizeof(line), in); ++step) {
        line[strcspn(line, "\n")] = 0;
        char *tab = strchr(line, '\t');
        uint32_t modifiers = 0;
        if (tab) {
            *tab = 0;
            if (strchr(tab + 1, 'c')) modifiers |= ARGAND_MOD_CONTROL;
            if (strchr(tab + 1, 's')) modifiers |= ARGAND_MOD_SHIFT;
        }
        const bool hosted = c->options.modal != NULL;
        ArgandEvent event = vim_event(line, modifiers, c->now);
        /* Out of vim a printable key arrives as its text. */
        if (!hosted && event.data.key.key < 0x110000 && !modifiers)
            event = (ArgandEvent){.kind = ARGAND_EVENT_TEXT, .at = c->now, .data.text = {line, strlen(line)}};
        ArgandDispatchResult result;
        r = publish(c);
        if (r == ARGAND_RESULT_OK) r = argand_tree_dispatch(c->tree, &event, (ArgandByteView){0}, NULL, &result);
        const ArgandResult outcome = hosted ? argand_modal_editor_last_result(vim_modal) : ARGAND_RESULT_OK;
        if (r == ARGAND_RESULT_OK) r = vim_settle(c);
        if (r == ARGAND_RESULT_OK) r = publish(c);
        const ArgandByteView text = argand_text_bytes(argand_editor_text(c->editor));
        const ArgandEditorSelection s = argand_editor_selection(c->editor);
        const uint32_t mode = argand_modal_editor_mode(vim_modal);
        fprintf(out, "%zu\t%u\t%zu\t", step, c->options.modal ? mode : 9, scalar_index(text, s.active.offset));
        if (s.anchor.offset == s.active.offset) fputs("-1", out);
        else fprintf(out, "%zu", scalar_index(text, s.anchor.offset));
        fputc('\t', out);
        hex(out, text);
        fputc('\t', out);
        hex(out, argand_modal_editor_command_line(vim_modal));
        fputc('\t', out);
        hex(out, argand_modal_editor_message(vim_modal));
        fprintf(out, "\t%d\n", outcome != ARGAND_RESULT_OK);
        snprintf(path, sizeof(path), "%s/frame-%zu.tsv", directory, step);
        if (r == ARGAND_RESULT_OK) r = dump_frame(c, path);
    }
    fclose(in);
    if (fclose(out)) r = ARGAND_RESULT_TRANSPORT_FAILED;
    return r;
}
