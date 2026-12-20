/* ./build-argand-now at work: a run of it that was recorded (building.txt), shown at the speed it had on the screen that
 * the command itself has (tools/build-argand-now). To record another one, in a fresh clone:
 *     ./build-argand-now --plain --record apps/front/building.txt */
#include "exhibit.h"
#include "show.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char building_record[], building_face[];
extern const unsigned long building_face_bytes;

/* How long it stands when all is done, in seconds, before it is shown again. */
#define STANDS 7.0

typedef struct Building {
    Run run;
    Screen screen;
    Word *word;
    const char *next;                       /* of the record */
    double from;                            /* when this showing began */
    bool made;
} Building;

static void begin(Building *b, double now)
{
    b->run = (Run){.root = ""};
    for (int i = 0; i < STEPS_ALWAYS; ++i) b->run.step[b->run.count++] = run_step((StepName)i, NULL);
    b->next = building_record;
    b->from = b->run.start = b->screen.began = now;
    b->screen.finished = false;
    b->screen.over = b->screen.filled = 0.0;
    memset(b->screen.said, 0, sizeof b->screen.said);
    memset(&b->screen.sent, 0, sizeof b->screen.sent);
}

/* "12.34 1 text", and > where a step begins and < where it ends. */
static void play(Building *b, double now)
{
    Run *run = &b->run;
    while (*b->next && run->at < run->count) {
        char *rest;
        const double at = b->from + strtod(b->next, &rest);
        if (at > now) return;
        (void)strtol(rest, &rest, 10);      /* the step, for who reads the file */
        const char *text = rest + (*rest == ' ');
        const size_t n = strcspn(text, "\n");
        Step *step = &run->step[run->at];
        if (n == 1 && *text == '>') { step->state = STEP_RUNS; step->began = at; }
        else if (n == 1 && *text == '<') { step->state = STEP_DONE; step->took = at - step->began; ++run->at; }
        else { run_second(run, at); run_hear(run, text, n); run_hear(run, "\n", 1); }
        b->next = text + n + (text[n] == '\n');
    }
}

static void open_building(Exhibit *exhibit)
{
    Building *b = exhibit->data = calloc(1, sizeof *b);
    if (!b || !(b->word = word_decode(building_face, building_face_bytes))) return;
    const ArgandSceneCallback word = {.name = "word", .kind = ARGAND_SCENE_CALLBACK_PAINT_HOOK, .help = "The name, as full of light as the build is done.",
                                      .paint = {.before = screen_word, .repaint_us = 33000, .user = &b->screen}};
    const ArgandShaderOptions picture = {.painter = word_painter(b->word), .source = {"name", 4}};
    b->screen.run = &b->run;
    b->screen.scene = exhibit->scene;
    b->screen.stays = true;
    begin(b, 0.0);
    b->made = argand_shader_create(&picture, NULL, &b->screen.shader) == ARGAND_RESULT_OK && argand_json_writer_create(NULL, 1 << 20, &b->screen.writer) == ARGAND_RESULT_OK &&
              argand_scene_register_callback(exhibit->scene, &word) == ARGAND_RESULT_OK && screen_make(&b->screen) == ARGAND_RESULT_OK;
}

static void feed(Exhibit *exhibit, ArgandTimeUs us)
{
    Building *b = exhibit->data;
    const ArgandCellSize size = exhibit->size.columns ? exhibit->size : (ArgandCellSize){100, 34};
    const double now = (double)us / 1e6;
    if (!b || !b->made) {
        exhibit->failed = true;
        snprintf(exhibit->error, sizeof exhibit->error, "the build cannot be shown");
        return;
    }
    Screen *screen = &b->screen;
    if (screen->finished && now - screen->over > STANDS) begin(b, now);
    play(b, now);
    run_second(&b->run, now);
    if (!screen->finished && b->run.at == b->run.count) { screen->finished = true; screen->over = now; }
    screen->still = argand_kit_app_reduced();
    if ((size.columns != screen->size.columns || size.rows != screen->size.rows || !screen->arranged) && screen_arrange(screen, size) != ARGAND_RESULT_OK) return;
    (void)screen_refresh(screen, now);
}

static void close_building(Exhibit *exhibit)
{
    Building *b = exhibit->data;
    if (!b) return;
    argand_shader_destroy(b->screen.shader);
    argand_json_writer_destroy(b->screen.writer);
    word_close(b->word);
    free(b);
}

const ExhibitSpec exhibit_building = {
    .id = "build-argand-now", .title = "build-argand-now", .line = "A build of Argand, as it was recorded.", .medium = "", .story = ARGAND_KIT_STORY_DESERT,
    .document = "{\"steps\": [{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#120a13\"}]}", .open = open_building, .feed = feed, .close = close_building, .not_featured = true,
};
