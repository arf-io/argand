/* The stage: the project compiled to a live scene. */
#include "flow.h"
#include "studio.h"
#include "tables.h"

#include <argand/scene_graph.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <argand/scene_feed.h>
#include <argand/scene_project.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static bool pinned_clock;

void stage_pin_clock(bool pinned) { pinned_clock = pinned; }

/* The playhead in microseconds, rounded: frame times given in whole microseconds come back exact. */
static ArgandTimeUs playhead_us(const Studio *studio) { return (ArgandTimeUs)(studio->playhead * 1e6 + 0.5); }

void studio_status(Studio *studio, bool bad, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(studio->status, sizeof studio->status, format, args);
    va_end(args);
    studio->status_bad = bad;
    studio->status_at = studio->now;
}

/* A scene with everything registered, and, for a Gallery screen, its feed's formulas (feed: where its feed goes, or NULL to close it). */
ArgandScene *stage_scene(const Project *project, ExampleFeed **feed)
{
    ArgandScene *scene = NULL;
    if (feed) *feed = NULL;
    /* A project of several screens may have more values and rules than a scene takes by itself. */
    const ArgandSceneOptions wide = {.values = 1024, .triggers = PROJECT_SCREEN_RULES + 32};
    if (argand_scene_create(NULL, project && project_is_wide(project) ? &wide : NULL, &scene) != ARGAND_RESULT_OK) return NULL;
    argand_scene_register_stock(scene);
    argand_scene_register_graph(scene);
    argand_scene_register_spatial(scene);
    argand_scene_register_simulation(scene);
    (void)argand_scene_set_shader_painter(scene, argand_kit_app_painter());
    if (project && project->feed[0]) {
        ExampleFeed *opened = example_feed_open(project->feed, scene, project->columns, project->rows);
        if (feed) *feed = opened;
        else example_feed_close(opened);
    }
    return scene;
}

static ArgandResult player_prepare(void *context, ArgandScene *scene, const char *screen)
{
    (void)context;
    (void)screen;
    argand_scene_register_graph(scene);
    argand_scene_register_spatial(scene);
    argand_scene_register_simulation(scene);
    (void)argand_scene_set_shader_painter(scene, argand_kit_app_painter());
    return ARGAND_RESULT_OK;
}

ArgandSceneProject *stage_player(const char *document, char *why, size_t capacity)
{
    const ArgandSceneProjectOptions options = {.scene = {.values = 1024, .triggers = PROJECT_SCREEN_RULES + 32}, .prepare = player_prepare};
    ArgandSceneProject *player = NULL;
    if (capacity) why[0] = 0;
    return argand_scene_project_create(NULL, (ArgandByteView){document, strlen(document)}, &options, &player, why, capacity) == ARGAND_RESULT_OK ? player : NULL;
}

ArgandSceneFeedOptions stage_clock(double since)
{
    /* The clock shows the time of day, or in a headless run midnight, 1 January 1970, plus the scene's time. */
    ArgandSceneFeedOptions clock = {0};
    if (!pinned_clock) {
        const time_t wall = time(NULL);
        struct tm utc;
        if (gmtime_r(&wall, &utc)) {
            utc.tm_isdst = -1;
            clock.utc_offset_seconds = (int32_t)difftime(wall, mktime(&utc));
        }
        clock.wall_seconds = (int64_t)wall - (int64_t)since;
    }
    return clock;
}

bool stage_feeds(const Project *project, double since, ArgandSceneFeeds **out)
{
    char *feeds = project_feeds(project);
    const ArgandSceneFeedOptions clock = stage_clock(since);
    *out = NULL;
    const bool read = !feeds || argand_scene_feeds_create(NULL, (ArgandByteView){feeds, strlen(feeds)}, &clock, out) == ARGAND_RESULT_OK;
    free(feeds);
    return read;
}

/* A number for a text: the same for the same text. */
static uint64_t number_for(const char *text)
{
    uint64_t n = 14695981039346656037u;
    for (; *text; ++text) n = (n ^ (unsigned char)*text) * 1099511628211u;
    return n;
}

/* The longest id of a piece or a part that text starts with: an id may hold a dot, as the path after it does. */
static size_t id_at_start(const Project *project, const char *text)
{
    size_t longest = 0;
    for (int i = 0; i < project->count; ++i)
        for (int k = -1; k < project->pieces[i].part_count; ++k) {
            char id[64];
            if (k < 0) snprintf(id, sizeof id, "%s", project->pieces[i].id);
            else command_op_id(project->pieces[i].parts[k], NULL, 0, id, sizeof id);
            const size_t n = strlen(id);
            if (n > longest && !strncmp(text, id, n) && strchr(".:[", text[n])) longest = n;
        }
    return longest ? longest : strcspn(text, ".:[");
}

/* One refusal of the scene in a person's words: "trigger 2.commands[0].foreground: Invalid color" is "set foreground of
 * words, as a rule of paint says: Invalid color." */
static void refusal_words(const Project *project, const char *error, int length, char *out, size_t capacity)
{
    char text[400], words[300] = "";
    snprintf(text, sizeof text, "%.*s", length, error);
    char *at = text;
    int number = 0, used = 0;
    if (sscanf(at, "schedule %d%n", &number, &used) == 1 && used) {
        snprintf(words, sizeof words, "make timed change %d", number);
        at += used;
        if (!strncmp(at, ": element ", 10)) at += 2;
    } else if (sscanf(at, "trigger %d%n", &number, &used) == 1 && used) {
        if (!project_rule_words(project, number, words, sizeof words)) snprintf(words, sizeof words, "follow rule %d", number);
        at += used;
    }
    if (!strncmp(at, "element ", 8)) {
        const size_t id = id_at_start(project, at + 8);
        const char *path = at + 8 + id;
        const int field = *path == '.' ? (int)strcspn(path + 1, ":") : 0;
        snprintf(words, sizeof words, "change %.*s%s%.*s", field, path + 1, field ? " of " : "", (int)id, at + 8);
        at += 8 + id;
    }
    const char *why = strstr(at, ": ");
    why = why ? why + 2 : at;
    snprintf(out, capacity, "%s%s%s%s", words[0] ? words : "go on", *why ? ": " : "", why, *why && why[strlen(why) - 1] == '.' ? "" : ".");
}

void stage_tell(Studio *studio, const char *error, double from, double to, bool stopped)
{
    char said[sizeof studio->status] = "";
    size_t used = 0;
    /* Several are told one after the other. */
    for (const char *one = error; one && used < sizeof said - 1;) {
        const char *next = strstr(one, "; schedule ");
        char words[480];
        refusal_words(&studio->project, one, next ? (int)(next - one) : (int)strlen(one), words, sizeof words);
        const int n = snprintf(said + used, sizeof said - used, "%s%s", used ? " It could not " : "", words);
        used += n > 0 ? (size_t)n : 0;
        one = next ? next + 2 : NULL;
    }
    /* A long step, as when the time is moved by hand, says only by when. */
    const bool by = to - from > 0.25;
    studio_status(studio, true, "%s %.1f s the screen could not %.480s%s", by ? "By" : "At", by || !stopped ? to : from, said, stopped && !by ? " The time stopped there." : "");
}

/* What the scene dropped and went on without: each told once, until the design changes. The timeline going round builds
 * the scene again, and the same come again at every turn, together where a frame was long. */
static void tell_dropped(Studio *studio, const char *error, double from)
{
    char fresh[sizeof studio->dropped] = "";
    for (const char *one = error[0] ? error : NULL; one;) {
        const char *next = strstr(one, "; schedule ");
        char line[sizeof studio->dropped + 2];
        snprintf(line, sizeof line, "\n%.*s\n", next ? (int)(next - one) : (int)strlen(one), one);
        if (!strstr(studio->dropped_told, line)) {
            const size_t told = strlen(studio->dropped_told), more = strlen(line), used = strlen(fresh);
            if (told + more < sizeof studio->dropped_told) memcpy(studio->dropped_told + told, line, more + 1);
            snprintf(fresh + used, sizeof fresh - used, "%s%.*s", used ? "; " : "", (int)more - 2, line + 1);
        }
        one = next ? next + 2 : NULL;
    }
    if (fresh[0]) stage_tell(studio, fresh, from, studio->playhead, false);
}

/* The screen's script, after its commands, as the Gallery's player plays it, from step *next up to until: an advance goes
 * to its time (one past until waits there), a render draws a frame, and text and paste go to what has the focus, after
 * a frame. The scene's clock runs only forward, so a playhead put back builds the scene again and the script with it. */
static ArgandResult script_play(const Project *project, ArgandScene *scene, ArgandTimeUs until, int *next)
{
    if (!project->script) return ARGAND_RESULT_OK;
    ArgandJson *j = NULL;
    if (argand_json_parse(NULL, (ArgandByteView){project->script, strlen(project->script)}, &sj_limits, &j, NULL) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandCellSize size = {(uint32_t)project->columns, (uint32_t)project->rows};
    ArgandResult r = ARGAND_RESULT_OK;
    int index = 0;
    for (uint32_t step = argand_json_first(j, 0); step != ARGAND_JSON_NONE && !r; step = argand_json_after(j, 0, step), ++index) {
        if (index < *next) continue;
        const uint32_t member = argand_json_first(j, step);
        if (member == ARGAND_JSON_NONE) { r = ARGAND_RESULT_INVALID_ARGUMENT; break; }
        char name[16] = "";
        (void)argand_json_string(j, member, name, sizeof name, NULL);
        const ArgandJsonToken *value = argand_json_token(j, member + 1);
        if (!strcmp(name, "advance")) {
            if (value->number > (double)until) break;
            r = argand_scene_advance(scene, (ArgandTimeUs)value->number, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL);
        } else {
            const ArgandFrame *frame;
            r = argand_kit_scene_render(scene, size, &frame);
            if (!r && strcmp(name, "render")) {
                const size_t room = (size_t)(value->end - value->start) + 1;
                char *text = malloc(room);
                size_t n = 0;
                if (!text || argand_json_string(j, member + 1, text, room, &n) != ARGAND_RESULT_OK) r = ARGAND_RESULT_INVALID_ARGUMENT;
                else {
                    const ArgandEvent event = {.kind = name[0] == 't' ? ARGAND_EVENT_TEXT : ARGAND_EVENT_PASTE, .at = argand_scene_time(scene),
                                               .data = {.text = {text, n}}};
                    ArgandDispatchResult routed;
                    r = argand_scene_dispatch(scene, &event, (ArgandByteView){0}, NULL, &routed);
                }
                free(text);
            }
        }
        if (!r) *next = index + 1;
    }
    argand_json_destroy(j);
    return r;
}

/* What a scene of the project begins with: the fields the screens share, each with its first value, and then the steps of
 * the screen in view. */
static bool stage_begin(ArgandScene *scene, const Project *project, const char *steps, char *defines)
{
    if (project_is_wide(project)) {
        char *shared = defines ? defines : project_shared_defines(project);
        const bool ok = shared && (!strcmp(shared, "[]") || argand_scene_command(scene, (ArgandByteView){shared, strlen(shared)}) == ARGAND_RESULT_OK);
        free(shared);
        if (!ok) return false;
    }
    return argand_scene_command(scene, (ArgandByteView){steps, strlen(steps)}) == ARGAND_RESULT_OK;
}

/* Build the scene from nothing. On failure the previous scene stays on the stage. */
void stage_rebuild(Studio *studio)
{
    studio->rebuild = false;
    ExampleFeed *feed = NULL;
    ArgandScene *scene = stage_scene(&studio->project, &feed);
    char *tables = NULL, *steps = tables_split(project_steps(&studio->project), studio->project.shared, &tables);
    bool ok = scene && steps && stage_begin(scene, &studio->project, steps, project_is_wide(&studio->project) ? flow_defines(studio) : NULL);
    if (!ok) snprintf(studio->scene_error, sizeof studio->scene_error, "%s", scene ? argand_scene_error(scene) : "no scene");
    const uint64_t design = steps ? number_for(steps) : 0;
    free(steps);
    char dropped[sizeof studio->dropped] = "";
    int script_next = 0;
    if (ok && script_play(&studio->project, scene, playhead_us(studio), &script_next) != ARGAND_RESULT_OK) {
        ok = false;
        snprintf(studio->scene_error, sizeof studio->scene_error, "its script: %s", argand_scene_error(scene));
    }
    if (ok) {
        const ArgandTimeUs at = playhead_us(studio);
        ok = argand_scene_advance(scene, at, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) == ARGAND_RESULT_OK;
        if (!ok) snprintf(studio->scene_error, sizeof studio->scene_error, "%s", argand_scene_error(scene));
        else snprintf(dropped, sizeof dropped, "%s", argand_scene_error(scene));
    }
    if (ok) {
        /* A screen the scene takes but cannot draw is refused too: the stage would only go blank. */
        const ArgandFrame *frame;
        const ArgandResult drawn = argand_kit_scene_render(scene, (ArgandCellSize){(uint32_t)studio->project.columns, (uint32_t)studio->project.rows}, &frame);
        ok = drawn == ARGAND_RESULT_OK;
        if (!ok) snprintf(studio->scene_error, sizeof studio->scene_error, "the scene takes it but cannot draw it (result %d)", (int)drawn);
    }
    if (!ok) {
        example_feed_close(feed);
        if (scene) argand_scene_destroy(scene);
        free(tables);
        return;
    }
    free(studio->tables);
    studio->tables = tables;
    flow_scene(studio);
    example_feed_close(studio->example);
    studio->example = feed;
    if (studio->scene) argand_scene_destroy(studio->scene);
    studio->scene = scene;
    studio->script_next = script_next;
    if (design != studio->scene_design) studio->dropped_told[0] = 0;
    studio->scene_design = design;
    studio->scene_stuck = false;
    memcpy(studio->dropped, dropped, sizeof dropped);
    /* The live data starts over with the scene. */
    argand_scene_feeds_destroy(studio->feeds);
    studio->feeds = NULL;
    const bool read = stage_feeds(&studio->project, studio->playhead, &studio->feeds);
    studio->feeds_failed = !read;
    if (!read) studio_status(studio, true, "the live data is not valid: every entry needs op, id, field and a known source");
    studio->frame = NULL;
    studio->scene_seconds = studio->playhead;
    studio->scene_error[0] = 0;
}

bool stage_accepts(const Project *project, double seconds, char *why, size_t capacity)
{
    ArgandScene *scene = stage_scene(project, NULL);
    char *steps = tables_split(project_steps(project), project->shared, NULL);
    bool ok = scene && steps && stage_begin(scene, project, steps, NULL);
    int script_next = 0;
    ok = ok && script_play(project, scene, (ArgandTimeUs)(seconds * 1e6), &script_next) == ARGAND_RESULT_OK;
    ok = ok && argand_scene_advance(scene, (ArgandTimeUs)(seconds * 1e6), ARGAND_MOTION_FULL) == ARGAND_RESULT_OK;
    const ArgandFrame *frame;
    ArgandResult drawn = ARGAND_RESULT_OK;
    if (ok) ok = (drawn = argand_kit_scene_render(scene, (ArgandCellSize){(uint32_t)project->columns, (uint32_t)project->rows}, &frame)) == ARGAND_RESULT_OK;
    if (!ok && why) {
        if (drawn != ARGAND_RESULT_OK) snprintf(why, capacity, "the scene takes it but cannot draw it (result %d)", (int)drawn);
        else snprintf(why, capacity, "%s", scene ? argand_scene_error(scene) : "no scene");
    }
    free(steps);
    if (scene) argand_scene_destroy(scene);
    return ok;
}

bool stage_command(Studio *studio, const char *json)
{
    if (!studio->scene) return false;
    if (argand_scene_command(studio->scene, (ArgandByteView){json, strlen(json)}) == ARGAND_RESULT_OK) return true;
    snprintf(studio->scene_error, sizeof studio->scene_error, "%s", argand_scene_error(studio->scene));
    return false;
}

void edit_record(Studio *studio)
{
    if (studio->holding) studio->held = true;
    else history_push(&studio->history, &studio->project);
    studio->unsaved = studio->edited = true;
    studio->code_stale = true;
}

void edits_hold(Studio *studio)
{
    edits_release(studio);
    studio->holding = true;
}

void edits_release(Studio *studio)
{
    studio->holding = false;
    if (studio->held) history_push(&studio->history, &studio->project);
    studio->held = false;
}

char *edits_mark(const Studio *studio)
{
    return history_text(&studio->history, 0);
}

bool edits_at(const Studio *studio, const char *mark)
{
    char *now = mark ? history_text(&studio->history, 0) : NULL;
    const bool at = !now || !strcmp(now, mark);
    free(now);
    return at;
}

void edits_back(Studio *studio, const char *mark)
{
    edits_release(studio);
    if (edits_at(studio, mark)) return;
    History *history = &studio->history;
    int back = 1;
    for (; back < history->at; ++back) {
        char *then = history_text(history, back);
        const bool same = then && !strcmp(then, mark);
        free(then);
        if (same) break;
    }
    char error[64];
    /* More edits than are kept: the mark itself still has it, as an edit of its own. */
    if (back >= history->at) { if (project_load(&studio->project, mark, error, sizeof error)) { studio->rebuild = true; edit_record(studio); } return; }
    history->at -= back - 1;
    studio_undo(studio, false);
}

void scene_words(const char *error, const char *what, char *out, size_t capacity)
{
    /* Where it was: "$[3].foreground: " is the third command's foreground. The number is Argand Stage's own business. */
    char where[96] = "";
    const char *says = error;
    if (error[0] == '$') {
        const char *end = strstr(error, ": ");
        if (end) {
            const char *from = error + 1;
            if (*from == '[') from = strchr(from, ']') ? strchr(from, ']') + 1 : from;
            if (*from == '.') ++from;
            snprintf(where, sizeof where, "%.*s", (int)(end > from ? end - from : 0), from);
            says = end + 2;
        }
    }
    static const char *const words[][2] = {
        {"Invalid color", "that colour cannot be shown: a channel is past its range, or its gamut is reject and the screen does not have it"},
        {"Invalid expression", "it does not take that movement"},
        {"Invalid glyph", "it takes one character that fills one cell"},
        {"Invalid string", "it does not take that text"},
        {"Required field missing", "it needs a value"},
        {"Number out of range", "that number is past what it takes"},
        {"Number required", "it takes a number"},
        {"Integer required", "it takes a whole number"},
        {"String length out of range", "that text is too short or too long for it"},
        {"String required", "it takes text"},
        {"Object required", "it has parts of its own: set those"},
        {"Member count out of range", "it holds fewer, or more, entries than that"},
        {"Unknown field", "this kind of piece does not have it"},
        {"Unknown choice", "that is not one of its choices"},
        {"Unknown resource", "it names something the screen does not have"},
        {"Unknown resource: create dependencies before consumers", "it names something the screen does not have"},
        {"Resource of another kind", "what it names is of another kind"},
        {"Resource capacity reached", "the screen holds no more resources"},
        {"Resources depend on it: remove them first", "another resource uses it: change that one first"},
        {"Elements use it: remove consumers before resources", "a piece uses it: change that piece first"},
        {"Element arguments too large", "it is too much for one piece"},
        {"Element rejected its options", "it does not go with the other options of the piece"},
        {"Operation failed", "it does not go with the other options of the piece"},
        {"Bound value rejected", "it does not take that value"},
        {"Mesh rejected", "a face names a corner that is not there: change or remove that face first"},
        {"Cell art rejected", "the drawing could not be read"},
    };
    const char *plain = NULL;
    for (size_t i = 0; i < sizeof words / sizeof words[0] && !plain; ++i) if (!strcmp(says, words[i][0])) plain = words[i][1];
    /* The place is said when it is not the thing that was being changed. */
    const size_t room = strlen(what), length = strlen(where);
    const bool same = !length || (length >= room && !strcmp(where + length - room, what));
    char first[4] = "";
    if (!plain) {
        /* A sentence of the scene's own goes on after the colon. */
        plain = says;
        if (says[0] >= 'A' && says[0] <= 'Z' && says[1] >= 'a' && says[1] <= 'z') { first[0] = (char)(says[0] | 0x20); ++plain; }
    }
    snprintf(out, capacity, "%s%s%s%s", same ? "" : where, same ? "" : ": ", first, plain);
}

bool stage_try(Studio *studio, void (*apply)(Studio *studio, void *context), void *context, const char *what)
{
    Project before = {0};
    project_copy(&before, &studio->project);
    apply(studio, context);
    stage_rebuild(studio);
    if (studio->scene_error[0]) {
        char words[sizeof studio->scene_error + 120];
        scene_words(studio->scene_error, what, words, sizeof words);
        /* What a picture's file is refused for is a sentence with its own full stop. */
        const size_t length = strlen(words);
        studio_status(studio, true, "%s: %s%s Nothing was changed.", what, words, length && words[length - 1] == '.' ? "" : ".");
        project_clear(&studio->project);
        studio->project = before;
        studio->scene_error[0] = 0;
        stage_rebuild(studio);
        return false;
    }
    project_clear(&before);
    timeline_settle(studio);
    edit_record(studio);
    return true;
}

void stage_update(Studio *studio, ArgandTimeUs now)
{
    if (studio->playing) {
        const double loop = studio->project.seconds > 0.25 ? studio->project.seconds : 0.25;
        double at = studio->play_from + (double)(now - studio->play_from_wall) / 1e6;
        if (at >= loop) {
            /* Around again: the scene's clock only runs forward, so it starts over. */
            at -= loop * (double)(long)(at / loop);
            studio->play_from = at;
            studio->play_from_wall = now;
            studio->rebuild = true;
        }
        studio->playhead = at;
    }
    if (studio->playhead + 1e-9 < studio->scene_seconds) studio->rebuild = true;
    if (studio->rebuild || !studio->scene) stage_rebuild(studio);
    if (!studio->scene) return;
    /* Past the last field of the screen in use Tab goes on to Argand Stage's own things. */
    if (studio->interact) argand_kit_keyboard_tree(argand_scene_tree(studio->scene), !argand_kit_keyboard().tab_off);
    /* A screen just opened: what changed in its components since it was saved reaches what was placed from them. */
    if (studio->follow_due) { studio->follow_due = false; (void)pack_follow(studio); }
    if (studio->example) {
        example_feed_run(studio->example, playhead_us(studio));
        if (example_feed_error(studio->example)[0] && !studio->feeds_failed) {
            studio->feeds_failed = true;
            studio_status(studio, true, "the screen's feed was refused: %s", example_feed_error(studio->example));
        }
    }
    if (studio->feeds && argand_scene_feeds_run(studio->feeds, studio->scene, playhead_us(studio)) != ARGAND_RESULT_OK && !studio->feeds_failed) {
        studio->feeds_failed = true;
        studio_status(studio, true, "live data was refused: %s", argand_scene_feeds_error(studio->feeds));
    }
    flow_step(studio, now);
    const double from = studio->scene_seconds;
    /* The script's steps the playhead has reached. */
    if (studio->project.script && script_play(&studio->project, studio->scene, playhead_us(studio), &studio->script_next) != ARGAND_RESULT_OK &&
        !studio->feeds_failed) {
        studio->feeds_failed = true;
        studio_status(studio, true, "the screen's script was refused: %s", argand_scene_error(studio->scene));
    }
    /* A moment it could not go to, with the time set there by hand, is not tried again at every frame. */
    if (studio->scene_stuck && !studio->playing && studio->playhead == studio->stuck_at) {
        /* the scene stands at the last moment it could reach */
    } else if (argand_scene_advance(studio->scene, playhead_us(studio), argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) == ARGAND_RESULT_OK) {
        studio->scene_seconds = studio->playhead;
        studio->scene_stuck = false;
        tell_dropped(studio, studio->dropped, 0.0);
        studio->dropped[0] = 0;
        tell_dropped(studio, argand_scene_error(studio->scene), from);
    } else {
        /* The scene stands where it last could. A timeline that was playing stands there with it, and the scene is built
         * again without what was about to happen; one set by hand stays where it was put, for the design to be mended
         * there. A design the scene refused has an older scene on the stage, and the line at the bottom says that. */
        const bool stopped = studio->playing, again = studio->scene_stuck;
        const double tried = studio->playhead;
        studio->scene_seconds = (double)argand_scene_time(studio->scene) / 1e6;
        if (!studio->scene_error[0]) stage_tell(studio, argand_scene_error(studio->scene), studio->scene_seconds, tried, stopped);
        if (stopped) {
            studio->playing = false;
            studio->playhead = studio->scene_seconds;
            studio->rebuild = !again && !studio->scene_error[0];
        }
        studio->stuck_at = studio->playhead;
        studio->scene_stuck = true;
    }
    const ArgandCellSize size = {(uint32_t)studio->project.columns, (uint32_t)studio->project.rows};
    if (argand_kit_scene_render(studio->scene, size, &studio->frame) != ARGAND_RESULT_OK) studio->frame = NULL;
}
