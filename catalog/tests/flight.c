/* The catalog vocabulary's flight: the pose its "original"-profile steps
 * translate to, and the rules its check keeps.
 *
 * The translation is read from catalog_camera_pose, the function the world
 * calls at every frame, and compared bit for bit with the ArgandFlightPlan this
 * file writes out by hand for the same document, one step of each kind with
 * the extra angles. The rules are the check's own, run through a scene. */
#include "catalog.h"
#include "vocabulary.h"

#include <argand/camera_rig.h>
#include <argand/json.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "catalog flight line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static bool same_pose(const ArgandCameraPose *a, const ArgandCameraPose *b)
{
    return !memcmp(&a->position, &b->position, sizeof a->position) && a->yaw == b->yaw && a->pitch == b->pitch &&
           a->roll == b->roll;
}

/* A camera document with one flight of steps, and the pose it gives at a time. */
static int pose_of(const char *steps, bool repeat, ArgandTimeUs now, ArgandCameraPose *out)
{
    char text[2048];
    snprintf(text, sizeof text,
             "{\"position\":[1,-2,3],\"yaw\":-18,\"pitch\":8,\"roll\":12,\"flight\":{\"startUs\":0,%s\"steps\":%s}}",
             repeat ? "\"repeat\":true," : "", steps);
    ArgandJson *doc;
    ArgandJsonError error;
    if (argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, &(ArgandJsonLimits){0}, &doc, &error)) return 1;
    const bool ok = catalog_camera_pose(doc, 0, now, out);
    argand_json_destroy(doc);
    return ok ? 0 : 1;
}

static const ArgandCameraPose origin = {.position = {1, -2, 3}, .yaw = -18, .pitch = 8, .roll = 12};

/* The plan the translation stands for, written by hand: constant rate, no clamp on the view. */
static ArgandFlightPlan plan_of(const ArgandFlightStep *steps, size_t count, bool repeat)
{
    return (ArgandFlightPlan){.kind = ARGAND_FLIGHT_PLAN_STEPS, .origin = origin, .steps = steps, .step_count = count,
                              .profile = ARGAND_FLIGHT_CONSTANT_RATE, .repeat = repeat};
}

static int translation(void)
{
    /* One step of each kind, each with the other two angles and a bank. A step's own angle
     * is its degrees (a turn's yaw, a climb's or dive's pitch, a roll's roll); the others
     * are the step's combined yaw, pitch and roll. Bank is 28 and coordinated true unless the step says. */
    static const struct { const char *json; ArgandFlightStep step; } cases[] = {
        {"{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":5,\"yaw\":40,\"pitch\":10,\"roll\":90,\"bank\":20,\"coordinated\":true}",
         {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 5, .bank = 20, .coordinated = true, .yaw = 40, .pitch = 10, .roll = 90}},
        {"{\"kind\":\"turn\",\"durationMs\":6000,\"speed\":8,\"yaw\":-90,\"pitch\":15,\"roll\":360}",
         {.kind = ARGAND_FLIGHT_TURN, .duration_us = 6000000, .speed = 8, .degrees = -90, .bank = 28, .coordinated = true, .pitch = 15, .roll = 360}},
        {"{\"kind\":\"climb\",\"durationMs\":3000,\"speed\":7,\"pitch\":25,\"yaw\":30,\"roll\":-45,\"coordinated\":false}",
         {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 3000000, .speed = 7, .degrees = 25, .bank = 28, .yaw = 30, .roll = -45}},
        {"{\"kind\":\"dive\",\"durationMs\":5000,\"speed\":6,\"pitch\":-35,\"yaw\":-20,\"roll\":180,\"bank\":10}",
         {.kind = ARGAND_FLIGHT_DIVE, .duration_us = 5000000, .speed = 6, .degrees = -35, .bank = 10, .coordinated = true, .yaw = -20, .roll = 180}},
        {"{\"kind\":\"roll\",\"durationMs\":2000,\"speed\":4,\"roll\":720,\"yaw\":20,\"pitch\":-10}",
         {.kind = ARGAND_FLIGHT_ROLL, .duration_us = 2000000, .speed = 4, .degrees = 720, .bank = 28, .coordinated = true, .yaw = 20, .pitch = -10}}};
    static const ArgandTimeUs times[] = {0, 1, 500000, 1000000, 1999999, 2000000, 2500000, 3000000, 5999999, 6000000, 9000000};
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        char steps[1024];
        snprintf(steps, sizeof steps, "[%s]", cases[k].json);
        const ArgandFlightPlan plan = plan_of(&cases[k].step, 1, false);
        ArgandTimeUs duration;
        CHECK(argand_flight_duration(&plan, &duration) == ARGAND_RESULT_OK);
        for (size_t i = 0; i < sizeof times / sizeof *times; ++i) {
            ArgandCameraPose got, expected;
            CHECK(pose_of(steps, false, times[i], &got) == 0);
            CHECK(argand_flight_pose(&plan, times[i], NULL, &expected) == ARGAND_RESULT_OK);
            if (!same_pose(&got, &expected)) {
                fprintf(stderr, "catalog flight: step kind %zu at %llu us: translated pose differs from the plan\n", k,
                        (unsigned long long)times[i]);
                return 1;
            }
        }
        /* The extra angles do something: without them the pose is another. */
        ArgandFlightStep bare = cases[k].step;
        bare.yaw = bare.pitch = bare.roll = 0;
        const ArgandFlightPlan alone = plan_of(&bare, 1, false);
        ArgandCameraPose with, without;
        CHECK(argand_flight_pose(&plan, duration / 2, NULL, &with) == ARGAND_RESULT_OK);
        CHECK(argand_flight_pose(&alone, duration / 2, NULL, &without) == ARGAND_RESULT_OK);
        CHECK(!same_pose(&with, &without));
    }

    /* A pitch past the vertical is a loop, in the view as on the path: not clamped at 90, no refusal at 85. */
    static const char *const loop = "[{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":6,\"pitch\":360}]";
    const ArgandFlightStep looping = {.kind = ARGAND_FLIGHT_CRUISE, .duration_us = 4000000, .speed = 6, .pitch = 360, .bank = 28, .coordinated = true};
    const ArgandFlightPlan loop_plan = plan_of(&looping, 1, false);
    for (ArgandTimeUs t = 0; t <= 5000000; t += 500000) {
        ArgandCameraPose got, expected;
        CHECK(pose_of(loop, false, t, &got) == 0 && argand_flight_pose(&loop_plan, t, NULL, &expected) == ARGAND_RESULT_OK);
        CHECK(same_pose(&got, &expected));
    }
    ArgandCameraPose over;
    CHECK(pose_of(loop, false, 3000000, &over) == 0 && fabs(over.pitch - (8 + 270)) < 1e-9);

    /* repeat reaches the plan: the steps play again, any pass, with the plan's own angles. */
    static const char *const pass = "[{\"kind\":\"turn\",\"durationMs\":3000,\"speed\":9,\"yaw\":70,\"pitch\":20,\"roll\":90},"
                                    "{\"kind\":\"climb\",\"durationMs\":1000,\"speed\":5,\"pitch\":10}]";
    const ArgandFlightStep two[] = {
        {.kind = ARGAND_FLIGHT_TURN, .duration_us = 3000000, .speed = 9, .degrees = 70, .bank = 28, .coordinated = true, .pitch = 20, .roll = 90},
        {.kind = ARGAND_FLIGHT_CLIMB, .duration_us = 1000000, .speed = 5, .degrees = 10, .bank = 28, .coordinated = true}};
    const ArgandFlightPlan repeating = plan_of(two, 2, true), once = plan_of(two, 2, false);
    ArgandCameraPose first, again, held;
    for (ArgandTimeUs t = 0; t < 100000000; t += 3700000) {
        ArgandCameraPose got, expected;
        CHECK(pose_of(pass, true, t, &got) == 0 && argand_flight_pose(&repeating, t, NULL, &expected) == ARGAND_RESULT_OK);
        CHECK(same_pose(&got, &expected));
    }
    CHECK(pose_of(pass, true, 4000000, &first) == 0 && pose_of(pass, true, 8000000, &again) == 0);
    CHECK(pose_of(pass, false, 4000000, &held) == 0 && pose_of(pass, false, 8000000, &held) == 0);
    CHECK(!same_pose(&first, &again) && same_pose(&first, &held) == 0);
    CHECK(argand_flight_pose(&once, 8000000, NULL, &held) == ARGAND_RESULT_OK && fabs(held.position.x - first.position.x) < 1e-12);

    /* The catalogue flies constant rate, where a coordinated turn leans into its turn: the sign of the
     * turn times bank. Timed turns each way with a positive and a negative bank, halfway round. */
    static const struct { const char *json; double lean; } banked[] = {
        {"[{\"kind\":\"turn\",\"durationMs\":4000,\"speed\":5,\"yaw\":90,\"bank\":30}]", 30},
        {"[{\"kind\":\"turn\",\"durationMs\":4000,\"speed\":5,\"yaw\":-90,\"bank\":30}]", -30},
        {"[{\"kind\":\"turn\",\"durationMs\":4000,\"speed\":5,\"yaw\":90,\"bank\":-30}]", -30},
        {"[{\"kind\":\"turn\",\"durationMs\":4000,\"speed\":5,\"yaw\":-90,\"bank\":-30}]", 30}};
    for (size_t k = 0; k < sizeof banked / sizeof *banked; ++k) {
        ArgandCameraPose mid;
        CHECK(pose_of(banked[k].json, false, 2000000, &mid) == 0 && fabs(mid.roll - (origin.roll + banked[k].lean)) < 1e-9);
    }
    return 0;
}

static ArgandScene *fresh(void)
{
    ArgandScene *scene;
    const ArgandSceneOptions options = catalog_scene_options();
    if (argand_scene_create(NULL, &options, &scene) || catalog_register_all(scene) || catalog_start(scene, 2030)) return NULL;
    return scene;
}

/* One command on a fresh scene: whether it ran, and the error when it did not. */
static bool runs(const char *flight, char *error, size_t size)
{
    ArgandScene *scene = fresh();
    char text[4096];
    snprintf(text, sizeof text, "{\"op\":\"flight\",%s}", flight);
    const ArgandResult r = scene ? catalog_command(scene, (ArgandByteView){text, strlen(text)}) : ARGAND_RESULT_INVALID_ARGUMENT;
    if (r && error) snprintf(error, size, "%s", scene ? argand_scene_error(scene) : "no scene");
    if (scene) argand_scene_destroy(scene);
    return r == ARGAND_RESULT_OK;
}

static int rules(void)
{
    char error[256];
    /* What it keeps: any pitch (a loop, and a climb past 85), repeat, extra angles on every kind, and a cruise or orbit. */
    static const char *const accepted[] = {
        "\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":600000,\"speed\":500},{\"kind\":\"cruise\",\"durationMs\":7200000,\"speed\":5,\"yaw\":9000,\"bank\":-100}]",
        "\"profile\":\"original\",\"cruise\":{\"speed\":500,\"heading\":{\"yaw\":9000,\"pitch\":90}}",
        "\"profile\":\"original\",\"orbit\":{\"periodSeconds\":1,\"radialRate\":50,\"bank\":90}",
        "\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":2000,\"speed\":5},{\"kind\":\"turn\",\"durationMs\":0,\"yaw\":-90,\"bank\":-30},{\"kind\":\"cruise\",\"durationMs\":2000,\"speed\":5,\"bank\":-70}]",
        "\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":6,\"pitch\":360}]",
        "\"profile\":\"original\",\"steps\":[{\"kind\":\"climb\",\"durationMs\":9000,\"speed\":6,\"pitch\":120,\"yaw\":50,\"roll\":-300}]",
        "\"profile\":\"original\",\"repeat\":true,\"steps\":[{\"kind\":\"turn\",\"durationMs\":4000,\"speed\":6,\"yaw\":90,\"pitch\":30}]",
        "\"profile\":\"original\",\"repeat\":false,\"steps\":[{\"kind\":\"roll\",\"durationMs\":4000,\"roll\":720,\"yaw\":40,\"pitch\":-60}]",
        "\"profile\":\"original\",\"cruise\":{\"speed\":5,\"heading\":{\"yaw\":30,\"pitch\":10}}",
        "\"profile\":\"original\",\"orbit\":{\"mode\":\"stable\",\"target\":[0,0,0],\"periodSeconds\":20,\"bank\":10}",
        /* A negative radialRate is for escape (and a stable orbit ignores it); a falling orbit takes zero or more. */
        "\"profile\":\"original\",\"orbit\":{\"mode\":\"falling\",\"periodSeconds\":24,\"radialRate\":0}",
        "\"profile\":\"original\",\"orbit\":{\"mode\":\"falling\",\"periodSeconds\":24,\"radialRate\":-0}",
        "\"profile\":\"original\",\"orbit\":{\"mode\":\"falling\",\"periodSeconds\":24,\"radialRate\":1e9}",
        "\"profile\":\"original\",\"orbit\":{\"mode\":\"escape\",\"periodSeconds\":24,\"radialRate\":-1000}",
        "\"profile\":\"original\",\"orbit\":{\"periodSeconds\":20,\"radialRate\":-5}"};
    for (size_t i = 0; i < sizeof accepted / sizeof *accepted; ++i) {
        if (!runs(accepted[i], error, sizeof error)) {
            fprintf(stderr, "catalog flight: accepted case %zu refused: %s\n", i, error);
            return 1;
        }
    }
    /* What it refuses, by name. */
    static const struct { const char *flight, *named; } refused[] = {
        {"\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":6}]", "default-profile"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":6}],"
         "\"cruise\":{\"speed\":5}", "Choose one"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"yaw\":1e10}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":1e10}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"bank\":1e10}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":-1}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"bank\":-1e10}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"orbit\",\"durationMs\":4000}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"coordinated\":1}]", "Invalid manoeuvre"},
        {"\"profile\":\"original\",\"steps\":[]", "1..64"},
        {"\"profile\":\"original\",\"repeat\":true,\"steps\":[{\"kind\":\"turn\",\"durationMs\":0,\"yaw\":90}]", "repeat"},
        {"\"profile\":\"original\",\"repeat\":\"yes\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000}]", "repeat"},
        {"\"profile\":\"original\",\"cruise\":{\"speed\":1e10}", "cruise"},
        {"\"profile\":\"original\",\"cruise\":{\"speed\":5,\"heading\":{\"yaw\":0,\"pitch\":1e10}}", "heading"},
        {"\"profile\":\"original\",\"orbit\":{\"periodSeconds\":0}", "orbit"},
        /* A falling orbit's radius would grow without bound at a negative rate: refused, by radialRate. */
        {"\"profile\":\"original\",\"orbit\":{\"mode\":\"falling\",\"periodSeconds\":24,\"radialRate\":-0.1}", "radialRate"},
        {"\"profile\":\"original\",\"orbit\":{\"mode\":\"falling\",\"periodSeconds\":24,\"radialRate\":-1000}", "radialRate"}};
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        error[0] = '\0';
        if (runs(refused[i].flight, error, sizeof error)) {
            fprintf(stderr, "catalog flight: refused case %zu was accepted, expected \"%s\"\n", i, refused[i].named);
            return 1;
        }
        if (!strstr(error, refused[i].named)) {
            fprintf(stderr, "catalog flight: refused case %zu: expected \"%s\", got \"%s\"\n", i, refused[i].named, error);
            return 1;
        }
    }
    /* The steps are read into a stack array of 64: 64 are accepted and 65 refused, by count. */
    static char many[2048];
    for (size_t count = 64; count <= 65; count += 1) {
        size_t n = (size_t)snprintf(many, sizeof many, "\"profile\":\"original\",\"steps\":[");
        for (size_t i = 0; i < count && n + 32 < sizeof many; ++i)
            n += (size_t)snprintf(many + n, sizeof many - n, "%s{\"kind\":\"cruise\"}", i ? "," : "");
        CHECK(n + 2 < sizeof many);
        snprintf(many + n, sizeof many - n, "]");
        if (count == 64) CHECK(runs(many, error, sizeof error));
        else CHECK(!runs(many, error, sizeof error) && strstr(error, "1..64"));
    }
    /* A second flight is refused too. */
    ArgandScene *scene = fresh();
    const char *one = "{\"op\":\"flight\",\"profile\":\"original\",\"steps\":[{\"kind\":\"cruise\",\"durationMs\":4000,\"speed\":6}]}";
    CHECK(scene && catalog_command(scene, (ArgandByteView){one, strlen(one)}) == ARGAND_RESULT_OK);
    CHECK(catalog_command(scene, (ArgandByteView){one, strlen(one)}) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene), "second flight"));
    argand_scene_destroy(scene);
    return 0;
}

int main(void)
{
    if (translation() || rules()) return 1;
    puts("catalog flight: translated poses equal the plans, and the rules hold");
    return 0;
}
