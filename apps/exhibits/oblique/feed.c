/* Oblique Sky: the feed. The sky is the SDK's: the stock haze sky field
 * behind a lattice of stock stars in a clear volume (brighter glyphs for
 * nearer, brighter stars, a twinkle, streaks scaled by light), drifting
 * along a heading under a camera that wanders. The feed holds the nine
 * settings a visitor changes and the camera's place, and sends them as
 * scene fields: the drift's velocity and trail, the lattice's density, the
 * twinkle, the haze's depth, turn and heading, and the camera's pose. */
#include "exhibit_embed.h"

#include <argand/json.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HEADING, SLANT, SPEED, STREAK, DENSITY, TWINKLE, HAZE, TURN, ROAM, KNOBS, MAX_ACKS = 64 };

typedef struct Knob { const char *unit; double min, max, step, start; } Knob;
static const Knob knobs[KNOBS] = {
    [HEADING] = {"\xc2\xb0", -75, 75, 5, 30},     [SLANT] = {"\xc2\xb0", -60, 60, 4, 26},
    [SPEED] = {"", 0, 30, 1, 7},                   [STREAK] = {" ms", 0, 1200, 40, 320},
    [DENSITY] = {"", 1, 8, 1, 3},                  [TWINKLE] = {"%", 0, 100, 5, 80},
    [HAZE] = {"%", 0, 100, 4, 72},                 [TURN] = {" s", 10, 240, 10, 80},
    [ROAM] = {"", 0, 10, 0.5, 7},
};

typedef struct Sky {
    ArgandJsonWriter *writer;
    double value[KNOBS];
    int selected;
    bool changed, held, hidden, hidden_sent, dragging, clicked, last_flow;
    int drag_x, drag_y;
    double look_yaw, look_pitch;       /* where dragging has turned the camera, and where it is now */
    double yaw, pitch;
    double clock;                      /* the camera's own time: it stops while held */
    double flow[3], along[3];          /* the stars' velocity, and how far the camera has gone with them when it changed */
    ArgandTimeUs last, last_read, last_sky;
    uint64_t last_intent;
} Sky;

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

static void reset(Sky *s)
{
    for (int i = 0; i < KNOBS; ++i) s->value[i] = knobs[i].start;
    s->look_yaw = s->look_pitch = 0;
    s->held = false;
    s->changed = true;
}

static void open(Exhibit *exhibit)
{
    Sky *s = calloc(1, sizeof *s);
    exhibit->data = s;
    if (!s) return;
    if (argand_json_writer_create(NULL, (size_t)1 << 22, &s->writer)) { free(s); exhibit->data = NULL; return; }
    reset(s);
}

static void close_sky(Exhibit *exhibit)
{
    Sky *s = exhibit->data;
    if (s) argand_json_writer_destroy(s->writer);
    free(s);
    exhibit->data = NULL;
}

static void nudge(Sky *s, double steps)
{
    const Knob *k = &knobs[s->selected];
    s->value[s->selected] = clamp(s->value[s->selected] + steps * k->step, k->min, k->max);
    s->changed = true;
}

static void read_scene(Exhibit *exhibit, Sky *s);

/* The keys that change the sky, wherever the focus is. Dragging anywhere turns the camera; the wheel changes the
 * chosen setting. */
static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Sky *s = exhibit->data;
    if (!s) return false;
    /* A click in the list may have chosen another setting since the feed
     * last looked: look now, before a change applies to the old one. */
    if (s->clicked && (event->kind == ARGAND_EVENT_KEY || event->kind == ARGAND_EVENT_WHEEL)) {
        s->clicked = false;
        read_scene(exhibit, s);
    }
    switch (event->kind) {
    case ARGAND_EVENT_KEY: {
        if (event->data.key.state == ARGAND_KEY_RELEASE || (event->data.key.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT))) return false;
        const uint32_t key = event->data.key.key;
        if (key == ARGAND_KEY_UP || key == ARGAND_KEY_DOWN) {
            /* The list's own keys, kept here so a change that follows at
             * once applies to the setting just chosen. */
            s->selected = (s->selected + (key == ARGAND_KEY_UP ? KNOBS - 1 : 1)) % KNOBS;
            s->changed = true;
        } else if (key == ARGAND_KEY_LEFT) nudge(s, -1);
        else if (key == ARGAND_KEY_RIGHT) nudge(s, 1);
        else if (key == ' ') s->held = !s->held;
        else if (key == 'h') { s->hidden = !s->hidden; s->changed = true; }
        else if (key == 'r') reset(s);
        else return false;
        return true;
    }
    case ARGAND_EVENT_WHEEL:
        nudge(s, event->data.wheel.dy > 0 ? -1 : 1);
        return true;
    case ARGAND_EVENT_POINTER_DOWN:
        s->dragging = true;
        s->clicked = true;
        s->drag_x = event->data.pointer.position.x;
        s->drag_y = event->data.pointer.position.y;
        return false;                       /* the list still takes its clicks */
    case ARGAND_EVENT_POINTER_MOVE:
        if (!s->dragging || !event->data.pointer.pressed) { s->dragging = false; return false; }
        s->look_yaw = clamp(s->look_yaw + (event->data.pointer.position.x - s->drag_x) * 0.6, -50, 50);
        s->look_pitch = clamp(s->look_pitch - (event->data.pointer.position.y - s->drag_y) * 1.2, -35, 35);
        s->drag_x = event->data.pointer.position.x;
        s->drag_y = event->data.pointer.position.y;
        return true;
    case ARGAND_EVENT_POINTER_UP:
    case ARGAND_EVENT_POINTER_CANCEL:
        s->dragging = false;
        return false;
    default:
        return false;
    }
}

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

/* The list's choices, and every event acknowledged. */
static void read_scene(Exhibit *exhibit, Sky *s)
{
    if (argand_scene_snapshot(exhibit->scene, s->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 22, .tokens = (size_t)1 << 17, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(s->writer), &limits, &json, NULL)) return;
    uint64_t acks[MAX_ACKS];
    int count = 0;
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (count < MAX_ACKS) acks[count++] = id;
        if (id <= s->last_intent) continue;
        s->last_intent = id;
        const uint32_t event = argand_json_field(json, i, "event");
        if (event != ARGAND_JSON_NONE && argand_json_string_equal(json, event, "/element/knobs/choice-changed"))
            s->selected = (int)clamp(number(json, argand_json_field(json, i, "value"), s->selected), 0, KNOBS - 1);
    }
    const uint32_t live = argand_json_field(json, 0, "live"), focus = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "focus");
    if (!s->hidden && (focus == ARGAND_JSON_NONE || argand_json_token(json, focus)->type == ARGAND_JSON_NULL))
        exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"knobs\"}");
    argand_json_destroy(json);
    if (!count) return;
    char batch[MAX_ACKS * 40 + 8];
    int n = snprintf(batch, sizeof batch, "[");
    for (int i = 0; i < count; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
    snprintf(batch + n, sizeof batch - (size_t)n, "]");
    exhibit_command(exhibit, "%s", batch);
}

static void format_value(const Sky *s, int i, char *out, size_t size)
{
    const double v = s->value[i];
    if (i == SPEED || i == ROAM) snprintf(out, size, "%.1f%s", v, knobs[i].unit);
    else snprintf(out, size, "%d%s", (int)lround(v), knobs[i].unit);
}

/* The panel: one bar and one value a setting. */
static void show_settings(Exhibit *exhibit, Sky *s)
{
    char values[256] = "", one[24];
    int n = 0;
    for (int i = 0; i < KNOBS; ++i) {
        format_value(s, i, one, sizeof one);
        n += snprintf(values + n, sizeof values - (size_t)n, "%s%s", i ? "\\n" : "", one);
        const Knob *k = &knobs[i];
        /* The chosen setting's track is lit, along with the mark beside its name. */
        exhibit_command(exhibit, "{\"op\":\"progress\",\"id\":\"bar%d\",\"value\":%d,\"remaining\":{\"foreground\":\"#452742\",\"background\":\"%s\"}}", i,
                        (int)lround(100.0 * (s->value[i] - k->min) / (k->max - k->min)), i == s->selected ? "#3a3c5c" : "#281629");
    }
    exhibit_command(exhibit, "[{\"op\":\"label\",\"id\":\"values\",\"text\":\"%s\"},{\"op\":\"choice\",\"id\":\"knobs\",\"selected\":%d}]", values, s->selected);
    if (s->hidden != s->hidden_sent) {
        s->hidden_sent = s->hidden;
        /* Hidden, the panel gives the whole window to the sky. */
        exhibit_command(exhibit,
            "[{\"op\":\"box\",\"id\":\"body\",\"items\":[{\"growColumns\":true,\"growRows\":true},{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"growColumns\":true,\"rows\":{\"min\":13,\"max\":13,\"bounded\":true}}]},"
            "{\"op\":\"label\",\"id\":\"hint\",\"foreground\":\"%s\"}]",
            s->hidden ? 0 : 30, s->hidden ? 0 : 46, s->hidden ? "#633b5d00" : "#633b5d");
        if (!s->hidden) exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"knobs\"}");
    }
}

/* As the document spells a velocity. What is worked out from one that is not rounded is another sky after an hour. */
static double spelt(double v) { return round(v * 1000.0) / 1000.0; }

/* The sky, from the settings and the camera. */
static void send_sky(Exhibit *exhibit, Sky *s, ArgandTimeUs now)
{
    const double rad = 3.14159265358979323846 / 180.0;
    const double yaw = s->value[HEADING] * rad, pitch = s->value[SLANT] * rad, speed = s->value[SPEED];
    /* The camera looks along +z; stars heading for it travel toward -z. */
    const double vx = spelt(argand_sin(yaw) * argand_cos(pitch) * speed), vy = spelt(argand_sin(pitch) * speed), vz = spelt(-argand_cos(yaw) * argand_cos(pitch) * speed);
    /* The field has been carried by velocity times time. When the velocity changes, the camera goes as far as that moves
     * the field, so every star stays where it is seen and only its course changes. */
    const double flow[3] = {vx, vy, vz};
    for (int k = 0; k < 3; ++k) {
        if (s->last_flow) s->along[k] += (flow[k] - s->flow[k]) * (double)now / 1e6;
        s->flow[k] = flow[k];
    }
    s->last_flow = true;
    const double r = s->value[ROAM], c = s->clock;
    const double cam_yaw = s->yaw + argand_sin(c * 0.05) * 1.5 * r, cam_pitch = s->pitch + argand_cos(c * 0.04) * 0.7 * r, roll = argand_sin(c * 0.03) * 0.85 * r;
    const double floor_level = 1.0 - 0.8 * s->value[TWINKLE] / 100.0, heading = clamp(cam_yaw * 2.0, -3600, 3600);
    const ArgandVec3 at = {argand_sin(c * 0.021) * 6.0 + s->along[0], argand_cos(c * 0.017) * 2.0 + s->along[1], c * 0.35 + s->along[2]};
    exhibit_command(exhibit,
        "{\"op\":\"backdrop\",\"id\":\"sky\",\"layers\":["
        "{\"kind\":\"field\",\"field\":{\"sky\":\"haze\",\"skyOptions\":{\"background\":\"#120a13\",\"hazeDepth\":%.3f,\"hazeTurnSeconds\":%.1f,\"hazeHeading\":%.2f,\"hazeHue\":300,\"hazeRange\":115,\"sampling\":\"shapes\"}}},"
        "{\"kind\":\"stars\",\"stars\":{\"source\":\"lattice\",\"cellSize\":12,\"radius\":72,\"perCell\":%d,\"output\":\"glyphs\",\"tag\":{\"sampling\":\"shapes\"},\"trailLimit\":26,\"hashSeed\":2030,"
        "\"style\":{\"palette\":[\"#f0434f\",\"#c465f5\",\"#ff8b3d\",\"#ff5c9e\",\"#8a5be8\",\"#fff1ea\"],\"peak\":\"#fff1ea\",\"glyph\":\"\\u00b7\",\"glyphs\":\"\\u2219\\u22c6\\u2726\","
        "\"trailAlpha\":0.9,\"trailByLight\":true,"
        "\"twinkle\":{\"shape\":%s,\"periodUs\":1400000,\"periodRangeUs\":2800000,\"floor\":%.3f,\"peak\":1,\"exponent\":1.6}},"
        "\"drift\":{\"velocity\":[%.3f,%.3f,%.3f],\"trailUs\":%d}}}],"
        "\"view\":{\"background\":\"#120a13\",\"camera\":{\"pose\":{\"position\":[%.3f,%.3f,%.3f],\"yaw\":%.3f,\"pitch\":%.3f,\"roll\":%.3f}},"
        "\"fovDegrees\":70,\"nearDepth\":0.2,\"farDepth\":400}}",
        s->value[HAZE] / 100.0, s->value[TURN], heading, (int)s->value[DENSITY],
        s->value[TWINKLE] > 0 ? "\"sine\"" : "\"none\"", floor_level, vx, vy, vz, speed > 0 ? (int)s->value[STREAK] * 1000 : 0,
        at.x, at.y, at.z, cam_yaw, cam_pitch, roll);
    char look[48] = "";
    if (fabs(s->look_yaw) >= 1 || fabs(s->look_pitch) >= 1)
        snprintf(look, sizeof look, "  look %+d\\u00b0 %+d\\u00b0", (int)lround(s->look_yaw), (int)lround(s->look_pitch));
    exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"readout\",\"text\":\"heading %d\\u00b0  slant %d\\u00b0  %.1f u/s%s%s\"}",
                    (int)s->value[HEADING], (int)s->value[SLANT], speed, look, s->held ? "  \\u00b7  held" : "");
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Sky *s = exhibit->data;
    if (!s) return;
    const double dt = s->last ? (double)(now - s->last) / 1e6 : 0.0;
    s->last = now;
    if (!s->held && !argand_kit_app_reduced()) s->clock += dt;
    /* The look eases toward where the pointer turned it. */
    const double k = 1.0 - exp(-dt / 0.35);
    s->yaw += (s->look_yaw - s->yaw) * k;
    s->pitch += (s->look_pitch - s->pitch) * k;
    if (!s->last_read || now - s->last_read >= 50000) {
        s->last_read = now;
        read_scene(exhibit, s);
    }
    if (s->changed) {
        s->changed = false;
        show_settings(exhibit, s);
    }
    if (!s->last_sky || now - s->last_sky >= argand_kit_app_step(ARGAND_FRAME_US)) {
        s->last_sky = now;
        send_sky(exhibit, s, now);
    }
}

const ExhibitSpec exhibit_oblique = {
    .id = "oblique", .title = "OBLIQUE SKY",
    .line = "Stars stream past at a slant and leave their trails behind them. Nine settings change their speed, their haze and their twinkle.",
    .medium = "backdrop (haze sky field, lattice stars: drift, twinkle, brighter glyphs, streaks) \xc2\xb7 choice \xc2\xb7 progress \xc2\xb7 text-effect",
    .story = ARGAND_KIT_STORY_DESERT, .document = doc_oblique, .open = open, .feed = feed, .close = close_sky, .input = input,
    .code = EXHIBIT_SOURCES_oblique,
};
