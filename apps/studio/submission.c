/* A screen offered to the public Gallery, checked before anyone sees it.
 *
 *   argand-stage --check-submission FILE [--preview DIR]
 *
 * FILE comes from a stranger and is about to run in other people's
 * browsers, so it is read as such: its size is bounded before it is read,
 * Argand Stage's own loader decides what a project may hold (data only: every
 * formula is one the SDK has, and live data is made by the scene itself,
 * never read from a file or an address), the scene has to take it, and it
 * has to draw something, in a bounded time.
 *
 * A project opened from a Gallery exhibit names that exhibit's feed, which
 * is code that reads real things: the machine it runs on, for one. It is
 * never run here and never published. The screen is checked without it, and
 * the answer says so ("feed_left_out").
 *
 * What is published is what this writes, never the file that was sent:
 *
 *   DIR/project.json      the project as Argand Stage saves it
 *   DIR/scene.json        the scene document it compiles to
 *   DIR/preview-N.cells   its frame at N seconds (0, 2 and 4)
 *
 * The record of where the project's files came from is left out of both: it
 * can hold paths of the machine it was made on. So is the answer about the
 * Gallery, which the service keeps itself.
 *
 * One JSON object goes to the output:
 *   {"ok": true, "name": ..., "columns": ..., "rows": ..., "pieces": ..., "seconds": ..., "feed_left_out": "tidewatch"}
 *   {"ok": false, "problem": "what is wrong, for the person who sent it"}
 * The exit status is 0 when it may be published, 1 when it is refused and 2
 * when it could not be checked (no such file, nowhere to write). A process
 * that ends by a signal ran out of the processor time it is given: refused. */
#include "studio.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>

enum {
    SUBMISSION_BYTES = 2 << 20,
    SUBMISSION_COLUMNS = 320, SUBMISSION_ROWS = 120,
    SUBMISSION_NOTE = 2000,
    SUBMISSION_SECONDS = 4,         /* of the screen, drawn four times a second */
    SUBMISSION_CPU_SECONDS = 30,    /* to load and draw all of that */
};

typedef struct Verdict { int status; char problem[700], feed[64]; } Verdict;

static bool refuse(Verdict *verdict, const char *format, const char *detail)
{
    verdict->status = 1;
    snprintf(verdict->problem, sizeof verdict->problem, format, detail ? detail : "");
    return false;
}

static bool cannot(Verdict *verdict, const char *format, const char *detail)
{
    (void)refuse(verdict, format, detail);
    verdict->status = 2;
    return false;
}

/* The file's bytes, at most SUBMISSION_BYTES, with a NUL after them. */
static char *read_bounded(const char *path, Verdict *verdict)
{
    FILE *file = fopen(path, "rb");
    if (!file) { cannot(verdict, "The file cannot be opened: %s.", strerror(errno)); return NULL; }
    char *text = malloc((size_t)SUBMISSION_BYTES + 2);
    const size_t count = text ? fread(text, 1, (size_t)SUBMISSION_BYTES + 1, file) : 0;
    const bool failed = !text || ferror(file);
    fclose(file);
    if (failed) { cannot(verdict, "The file cannot be read.", NULL); free(text); return NULL; }
    text[count] = 0;
    if (count > SUBMISSION_BYTES) refuse(verdict, "The screen is larger than 2 MB. Use smaller images, or fewer of them.", NULL);
    else if (memchr(text, 0, count)) refuse(verdict, "This is not an Argand Stage project: it holds a zero byte.", NULL);
    else return text;
    free(text);
    return NULL;
}

/* Give the process no more processor time than a screen may take, so that
 * one command that never ends cannot hold the checker. */
static void bound_time(void)
{
    struct rlimit limit;
    if (getrlimit(RLIMIT_CPU, &limit)) return;
    const rlim_t most = 2 * SUBMISSION_CPU_SECONDS;
    if (limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur > most) {
        limit.rlim_cur = most;
        (void)setrlimit(RLIMIT_CPU, &limit);
    }
}

static bool write_text(const char *directory, const char *name, char *text)
{
    char path[1100];
    FILE *file = text && (size_t)snprintf(path, sizeof path, "%s/%s", directory, name) < sizeof path ? fopen(path, "w") : NULL;
    bool ok = file && fputs(text, file) >= 0 && fputc('\n', file) != EOF;
    if (file) ok = fclose(file) == 0 && ok;
    free(text);
    return ok;
}

/* The text of a JSON value laid out in lines, so that a change to it reads as one. */
static char *laid_out(char *json, int indent)
{
    char *pretty = json ? sj_pretty(json, indent) : NULL;
    free(json);
    return pretty;
}

/* The screen drawn from 0 s on; a preview of every second second when there is a directory. */
static bool plays(Studio *studio, const char *preview, Verdict *verdict)
{
    const clock_t started = clock();
    Project *project = &studio->project;
    stage_pin_clock(true);
    studio->playhead = 0.0;
    studio->scene_error[0] = studio->status[0] = 0;
    studio->feeds_failed = false;
    stage_rebuild(studio);
    int drawn = 0;
    for (int k = 0; k <= SUBMISSION_SECONDS * 4; ++k) {
        char at[24];
        snprintf(at, sizeof at, "%.2f s", k / 4.0);
        /* Building the scene draws nothing to look at: the first moment is drawn like every other. */
        if (!studio->scene_error[0]) { studio->playhead = k / 4.0; stage_update(studio, 0); }
        if (studio->scene_error[0] && verdict->feed[0]) {
            char detail[400];
            snprintf(detail, sizeof detail, "%s, and does not run without it: %s", verdict->feed, studio->scene_error);
            return refuse(verdict, "A shared screen cannot carry an exhibit's own program. This one uses that of %s", detail);
        }
        if (studio->scene_error[0]) return refuse(verdict, "The screen does not run: %s", studio->scene_error);
        if (studio->feeds_failed) return refuse(verdict, "Its live data does not run: %s", studio->status);
        if (!studio->frame) return refuse(verdict, "The screen draws no frame at %s.", at);
        if ((double)(clock() - started) / CLOCKS_PER_SEC > SUBMISSION_CPU_SECONDS)
            return refuse(verdict, "The screen takes too long to draw (stopped at %s). Make it smaller, or use fewer effects.", at);
        const int cells = drawn_cells(studio, 0, 0, project->columns, project->rows);
        if (cells > drawn) drawn = cells;
        if (preview && k % 8 == 0) {
            char path[1100];
            if ((size_t)snprintf(path, sizeof path, "%s/preview-%d.cells", preview, k / 4) >= sizeof path ||
                !argand_kit_dump_frame(studio->frame, (ArgandRgba){0, 0, 0, 255}, path)) return cannot(verdict, "A preview cannot be written in %s.", preview);
        }
    }
    if (!drawn) return refuse(verdict, "The screen is empty: nothing is drawn in its first four seconds.", NULL);
    return true;
}

static bool checked(Studio *studio, const char *path, const char *preview, Verdict *verdict)
{
    Project *project = &studio->project;
    char *text = read_bounded(path, verdict), error[200] = "";
    if (!text) return false;
    const bool loaded = project_load(project, text, error, sizeof error);
    free(text);
    if (!loaded) return refuse(verdict, "This is not a project Argand Stage can open: %s", error);
    if (project_is_wide(project))
        return refuse(verdict, "The Gallery takes projects of one screen for now: this one is saved in the format of several screens and shared data.", NULL);
    if (project->columns > SUBMISSION_COLUMNS || project->rows > SUBMISSION_ROWS) {
        char size[40];
        snprintf(size, sizeof size, "%d by %d", project->columns, project->rows);
        return refuse(verdict, "The screen is %s cells; the Gallery shows at most 320 by 120.", size);
    }
    if (project->note && strlen(project->note) > SUBMISSION_NOTE) return refuse(verdict, "The note is longer than 2000 bytes.", NULL);
    if (!project->count) return refuse(verdict, "The screen is empty: it has no pieces.", NULL);
    free(project->sources);
    project->sources = NULL;
    project->share[0] = project->share_date[0] = 0;
    snprintf(verdict->feed, sizeof verdict->feed, "%s", project->feed);
    project->feed[0] = 0;
    if (preview && mkdir(preview, 0755) && errno != EEXIST) return cannot(verdict, "The preview directory cannot be made: %s.", strerror(errno));
    if (!plays(studio, preview, verdict)) return false;
    if (preview && (!write_text(preview, "project.json", laid_out(project_save(project), 1)) ||
                    !write_text(preview, "scene.json", laid_out(project_document(project), 2))))
        return cannot(verdict, "The checked screen cannot be written in %s.", preview);
    return true;
}

int submission_check(Studio *studio, const char *path, const char *preview)
{
    Verdict verdict = {0};
    bound_time();
    const bool ok = checked(studio, path, preview, &verdict);
    SjBuffer out = {0};
    if (ok) {
        char seconds[32];
        sj_number_text(studio->project.seconds, seconds, sizeof seconds);
        sj_puts(&out, "{\"ok\":true,\"name\":");
        sj_put_string(&out, studio->project.name);
        sj_printf(&out, ",\"columns\":%d,\"rows\":%d,\"pieces\":%d,\"seconds\":%s", studio->project.columns, studio->project.rows,
                  studio->project.count, seconds);
        if (verdict.feed[0]) { sj_puts(&out, ",\"feed_left_out\":"); sj_put_string(&out, verdict.feed); }
        sj_puts(&out, "}");
    } else {
        sj_puts(&out, "{\"ok\":false,\"problem\":");
        sj_put_string(&out, verdict.problem);
        sj_puts(&out, "}");
    }
    char *line = sj_take(&out);
    printf("%s\n", line ? line : "{\"ok\":false,\"problem\":\"Out of memory.\"}");
    if (!line) verdict.status = 2;
    free(line);
    return ok && verdict.status != 2 ? 0 : verdict.status;
}
