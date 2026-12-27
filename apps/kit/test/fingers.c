/* Fingers in a script: what a program of the kit hears of them, and what argand_fingers_event makes of that. */
#include "kit.h"
#include <argand/fingers.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)

static struct { unsigned downs, ups, cancels, long_presses; double pinch, pan_x; float pressure; uint32_t most; ArgandSwipe swipe; ArgandFingers fingers; } seen;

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

static void take(ArgandFingersReport report)
{
    seen.pinch *= report.pinch;
    seen.pan_x += report.pan_x;
    seen.long_presses += report.long_press;
    if (report.swipe) seen.swipe = report.swipe;
    if (report.count > seen.most) seen.most = report.count;
}

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *e, ArgandEventReply *reply)
{
    (void)state; (void)context;
    if (e->kind == ARGAND_EVENT_POINTER_DOWN) {
        CHECK(e->data.pointer.kind == ARGAND_POINTER_FINGER && e->data.pointer.pressed == ARGAND_BUTTON_PRIMARY);
        ++seen.downs;
        if (e->data.pointer.pressure > seen.pressure) seen.pressure = e->data.pointer.pressure;
        reply->focus = true;
        reply->capture = ARGAND_CAPTURE_TAKE;
    }
    seen.ups += e->kind == ARGAND_EVENT_POINTER_UP;
    seen.cancels += e->kind == ARGAND_EVENT_POINTER_CANCEL;
    ArgandFingersReport report;
    CHECK(argand_fingers_event(&seen.fingers, NULL, e, &report) == ARGAND_RESULT_OK);
    take(report);
    reply->next = report.next;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    (void)state;
    ArgandFingersReport report;
    CHECK(argand_fingers_tick(&seen.fingers, NULL, info.now, &report) == ARGAND_RESULT_OK);
    take(report);
    reply->next = report.next;
    return ARGAND_RESULT_OK;
}

static int play(const char *path, const char *steps, bool fingers)
{
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event, .update = update};
    FILE *file = fopen(path, "w");
    CHECK(file);
    fputs(steps, file);
    CHECK(!fclose(file));
    ArgandTree *tree = NULL;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, NULL, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &node) == ARGAND_RESULT_OK);
    memset(&seen, 0, sizeof seen);
    seen.pinch = 1;
    char program[] = "fingers", option[] = "--script", at[256];
    snprintf(at, sizeof at, "%s", path);
    char *arguments[] = {program, option, at, NULL};
    int count = 3;
    const ArgandKitAppOptions options = {.name = "fingers", .tree = tree, .size = {60, 20}, .fingers = fingers};
    const int code = argand_kit_app_run(&options, &count, arguments);
    argand_tree_destroy(tree);
    return code;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    char path[256];
    snprintf(path, sizeof path, "%s/kit-fingers.txt", argv[1]);

    /* Two fingers come twice as far apart and go 5 columns; the third is taken away. */
    CHECK(play(path, "wait 100\nfinger 1 down 10 5 0.5\nfinger 2 down 20 5\nfinger 2 move 30 5\nfinger 3 down 1 1\nfinger 3 gone\n"
                     "finger 1 up 10 5\nfinger 2 up 30 5\n", true) == 0);
    CHECK(seen.downs == 3 && seen.ups == 2 && seen.cancels == 1 && seen.most == 3 && seen.pressure == .5f);
    CHECK(fabs(seen.pinch - 2) < 1e-6 && fabs(seen.pan_x - 5) < 1e-6 && !seen.long_presses && !seen.swipe && !seen.fingers.count);

    /* One stays, then one goes far at once. What is down already or up already is no event. */
    CHECK(play(path, "wait 100\nfinger 1 down 10 5\nfinger 1 down 10 5\nwait 700\nfinger 1 up 10 5\nfinger 1 up 10 5\nfinger 1 move 3 3\n"
                     "finger 2 down 10 5\nfinger 2 move 30 5\nfinger 2 up 40 5\n", true) == 0);
    CHECK(seen.downs == 2 && seen.ups == 2 && seen.long_presses == 1 && seen.swipe == ARGAND_SWIPE_RIGHT);

    /* A step that is none, and a program that does not ask for fingers. */
    CHECK(play(path, "finger 11 down 1 1\n", true) != 0);
    CHECK(play(path, "finger 1 sideways 1 1\n", true) != 0);
    CHECK(play(path, "finger 1 down\n", true) != 0);
    CHECK(play(path, "finger 1 down 1 1\n", false) != 0);
    return 0;
}
