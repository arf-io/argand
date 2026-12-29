/* Page Palettes: the feed. The SDK's page palettes (<argand/page_palette.h>)
 * as swatches: every role of the chosen palette, a small screen drawn in it,
 * and all of them side by side. The colours come from argand_page_palette_get and
 * are sent as numbers (0xRRGGBB). The document gives the swatches and the
 * small screen "ownColors": shown in the colours of another palette, the
 * room around them changes and they stay as they are. */
#include "exhibit_embed.h"

#include <argand/json.h>
#include <argand/page_palette.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_ACKS = 64 };

typedef struct Room {
    ArgandJsonWriter *writer;
    int shown, wanted;
    bool listed;
    ArgandTimeUs last_read;
    uint64_t last_intent;
} Room;

static unsigned hex(ArgandRgba c) { return (unsigned)c.red << 16 | (unsigned)c.green << 8 | c.blue; }
static double luma(ArgandRgba c) { return .2126 * c.red + .7152 * c.green + .0722 * c.blue; }

static void open(Exhibit *exhibit)
{
    Room *room = calloc(1, sizeof *room);
    exhibit->data = room;
    if (room && argand_json_writer_create(NULL, (size_t)1 << 22, &room->writer)) { free(room); exhibit->data = NULL; }
    if (room) room->shown = -1;
}

static void close_room(Exhibit *exhibit)
{
    Room *room = exhibit->data;
    if (room) argand_json_writer_destroy(room->writer);
    free(room);
    exhibit->data = NULL;
}

/* Every palette on one line each: its name, then its sixteen roles. */
static void list_all(Exhibit *exhibit)
{
    /* text is the JSON-escaped line sent; plain the bytes the scene sees, which the spans count. */
    char text[2048], spans[20480];
    int t = 0, s = 0;
    char plain[2048];
    int n = 0;
    for (size_t i = 0; i < argand_page_palette_count(); ++i) {
        ArgandPagePalette p;
        if (argand_page_palette_get(i, &p) != ARGAND_RESULT_OK) continue;
        if (i) { plain[n++] = '\n'; t += snprintf(text + t, sizeof text - (size_t)t, "\\n"); }
        const int name_at = n;
        n += snprintf(plain + n, sizeof plain - (size_t)n, "%-8s ", p.name);
        t += snprintf(text + t, sizeof text - (size_t)t, "%-8s ", p.name);
        s += snprintf(spans + s, sizeof spans - (size_t)s, "%s{\"begin\":%d,\"end\":%d,\"foreground\":%u}", s ? "," : "", name_at, n - 1,
                      hex(p.roles[ARGAND_PAGE_TEXT]));
        for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) {
            const int at = n;
            n += snprintf(plain + n, sizeof plain - (size_t)n, "   ");
            t += snprintf(text + t, sizeof text - (size_t)t, "   ");
            s += snprintf(spans + s, sizeof spans - (size_t)s, ",{\"begin\":%d,\"end\":%d,\"background\":%u}", at, n, hex(p.roles[r]));
        }
    }
    exhibit_command(exhibit, "{\"op\":\"text-effect\",\"id\":\"all\",\"text\":\"%s\",\"spans\":[%s]}", text, spans);
}

/* Pieces of text joined by sep (sep_bytes long in the scene's bytes), as
 * JSON string text and the spans that colour each piece by its role. The
 * pieces are plain UTF-8 written as the scene will hold them. */
static void spanned(const char *const *pieces, const ArgandPageRole *roles, int count, const char *sep, int sep_bytes, const ArgandRgba *colors,
                    char *text, size_t text_size, char *spans, size_t spans_size)
{
    int t = 0, s = 0, at = 0;
    for (int i = 0; i < count; ++i) {
        if (i) { t += snprintf(text + t, text_size - (size_t)t, "%s", sep); at += sep_bytes; }
        const int length = (int)strlen(pieces[i]);
        t += snprintf(text + t, text_size - (size_t)t, "%s", pieces[i]);
        s += snprintf(spans + s, spans_size - (size_t)s, "%s{\"begin\":%d,\"end\":%d,\"foreground\":%u}", i ? "," : "", at, at + length,
                      hex(colors[roles[i]]));
        at += length;
    }
}

static void show(Exhibit *exhibit, Room *room, int index)
{
    ArgandPagePalette p;
    if (argand_page_palette_get((size_t)index, &p) != ARGAND_RESULT_OK) return;
    room->shown = index;
    const ArgandRgba *r = p.roles;
    for (int k = 0; k < ARGAND_PAGE_ROLES; ++k) {
        const ArgandRgba ink = luma(r[k]) > 110 ? r[ARGAND_PAGE_INK] : r[ARGAND_PAGE_BRIGHT];
        exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"role-%s\",\"text\":\"  %-8s %06x\",\"foreground\":%u,\"background\":%u}",
                        argand_page_role_name((ArgandPageRole)k), argand_page_role_name((ArgandPageRole)k), hex(r[k]), hex(ink), hex(r[k]));
    }
    char spaced[96];
    int n = 0;
    for (const char *c = p.title; *c && n + 3 < (int)sizeof spaced; ++c) {
        spaced[n++] = (char)(*c >= 'a' && *c <= 'z' ? *c - 32 : *c);
        if (c[1]) spaced[n++] = ' ';
        if (*c == ' ' && n + 2 < (int)sizeof spaced) { spaced[n++] = ' '; spaced[n++] = ' '; }
    }
    spaced[n] = 0;
    char upper[32];
    snprintf(upper, sizeof upper, "%s", p.name);
    for (char *c = upper; *c; ++c) *c = (char)(*c >= 'a' && *c <= 'z' ? *c - 32 : *c);
    /* The four weights of type, and the three states, each a span of its own colour. */
    static const char *const weights[4] = {"faint  furniture", "dim    a label", "text   the content of the page", "bright the one thing that matters"};
    static const ArgandPageRole weight_roles[4] = {ARGAND_PAGE_FAINT, ARGAND_PAGE_DIM, ARGAND_PAGE_TEXT, ARGAND_PAGE_BRIGHT};
    char type_text[256], type_spans[512];
    spanned(weights, weight_roles, 4, "\\n", 1, r, type_text, sizeof type_text, type_spans, sizeof type_spans);
    static const char *const states[6] = {"\xe2\x97\x8f", " good   ", "\xe2\x97\x8f", " warn   ", "\xe2\x97\x8f", " bad"};
    static const ArgandPageRole state_roles[6] = {ARGAND_PAGE_GOOD, ARGAND_PAGE_DIM, ARGAND_PAGE_WARN, ARGAND_PAGE_DIM, ARGAND_PAGE_BAD, ARGAND_PAGE_DIM};
    char status_text[128], status_spans[512];
    spanned(states, state_roles, 6, "", 0, r, status_text, sizeof status_text, status_spans, sizeof status_spans);
    exhibit_command(exhibit,
        "[{\"op\":\"panel\",\"id\":\"preview\",\"fill\":%u,\"border\":{\"foreground\":%u},\"title\":{\"text\":\" A SCREEN IN %s \",\"style\":{\"foreground\":%u}}},"
        "{\"op\":\"label\",\"id\":\"p-title\",\"text\":\"%s\",\"foreground\":%u},"
        "{\"op\":\"text-effect\",\"id\":\"p-type\",\"text\":\"%s\",\"spans\":[%s]},"
        "{\"op\":\"digits\",\"id\":\"p-digits\",\"foreground\":%u},"
        "{\"op\":\"plot\",\"id\":\"p-bars\",\"data\":[{\"y\":4,\"color\":%u},{\"y\":7,\"color\":%u},{\"y\":5,\"color\":%u},{\"y\":9,\"color\":%u},{\"y\":6,\"color\":%u}]},"
        "{\"op\":\"progress\",\"id\":\"p-bar\",\"filled\":{\"foreground\":%u,\"background\":%u},\"remaining\":{\"foreground\":%u,\"background\":%u}},"
        "{\"op\":\"text-effect\",\"id\":\"p-status\",\"text\":\"%s\",\"spans\":[%s]},"
        "{\"op\":\"choice\",\"id\":\"palettes\",\"selected\":%d},"
        "{\"op\":\"label\",\"id\":\"count\",\"text\":\"%s  \\u00b7  %s  \\u00b7  %d of %zu in the SDK\"}]",
        hex(r[ARGAND_PAGE_DEEP]), hex(r[ARGAND_PAGE_LINE]), upper, hex(r[ARGAND_PAGE_DIM]),
        spaced, hex(r[ARGAND_PAGE_BRIGHT]),
        type_text, type_spans,
        hex(r[ARGAND_PAGE_B]),
        hex(r[ARGAND_PAGE_A]), hex(r[ARGAND_PAGE_B]), hex(r[ARGAND_PAGE_C]), hex(r[ARGAND_PAGE_D]), hex(r[ARGAND_PAGE_E]),
        hex(r[ARGAND_PAGE_C]), hex(r[ARGAND_PAGE_RAISED]), hex(r[ARGAND_PAGE_LINE]), hex(r[ARGAND_PAGE_RAISED]),
        status_text, status_spans,
        index, p.title, p.subtitle, index + 1, argand_page_palette_count());
}

static double number(const ArgandJson *json, uint32_t token, double fallback)
{
    const ArgandJsonToken *t = token == ARGAND_JSON_NONE ? NULL : argand_json_token(json, token);
    return t && t->type == ARGAND_JSON_NUMBER ? t->number : fallback;
}

static void read_scene(Exhibit *exhibit, Room *room)
{
    if (argand_scene_snapshot(exhibit->scene, room->writer)) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = (size_t)1 << 22, .tokens = (size_t)1 << 17, .depth = 64};
    if (argand_json_parse(NULL, argand_json_writer_view(room->writer), &limits, &json, NULL)) return;
    uint64_t acks[MAX_ACKS];
    int count = 0;
    const uint32_t intents = argand_json_field(json, 0, "intents");
    for (uint32_t i = intents == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, intents); i != ARGAND_JSON_NONE; i = argand_json_after(json, intents, i)) {
        const uint64_t id = (uint64_t)number(json, argand_json_field(json, i, "id"), 0);
        if (count < MAX_ACKS) acks[count++] = id;
        if (id <= room->last_intent) continue;
        room->last_intent = id;
        const uint32_t event = argand_json_field(json, i, "event");
        if (event != ARGAND_JSON_NONE && argand_json_string_equal(json, event, "/element/palettes/choice-changed"))
            room->wanted = (int)number(json, argand_json_field(json, i, "value"), room->wanted);
    }
    const uint32_t live = argand_json_field(json, 0, "live"), focus = live == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(json, live, "focus");
    if (focus == ARGAND_JSON_NONE || argand_json_token(json, focus)->type == ARGAND_JSON_NULL) exhibit_command(exhibit, "{\"op\":\"focus\",\"id\":\"palettes\"}");
    argand_json_destroy(json);
    if (!count) return;
    char batch[MAX_ACKS * 40 + 8];
    int n = snprintf(batch, sizeof batch, "[");
    for (int i = 0; i < count; ++i) n += snprintf(batch + n, sizeof batch - (size_t)n, "%s{\"op\":\"ack-intent\",\"id\":%llu}", i ? "," : "", (unsigned long long)acks[i]);
    snprintf(batch + n, sizeof batch - (size_t)n, "]");
    exhibit_command(exhibit, "%s", batch);
}

/* The digit keys choose a palette here too. */
static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Room *room = exhibit->data;
    if (!room || event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE) return false;
    const uint32_t key = event->data.key.key;
    if (key >= '1' && key < '1' + argand_page_palette_count()) { room->wanted = (int)(key - '1'); return true; }
    return false;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Room *room = exhibit->data;
    if (!room) return;
    if (!room->listed) { room->listed = true; list_all(exhibit); }
    if (!room->last_read || now - room->last_read >= 30000) {
        room->last_read = now;
        read_scene(exhibit, room);
    }
    if (room->wanted < 0 || room->wanted >= (int)argand_page_palette_count()) room->wanted = 0;
    if (room->wanted != room->shown) show(exhibit, room, room->wanted);
}

const ExhibitSpec exhibit_palettes = {
    .id = "palettes", .title = "PAGE PALETTES",
    .line = "One small screen in nine palettes, with the job that each colour does written beside it. Press a number to change its clothes.",
    .medium = "page palettes \xc2\xb7 choice \xc2\xb7 label \xc2\xb7 text-effect (spans) \xc2\xb7 digits \xc2\xb7 plot \xc2\xb7 progress",
    .story = ARGAND_KIT_STORY_VELVET, .document = doc_palettes, .open = open, .feed = feed, .close = close_room, .input = input,
    .code = EXHIBIT_SOURCES_palettes,
};
