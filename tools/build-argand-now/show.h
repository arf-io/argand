/* build-argand-now: builds the SDK and the applications, and shows it with the SDK. run.c runs the steps, lines.c reads what
 * they say, screen.c shows it, word.c draws the name, and main.c has the terminal and the keys. source.c compares the
 * source with its latest release first, and diff.c and review.c show what differs. */
#ifndef BUILD_ARGAND_NOW_H
#define BUILD_ARGAND_NOW_H

#include <argand/paint.h>
#include <argand/present.h>
#include <argand/json.h>
#include <argand/scene.h>
#include <argand/shader.h>

#include <stdbool.h>
#include <stdio.h>
#include <sys/types.h>

enum { STEP_WORDS = 20, STEPS_MOST = 8, LINE_BYTES = 400, LINES_KEPT = 64, SECONDS_KEPT = 120 };

typedef enum StepState { STEP_WAITS, STEP_RUNS, STEP_DONE, STEP_FAILED } StepState;
typedef struct Step {
    const char *title, *doing;
    const char *words[STEP_WORDS];      /* the command, ended by NULL */
    double share;                       /* of the whole, about as long as it takes */
    StepState state;
    double began, took;                 /* seconds */
    int done, total;                    /* what the build tool counts: files, or parts of a hundred */
} Step;

typedef struct Line { char text[LINE_BYTES]; bool bad; } Line;

typedef struct Run {
    const char *root;
    Step step[STEPS_MOST];
    int count, at;                      /* at is count when all is done */
    bool apart;                         /* children get a group of their own, where this program reads the keys */
    bool failed;
    bool waits;                         /* for an answer, before the next step */
    pid_t child;
    int pipe;
    FILE *log;
    FILE *record;                       /* every line with its second and its step, as the website plays it; may be NULL */
    char part[LINE_BYTES];              /* of a line that is not over yet */
    size_t part_bytes;
    Line line[LINES_KEPT];              /* the last ones, line[(lines - 1) % LINES_KEPT] the newest */
    unsigned long lines;
    float each_second[SECONDS_KEPT];    /* files finished in each second, the last one growing */
    int second;
    double start, now, zero;            /* the first second of the chart; when it was last looked at; and when it was first */
    void (*heard)(const Line *line);    /* each line as it comes; may be NULL */
} Run;

double run_clock(void);
/* "8.4 s" or "2:07". */
void time_text(char *to, size_t room, double seconds);
/* Goes on: starts what is next and reads what there is to read, without waiting. False when there is nothing left to do,
 * after the last step or one that failed. */
bool run_on(Run *run);
/* The steps there are without the tests, with how long each takes beside the others. */
typedef enum StepName { SETS_UP_SDK, BUILDS_SDK, INSTALLS_SDK, SETS_UP_APPS, BUILDS_APPS, STEPS_ALWAYS, CHECKS_SOURCE = STEPS_ALWAYS, STEP_NAMES } StepName;
Step run_step(StepName name, const char *const words[STEP_WORDS]);      /* words may be NULL */
/* What a step wrote, in pieces of any length. */
void run_hear(Run *run, const char *bytes, size_t count);
/* The chart's seconds, up to now. */
void run_second(Run *run, double now);
/* What has been done of it all, 0 to 1. */
double run_share(const Run *run, double now);
/* Ends the step that runs, and waits for it. */
void run_stop(Run *run);
/* Begins again at the step that failed. */
void run_again(Run *run);

/* The name, in the face the website has it in, filled from the left as far as the build is. */
typedef struct Word Word;
Word *word_open(const char *font_file);
Word *word_decode(const void *font, size_t bytes);
void word_close(Word *word);
ArgandShaderPainter word_painter(Word *word);

struct Source;
struct ArgandPosixTerminalReport;      /* posix_host.h, which the web has not: this screen runs there too */

/* The screen, in a scene and with a shader that belong to whoever shows it. Times are seconds on one clock. */
enum { LINES_SHOWN = 48, LABELS = 160 };
typedef struct Screen {
    const Run *run;
    const struct Source *asks;          /* whether to build a source that is not as it was released; NULL when there is nothing to ask */
    ArgandScene *scene;
    ArgandShader *shader;
    ArgandJsonWriter *writer;
    bool still;                         /* less motion */
    bool finished, stays;               /* all is done; and there are no keys to name */
    double began, over;                 /* when it started, and when all was done; 0 before that */
    ArgandCellSize size;
    bool arranged;
    int log_rows, bars;                 /* a second is a column of the chart */
    double filled;                      /* what the word and the bar show, on the way to what is done */
    char said[LABELS][200];             /* what each label says, so that only a change is sent */
    struct { int bar, second, bars, room, wide; } sent;
} Screen;

/* The word is a paint hook of the scene, called "word", to be registered before screen_make; user is the Screen. */
ArgandResult screen_word(void *user, ArgandPaintContext *paint, ArgandCellSize assigned);
ArgandResult screen_make(Screen *screen);
/* Where everything goes, for the size of the window. */
ArgandResult screen_arrange(Screen *screen, ArgandCellSize size);
/* What changed since the last time. */
ArgandResult screen_refresh(Screen *screen, double now);

/* What differs from the release, until the person goes back. self is this program, which fetches the release first. */
ArgandResult review_show(const char *self, const char *root, const struct Source *source, const struct ArgandPosixTerminalReport *terminal, ArgandPaletteView palette,
                         ArgandMotionPolicy motion, int *signal_number);
/* The same in lines, when the release has been fetched. */
void review_print(const char *root, const struct Source *source);

#endif
