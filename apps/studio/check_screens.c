/* argand-stage --check-screens: what a project of several screens keeps, without a window. */
#include "studio.h"

#include <argand/scene_project.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;

static bool is(bool good, const char *what)
{
    printf("%-6s %s\n", good ? "ok" : "FAILED", what);
    if (!good) ++failed;
    return good;
}

static void label_put(Project *project, const char *text)
{
    char fields[120];
    snprintf(fields, sizeof fields, "{\"text\":\"%s\"}", text);
    if (project->count) (void)piece_set_fields(&project->pieces[0], fields);
    else (void)project_add(project, "label", fields, 2, 2, 20, 1);
}

static bool label_is(const Project *project, const char *text)
{
    char fields[120];
    snprintf(fields, sizeof fields, "{\"text\":\"%s\"}", text);
    return project->count == 1 && !strcmp(project->pieces[0].fields, fields);
}

/* The project as a file, read again and written again. */
static bool comes_back(const Project *project)
{
    char why[240] = "", *text = project_save(project), *again = NULL;
    Project read = {0};
    const bool ok = text && project_load(&read, text, why, sizeof why) && (again = project_save(&read)) && !strcmp(text, again);
    if (!ok) printf("       %s\n       %s\n       %s\n", why, text ? text : "-", again ? again : "-");
    project_clear(&read);
    free(text);
    free(again);
    return ok;
}

/* That the player takes the project, and draws it. */
static ArgandSceneProject *player_of(const Project *project)
{
    char why[300] = "", *text = project_screens_document(project);
    ArgandSceneProject *player = NULL;
    const ArgandResult r = text ? argand_scene_project_create(NULL, (ArgandByteView){text, strlen(text)}, NULL, &player, why, sizeof why) : ARGAND_RESULT_ALLOCATION_FAILED;
    if (r) printf("       %d %s\n       %s\n", (int)r, why, text ? text : "-");
    free(text);
    return player;
}

static void one_screen(void)
{
    static Project project;
    project_init(&project, "One", 60, 12, 1);
    label_put(&project, "alone");
    char *before = project_save(&project);
    is(before && strstr(before, "\"argand.project.v2\"") != NULL && !project_is_wide(&project), "a project of one screen is saved as it was before");
    is(project_widen(&project) && !project_is_wide(&project), "one of several screens with one is not more than that");
    char *after = project_save(&project);
    is(before && after && !strcmp(before, after), "and its file is the same, byte for byte");
    is(project_screen_add(&project, "Second", false) && project_is_wide(&project), "a second screen makes it the third version");
    char *wide = project_save(&project);
    is(wide && strstr(wide, "\"argand.project.v3\"") != NULL && strstr(wide, "\"needs\":[\"screens\"]") != NULL, "which says so, and what it needs");
    is(comes_back(&project), "and comes back from its file");
    is(project_screen_remove(&project, 1) && !project_is_wide(&project) && label_is(&project, "alone"), "without the second it is as before");
    char *back = project_save(&project);
    is(before && back && !strcmp(before, back), "with the same file as before");
    is(!project_screen_remove(&project, 0), "the only screen cannot be taken away");
    free(before); free(after); free(wide); free(back);
    project_clear(&project);
}

static void several(void)
{
    static Project project, other;
    project_init(&project, "Several", 60, 12, 1);
    label_put(&project, "first");
    is(project_screen_add(&project, "Second", false) && project.screen_at == 1 && project.count == 0, "a new screen is empty and in view");
    label_put(&project, "second");
    is(project_screen_add(&project, "Second", true) && label_is(&project, "second"), "a copy has what the one in view has");
    is(!strcmp(project.screens[2].id, "second-2"), "and an id of its own");
    is(project_screen_show(&project, 0) && label_is(&project, "first"), "each keeps what is on it");
    is(project_screen_reorder(&project, 0, 1) == 1 && project.screen_at == 1 && project.opens == 1, "moved down the list it stays in view, and the one it opens with");
    is(!project_screen_show(&project, 3) && !project_screen_show(&project, -1), "one that is not there does not come");
    is(project_list_put(&project.moves, 0, "{\"id\":\"m1\",\"from\":\"screen-1\",\"to\":\"second\",\"starts\":[{\"kind\":\"key\",\"key\":\"b\"}],\"transition\":{\"name\":\"circular-iris\",\"durationUs\":400000},"
                                            "\"back\":{\"starts\":[{\"kind\":\"key\",\"key\":\"escape\"}]}}"), "a move is added");
    is(project_list_put(&project.moves, 1, "{\"id\":\"m2\",\"from\":\"second\",\"to\":\"second-2\",\"starts\":[{\"kind\":\"after\",\"us\":2000000}]}"), "and another");
    is(project_list_put(&project.moves, 2, "{\"id\":\"m3\",\"from\":\"second-2\",\"to\":\"screen-1\",\"starts\":[{\"kind\":\"when\",\"is\":{\"greaterThan\":[{\"path\":\"/shared/wind\"},40]}}],"
                                            "\"when\":{\"lessThan\":[{\"path\":\"/shared/wind\"},50]}}"), "and one that a value starts, only while another condition holds");
    is(project_list_put(&project.shared, 0, "{\"id\":\"wind\",\"name\":\"Wind\",\"kind\":\"number\",\"low\":0,\"high\":60,\"first\":12,\"by\":\"program\"}"), "and a shared field");
    char why[300] = "";
    if (!is(project_lists_check(&project, why, sizeof why), "all of which holds together")) printf("       %s\n", why);
    is(comes_back(&project), "and comes back from its file");
    ArgandSceneProject *player = player_of(&project);
    if (is(player != NULL, "the player takes it")) {
        const ArgandFrame *frame;
        uint64_t generation;
        const ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = 1000, .data.key = {.key = 'b', .state = ARGAND_KEY_PRESS}}, escape = {.kind = ARGAND_EVENT_KEY, .at = 900000, .data.key = {.key = ARGAND_KEY_ESCAPE, .state = ARGAND_KEY_PRESS}};
        ArgandDispatchResult result;
        is(!argand_scene_project_render(player, &frame, &generation), "and draws it");
        is(!strcmp(argand_scene_project_screen(player), "screen-1"), "it opens with the screen it says");
        is(!argand_scene_project_dispatch(player, &key, (ArgandByteView){0}, NULL, &result) && !argand_scene_project_advance(player, 800000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "second"), "the key goes to the second");
        is(!argand_scene_project_dispatch(player, &escape, (ArgandByteView){0}, NULL, &result) && !argand_scene_project_advance(player, 1700000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "screen-1"), "and escape back");
        is(!argand_scene_project_dispatch(player, &(ArgandEvent){.kind = ARGAND_EVENT_KEY, .at = 1800000, .data.key = {.key = 'b', .state = ARGAND_KEY_PRESS}}, (ArgandByteView){0}, NULL, &result) &&
           !argand_scene_project_advance(player, 2300000, ARGAND_MOTION_FULL) && !argand_scene_project_advance(player, 3000000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "second"), "there again, it waits");
        /* It arrived with the picture at 2.3 seconds. */
        is(!argand_scene_project_advance(player, 4290000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "second"), "not a moment early");
        is(!argand_scene_project_advance(player, 4300000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "second-2"), "and goes on by itself after two seconds");
        is(!argand_scene_project_set(player, "wind", (ArgandByteView){"55", 2}) && !argand_scene_project_advance(player, 5500000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "second-2"), "above both limits the third move does not start");
        is(!argand_scene_project_set(player, "wind", (ArgandByteView){"45", 2}) && !argand_scene_project_advance(player, 6500000, ARGAND_MOTION_FULL) && !strcmp(argand_scene_project_screen(player), "screen-1"), "between them it does");
        argand_scene_project_destroy(player);
    }
    project_init(&other, "Harbour", 60, 12, 2);
    label_put(&other, "brought");
    is(project_list_put(&other.shared, 0, "{\"id\":\"wind\",\"kind\":\"number\",\"by\":\"program\"}"), "another project has a field of the same id");
    is(project_command_put(&other, 0, "{\"op\":\"define\",\"path\":\"/x\",\"value\":\"/shared/wind\"}"), "and a screen that names it");
    is(project_screens_bring(&project, &other) == 1 && project.screen_count == 4 && !strcmp(project.screens[3].name, "Harbour"), "its screen comes in under its name");
    is(project_list_find(project.shared, "wind-2") == 1 && strstr(project.screens[3].body->text, "\"/shared/wind-2\"") != NULL, "and its field under another id, on the screen too");
    is(project_list_count(other.shared) == 1 && other.count == 1, "the other project is as it was");
    is(project_screen_find(&project, "second") == 0 && project_screen_remove(&project, 0) && project_list_count(project.moves) == 1 && project_list_find(project.moves, "m3") == 0, "a screen goes with the moves to it and from it, and the one between two others stays");
    is(comes_back(&project), "what is left comes back from its file");
    project_clear(&project);
    project_clear(&other);
}

static void undone(void)
{
    static Project project;
    static History history;
    project_init(&project, "Many", 60, 12, 1);
    label_put(&project, "screen 1");
    history_push(&history, &project);
    for (int i = 2; i <= PROJECT_SCREENS; ++i) {
        char name[24];
        snprintf(name, sizeof name, "Screen %d", i);
        if (!project_screen_add(&project, name, false)) is(false, "24 screens fit");
        label_put(&project, name);
        /* Something large on each, as a picture is. */
        const size_t n = 200000;
        char *big = malloc(n + 80);
        if (!big) { is(false, "memory"); return; }
        const int head = snprintf(big, 80, "{\"op\":\"define\",\"path\":\"/big%d\",\"value\":[0", i);
        size_t at = (size_t)head;
        while (at < n) { memcpy(big + at, ",0", 2); at += 2; }
        memcpy(big + at, "]}", 3);
        if (!project_command_put(&project, 0, big)) is(false, "a large command");
        free(big);
    }
    is(project.screen_count == PROJECT_SCREENS && !project_screen_add(&project, "One more", false), "24 screens and no more");
    history_clear(&history);
    history_push(&history, &project);
    for (int i = 0; i < PROJECT_UNDO; ++i) {
        char text[24];
        snprintf(text, sizeof text, "edit %d", i);
        if (!project_screen_show(&project, i % 2)) is(false, "a screen comes");
        label_put(&project, text);
        history_push(&history, &project);
    }
    is(history.count == PROJECT_UNDO, "128 edits are kept");
    const size_t bytes = history_bytes(&history);
    printf("       %zu bytes for %d steps of a project of 24 screens\n", bytes, history.count);
    is(bytes < PROJECT_UNDO_BYTES, "within what undo may keep");
    int undone = 0;
    while (history_undo(&history, &project)) ++undone;
    is(undone == PROJECT_UNDO - 1, "and all but the oldest are undone");
    is(project.screen_count == PROJECT_SCREENS && label_is(&project, "edit 1") == false, "the project is whole");
    int redone = 0;
    while (history_redo(&history, &project)) ++redone;
    is(redone == PROJECT_UNDO - 1 && project.screen_at == 1 && label_is(&project, "edit 127"), "and done again, on the screen it was on");
    is(project_screen_show(&project, 5) && history_undo(&history, &project) && project.screen_at == 1 && label_is(&project, "edit 125"), "undo shows the screen something changed on");
    char *text = history_text(&history, 0), *saved = project_save(&project);
    is(text && saved && !strcmp(text, saved), "a step is the file it was");
    free(text); free(saved);
    /* A screen with all that led to it, in one step. */
    const char *move = "{\"id\":\"m1\",\"from\":\"screen-1\",\"to\":\"screen-3\"}";
    is(project_list_put(&project.moves, 0, move), "a move");
    history_push(&history, &project);
    is(project_screen_remove(&project, project_screen_find(&project, "screen-3")) && !project.moves, "goes with its screen");
    history_push(&history, &project);
    is(history_undo(&history, &project) && project_screen_find(&project, "screen-3") == 2 && project_list_count(project.moves) == 1, "and one undo brings both back");
    history_clear(&history);
    is(history_bytes(&history) == 0, "nothing is kept of a history that is let go");
    project_clear(&project);
}

static void refused(void)
{
    static const struct { const char *file, *why; } files[] = {
        {"{\"schema\":\"argand.project.v3\",\"needs\":[\"screens\",\"worlds\"],\"screens\":[{\"id\":\"a\"}]}", "it needs worlds"},
        {"{\"schema\":\"argand.project.v3\",\"needs\":\"worlds\",\"screens\":[{\"id\":\"a\"}]}", "not a list"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"}],\"weather\":1}", "weather"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\",\"weather\":1}]}", "weather"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\",\"elements\":[{\"id\":\"x\",\"op\":\"label\",\"weather\":1}]}]}", "weather"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[]}", "no list of screens"},
        {"{\"schema\":\"argand.project.v3\"}", "no list of screens"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"},{\"id\":\"a\"}]}", "the id of another"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"any\"}]}", "no id"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"}],\"opens\":\"b\"}", "opens with a screen that is not there"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"},{\"id\":\"b\"}],\"moves\":[{\"id\":\"m\",\"from\":\"a\",\"to\":\"c\"}]}", "c"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"},{\"id\":\"b\"}],\"moves\":[{\"id\":\"m\",\"from\":\"a\",\"to\":\"b\",\"starts\":[{\"kind\":\"wish\"}]}]}", "ways to start"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"},{\"id\":\"b\"}],\"moves\":[{\"id\":\"m\",\"from\":\"any\",\"to\":\"b\",\"starts\":[{\"kind\":\"clicked\",\"part\":\"x\"}]}]}", "any screen"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"},{\"id\":\"b\"}],\"moves\":[{\"id\":\"m\",\"from\":\"a\",\"to\":\"b\",\"starts\":[{\"kind\":\"after\",\"us\":0}]}]}", "a time"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"}],\"shared\":[{\"id\":\"x\",\"kind\":\"weather\",\"by\":\"program\"}]}", ""},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"}],\"shared\":[{\"id\":\"x\",\"kind\":\"text\",\"by\":\"screens\",\"from\":{\"screen\":\"b\",\"part\":\"p\",\"event\":\"activated\",\"take\":\"text\"}}]}", "a screen that is not there"},
        {"{\"schema\":\"argand.project.v3\",\"screens\":[{\"id\":\"a\"}],\"viewport\":{\"columns\":0,\"rows\":4}}", ""},
        {"{\"schema\":\"argand.project.v4\",\"screens\":[{\"id\":\"a\"}]}", ""},
    };
    static Project project;
    project_init(&project, "Kept", 60, 12, 1);
    label_put(&project, "kept");
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) {
        char why[300] = "", what[420];
        const bool took = project_load(&project, files[i].file, why, sizeof why);
        snprintf(what, sizeof what, "refused: %s", took ? files[i].file : why);
        is(!took && why[0] && strstr(why, files[i].why) && label_is(&project, "kept"), what);
    }
    SjBuffer many = {0};
    sj_puts(&many, "{\"schema\":\"argand.project.v3\",\"screens\":[");
    for (int i = 0; i < PROJECT_SCREENS + 1; ++i) sj_printf(&many, "%s{\"id\":\"s%d\"}", i ? "," : "", i);
    sj_puts(&many, "]}");
    char *text = sj_take(&many), why[300] = "";
    is(text && !project_load(&project, text, why, sizeof why) && strstr(why, "at most 24"), "refused: 25 screens");
    free(text);
    project_clear(&project);
}

int check_screens(void)
{
    failed = 0;
    one_screen();
    several();
    undone();
    refused();
    printf("%d failed\n", failed);
    return failed ? 1 : 0;
}

/* What a file is after it was read: as Argand Stage saves it, or as the player takes it. */
int check_file(const char *path, bool document)
{
    static Project project;
    FILE *file = fopen(path, "rb");
    if (!file) { fprintf(stderr, "%s cannot be read\n", path); return 1; }
    SjBuffer all = {0};
    char chunk[4096], why[300] = "";
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, file)) > 0) sj_put(&all, chunk, n);
    fclose(file);
    char *text = sj_take(&all);
    if (!text) { fprintf(stderr, "Out of memory.\n"); return 1; }
    const bool ok = project_load(&project, text, why, sizeof why);
    free(text);
    if (!ok) { fprintf(stderr, "refused: %s\n", why); return 1; }
    text = document ? project_screens_document(&project) : project_save(&project);
    if (!text) { fprintf(stderr, "Out of memory.\n"); return 1; }
    fputs(text, stdout);
    free(text);
    project_clear(&project);
    return 0;
}
