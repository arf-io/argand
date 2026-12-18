/* What a build tool says, line by line: the file that is compiled, and how many are done. */
#include "show.h"

#include <argand/text.h>

#include <math.h>
#include <string.h>

/* A line as it can be shown: no escape sequences, no control characters, and nothing that is not UTF-8. */
static void clean(const char *from, size_t bytes, char *to)
{
    size_t at = 0, n = 0;
    while (at < bytes && n + 5 < LINE_BYTES) {
        if (from[at] == 27) {
            ++at;
            if (at < bytes && from[at] == '[') {
                ++at;
                while (at < bytes && (from[at] < '@' || from[at] > '~')) ++at;
            }
            if (at < bytes) ++at;
            continue;
        }
        const size_t start = at;
        uint32_t scalar;
        if (argand_utf8_decode((ArgandByteView){from, bytes}, &at, &scalar) != ARGAND_RESULT_OK) { to[n++] = '?'; at = start + 1; continue; }
        if (scalar < 32 || scalar == 127 || (scalar >= 128 && scalar < 160)) { if (scalar == '\t') to[n++] = ' '; continue; }
        memcpy(to + n, from + start, at - start);
        n += at - start;
    }
    to[n] = 0;
}

/* Ninja says [12/340] before a line, make says [ 12%]. Returns where the rest of it begins. */
static const char *counted(const char *text, int *done, int *total)
{
    int a, b, n = 0;
    if (sscanf(text, "[%d/%d]%n", &a, &b, &n) == 2 && n && a >= 0 && b > 0 && a <= b) { *done = a; *total = b; }
    else if (n = 0, sscanf(text, "[ %d%%]%n", &a, &n) == 1 && n && a >= 0 && a <= 100) { *done = a; *total = 100; }
    else return text;
    text += n;
    while (*text == ' ') ++text;
    return text;
}

static bool begins(const char *text, const char *with) { return !strncmp(text, with, strlen(with)); }

/* What a line says, shorter: the file that is compiled, or the program that is put together. */
static void shorten(char *text)
{
    char *object = strstr(text, ".dir/");
    if (begins(text, "Building ") && object) {
        memmove(text, object + 5, strlen(object + 5) + 1);
        /* CMake writes a folder above as __ there. */
        while (begins(text, "__/")) memmove(text, text + 3, strlen(text + 3) + 1);
        const size_t n = strlen(text);
        if (n > 2 && !strcmp(text + n - 2, ".o")) text[n - 2] = 0;
        return;
    }
    static const char *const kinds[] = {"Linking C static library ", "Linking C executable ", "Linking C shared library ", "Linking C shared module ", NULL};
    for (const char *const *kind = kinds; *kind; ++kind)
        if (begins(text, *kind)) {
            static const char to[] = "link  ";
            memmove(text + sizeof to - 1, text + strlen(*kind), strlen(text + strlen(*kind)) + 1);
            memcpy(text, to, sizeof to - 1);
            return;
        }
}

static void keep(Run *run, const char *text, size_t bytes)
{
    char seen[LINE_BYTES];
    clean(text, bytes, seen);
    if (!*seen) return;
    Step *step = &run->step[run->at];
    const int before = step->done;
    const char *said = counted(seen, &step->done, &step->total);
    if (said != seen) {
        /* Make counts in parts of a hundred; a line is a file either way. */
        if (strstr(said, "Building ")) run->each_second[run->second] += 1.0f;
        if (step->done < before && step->total == 100) step->done = before;
    }
    Line *line = &run->line[run->lines++ % LINES_KEPT];
    snprintf(line->text, sizeof line->text, "%s", said);
    line->bad = strstr(said, "error:") || strstr(said, "Error ") || strstr(said, "CMake Error") || begins(said, "FAILED");
    shorten(line->text);
    if (run->heard) run->heard(line);
}

/* "12.34 1 [3/90] Building C object ...": the second, the step and the line, without the folder it is all in. */
static void record(const Run *run)
{
    if (!run->record || !run->part_bytes) return;
    const size_t root = strlen(run->root);
    fprintf(run->record, "%.2f %d ", run->now - run->zero, run->at);
    for (size_t i = 0; i < run->part_bytes; ++i) {
        if (run->part_bytes - i > root && !memcmp(run->part + i, run->root, root) && run->part[i + root] == '/') { i += root; continue; }
        (void)fputc(run->part[i], run->record);
    }
    (void)fputc('\n', run->record);
}

void run_hear(Run *run, const char *bytes, size_t count)
{
    if (run->log) (void)fwrite(bytes, 1, count, run->log);
    for (size_t i = 0; i < count; ++i) {
        if (bytes[i] == '\n' || bytes[i] == '\r') {
            keep(run, run->part, run->part_bytes);
            record(run);
            run->part_bytes = 0;
        } else if (run->part_bytes < sizeof run->part) run->part[run->part_bytes++] = bytes[i];
    }
}

void run_second(Run *run, double now)
{
    const int second = (int)(now - run->start);
    if (second <= run->second) return;
    if (second >= SECONDS_KEPT) {
        /* The last ones are kept: the second that grows is always the last. */
        const int by = second - run->second < SECONDS_KEPT ? second - run->second : SECONDS_KEPT;
        const int gone = run->second + by - (SECONDS_KEPT - 1);
        if (gone > 0) {
            memmove(run->each_second, run->each_second + gone, (size_t)(SECONDS_KEPT - gone) * sizeof *run->each_second);
            for (int i = SECONDS_KEPT - gone; i < SECONDS_KEPT; ++i) run->each_second[i] = 0.0f;
            run->start += gone;
        }
        run->second = SECONDS_KEPT - 1;
    } else run->second = second;
}

double run_share(const Run *run, double now)
{
    double all = 0.0, done = 0.0;
    for (int i = 0; i < run->count; ++i) {
        const Step *step = &run->step[i];
        all += step->share;
        if (step->state == STEP_DONE) done += step->share;
        else if (step->state != STEP_WAITS && step->total) done += step->share * step->done / step->total;
        else if (step->state == STEP_RUNS) done += step->share * (1.0 - exp((step->began - now) / 6.0));
    }
    return all > 0.0 ? done / all : 1.0;
}

Step run_step(StepName name, const char *const words[STEP_WORDS])
{
    static const Step steps[STEP_NAMES] = {
        {.title = "Set up the SDK", .doing = "Looking at the compiler and what this computer has.", .share = 3},
        {.title = "Build the SDK", .doing = "Compiling the library and the hosts that go with it.", .share = 12},
        {.title = "Install the SDK", .doing = "Copying the library and its headers to where programs find them.", .share = 1},
        {.title = "Set up the applications", .doing = "Finding the SDK that was just installed.", .share = 3},
        {.title = "Build the applications", .doing = "Compiling the Gallery, its exhibits and Argand Stage.", .share = 60},
        {.title = "Check the source", .doing = "Comparing every file with the latest release.", .share = 2},
    };
    Step step = steps[name];
    if (words) memcpy(step.words, words, sizeof step.words);
    return step;
}
