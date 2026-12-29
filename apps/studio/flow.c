/* The project's data on the stage (flow.h). */
#include "flow.h"

#include "connections.h"
#include "studio.h"
#include "tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Held { char path[96]; char *value; } Held;

typedef struct Flow {
    ArgandSceneProject *store;
    char *document;             /* the store was made from it */
    bool mocking;
    char at_case[16];
    ArgandTimeUs opened, now;   /* what connections bring goes by the clock of the Studio, and made up data by the time line */
    Held *held;                 /* what the scene of the stage has */
    int count, capacity;
    bool refused;
} Flow;

static const struct { const char *name, *words; } cases[] = {
    {"everyday", "An ordinary day"}, {"empty", "Nothing in it"}, {"one", "Only one"}, {"long", "Long texts"}, {"wide", "Wide characters"},
    {"missing", "One missing"}, {"late", "Nothing new"}, {"huge", "Huge numbers"}, {"below-zero", "Below zero"}, {"error", "Errors"}, {"burst", "A burst"},
};
enum { CASES = (int)(sizeof cases / sizeof *cases) };

int flow_case_at(const char *name, int *count)
{
    if (count) *count = CASES;
    for (int i = 0; i < CASES; ++i) if (!strcmp(cases[i].name, name)) return i;
    return 0;
}

const char *flow_case_name(int at) { return cases[(at % CASES + CASES) % CASES].name; }
const char *flow_case_words(int at) { return cases[(at % CASES + CASES) % CASES].words; }

bool flow_mocking(const Studio *studio) { return (studio->mock_safe || sj_yes_at(studio->project.mock, "on")) && mock_covers(&studio->project); }

const char *flow_case(const Studio *studio)
{
    char name[16];
    sj_text_at(studio->project.mock, "case", name, sizeof name);
    return cases[flow_case_at(name, NULL)].name;
}

void flow_mock(Studio *studio, bool on)
{
    if (!studio->project.mock) studio->project.mock = sj_dup("{}");
    sj_change(&studio->project.mock, "on", on ? "true" : "false");
    if (!on && !strcmp(studio->project.mock, "{\"on\":false}")) { free(studio->project.mock); studio->project.mock = NULL; }
    studio->mock_safe = studio->mock_safe && on;
    studio->rebuild = true;
    edit_record(studio);
}

void flow_case_put(Studio *studio, const char *name)
{
    if (!studio->project.mock) studio->project.mock = sj_dup("{}");
    sj_change_text(&studio->project.mock, "case", name);
    studio->rebuild = true;
    edit_record(studio);
}

/* ---- the store ---- */

static void held_clear(Flow *flow)
{
    for (int i = 0; i < flow->count; ++i) free(flow->held[i].value);
    flow->count = 0;
}

static void store_close(Flow *flow)
{
    argand_scene_project_destroy(flow->store);
    free(flow->document);
    flow->store = NULL;
    flow->document = NULL;
}

void flow_close(Studio *studio)
{
    Flow *flow = studio->flow;
    if (!flow) return;
    store_close(flow);
    held_clear(flow);
    free(flow->held);
    free(flow);
    studio->flow = NULL;
}

static ArgandTimeUs moment(const Studio *studio, const Flow *flow)
{
    return flow->mocking ? (ArgandTimeUs)(studio->playhead * 1e6 + 0.5) : flow->now - flow->opened;
}

ArgandSceneProject *flow_dress(const Studio *studio, ArgandSceneProject *player)
{
    if (player && studio->mock_safe) (void)argand_scene_project_mock(player, "", 0);
    return player;
}

/* The store of the project as it is now, at the present moment; NULL while nothing sets its data but its screens. */
ArgandSceneProject *flow_store(Studio *studio)
{
    const Project *project = &studio->project;
    const bool mocking = flow_mocking(studio);
    if (!project->shared || (!project->connections && !mocking)) {
        if (studio->flow) store_close(studio->flow);
        return NULL;
    }
    Flow *flow = studio->flow;
    if (!flow && !(flow = studio->flow = calloc(1, sizeof *flow))) return NULL;
    char *document = project_data_document(project);
    if (!document) return NULL;
    const bool same = flow->store && flow->mocking == mocking && !strcmp(flow->document, document);
    flow->mocking = mocking;
    const ArgandTimeUs at = moment(studio, flow);
    if (same && at >= argand_scene_project_time(flow->store)) free(document);
    else {
        char why[240];
        const bool live = !mocking && !flow->store;
        store_close(flow);
        flow->store = flow_dress(studio, stage_player(document, why, sizeof why));
        flow->document = document;
        if (!flow->store) { store_close(flow); return NULL; }
        if (live) flow->opened = flow->now;
        /* A store with real answers begins anew where the project changed; the answers are given to it again. */
        else if (!mocking) flow->opened = flow->now;
    }
    (void)argand_scene_project_advance(flow->store, moment(studio, flow), ARGAND_MOTION_REDUCED);
    return flow->store;
}

/* ---- into the scene ---- */

static Held *held_at(Flow *flow, const char *path)
{
    for (int i = 0; i < flow->count; ++i) if (!strcmp(flow->held[i].path, path)) return &flow->held[i];
    if (flow->count == flow->capacity) {
        const int capacity = flow->capacity ? flow->capacity * 2 : 64;
        Held *held = realloc(flow->held, (size_t)capacity * sizeof *held);
        if (!held) return NULL;
        flow->held = held;
        flow->capacity = capacity;
    }
    Held *held = &flow->held[flow->count++];
    memset(held, 0, sizeof *held);
    snprintf(held->path, sizeof held->path, "%s", path);
    return held;
}

/* Whether the scene has another value there than the one that is now; that one is noted. */
static bool differs(Flow *flow, const char *path, ArgandByteView value)
{
    Held *held = held_at(flow, path);
    if (!held || !value.count || (held->value && strlen(held->value) == value.count && !memcmp(held->value, value.data, value.count))) return false;
    free(held->value);
    if (!(held->value = malloc(value.count + 1))) return false;
    memcpy(held->value, value.data, value.count);
    held->value[value.count] = 0;
    return true;
}

typedef void (*FlowPath)(void *context, const char *path, bool table);

static void paths(const Project *project, FlowPath each, void *context)
{
    char id[64], kind[16], path[96];
    for (int i = 0, n = project_list_count(project->shared); i < n; ++i) {
        char *field = project_list_at(project->shared, i);
        sj_text_at(field, "id", id, sizeof id);
        sj_text_at(field, "kind", kind, sizeof kind);
        const bool table = !strcmp(kind, "table") || (!strcmp(kind, "numbers") && sj_number_at(field, "longest", 0) > 120);
        free(field);
        snprintf(path, sizeof path, "/shared/%s", id);
        each(context, path, table);
        snprintf(path, sizeof path, "/known/%s", id);
        each(context, path, false);
    }
    static const char *const parts[] = {"state", "age", "why"};
    for (int i = 0, n = project_list_count(project->connections); i < n; ++i) {
        char *one = project_list_at(project->connections, i);
        sj_text_at(one, "id", id, sizeof id);
        free(one);
        for (int k = 0; k < 3; ++k) { snprintf(path, sizeof path, "/source/%s/%s", id, parts[k]); each(context, path, false); }
    }
}

typedef struct Writing { Flow *flow; ArgandSceneProject *store; SjBuffer out; int count; const char *op; } Writing;

static void write_path(void *context, const char *path, bool table)
{
    Writing *w = context;
    if (table) return;
    const ArgandByteView value = argand_scene_project_value(w->store, path);
    if (!differs(w->flow, path, value)) return;
    sj_printf(&w->out, "%s{\"op\":\"%s\",\"path\":", w->count++ ? "," : "", w->op);
    sj_put_string(&w->out, path);
    sj_puts(&w->out, ",\"value\":");
    sj_put(&w->out, value.data, value.count);
    sj_puts(&w->out, "}");
}

char *flow_defines(Studio *studio)
{
    ArgandSceneProject *store = flow_store(studio);
    if (!store) return project_shared_defines(&studio->project);
    held_clear(studio->flow);
    Writing w = {.flow = studio->flow, .store = store, .op = "define"};
    sj_puts(&w.out, "[");
    paths(&studio->project, write_path, &w);
    sj_puts(&w.out, "]");
    return sj_take(&w.out);
}

void flow_scene(Studio *studio)
{
    if (studio->flow) studio->flow->refused = false;
}

static bool commanded(Studio *studio, SjBuffer *out)
{
    sj_puts(out, "]");
    char *text = sj_take(out);
    const bool ok = text && argand_scene_command(studio->scene, (ArgandByteView){text, strlen(text)}) == ARGAND_RESULT_OK;
    if (!ok && !studio->flow->refused) {
        studio->flow->refused = true;
        char words[200];
        scene_words(argand_scene_error(studio->scene), "the screen", words, sizeof words);
        studio_status(studio, true, "A part cannot show the data as it is now: %s", words);
    }
    free(text);
    return ok;
}

void flow_step(Studio *studio, ArgandTimeUs now)
{
    if (studio->flow) studio->flow->now = now;
    ArgandSceneProject *store = flow_store(studio);
    /* A design that the scene refused has an older scene on the stage, without what is new in this one. */
    if (!store || !studio->scene || studio->scene_error[0]) return;
    Flow *flow = studio->flow;
    Writing w = {.flow = flow, .store = store, .op = "set"};
    sj_puts(&w.out, "[");
    paths(&studio->project, write_path, &w);
    if (w.count) (void)commanded(studio, &w.out);
    else free(sj_take(&w.out));
    /* The tables, each into its part by itself: one that a part refuses stops none of the others. */
    for (int i = 0, n = project_list_count(studio->tables); i < n; ++i) {
        char *entry = project_list_at(studio->tables, i), id[64], part[128], field[64], op[48], path[96];
        sj_text_at(entry, "table", id, sizeof id);
        sj_text_at(entry, "part", part, sizeof part);
        sj_text_at(entry, "field", field, sizeof field);
        sj_text_at(entry, "op", op, sizeof op);
        snprintf(path, sizeof path, "/shared/%s", id);
        const ArgandByteView value = argand_scene_project_value(store, path);
        char note[96];
        snprintf(note, sizeof note, "%d %s", i, id);
        if (differs(flow, note, value)) {
            char *rows = tables_entry_shown(entry, studio->project.shared, held_at(flow, note)->value);
            SjBuffer out = {0};
            sj_puts(&out, "[{\"op\":"); sj_put_string(&out, op);
            sj_puts(&out, ",\"id\":"); sj_put_string(&out, part);
            sj_puts(&out, ","); sj_put_string(&out, field);
            sj_printf(&out, ":%s", rows ? "" : "[]");
            if (rows) sj_puts(&out, rows);
            sj_puts(&out, "}");
            (void)commanded(studio, &out);
            free(rows);
        }
        free(entry);
    }
}
