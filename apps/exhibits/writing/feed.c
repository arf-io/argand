/* Writing Room: the feed. The draft is a prompt over a stock ink whose hue
 * steps from character to character, a paper of slow aurora, twinkling
 * stars under the text and a breathing caret. Setting the draft in type
 * sends its text to the reader, where it arrives by one of the SDK's stock
 * text transitions; F6 picks the next one. Outside the window the stock
 * haze turns behind the stock source stars. The feed reads the draft from
 * the scene, counts it, and acknowledges every event. */
#include "exhibit_embed.h"

#include <argand/json.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_ACKS = 64, TEXT_BYTES = 6000 };

static const char *const transitions[] = {"ink-tide", "velvet-dissolve", "rising-ink", "weft-left", "comet-stitch", "prism-weave",
                                          "satellite-type", "curtain-type", "skyfall-type", "constellation-type"};
enum { TRANSITIONS = sizeof transitions / sizeof *transitions };

typedef struct Room {
    ArgandJsonWriter *writer;
    char text[TEXT_BYTES];
    int words, lines, drafts, transition;
    bool set_wanted, turn_wanted, counted_once;
    ArgandTimeUs last_read;
    uint64_t last_intent;
} Room;

static void open(Exhibit *exhibit)
{
    Room *room = calloc(1, sizeof *room);
    exhibit->data = room;
    if (room && argand_json_writer_create(NULL, (size_t)1 << 22, &room->writer)) { free(room); exhibit->data = NULL; }
}

static void close_room(Exhibit *exhibit)
{
    Room *room = exhibit->data;
    if (room) argand_json_writer_destroy(room->writer);
    free(room);
    exhibit->data = NULL;
}

static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Room *room = exhibit->data;
    if (!room || event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE) return false;
    const uint32_t key = event->data.key.key;
    if (key == ARGAND_KEY_F5 || ((event->data.key.modifiers & ARGAND_MOD_CONTROL) && key == 's')) { room->set_wanted = true; return true; }
    if (key == ARGAND_KEY_F6) { room->turn_wanted = true; return true; }
    return false;
}

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

static void count(Room *room)
{
    bool inside = false;
    room->words = 0;
    room->lines = room->text[0] ? 1 : 0;
    for (const char *p = room->text; *p; ++p) {
        const bool space = *p == ' ' || *p == '\n' || *p == '\t';
        if (*p == '\n' && p[1]) ++room->lines;
        if (!space && !inside) ++room->words;
        inside = !space;
    }
}

static void read_scene(Exhibit *exhibit, Room *room)
{
    if (argand_scene_snapshot(exhibit->scene, room->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 22, .tokens = (size_t)1 << 17, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(room->writer), &limits, &json, NULL)) return;
    uint64_t acks[MAX_ACKS];
    int n_acks = 0;
    bool edited = !room->counted_once;
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (n_acks < MAX_ACKS) acks[n_acks++] = id;
        if (id <= room->last_intent) continue;
        room->last_intent = id;
        const uint32_t event = argand_json_field(json, i, "event");
        if (event == ARGAND_JSON_NONE) continue;
        if (argand_json_string_equal(json, event, "/element/draft/editor-changed")) edited = true;
        else if (argand_json_string_equal(json, event, "/element/typeset/activated")) room->set_wanted = true;
        else if (argand_json_string_equal(json, event, "/element/turn/activated")) room->turn_wanted = true;
    }
    const uint32_t live = argand_json_field(json, 0, "live");
    if (edited) {
        const uint32_t saved = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "saved");
        const uint32_t draft = saved == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, saved, "draft");
        const uint32_t text = draft == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, draft, "text");
        size_t length = 0;
        if (text != ARGAND_JSON_NONE && !argand_json_string(json, text, room->text, sizeof room->text, &length)) {
            room->counted_once = true;
            count(room);
        }
    }
    const uint32_t focus = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "focus");
    if (focus == ARGAND_JSON_NONE || argand_json_token(json, focus)->type == ARGAND_JSON_NULL) exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"draft\"}");
    argand_json_destroy(json);
    if (!n_acks) return;
    char batch[MAX_ACKS * 40 + 8];
    int n = snprintf(batch, sizeof batch, "[");
    for (int i = 0; i < n_acks; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
    snprintf(batch + n, sizeof batch - (size_t)n, "]");
    exhibit_command(exhibit, "%s", batch);
}

/* text as the inside of a JSON string. */
static void escape(const char *text, char *out, size_t size)
{
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p && n + 8 < size; ++p) {
        if (*p == '"' || *p == '\\') { out[n++] = '\\'; out[n++] = (char)*p; }
        else if (*p == '\n') { out[n++] = '\\'; out[n++] = 'n'; }
        else if (*p < 0x20) n += (size_t)snprintf(out + n, size - n, "\\u%04x", *p);
        else out[n++] = (char)*p;
    }
    out[n] = 0;
}

static void typeset(Exhibit *exhibit, Room *room, ArgandTimeUs now)
{
    static char escaped[TEXT_BYTES * 2];
    escape(room->text[0] ? room->text : "An empty page, set in type.", escaped, sizeof escaped);
    ++room->drafts;
    /* The reader's measure: half the page less the frame and its margins. */
    int width = ((int)exhibit->size.columns - 6) / 2 - 6;
    if (width < 12) width = 12;
    exhibit_command(exhibit,
        "[{\"op\":\"text-effect\",\"id\":\"set\",\"text\":\"%s\",\"transition\":\"%s\",\"startUs\":%lld,"
        "\"layout\":{\"wrap\":\"word\",\"columns\":{\"min\":0,\"max\":%d,\"bounded\":true}}},"
        "{\"op\":\"panel\",\"id\":\"reader\",\"title\":{\"text\":\" SET IN TYPE  \\u00b7  %s \",\"style\":{\"foreground\":\"#7b8290\"}}}]",
        escaped, transitions[room->transition], (long long)now, width, transitions[room->transition]);
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Room *room = exhibit->data;
    if (!room) return;
    if (!room->last_read || now - room->last_read >= 40000) {
        room->last_read = now;
        const int words = room->words, lines = room->lines;
        read_scene(exhibit, room);
        if (words != room->words || lines != room->lines || now < 50000)
            exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"counts\",\"text\":\"%d word%s  \\u00b7  %d line%s  \\u00b7  set %d time%s\"}",
                            room->words, room->words == 1 ? "" : "s", room->lines, room->lines == 1 ? "" : "s", room->drafts,
                            room->drafts == 1 ? "" : "s");
    }
    if (room->turn_wanted) {
        room->turn_wanted = false;
        room->transition = (room->transition + 1) % TRANSITIONS;
        room->set_wanted = true;
    }
    if (room->set_wanted) {
        room->set_wanted = false;
        typeset(exhibit, room, now);
        exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"counts\",\"text\":\"%d word%s  \\u00b7  %d line%s  \\u00b7  set %d time%s\"}",
                        room->words, room->words == 1 ? "" : "s", room->lines, room->lines == 1 ? "" : "s", room->drafts,
                        room->drafts == 1 ? "" : "s");
    }
}

const ExhibitSpec exhibit_writing = {
    .id = "writing", .title = "WRITING ROOM",
    .line = "Write a draft by starlight, then choose one of ten transitions and watch the page set itself in type.",
    .medium = "prompt (ink and fill paints, stars, caret-breathe) \xc2\xb7 text-effect (transitions) \xc2\xb7 backdrop (haze sky, source stars) \xc2\xb7 button",
    .story = ARGAND_KIT_STORY_PEARL, .document = doc_writing, .open = open, .feed = feed, .close = close_room, .input = input,
    .code = EXHIBIT_SOURCES_writing,
};
