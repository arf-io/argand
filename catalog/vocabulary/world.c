/* resize, environment and camera: the records the shell is drawn from.
 * Each op checks its fields' ranges and defaults before it writes a record. */
#include "vocabulary.h"

#include <argand/layout.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "studies.inc"

static ArgandResult integer_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= low && x <= high && x == floor(x) ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid integer parameter");
}

static ArgandResult number_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double low, double high)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v);
    return x >= low && x <= high ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid numeric parameter");
}

static bool text_equal(ArgandSceneArg v, const char *s);

/* Members of a JSON field outside allowed. */
static bool r_unused_members(ArgandSceneContext *c, ArgandSceneArg object, const char *path, const char *allowed)
{
    (void)c; (void)path;
    uint32_t token;
    const ArgandJson *j = argand_scene_json(object, &token);
    if (!j || argand_json_token(j, token)->type != ARGAND_JSON_OBJECT) return true;
    for (uint32_t k = argand_json_first(j, token); k != ARGAND_JSON_NONE; k = argand_json_after(j, token, k)) {
        char name[64];
        argand_json_string(j, k, name, sizeof name, NULL);
        const char *p = strstr(allowed, name);
        const size_t n = strlen(name);
        bool found = false;
        while (p && !found) {
            found = (p == allowed || p[-1] == ' ') && (p[n] == ' ' || !p[n]);
            p = strstr(p + 1, name);
        }
        if (!found) return true;
    }
    return false;
}

/* True when a numeric member is present and outside [low, high] or not a number. */
static bool number_member(ArgandSceneArg object, const char *name, double low, double high)
{
    uint32_t token;
    const ArgandJson *j = argand_scene_json(object, &token);
    const uint32_t f = j ? argand_json_field(j, token, name) : ARGAND_JSON_NONE;
    if (f == ARGAND_JSON_NONE) return false;
    const ArgandJsonToken *t = argand_json_token(j, f);
    return t->type != ARGAND_JSON_NUMBER || !(t->number >= low && t->number <= high);
}

static ArgandResult resync(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    return catalog_shell(c);
}

static ArgandResult resize_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = integer_in(c, a, "width", 1, 2147483647 / 2);
    return r ? r : integer_in(c, a, "height", 1, 2147483647 / 4);
}

static ArgandResult sky_check(ArgandSceneContext *c, const ArgandSceneArgs *a);

static ArgandResult environment_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = integer_in(c, a, "background", 0, 0xffffff);
    if (!r) r = integer_in(c, a, "stars", 0, 2000);
    if (!r) r = number_in(c, a, "starFar", 20, 1000);
    if (!r) r = sky_check(c, a);
    const ArgandSceneArg presentation = argand_scene_get(a, "presentation");
    if (!r && argand_scene_present(presentation)) {
        const ArgandByteView v = argand_scene_text(presentation);
        if (!(v.count == 9 && !memcmp(v.data, "workbench", 9)) && !(v.count == 6 && !memcmp(v.data, "canvas", 6)))
            r = argand_scene_context_fail(c, "presentation", "Invalid choice: presentation");
    }
    return r;
}

/* The "original" camera profile is on once a camera
 * command names it, and stays on until profile "default". */
static bool camera_original(ArgandSceneContext *c, const ArgandSceneArgs *a)
{
    const ArgandSceneArg profile = argand_scene_get(a, "profile");
    if (argand_scene_present(profile)) return text_equal(profile, "original");
    char was[16];
    return catalog_text(catalog_record(c, "old.camera"), "profile", was, sizeof was, NULL) && !strcmp(was, "original");
}

static ArgandResult camera_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const bool extended = argand_scene_present(argand_scene_get(a, "profile")) || camera_original(c, a);
    const bool original = camera_original(c, a);
    static const char *const extra[] = {"profile", "navigation", "target", "moveSpeed", "turnSpeed", "sensitivity"};
    for (size_t k = 0; !extended && k < 6; k++)
        if (argand_scene_present(argand_scene_get(a, extra[k]))) return argand_scene_context_fail(c, extra[k], "Unknown or unsupported parameter");
    const double limit = original ? 100000 : 16000;
    ArgandResult r = number_in(c, a, "yaw", -36000, 36000);
    if (!r) r = number_in(c, a, "pitch", original ? -89 : -89.9, original ? 89 : 89.9);
    if (!r) r = number_in(c, a, "roll", -36000, 36000);
    if (!r) r = number_in(c, a, "near", .001, 100);
    if (!r) r = number_in(c, a, "far", original ? 1 : .01, 1000000);
    if (!r) r = number_in(c, a, "fov", original ? 15 : 10, original ? 130 : 150);
    if (!r) r = number_in(c, a, "span", .1, 2000);
    if (!r) r = number_in(c, a, "moveSpeed", .1, 1000);
    if (!r) r = number_in(c, a, "turnSpeed", 1, 360);
    if (!r) r = number_in(c, a, "sensitivity", .01, 5);
    static const char *const vectors[] = {"position", "target"};
    for (size_t k = 0; !r && k < 2; k++) {
        const ArgandSceneArg v = argand_scene_get(a, vectors[k]);
        for (size_t i = 0; !r && argand_scene_present(v) && i < 3; i++) {
            const double x = argand_scene_number(argand_scene_item(v, i));
            if (!(x >= -(k ? 100000 : limit) && x <= (k ? 100000 : limit))) r = argand_scene_context_fail(c, vectors[k], "Invalid vector parameter");
        }
    }
    if (!r && catalog_record(c, "old.flight"))
        r = argand_scene_context_fail(c, NULL, "a camera pose during a flight is not drawn by the catalog vocabulary so far");
    return r;
}

/* commands.c floor: each field's rule, then the merged floor's. */
static ArgandResult duration_in(ArgandSceneContext *c, const ArgandSceneArgs *a, const char *name, double max_us)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    if (!argand_scene_present(v)) return ARGAND_RESULT_OK;
    const double x = argand_scene_number(v), y = x * 1000;
    return x >= 0 && x <= max_us / 1000 && y == (double)(uint64_t)y ? ARGAND_RESULT_OK : argand_scene_context_fail(c, name, "Invalid duration");
}

static ArgandResult floor_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = number_in(c, a, "height", -1000, 1000);
    if (!r) r = number_in(c, a, "restitution", 0, 1);
    if (!r) r = number_in(c, a, "friction", 0, 1);
    if (!r) r = number_in(c, a, "settleSpeed", 0, 30);
    if (!r) r = number_in(c, a, "reentrainWindSpeed", 0, 256);
    if (!r) r = integer_in(c, a, "maxIndividual", 0, 512);
    if (!r) r = integer_in(c, a, "maxTiles", 0, 256);
    if (!r) r = duration_in(c, a, "retentionMs", 86400000000.0);
    if (!r) r = duration_in(c, a, "fadeMs", 60000000.0);
    if (!r) r = number_in(c, a, "evaporation", 0, 10);
    if (!r) r = number_in(c, a, "cellSize", .1, 100);
    if (!r) r = number_in(c, a, "alpha", 0, 1);
    return r;
}

/* The floor's receiver fields shape deposits, which only the weather
 * identities' own formulas draw (each made for the default floor), so they
 * are free while no emitter exists and checked by the emitter otherwise. */
static const struct { const char *name; double value; } floor_receiver[] = {
    {"enabled", 1}, {"height", 0}, {"restitution", .18}, {"friction", .65}, {"settleSpeed", .6}, {"reentrainWindSpeed", 6},
    {"maxIndividual", 256}, {"maxTiles", 128}, {"retentionMs", 0}, {"fadeMs", 0}, {"evaporation", .04}, {"cellSize", 3}};

static bool any_emitter(ArgandSceneContext *c)
{
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        argand_scene_context_element_at(c, i, &op);
        if (!strcmp(op, "catalog.emitter")) return true;
    }
    return false;
}

static ArgandResult floor_receiver_check(ArgandSceneContext *c)
{
    const ArgandJson *floor = catalog_record(c, "old.floor");
    for (size_t i = 0; floor && i < sizeof floor_receiver / sizeof *floor_receiver; i++) {
        const char *name = floor_receiver[i].name;
        const double v = !strcmp(name, "enabled") ? catalog_bool(floor, name, true) : catalog_number(floor, name, floor_receiver[i].value);
        char at[64];
        snprintf(at, sizeof at, "floor.%s", name);
        if (v != floor_receiver[i].value)
            return argand_scene_context_fail(c, at, "deposits under a floor other than the default are not drawn by the catalog vocabulary");
    }
    char overflow[24];
    catalog_text(floor, "overflow", overflow, sizeof overflow, "merge-to-field");
    return strcmp(overflow, "merge-to-field") ?
        argand_scene_context_fail(c, "floor.overflow", "deposits under a floor other than the default are not drawn by the catalog vocabulary") : ARGAND_RESULT_OK;
}

static ArgandResult floor_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    const ArgandJson *floor = catalog_record(c, "old.floor");
    char overflow[24];
    catalog_text(floor, "overflow", overflow, sizeof overflow, "merge-to-field");
    if (!strcmp(overflow, "merge-to-field") && !(catalog_number(floor, "maxTiles", 128) > 0))
        return argand_scene_context_fail(c, NULL, "Merge-to-field requires a bounded nonempty tile destination");
    const double retention = catalog_number(floor, "retentionMs", 0);
    if (retention && catalog_number(floor, "fadeMs", 0) > retention)
        return argand_scene_context_fail(c, NULL, "Deposit fade must fit retention duration");
    if (any_emitter(c)) {
        ArgandResult r = floor_receiver_check(c);
        if (r) return r;
    }
    return catalog_shell(c);
}

/* ---- electrical arcs ---- */

static size_t count_of(ArgandSceneContext *c, const char *record_op)
{
    size_t n = 0;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *id = argand_scene_context_element_at(c, i, &op);
        if (!strcmp(op, record_op) && catalog_record(c, id)) n++;
    }
    return n;
}

static ArgandResult arc_fail(ArgandSceneContext *c, const char *message) { return argand_scene_context_fail(c, NULL, message); }

static bool whole(double x) { return x == floor(x); }

static ArgandResult arc_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg idv = argand_scene_get(a, "id");
    const double id = argand_scene_number(idv);
    if (!argand_scene_present(idv) || !(id >= 1 && id <= 65535) || !whole(id)) return arc_fail(c, "Electrical arc id required");
    char record[64];
    catalog_record_id("electrical-arc", id, record);
    if (catalog_record(c, record)) return arc_fail(c, "Electrical arc already exists");
    if (count_of(c, "catalog.electrical-arc") >= 16) return arc_fail(c, "Electrical arc capacity");
    static const struct { const char *name; double low, high; int integral; } ranges[] = {
        {"seed", 0, 4294967295.0, 1}, {"material", 0, 15, 1}, {"speed", .001, 10000, 0}, {"jitter", 0, 16, 0}, {"alpha", 0, 1, 0},
        {"flicker", 0, 1, 0}, {"delayMs", 0, 86400000, 2}, {"holdMs", 0, 86400000, 2}, {"fadeMs", 0, 86400000, 2}, {"repeatMs", 0, 86400000, 2}};
    for (size_t i = 0; i < sizeof ranges / sizeof *ranges; i++) {
        const ArgandSceneArg v = argand_scene_get(a, ranges[i].name);
        if (!argand_scene_present(v)) continue;
        const double x = argand_scene_number(v);
        if (!(x >= ranges[i].low && x <= ranges[i].high) || (ranges[i].integral == 1 && !whole(x)) ||
            (ranges[i].integral == 2 && x * 1000 != (double)(uint64_t)(x * 1000)))
            return arc_fail(c, "Invalid electrical arc setting");
    }
    uint32_t token;
    const ArgandJson *j = argand_scene_json(argand_scene_get(a, "points"), &token);
    if (!j || argand_json_token(j, token)->type != ARGAND_JSON_ARRAY || argand_json_token(j, token)->count < 2 || argand_json_token(j, token)->count > 32)
        return arc_fail(c, "Electrical points required");
    double xyz[32][3], distance[32] = {0}, maximum = 0;
    int parent[32];
    uint32_t i = 0;
    for (uint32_t p = argand_json_first(j, token); p != ARGAND_JSON_NONE; p = argand_json_after(j, token, p), i++) {
        if (argand_json_token(j, p)->type != ARGAND_JSON_OBJECT) return arc_fail(c, "Electrical point shape");
        for (uint32_t k = argand_json_first(j, p); k != ARGAND_JSON_NONE; k = argand_json_after(j, p, k))
            if (!argand_json_string_equal(j, k, "position") && !argand_json_string_equal(j, k, "parent")) return arc_fail(c, "Electrical point shape");
        const uint32_t pos = argand_json_field(j, p, "position"), par = argand_json_field(j, p, "parent");
        const double up = par == ARGAND_JSON_NONE || argand_json_token(j, par)->type != ARGAND_JSON_NUMBER ? -2 : argand_json_token(j, par)->number;
        if (pos == ARGAND_JSON_NONE || argand_json_token(j, pos)->type != ARGAND_JSON_ARRAY || argand_json_token(j, pos)->count != 3 ||
            !(up >= -1 && up <= 31) || up != (int)up)
            return arc_fail(c, "Electrical XYZ and parent required");
        uint32_t v = argand_json_first(j, pos);
        for (int k = 0; k < 3; k++, v = argand_json_after(j, pos, v)) {
            const ArgandJsonToken *t = argand_json_token(j, v);
            if (t->type != ARGAND_JSON_NUMBER || !(t->number >= -16000 && t->number <= 16000)) return arc_fail(c, "Electrical coordinate bounds");
            xyz[i][k] = t->number;
        }
        parent[i] = (int)up;
    }
    /* lengths(): a root, then parents before children, no zero segment. */
    for (i = 0; i < argand_json_token(j, token)->count; i++) {
        if (!i) { if (parent[0] != -1) return arc_fail(c, "Invalid electrical topology or period"); continue; }
        if (parent[i] < 0 || parent[i] >= (int)i) return arc_fail(c, "Invalid electrical topology or period");
        const double dx = xyz[i][0] - xyz[parent[i]][0], dy = xyz[i][1] - xyz[parent[i]][1], dz = xyz[i][2] - xyz[parent[i]][2];
        const double length = sqrt(dx * dx + dy * dy + dz * dz);
        if (length < 1e-8) return arc_fail(c, "Invalid electrical topology or period");
        distance[i] = distance[parent[i]] + length;
        if (distance[i] > maximum) maximum = distance[i];
    }
    const ArgandSceneArg sp = argand_scene_get(a, "speed"), de = argand_scene_get(a, "delayMs"), ho = argand_scene_get(a, "holdMs"),
                     fa = argand_scene_get(a, "fadeMs"), re = argand_scene_get(a, "repeatMs"), ma = argand_scene_get(a, "material");
    const double speed = argand_scene_present(sp) ? argand_scene_number(sp) : 30;
    const double total = (argand_scene_present(de) ? argand_scene_number(de) * 1000 : 0) + maximum / speed * 1000000.0 +
                         (argand_scene_present(ho) ? argand_scene_number(ho) * 1000 : 100000) + (argand_scene_present(fa) ? argand_scene_number(fa) * 1000 : 150000);
    const double period = argand_scene_present(re) ? argand_scene_number(re) * 1000 : 0;
    const double material = argand_scene_present(ma) ? argand_scene_number(ma) : 2;
    /* Materials 0..3 exist in every catalog scene; the material op is not translated, so no other does. */
    if (!(total <= 86400000000.0) || (period && period < total) || material > 3) return arc_fail(c, "Invalid electrical topology or period");
    if (material != 2) return argand_scene_context_fail(c, "material", "arcs in materials other than the default 2 are not drawn by the catalog vocabulary so far");
    return ARGAND_RESULT_OK;
}

static ArgandResult arc_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    char id[64];
    catalog_record_id("electrical-arc", argand_scene_number(argand_scene_get(a, "id")), id);
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.electrical-arc\",\"id\":\"%s\",\"old.atUs\":%lld}", id, (long long)argand_scene_context_time(c));
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : catalog_shell(c);
}

static ArgandResult remove_record(ArgandSceneContext *c, const char *op, const ArgandSceneArgs *a)
{
    char id[64];
    catalog_record_id(op, argand_scene_number(argand_scene_get(a, "id")), id);
    if (!catalog_record(c, id)) return ARGAND_RESULT_OK;
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"remove\",\"id\":\"%s\"}", id);
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : catalog_shell(c);
}

static ArgandResult arc_remove_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg idv = argand_scene_get(a, "id");
    const double id = argand_scene_number(idv);
    return argand_scene_present(idv) && id >= 1 && id <= 65535 && whole(id) ? ARGAND_RESULT_OK : arc_fail(c, "Electrical arc id required");
}

static ArgandResult arc_remove(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    return remove_record(c, "electrical-arc", a);
}

/* The flight of camera profile "original": one of steps, cruise or
 * orbit, from the camera's pose at the command; kept as old.flight with its
 * start and origin. A step's yaw, pitch and roll change together: the
 * kind's own angle (a turn's yaw, a climb or dive's pitch, a roll's roll)
 * and the others with it, each within the ranges below and the pitch
 * unbounded in total: a pitch past the vertical flies a loop. repeat plays
 * the steps again from the pose they reached. A falling orbit takes a
 * radialRate of zero or more; a negative one is for escape. The default-profile flight is
 * not translated: nothing here says what it does (only that its steps are
 * MotionStep, which may carry a target and radius the original profile
 * refuses). */
static ArgandResult flight_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg profile = argand_scene_get(a, "profile");
    if (!argand_scene_present(profile))
        return argand_scene_context_fail(c, "steps", "the default-profile flight is not drawn by the catalog vocabulary so far");
    if (!text_equal(profile, "original")) return argand_scene_context_fail(c, "profile", "Unknown flight");
    const ArgandSceneArg steps = argand_scene_get(a, "steps"), cruise = argand_scene_get(a, "cruise"), orbit = argand_scene_get(a, "orbit");
    if (argand_scene_present(steps) + argand_scene_present(cruise) + argand_scene_present(orbit) != 1)
        return argand_scene_context_fail(c, NULL, "Choose one flight plan");
    uint32_t token;
    if (argand_scene_present(steps)) {
        const ArgandJson *j = argand_scene_json(steps, &token);
        if (argand_json_token(j, token)->type != ARGAND_JSON_ARRAY || argand_json_token(j, token)->count < 1 || argand_json_token(j, token)->count > 64)
            return argand_scene_context_fail(c, "steps", "Flight supports 1..64 steps");
        static const char *const kinds[] = {"cruise", "turn", "climb", "dive", "roll"};
        /* Limit kept: 64 steps, the stack array catalog_camera_pose fills at every frame. The numbers
         * below are bounded by +-1e9 only so that sums over 64 steps stay finite and 64 durations of
         * 1e9 ms (1e12 microseconds each) fit the clock; a step of 0 ms is a jump. */
        double total = 0;
        for (uint32_t t = argand_json_first(j, token); t != ARGAND_JSON_NONE; t = argand_json_after(j, token, t)) {
            if (argand_json_token(j, t)->type != ARGAND_JSON_OBJECT) return argand_scene_context_fail(c, "steps", "Invalid manoeuvre");
            int kind = -1;
            bool bad = false;
            double ms = 1000;
            for (uint32_t k = argand_json_first(j, t); k != ARGAND_JSON_NONE && !bad; k = argand_json_after(j, t, k)) {
                const ArgandJsonToken *v = argand_json_token(j, k + 1);
                static const struct { const char *name; double low, high; } ranges[] = {
                    {"durationMs", 0, 1e9}, {"speed", -1e9, 1e9}, {"yaw", -1e9, 1e9}, {"pitch", -1e9, 1e9}, {"roll", -1e9, 1e9}, {"bank", -1e9, 1e9}};
                if (argand_json_string_equal(j, k, "kind")) {
                    kind = -2;
                    for (int q = 0; q < 5; q++)
                        if (v->type == ARGAND_JSON_STRING && argand_json_string_equal(j, k + 1, kinds[q])) kind = q;
                    bad = kind < 0;
                    continue;
                }
                if (argand_json_string_equal(j, k, "coordinated")) { bad = v->type != ARGAND_JSON_TRUE && v->type != ARGAND_JSON_FALSE; continue; }
                size_t q = 0;
                while (q < 6 && !argand_json_string_equal(j, k, ranges[q].name)) q++;
                if (q == 6 || v->type != ARGAND_JSON_NUMBER || !(v->number >= ranges[q].low && v->number <= ranges[q].high)) { bad = true; continue; }
                if (q == 0) ms = v->number;
            }
            if (bad || kind < 0) return argand_scene_context_fail(c, "steps", "Invalid manoeuvre");
            total += (double)(uint64_t)(ms * 1000 + .5);
        }
        /* A repeating pass of no time has nothing to repeat: refused here, not at every frame. */
        if (total == 0 && argand_scene_bool(argand_scene_get(a, "repeat")))
            return argand_scene_context_fail(c, "repeat", "A repeating flight needs a step that lasts some time");
    } else if (argand_scene_present(cruise)) {
        if ((r_unused_members(c, cruise, "cruise", "speed heading")) || number_member(cruise, "speed", -1e9, 1e9))
            return argand_scene_context_fail(c, "cruise", "Invalid cruise");
        const ArgandJson *j = argand_scene_json(cruise, &token);
        const uint32_t heading = argand_json_field(j, token, "heading");
        if (heading != ARGAND_JSON_NONE) {
            const uint32_t yaw = argand_json_field(j, heading, "yaw"), pitch = argand_json_field(j, heading, "pitch");
            bool bad = argand_json_token(j, heading)->type != ARGAND_JSON_OBJECT || yaw == ARGAND_JSON_NONE || pitch == ARGAND_JSON_NONE;
            for (uint32_t k = bad ? ARGAND_JSON_NONE : argand_json_first(j, heading); k != ARGAND_JSON_NONE; k = argand_json_after(j, heading, k))
                bad |= !argand_json_string_equal(j, k, "yaw") && !argand_json_string_equal(j, k, "pitch");
            bad = bad || argand_json_token(j, yaw)->type != ARGAND_JSON_NUMBER || !(fabs(argand_json_token(j, yaw)->number) <= 1e9) ||
                  argand_json_token(j, pitch)->type != ARGAND_JSON_NUMBER || !(fabs(argand_json_token(j, pitch)->number) <= 1e9);
            if (bad) return argand_scene_context_fail(c, "cruise", "Invalid cruise heading");
        }
    } else {
        const ArgandJson *j = argand_scene_json(orbit, &token);
        bool bad = argand_json_token(j, token)->type != ARGAND_JSON_OBJECT || r_unused_members(c, orbit, "orbit", "mode target periodSeconds radialRate bank") ||
                   number_member(orbit, "periodSeconds", 1e-9, 1e9) || number_member(orbit, "radialRate", -1e9, 1e9) || number_member(orbit, "bank", -1e9, 1e9);
        const uint32_t mode = bad ? ARGAND_JSON_NONE : argand_json_field(j, token, "mode"), target = bad ? ARGAND_JSON_NONE : argand_json_field(j, token, "target");
        if (mode != ARGAND_JSON_NONE && !argand_json_string_equal(j, mode, "stable") && !argand_json_string_equal(j, mode, "escape") && !argand_json_string_equal(j, mode, "falling")) bad = true;
        double at[3] = {0, 0, 0};
        if (target != ARGAND_JSON_NONE) {
            if (argand_json_token(j, target)->type != ARGAND_JSON_ARRAY || argand_json_token(j, target)->count != 3) bad = true;
            uint32_t v = bad ? ARGAND_JSON_NONE : argand_json_first(j, target);
            for (int k = 0; v != ARGAND_JSON_NONE; k++, v = argand_json_after(j, target, v)) {
                if (argand_json_token(j, v)->type != ARGAND_JSON_NUMBER || !(fabs(argand_json_token(j, v)->number) <= 1e9)) bad = true;
                else at[k] = argand_json_token(j, v)->number;
            }
        }
        if (bad) return argand_scene_context_fail(c, "orbit", "Invalid orbit");
        /* A falling radius is radius * exp(-radialRate t / radius): a negative rate makes it grow without bound, and the
         * poses then run out of range (at -1000 after 35 seconds, at -0.1 after 96 hours). Only escape takes one. */
        const uint32_t rate = argand_json_field(j, token, "radialRate");
        if (mode != ARGAND_JSON_NONE && argand_json_string_equal(j, mode, "falling") && rate != ARGAND_JSON_NONE && argand_json_token(j, rate)->number < 0)
            return argand_scene_context_fail(c, "orbit", "A falling orbit needs radialRate zero or more: a negative rate is for escape");
        const ArgandJson *cam = catalog_record(c, "old.camera");
        double p[3] = {0, 10, 48};
        const uint32_t pos = cam ? argand_json_field(cam, 0, "position") : ARGAND_JSON_NONE;
        if (pos != ARGAND_JSON_NONE) for (uint32_t v = argand_json_first(cam, pos), k = 0; v != ARGAND_JSON_NONE && k < 3; v = argand_json_after(cam, pos, v), k++) p[k] = argand_json_token(cam, v)->number;
        const double dx = p[0] - at[0], dy = p[1] - at[1], dz = p[2] - at[2];
        if (!(sqrt(dx * dx + dy * dy + dz * dz) > 0)) return argand_scene_context_fail(c, "orbit", "Orbit target equals camera");
    }
    if (catalog_record(c, "old.flight")) return argand_scene_context_fail(c, NULL, "a second flight is not drawn by the catalog vocabulary so far");
    return ARGAND_RESULT_OK;
}

static ArgandResult flight_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.flight\",\"id\":\"old.flight\",\"old.atUs\":%lld}", (long long)argand_scene_context_time(c));
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : catalog_shell(c);
}

/* The source sky's controls. */
static ArgandResult sky_check(ArgandSceneContext *c, const ArgandSceneArgs *a)
{
    static const char *const names[] = {"worldSeed", "skyDensity", "skyRadius", "skyExposure", "trailMs", "textLightness", "textChroma"};
    const ArgandSceneArg profile = argand_scene_get(a, "starProfile");
    if (text_equal(profile, "default")) {
        for (size_t k = 0; k < 7; k++)
            if (argand_scene_present(argand_scene_get(a, names[k]))) return argand_scene_context_fail(c, names[k], "Invalid source sky controls");
        return ARGAND_RESULT_OK;
    }
    ArgandResult r = integer_in(c, a, "worldSeed", 0, 4294967295.0);
    if (!r) r = integer_in(c, a, "skyDensity", 1, 18);
    if (!r) r = number_in(c, a, "skyRadius", 80, 360);
    if (!r) r = number_in(c, a, "skyExposure", 100, 30000);
    if (!r) r = number_in(c, a, "trailMs", 0, 250);
    if (!r) r = number_in(c, a, "textLightness", .35, .95);
    if (!r) r = number_in(c, a, "textChroma", 0, .3);
    return r;
}

/* The merged pose: near must stay below far. */
static ArgandResult camera_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    const ArgandJson *camera = catalog_record(c, "old.camera");
    if (!(catalog_number(camera, "near", .15) < catalog_number(camera, "far", 500)))
        return argand_scene_context_fail(c, NULL, "Camera near must be less than far");
    return catalog_shell(c);
}


/* ---- weather identities and surface fields ----
 * The weather-catalog example draws each identity from formulas whose
 * parameters are its Gallery study's commands (studies.inc). Every field of
 * the emitter, field and style commands must equal the study's (the
 * formulas were made for those values), and the world must be in the
 * workbench presentation, whose viewport the formulas project into.
 * The shell draws each emitter and field record into the world raster
 * (vocabulary.c). */

static const char *study_of(const char *identity)
{
    for (size_t i = 0; i < sizeof studies / sizeof *studies; i++)
        if (!strcmp(studies[i].identity, identity)) return studies[i].commands;
    return NULL;
}

static bool variable(const char *op, const char *name)
{
    /* Moving a simulated identity's emitter changes what its formula draws
     * (snowglobe: 166 of 4000 cells at 0.9 s), so no field but the id is free. */
    (void)op;
    return !strcmp(name, "id");
}

/* The record of op equals the study's command of op for the identity, but
 * for the formulas' parameters; fails naming the first field that differs. */
static ArgandResult match_study(ArgandSceneContext *c, const char *identity, const char *op, const ArgandJson *record)
{
    const char *text = study_of(identity);
    if (!text) {
        char message[160];
        snprintf(message, sizeof message, "identity %s is not drawn by the catalog vocabulary", identity);
        return argand_scene_context_fail(c, "effect", message);
    }
    static const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 16, .depth = 0};
    ArgandJson *j;
    if (argand_json_parse(NULL, (ArgandByteView){text, strlen(text)}, &limits, &j, NULL)) return ARGAND_RESULT_ALLOCATION_FAILED;
    uint32_t command = ARGAND_JSON_NONE;
    for (uint32_t k = argand_json_first(j, 0); k != ARGAND_JSON_NONE; k = argand_json_after(j, 0, k))
        if (argand_json_string_equal(j, argand_json_field(j, k, "op"), op)) command = k;
    ArgandResult r = ARGAND_RESULT_OK;
    char at[96] = "", message[200];
    if (command == ARGAND_JSON_NONE) { snprintf(at, sizeof at, "op"); snprintf(message, sizeof message, "%s has no %s in its study", identity, op); }
    for (uint32_t k = command == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(j, command); !at[0] && k != ARGAND_JSON_NONE; k = argand_json_after(j, command, k)) {
        char name[64];
        argand_json_string(j, k, name, sizeof name, NULL);
        if (!strcmp(name, "op") || variable(op, name)) continue;
        const uint32_t mine = argand_json_field(record, 0, name);
        if (mine == ARGAND_JSON_NONE || !argand_json_equal(record, mine, j, k + 1)) {
            snprintf(at, sizeof at, "%s", name);
            snprintf(message, sizeof message, "only the value %s's study gives is drawn by the catalog vocabulary", identity);
        }
    }
    for (uint32_t k = argand_json_first(record, 0); !at[0] && command != ARGAND_JSON_NONE && k != ARGAND_JSON_NONE; k = argand_json_after(record, 0, k)) {
        char name[64];
        argand_json_string(record, k, name, sizeof name, NULL);
        if (!strncmp(name, "old.", 4) || !strcmp(name, "id") || !strcmp(name, "parent") || variable(op, name) ||
            argand_json_field(j, command, name) != ARGAND_JSON_NONE) continue;
        snprintf(at, sizeof at, "%s", name);
        snprintf(message, sizeof message, "not in %s's study: not drawn by the catalog vocabulary", identity);
    }
    argand_json_destroy(j);
    return at[0] ? argand_scene_context_fail(c, at, message) : r;
}

static ArgandResult workbench(ArgandSceneContext *c)
{
    char presentation[16];
    catalog_text(catalog_record(c, "old.environment"), "presentation", presentation, sizeof presentation, "workbench");
    return strcmp(presentation, "workbench") ?
        argand_scene_context_fail(c, NULL, "weather and fields are drawn by the catalog vocabulary in the workbench presentation only") : ARGAND_RESULT_OK;
}

static ArgandResult emitter_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    if (workbench(c)) return ARGAND_RESULT_INVALID_ARGUMENT;
    char id[64], effect[96];
    catalog_record_id("emitter", argand_scene_number(argand_scene_get(a, "id")), id);
    const ArgandJson *record = catalog_record(c, id);
    if (!catalog_text(record, "effect", effect, sizeof effect, NULL))
        return argand_scene_context_fail(c, "effect", "an emitter without an effect is not drawn by the catalog vocabulary");
    ArgandResult r = floor_receiver_check(c);
    if (!r) r = match_study(c, effect, "emitter", record);
    return r ? r : catalog_shell(c);
}

/* ---- surface fields ----
 * Every field command makes a new field: an element "old.field-<id>" of op
 * catalog.field-instance holding the field as resolved
 * (defaults of newField, the optics and paint tables, the authored values)
 * and its slot, which orders overlapping fields. "old.field-next" keeps
 * the catalog id counter. */

static const char *const field_effects[] = {"surface-field/silk-tide", "surface-field/satin-rings", "surface-field/opal-fronts",
                                            "surface-field/interference-tide"};

static bool text_equal(ArgandSceneArg v, const char *s)
{
    const ArgandByteView t = argand_scene_text(v);
    return argand_scene_present(v) && t.count == strlen(s) && !memcmp(t.data, s, t.count);
}

static int field_algorithm(const ArgandSceneArgs *a)
{
    const ArgandSceneArg e = argand_scene_get(a, "effect");
    if (!argand_scene_present(e)) return 0;
    for (int k = 0; k < 4; k++)
        if (text_equal(e, field_effects[k])) return k;
    return -1;
}

static bool field_controls(const ArgandSceneArgs *a)
{
    static const char *const options[] = {"continuous", "falloff", "frequency", "phase", "interference", "velocity", "surface", "material"};
    for (size_t k = 0; k < 8; k++)
        if (argand_scene_present(argand_scene_get(a, options[k]))) return true;
    return false;
}

static double arg_or(const ArgandSceneArgs *a, const char *name, double fallback)
{
    const ArgandSceneArg v = argand_scene_get(a, name);
    return argand_scene_present(v) ? argand_scene_number(v) : fallback;
}

static ArgandResult field_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const int algorithm = field_algorithm(a);
    if (algorithm < 0) return argand_scene_context_fail(c, "effect", "Unknown native surface field");
    ArgandResult r = number_in(c, a, "x", -2147483648.0, 2147483647.0);
    if (!r) r = number_in(c, a, "y", -2147483648.0, 2147483647.0);
    if (r) return r;
    size_t live = 0;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        argand_scene_context_element_at(c, i, &op);
        if (!strcmp(op, "catalog.field-instance")) live++;
    }
    if (live >= 192) return argand_scene_context_fail(c, NULL, "Field capacity");
    const bool paint = text_equal(argand_scene_get(a, "paint"), "source");
    const ArgandSceneArg optics_arg = argand_scene_get(a, "optics");
    const bool optics = argand_scene_present(optics_arg) ? text_equal(optics_arg, "source") : paint;
    if (paint && !optics) return argand_scene_context_fail(c, "paint", "Painted fields require source optics");
    r = duration_in(c, a, "lifeMs", 60000000.0);
    if (!r) r = number_in(c, a, "speed", 0, 100);
    if (!r) r = number_in(c, a, "width", .05, 2147483647.0);
    if (!r) r = number_in(c, a, "strength", 0, 1);
    if (!r) r = integer_in(c, a, "material", 0, 15);
    if (!r) r = integer_in(c, a, "seed", 0, 4294967295.0);
    if (r) return r;
    if (argand_scene_present(argand_scene_get(a, "rings"))) {
        if ((r = integer_in(c, a, "rings", 1, 16))) return r;
        if (optics && algorithm != 0) return argand_scene_context_fail(c, "rings", "Rings apply to smooth source optics only");
    }
    if (field_controls(a)) {
        if ((r = integer_in(c, a, "falloff", 1, 8)) || (r = number_in(c, a, "frequency", 0, 1000)) || (r = number_in(c, a, "phase", -3600, 3600)) ||
            (r = number_in(c, a, "interference", 0, 1)))
            return r;
        const ArgandSceneArg v = argand_scene_get(a, "velocity");
        if (argand_scene_present(v)) {
            if (argand_scene_items(v) != 2) return argand_scene_context_fail(c, "velocity", "Field velocity has two axes");
            for (size_t k = 0; k < 2; k++) {
                const double x = argand_scene_number(argand_scene_item(v, k));
                if (!(x >= -100 && x <= 100)) return argand_scene_context_fail(c, "velocity", "Field velocity range");
            }
        }
        uint32_t token;
        const ArgandJson *j = argand_scene_json(argand_scene_get(a, "surface"), &token);
        if (j) {
            static const char *const keys[] = {"x", "y", "width", "height"};
            if (argand_json_token(j, token)->type != ARGAND_JSON_OBJECT) return argand_scene_context_fail(c, "surface", "Declared field surface rectangle");
            for (uint32_t k = argand_json_first(j, token); k != ARGAND_JSON_NONE; k = argand_json_after(j, token, k)) {
                bool known = false;
                for (int q = 0; q < 4; q++) known |= argand_json_string_equal(j, k, keys[q]);
                if (!known) return argand_scene_context_fail(c, "surface", "Declared field surface rectangle");
            }
            for (int q = 0; q < 4; q++) {
                const uint32_t f = argand_json_field(j, token, keys[q]);
                if (f == ARGAND_JSON_NONE) return argand_scene_context_fail(c, "surface", "Declared field surface rectangle");
                const ArgandJsonToken *t = argand_json_token(j, f);
                const double low = q < 2 ? -2147483648.0 : .05;
                if (t->type != ARGAND_JSON_NUMBER || !(t->number >= low && t->number <= 2147483647.0))
                    return argand_scene_context_fail(c, "surface", "Field surface range");
            }
        }
        if (argand_scene_present(argand_scene_get(a, "material")))
            return argand_scene_context_fail(c, "material", "fields painted in a material are not drawn by the catalog vocabulary so far");
    }
    if (paint) {
        /* The painted-field validity check over the resolved field. */
        static const double speeds[] = {9, 12, 48, 20}, strengths[] = {1, .6, .85, .8}, lives[] = {3600, 3200, 5000, 4200};
        static const double widths[] = {1.5, 1.7, .25, 1.2};
        const double width = arg_or(a, "width", widths[algorithm]), speed = arg_or(a, "speed", speeds[algorithm]);
        const double life = arg_or(a, "lifeMs", lives[algorithm]);
        (void)strengths;
        bool valid = !argand_scene_bool(argand_scene_get(a, "continuous")) && arg_or(a, "frequency", 100) == 100 && !arg_or(a, "phase", 0) &&
                     !arg_or(a, "interference", 0) && arg_or(a, "falloff", 2) == 2;
        if (algorithm == 0) valid &= width >= .0625 && width <= 32 && speed >= .00390625 && life >= 100 && life <= 30000 && arg_or(a, "rings", 0) <= 6;
        if (algorithm == 1) valid &= width == 1.7;
        if (algorithm == 2) valid &= speed >= 1 && speed <= 70 && life >= 100 && life <= 12000 && width == .25;
        if (algorithm == 3) valid &= width == 1.2 && speed <= 70 && life >= 200 && life <= 10000;
        if (!valid) return argand_scene_context_fail(c, NULL, "Invalid field painting controls");
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult field_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const int algorithm = field_algorithm(a);
    const double id = catalog_number(catalog_record(c, "old.field-next"), "next", 1);
    const ArgandTimeUs now = argand_scene_context_time(c);
    /* The lowest slot no live field holds (a field's slot is freed when it expires). */
    bool taken[192] = {false};
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *element = argand_scene_context_element_at(c, i, &op);
        const ArgandJson *r = strcmp(op, "catalog.field-instance") ? NULL : catalog_record(c, element);
        if (!r) continue;
        const uint32_t p = argand_json_field(r, 0, "params");
        const double at = p != ARGAND_JSON_NONE && argand_json_field(r, p, "atUs") != ARGAND_JSON_NONE ? argand_json_token(r, argand_json_field(r, p, "atUs"))->number : 0;
        const double life = p != ARGAND_JSON_NONE && argand_json_field(r, p, "lifeUs") != ARGAND_JSON_NONE ? argand_json_token(r, argand_json_field(r, p, "lifeUs"))->number : 0;
        const uint32_t cont = p == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(r, p, "continuous");
        const bool continuous = cont != ARGAND_JSON_NONE && argand_json_token(r, cont)->number != 0;
        const double slot = catalog_number(r, "slot", 0);
        if ((continuous || (double)now - at < life) && slot >= 0 && slot < 192) taken[(int)slot] = true;
    }
    int slot = 0;
    while (slot < 191 && taken[slot]) slot++;
    const bool paint = text_equal(argand_scene_get(a, "paint"), "source");
    const ArgandSceneArg optics_arg = argand_scene_get(a, "optics");
    const bool optics = argand_scene_present(optics_arg) ? text_equal(optics_arg, "source") : paint;
    const CatalogSize size = catalog_size(c);
    double width = 1.4, speed = 8, strength = .65, life = 3000000;
    double seed = (double)argand_hash32((uint32_t)catalog_number(catalog_record(c, "old.shell"), "seed", 2030) ^ (uint32_t)id);
    if (optics) {
        static const double widths[] = {1.5, 1.7, .25, 1.2}, speeds[] = {10, 12, 48, 20}, strengths[] = {.28, .38, .85, .8};
        static const double lives[] = {3200000, 2400000, 5000000, 4200000};
        width = widths[algorithm], speed = speeds[algorithm], strength = strengths[algorithm], life = lives[algorithm];
    }
    if (paint) {
        static const double speeds[] = {9, 12, 48, 20}, strengths[] = {1, .6, .85, .8}, lives[] = {3600000, 3200000, 5000000, 4200000};
        speed = speeds[algorithm], strength = strengths[algorithm], life = lives[algorithm];
        seed = algorithm < 2 ? id : 2030;
    }
    const bool controls = optics || argand_scene_present(argand_scene_get(a, "rings")) || field_controls(a);
    CatalogText t = {0};
    catalog_put(&t, "[{\"op\":\"catalog.field-instance\",\"id\":\"old.field-%.0f\",\"parent\":\"shell.records\",\"slot\":%d,\"params\":{"
                    "\"id\":%.0f,\"seed\":%.0f,\"x\":%.17g,\"y\":%.17g,\"width\":%.17g,\"speed\":%.17g,\"strength\":%.17g,"
                    "\"atUs\":%lld,\"lifeUs\":%.17g,\"algorithm\":%d,\"optics\":%d,\"paint\":%d",
                id, slot, id, arg_or(a, "seed", seed), arg_or(a, "x", size.columns * .5), arg_or(a, "y", size.rows * .5),
                arg_or(a, "width", width), arg_or(a, "speed", speed), arg_or(a, "strength", strength), (long long)now,
                argand_scene_present(argand_scene_get(a, "lifeMs")) ? argand_scene_number(argand_scene_get(a, "lifeMs")) * 1000 : life, algorithm,
                optics ? algorithm + 1 : 0, paint ? 1 : 0);
    if (controls) {
        const ArgandSceneArg v = argand_scene_get(a, "velocity");
        catalog_put(&t, ",\"continuous\":%d,\"falloff\":%.0f,\"frequency\":%.17g,\"phase\":%.17g,\"interference\":%.17g,\"vx\":%.17g,\"vy\":%.17g",
                    argand_scene_bool(argand_scene_get(a, "continuous")) ? 1 : 0, arg_or(a, "falloff", 2), arg_or(a, "frequency", 100),
                    arg_or(a, "phase", 0), arg_or(a, "interference", 0), argand_scene_present(v) ? argand_scene_number(argand_scene_item(v, 0)) : 0,
                    argand_scene_present(v) ? argand_scene_number(argand_scene_item(v, 1)) : 0);
        uint32_t token;
        const ArgandJson *j = argand_scene_json(argand_scene_get(a, "surface"), &token);
        if (j) {
            const ArgandByteView span = argand_json_span(j, token);
            catalog_put(&t, ",\"surface\":%.*s", (int)span.count, span.data);
        }
    }
    const ArgandSceneArg rings = argand_scene_get(a, "rings");
    /* Source optics carry the algorithm in their controls; rings are the count. */
    if (argand_scene_present(rings)) catalog_put(&t, ",\"rings\":%.0f", argand_scene_number(rings));
    catalog_put(&t, "}},{\"op\":\"catalog.counter\",\"id\":\"old.field-next\",\"parent\":\"shell.records\",\"next\":%.0f}]", id + 1);
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : catalog_shell(c);
}

static ArgandResult field_remove_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg idv = argand_scene_get(a, "id");
    const double id = argand_scene_number(idv);
    if (!argand_scene_present(idv) || !(id >= 1 && id <= 4294967294.0) || !whole(id)) return argand_scene_context_fail(c, "id", "Field ID");
    char record[64];
    catalog_record_id("field", id, record);
    const ArgandJson *r = catalog_record(c, record);
    if (r) {
        /* An expired field is gone from the catalog scene. */
        const uint32_t p = argand_json_field(r, 0, "params");
        const uint32_t at = argand_json_field(r, p, "atUs"), life = argand_json_field(r, p, "lifeUs"), cont = argand_json_field(r, p, "continuous");
        const bool continuous = cont != ARGAND_JSON_NONE && argand_json_token(r, cont)->number != 0;
        if (continuous || (double)argand_scene_context_time(c) - argand_json_token(r, at)->number < argand_json_token(r, life)->number) return ARGAND_RESULT_OK;
    }
    return argand_scene_context_fail(c, NULL, "Missing field");
}

static ArgandResult field_remove(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    return remove_record(c, "field", a);
}

static ArgandResult instance_realize(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    if (argand_scene_context_node(c).tree) return ARGAND_RESULT_OK;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId out;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c),
                                                   (ArgandMountOptions){.enabled = false, .focusable = false, .hit_testable = false}, &box, &out);
    return r ? r : argand_scene_context_bind(c, out);
}

/* A style op is drawn with the identity whose study authors it: the
 * emitter with the same id must exist, and the style must equal the study's. */
static ArgandResult style_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    const char *op = ((const CatalogOp *)user)->name;
    char id[64], emitter[64], effect[96];
    const double n = argand_scene_number(argand_scene_get(a, "id"));
    catalog_record_id(op, n, id);
    catalog_record_id("emitter", n, emitter);
    if (!catalog_text(catalog_record(c, emitter), "effect", effect, sizeof effect, NULL))
        return argand_scene_context_fail(c, "id", "a style is drawn with an existing emitter of the same id");
    return match_study(c, effect, op, catalog_record(c, id));
}

/* reset: every catalog object is removed and the world is the default
 * again, under the seed given (or the current one). The prompt's own record
 * stays when preservePrompt is set. The scene's clock and its value layer
 * (defined values, rules, schedules) are not catalog objects and are kept. */
static ArgandResult reset_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    return integer_in(c, a, "seed", 0, 4294967295.0);
}

static ArgandResult reset_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const bool keep_prompt = argand_scene_bool(argand_scene_get(a, "preservePrompt"));
    const ArgandSceneArg seed = argand_scene_get(a, "seed");
    CatalogText t = {0};
    catalog_put(&t, "[");
    bool first = true;
    /* Newest first, so a record goes before anything it was made under. */
    for (size_t i = argand_scene_context_element_count(c); i-- > 0;) {
        const char *op = NULL, *id = argand_scene_context_element_at(c, i, &op);
        if (!id || !op || strncmp(op, "catalog.", 8) || !strcmp(op, "catalog.shell")) continue;
        if (keep_prompt && (!strcmp(op, "catalog.prompt") || !strcmp(op, "catalog.prompt-state"))) continue;
        catalog_put(&t, "%s{\"op\":\"remove\",\"id\":\"%s\"}", first ? "" : ",", id);
        first = false;
    }
    if (argand_scene_present(seed))
        catalog_put(&t, "%s{\"op\":\"catalog.shell\",\"id\":\"old.shell\",\"seed\":%.0f}", first ? "" : ",", argand_scene_number(seed));
    catalog_put(&t, "]");
    ArgandResult r = first && !argand_scene_present(seed) ? ARGAND_RESULT_OK : catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : catalog_shell(c);
}

ArgandResult catalog_register_world(ArgandScene *scene)
{
    const CatalogOp ops[] = {
        {.name = "reset", .supported = "preservePrompt seed", .drives = "remove of every catalog record; the shell's seed; the shell again",
         .check = reset_check, .apply = reset_apply, .flags = CATALOG_NO_RECORD},
        {.name = "resize", .supported = "width height", .drives = "shell layout: box, layer-view, prompt, header sizes",
         .check = resize_check, .apply = resync, .flags = CATALOG_SINGLETON},
        {.name = "environment", .supported = "background stars sampling style presentation starFar starProfile worldSeed skyDensity "
                                             "skyRadius skyExposure trailMs textLightness textChroma",
         .drives = "panel fill; layer-view raster sampling; weather-environment (solid background, default starfield)",
         .check = environment_check, .apply = resync, .flags = CATALOG_SINGLETON},
        {.name = "camera", .supported = "position yaw pitch roll fov near far span orthographic profile navigation target moveSpeed "
                                        "turnSpeed sensitivity",
         .drives = "the world's camera: catalog-environment, catalog-floor, weather draws (perspective or orthographic)",
         .check = camera_check, .apply = camera_apply,
         .flags = CATALOG_SINGLETON},
        {.name = "floor",
         .supported = "enabled visible height restitution friction settleSpeed reentrainWindSpeed maxIndividual maxTiles overflow "
                      "retentionMs cellSize alpha fadeMs evaporation sampling",
         .drives = "layer-view draw catalog-floor (weather-catalog floor_draw: grid and matte at height, alpha, sampling); "
                   "receiver fields checked against the weather formulas' floor",
         .check = floor_check, .apply = floor_apply, .flags = CATALOG_SINGLETON},
        {.name = "electrical-arc", .supported = "id points points[].* seed material speed jitter alpha flicker delayMs holdMs fadeMs repeatMs",
         .drives = "layer-view draw catalog-electrical (argand_weather_arc_draw)", .check = arc_check, .apply = arc_apply,
         .fixed = "material"},
        {.name = "flight", .supported = "profile repeat steps steps[].* cruise cruise.* orbit orbit.*",
         .drives = "the world's camera as an ArgandFlightPlan (argand_flight_pose) sampled at the frame time; the source sky's trail",
         .check = flight_check, .apply = flight_apply, .flags = CATALOG_SINGLETON},
        {.name = "remove-electrical-arc", .supported = "id", .drives = "remove of the arc's record", .check = arc_remove_check,
         .apply = arc_remove, .flags = CATALOG_NO_RECORD},
    };
    static const struct { const char *name, *fields; } styles[] = {
        {"atelier-style", "eventId id paint seed"}, {"corona-style", "durationMs id intensity paint speed width"},
        {"kinetic-style", "eventId id paint seed"}, {"observatory-style", "durationMs id intensity paint seed speed"},
        {"studio-style", "id novaDurationMs paint rippleOpacity rippleRings rippleSpeed seed strength"},
        {"thermal-style", "id lifeMs paint seed"}, {"world-style", "count gravity id lifeMs paint scale seed"}};
    const CatalogOp weather[] = {
        {.name = "emitter", .supported = "alpha birthOrientation count effect extent gravity id lifetimeMaxMs lifetimeMinMs position runningTimeMs sizeMax sizeMin wind",
         .drives = "layer-view draws and paints: weather-samples, weather-paint (weather-catalog identity formulas)", .apply = emitter_apply,
         .fixed = "alpha birthOrientation count effect extent gravity lifetimeMaxMs lifetimeMinMs position runningTimeMs sizeMax sizeMin wind"},
        {.name = "field",
         .supported = "effect x y lifeMs speed width strength seed continuous falloff frequency phase interference velocity "
                      "surface surface.* rings optics paint",
         .drives = "layer-view draw catalog-field (argand_surface_field_blend: band, rings, optics) and paint "
                   "catalog-field-paint (argand_surface_field_paint: the painters)",
         .check = field_check, .apply = field_apply, .flags = CATALOG_NO_RECORD},
        {.name = "remove-field", .supported = "id", .drives = "remove of the field's element", .check = field_remove_check,
         .apply = field_remove, .flags = CATALOG_NO_RECORD},
    };
    static const ArgandSceneField instance_fields[] = {
        {.name = "slot", .type = ARGAND_SCENE_NUMBER, .help = "The field's slot, which orders overlapping fields."},
        {.name = "params", .type = ARGAND_SCENE_JSON, .help = "The field as resolved (catalog-field params)."}};
    static const ArgandSceneField counter_fields[] = {{.name = "next", .type = ARGAND_SCENE_NUMBER, .help = "The next catalog id."}};
    ArgandResult r = argand_scene_register(scene, &(ArgandSceneOp){.name = "catalog.field-instance", .help = "One catalog surface field.",
                                                                   .kind = ARGAND_SCENE_OP_ELEMENT, .fields = instance_fields, .field_count = 2,
                                                                   .apply = instance_realize});
    if (!r) r = argand_scene_register(scene, &(ArgandSceneOp){.name = "catalog.counter", .help = "A catalog id counter.", .kind = ARGAND_SCENE_OP_ELEMENT,
                                                              .fields = counter_fields, .field_count = 1, .apply = instance_realize});
    for (size_t i = 0; !r && i < sizeof ops / sizeof *ops; i++) r = catalog_implement(scene, &ops[i]);
    for (size_t i = 0; !r && i < sizeof weather / sizeof *weather; i++) r = catalog_implement(scene, &weather[i]);
    for (size_t i = 0; !r && i < sizeof styles / sizeof *styles; i++)
        r = catalog_implement(scene, &(CatalogOp){.name = styles[i].name, .supported = styles[i].fields,
                                                  .drives = "the weather identity's style, as its study authors it", .apply = style_apply,
                                                  .fixed = styles[i].fields});
    return r;
}

/* ---- the "original"-profile flight as an ArgandFlightPlan ---- */

static double member_number(const ArgandJson *j, uint32_t at, const char *name, double fallback)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static bool member_true(const ArgandJson *j, uint32_t at, const char *name)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_TRUE;
}

static ArgandVec3 member_vector(const ArgandJson *j, uint32_t at, const char *name, ArgandVec3 fallback)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    if (f == ARGAND_JSON_NONE || argand_json_token(j, f)->type != ARGAND_JSON_ARRAY || argand_json_token(j, f)->count != 3) return fallback;
    const uint32_t x = argand_json_first(j, f), y = argand_json_after(j, f, x), z = argand_json_after(j, f, y);
    return (ArgandVec3){argand_json_token(j, x)->number, argand_json_token(j, y)->number, argand_json_token(j, z)->number};
}

bool catalog_camera_pose(const ArgandJson *j, uint32_t camera, ArgandTimeUs now, ArgandCameraPose *out)
{
    *out = (ArgandCameraPose){.position = member_vector(j, camera, "position", (ArgandVec3){0, 10, 48}), .yaw = member_number(j, camera, "yaw", 0),
                              .pitch = member_number(j, camera, "pitch", -8), .roll = member_number(j, camera, "roll", 0)};
    const uint32_t flight = camera == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, camera, "flight");
    if (flight == ARGAND_JSON_NONE) return true;
    ArgandFlightStep steps[64];
    /* No clamp on the view: a pitch past the vertical is a loop, and a clamped view would freeze while the path goes on. */
    ArgandFlightPlan plan = {.origin = *out};
    const uint32_t list = argand_json_field(j, flight, "steps"), cruise = argand_json_field(j, flight, "cruise"), orbit = argand_json_field(j, flight, "orbit");
    static const char *const kinds[] = {"cruise", "turn", "climb", "dive", "roll"};
    if (list != ARGAND_JSON_NONE) {
        plan.kind = ARGAND_FLIGHT_PLAN_STEPS;
        plan.profile = ARGAND_FLIGHT_CONSTANT_RATE;
        plan.repeat = member_true(j, flight, "repeat");
        plan.steps = steps;
        for (uint32_t t = argand_json_first(j, list); t != ARGAND_JSON_NONE && plan.step_count < 64; t = argand_json_after(j, list, t)) {
            ArgandFlightStep *m = &steps[plan.step_count++];
            int kind = 0;
            const uint32_t k = argand_json_field(j, t, "kind");
            for (int q = 0; q < 5; q++)
                if (k != ARGAND_JSON_NONE && argand_json_string_equal(j, k, kinds[q])) kind = q;
            const uint32_t coordinated = argand_json_field(j, t, "coordinated");
            /* The kind's own angle is its degrees; the other two are combined with it. */
            *m = (ArgandFlightStep){.kind = (ArgandFlightStepKind)kind, .duration_us = (ArgandTimeUs)(member_number(j, t, "durationMs", 1000) * 1000 + .5),
                                    .speed = member_number(j, t, "speed", 0),
                                    .degrees = member_number(j, t, kind == 1 ? "yaw" : kind == 4 ? "roll" : "pitch", 0),
                                    .bank = member_number(j, t, "bank", 28),
                                    .coordinated = coordinated == ARGAND_JSON_NONE || argand_json_token(j, coordinated)->type == ARGAND_JSON_TRUE,
                                    .yaw = kind == 1 ? 0 : member_number(j, t, "yaw", 0),
                                    .pitch = kind == 2 || kind == 3 ? 0 : member_number(j, t, "pitch", 0),
                                    .roll = kind == 4 ? 0 : member_number(j, t, "roll", 0)};
        }
    } else if (cruise != ARGAND_JSON_NONE) {
        plan.kind = ARGAND_FLIGHT_PLAN_CRUISE;
        plan.cruise_speed = member_number(j, cruise, "speed", 0);
        const uint32_t heading = argand_json_field(j, cruise, "heading");
        if (heading != ARGAND_JSON_NONE) {
            plan.heading = true;
            plan.heading_yaw = member_number(j, heading, "yaw", 0);
            plan.heading_pitch = member_number(j, heading, "pitch", 0);
        }
    } else if (orbit != ARGAND_JSON_NONE) {
        plan.kind = ARGAND_FLIGHT_PLAN_ORBIT;
        const uint32_t mode = argand_json_field(j, orbit, "mode");
        plan.orbit = (ArgandFlightOrbit){.law = mode != ARGAND_JSON_NONE && argand_json_string_equal(j, mode, "escape") ? ARGAND_FLIGHT_ORBIT_ESCAPE :
                                            mode != ARGAND_JSON_NONE && argand_json_string_equal(j, mode, "falling") ? ARGAND_FLIGHT_ORBIT_FALLING : ARGAND_FLIGHT_ORBIT_STABLE,
                                     .target = member_vector(j, orbit, "target", (ArgandVec3){0, 0, 0}),
                                     .period_seconds = member_number(j, orbit, "periodSeconds", 24), .radial_rate = member_number(j, orbit, "radialRate", 1.2),
                                     .bank = member_number(j, orbit, "bank", 0), .min_radius = 2};
    } else return true;
    const ArgandTimeUs start = (ArgandTimeUs)member_number(j, flight, "startUs", 0);
    return argand_flight_pose(&plan, now > start ? now - start : 0, NULL, out) == ARGAND_RESULT_OK;
}
