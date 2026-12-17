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
    fprintf(stderr, "%d %d %d %d %d %d %d %d %d %d\n", report.input_tty, report.output_tty,
            report.host_available, caps.interactive, caps.color, caps.utf8, (caps.glyphs & ARGAND_GLYPH_SET_BRAILLE) != 0,
            (caps.glyphs & ARGAND_GLYPH_SET_HALF_BLOCKS) != 0, caps.pointer, caps.bracketed_paste);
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
