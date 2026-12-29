/* A program of the kit that asks for key releases, and one that does not: what a script's keys send it. */
#include "kit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)

static char heard[512];

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}
static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

/* "+w1 " is a press of w, after which one key is down. */
static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *e, ArgandEventReply *reply)
{
    (void)state;
    if (e->kind != ARGAND_EVENT_KEY) return ARGAND_RESULT_OK;
    const size_t used = strlen(heard);
    CHECK(used + 16 < sizeof heard);
    snprintf(heard + used, sizeof heard - used, "%c%c%zu ", "+*-"[e->data.key.state],
             e->data.key.key < 0x80 ? (char)e->data.key.key : '^', argand_event_keys_down(context).count);
    reply->consume = true;
    return ARGAND_RESULT_OK;
}

static void focus(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    (void)now; (void)size;
    ArgandTree *tree = user;
    if (argand_tree_frame(tree) && !argand_tree_focus(tree).slot) (void)argand_tree_focus_advance(tree, false);
}

static void check(const char *script, bool key_release, const char *what)
{
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event};
    ArgandTree *tree = NULL;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, NULL, (ArgandMountOptions){.enabled = true, .focusable = true}, &node) == ARGAND_RESULT_OK);
    heard[0] = 0;
    char program[] = "keys", option[] = "--script", path[256];
    snprintf(path, sizeof path, "%s", script);
    char *arguments[] = {program, option, path, NULL};
    int count = 3;
    const ArgandKitAppOptions options = {.name = "keys", .tree = tree, .frame = focus, .user = tree, .size = {20, 5}, .key_release = key_release};
    CHECK(argand_kit_app_run(&options, &count, arguments) == 0);
    CHECK(argand_tree_key_releases(tree) == key_release);
    if (strcmp(heard, what)) {
        fprintf(stderr, "with key_release %d: heard \"%s\", not \"%s\"\n", key_release, heard, what);
        exit(1);
    }
    argand_tree_destroy(tree);
}

/* The calm mark is in the palette's colours, also when the palette moves and no key comes: the fifth frame has another. */
static unsigned frames;
static bool followed;
static void recolor(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    focus(user, now, size);
    const ArgandRgba accent = argand_tree_focus_options(user).accent, lead = argand_kit_now()->lead;
    if (frames++ == 5) argand_kit_story_set(3, now);
    if (frames > 1) followed &= accent.alpha && !memcmp(&accent, &lead, sizeof lead);
    argand_kit_story_tick(now);
}

static void check_mark(const char *script)
{
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event};
    ArgandTree *tree = NULL;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, NULL, (ArgandMountOptions){.enabled = true, .focusable = true}, &node) == ARGAND_RESULT_OK);
    char program[] = "keys", option[] = "--script", path[256];
    snprintf(path, sizeof path, "%s", script);
    char *arguments[] = {program, option, path, NULL};
    int count = 3;
    argand_kit_story_set(0, 0);
    argand_kit_story_tick(2000000);
    const ArgandRgba first = argand_kit_now()->lead;
    followed = true;
    const ArgandKitAppOptions options = {.name = "keys", .tree = tree, .frame = recolor, .user = tree, .size = {20, 5}};
    CHECK(argand_kit_app_run(&options, &count, arguments) == 0);
    CHECK(frames > 60 && followed);
    CHECK(memcmp(&first, &argand_kit_now()->lead, sizeof first));
    argand_tree_destroy(tree);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    char path[256];
    snprintf(path, sizeof path, "%s/kit-keys.txt", argv[1]);
    FILE *file = fopen(path, "w");
    CHECK(file);
    fputs("wait 100\nkey w down\nkey d down\nkey w held\nkey w up\nkey d up\nkey x\nkey up\ntext ab\n", file);
    CHECK(!fclose(file));
    check(path, true, "+w1 +d2 *w2 -w1 -d0 +x1 -x0 +^1 -^0 +a1 -a0 +b1 -b0 ");
    check(path, false, "+w0 +d0 *w0 +x0 +^0 +a0 +b0 ");
    file = fopen(path, "w");
    CHECK(file);
    fputs("wait 3000\n", file);
    CHECK(!fclose(file));
    check_mark(path);
    return 0;
}
