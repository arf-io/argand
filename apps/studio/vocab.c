#include "vocab.h"

#include "kit.h"
#include "sj.h"
#include "studio.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Op *ops;
static int op_count;
static Field *common;
static int common_count;
static Callback *callbacks;
static int callback_count;

static FieldKind kind_of(const ArgandJson *json, uint32_t type)
{
    static const struct { const char *name; FieldKind kind; } kinds[] = {
        {"number", FIELD_NUMBER}, {"integer", FIELD_INTEGER}, {"boolean", FIELD_BOOLEAN}, {"string", FIELD_STRING},
        {"choice", FIELD_CHOICE}, {"color", FIELD_COLOR}, {"glyph", FIELD_GLYPH}, {"object", FIELD_OBJECT},
        {"tuple", FIELD_TUPLE}, {"resource", FIELD_RESOURCE}, {"callback", FIELD_CALLBACK}, {"element", FIELD_ELEMENT},
        {"path", FIELD_PATH}, {"json", FIELD_JSON}, {"command", FIELD_COMMAND}, {"map", FIELD_MAP},
    };
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; ++i)
        if (argand_json_string_equal(json, type, kinds[i].name)) return kinds[i].kind;
    return FIELD_OTHER;
}

static void text_at(const ArgandJson *json, uint32_t object, const char *name, char *out, size_t capacity)
{
    const uint32_t at = argand_json_field(json, object, name);
    out[0] = 0;
    if (at == ARGAND_JSON_NONE) return;
    static char scratch[4096];
    if (argand_json_string(json, at, scratch, sizeof scratch, NULL) == ARGAND_RESULT_OK) snprintf(out, capacity, "%s", scratch);
}

static bool flag_at(const ArgandJson *json, uint32_t object, const char *name)
{
    const uint32_t at = argand_json_field(json, object, name);
    return at != ARGAND_JSON_NONE && argand_json_token(json, at)->type == ARGAND_JSON_TRUE;
}

/* How many entries a list holds at least or at most; the vocabulary says UINT32_MAX where only a setting bounds it. */
static int entries_at(const ArgandJson *json, uint32_t object, const char *name, int otherwise)
{
    const uint32_t at = argand_json_field(json, object, name);
    if (at == ARGAND_JSON_NONE) return otherwise;
    const double entries = argand_json_token(json, at)->number;
    return entries >= INT_MAX ? INT_MAX : entries > 0 ? (int)entries : 0;
}

/* Strings of an array member, or of a string member (one name). */
static int names_at(const ArgandJson *json, uint32_t object, const char *name, char ***out)
{
    *out = NULL;
    const uint32_t at = argand_json_field(json, object, name);
    if (at == ARGAND_JSON_NONE) return 0;
    static char scratch[256];
    if (argand_json_token(json, at)->type == ARGAND_JSON_STRING) {
        if (argand_json_string(json, at, scratch, sizeof scratch, NULL) != ARGAND_RESULT_OK) return 0;
        *out = calloc(1, sizeof **out);
        if (!*out) return 0;
        (*out)[0] = sj_dup(scratch);
        return 1;
    }
    if (argand_json_token(json, at)->type != ARGAND_JSON_ARRAY) return 0;
    const int n = (int)argand_json_token(json, at)->count;
    if (!n) return 0;
    *out = calloc((size_t)n, sizeof **out);
    if (!*out) return 0;
    int count = 0;
    for (uint32_t c = argand_json_first(json, at); c != ARGAND_JSON_NONE && count < n; c = argand_json_after(json, at, c))
        if (argand_json_string(json, c, scratch, sizeof scratch, NULL) == ARGAND_RESULT_OK) (*out)[count++] = sj_dup(scratch);
    return count;
}

/* An object of a space, its channels and an alpha, all of them plain, is a colour, and is edited as one. */
static bool color_in_parts(const Field *field)
{
    const Field *m = field->fields;
    return field->kind == FIELD_OBJECT && field->field_count == 3 && !strcmp(m[0].name, "space") && m[0].kind == FIELD_CHOICE &&
           !strcmp(m[1].name, "channels") && m[1].kind == FIELD_NUMBER && m[1].list && !strcmp(m[2].name, "alpha") && m[2].kind == FIELD_NUMBER;
}

static int read_fields(const ArgandJson *json, uint32_t list, Field **out)
{
    *out = NULL;
    if (list == ARGAND_JSON_NONE || argand_json_token(json, list)->type != ARGAND_JSON_ARRAY) return 0;
    const int n = (int)argand_json_token(json, list)->count;
    if (!n) return 0;
    Field *fields = calloc((size_t)n, sizeof *fields);
    if (!fields) return 0;
    int i = 0;
    for (uint32_t at = argand_json_first(json, list); at != ARGAND_JSON_NONE && i < n; at = argand_json_after(json, list, at), ++i) {
        Field *field = &fields[i];
        text_at(json, at, "name", field->name, sizeof field->name);
        text_at(json, at, "help", field->help, sizeof field->help);
        text_at(json, at, "type", field->type, sizeof field->type);
        const uint32_t type = argand_json_field(json, at, "type");
        field->kind = type == ARGAND_JSON_NONE ? FIELD_OTHER : kind_of(json, type);
        field->list = flag_at(json, at, "list");
        help_plain(field->help, sizeof field->help, field_seconds(field));
        field->required = flag_at(json, at, "required");
        const uint32_t low = argand_json_field(json, at, "minimum"), high = argand_json_field(json, at, "maximum");
        if (low != ARGAND_JSON_NONE && high != ARGAND_JSON_NONE) {
            field->bounded = true;
            field->minimum = argand_json_token(json, low)->number;
            field->maximum = argand_json_token(json, high)->number;
        }
        field->min_items = entries_at(json, at, "minItems", 0);
        field->max_items = entries_at(json, at, "maxItems", 4096);
        const uint32_t fallback = argand_json_field(json, at, "default");
        if (fallback != ARGAND_JSON_NONE) {
            const ArgandByteView span = argand_json_span(json, fallback);
            snprintf(field->fallback, sizeof field->fallback, "%.*s", (int)span.count, span.data);
        }
        field->choice_count = field->kind == FIELD_RESOURCE ? names_at(json, at, "resourceOps", &field->choices)
                            : field->kind == FIELD_CALLBACK ? names_at(json, at, "callbackKind", &field->choices)
                                                             : names_at(json, at, "choices", &field->choices);
        /* Object members and tuple positions are both fields, in order. */
        field->field_count = read_fields(json, argand_json_field(json, at, field->kind == FIELD_TUPLE ? "items" : field->kind == FIELD_MAP ? "values" : "fields"), &field->fields);
        if (color_in_parts(field)) { field->kind = FIELD_COLOR; field->parts_only = true; }
    }
    *out = fields;
    return n;
}

static void free_fields(Field *fields, int count)
{
    for (int i = 0; i < count; ++i) {
        free_fields(fields[i].fields, fields[i].field_count);
        for (int k = 0; k < fields[i].choice_count; ++k) free(fields[i].choices[k]);
        free(fields[i].choices);
    }
    free(fields);
}

void vocab_free(void)
{
    for (int i = 0; i < op_count; ++i) free_fields(ops[i].fields, ops[i].field_count);
    free(ops);
    free_fields(common, common_count);
    free(callbacks);
    ops = NULL;
    common = NULL;
    callbacks = NULL;
    op_count = common_count = callback_count = 0;
}

/* palette-set's one field is a palettes.json document (<argand/palette.h>):
 * an array of palettes, each an id, a name, colours as #rrggbb, an optional
 * background and ink, a group and a note. Argand Stage edits it as that list. */
static void palettes_editable(void)
{
    for (int i = 0; i < op_count; ++i) {
        if (strcmp(ops[i].name, "palette-set")) continue;
        for (int f = 0; f < ops[i].field_count; ++f) {
            Field *field = &ops[i].fields[f];
            if (strcmp(field->name, "json") || field->kind != FIELD_JSON) continue;
            static const struct { const char *name, *help; FieldKind kind; bool list, required; } members[] = {
                {"id", "The palette's id, which a paint's palette.named.palette names.", FIELD_STRING, false, true},
                {"name", "What it is called.", FIELD_STRING, false, false},
                {"colors", "Its colours, in order.", FIELD_COLOR, true, false},
                {"background", "The background it suggests.", FIELD_COLOR, false, false},
                {"ink", "The ink it suggests.", FIELD_COLOR, false, false},
                {"group", "A group to file it under.", FIELD_STRING, false, false},
                {"note", "A line about it.", FIELD_STRING, false, false},
            };
            const int n = (int)(sizeof members / sizeof members[0]);
            Field *list = calloc((size_t)n, sizeof *list);
            if (!list) return;
            for (int k = 0; k < n; ++k) {
                snprintf(list[k].name, sizeof list[k].name, "%s", members[k].name);
                snprintf(list[k].help, sizeof list[k].help, "%s", members[k].help);
                snprintf(list[k].type, sizeof list[k].type, "%s", members[k].kind == FIELD_COLOR ? "color" : "string");
                list[k].kind = members[k].kind;
                list[k].list = members[k].list;
                list[k].required = members[k].required;
                list[k].hex_only = members[k].kind == FIELD_COLOR;
                list[k].max_items = members[k].list ? 256 : 0;
                list[k].min_items = members[k].list ? 1 : 0;
            }
            field->kind = FIELD_OBJECT;
            field->list = true;
            field->min_items = 1;
            field->max_items = 4096;
            field->fields = list;
            field->field_count = n;
            snprintf(field->help, sizeof field->help, "The palettes of the set, each with an id and its colours.");
        }
    }
}

/* How an element goes is "reversed", which is enter backwards, or what enter is: the registry calls that json. Its row
 * unfolds into the members of enter; the part's own tab says "reversed" in words. */
static void leave_editable(const ArgandJson *json, uint32_t list)
{
    uint32_t enter = ARGAND_JSON_NONE;
    if (list == ARGAND_JSON_NONE) return;
    for (uint32_t at = argand_json_first(json, list); at != ARGAND_JSON_NONE; at = argand_json_after(json, list, at))
        if (argand_json_string_equal(json, argand_json_field(json, at, "name"), "enter")) enter = at;
    for (int i = 0; enter != ARGAND_JSON_NONE && i < common_count; ++i) {
        Field *field = &common[i];
        if (strcmp(field->name, "leave") || field->kind != FIELD_JSON) continue;
        field->field_count = read_fields(json, argand_json_field(json, enter, "fields"), &field->fields);
        if (field->field_count) field->kind = FIELD_OBJECT;
    }
}

/* Values that are a closed set the screen holds rather than the registry:
 * the palette ids of a named palette set, the fonts of a TheDraw file, the
 * modes of a modal prompt. Their pickers list what is there. */
static void named_sets(void)
{
    static const struct { const char *op, *path; } named[] = {
        {"paint", "palette.named.palette"}, {"tdf-text", "fontIndex"}, {"prompt", "modal.initialMode"},
        {"prompt", "modal.modes.0.returnMode"}, {"prompt", "modal.modes.0.bindings.0.nextMode"},
    };
    for (size_t i = 0; i < sizeof named / sizeof named[0]; ++i) {
        const Op *op = vocab_op(named[i].op);
        Field *field = op ? (Field *)vocab_field(op, named[i].path) : NULL;
        if (field) field->kind = FIELD_NAMED;
    }
}

bool vocab_load(ArgandScene *scene)
{
    ArgandJsonWriter *writer;
    if (argand_json_writer_create(NULL, 0, &writer) != ARGAND_RESULT_OK) return false;
    ArgandJson *json = NULL;
    bool ok = argand_scene_help(scene, writer) == ARGAND_RESULT_OK;
    const ArgandJsonLimits limits = {.bytes = 8u << 20, .tokens = 1u << 20, .depth = 24};
    ok = ok && argand_json_parse(NULL, argand_json_writer_view(writer), &limits, &json, NULL) == ARGAND_RESULT_OK;
    if (ok) {
        vocab_free();
        const uint32_t list = argand_json_field(json, 0, "operations");
        const int n = list == ARGAND_JSON_NONE ? 0 : (int)argand_json_token(json, list)->count;
        ops = calloc((size_t)(n ? n : 1), sizeof *ops);
        ok = ops != NULL;
        for (uint32_t at = ok ? argand_json_first(json, list) : ARGAND_JSON_NONE; at != ARGAND_JSON_NONE; at = argand_json_after(json, list, at)) {
            Op *op = &ops[op_count++];
            text_at(json, at, "op", op->name, sizeof op->name);
            text_at(json, at, "help", op->help, sizeof op->help);
            help_plain(op->help, sizeof op->help, false);
            const uint32_t kind = argand_json_field(json, at, "kind");
            op->element = kind != ARGAND_JSON_NONE && argand_json_string_equal(json, kind, "element");
            op->resource = kind != ARGAND_JSON_NONE && argand_json_string_equal(json, kind, "resource");
            op->field_count = read_fields(json, argand_json_field(json, at, "fields"), &op->fields);
        }
        /* The common element fields, without the two Argand Stage manages. */
        Field *all = NULL;
        const int all_count = read_fields(json, argand_json_field(json, 0, "commonElementFields"), &all);
        common = calloc((size_t)(all_count ? all_count : 1), sizeof *common);
        for (int i = 0; common && i < all_count; ++i) {
            if (!strcmp(all[i].name, "id") || !strcmp(all[i].name, "parent")) {
                free_fields(all[i].fields, all[i].field_count);
                for (int k = 0; k < all[i].choice_count; ++k) free(all[i].choices[k]);
                free(all[i].choices);
                continue;
            }
            common[common_count++] = all[i];
        }
        free(all);
        const uint32_t named = argand_json_field(json, 0, "callbacks");
        const int m = named == ARGAND_JSON_NONE ? 0 : (int)argand_json_token(json, named)->count;
        callbacks = calloc((size_t)(m ? m : 1), sizeof *callbacks);
        for (uint32_t at = callbacks && m ? argand_json_first(json, named) : ARGAND_JSON_NONE; at != ARGAND_JSON_NONE; at = argand_json_after(json, named, at)) {
            Callback *callback = &callbacks[callback_count++];
            text_at(json, at, "name", callback->name, sizeof callback->name);
            text_at(json, at, "kind", callback->kind, sizeof callback->kind);
            text_at(json, at, "signature", callback->signature, sizeof callback->signature);
            text_at(json, at, "help", callback->help, sizeof callback->help);
            help_plain(callback->help, sizeof callback->help, false);
            callback->parameters = flag_at(json, at, "parameters");
        }
        palettes_editable();
        leave_editable(json, argand_json_field(json, 0, "commonElementFields"));
        named_sets();
    }
    argand_json_destroy(json);
    argand_json_writer_destroy(writer);
    return ok;
}

int vocab_count(void) { return op_count; }
const Op *vocab_at(int index) { return index >= 0 && index < op_count ? &ops[index] : NULL; }
const Field *vocab_common(int *count) { *count = common_count; return common; }
int vocab_callback_count(void) { return callback_count; }
const Callback *vocab_callback_at(int index) { return index >= 0 && index < callback_count ? &callbacks[index] : NULL; }

const Op *vocab_op(const char *name)
{
    for (int i = 0; i < op_count; ++i)
        if (!strcmp(ops[i].name, name)) return &ops[i];
    return NULL;
}

static const Field *field_in(const Field *fields, int count, const char *path)
{
    const Field *found = NULL;
    bool indexed = false;       /* the list index of `found` has been read */
    while (*path) {
        const char *dot = strchr(path, '.');
        const size_t n = dot ? (size_t)(dot - path) : strlen(path);
        bool digits = n > 0;
        for (size_t i = 0; i < n; ++i) digits = digits && path[i] >= '0' && path[i] <= '9';
        if (digits) {
            /* The first digits after a list are its index; after a tuple, a position. */
            if (!found) return NULL;
            if (found->list && !indexed) indexed = true;
            else if (found->kind == FIELD_TUPLE) {
                const int position = atoi(path);
                if (position >= found->field_count) return NULL;
                found = &found->fields[position];
                fields = found->fields;
                count = found->field_count;
                indexed = false;
            } else return NULL;
        } else {
            found = NULL;
            for (int i = 0; i < count; ++i)
                if (strlen(fields[i].name) == n && !strncmp(fields[i].name, path, n)) { found = &fields[i]; break; }
            if (!found) return NULL;
            fields = found->fields;
            count = found->field_count;
            indexed = false;
        }
        path = dot ? dot + 1 : path + n;
    }
    return found;
}

const Field *vocab_field(const Op *op, const char *path)
{
    const Field *found = field_in(op->fields, op->field_count, path);
    if (!found && op->element) found = field_in(common, common_count, path);
    return found;
}

/* ---- the shelf ------------------------------------------------------- */

/* The shelf is starters.json, embedded: one entry per material with the
 * fields and parts it starts with. */
extern const char embedded_starters_json[];

static Starter *starters;
static int starters_count;

static char *text_of(const char *json, const char *path)
{
    char *value = sj_get(json, path);
    if (!value) return NULL;
    char text[512];
    char *out = sj_string(value, text, sizeof text) ? sj_dup(text) : NULL;
    free(value);
    return out;
}

static void load_starters(void)
{
    if (starters) return;
    /* As many as the shelf file holds, grown as they are read. */
    int capacity = 128;
    starters = calloc((size_t)capacity, sizeof *starters);
    if (!starters) return;
    for (int i = 0;; ++i) {
        char path[32];
        snprintf(path, sizeof path, "%d", i);
        char *entry = sj_get(embedded_starters_json, path);
        if (!entry) break;
        if (starters_count == capacity) {
            Starter *grown = realloc(starters, (size_t)capacity * 2 * sizeof *starters);
            if (!grown) { free(entry); break; }
            memset(grown + capacity, 0, (size_t)capacity * sizeof *grown);
            starters = grown;
            capacity *= 2;
        }
        Starter *starter = &starters[starters_count++];
        starter->group = text_of(entry, "group");
        starter->label = text_of(entry, "label");
        starter->op = text_of(entry, "op");
        starter->mark = text_of(entry, "mark");
        starter->hint = text_of(entry, "hint");
        char *number = sj_get(entry, "width");
        double v = 10;
        if (number) sj_number(number, &v);
        starter->w = (int)v;
        free(number);
        number = sj_get(entry, "height");
        v = 1;
        if (number) sj_number(number, &v);
        starter->h = (int)v;
        free(number);
        starter->fields = sj_get(entry, "fields");
        starter->commands = sj_get(entry, "parts");
        free(entry);
    }
}

int starter_count(void) { load_starters(); return starters_count; }
const Starter *starter_at(int index) { load_starters(); return index >= 0 && index < starters_count ? &starters[index] : NULL; }

char *starter_resolve(const char *text, int story, const char *id)
{
    if (!text) return NULL;
    const ArgandKitStory *s = argand_kit_story(story);
    const struct { const char *token; ArgandRgba color; } colors[] = {
        {"$ink", s->ink}, {"$deep", s->deep}, {"$raised", s->raised}, {"$line", s->line}, {"$faint", s->faint},
        {"$dim", s->dim}, {"$text", s->text}, {"$bright", s->bright}, {"$good", s->good}, {"$warn", s->warn}, {"$bad", s->bad},
        {"$a", s->a}, {"$b", s->b}, {"$c", s->c}, {"$d", s->d}, {"$e", s->e},
    };
    /* "$control" is the look every control starts with. */
    static const char control[] = "{\"normal\":{\"foreground\":\"$text\",\"background\":\"$raised\"},"
                                  "\"focused\":{\"foreground\":\"$ink\",\"background\":\"$c\"},"
                                  "\"engaged\":{\"foreground\":\"$ink\",\"background\":\"$b\"}}";
    SjBuffer expanded = {0};
    for (const char *p = text; *p;) {
        if (!strncmp(p, "\"$control\"", 10)) { sj_puts(&expanded, control); p += 10; }
        else sj_put(&expanded, p++, 1);
    }
    char *source = sj_take(&expanded);
    if (!source) return NULL;
    SjBuffer out = {0};
    for (const char *p = source; *p;) {
        if (*p != '$') { sj_put(&out, p++, 1); continue; }
        if (!strncmp(p, "$id", 3)) { sj_puts(&out, id); p += 3; continue; }
        bool replaced = false;
        for (size_t i = 0; i < sizeof colors / sizeof colors[0] && !replaced; ++i) {
            const size_t n = strlen(colors[i].token);
            if (!strncmp(p, colors[i].token, n)) {
                sj_printf(&out, "#%02x%02x%02x", colors[i].color.red, colors[i].color.green, colors[i].color.blue);
                p += n;
                /* "$a/55" is the colour with that opacity, as in a pack. */
                if (*p == '/' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
                    sj_put(&out, p + 1, 2);
                    p += 3;
                }
                replaced = true;
            }
        }
        if (!replaced) sj_put(&out, p++, 1);
    }
    free(source);
    return sj_take(&out);
}
