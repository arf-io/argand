/* build-argand-now: the whole build in one command, shown with the SDK that it builds. The script of the same name at
 * the top of the repository makes the library and this program, and starts it. Where there is no terminal to draw on it
 * writes plain lines. */
#include "show.h"
#include "source.h"

#include <argand/abi.h>
#include <argand/json.h>
#include <argand/palette.h>
#include <argand/posix_host.h>
#include <argand/scene.h>

#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { PATH_BYTES = 1024 };

typedef enum Leave { STAY, LEAVE, OPEN_GALLERY, OPEN_STUDIO, SHOW_DIFFERENCES } Leave;

typedef struct Show {
    Run run;
    Word *word;
    Screen screen;
    ArgandMotionPolicy motion;
    Leave leave;
    Source source;
    bool checks, checked;               /* the first step compares the source; and it has been looked at */
} Show;

/* After the first step: whether there is something to ask about the source. */
static bool look_at_source(Show *show)
{
    if (!show->checks || show->checked || !show->run.at) return false;
    show->checked = true;
    return source_read(show->run.root, &show->source) && source_differs(&show->source) && !source_answered(show->run.root, &show->source);
}
static void build_it(Show *show)
{
    source_answer(show->run.root, &show->source);
    show->screen.asks = NULL;
    show->run.waits = false;
}

/* ---- the terminal ---------------------------------------------------- */

static ArgandResult key(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    Show *show = context;
    if (event->data.key.state != ARGAND_KEY_PRESS) return ARGAND_RESULT_OK;
    if (show->screen.asks && event->data.key.key == 'd') { show->leave = SHOW_DIFFERENCES; return ARGAND_RESULT_OK; }
    if (show->screen.asks && event->data.key.key == ARGAND_KEY_ENTER) { build_it(show); return ARGAND_RESULT_OK; }
    switch (event->data.key.key) {
    case 'q': case 'c': show->leave = LEAVE; break;
    case 'r': run_again(&show->run); break;
    case 's': if (show->screen.finished) show->leave = OPEN_STUDIO; break;
    default: if (show->screen.finished) show->leave = OPEN_GALLERY; break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandTimeUs host_time(const Show *show) { return (ArgandTimeUs)((run_clock() - show->screen.began) * 1e6); }

static ArgandResult arrange(void *context, ArgandCellSize size) { return screen_arrange(&((Show *)context)->screen, size); }

static ArgandPaletteView terminal_palette(const ArgandTerminalCapabilities *capabilities)
{
    static ArgandRgba entries[ARGAND_XTERM256_COLORS];
    if (capabilities->color != ARGAND_COLOR_INDEXED || argand_xterm256_palette(entries, ARGAND_XTERM256_COLORS) != ARGAND_RESULT_OK) return (ArgandPaletteView){0};
    return (ArgandPaletteView){.colors = entries, .count = ARGAND_XTERM256_COLORS};
}

static ArgandResult show_on_terminal(Show *show, const ArgandPosixTerminalReport *terminal, int *signal_number)
{
    const ArgandPaletteView palette = terminal_palette(&terminal->capabilities);
    /* It can have been shown before, until the differences were asked for: what it says is said again. */
    show->screen = (Screen){.asks = show->screen.asks, .finished = show->screen.finished, .began = show->screen.began, .over = show->screen.over, .filled = show->screen.filled, .sent = {.bar = -1, .second = -1}};
    show->leave = STAY;
    const bool still = show->motion != ARGAND_MOTION_FULL;
    const ArgandSceneCallback word = {.name = "word", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .help = "The name, as full of light as the build is done.",
                                      .paint = {.before = screen_word, .repaint_us = still ? 250000 : 66000, .user = &show->screen}};
    /* The painter draws no source; the SDK wants one to be there. */
    const ArgandShaderOptions picture = {.painter = word_painter(show->word), .source = {"name", 4}, .paused = still};
    ArgandPosixHost *host = NULL;
    show->screen.run = &show->run;
    show->screen.still = still;
    ArgandResult result = argand_shader_create(&picture, NULL, &show->screen.shader);
    if (result == ARGAND_RESULT_OK) result = argand_json_writer_create(NULL, 1 << 20, &show->screen.writer);
    if (result == ARGAND_RESULT_OK) result = argand_scene_create(NULL, NULL, &show->screen.scene);
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_stock(show->screen.scene);
    if (result == ARGAND_RESULT_OK) result = argand_scene_register_callback(show->screen.scene, &word);
    if (result == ARGAND_RESULT_OK) result = screen_make(&show->screen);

    ArgandTerminalCapabilities caps = terminal->capabilities;
    caps.pointer = false;
    caps.bracketed_paste = false;
    const ArgandPosixHostOptions options = {
        .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = caps, .matte = {18, 10, 19, 255}, .palette = palette,
        .motion = show->motion, .output_timeout_ms = 5000, .alternate_screen = true, .hide_cursor = true, .catch_signals = true,
        .reserved_key = key, .reserved_context = show, .color_reason = terminal->color_reason, .ask_color = terminal->ask_color,
    };
    const ArgandKeyChord keys[] = {{'q', 0}, {'c', ARGAND_MOD_CONTROL}, {'r', 0}, {'s', 0}, {'g', 0}, {'d', 0}, {ARGAND_KEY_ENTER, 0}};
    const ArgandDispatchPolicy policy = {.reserved = keys, .reserved_count = sizeof keys / sizeof *keys};
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_open(argand_scene_tree(show->screen.scene), host_time(show), NULL, &options, &host);
    if (result == ARGAND_RESULT_OK) result = argand_posix_host_set_after_resize(host, arrange, show);
    show->run.apart = true;
    while (result == ARGAND_RESULT_OK && show->leave == STAY && !*signal_number) {
        const bool more = run_on(&show->run);
        if (look_at_source(show)) { show->screen.asks = &show->source; show->run.waits = true; }
        if (!more && !show->run.failed && !show->screen.finished) {
            show->screen.finished = true;
            show->screen.over = run_clock();
        } else if (show->run.failed && show->screen.over <= 0.0) show->screen.over = run_clock();
        if (!show->run.failed && !show->screen.finished) show->screen.over = 0.0;
        if (show->screen.arranged) result = screen_refresh(&show->screen, run_clock());
        if (result != ARGAND_RESULT_OK) break;
        const ArgandTimeUs now = host_time(show);
        result = argand_scene_advance(show->screen.scene, now, show->motion);
        ArgandPosixStep step = {0};
        if (result == ARGAND_RESULT_OK) result = argand_posix_host_step(host, now, &policy, &step);
        *signal_number = step.signal_number;
        if (result != ARGAND_RESULT_OK || *signal_number || show->leave != STAY) break;
        struct pollfd input = {STDIN_FILENO, POLLIN, 0};
        if (poll(&input, 1, still ? 200 : 33) < 0 && errno != EINTR) result = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    if (host) {
        const ArgandResult closed = argand_posix_host_close(host);
        argand_posix_host_destroy(host);
        if (result == ARGAND_RESULT_OK) result = closed;
    }
    argand_scene_destroy(show->screen.scene);
    argand_shader_destroy(show->screen.shader);
    argand_json_writer_destroy(show->screen.writer);
    return result;
}

/* ---- without one ----------------------------------------------------- */

static volatile sig_atomic_t stopped;
static void stop(int number) { stopped = number; }
static bool every_line;
static void print_line(const Line *line) { if (every_line || line->bad) printf("    %s\n", line->text); }

static int show_in_lines(Show *show)
{
    Run *run = &show->run;
    struct sigaction act = {.sa_handler = stop};
    (void)sigaction(SIGINT, &act, NULL);
    (void)sigaction(SIGTERM, &act, NULL);
    run->heard = print_line;
    for (int told = -1, over = 0; !stopped;) {
        every_line = show->checks && !run->at;
        const bool more = run_on(run);
        if (look_at_source(show)) puts("    ./build-argand-now --diff shows what differs.");
        for (; over < run->at; ++over) {
            char text[32];
            time_text(text, sizeof text, run->step[over].took);
            if (told < over) printf("[%d/%d] %s\n", over + 1, run->count, run->step[over].title);
            told = told < over ? over : told;
            printf("      done in %s\n", text);
        }
        if (told < run->at && run->at < run->count) { told = run->at; printf("[%d/%d] %s\n", told + 1, run->count, run->step[told].title); }
        (void)fflush(stdout);
        if (!more) break;
        (void)poll(NULL, 0, 50);
    }
    if (stopped) run_stop(run);
    return stopped;
}

/* ---- the command line ------------------------------------------------ */

static const char usage[] =
    "./build-argand-now [options]\n"
    "\n"
    "Offers to download the tools that are missing here, compares this source with the latest release, builds the Argand SDK\n"
    "in build/, installs it in install/, and builds the Gallery and Argand Stage with it in build-apps/. Run it again after a change: it does only what is left to do.\n"
    "\n"
    "  --yes              download the missing tools without asking\n"
    "  --diff             show how this source differs from the latest release, and build nothing\n"
    "  --no-check         do not compare this source with the latest release, which asks github.com for it\n"
    "  --test             build the tests too, and run them\n"
    "  --jobs N           so many files at a time; as many as there are processors, unless you say\n"
    "  --prefix FOLDER    install the SDK there\n"
    "  --reduced          less motion\n"
    "  --record FILE      keep what the build says with the second it says it, as the website plays it\n"
    "  --plain            write lines and draw nothing, as where there is no terminal\n"
    "  --help             this\n";

static void absolute(const char *root, const char *path, char *out)
{
    const int n = *path == '/' ? snprintf(out, PATH_BYTES, "%s", path) : snprintf(out, PATH_BYTES, "%s/%s", root, path);
    if (n < 0 || n >= PATH_BYTES) { fputs("build-argand-now: that folder's name is too long\n", stderr); exit(2); }
}

int main(int argc, char **argv)
{
    static Show show;
    Run *run = &show.run;
    const char *root = ".", *prefix = "install", *jobs = NULL, *record = NULL;
    bool plain = false, tests = false, check_only = false, fetch_only = false, differences = false;
    show.checks = true;
    for (int i = 1; i < argc; ++i) {
        const char *word = argv[i];
        const bool takes = !strcmp(word, "--root") || !strcmp(word, "--prefix") || !strcmp(word, "--jobs") || !strcmp(word, "--record");
        if (takes && (i + 1 == argc || !*argv[i + 1])) { fprintf(stderr, "build-argand-now: %s needs a value; --help lists the options\n", word); return 2; }
        if (!strcmp(word, "--root")) root = argv[++i];
        else if (!strcmp(word, "--prefix")) prefix = argv[++i];
        else if (!strcmp(word, "--record")) record = argv[++i];
        else if (!strcmp(word, "--jobs")) {
            jobs = argv[++i];
            if (strspn(jobs, "0123456789") != strlen(jobs) || strlen(jobs) > 4 || atoi(jobs) < 1) { fprintf(stderr, "build-argand-now: --jobs takes a number from 1, not %s\n", jobs); return 2; }
        }
        else if (!strcmp(word, "--plain")) plain = true;
        else if (!strcmp(word, "--test")) tests = true;
        else if (!strcmp(word, "--yes")) ;              /* the script has asked, or not */
        else if (!strcmp(word, "--no-check")) show.checks = false;
        else if (!strcmp(word, "--diff")) differences = true;
        else if (!strcmp(word, "--check-source")) check_only = true;        /* these two are steps of its own */
        else if (!strcmp(word, "--fetch-release")) fetch_only = true;
        else if (!strcmp(word, "--reduced")) show.motion = ARGAND_MOTION_REDUCED;
        else if (!strcmp(word, "--help") || !strcmp(word, "-h")) { fputs(usage, stdout); return 0; }
        else { fprintf(stderr, "build-argand-now: there is no option %s; --help lists them\n", word); return 2; }
    }
    if (argand_abi_version() != ARGAND_ABI_VERSION) { fputs("build-argand-now: the library is of another version\n", stderr); return 1; }

    static char here[PATH_BYTES], to[PATH_BYTES], found[PATH_BYTES + 32], into[PATH_BYTES], file[PATH_BYTES], self[PATH_BYTES], many[16];
    if (!realpath(root, here)) { fprintf(stderr, "build-argand-now: no folder %s\n", root); return 2; }
    if (check_only) return source_check(here);
    if (fetch_only) return source_fetch(here);
    if (!strchr(argv[0], '/') || !realpath(argv[0], self)) absolute(here, "build/build-argand-now", self);
    absolute(here, prefix, to);
    absolute(here, "build/build-argand-now.log", into);
    absolute(here, "apps/front/font/AlfaSlabOne-Regular.ttf", file);
    snprintf(found, sizeof found, "-DCMAKE_PREFIX_PATH=%s", to);
    const long processors = sysconf(_SC_NPROCESSORS_ONLN);
    snprintf(many, sizeof many, "%s", jobs ? jobs : "2");
    if (!jobs && processors > 0 && processors < 10000) snprintf(many, sizeof many, "%ld", processors);

    ArgandPosixTerminalReport terminal = {0};
    int signal_number = 0;
    const bool draws = !plain && argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &terminal) == ARGAND_RESULT_OK && terminal.host_available &&
                       terminal.capabilities.utf8 && terminal.capabilities.color != ARGAND_COLOR_MONO;
    if (differences) {
        if (source_check(here) || !source_read(here, &show.source)) return 1;
        if (!source_differs(&show.source)) return *show.source.release ? 0 : 1;
        if (!draws) {
            if (source_fetch(here)) return 1;
            review_print(here, &show.source);
            return 0;
        }
        const ArgandResult result = review_show(self, here, &show.source, &terminal, terminal_palette(&terminal.capabilities), show.motion, &signal_number);
        if (result != ARGAND_RESULT_OK) { fprintf(stderr, "build-argand-now: the screen cannot be drawn (%s); --plain writes lines\n", argand_result_name((int32_t)result)); return 1; }
        return signal_number ? 128 + signal_number : 0;
    }

    run->root = here;
    run->log = fopen(into, "a");
    if (record && !(run->record = fopen(record, "w"))) { fprintf(stderr, "build-argand-now: %s cannot be written\n", record); return 2; }
    run->start = show.screen.began = run_clock();
    if (show.checks) run->step[run->count++] = run_step(CHECKS_SOURCE, (const char *const[STEP_WORDS]){self, "--root", here, "--check-source"});
    run->step[run->count++] = run_step(SETS_UP_SDK, (const char *const[STEP_WORDS]){"cmake", "-S", ".", "-B", "build", tests ? "-DBUILD_TESTING=ON" : NULL});
    run->step[run->count++] = run_step(BUILDS_SDK, (const char *const[STEP_WORDS]){"cmake", "--build", "build", "--parallel", many});
    if (tests) run->step[run->count++] = (Step){.title = "Test the SDK", .doing = "Running the SDK's own tests.", .share = 40,
                                                .words = {"ctest", "--test-dir", "build", "--output-on-failure", "--parallel", many}};
    run->step[run->count++] = run_step(INSTALLS_SDK, (const char *const[STEP_WORDS]){"cmake", "--install", "build", "--prefix", to});
    run->step[run->count++] = run_step(SETS_UP_APPS, (const char *const[STEP_WORDS]){"cmake", "-S", "apps", "-B", "build-apps", found, tests ? "-DBUILD_TESTING=ON" : NULL});
    run->step[run->count++] = run_step(BUILDS_APPS, (const char *const[STEP_WORDS]){"cmake", "--build", "build-apps", "--parallel", many});
    if (tests) run->step[run->count++] = (Step){.title = "Test the applications", .doing = "Playing Argand Stage and the Gallery from scripts.", .share = 60,
                                                .words = {"ctest", "--test-dir", "build-apps", "--output-on-failure", "--parallel", "2"}};

    if (tests) run->step[show.checks + 1].share = 60;       /* the tests are built with it */

    bool left = false;                  /* while it was still building */
    if (draws) show.word = word_open(file);
    if (show.word) {
        ArgandResult result = show_on_terminal(&show, &terminal, &signal_number);
        while (result == ARGAND_RESULT_OK && show.leave == SHOW_DIFFERENCES && !signal_number) {
            result = review_show(self, here, &show.source, &terminal, terminal_palette(&terminal.capabilities), show.motion, &signal_number);
            if (result == ARGAND_RESULT_OK && !signal_number) result = show_on_terminal(&show, &terminal, &signal_number);
        }
        left = !run->failed && !show.screen.finished;
        run_stop(run);
        word_close(show.word);
        if (result != ARGAND_RESULT_OK) { fprintf(stderr, "build-argand-now: the screen cannot be drawn (%s; the log says why); --plain writes lines\n", argand_result_name((int32_t)result)); return 1; }
    } else {
        signal_number = show_in_lines(&show);
        show.screen.finished = run->at == run->count;
    }
    if (run->log) fclose(run->log);
    if (run->record && fclose(run->record)) { fprintf(stderr, "build-argand-now: %s was not written whole\n", record); return 1; }

    if (show.screen.finished) {
        if (show.leave == OPEN_GALLERY || show.leave == OPEN_STUDIO) {
            static char program[PATH_BYTES];
            absolute(here, show.leave == OPEN_STUDIO ? "build-apps/studio/argand-stage" : "build-apps/gallery/argand-gallery", program);
            (void)execl(program, program, (char *)NULL);
            fprintf(stderr, "build-argand-now: %s does not start\n", program);
            return 1;
        }
        puts("Argand is built.\n\n  ./build-apps/gallery/argand-gallery    look at what it can do\n  ./build-apps/studio/argand-stage      make a screen of your own");
        return 0;
    }
    if (signal_number || left) {
        puts("Stopped. Run ./build-argand-now again to go on from here.");
        return signal_number ? 128 + signal_number : 130;
    }
    fprintf(stderr, "build-argand-now: %s did not work. The last it said:\n\n", run->step[run->at < run->count ? run->at : run->count - 1].title);
    const unsigned long kept = run->lines < 30 ? run->lines : 30;
    for (unsigned long i = kept; i > 0; --i) fprintf(stderr, "    %s\n", run->line[(run->lines - i) % LINES_KEPT].text);
    fputs("\nAll of it is in build/build-argand-now.log.\n", stderr);
    return 1;
}
