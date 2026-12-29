/* The kit's simple entry point, argand_kit_app_run, over the run session
 * (kit_run.h), and the frame dump format the headless harness writes. */
#include "kit.h"
#include "kit_run.h"

#include <argand/text.h>
#ifdef ARGAND_KIT_HAVE_GPU
#include <argand/gpu.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void argand_kit_app_quit(void) { argand_kit_run_quit(argand_kit_run_current()); }
bool argand_kit_app_reduced(void) { return argand_kit_run_reduced_now(); }
ArgandCellSize argand_kit_app_cell(void) { return argand_kit_run_cell_now(); }
ArgandCellSize argand_kit_app_finger(void) { return argand_kit_run_finger_now(); }
static bool no_screen;
void argand_kit_app_no_screen(void) { no_screen = true; }
bool argand_kit_app_headless(void) { const ArgandKitRun *run = argand_kit_run_current(); return no_screen || (run && argand_kit_run_headless(run)); }
bool argand_kit_app_truecolor(void) { const ArgandKitRun *run = argand_kit_run_current(); return !run || argand_kit_run_color_mode(run) == ARGAND_COLOR_TRUECOLOR; }

ArgandTimeUs argand_kit_app_step(ArgandTimeUs usual)
{
    const char *pace = getenv("ARGAND_KIT_PACE");
    return pace && !strcmp(pace, "display") ? 1 : argand_kit_run_paced(argand_kit_run_current(), usual);
}

bool argand_kit_app_every_frame(void)
{
    static int every = -1;
    if (every < 0) {
        const char *value = getenv("ARGAND_KIT_EVERY_FRAME");
        every = value && value[0] == '1';
    }
    return every != 0;
}

/* A terminal and a window have cells and nothing finer: the program draws every part itself. */
void argand_kit_app_screens(const float *numbers, size_t count) { (void)numbers; (void)count; }
void argand_kit_app_names(const char *const *names, size_t count) { (void)names; (void)count; }
ArgandKitPart argand_kit_app_part(size_t index) { (void)index; return (ArgandKitPart){.percent = -1}; }
uint32_t argand_kit_app_parts_version(void) { return 0; }
void argand_kit_app_part_again(size_t index) { (void)index; }
ArgandKitPartsWhen argand_kit_app_parts_when(void) { return ARGAND_KIT_PARTS_UNKNOWN; }
void argand_kit_app_parts_when_choose(ArgandKitPartsWhen when) { (void)when; }

ArgandGlyphStyle argand_kit_app_glyphs(void) { return ARGAND_GLYPHS_AS_DRAWN; }
static double scroll_length, scroll_at;
void argand_kit_app_scroll_length(double windows) { scroll_length = windows > 0.0 ? windows : 0.0; }
double argand_kit_app_scrolled(void) { return scroll_at; }
void argand_kit_app_scroll_to(double windows) { scroll_at = windows < 0.0 ? 0.0 : windows > scroll_length ? scroll_length : windows; }

const ArgandShaderPainter *argand_kit_app_painter(void)
{
#ifdef ARGAND_KIT_HAVE_GPU
    static ArgandShaderPainter painter;
    static bool asked;
    if (argand_kit_app_headless()) return NULL;  /* Its pictures are the same on every computer. */
    if (!asked) {
        ArgandGpu *gpu;     /* The process's, until it ends. */
        asked = true;
        if (argand_gpu_open(&(ArgandGpuOptions){.hardware_only = true}, &gpu) == ARGAND_RESULT_OK) painter = argand_gpu_shader_painter(gpu);
    }
    return painter.compile ? &painter : NULL;
#else
    return NULL;
#endif
}

void argand_kit_app_open(const char *url)
{
    if (getenv("ARGAND_KIT_TRACE")) fprintf(stderr, "open %s\n", url);
    ArgandKitRun *run = argand_kit_run_current();
    if (run) (void)argand_kit_run_open_url(run, argand_kit_run_last_origin(run), url);
}

bool argand_kit_app_copy(const char *text, size_t bytes)
{
    if (getenv("ARGAND_KIT_TRACE")) fprintf(stderr, "copy %zu bytes\n", bytes);
    ArgandKitRun *run = argand_kit_run_current();
    return run && argand_kit_run_copy(run, argand_kit_run_last_origin(run), (ArgandByteView){text, bytes}) == ARGAND_RESULT_OK;
}

int argand_kit_app_run(const ArgandKitAppOptions *options, int *argc, char **argv)
{
    const ArgandKitRunOptions run = {
        .name = options->name, .tree = options->tree, .matte = options->matte, .size = options->size,
        .hooks = {.frame = options->frame, .user = options->user}, .key_release = options->key_release, .fingers = options->fingers,
    };
    return argand_kit_run(&run, argc, argv);
}

/* 0: not this option; 1: it alone; 2: it and the value after it; -1: its value is missing. */
static int option_words(const char *option, int argc, char **argv, int i)
{
    const size_t n = strcspn(option, "=?");
    if (strlen(argv[i]) != n || strncmp(argv[i], option, n)) return 0;
    if (!option[n]) return 1;
    if (i + 1 < argc && argv[i + 1][0] != '-') return 2;
    return option[n] == '?' ? 1 : -1;
}

int argand_kit_app_options(const char *program, const char *usage, const char *const *own, int argc, char **argv)
{
    /* The kit's, '?' where the value may be left out (argand_kit_run_open takes them). */
    static const char *const kit[] = {"--size=", "--script=", "--dump=", "--record=", "--fps=", "--seconds=", "--color=", "--pictures=", "--behind=",
                                      "--serve?", "--web-only?", "--tab=", "--focus-mark=", "--reduced", "--tui", "--gui", NULL};
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            fputs(usage, stdout);
            fputs("\n"
                  "  --tui  --gui            in the terminal, or in a window where the build has one\n"
                  "  --serve [HOST:PORT]     show it in a browser too;  --web-only [HOST:PORT]  in a browser alone\n"
                  "  --size CxR              the size without a terminal;  --fps N  frames a second;  \n"
                  "  --color auto|truecolor|256|16|none  the colours for the terminal; without it auto: all of them, unless the\n"
                  "                          terminal is known to show fewer;  F8 changes it while the program runs;  ARGAND_COLORS too\n"
                  "  --pictures ask|characters|kitty|iterm|sixel  how the terminal is given them; without it, it is asked\n"
                  "                          tmux knows kitty and Ghostty; in another terminal that shows pictures, say kitty\n"
                  "  --behind skip|send      over a slow connection: leave pictures out, or show each one late;  without it, skip\n"
                  "  --script FILE           play input from a file;  --dump FILE  --record FOLDER  --seconds N  what it drew\n"
                  "  --tab on|off            off: Tab does not go through what can be clicked;  --focus-mark calm|strong|fill|none  how it is marked\n"
                  "  --reduced               less motion;  --help  this\n", stdout);
            return 0;
        }
    for (int i = 1; i < argc;) {
        int words = 0;
        for (const char *const *o = own; !words && o && *o; ++o) words = option_words(*o, argc, argv, i);
        for (const char *const *o = kit; !words && *o; ++o) words = option_words(*o, argc, argv, i);
        if (words <= 0) {
            fprintf(stderr, words ? "%s: %s needs a value; --help lists the options\n" : argv[i][0] == '-' ?
                    "%s: there is no option %s; --help lists them\n" : "%s: nothing takes %s; --help lists the options\n", program, argv[i]);
            return 2;
        }
        if (!strcmp(argv[i], "--script") || !strcmp(argv[i], "--dump") || !strcmp(argv[i], "--record")) argand_kit_app_no_screen();
        i += words;
    }
    return -1;
}

/* ---- frame dumps ----------------------------------------------------- */

static uint32_t flat(ArgandRgba below, ArgandRgba above)
{
    const ArgandRgba c = argand_kit_flatten(below, above);
    return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue;
}

bool argand_kit_dump_frame(const ArgandFrame *frame, ArgandRgba matte, const char *path)
{
    if (!frame) return false;
    FILE *file = fopen(path, "w");
    if (!file) return false;
    const ArgandCellSize size = argand_frame_size(frame);
    matte.alpha = 255;
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &cell) != ARGAND_RESULT_OK) continue;
            ArgandCellBackground background = {0};
            (void)argand_frame_background(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &background);
            const ArgandRgba bg = argand_kit_flatten(matte, background.color);
            uint32_t scalar = 0x20;
            const bool lead = cell.lead.x == (int32_t)x && cell.lead.y == (int32_t)y;
            if (cell.glyph.count && cell.style.foreground.alpha && lead) {
                size_t offset = 0;
                (void)argand_utf8_decode(cell.glyph, &offset, &scalar);
            }
            fprintf(file, "%u %u %u %u %u %d", x, y, scalar, flat(bg, cell.style.foreground),
                    (unsigned)(bg.red << 16 | bg.green << 8 | bg.blue), lead ? 1 : 0);
            /* The marks of its letters, only where it has any: a frame without them is written as it always was. */
            if (cell.letters) fprintf(file, " %u", (unsigned)cell.letters);
            fputc('\n', file);
        }
    return fclose(file) == 0;
}
