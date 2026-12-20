/* The colours a piece can be shown in, and what a person chose for each piece, which is kept. */
#include "look.h"

#include <argand/json.h>
#include <argand/palette.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "look_own.h"

enum { ROOMS = 64, FILE_LIMIT = 1 << 20 };

static struct {
    LookOwn own;
    struct { char exhibit[32]; Look look; } rooms[ROOMS];
    int count;
    char path[1024];            /* empty where nothing is kept */
    bool unread;
} kept;

/* ---- the colours there are ------------------------------------------- */

static LookColors page_colors(size_t index)
{
    LookColors out = {0};
    (void)argand_page_palette_get(index, &out.page);
    (void)snprintf(out.key, sizeof out.key, "page:%s", out.page.name);
    (void)snprintf(out.name, sizeof out.name, "%s", out.page.name);
    if (out.name[0] >= 'a' && out.name[0] <= 'z') out.name[0] = (char)(out.name[0] - 'a' + 'A');
    return out;
}

LookOwn *looks_own(void) { return &kept.own; }

size_t look_count(void) { return 1 + argand_page_palette_count() + (size_t)kept.own.count + argand_shipped_palette_count(); }

bool look_colors(size_t index, LookColors *out)
{
    *out = (LookColors){.as_made = true};
    (void)snprintf(out->name, sizeof out->name, "as made");
    if (!index) return true;
    --index;
    if (index < argand_page_palette_count()) { *out = page_colors(index); return true; }
    index -= argand_page_palette_count();
    if (index < (size_t)kept.own.count) {
        const LookStory *story = &kept.own.stories[index];
        *out = (LookColors){.own = story->number};
        (void)snprintf(out->key, sizeof out->key, "own:%d", story->number);
        (void)snprintf(out->name, sizeof out->name, "Yours %d", story->number);
        memcpy(out->page.roles, story->roles, sizeof story->roles);
        return true;
    }
    index -= (size_t)kept.own.count;
    ArgandNamedPalette named;
    *out = (LookColors){0};
    if (argand_shipped_palette_get(index, &named) != ARGAND_RESULT_OK ||
        argand_page_palette_make(named.colors, named.background, named.ink, &out->page) != ARGAND_RESULT_OK) return false;
    (void)snprintf(out->key, sizeof out->key, "palette:%.*s", (int)named.id.count, named.id.data);
    /* "Copper After Hours", and of "Soft Gold / quiet money" the name alone. */
    const char *rest = memchr(named.name.data, '/', named.name.count);
    size_t length = rest ? (size_t)(rest - named.name.data) : named.name.count;
    while (length && named.name.data[length - 1] == ' ') --length;
    (void)snprintf(out->name, sizeof out->name, "%.*s", (int)length, named.name.data);
    return true;
}

bool look_find(const char *key, LookColors *out, size_t *index)
{
    for (size_t i = 1; key && key[0] && i < look_count(); ++i)
        if (look_colors(i, out) && !strcmp(out->key, key)) {
            if (index) *index = i;
            return true;
        }
    (void)look_colors(0, out);
    if (index) *index = 0;
    return false;
}

/* ---- the file --------------------------------------------------------- */

static int hex_digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static bool read_color(const ArgandJson *json, uint32_t token, ArgandRgba *out)
{
    char text[8];
    size_t length;
    if (argand_json_string(json, token, text, sizeof text, &length) != ARGAND_RESULT_OK || length != 7 || text[0] != '#') return false;
    int v[6];
    for (int i = 0; i < 6; ++i) if ((v[i] = hex_digit(text[i + 1])) < 0) return false;
    *out = (ArgandRgba){(uint8_t)(v[0] * 16 + v[1]), (uint8_t)(v[2] * 16 + v[3]), (uint8_t)(v[4] * 16 + v[5]), 255};
    return true;
}

static void read_own(const ArgandJson *json, uint32_t list)
{
    for (uint32_t i = list == ARGAND_JSON_NONE ? list : argand_json_first(json, list); i != ARGAND_JSON_NONE; i = argand_json_after(json, list, i)) {
        const uint32_t number = argand_json_field(json, i, "number"), colors = argand_json_field(json, i, "colors");
        const ArgandJsonToken *n = number == ARGAND_JSON_NONE ? NULL : argand_json_token(json, number);
        LookStory story = {0};
        bool whole = n && n->type == ARGAND_JSON_NUMBER && n->number >= 1 && n->number <= 999 && colors != ARGAND_JSON_NONE;
        if (whole) story.number = (int)n->number;
        for (int r = 0; whole && r < ARGAND_PAGE_ROLES; ++r) {
            const uint32_t role = argand_json_field(json, colors, argand_page_role_name((ArgandPageRole)r));
            whole = role != ARGAND_JSON_NONE && read_color(json, role, &story.roles[r]);
        }
        for (int k = 0; whole && k < kept.own.count; ++k) whole = kept.own.stories[k].number != story.number;
        if (whole && kept.own.count < LOOK_OWN) kept.own.stories[kept.own.count++] = story;
    }
}

static void read_rooms(const ArgandJson *json, uint32_t rooms)
{
    for (uint32_t i = rooms == ARGAND_JSON_NONE ? rooms : argand_json_first(json, rooms); i != ARGAND_JSON_NONE && kept.count < ROOMS; i = argand_json_after(json, rooms, i)) {
        char style[24] = "";
        Look look = {0};
        const uint32_t name = argand_json_field(json, i, "exhibit"), drawn = argand_json_field(json, i, "style"), colors = argand_json_field(json, i, "colors");
        if (name == ARGAND_JSON_NONE || argand_json_string(json, name, kept.rooms[kept.count].exhibit, sizeof kept.rooms[0].exhibit, NULL) != ARGAND_RESULT_OK) continue;
        if (drawn != ARGAND_JSON_NONE && argand_json_string(json, drawn, style, sizeof style, NULL) == ARGAND_RESULT_OK) (void)argand_glyph_style_parse(style, &look.style);
        if (colors != ARGAND_JSON_NONE && argand_json_string(json, colors, look.colors, sizeof look.colors, NULL) != ARGAND_RESULT_OK) look.colors[0] = 0;
        kept.rooms[kept.count++].look = look;
    }
}

void looks_open(void)
{
    const bool anonymous = getenv("ARGAND_KIT_ANONYMOUS") != NULL;
    memset(&kept, 0, sizeof kept);
    if (argand_kit_app_headless() && !anonymous) return;
    char folder[900];
#if defined(ARGAND_KIT_WEB_PAGE) || defined(__wasm__)
    (void)snprintf(folder, sizeof folder, "/gallery");
#else
    if (!argand_kit_data_folder(anonymous ? "gallery-anonymous" : "gallery", folder, sizeof folder)) return;
#endif
    (void)snprintf(kept.path, sizeof kept.path, "%s/looks.json", folder);
    size_t bytes;
    bool there;
    char *text = argand_kit_file_read(kept.path, FILE_LIMIT, &bytes, &there);
    if (!there) return;
    ArgandJson *json = NULL;
    const ArgandJsonLimits limits = {.bytes = FILE_LIMIT, .tokens = 1 << 14, .depth = 8};
    const bool read = text && argand_json_parse(NULL, (ArgandByteView){text, bytes}, &limits, &json, NULL) == ARGAND_RESULT_OK;
    if (read && argand_json_token(json, 0)->type == ARGAND_JSON_OBJECT) {
        read_own(json, argand_json_field(json, 0, "own"));
        read_rooms(json, argand_json_field(json, 0, "exhibits"));
    } else {
        /* What somebody has there is not written over. */
        kept.unread = true;
        kept.path[0] = 0;
    }
    if (read) argand_json_destroy(json);
    free(text);
}

bool looks_unread(void) { return kept.unread; }

static void save(void)
{
    ArgandJsonWriter *w = NULL;
    if (!kept.path[0] || argand_json_writer_create(NULL, FILE_LIMIT, &w) != ARGAND_RESULT_OK) return;
    (void)argand_json_write_begin(w, '{');
    (void)argand_json_write_key(w, "own");
    (void)argand_json_write_begin(w, '[');
    for (int i = 0; i < kept.own.count; ++i) {
        const LookStory *story = &kept.own.stories[i];
        (void)argand_json_write_begin(w, '{');
        (void)argand_json_write_key(w, "number");
        (void)argand_json_write_integer(w, story->number);
        (void)argand_json_write_key(w, "colors");
        (void)argand_json_write_begin(w, '{');
        for (int r = 0; r < ARGAND_PAGE_ROLES; ++r) {
            char text[8];
            (void)snprintf(text, sizeof text, "#%02x%02x%02x", story->roles[r].red, story->roles[r].green, story->roles[r].blue);
            (void)argand_json_write_key(w, argand_page_role_name((ArgandPageRole)r));
            (void)argand_json_write_text(w, text);
        }
        (void)argand_json_write_end(w);
        (void)argand_json_write_end(w);
    }
    (void)argand_json_write_end(w);
    (void)argand_json_write_key(w, "exhibits");
    (void)argand_json_write_begin(w, '[');
    for (int i = 0; i < kept.count; ++i) {
        (void)argand_json_write_begin(w, '{');
        (void)argand_json_write_key(w, "exhibit");
        (void)argand_json_write_text(w, kept.rooms[i].exhibit);
        (void)argand_json_write_key(w, "style");
        (void)argand_json_write_text(w, argand_glyph_style_name(kept.rooms[i].look.style));
        (void)argand_json_write_key(w, "colors");
        (void)argand_json_write_text(w, kept.rooms[i].look.colors);
        (void)argand_json_write_end(w);
    }
    (void)argand_json_write_end(w);
    (void)argand_json_write_end(w);
    const ArgandByteView text = argand_json_writer_view(w);
    if (argand_json_writer_status(w) == ARGAND_RESULT_OK && !argand_kit_file_write(kept.path, text.data, text.count) && getenv("ARGAND_KIT_TRACE"))
        fprintf(stderr, "looks: %s cannot be written\n", kept.path);
    argand_json_writer_destroy(w);
}

Look looks_of(const char *exhibit)
{
    for (int i = 0; i < kept.count; ++i) if (!strcmp(kept.rooms[i].exhibit, exhibit)) return kept.rooms[i].look;
    return (Look){0};
}

void looks_keep(const char *exhibit, const Look *look)
{
    int i = 0;
    while (i < kept.count && strcmp(kept.rooms[i].exhibit, exhibit)) ++i;
    if (look->style == ARGAND_GLYPHS_AS_DRAWN && !look->colors[0]) {
        /* As it was made is what a piece is without an entry. */
        if (i < kept.count) kept.rooms[i] = kept.rooms[--kept.count];
    } else if (i < ROOMS && strlen(exhibit) < sizeof kept.rooms[0].exhibit) {
        if (i == kept.count) (void)snprintf(kept.rooms[kept.count++].exhibit, sizeof kept.rooms[0].exhibit, "%s", exhibit);
        kept.rooms[i].look = *look;
    }
    save();
}
