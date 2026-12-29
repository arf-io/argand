/* Prompt Materials: the feed. The screen is the SDK's sixteen stock prompt
 * materials, one at a time, live and typeable. The feed does three things:
 * it lists the materials the SDK has (argand_prompt_material_info), it answers
 * a choice by sending the prompt the material's name (`look`), and it shows
 * the record that name stands for (argand_prompt_material_stock), so a visitor
 * sees which few fields make each one and how to ask for it.
 *
 * Every event the scene raises is acknowledged here: the scene keeps an
 * event until it is, and a prompt that has raised too many stops taking
 * input. */
#include "exhibit_embed.h"

#include <argand/json.h>
#include <argand/prompt_material.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_ACKS = 64 };
/* Left alone, the room walks through the materials by itself, one every
 * TOUR_STEP_US, until someone touches it; it resumes after TOUR_IDLE_US. */
#define TOUR_IDLE_US 20000000
#define TOUR_STEP_US 5000000

typedef struct Room {
    ArgandJsonWriter *writer;
    ArgandTimeUs last_read;
    uint64_t last_intent;
    int shown, wanted;      /* the material on the prompt, the one asked for */
    bool listed, poked;
    ArgandTimeUs last_input, last_step;
} Room;

static const char *const effects[] = {"solid", "linear", "diagonal", "wave", "rotation", "plasma"};
static const char *const colors[] = {"palette", "hue wheel", "rgb sine"};
static const char *const pixels[] = {"cell", "upper half", "left half", "shade", "braille"};
static const char *const layouts[] = {"field", "prompt", "controls", "ribbon", "scope"};
static const char *const cursors[] = {"block", "underline", "bar", "orbit"};
static const char *const glyph_sets[] = {"mixed", "braille", "punctuation", "math", "custom"};

/* A layout without an input row is shown with one, so every material takes
 * typing: the field alone gets the prompt around it, the scope the
 * playground. */
static ArgandPromptMaterialLayout typeable(ArgandPromptMaterialLayout layout)
{
    return layout == ARGAND_PROMPT_LAYOUT_FIELD ? ARGAND_PROMPT_LAYOUT_PROMPT
         : layout == ARGAND_PROMPT_LAYOUT_SCOPE ? ARGAND_PROMPT_LAYOUT_CONTROLS : layout;
}

/* JSON string text for a label: quotes and backslashes escaped. */
static void escape(char *out, size_t size, const char *text)
{
    size_t n = 0;
    for (const char *p = text; *p && n + 3 < size; ++p) {
        if (*p == '"' || *p == '\\') out[n++] = '\\';
        out[n++] = *p;
    }
    out[n] = 0;
}

static void show(Exhibit *exhibit, Room *room, int index, ArgandTimeUs now)
{
    ArgandNameInfo info;
    ArgandPromptMaterial m;
    if (argand_prompt_material_info((size_t)index, &info) != ARGAND_RESULT_OK || argand_prompt_material_stock(info.name, &m) != ARGAND_RESULT_OK) return;
    room->shown = index;
    const ArgandPromptMaterialLayout layout = typeable(m.layout);
    char code[320], record[640], line[256];

    int n = snprintf(record, sizeof record, "effect   %s\\ncolour   %s\\npixels   %s\\nlayout   %s%s",
                     effects[m.effect], colors[m.color], pixels[m.pixels], layouts[m.layout], layout != m.layout ? " +row" : "");
    /* The playground needs 64 x 26; a smaller stage draws the prompt layout. */
    const int stage_w = (int)exhibit->size.columns - 32, stage_h = (int)exhibit->size.rows - 9;
    if (layout == ARGAND_PROMPT_LAYOUT_CONTROLS && exhibit->size.columns && (stage_w < 64 || stage_h < 26))
        n += snprintf(record + n, sizeof record - (size_t)n, "\\n         needs 64x26,\\n         has %dx%d", stage_w, stage_h);
    if (m.effect != ARGAND_PATTERN_SOLID)
        n += snprintf(record + n, sizeof record - (size_t)n, "\\nperiod   %.1f s\\nscale    %d cells", m.period_ms / 1000.0, (int)m.scale);
    if (m.stars)
        n += snprintf(record + n, sizeof record - (size_t)n, "\\nstars    %.1f%% %s\\ntwinkle  %.1f-%.1f s", m.star_density / 10.0,
                      glyph_sets[m.star_glyphs], m.star_period_ms / 1000.0, (m.star_period_ms + m.star_period_range_ms) / 1000.0);
    else n += snprintf(record + n, sizeof record - (size_t)n, "\\nstars    none");
    n += snprintf(record + n, sizeof record - (size_t)n, "\\nhue      %+d\\u00b0 a char\\nturn     %d\\u00b0 a second\\nrows     %s\\ncursor   %s",
                  (int)m.hue_step, (int)m.hue_speed, m.bands ? "banded" : "even", cursors[m.cursor]);

    snprintf(code, sizeof code, "scene  {\\\"op\\\": \\\"prompt\\\", \\\"look\\\": \\\"%s\\\"%s}\\nC      argand_prompt_material_stock(\\\"%s\\\", &material)",
             info.name, layout != m.layout ? (layout == ARGAND_PROMPT_LAYOUT_PROMPT ? ", \\\"lookOptions\\\": {\\\"layout\\\": \\\"prompt\\\"}" : ", \\\"lookOptions\\\": {\\\"layout\\\": \\\"controls\\\"}") : "", info.name);
    escape(line, sizeof line, info.description);
    exhibit_command(exhibit,
        "[{\"op\":\"prompt\",\"id\":\"stage\",\"look\":\"%s\",\"lookOptions\":{\"layout\":\"%s\"}},"
        "{\"op\":\"choice\",\"id\":\"materials\",\"selected\":%d},"
        "{\"op\":\"text-effect\",\"id\":\"name\",\"text\":\"%s\",\"startUs\":%lld},"
        "{\"op\":\"text-effect\",\"id\":\"line\",\"text\":\"%s\",\"startUs\":%lld},"
        "{\"op\":\"label\",\"id\":\"record\",\"text\":\"%s\"},"
        "{\"op\":\"label\",\"id\":\"code\",\"text\":\"%s\"},"
        "{\"op\":\"label\",\"id\":\"count\",\"text\":\"%02d / %02zu  in the SDK\"}]",
        info.name, layouts[layout], index, info.name, (long long)now, line, (long long)now + 120000, record, code, index + 1,
        argand_prompt_material_count());
}

static bool is(const ArgandJson *json, uint32_t token, const char *text)
{
    return token != ARGAND_JSON_NONE && argand_json_string_equal(json, token, text);
}

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

/* The choices made in the scene since the last frame, and their acknowledgement. */
static void read_scene(Exhibit *exhibit, Room *room)
{
    if (argand_scene_snapshot(exhibit->scene, room->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 23, .tokens = (size_t)1 << 18, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(room->writer), &limits, &json, NULL)) return;
    uint64_t acks[MAX_ACKS];
    int count = 0;
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (count < MAX_ACKS) acks[count++] = id;
        if (id <= room->last_intent) continue;
        room->last_intent = id;
        if (is(json, argand_json_field(json, i, "event"), "/element/materials/choice-changed"))
            room->wanted = (int)number(json, argand_json_field(json, i, "value"), room->wanted);
    }
    /* A focus command is dropped while the prompt has no geometry (the
     * card in the hall is small): ask again whenever nothing has it. */
    const uint32_t live = argand_json_field(json, 0, "live"), focus = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "focus");
    if (focus == ARGAND_JSON_NONE || argand_json_token(json, focus)->type == ARGAND_JSON_NULL) exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"stage\"}");
    argand_json_destroy(json);
    if (!count) return;
    char batch[MAX_ACKS * 40 + 8];
    int n = snprintf(batch, sizeof batch, "[");
    for (int i = 0; i < count; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
    snprintf(batch + n, sizeof batch - (size_t)n, "]");
    exhibit_command(exhibit, "%s", batch);
}

static void open(Exhibit *exhibit)
{
    Room *room = calloc(1, sizeof *room);
    exhibit->data = room;
    if (room && argand_json_writer_create(NULL, (size_t)1 << 23, &room->writer)) { free(room); exhibit->data = NULL; }
}

static void close_room(Exhibit *exhibit)
{
    Room *room = exhibit->data;
    if (room) argand_json_writer_destroy(room->writer);
    free(room);
    exhibit->data = NULL;
}

/* Page up and page down change the material wherever the focus is, so a
 * visitor can keep typing and walk through them. */
static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Room *room = exhibit->data;
    if (!room) return false;
    if (event->kind == ARGAND_EVENT_PASTE && !event->data.text.count) return false;     /* only a question (argand_tree_takes_text) */
    room->poked |= event->kind == ARGAND_EVENT_KEY || event->kind == ARGAND_EVENT_TEXT || event->kind == ARGAND_EVENT_PASTE ||
                   event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_WHEEL;
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE) return false;
    const int count = (int)argand_prompt_material_count();
    if (event->data.key.key == ARGAND_KEY_PAGE_DOWN) { room->wanted = (room->wanted + 1) % count; return true; }
    if (event->data.key.key == ARGAND_KEY_PAGE_UP) { room->wanted = (room->wanted + count - 1) % count; return true; }
    return false;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Room *room = exhibit->data;
    if (!room) return;
    if (!room->listed) {
        /* The list is the SDK's own, in its order. */
        char entries[2048];
        int n = 0;
        for (size_t i = 0; i < argand_prompt_material_count(); ++i) {
            ArgandNameInfo info;
            if (argand_prompt_material_info(i, &info) == ARGAND_RESULT_OK)
                n += snprintf(entries + n, sizeof entries - (size_t)n, "%s{\"label\":\"%s\"}", n ? "," : "", info.name);
        }
        exhibit_command(exhibit, "{\"op\":\"choice\",\"id\":\"materials\",\"entries\":[%s]}", entries);
        room->listed = true;
        room->last_input = now - TOUR_IDLE_US + TOUR_STEP_US;   /* the first step comes after one stay */
        room->last_step = now;
        show(exhibit, room, 0, now);
    }
    if (room->last_read && now - room->last_read < 16000) return;
    room->last_read = now;
    read_scene(exhibit, room);
    const int count = (int)argand_prompt_material_count();
    if (room->poked) { room->poked = false; room->last_input = now; }
    if (now - room->last_input > TOUR_IDLE_US && now - room->last_step > TOUR_STEP_US && room->wanted == room->shown) {
        room->wanted = (room->shown + 1) % count;
        room->last_step = now;
    }
    if (room->wanted < 0 || room->wanted >= count) room->wanted = 0;
    if (room->wanted != room->shown) show(exhibit, room, room->wanted, now);
}

const ExhibitSpec exhibit_prompts = {
    .id = "prompts", .title = "PROMPT MATERIALS",
    .line = "Sixteen looks for an input line, from a field of stars to a nebula. Choose one, type into it, and read the one command that makes it.",
    .medium = "prompt (look) \xc2\xb7 choice \xc2\xb7 text-effect (transition) \xc2\xb7 panel \xc2\xb7 label",
    .story = ARGAND_KIT_STORY_DESERT, .document = doc_prompts, .open = open, .feed = feed, .close = close_room, .input = input,
    .code = EXHIBIT_SOURCES_prompts,
};
