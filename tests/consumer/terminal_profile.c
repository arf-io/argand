#include <argand/posix_host.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Terminal consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define BYTES(value) {value, sizeof(value) - 1}

typedef struct ProfileDemo { ArgandMotionPolicy motion; } ProfileDemo;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits,
                            ArgandCellSize *size)
{
    (void)state;
    (void)context;
    *size = (ArgandCellSize){limits.columns.min, limits.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    ProfileDemo *demo = state;
    demo->motion = info.motion;
    if (info.motion == ARGAND_MOTION_FULL) reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + 1000};
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize size)
{
    if (size.columns < 12 || size.rows < 2) return ARGAND_RESULT_OK;
    const ProfileDemo *demo = state;
    const ArgandCellStyle style = {.foreground={95,175,215,255},.background={8,8,8,255}};
    const char *status = demo->motion == ARGAND_MOTION_REDUCED ? "Queue ready" : "Queue active";
    for (size_t i = 0; status[i]; ++i) {
        ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){(int32_t)i,0},
                                        (ArgandByteView){status + i,1}, 1, style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    static const struct { int32_t x; uint8_t width; ArgandByteView text; } glyphs[] = {
        {0,1,BYTES("c")}, {1,1,BYTES("a")}, {2,1,BYTES("f")}, {3,1,BYTES("é")},
        {5,2,BYTES("界")}, {8,1,BYTES("⠿")}, {10,1,BYTES("▀")}, {11,1,BYTES("|")},
    };
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(*glyphs); ++i) {
        ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){glyphs[i].x,1}, glyphs[i].text,
                                        glyphs[i].width, style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    /* An application-supplied control scalar cannot enter the frame or sink. */
    const ArgandByteView escape = BYTES("\x1b");
    CHECK(argand_paint_glyph(context, (ArgandCellPoint){0,1}, escape, 1, style) == ARGAND_RESULT_INVALID_ARGUMENT);
    return ARGAND_RESULT_OK;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ?
        ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

int main(int argc, char **argv)
{
    const bool full = argc == 2 && strcmp(argv[1], "full") == 0;
    const bool explicit_hints = argc == 2 && strcmp(argv[1], "hints") == 0;
    CHECK(argc == 1 || full || explicit_hints);
    const ArgandPosixTerminalHints hints = {.term = "xterm-256color", .color_term = "24BIT", .locale = "unused.uTf8@modifier", .no_color = false};
    ArgandPosixTerminalReport report;
    CHECK(argand_posix_terminal_probe(0, 1, explicit_hints ? &hints : NULL, &report) == ARGAND_RESULT_OK);
    ArgandPosixTerminalReport invalid = {.host_available = true};
    CHECK(argand_posix_terminal_probe(-2, 1, NULL, &invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(invalid.host_available);
    CHECK(argand_posix_terminal_probe(-1, 1, explicit_hints ? &hints : NULL, &invalid) == ARGAND_RESULT_OK);
    CHECK(!invalid.input_tty && !invalid.host_available && !invalid.capabilities.pointer &&
          !invalid.capabilities.bracketed_paste && invalid.capabilities.color == report.capabilities.color);

    const ArgandTerminalCapabilities caps = report.capabilities;
    fprintf(stderr, "%d %d %d %d %d %d %d %d %d %d %u\n", report.input_tty, report.output_tty,
            report.host_available, caps.interactive, caps.color, caps.utf8, (caps.glyphs & ARGAND_GLYPH_SET_BRAILLE) != 0,
            (caps.glyphs & ARGAND_GLYPH_SET_HALF_BLOCKS) != 0, caps.pointer, caps.bracketed_paste, (unsigned)caps.letters);
    /* Which marks of letters each kind of terminal is said to show; where output is no terminal, none. */
    static const struct { const char *term; uint32_t letters; } kinds[] = {
        {"xterm-256color", ARGAND_LETTERS_ALL}, {"tmux", ARGAND_LETTERS_ALL}, {"alacritty", ARGAND_LETTERS_ALL}, {"foot-direct", ARGAND_LETTERS_ALL},
        {"xterm-kitty", ARGAND_LETTERS_ALL}, {"wezterm", ARGAND_LETTERS_ALL}, {"konsole-256color", ARGAND_LETTERS_ALL}, {"st-256color", ARGAND_LETTERS_ALL},
        {"screen-256color", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE}, {"rxvt-unicode", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE},
        {"putty", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE}, {"vt100", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE},
        {"vt220", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE}, {"ansi", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE},
        {"linux", ARGAND_LETTERS_BOLD}, {"dumb", 0}, {"", 0}, {"something-else", ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE},
    };
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; ++i) {
        const ArgandPosixTerminalHints kind = {.term = kinds[i].term, .locale = "C.UTF-8"};
        ArgandPosixTerminalReport said;
        CHECK(argand_posix_terminal_probe(-1, 1, &kind, &said) == ARGAND_RESULT_OK);
        CHECK(said.capabilities.letters == (report.output_tty ? kinds[i].letters : 0u));
    }
    /* The colors of every kind of terminal, and why. */
    enum { TRUE = ARGAND_COLOR_TRUECOLOR, SOME = ARGAND_COLOR_INDEXED, FEW = ARGAND_COLOR_SIXTEEN, NONE = ARGAND_COLOR_MONO };
#define NAMED(term) term, NULL, NULL, NULL, false, ARGAND_COLORS_AUTO
    static const struct {
        const char *term, *color_term, *program, *version;
        bool no_color;
        ArgandColorChoice choice;
        int color;
        ArgandColorReason why;
        bool ask;
    } table[] = {
        /* A name that says 256 is the name of nearly every terminal with every color, and all that arrives over SSH. */
        {NAMED("xterm-256color"), TRUE, ARGAND_COLOR_BY_DEFAULT, true}, {NAMED("xterm"), TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {NAMED("tmux-256color"), TRUE, ARGAND_COLOR_BY_DEFAULT, true}, {NAMED("screen-256color"), TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {NAMED("st-256color"), TRUE, ARGAND_COLOR_BY_DEFAULT, true}, {NAMED("rxvt-unicode-256color"), TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {NAMED("something-else"), TRUE, ARGAND_COLOR_BY_DEFAULT, true}, {NAMED("vtxyz"), TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {NAMED("alacritty"), TRUE, ARGAND_COLOR_BY_TERM, false}, {NAMED("xterm-kitty"), TRUE, ARGAND_COLOR_BY_TERM, false},
        {NAMED("xterm-direct"), TRUE, ARGAND_COLOR_BY_TERM, false}, {NAMED("foot"), TRUE, ARGAND_COLOR_BY_TERM, false},
        {NAMED("linux"), FEW, ARGAND_COLOR_BY_TERM, false}, {NAMED("ansi"), FEW, ARGAND_COLOR_BY_TERM, false},
        {NAMED("cygwin"), FEW, ARGAND_COLOR_BY_TERM, false}, {NAMED("xterm-16color"), FEW, ARGAND_COLOR_BY_TERM, false},
        {NAMED("vt100"), NONE, ARGAND_COLOR_BY_TERM, false}, {NAMED("vt220"), NONE, ARGAND_COLOR_BY_TERM, false},
        {NAMED("xterm-mono"), NONE, ARGAND_COLOR_BY_TERM, false}, {NAMED("dumb"), NONE, ARGAND_COLOR_BY_OUTPUT, false},
        {NAMED(""), NONE, ARGAND_COLOR_BY_OUTPUT, false}, {NAMED("unknown"), NONE, ARGAND_COLOR_BY_OUTPUT, false},
        /* COLORTERM counts before a name, NO_COLOR before that, and what the person chose before all. */
        {"xterm-256color", "truecolor", NULL, NULL, false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_COLORTERM, true},
        {"vt100", "24Bit", NULL, NULL, false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_COLORTERM, true},
        {"xterm-256color", "yes", NULL, NULL, false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {"xterm-kitty", "truecolor", NULL, NULL, true, ARGAND_COLORS_AUTO, NONE, ARGAND_COLOR_BY_NO_COLOR, false},
        {"xterm-256color", NULL, NULL, NULL, true, ARGAND_COLORS_TRUECOLOR, TRUE, ARGAND_COLOR_BY_CHOICE, false},
        {"vt100", NULL, NULL, NULL, false, ARGAND_COLORS_TRUECOLOR, TRUE, ARGAND_COLOR_BY_CHOICE, false},
        {"xterm-kitty", "truecolor", NULL, NULL, false, ARGAND_COLORS_256, SOME, ARGAND_COLOR_BY_CHOICE, false},
        {"xterm-kitty", "truecolor", NULL, NULL, false, ARGAND_COLORS_16, FEW, ARGAND_COLOR_BY_CHOICE, false},
        {"xterm-kitty", "truecolor", NULL, NULL, false, ARGAND_COLORS_NONE, NONE, ARGAND_COLOR_BY_CHOICE, false},
        {"dumb", NULL, NULL, NULL, false, ARGAND_COLORS_TRUECOLOR, NONE, ARGAND_COLOR_BY_OUTPUT, false},
        /* Apple's Terminal is known by its version, and not from within tmux. */
        {"xterm-256color", NULL, "Apple_Terminal", "455.1", false, ARGAND_COLORS_AUTO, SOME, ARGAND_COLOR_BY_TERM_PROGRAM, false},
        {"xterm-256color", NULL, "Apple_Terminal", "466", false, ARGAND_COLORS_AUTO, SOME, ARGAND_COLOR_BY_TERM_PROGRAM, false},
        {"xterm-256color", NULL, "Apple_Terminal", "470", false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {"xterm-256color", NULL, "Apple_Terminal", "99999999999999999999", false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {"xterm-256color", NULL, "Apple_Terminal", NULL, false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {"xterm-256color", NULL, "iTerm.app", "3.5", false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_DEFAULT, true},
        {"tmux-256color", NULL, "Apple_Terminal", "455.1", false, ARGAND_COLORS_AUTO, TRUE, ARGAND_COLOR_BY_DEFAULT, true},
    };
    for (size_t i = 0; i < sizeof table / sizeof *table; ++i) {
        const ArgandPosixTerminalHints kind = {.term = table[i].term, .color_term = table[i].color_term, .locale = "C.UTF-8", .no_color = table[i].no_color,
                                               .colors = table[i].choice, .term_program = table[i].program, .term_program_version = table[i].version};
        ArgandPosixTerminalReport said;
        CHECK(argand_posix_terminal_probe(report.input_tty ? 0 : -1, 1, &kind, &said) == ARGAND_RESULT_OK);
        const bool shown = report.output_tty;
        if ((int)said.capabilities.color != (shown ? table[i].color : (int)NONE) || said.color_reason != (shown ? table[i].why : ARGAND_COLOR_BY_OUTPUT) ||
            said.ask_color != (shown && report.input_tty && table[i].ask)) {
            fprintf(stderr, "Colors of row %zu, TERM=%s: %d because of %s, asks %d\n", i, table[i].term, said.capabilities.color, argand_color_reason_name(said.color_reason), said.ask_color);
            return EXIT_FAILURE;
        }
    }
    const ArgandPosixTerminalHints wrong = {.term = "xterm", .colors = (ArgandColorChoice)(ARGAND_COLORS_NONE + 1)};
    CHECK(argand_posix_terminal_probe(-1, 1, &wrong, &invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandColorChoice read = ARGAND_COLORS_16;
    CHECK(argand_color_choice_parse("lots", &read) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY && read == ARGAND_COLORS_16);
    CHECK(argand_color_choice_parse(NULL, &read) == ARGAND_RESULT_INVALID_ARGUMENT && argand_color_choice_parse("16", NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    for (int i = ARGAND_COLORS_AUTO; i <= ARGAND_COLORS_NONE; ++i)
        CHECK(argand_color_choice_parse(argand_color_choice_name((ArgandColorChoice)i), &read) == ARGAND_RESULT_OK && (int)read == i);
    CHECK(argand_color_choice_parse("24bit", &read) == ARGAND_RESULT_OK && read == ARGAND_COLORS_TRUECOLOR);
    CHECK(argand_color_choice_parse("indexed", &read) == ARGAND_RESULT_OK && read == ARGAND_COLORS_256);
    CHECK(argand_color_choice_parse("mono", &read) == ARGAND_RESULT_OK && read == ARGAND_COLORS_NONE);
    CHECK(!argand_color_choice_name((ArgandColorChoice)99) && !argand_color_reason_name((ArgandColorReason)99));
    const ArgandMotionPolicy motion = full ? ARGAND_MOTION_FULL : ARGAND_MOTION_REDUCED;
    ArgandRgba colors[ARGAND_XTERM256_COLORS];
    ArgandPaletteView palette = {0};
    if (caps.color == ARGAND_COLOR_INDEXED) {
        CHECK(argand_xterm256_palette(colors, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
        palette = (ArgandPaletteView){.colors = colors, .count = ARGAND_XTERM256_COLORS};
    }
    ArgandTree *tree;
    ArgandNodeId root;
    ProfileDemo demo = {0};
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .update = update, .paint = paint, .event = NULL, .dispose = NULL};
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &demo, (ArgandMountOptions){.enabled=true}, &root)
          == ARGAND_RESULT_OK);
    if (report.host_available) {
        const ArgandPosixHostOptions options = {.input_fd=0,.output_fd=1,.capabilities=caps,.palette=palette,
                                                .motion=motion,.output_timeout_ms=100};
        ArgandPosixHost *host;
        ArgandPosixStep step;
        CHECK(argand_posix_host_open(tree, 1, NULL, &options, &host) == ARGAND_RESULT_OK);
        CHECK(argand_posix_host_step(host, 1, NULL, &step) == ARGAND_RESULT_OK && step.presented && step.resized);
        CHECK(argand_posix_host_close(host) == ARGAND_RESULT_OK);
        argand_posix_host_destroy(host);
    } else {
        CHECK(argand_tree_tick(tree, 1, motion) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree, (ArgandCellSize){24,2}) == ARGAND_RESULT_OK);
        ArgandAnsiPresenter presenter = {.capabilities=caps,.palette=palette,.write=file_write,
                                         .write_context=stdout};
        const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
        CHECK(argand_frame_present(&sink, argand_tree_frame(tree), NULL, 1) == ARGAND_RESULT_OK && fflush(stdout) == 0);
    }
    CHECK(argand_tree_next_update(tree).scheduled == full);
    argand_tree_destroy(tree);
    return EXIT_SUCCESS;
}
