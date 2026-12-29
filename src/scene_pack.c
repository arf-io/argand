/* Component packs: named, versioned sets of ready components in the scene
 * vocabulary (docs/PACKS.md, formats argand.pack.v1 and v2). A pack is
 * vocabulary, like an op or a callback: it lives beside the model, never in
 * it, so snapshots, reset and restore leave packs alone. The place op
 * expands one component into ordinary commands inside its transaction.
 *
 * In format 2 a component may be made from another, its base, and say only
 * what differs (docs/PACKS.md, "Format 2"). It is resolved into an
 * ordinary component when a pack is registered or goes, and placing reads
 * only the resolved one. */
#include "scene_internal.h"

#include <argand/page_palette.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Every limit is the scene's (ArgandPackLimits). */
enum { PACK_RULE_ID_TOP = 65535 };

void scene_pack_limits_stock(ArgandPackLimits *limits)
{
    if (!limits->document.bytes) limits->document.bytes = 16u << 20;
    if (!limits->document.tokens) limits->document.tokens = 1u << 21;
    if (!limits->document.depth) limits->document.depth = 40;
    if (!limits->components) limits->components = 1024;
    if (!limits->size) limits->size = 1000;
    if (!limits->chain) limits->chain = 64;
    if (!limits->names) limits->names = 255;
}

/* ---- names and tokens ---- */

static bool pack_name_valid(const ArgandScene *s, const char *name)
{
    const size_t n = name ? strlen(name) : 0;
    if (!n || n > s->options.packs.names) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

static bool param_name_valid(const ArgandScene *s, const char *name, size_t n)
{
    if (!name || !n || n > s->options.packs.names) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

typedef enum TokenKind { TOKEN_NONE, TOKEN_ID, TOKEN_ROLE, TOKEN_PARAM, TOKEN_DOLLAR, TOKEN_BAD } TokenKind;

typedef struct Token {
    TokenKind kind;
    const char *rest;           /* TOKEN_ID: what follows "$id"; TOKEN_DOLLAR: the text after the first $ */
    int role, alpha;            /* TOKEN_ROLE: the ArgandPageRole and alpha (0..255), or -1 for none */
    const char *param;          /* TOKEN_PARAM: the name, param_length bytes */
    size_t param_length;
} Token;

static int hex_digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* What a string that may begin with $ is. Strings are compared whole: a
 * token is never found inside text. */
static Token token_of(const ArgandScene *s, const char *text)
{
    Token t = {TOKEN_NONE, NULL, -1, -1, NULL, 0};
    if (text[0] != '$') return t;
    if (text[1] == '$') { t.kind = TOKEN_DOLLAR; t.rest = text + 1; return t; }
    if (!strncmp(text, "$id", 3) && (text[3] == 0 || text[3] == '-')) { t.kind = TOKEN_ID; t.rest = text + 3; return t; }
    if (text[1] == '(') {
        const char *close = strchr(text + 2, ')');
        if (close && close[1] == 0 && param_name_valid(s, text + 2, (size_t)(close - text - 2))) {
            t.kind = TOKEN_PARAM;
            t.param = text + 2;
            t.param_length = (size_t)(close - text - 2);
            return t;
        }
        t.kind = TOKEN_BAD;
        return t;
    }
    const char *slash = strchr(text, '/');
    const size_t n = slash ? (size_t)(slash - text - 1) : strlen(text + 1);
    for (int role = 0; role < ARGAND_PAGE_ROLES; role++) {
        const char *name = argand_page_role_name((ArgandPageRole)role);
        if (strlen(name) != n || strncmp(text + 1, name, n)) continue;
        if (slash) {
            const int high = hex_digit(slash[1]), low = high < 0 ? -1 : hex_digit(slash[2]);
            if (high < 0 || low < 0 || slash[3]) break;
            t.alpha = high * 16 + low;
        }
        t.kind = TOKEN_ROLE;
        t.role = role;
        return t;
    }
    t.kind = TOKEN_BAD;
    return t;
}

/* ---- reading the pack document ---- */

static bool text_of(const ArgandJson *j, uint32_t token, char *out, size_t capacity)
{
    out[0] = 0;
    return token != ARGAND_JSON_NONE && argand_json_token(j, token)->type == ARGAND_JSON_STRING && !argand_json_string(j, token, out, capacity, NULL);
}

static bool is_type(const ArgandJson *j, uint32_t token, ArgandJsonType type)
{
    return token != ARGAND_JSON_NONE && argand_json_token(j, token)->type == type;
}

/* A string token decoded into memory of the scene's allocator; NULL when it is not one. */
static char *decoded(ArgandScene *s, const ArgandJson *j, uint32_t token)
{
    if (!is_type(j, token, ARGAND_JSON_STRING)) return NULL;
    const ArgandByteView span = argand_json_span(j, token);
    char *out = (char *)argand_heap_alloc(&s->allocator, span.count + 1);
    if (out && argand_json_string(j, token, out, span.count + 1, NULL)) { argand_heap_free(&s->allocator, out); out = NULL; }
    return out;
}

/* A name of a pack, a component or a parameter, as long as the scene allows: on the heap, freed by the caller. NULL
 * when the token is not text, and when there is no memory. */
static char *name_at(ArgandScene *s, const ArgandJson *j, uint32_t token) { return token == ARGAND_JSON_NONE ? NULL : decoded(s, j, token); }
static char *name_part(ArgandScene *s, const char *text, size_t n)
{
    char *out = (char *)argand_heap_alloc(&s->allocator, n + 1);
    if (out) { memcpy(out, text, n); out[n] = 0; }
    return out;
}
static void name_free(ArgandScene *s, char *name) { argand_heap_free(&s->allocator, name); }

/* A text made by a format, as long as it comes out, on the scene's allocator; NULL when there is no memory. */
static char *built(ArgandScene *s, const char *format, ...)
{
    va_list list, again;
    va_start(list, format);
    va_copy(again, list);
    const int n = vsnprintf(NULL, 0, format, list);
    va_end(list);
    char *out = n < 0 ? NULL : (char *)argand_heap_alloc(&s->allocator, (size_t)n + 1);
    if (out) vsnprintf(out, (size_t)n + 1, format, again);
    va_end(again);
    return out;
}

static uint32_t component_named(const ArgandJson *j, const char *name)
{
    const uint32_t list = argand_json_field(j, 0, "components");
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c))
        if (argand_json_string_equal(j, argand_json_field(j, c, "name"), name)) return c;
    return ARGAND_JSON_NONE;
}

/* ---- validation at registration ---- */

typedef struct Check {
    ArgandScene *s;
    const ArgandJson *j;
    uint32_t component;         /* the component being read */
    char at[SCENE_ERROR_BYTES];
} Check;

static ArgandResult check_fail(Check *k, const char *where, const char *message)
{
    char at[SCENE_ERROR_BYTES];
    const size_t prefix = strlen(k->at);
    memcpy(at, k->at, prefix);
    const size_t room = sizeof at - prefix - 1;
    snprintf(at + prefix, room + 1, "%.*s", (int)room, where ? where : "");
    return scene_fail(k->s, at, message);
}

/* Only the members a table names. */
static ArgandResult check_members(Check *k, uint32_t object, const char *const *names, size_t count, const char *where)
{
    for (uint32_t key = argand_json_first(k->j, object); key != ARGAND_JSON_NONE; key = argand_json_after(k->j, object, key)) {
        bool known = false;
        for (size_t i = 0; i < count && !known; i++) known = argand_json_string_equal(k->j, key, names[i]);
        if (!known) {
            char name[96], at[SCENE_ERROR_BYTES];
            if (!text_of(k->j, key, name, sizeof name)) snprintf(name, sizeof name, "?");
            snprintf(at, sizeof at, "%s.%s", where, name);
            return check_fail(k, at, "Unknown member");
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult check_text(Check *k, uint32_t object, const char *name, bool required)
{
    const uint32_t at = argand_json_field(k->j, object, name);
    char where[96];
    snprintf(where, sizeof where, ".%s", name);
    if (at == ARGAND_JSON_NONE) return required ? check_fail(k, where, "Required") : ARGAND_RESULT_OK;
    if (!is_type(k->j, at, ARGAND_JSON_STRING) || argand_json_token(k->j, at)->end == argand_json_token(k->j, at)->start + 2)
        return check_fail(k, where, "Text required");
    return ARGAND_RESULT_OK;
}

static ArgandResult check_size(Check *k, uint32_t object, const char *name, bool required)
{
    const uint32_t at = argand_json_field(k->j, object, name);
    char where[96];
    snprintf(where, sizeof where, ".%s", name);
    if (at == ARGAND_JSON_NONE) return required ? check_fail(k, where, "Required") : ARGAND_RESULT_OK;
    if (!is_type(k->j, at, ARGAND_JSON_ARRAY) || argand_json_token(k->j, at)->count != 2) return check_fail(k, where, "[columns, rows] required");
    for (uint32_t c = argand_json_first(k->j, at); c != ARGAND_JSON_NONE; c = argand_json_after(k->j, at, c)) {
        const ArgandJsonToken *t = argand_json_token(k->j, c);
        const uint32_t most = k->s->options.packs.size;
        if (t->type != ARGAND_JSON_NUMBER || t->number < 1 || t->number > most || t->number != (double)(int64_t)t->number) {
            char message[96];
            snprintf(message, sizeof message, "Columns and rows are whole numbers from 1 to %u", most);
            return check_fail(k, where, message);
        }
    }
    return ARGAND_RESULT_OK;
}

/* Every string that begins with $ is a token, and a parameter it names is declared. */
static ArgandResult check_tokens(Check *k, uint32_t token, const char *where)
{
    const ArgandJsonToken *t = argand_json_token(k->j, token);
    if (t->type == ARGAND_JSON_STRING) {
        char *text = decoded(k->s, k->j, token);
        if (!text) return check_fail(k, where, "Text could not be read");
        const Token found = token_of(k->s, text);
        ArgandResult r = ARGAND_RESULT_OK;
        if (found.kind == TOKEN_BAD) r = check_fail(k, where, "Unknown token: a string beginning with $ is $id, $id-..., a palette role, $(parameter) or $$...");
        else if (found.kind == TOKEN_PARAM) {
            char *name = name_part(k->s, found.param, found.param_length);
            const uint32_t params = argand_json_field(k->j, k->component, "params");
            if (!name) r = ARGAND_RESULT_ALLOCATION_FAILED;
            else if (argand_json_field(k->j, params, name) == ARGAND_JSON_NONE) r = check_fail(k, where, "The component declares no such parameter");
            name_free(k->s, name);
        }
        argand_heap_free(&k->s->allocator, text);
        return r;
    }
    if (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) return ARGAND_RESULT_OK;
    size_t index = 0;
    for (uint32_t c = argand_json_first(k->j, token); c != ARGAND_JSON_NONE; c = argand_json_after(k->j, token, c), index++) {
        char here[SCENE_ERROR_BYTES];
        if (t->type == ARGAND_JSON_OBJECT) {
            char name[64];
            if (!text_of(k->j, c, name, sizeof name)) snprintf(name, sizeof name, "?");
            snprintf(here, sizeof here, "%s.%s", where, name);
            const ArgandResult r = check_tokens(k, c + 1, here);
            if (r) return r;
        } else {
            snprintf(here, sizeof here, "%s[%zu]", where, index);
            const ArgandResult r = check_tokens(k, c, here);
            if (r) return r;
        }
    }
    return ARGAND_RESULT_OK;
}

/* The command among a component's commands with this id (as written), or NONE. */
static uint32_t command_with_id(const ArgandJson *j, uint32_t component, const char *id)
{
    const uint32_t list = argand_json_field(j, component, "commands");
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c))
        if (argand_json_string_equal(j, argand_json_field(j, c, "id"), id)) return c;
    return ARGAND_JSON_NONE;
}

static bool part_id(const char *id) { return id && (!strcmp(id, "$id") || !strncmp(id, "$id-", 4)); }

/* The command of a component whose id is the string token tok of document t, compared in place: an id is as long as it
 * is. NONE when tok is NONE or no command has it. */
static uint32_t command_with_id_tok(const ArgandJson *j, uint32_t component, const ArgandJson *t, uint32_t tok)
{
    if (tok == ARGAND_JSON_NONE || argand_json_token(t, tok)->type != ARGAND_JSON_STRING) return ARGAND_JSON_NONE;
    const uint32_t list = argand_json_field(j, component, "commands");
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c)) {
        const uint32_t id = argand_json_field(j, c, "id");
        if (id != ARGAND_JSON_NONE && argand_json_equal(j, id, t, tok)) return c;
    }
    return ARGAND_JSON_NONE;
}

/* How many commands a component has: the longest chain of parents there can be. */
static uint32_t commands_of(const ArgandJson *j, uint32_t component)
{
    const uint32_t list = argand_json_field(j, component, "commands");
    return list == ARGAND_JSON_NONE ? 0 : argand_json_token(j, list)->count;
}

/* The same in a list of commands. */
static uint32_t command_with_id_in(const ArgandJson *j, uint32_t list, const char *id)
{
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c))
        if (argand_json_string_equal(j, argand_json_field(j, c, "id"), id)) return c;
    return ARGAND_JSON_NONE;
}

/* The member is a name of a-z, 0-9 and - (and A-Z for a parameter), within the scene's length. */
static ArgandResult check_name(Check *k, uint32_t token, const char *where, bool parameter)
{
    char *name = name_at(k->s, k->j, token);
    const bool good = name && (parameter ? param_name_valid(k->s, name, strlen(name)) : pack_name_valid(k->s, name));
    name_free(k->s, name);
    if (good) return ARGAND_RESULT_OK;
    char message[128];
    snprintf(message, sizeof message, "1 to %u bytes of a-z,%s 0-9 and - required (the scene's packs.names)", k->s->options.packs.names, parameter ? " A-Z," : "");
    return check_fail(k, where, message);
}

static ArgandResult check_component(Check *k, uint32_t c)
{
    static const char *const members[] = {"name", "title", "description", "size", "params", "commands", "targets", "rules", "hidden", "preview"};
    const ArgandJson *j = k->j;
    if (!is_type(j, c, ARGAND_JSON_OBJECT)) return check_fail(k, "", "Component object required");
    ArgandResult r = check_members(k, c, members, sizeof members / sizeof *members, "");
    if (!r) r = check_name(k, argand_json_field(j, c, "name"), ".name", false);
    if (!r) r = check_text(k, c, "title", true);
    if (!r) r = check_text(k, c, "description", true);
    if (!r) r = check_size(k, c, "size", true);
    const uint32_t params = argand_json_field(j, c, "params");
    if (!r && params != ARGAND_JSON_NONE) {
        if (!is_type(j, params, ARGAND_JSON_OBJECT)) r = check_fail(k, ".params", "Object required");
        for (uint32_t key = r ? ARGAND_JSON_NONE : argand_json_first(j, params); key != ARGAND_JSON_NONE && !r; key = argand_json_after(j, params, key)) {
            char *param = name_at(k->s, j, key), where[128];
            snprintf(where, sizeof where, ".params.%s", param ? param : "?");
            name_free(k->s, param);
            static const char *const param_members[] = {"default", "help"};
            if ((r = check_name(k, key, where, true))) break;
            else if (!is_type(j, key + 1, ARGAND_JSON_OBJECT)) r = check_fail(k, where, "Object required");
            else if (!(r = check_members(k, key + 1, param_members, 2, where))) {
                if (argand_json_field(j, key + 1, "default") == ARGAND_JSON_NONE) {
                    char at[sizeof where + 16];
                    snprintf(at, sizeof at, "%s.default", where);
                    r = check_fail(k, at, "Required");
                } else {
                    const uint32_t help = argand_json_field(j, key + 1, "help");
                    if (help != ARGAND_JSON_NONE && !is_type(j, help, ARGAND_JSON_STRING)) {
                        char at[sizeof where + 16];
                        snprintf(at, sizeof at, "%s.help", where);
                        r = check_fail(k, at, "Text required");
                    }
                }
            }
        }
    }
    const uint32_t commands = argand_json_field(j, c, "commands"), targets = argand_json_field(j, c, "targets");
    if (!r && commands == ARGAND_JSON_NONE && targets == ARGAND_JSON_NONE) r = check_fail(k, "", "commands or targets required");
    if (!r && commands != ARGAND_JSON_NONE) {
        if (!is_type(j, commands, ARGAND_JSON_ARRAY) || !argand_json_token(j, commands)->count) r = check_fail(k, ".commands", "A list of commands required");
        size_t roots = 0, index = 0;
        for (uint32_t cmd = r ? ARGAND_JSON_NONE : argand_json_first(j, commands); cmd != ARGAND_JSON_NONE && !r; cmd = argand_json_after(j, commands, cmd), index++) {
            char where[64], op[64], *id = NULL, *parent = NULL;
            snprintf(where, sizeof where, ".commands[%zu]", index);
            do {        /* a break leaves this, the texts are freed, and the loop ends on r */
                if (!is_type(j, cmd, ARGAND_JSON_OBJECT)) { r = check_fail(k, where, "Command object required"); break; }
                if (!text_of(j, argand_json_field(j, cmd, "op"), op, sizeof op)) { r = check_fail(k, where, "op required"); break; }
                id = name_at(k->s, j, argand_json_field(j, cmd, "id"));
                if (!part_id(id)) {
                    char at[96];
                    snprintf(at, sizeof at, "%s.id", where);
                    r = check_fail(k, at, "An id of $id or $id-... required");
                    break;
                }
                if (command_with_id(j, c, id) != cmd) {
                    char at[96];
                    snprintf(at, sizeof at, "%s.id", where);
                    r = check_fail(k, at, "Another command of the component has this id");
                    break;
                }
                const uint32_t parent_at = argand_json_field(j, cmd, "parent");
                if (!strcmp(id, "$id")) {
                    ++roots;
                    if (parent_at != ARGAND_JSON_NONE) {
                        char at[96];
                        snprintf(at, sizeof at, "%s.parent", where);
                        r = check_fail(k, at, "The root takes its parent from place");
                    }
                } else if (parent_at != ARGAND_JSON_NONE && (!(parent = name_at(k->s, j, parent_at)) || !part_id(parent) ||
                                                             command_with_id(j, c, parent) == ARGAND_JSON_NONE)) {
                    char at[96];
                    snprintf(at, sizeof at, "%s.parent", where);
                    r = check_fail(k, at, "A parent of the component ($id or one of its parts) required");
                }
                if (!r) r = check_tokens(k, cmd, where);
            } while (0);
            name_free(k->s, id);
            name_free(k->s, parent);
        }
        if (!r && roots != 1) r = check_fail(k, ".commands", "Exactly one command with id $id (the root) required");
    }
    if (!r && targets != ARGAND_JSON_NONE) {
        if (!is_type(j, targets, ARGAND_JSON_OBJECT) || !argand_json_token(j, targets)->count) r = check_fail(k, ".targets", "An object of element ops required");
        for (uint32_t key = r ? ARGAND_JSON_NONE : argand_json_first(j, targets); key != ARGAND_JSON_NONE && !r; key = argand_json_after(j, targets, key)) {
            char op[64], where[96];
            text_of(j, key, op, sizeof op);
            snprintf(where, sizeof where, ".targets.%s", op);
            if (!is_type(j, key + 1, ARGAND_JSON_OBJECT)) r = check_fail(k, where, "Fields object required");
            else r = check_tokens(k, key + 1, where);
        }
    }
    const uint32_t hidden = argand_json_field(j, c, "hidden");
    if (!r && hidden != ARGAND_JSON_NONE) {
        if (!is_type(j, hidden, ARGAND_JSON_ARRAY)) r = check_fail(k, ".hidden", "A list of part ids required");
        size_t index = 0;
        for (uint32_t h = r ? ARGAND_JSON_NONE : argand_json_first(j, hidden); h != ARGAND_JSON_NONE && !r; h = argand_json_after(j, hidden, h), index++) {
            char where[64], *id = name_at(k->s, j, h);
            snprintf(where, sizeof where, ".hidden[%zu]", index);
            if (!id || strncmp(id, "$id-", 4) || command_with_id(j, c, id) == ARGAND_JSON_NONE)
                r = check_fail(k, where, "The id of one of the component's parts required");
            name_free(k->s, id);
        }
    }
    const uint32_t rules = argand_json_field(j, c, "rules");
    if (!r && rules != ARGAND_JSON_NONE) {
        if (!is_type(j, rules, ARGAND_JSON_ARRAY)) r = check_fail(k, ".rules", "A list of rules required");
        if (!r && commands == ARGAND_JSON_NONE && argand_json_token(j, rules)->count) r = check_fail(k, ".rules", "Rules need commands to act on");
        size_t index = 0;
        for (uint32_t rule = r ? ARGAND_JSON_NONE : argand_json_first(j, rules); rule != ARGAND_JSON_NONE && !r; rule = argand_json_after(j, rules, rule), index++) {
            static const char *const rule_members[] = {"when", "source", "do", "target", "field", "value", "from"};
            char where[64], text[96], at[96];
            snprintf(where, sizeof where, ".rules[%zu]", index);
            if (!is_type(j, rule, ARGAND_JSON_OBJECT)) { r = check_fail(k, where, "Rule object required"); break; }
            if ((r = check_members(k, rule, rule_members, sizeof rule_members / sizeof *rule_members, where))) break;
            snprintf(at, sizeof at, "%s.when", where);
            if (!text_of(j, argand_json_field(j, rule, "when"), text, sizeof text) || !text[0]) { r = check_fail(k, at, "The event's name required"); break; }
            static const char *const ends[] = {"source", "target"};
            for (int e = 0; e < 2 && !r; e++) {
                const uint32_t end = argand_json_field(j, rule, ends[e]);
                snprintf(at, sizeof at, "%s.%s", where, ends[e]);
                char *part = end == ARGAND_JSON_NONE ? NULL : name_at(k->s, j, end);
                if (end != ARGAND_JSON_NONE && (!part_id(part) || command_with_id(j, c, part) == ARGAND_JSON_NONE))
                    r = check_fail(k, at, "An element of the component ($id or $id-...) required");
                name_free(k->s, part);
            }
            if (r) break;
            snprintf(at, sizeof at, "%s.do", where);
            char action[16];
            if (!text_of(j, argand_json_field(j, rule, "do"), action, sizeof action) ||
                (strcmp(action, "set") && strcmp(action, "show") && strcmp(action, "hide") && strcmp(action, "focus"))) {
                r = check_fail(k, at, "set, show, hide or focus required");
                break;
            }
            const uint32_t field = argand_json_field(j, rule, "field"), value = argand_json_field(j, rule, "value"), from = argand_json_field(j, rule, "from");
            if (!strcmp(action, "set")) {
                char name[128];
                snprintf(at, sizeof at, "%s.field", where);
                if (!text_of(j, field, name, sizeof name) || !name[0]) { r = check_fail(k, at, "The field to set required"); break; }
                snprintf(at, sizeof at, "%s.value", where);
                if (value == ARGAND_JSON_NONE && from == ARGAND_JSON_NONE) { r = check_fail(k, at, "value or from required"); break; }
                if (value != ARGAND_JSON_NONE && !is_type(j, value, ARGAND_JSON_STRING) && !is_type(j, value, ARGAND_JSON_NUMBER) &&
                    !is_type(j, value, ARGAND_JSON_TRUE) && !is_type(j, value, ARGAND_JSON_FALSE)) { r = check_fail(k, at, "Text, a number or a boolean required"); break; }
                snprintf(at, sizeof at, "%s.from", where);
                if (from != ARGAND_JSON_NONE && !argand_json_string_equal(j, from, "event-value") && !argand_json_string_equal(j, from, "event-time") &&
                    !argand_json_string_equal(j, from, "event-text")) {
                    r = check_fail(k, at, "event-value, event-text or event-time required");
                    break;
                }
            } else if (field != ARGAND_JSON_NONE || value != ARGAND_JSON_NONE || from != ARGAND_JSON_NONE) {
                snprintf(at, sizeof at, "%s", where);
                r = check_fail(k, at, "field, value and from belong to set");
                break;
            }
            if (!strcmp(action, "show")) {
                const uint32_t target = argand_json_field(j, rule, "target");
                bool listed = false;
                for (uint32_t h = argand_json_first(j, hidden); h != ARGAND_JSON_NONE && target != ARGAND_JSON_NONE && !listed; h = argand_json_after(j, hidden, h))
                    listed = argand_json_equal(j, h, j, target);
                snprintf(at, sizeof at, "%s.target", where);
                if (!listed) { r = check_fail(k, at, "show makes a hidden part: name one listed in hidden"); break; }
            }
            r = check_tokens(k, rule, where);
        }
    }
    const uint32_t preview = argand_json_field(j, c, "preview");
    if (!r && preview != ARGAND_JSON_NONE) {
        static const char *const preview_members[] = {"size", "atUs"};
        if (!is_type(j, preview, ARGAND_JSON_OBJECT)) r = check_fail(k, ".preview", "Object required");
        if (!r) r = check_members(k, preview, preview_members, 2, ".preview");
        if (!r) {
            const size_t keep = strlen(k->at);
            snprintf(k->at + keep, sizeof k->at - keep, ".preview");
            r = check_size(k, preview, "size", false);
            k->at[keep] = 0;
        }
        const uint32_t at_us = argand_json_field(j, preview, "atUs");
        if (!r && at_us != ARGAND_JSON_NONE) {
            const ArgandJsonToken *t = argand_json_token(j, at_us);
            if (t->type != ARGAND_JSON_NUMBER || t->number < 0 || t->number > 86400e6 || t->number != (double)(int64_t)t->number)
                r = check_fail(k, ".preview.atUs", "A time in microseconds, 0 to a day, required");
        }
    }
    return r;
}

bool scene_pack_format(const char *format)
{
    return !strcmp(format, "argand.pack.v1") || !strcmp(format, "argand.pack.v2");
}

/* A component of format 2 that names a base: what it says is checked here, and what it makes is checked when it is
 * resolved, as any component is. */
static ArgandResult check_based(Check *k, uint32_t c)
{
    static const char *const members[] = {"name", "title", "description", "base", "params", "parts", "commands", "without", "size", "preview",
                                          "hidden", "rules", "targets"};
    const ArgandJson *j = k->j;
    ArgandResult r = check_members(k, c, members, sizeof members / sizeof *members, "");
    if (!r) r = check_name(k, argand_json_field(j, c, "name"), ".name", false);
    if (!r) r = check_text(k, c, "title", true);
    if (!r) r = check_text(k, c, "description", true);
    const uint32_t base = argand_json_field(j, c, "base");
    if (!r) {
        static const char *const base_members[] = {"pack", "component"};
        const uint32_t pack = argand_json_field(j, base, "pack");
        if (!is_type(j, base, ARGAND_JSON_OBJECT)) r = check_fail(k, ".base", "{\"component\"} or {\"pack\", \"component\"} required");
        else if (!(r = check_members(k, base, base_members, 2, ".base"))) {
            r = check_name(k, argand_json_field(j, base, "component"), ".base.component", false);
            if (!r && pack != ARGAND_JSON_NONE) r = check_name(k, pack, ".base.pack", false);
        }
    }
    if (!r) r = check_size(k, c, "size", false);
    const uint32_t params = argand_json_field(j, c, "params");
    if (!r && params != ARGAND_JSON_NONE) {
        if (!is_type(j, params, ARGAND_JSON_OBJECT)) r = check_fail(k, ".params", "Object required");
        for (uint32_t key = r ? ARGAND_JSON_NONE : argand_json_first(j, params); key != ARGAND_JSON_NONE && !r; key = argand_json_after(j, params, key)) {
            static const char *const param_members[] = {"default", "help"};
            char *param = name_at(k->s, j, key), where[128];
            snprintf(where, sizeof where, ".params.%s", param ? param : "?");
            name_free(k->s, param);
            if ((r = check_name(k, key, where, true))) break;
            else if (!is_type(j, key + 1, ARGAND_JSON_OBJECT)) r = check_fail(k, where, "Object required");
            else r = check_members(k, key + 1, param_members, 2, where);
        }
    }
    const uint32_t parts = argand_json_field(j, c, "parts");
    if (!r && parts != ARGAND_JSON_NONE) {
        if (!is_type(j, parts, ARGAND_JSON_OBJECT)) r = check_fail(k, ".parts", "An object of part ids required");
        for (uint32_t key = r ? ARGAND_JSON_NONE : argand_json_first(j, parts); key != ARGAND_JSON_NONE && !r; key = argand_json_after(j, parts, key)) {
            char *id = name_at(k->s, j, key), where[160];
            const bool named = id != NULL;
            snprintf(where, sizeof where, ".parts.%.140s", named ? id : "?");
            const bool part = part_id(id);
            name_free(k->s, id);
            if (!named || !part) r = check_fail(k, where, "A part id ($id or $id-...) required");
            else if (!is_type(j, key + 1, ARGAND_JSON_OBJECT)) r = check_fail(k, where, "The fields that differ, as an object, required");
            else if (argand_json_field(j, key + 1, "op") != ARGAND_JSON_NONE || argand_json_field(j, key + 1, "id") != ARGAND_JSON_NONE ||
                     argand_json_field(j, key + 1, "parent") != ARGAND_JSON_NONE)
                r = check_fail(k, where, "A part keeps its op, its id and its place");
        }
    }
    const uint32_t without = argand_json_field(j, c, "without");
    if (!r && without != ARGAND_JSON_NONE) {
        if (!is_type(j, without, ARGAND_JSON_ARRAY)) r = check_fail(k, ".without", "A list of part ids required");
        size_t index = 0;
        for (uint32_t at = r ? ARGAND_JSON_NONE : argand_json_first(j, without); at != ARGAND_JSON_NONE && !r; at = argand_json_after(j, without, at), index++) {
            char where[64], *id = name_at(k->s, j, at);
            snprintf(where, sizeof where, ".without[%zu]", index);
            if (!part_id(id)) r = check_fail(k, where, "A part id ($id-...) required");
            else if (!strcmp(id, "$id")) r = check_fail(k, where, "The root cannot be left out");
            name_free(k->s, id);
        }
    }
    const uint32_t commands = argand_json_field(j, c, "commands");
    if (!r && commands != ARGAND_JSON_NONE) {
        if (!is_type(j, commands, ARGAND_JSON_ARRAY)) r = check_fail(k, ".commands", "A list of commands required");
        size_t index = 0;
        for (uint32_t cmd = r ? ARGAND_JSON_NONE : argand_json_first(j, commands); cmd != ARGAND_JSON_NONE && !r; cmd = argand_json_after(j, commands, cmd), index++) {
            char where[64], *id = is_type(j, cmd, ARGAND_JSON_OBJECT) ? name_at(k->s, j, argand_json_field(j, cmd, "id")) : NULL;
            snprintf(where, sizeof where, ".commands[%zu].id", index);
            if (!part_id(id)) r = check_fail(k, where, "A command with an id of $id-... required");
            else if (!strcmp(id, "$id")) r = check_fail(k, where, "The root is the base's: name it under parts");
            else if (command_with_id(j, c, id) != cmd) r = check_fail(k, where, "Another command of the component has this id");
            name_free(k->s, id);
        }
    }
    return r;
}

static ArgandResult check_pack(ArgandScene *s, const ArgandJson *j)
{
    Check k = {s, j, ARGAND_JSON_NONE, "$"};
    static const char *const members[] = {"format", "name", "title", "version", "description", "components"};
    if (!is_type(j, 0, ARGAND_JSON_OBJECT)) return scene_fail(s, "$", "Pack object required");
    ArgandResult r = check_members(&k, 0, members, sizeof members / sizeof *members, "");
    char format[24];
    if (!r && (!text_of(j, argand_json_field(j, 0, "format"), format, sizeof format) || !scene_pack_format(format)))
        r = check_fail(&k, ".format", "\"argand.pack.v1\" or \"argand.pack.v2\" required");
    const bool bases = !r && !strcmp(format, "argand.pack.v2");
    if (!r) r = check_name(&k, argand_json_field(j, 0, "name"), ".name", false);
    if (!r) r = check_text(&k, 0, "title", true);
    if (!r) r = check_text(&k, 0, "version", true);
    if (!r) r = check_text(&k, 0, "description", true);
    const uint32_t list = argand_json_field(j, 0, "components");
    if (!r && (!is_type(j, list, ARGAND_JSON_ARRAY) || !argand_json_token(j, list)->count || argand_json_token(j, list)->count > s->options.packs.components)) {
        char message[96];
        snprintf(message, sizeof message, "1 to %u components required", s->options.packs.components);
        r = check_fail(&k, ".components", message);
    }
    size_t index = 0;
    for (uint32_t c = r ? ARGAND_JSON_NONE : argand_json_first(j, list); c != ARGAND_JSON_NONE && !r; c = argand_json_after(j, list, c), index++) {
        snprintf(k.at, sizeof k.at, "$.components[%zu]", index);
        k.component = c;
        r = bases && is_type(j, c, ARGAND_JSON_OBJECT) && argand_json_field(j, c, "base") != ARGAND_JSON_NONE ? check_based(&k, c) : check_component(&k, c);
        char *named = r ? NULL : name_at(s, j, argand_json_field(j, c, "name"));
        if (!r && !named) r = ARGAND_RESULT_ALLOCATION_FAILED;
        else if (!r && component_named(j, named) != c) r = check_fail(&k, ".name", "Another component of the pack has this name");
        name_free(s, named);
    }
    return r;
}

/* ---- resolving: a component made from another, as an ordinary one ---- */

typedef struct PackSource { const char *name; const ArgandJson *j; } PackSource;

typedef enum Outcome { RESOLVED, WAITS, BROKEN, FAILED } Outcome;     /* FAILED: no memory */

typedef struct Resolver {
    ArgandScene *s;
    const PackSource *packs;
    size_t count;
    bool placing;                           /* the request of a place: its words are about the component */
    char why[SCENE_ERROR_BYTES];            /* what it waits for, or why it is broken */
} Resolver;

/* A component resolved: the document and token it is in, and the document to destroy, or NULL where it is the source. */
typedef struct Resolved { const ArgandJson *j; uint32_t c; ArgandJson *owned; } Resolved;

static const ArgandJson *source_of(const Resolver *r, const char *pack)
{
    for (size_t i = 0; i < r->count; i++)
        if (!strcmp(r->packs[i].name, pack)) return r->packs[i].j;
    return NULL;
}

static bool command_within(const ArgandJson *j, uint32_t component, uint32_t command, const char *id);
static bool command_within_tok(const ArgandJson *j, uint32_t component, uint32_t command, const ArgandJson *t, uint32_t tok);

/* A location and what follows it, cut at the end of the room there is: a location is read by a person, and its end may
 * go. Pieces are joined by hand, so that no compiler takes a cut for a mistake. */
static void joined(char *to, size_t room, const char *const pieces[], size_t count)
{
    size_t n = 0;
    for (size_t i = 0; i < count; i++)
        for (const char *p = pieces[i]; p && *p && n + 1 < room; ) to[n++] = *p++;
    to[room ? n : 0] = 0;
}
#define JOINED(to, ...) joined((to), sizeof (to), (const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(const char *))

static Outcome broken(Resolver *r, const char *where, const char *message)
{
    JOINED(r->why, where, ": ", message);
    return BROKEN;
}

static bool plain_object(const ArgandJson *j, uint32_t t)
{
    return t != ARGAND_JSON_NONE && is_type(j, t, ARGAND_JSON_OBJECT) && argand_json_field(j, t, "expression") == ARGAND_JSON_NONE;
}

/* a with b over it: plain objects member by member, a member of b that is null taking a's away, anything else of b
 * whole. Tokens are copied as they are. */
static ArgandResult merge_raw(ArgandScene *s, ArgandJsonWriter *w, const ArgandJson *a, uint32_t at, const ArgandJson *b, uint32_t bt)
{
    if (!plain_object(a, at) || !plain_object(b, bt)) { argand_json_write_raw(w, argand_json_span(b, bt)); return ARGAND_RESULT_OK; }
    argand_json_write_begin(w, '{');
    for (int side = 0; side < 2; side++) {
        const ArgandJson *j = side ? b : a;
        const uint32_t object = side ? bt : at;
        for (uint32_t key = argand_json_first(j, object); key != ARGAND_JSON_NONE; key = argand_json_after(j, object, key)) {
            char *name = decoded(s, j, key);
            if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
            const uint32_t over = side ? ARGAND_JSON_NONE : argand_json_field(b, bt, name);
            const bool taken = side && argand_json_field(a, at, name) != ARGAND_JSON_NONE;
            const uint32_t value = side ? key + 1 : over != ARGAND_JSON_NONE ? over : key + 1;
            if (!taken && !is_type(side || over != ARGAND_JSON_NONE ? b : a, value, ARGAND_JSON_NULL)) {
                argand_json_write_key(w, name);
                if (!side && over != ARGAND_JSON_NONE) {
                    const ArgandResult result = merge_raw(s, w, a, key + 1, b, over);
                    if (result) { argand_heap_free(&s->allocator, name); return result; }
                } else argand_json_write_raw(w, argand_json_span(j, value));
            }
            argand_heap_free(&s->allocator, name);
        }
    }
    argand_json_write_end(w);
    return ARGAND_RESULT_OK;
}

/* The member of the component, or else of the base, whole. */
static void own_or_base(ArgandJsonWriter *w, const char *name, const ArgandJson *j, uint32_t c, const Resolved *b)
{
    uint32_t at = argand_json_field(j, c, name);
    const ArgandJson *from = j;
    if (at == ARGAND_JSON_NONE) { at = argand_json_field(b->j, b->c, name); from = b->j; }
    if (at == ARGAND_JSON_NONE) return;
    argand_json_write_key(w, name);
    argand_json_write_raw(w, argand_json_span(from, at));
}

static bool left_out(const ArgandJson *bj, uint32_t bc, uint32_t command, const ArgandJson *j, uint32_t without)
{
    for (uint32_t at = argand_json_first(j, without); at != ARGAND_JSON_NONE; at = argand_json_after(j, without, at))
        if (argand_json_token(j, at)->type == ARGAND_JSON_STRING && command_within_tok(bj, bc, command, j, at)) return true;
    return false;
}


/* The component c (with a base, b resolved) written out whole, parsed and checked as an ordinary component. */
/* A box's items size its children by their place among them. When a child is left out, its item goes with it, so the
 * children after it keep theirs. Returns the command with those items taken out, parsed, or NULL when none was. */
static ArgandResult without_their_items(ArgandScene *s, const Resolved *b, uint32_t command, const ArgandJson *j, uint32_t without, ArgandJson **out)
{
    *out = NULL;
    const uint32_t items = argand_json_field(b->j, command, "items"), commands = argand_json_field(b->j, b->c, "commands");
    if (!is_type(b->j, items, ARGAND_JSON_ARRAY) || !is_type(j, without, ARGAND_JSON_ARRAY)) return ARGAND_RESULT_OK;
    const uint32_t id = argand_json_field(b->j, command, "id");
    bool gone[256] = {false}, any = false;
    size_t child = 0;
    for (uint32_t cmd = argand_json_first(b->j, commands); cmd != ARGAND_JSON_NONE && child < 256; cmd = argand_json_after(b->j, commands, cmd)) {
        if (!argand_json_equal(b->j, argand_json_field(b->j, cmd, "parent"), b->j, id)) continue;
        const uint32_t part = argand_json_field(b->j, cmd, "id");
        for (uint32_t at = argand_json_first(j, without); at != ARGAND_JSON_NONE && part != ARGAND_JSON_NONE; at = argand_json_after(j, without, at))
            if (argand_json_equal(j, at, b->j, part)) gone[child] = any = true;
        child++;
    }
    if (!any) return ARGAND_RESULT_OK;
    ArgandJsonWriter *w;
    ArgandResult result = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (result) return result;
    argand_json_write_begin(w, '{');
    for (uint32_t key = argand_json_first(b->j, command); key != ARGAND_JSON_NONE && !result; key = argand_json_after(b->j, command, key)) {
        char *name = decoded(s, b->j, key);
        if (!name) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        argand_json_write_key(w, name);
        if (key + 1 == items) {
            argand_json_write_begin(w, '[');
            size_t index = 0;
            for (uint32_t item = argand_json_first(b->j, items); item != ARGAND_JSON_NONE; item = argand_json_after(b->j, items, item), index++)
                if (index >= 256 || !gone[index]) argand_json_write_raw(w, argand_json_span(b->j, item));
            argand_json_write_end(w);
        } else argand_json_write_raw(w, argand_json_span(b->j, key + 1));
        argand_heap_free(&s->allocator, name);
    }
    argand_json_write_end(w);
    if (!result) result = argand_json_writer_status(w);
    if (!result) result = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.packs.document, out, NULL);
    argand_json_writer_destroy(w);
    return result;
}

static Outcome merge_component(Resolver *r, const ArgandJson *j, uint32_t c, const Resolved *b, const char *where, Resolved *out)
{
    ArgandScene *s = r->s;
    char at[SCENE_ERROR_BYTES];
    const uint32_t parts = argand_json_field(j, c, "parts"), without = argand_json_field(j, c, "without"), added = argand_json_field(j, c, "commands");
    const uint32_t base_commands = argand_json_field(b->j, b->c, "commands"), params = argand_json_field(j, c, "params"), base_params = argand_json_field(b->j, b->c, "params");
    for (uint32_t key = argand_json_first(j, parts); key != ARGAND_JSON_NONE; key = argand_json_after(j, parts, key)) {
        if (command_with_id_tok(b->j, b->c, j, key) == ARGAND_JSON_NONE) {
            char *id = name_at(s, j, key);
            JOINED(at, where, ".parts.", id ? id : "?");
            name_free(s, id);
            return broken(r, at, r->placing ? "The component has no part of that id" : "The base has no part of that id");
        }
    }
    size_t index = 0;
    for (uint32_t item = argand_json_first(j, without); item != ARGAND_JSON_NONE; item = argand_json_after(j, without, item), index++) {
        if (command_with_id_tok(b->j, b->c, j, item) == ARGAND_JSON_NONE) {
            char number[24];
            snprintf(number, sizeof number, "%zu", index);
            JOINED(at, where, ".without[", number, "]");
            return broken(r, at, "The base has no part of that id");
        }
    }
    index = 0;
    for (uint32_t cmd = argand_json_first(j, added); cmd != ARGAND_JSON_NONE; cmd = argand_json_after(j, added, cmd), index++) {
        if (command_with_id_tok(b->j, b->c, j, argand_json_field(j, cmd, "id")) != ARGAND_JSON_NONE) {
            char number[24];
            snprintf(number, sizeof number, "%zu", index);
            JOINED(at, where, ".commands[", number, "].id");
            return broken(r, at, "The base has a part of this id: name it under parts");
        }
    }
    for (uint32_t key = argand_json_first(j, params); key != ARGAND_JSON_NONE; key = argand_json_after(j, params, key)) {
        char *name = name_at(s, j, key);
        if (!name) return FAILED;
        const bool new_one = argand_json_field(b->j, base_params, name) == ARGAND_JSON_NONE;
        JOINED(at, where, ".params.", name, ".default");
        name_free(s, name);
        if (new_one && argand_json_field(j, key + 1, "default") == ARGAND_JSON_NONE) return broken(r, at, "A parameter the base does not have needs a default");
    }

    ArgandJsonWriter *w;
    if (argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w)) return FAILED;
    ArgandResult result = ARGAND_RESULT_OK;
    argand_json_write_begin(w, '{');
    static const char *const own[] = {"name", "title", "description"};
    for (size_t m = 0; m < 3; m++) {
        argand_json_write_key(w, own[m]);
        argand_json_write_raw(w, argand_json_span(j, argand_json_field(j, c, own[m])));
    }
    own_or_base(w, "size", j, c, b);
    own_or_base(w, "preview", j, c, b);
    if (params != ARGAND_JSON_NONE || base_params != ARGAND_JSON_NONE) {
        argand_json_write_key(w, "params");
        if (base_params == ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(j, params));
        else if (params == ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(b->j, base_params));
        else result = merge_raw(s, w, b->j, base_params, j, params);
    }
    if (!result && (base_commands != ARGAND_JSON_NONE || added != ARGAND_JSON_NONE)) {
        argand_json_write_key(w, "commands");
        argand_json_write_begin(w, '[');
        for (uint32_t cmd = argand_json_first(b->j, base_commands); cmd != ARGAND_JSON_NONE && !result; cmd = argand_json_after(b->j, base_commands, cmd)) {
            if (left_out(b->j, b->c, cmd, j, without)) continue;
            uint32_t change = ARGAND_JSON_NONE;
            const uint32_t own_id = argand_json_field(b->j, cmd, "id");
            for (uint32_t key = argand_json_first(j, parts); key != ARGAND_JSON_NONE && own_id != ARGAND_JSON_NONE && change == ARGAND_JSON_NONE; key = argand_json_after(j, parts, key))
                if (argand_json_equal(j, key, b->j, own_id)) change = key + 1;
            ArgandJson *fewer = NULL;
            result = without_their_items(s, b, cmd, j, without, &fewer);
            const ArgandJson *from = fewer ? fewer : b->j;
            const uint32_t at = fewer ? 0 : cmd;
            if (result) break;
            if (change == ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(from, at));
            else result = merge_raw(s, w, from, at, j, change);
            argand_json_destroy(fewer);
        }
        for (uint32_t cmd = argand_json_first(j, added); cmd != ARGAND_JSON_NONE; cmd = argand_json_after(j, added, cmd))
            argand_json_write_raw(w, argand_json_span(j, cmd));
        argand_json_write_end(w);
    }
    const uint32_t targets = argand_json_field(j, c, "targets"), base_targets = argand_json_field(b->j, b->c, "targets");
    if (!result && (targets != ARGAND_JSON_NONE || base_targets != ARGAND_JSON_NONE)) {
        argand_json_write_key(w, "targets");
        if (base_targets == ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(j, targets));
        else if (targets == ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(b->j, base_targets));
        else result = merge_raw(s, w, b->j, base_targets, j, targets);
    }
    own_or_base(w, "hidden", j, c, b);
    own_or_base(w, "rules", j, c, b);
    argand_json_write_end(w);
    if (!result) result = argand_json_writer_status(w);
    ArgandJson *made = NULL;
    ArgandJsonError error;
    bool past = false;
    const ArgandResult parsed = result ? ARGAND_RESULT_OK : argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.packs.document, &made, &error);
    if (parsed) {
        past = parsed != ARGAND_RESULT_ALLOCATION_FAILED;
        if (past) JOINED(r->why, where, ": made from its base, it is past the scene's limits for a pack (", error.message, ")");
        result = past ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_ALLOCATION_FAILED;
    }
    argand_json_writer_destroy(w);
    if (result) return past ? BROKEN : FAILED;
    /* What it makes is a component like any other, and is checked as one. */
    char kept[SCENE_ERROR_BYTES];
    memcpy(kept, s->error, sizeof kept);
    s->error[0] = 0;
    Check k = {s, made, 0, ""};
    snprintf(k.at, sizeof k.at, "%s", where);
    const ArgandResult checked = check_component(&k, 0);
    if (checked) {
        snprintf(r->why, sizeof r->why, "%s", s->error);
        memcpy(s->error, kept, sizeof kept);
        argand_json_destroy(made);
        return checked == ARGAND_RESULT_ALLOCATION_FAILED ? FAILED : BROKEN;
    }
    memcpy(s->error, kept, sizeof kept);
    *out = (Resolved){made, 0, made};
    return RESOLVED;
}

/* One component of a chain: where it is, and the names of its pack and itself (on the heap). */
typedef struct Link { const ArgandJson *j; uint32_t c; char *pack, *name; } Link;

/* A chain is as long as it is: it is followed down to a component with no base, then worked out from there upwards,
 * one step at a time, so its length costs memory and not the stack. A component met twice is a cycle. */
static Outcome resolve(Resolver *r, const char *pack, const ArgandJson *j, uint32_t c, const char *where, Resolved *out)
{
    ArgandScene *s = r->s;
    *out = (Resolved){j, c, NULL};
    if (argand_json_field(j, c, "base") == ARGAND_JSON_NONE) return RESOLVED;
    Link *chain = NULL;
    size_t length = 0, room = 0;
    Outcome outcome = RESOLVED;
    char *current = name_part(s, pack, strlen(pack));
    if (!current) return FAILED;
    for (;;) {
        if (length == room) {
            const size_t more = room ? room * 2 : 8;
            Link *grown = (Link *)argand_heap_resize(&s->allocator, chain, more * sizeof *grown);
            if (!grown) { outcome = FAILED; break; }
            chain = grown;
            room = more;
        }
        Link *at = &chain[length++];
        *at = (Link){j, c, current, name_at(s, j, argand_json_field(j, c, "name"))};
        current = NULL;
        if (!at->name) { outcome = FAILED; break; }
        const uint32_t base = argand_json_field(j, c, "base");
        if (base == ARGAND_JSON_NONE) break;
        if (length > s->options.packs.chain) {
            char message[128];
            snprintf(message, sizeof message, "A chain of more than %u components made from one another (the scene's packs.chain)", s->options.packs.chain);
            outcome = broken(r, where, message);
            break;
        }
        const uint32_t named_pack = argand_json_field(j, base, "pack");
        char *base_pack = named_pack == ARGAND_JSON_NONE ? name_part(s, at->pack, strlen(at->pack)) : name_at(s, j, named_pack);
        char *base_name = name_at(s, j, argand_json_field(j, base, "component")), here[SCENE_ERROR_BYTES];
        if (!base_pack || !base_name) { name_free(s, base_pack); name_free(s, base_name); outcome = FAILED; break; }
        if (length == 1) snprintf(here, sizeof here, "%s.base", where);
        else snprintf(here, sizeof here, "%s/%s.base", at->pack, at->name);
        for (size_t i = 0; i < length && outcome == RESOLVED; i++)
            if (!strcmp(chain[i].pack, base_pack) && !strcmp(chain[i].name, base_name)) {
                char names[SCENE_ERROR_BYTES] = "Made from itself: ";
                for (size_t m = i; m < length; m++) {
                    const size_t used = strlen(names);
                    snprintf(names + used, sizeof names - used, "%s/%s -> ", chain[m].pack, chain[m].name);
                }
                const size_t used = strlen(names);
                snprintf(names + used, sizeof names - used, "%s/%s", base_pack, base_name);
                outcome = broken(r, where, names);
            }
        const ArgandJson *bj = outcome == RESOLVED ? source_of(r, base_pack) : NULL;
        const uint32_t bc = bj ? component_named(bj, base_name) : ARGAND_JSON_NONE;
        if (outcome == RESOLVED && !bj) {
            snprintf(r->why, sizeof r->why, "Waits for its base, %s/%s: no pack of that name is registered", base_pack, base_name);
            outcome = WAITS;
        } else if (outcome == RESOLVED && bc == ARGAND_JSON_NONE) {
            char message[SCENE_ERROR_BYTES];
            snprintf(message, sizeof message, "The pack %s has no component %s", base_pack, base_name);
            outcome = broken(r, here, message);
        }
        name_free(s, base_name);
        if (outcome != RESOLVED) { name_free(s, base_pack); break; }
        j = bj;
        c = bc;
        current = base_pack;
    }
    name_free(s, current);
    /* From the component that has no base, up to the one asked for. */
    Resolved done = {chain && outcome == RESOLVED ? chain[length - 1].j : NULL, chain && outcome == RESOLVED ? chain[length - 1].c : 0, NULL};
    for (size_t i = length - 1; outcome == RESOLVED && i-- > 0;) {
        char inside[SCENE_ERROR_BYTES];
        if (i) snprintf(inside, sizeof inside, "%s/%s", chain[i].pack, chain[i].name);
        Resolved next;
        outcome = merge_component(r, chain[i].j, chain[i].c, &done, i ? inside : where, &next);
        argand_json_destroy(done.owned);
        done = outcome == RESOLVED ? next : (Resolved){NULL, 0, NULL};
    }
    for (size_t i = 0; i < length; i++) { name_free(s, chain[i].pack); name_free(s, chain[i].name); }
    argand_heap_free(&s->allocator, chain);
    if (outcome == RESOLVED) *out = done;
    return outcome;
}

static void unresolved_free(ArgandScene *s, SceneUnresolved *list, size_t count)
{
    for (size_t i = 0; i < count; i++) name_free(s, list[i].name);
    argand_heap_free(&s->allocator, list);
}

/* A pack's components with every base resolved. Those that wait or are broken are listed apart. own: it is the pack
 * being registered, and one of its own that is broken refuses it, with the reason in the scene's error. */
static ArgandResult resolve_pack(ArgandScene *s, const PackSource *packs, size_t count, size_t which, bool own,
                                 ArgandJson **json, SceneUnresolved **unresolved, size_t *unresolved_count)
{
    const ArgandJson *j = packs[which].j;
    const uint32_t list = argand_json_field(j, 0, "components");
    *json = NULL;
    *unresolved = NULL;
    *unresolved_count = 0;
    bool any = false;
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE && !any; c = argand_json_after(j, list, c)) any = argand_json_field(j, c, "base") != ARGAND_JSON_NONE;
    if (!any) { *json = (ArgandJson *)j; return ARGAND_RESULT_OK; }     /* the source itself: nothing to work out */
    Resolver *r = (Resolver *)argand_heap_alloc(&s->allocator, sizeof *r);
    ArgandJsonWriter *w = NULL;
    if (!r || argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w)) { argand_heap_free(&s->allocator, r); return ARGAND_RESULT_ALLOCATION_FAILED; }
    ArgandResult result = ARGAND_RESULT_OK;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "format"); argand_json_write_text(w, "argand.pack.v1");
    static const char *const members[] = {"name", "title", "version", "description"};
    for (size_t m = 0; m < 4; m++) { argand_json_write_key(w, members[m]); argand_json_write_raw(w, argand_json_span(j, argand_json_field(j, 0, members[m]))); }
    argand_json_write_key(w, "components");
    argand_json_write_begin(w, '[');
    size_t index = 0;
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE && !result; c = argand_json_after(j, list, c), index++) {
        char where[SCENE_ERROR_BYTES];
        if (own) snprintf(where, sizeof where, "$.components[%zu]", index);
        else snprintf(where, sizeof where, "%s", packs[which].name);
        *r = (Resolver){.s = s, .packs = packs, .count = count};
        Resolved done;
        const Outcome outcome = resolve(r, packs[which].name, j, c, where, &done);
        if (outcome == FAILED) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        if (outcome == RESOLVED) {
            argand_json_write_raw(w, argand_json_span(done.j, done.c));
            argand_json_destroy(done.owned);
            continue;
        }
        if (own && outcome == BROKEN) {
            s->error[0] = 0;
            const char *colon = strstr(r->why, ": ");
            char at[SCENE_ERROR_BYTES];
            snprintf(at, sizeof at, "%.*s", colon ? (int)(colon - r->why) : 0, r->why);
            result = scene_fail(s, at, colon ? colon + 2 : r->why);
            break;
        }
        SceneUnresolved *grown = (SceneUnresolved *)argand_heap_resize(&s->allocator, *unresolved, (*unresolved_count + 1) * sizeof *grown);
        if (!grown) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        *unresolved = grown;
        SceneUnresolved *u = &grown[*unresolved_count];
        u->name = name_at(s, j, argand_json_field(j, c, "name"));
        if (!u->name) { result = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        ++*unresolved_count;
        snprintf(u->why, sizeof u->why, "%s", r->why);
        u->waits = outcome == WAITS;
    }
    argand_json_write_end(w);
    argand_json_write_end(w);
    if (!result) result = argand_json_writer_status(w);
    ArgandJsonError error;
    const ArgandResult parsed = result ? ARGAND_RESULT_OK : argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.packs.document, json, &error);
    if (parsed)
        result = parsed == ARGAND_RESULT_ALLOCATION_FAILED ? ARGAND_RESULT_ALLOCATION_FAILED :
                 scene_fail(s, packs[which].name, "With its bases worked out, the pack is past the scene's limits for a pack");
    argand_json_writer_destroy(w);
    argand_heap_free(&s->allocator, r);
    if (result) {
        unresolved_free(s, *unresolved, *unresolved_count);
        *unresolved = NULL;
        *unresolved_count = 0;
        *json = NULL;
    }
    return result;
}

/* ---- the registry ---- */

static ScenePack *find_pack(const ArgandScene *s, const char *name)
{
    for (size_t i = 0; i < s->pack_count; i++)
        if (!strcmp(s->packs[i].name, name)) return &s->packs[i];
    return NULL;
}

static void pack_release(ArgandScene *s, ScenePack *p)
{
    if (p->json != p->source) argand_json_destroy(p->json);
    argand_json_destroy(p->source);
    unresolved_free(s, p->unresolved, p->unresolved_count);
    argand_heap_free(&s->allocator, p->name);
}

/* The registry as it would be with source registered as name (NULL: without the pack of that name), every pack resolved
 * again, and kept only if all of it worked. The source becomes the registry's. */
static ArgandResult registry_change(ArgandScene *scene, const char *name, ArgandJson *source)
{
    const size_t old = scene->pack_count;
    ScenePack *had = find_pack(scene, name);
    const size_t count = source ? old + !had : old - !!had;
    PackSource *packs = (PackSource *)argand_heap_alloc(&scene->allocator, (count + 1) * sizeof *packs);
    ScenePack *next = (ScenePack *)argand_heap_alloc(&scene->allocator, (count + 1) * sizeof *next);
    if (!packs || !next) { argand_heap_free(&scene->allocator, packs); argand_heap_free(&scene->allocator, next); return ARGAND_RESULT_ALLOCATION_FAILED; }
    size_t n = 0;
    for (size_t i = 0; i < old; i++) {
        if (&scene->packs[i] == had && !source) continue;
        next[n] = scene->packs[i];
        if (&scene->packs[i] == had) next[n].source = source;
        packs[n] = (PackSource){next[n].name, next[n].source};
        n++;
    }
    char *named = NULL;
    if (source && !had) {
        named = argand_heap_strndup(&scene->allocator, name, strlen(name));
        next[n] = (ScenePack){named, source, NULL, NULL, 0};
        packs[n] = (PackSource){named, source};
        n++;
    }
    ArgandResult result = named || !source || had ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    size_t made = 0;                    /* packs resolved so far; a failed one leaves nothing behind */
    while (!result && made < n) {
        const bool own = source && !strcmp(next[made].name, name);
        result = resolve_pack(scene, packs, n, made, own, &next[made].json, &next[made].unresolved, &next[made].unresolved_count);
        if (!result) made++;
    }
    if (result) {
        for (size_t i = 0; i < made; i++) {
            if (next[i].json != next[i].source) argand_json_destroy(next[i].json);
            unresolved_free(scene, next[i].unresolved, next[i].unresolved_count);
        }
        argand_heap_free(&scene->allocator, named);
        argand_heap_free(&scene->allocator, packs);
        argand_heap_free(&scene->allocator, next);
        return result;
    }
    /* All of it worked: what was there goes. */
    for (size_t i = 0; i < old; i++) {
        ScenePack *p = &scene->packs[i];
        if (p->json != p->source) argand_json_destroy(p->json);
        unresolved_free(scene, p->unresolved, p->unresolved_count);
        if (p == had) {
            argand_json_destroy(p->source);
            if (!source) argand_heap_free(&scene->allocator, p->name);
        }
    }
    argand_heap_free(&scene->allocator, scene->packs);
    argand_heap_free(&scene->allocator, packs);
    scene->packs = next;
    scene->pack_count = n;
    scene->pack_capacity = count + 1;
    return ARGAND_RESULT_OK;
}

static ArgandResult register_document(ArgandScene *scene, ArgandByteView json);

ArgandResult argand_scene_register_pack(ArgandScene *scene, ArgandByteView json)
{
    if (!scene || (!json.data && json.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    return register_document(scene, json);
}

/* A pack's document, read, checked and taken into the registry. */
static ArgandResult register_document(ArgandScene *scene, ArgandByteView json)
{
    ArgandJson *j;
    ArgandJsonError error;
    if (argand_json_parse(argand_allocator_arg(&scene->allocator), json, &scene->options.packs.document, &j, &error)) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        return scene_fail(scene, "$", message);
    }
    ArgandResult r = check_pack(scene, j);
    char *name = r ? NULL : name_at(scene, j, argand_json_field(j, 0, "name"));
    if (!r && !name) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) r = registry_change(scene, name, j);
    name_free(scene, name);
    if (r) argand_json_destroy(j);
    return r;
}

/* The pack named, as it would be with components[skip] left out or, with added, replaced by it; added comes last when
 * skip is NONE. */
static ArgandResult pack_document(ArgandScene *scene, const ScenePack *p, const char *name, uint32_t skip, const ArgandJson *added, uint32_t added_at,
                                  ArgandJsonWriter *w)
{
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "format");
    argand_json_write_text(w, "argand.pack.v2");
    static const char *const members[] = {"name", "title", "version", "description"};
    for (size_t m = 0; m < 4; m++) {
        argand_json_write_key(w, members[m]);
        if (p) argand_json_write_raw(w, argand_json_span(p->source, argand_json_field(p->source, 0, members[m])));
        else if (m == 0 || m == 1) argand_json_write_text(w, name);
        else argand_json_write_text(w, m == 2 ? "1" : "Components put together with argand_scene_pack_put.");
    }
    argand_json_write_key(w, "components");
    argand_json_write_begin(w, '[');
    const uint32_t list = p ? argand_json_field(p->source, 0, "components") : ARGAND_JSON_NONE;
    for (uint32_t c = p ? argand_json_first(p->source, list) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(p->source, list, c)) {
        if (c != skip) argand_json_write_raw(w, argand_json_span(p->source, c));
        else if (added) argand_json_write_raw(w, argand_json_span(added, added_at));     /* in its place */
    }
    if (added && skip == ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(added, added_at));
    argand_json_write_end(w);
    argand_json_write_end(w);
    (void)scene;
    return argand_json_writer_status(w);
}

ArgandResult argand_scene_pack_put(ArgandScene *scene, const char *pack, ArgandByteView component)
{
    if (!scene || !pack || (!component.data && component.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    ArgandJson *c;
    ArgandJsonError error;
    if (argand_json_parse(argand_allocator_arg(&scene->allocator), component, &scene->options.packs.document, &c, &error)) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        return scene_fail(scene, "$", message);
    }
    char *name = is_type(c, 0, ARGAND_JSON_OBJECT) ? name_at(scene, c, argand_json_field(c, 0, "name")) : NULL;
    ArgandResult r = name ? ARGAND_RESULT_OK : scene_fail(scene, "$.name", "A component object with its name required");
    const ScenePack *p = find_pack(scene, pack);
    ArgandJsonWriter *w = NULL;
    if (!r) r = argand_json_writer_create(argand_allocator_arg(&scene->allocator), 0, &w);
    if (!r) r = pack_document(scene, p, pack, p ? component_named(p->source, name) : ARGAND_JSON_NONE, c, 0, w);
    if (!r) r = register_document(scene, argand_json_writer_view(w));
    argand_json_writer_destroy(w);
    name_free(scene, name);
    argand_json_destroy(c);
    return r;
}

ArgandResult argand_scene_pack_remove(ArgandScene *scene, const char *pack, const char *component)
{
    if (!scene || !pack || !component) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    const ScenePack *p = find_pack(scene, pack);
    if (!p) return scene_fail(scene, "pack", "No pack of that name is registered");
    const uint32_t c = component_named(p->source, component);
    if (c == ARGAND_JSON_NONE) return scene_fail(scene, "component", "The pack has no component of that name");
    if (argand_json_token(p->source, argand_json_field(p->source, 0, "components"))->count == 1) return registry_change(scene, pack, NULL);
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&scene->allocator), 0, &w);
    if (!r) r = pack_document(scene, p, pack, c, NULL, 0, w);
    if (!r) r = register_document(scene, argand_json_writer_view(w));
    argand_json_writer_destroy(w);
    return r;
}

ArgandResult argand_scene_pack_write(ArgandScene *scene, const char *pack, ArgandJsonWriter *out)
{
    if (!scene || !pack || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    const ScenePack *p = find_pack(scene, pack);
    if (!p) return scene_fail(scene, "pack", "No pack of that name is registered");
    argand_json_writer_reset(out);
    argand_json_write_raw(out, argand_json_span(p->source, 0));
    return argand_json_writer_status(out);
}

ArgandResult argand_scene_unregister_pack(ArgandScene *scene, const char *name)
{
    if (!scene || !name) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    if (!find_pack(scene, name)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return registry_change(scene, name, NULL);
}

void scene_packs_free(ArgandScene *scene)
{
    for (size_t i = 0; i < scene->pack_count; i++) pack_release(scene, &scene->packs[i]);
    argand_heap_free(&scene->allocator, scene->packs);
    scene->packs = NULL;
    scene->pack_count = scene->pack_capacity = 0;
}

/* "base": "pack/component", for a component that is made from another. */
static void write_base(ArgandScene *s, const ScenePack *p, const ArgandJson *j, uint32_t c, ArgandJsonWriter *w)
{
    const uint32_t list = argand_json_field(p->source, 0, "components"), name = argand_json_field(j, c, "name");
    uint32_t source = ARGAND_JSON_NONE;
    for (uint32_t at = argand_json_first(p->source, list); at != ARGAND_JSON_NONE && source == ARGAND_JSON_NONE; at = argand_json_after(p->source, list, at))
        if (argand_json_equal(p->source, argand_json_field(p->source, at, "name"), j, name)) source = at;
    const uint32_t base = argand_json_field(p->source, source, "base");
    if (base == ARGAND_JSON_NONE) return;
    const uint32_t named_pack = argand_json_field(p->source, base, "pack");
    char *base_pack = named_pack == ARGAND_JSON_NONE ? name_part(s, p->name, strlen(p->name)) : name_at(s, p->source, named_pack);
    char *base_name = name_at(s, p->source, argand_json_field(p->source, base, "component"));
    const size_t room = base_pack && base_name ? strlen(base_pack) + strlen(base_name) + 2 : 0;
    char *text = room ? (char *)argand_heap_alloc(&s->allocator, room) : NULL;
    if (text) {
        snprintf(text, room, "%s/%s", base_pack, base_name);
        argand_json_write_key(w, "base");
        argand_json_write_text(w, text);
    }
    name_free(s, text);
    name_free(s, base_pack);
    name_free(s, base_name);
}

/* help: what each pack holds, for a host that browses them. */
void scene_write_packs(const ArgandScene *scene, ArgandJsonWriter *w)
{
    if (!scene->pack_count) return;
    argand_json_write_key(w, "packs");
    argand_json_write_begin(w, '[');
    for (size_t i = 0; i < scene->pack_count; i++) {
        const ArgandJson *j = scene->packs[i].json;
        argand_json_write_begin(w, '{');
        static const char *const pack_members[] = {"name", "title", "version", "description"};
        for (size_t m = 0; m < 4; m++) {
            argand_json_write_key(w, pack_members[m]);
            argand_json_write_raw(w, argand_json_span(j, argand_json_field(j, 0, pack_members[m])));
        }
        argand_json_write_key(w, "components");
        argand_json_write_begin(w, '[');
        const uint32_t list = argand_json_field(j, 0, "components");
        for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c)) {
            argand_json_write_begin(w, '{');
            static const char *const members[] = {"name", "title", "description", "size", "params", "preview"};
            for (size_t m = 0; m < sizeof members / sizeof *members; m++) {
                const uint32_t at = argand_json_field(j, c, members[m]);
                if (at == ARGAND_JSON_NONE) continue;
                argand_json_write_key(w, members[m]);
                argand_json_write_raw(w, argand_json_span(j, at));
            }
            argand_json_write_key(w, "standalone");
            argand_json_write_bool(w, argand_json_field(j, c, "commands") != ARGAND_JSON_NONE);
            argand_json_write_key(w, "targets");
            argand_json_write_begin(w, '[');
            const uint32_t targets = argand_json_field(j, c, "targets");
            for (uint32_t key = argand_json_first(j, targets); key != ARGAND_JSON_NONE; key = argand_json_after(j, targets, key))
                argand_json_write_raw(w, argand_json_span(j, key));
            argand_json_write_end(w);
            const uint32_t rules = argand_json_field(j, c, "rules");
            argand_json_write_key(w, "rules");
            argand_json_write_integer(w, rules == ARGAND_JSON_NONE ? 0 : (int64_t)argand_json_token(j, rules)->count);
            write_base((ArgandScene *)scene, &scene->packs[i], j, c, w);
            argand_json_write_end(w);
        }
        /* Those made from a base that is not there, or no longer fits. */
        for (size_t u = 0; u < scene->packs[i].unresolved_count; u++) {
            const SceneUnresolved *un = &scene->packs[i].unresolved[u];
            const ArgandJson *sj = scene->packs[i].source;
            const uint32_t c = component_named(sj, un->name);
            argand_json_write_begin(w, '{');
            static const char *const members[] = {"name", "title", "description"};
            for (size_t m = 0; m < 3; m++) { argand_json_write_key(w, members[m]); argand_json_write_raw(w, argand_json_span(sj, argand_json_field(sj, c, members[m]))); }
            write_base((ArgandScene *)scene, &scene->packs[i], sj, c, w);
            argand_json_write_key(w, un->waits ? "waits" : "broken");
            argand_json_write_text(w, un->why);
            argand_json_write_end(w);
        }
        argand_json_write_end(w);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
}

/* ---- expansion ---- */

typedef struct Expansion {
    ArgandScene *s;
    const ArgandJson *j;        /* the pack */
    uint32_t component;
    const ArgandJson *request;  /* where the given parameters are, or NULL */
    uint32_t params;            /* the given parameters (an object), or NONE */
    const char *id;             /* what $id becomes */
    ArgandRgba roles[ARGAND_PAGE_ROLES];
    ArgandJson *owned;          /* the component with the request's parts, which x->j is; NULL without parts */
} Expansion;

static ArgandResult write_value(Expansion *x, ArgandJsonWriter *w, const ArgandJson *j, uint32_t token);

static ArgandResult write_key_of(Expansion *x, ArgandJsonWriter *w, const ArgandJson *j, uint32_t key)
{
    char *name = decoded(x->s, j, key);
    if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
    argand_json_write_key(w, name);
    argand_heap_free(&x->s->allocator, name);
    return ARGAND_RESULT_OK;
}

/* A string with its token replaced. */
static ArgandResult write_string(Expansion *x, ArgandJsonWriter *w, const ArgandJson *j, uint32_t token)
{
    char *text = decoded(x->s, j, token);
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    const Token t = token_of(x->s, text);
    ArgandResult r = ARGAND_RESULT_OK;
    switch (t.kind) {
    case TOKEN_NONE: argand_json_write_raw(w, argand_json_span(j, token)); break;
    case TOKEN_DOLLAR: argand_json_write_text(w, t.rest); break;
    case TOKEN_ID: {
        const size_t room = strlen(x->id) + strlen(t.rest) + 1;
        char *id = (char *)argand_heap_alloc(&x->s->allocator, room);
        if (!id) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        snprintf(id, room, "%s%s", x->id, t.rest);
        argand_json_write_text(w, id);
        name_free(x->s, id);
        break;
    }
    case TOKEN_ROLE: {
        const ArgandRgba c = x->roles[t.role];
        char hex[12];
        if (t.alpha >= 0) snprintf(hex, sizeof hex, "#%02x%02x%02x%02x", c.red, c.green, c.blue, (unsigned)(uint8_t)t.alpha);
        else snprintf(hex, sizeof hex, "#%02x%02x%02x", c.red, c.green, c.blue);
        argand_json_write_text(w, hex);
        break;
    }
    case TOKEN_PARAM: {
        char *name = name_part(x->s, t.param, t.param_length);
        if (!name) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        const uint32_t given = x->request ? argand_json_field(x->request, x->params, name) : ARGAND_JSON_NONE;
        if (given != ARGAND_JSON_NONE) argand_json_write_raw(w, argand_json_span(x->request, given));
        else {
            const uint32_t declared = argand_json_field(x->j, argand_json_field(x->j, x->component, "params"), name);
            argand_json_write_raw(w, argand_json_span(x->j, argand_json_field(x->j, declared, "default")));
        }
        name_free(x->s, name);
        break;
    }
    case TOKEN_BAD: r = ARGAND_RESULT_INVALID_ARGUMENT; break;
    }
    argand_heap_free(&x->s->allocator, text);
    return r;
}

static ArgandResult write_value(Expansion *x, ArgandJsonWriter *w, const ArgandJson *j, uint32_t token)
{
    const ArgandJsonToken *t = argand_json_token(j, token);
    if (t->type == ARGAND_JSON_STRING) return write_string(x, w, j, token);
    if (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) { argand_json_write_raw(w, argand_json_span(j, token)); return ARGAND_RESULT_OK; }
    argand_json_write_begin(w, t->type == ARGAND_JSON_OBJECT ? '{' : '[');
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t c = argand_json_first(j, token); c != ARGAND_JSON_NONE && !r; c = argand_json_after(j, token, c)) {
        if (t->type == ARGAND_JSON_OBJECT) {
            r = write_key_of(x, w, j, c);
            if (!r) r = write_value(x, w, j, c + 1);
        } else r = write_value(x, w, j, c);
    }
    argand_json_write_end(w);
    return r;
}

/* An authored value with the component's merged over it: objects member by
 * member, anything else replaced. An expression ({"expression": E}) is a
 * value, not an object of members: it replaces, and is replaced, whole. */
static ArgandResult write_merged(Expansion *x, ArgandJsonWriter *w, const ArgandJson *a, uint32_t at, const ArgandJson *b, uint32_t bt)
{
    if (at == ARGAND_JSON_NONE || !is_type(a, at, ARGAND_JSON_OBJECT) || !is_type(b, bt, ARGAND_JSON_OBJECT) ||
        argand_json_field(a, at, "expression") != ARGAND_JSON_NONE || argand_json_field(b, bt, "expression") != ARGAND_JSON_NONE)
        return write_value(x, w, b, bt);
    argand_json_write_begin(w, '{');
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t key = argand_json_first(a, at); key != ARGAND_JSON_NONE && !r; key = argand_json_after(a, at, key)) {
        char *name = decoded(x->s, a, key);
        if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
        const uint32_t over = argand_json_field(b, bt, name);
        argand_json_write_key(w, name);
        argand_heap_free(&x->s->allocator, name);
        if (over != ARGAND_JSON_NONE) r = write_merged(x, w, a, key + 1, b, over);
        else argand_json_write_raw(w, argand_json_span(a, key + 1));
    }
    for (uint32_t key = argand_json_first(b, bt); key != ARGAND_JSON_NONE && !r; key = argand_json_after(b, bt, key)) {
        char *name = decoded(x->s, b, key);
        if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
        const bool authored = argand_json_field(a, at, name) != ARGAND_JSON_NONE;
        argand_heap_free(&x->s->allocator, name);
        if (authored) continue;
        r = write_key_of(x, w, b, key);
        if (!r) r = write_value(x, w, b, key + 1);
    }
    argand_json_write_end(w);
    return r;
}

/* base (an object of the template, or NONE) with the member at a dotted path set to what write_leaf writes. */
typedef ArgandResult (*LeafWriter)(Expansion *x, ArgandJsonWriter *w, void *user);
static ArgandResult write_at_path(Expansion *x, ArgandJsonWriter *w, uint32_t base, const char *path, LeafWriter leaf, void *user)
{
    const char *dot = strchr(path, '.');
    if (!dot) return leaf(x, w, user);
    const char *rest = dot + 1;
    const char *next = strchr(rest, '.');
    char member[128];
    snprintf(member, sizeof member, "%.*s", (int)(next ? next - rest : (ptrdiff_t)strlen(rest)), rest);
    const bool object = base != ARGAND_JSON_NONE && is_type(x->j, base, ARGAND_JSON_OBJECT);
    argand_json_write_begin(w, '{');
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t key = object ? argand_json_first(x->j, base) : ARGAND_JSON_NONE; key != ARGAND_JSON_NONE && !r; key = argand_json_after(x->j, base, key)) {
        if (argand_json_string_equal(x->j, key, member)) continue;
        r = write_key_of(x, w, x->j, key);
        if (!r) r = write_value(x, w, x->j, key + 1);
    }
    argand_json_write_key(w, member);
    if (!r) r = write_at_path(x, w, object ? argand_json_field(x->j, base, member) : ARGAND_JSON_NONE, rest, leaf, user);
    argand_json_write_end(w);
    return r;
}

static bool palette_roles(const char *name, ArgandRgba roles[ARGAND_PAGE_ROLES])
{
    size_t index;
    ArgandPagePalette p;
    if (argand_page_palette_find(name, &index) || argand_page_palette_get(index, &p)) return false;
    memcpy(roles, p.roles, sizeof p.roles);
    return true;
}

/* Whether the command (of the component) is hidden: listed, or inside a listed part. */
static bool command_hidden(const ArgandJson *j, uint32_t component, uint32_t command)
{
    const uint32_t hidden = argand_json_field(j, component, "hidden"), most = commands_of(j, component);
    for (uint32_t depth = 0; command != ARGAND_JSON_NONE && depth <= most; depth++) {
        const uint32_t id = argand_json_field(j, command, "id");
        for (uint32_t h = argand_json_first(j, hidden); h != ARGAND_JSON_NONE && id != ARGAND_JSON_NONE; h = argand_json_after(j, hidden, h))
            if (argand_json_equal(j, h, j, id)) return true;
        command = command_with_id_tok(j, component, j, argand_json_field(j, command, "parent"));
    }
    return false;
}

/* Whether a command lies inside (or is) the part with this id. */
static bool command_within(const ArgandJson *j, uint32_t component, uint32_t command, const char *id)
{
    const uint32_t most = commands_of(j, component);
    for (uint32_t depth = 0; command != ARGAND_JSON_NONE && depth <= most; depth++) {
        if (argand_json_string_equal(j, argand_json_field(j, command, "id"), id)) return true;
        command = command_with_id_tok(j, component, j, argand_json_field(j, command, "parent"));
    }
    return false;
}

/* The same with the part named by a string token of document t. */
static bool command_within_tok(const ArgandJson *j, uint32_t component, uint32_t command, const ArgandJson *t, uint32_t tok)
{
    const uint32_t most = commands_of(j, component);
    for (uint32_t depth = 0; command != ARGAND_JSON_NONE && depth <= most; depth++) {
        const uint32_t id = argand_json_field(j, command, "id");
        if (id != ARGAND_JSON_NONE && argand_json_equal(j, id, t, tok)) return true;
        command = command_with_id_tok(j, component, j, argand_json_field(j, command, "parent"));
    }
    return false;
}

/* One command with its tokens replaced; the root takes parent when one is given. */
static ArgandResult write_command(Expansion *x, ArgandJsonWriter *w, uint32_t command, const char *parent)
{
    const bool root = argand_json_string_equal(x->j, argand_json_field(x->j, command, "id"), "$id");
    if (!root || !parent) return write_value(x, w, x->j, command);
    argand_json_write_begin(w, '{');
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t key = argand_json_first(x->j, command); key != ARGAND_JSON_NONE && !r; key = argand_json_after(x->j, command, key)) {
        r = write_key_of(x, w, x->j, key);
        if (!r) r = write_value(x, w, x->j, key + 1);
    }
    argand_json_write_key(w, "parent");
    argand_json_write_text(w, parent);
    argand_json_write_end(w);
    return r;
}

/* The component with the request's parts over it: the last step of its chain, resolved as every step is. */
static ArgandResult with_parts(ArgandScene *s, Expansion *x, const char *pack, const char *component, const ArgandJson *request, uint32_t parts, const char *at)
{
    char where[SCENE_ERROR_BYTES];
    snprintf(where, sizeof where, "%s.parts", at);
    if (!is_type(request, parts, ARGAND_JSON_OBJECT)) return scene_fail(s, where, "An object of part ids required");
    for (uint32_t key = argand_json_first(request, parts); key != ARGAND_JSON_NONE; key = argand_json_after(request, parts, key)) {
        char *id = name_at(s, request, key);
        const bool part = part_id(id);
        snprintf(where, sizeof where, "%s.parts.%.200s", at, id ? id : "?");
        name_free(s, id);
        if (!part) return scene_fail(s, where, "A part id ($id or $id-...) required");
        if (!is_type(request, key + 1, ARGAND_JSON_OBJECT)) return scene_fail(s, where, "The fields that differ, as an object, required");
        if (argand_json_field(request, key + 1, "op") != ARGAND_JSON_NONE || argand_json_field(request, key + 1, "id") != ARGAND_JSON_NONE ||
            argand_json_field(request, key + 1, "parent") != ARGAND_JSON_NONE)
            return scene_fail(s, where, "A part keeps its op, its id and its place");
    }
    /* As a component of the same pack that names the one asked for as its base. */
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (r) return r;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "name"); argand_json_write_text(w, component);
    argand_json_write_key(w, "title"); argand_json_write_text(w, component);
    argand_json_write_key(w, "description"); argand_json_write_text(w, component);
    argand_json_write_key(w, "base");
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "pack"); argand_json_write_text(w, pack);
    argand_json_write_key(w, "component"); argand_json_write_text(w, component);
    argand_json_write_end(w);
    argand_json_write_key(w, "parts"); argand_json_write_raw(w, argand_json_span(request, parts));
    argand_json_write_end(w);
    ArgandJson *asked = NULL;
    r = argand_json_writer_status(w);
    if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.packs.document, &asked, NULL);
    argand_json_writer_destroy(w);
    if (r) return r == ARGAND_RESULT_ALLOCATION_FAILED ? r : scene_fail(s, at, "The request is past the scene's limits for a pack");
    PackSource *packs = (PackSource *)argand_heap_alloc(&s->allocator, (s->pack_count + 1) * sizeof *packs);
    Resolver *resolver = (Resolver *)argand_heap_alloc(&s->allocator, sizeof *resolver);
    if (!packs || !resolver) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; !r && i < s->pack_count; i++) packs[i] = (PackSource){s->packs[i].name, s->packs[i].source};
    if (!r) {
        /* A step of its own: the chain below it keeps the scene's limit. */
        *resolver = (Resolver){.s = s, .packs = packs, .count = s->pack_count, .placing = true};
        Resolved done;
        const uint32_t chain = s->options.packs.chain;
        s->options.packs.chain = chain + 1 > chain ? chain + 1 : chain;
        /* Under no pack's name: the request is no component of the chain, and cannot be met again along it. */
        const Outcome outcome = resolve(resolver, "", asked, 0, at, &done);
        s->options.packs.chain = chain;
        if (outcome == FAILED) r = ARGAND_RESULT_ALLOCATION_FAILED;
        else if (outcome != RESOLVED) {
            const char *colon = strstr(resolver->why, ": ");
            snprintf(where, sizeof where, "%.*s", colon ? (int)(colon - resolver->why) : 0, resolver->why);
            r = scene_fail(s, colon ? where : at, colon ? colon + 2 : resolver->why);
        } else {
            x->owned = done.owned;
            x->j = done.j;
            x->component = done.c;
        }
    }
    argand_heap_free(&s->allocator, resolver);
    argand_heap_free(&s->allocator, packs);
    argand_json_destroy(asked);
    return r;
}

/* What a request names: the pack, the component and the expansion to make. */
static ArgandResult expansion_begin(ArgandScene *s, Expansion *x, const char *pack, const char *component, const char *palette,
                                    const ArgandJson *request, uint32_t params, uint32_t parts, const char *id, const char *at)
{
    char where[SCENE_ERROR_BYTES];
    *x = (Expansion){s, NULL, ARGAND_JSON_NONE, request, params, id, {{0}}, NULL};
    const ScenePack *p = find_pack(s, pack);
    snprintf(where, sizeof where, "%s.pack", at);
    if (!p) return scene_fail(s, where, "No pack of that name is registered");
    x->j = p->json;
    x->component = component_named(p->json, component);
    snprintf(where, sizeof where, "%s.component", at);
    for (size_t u = 0; x->component == ARGAND_JSON_NONE && u < p->unresolved_count; u++)
        if (!strcmp(p->unresolved[u].name, component)) return scene_fail(s, where, p->unresolved[u].why);
    if (x->component == ARGAND_JSON_NONE) return scene_fail(s, where, "The pack has no component of that name");
    if (parts != ARGAND_JSON_NONE) {
        const ArgandResult r = with_parts(s, x, pack, component, request, parts, at);
        if (r) return r;
    }
    snprintf(where, sizeof where, "%s.palette", at);
    if (!palette_roles(palette && palette[0] ? palette : "velvet", x->roles)) return scene_fail(s, where, "Unknown page palette");
    if (params != ARGAND_JSON_NONE) {
        snprintf(where, sizeof where, "%s.params", at);
        if (!is_type(request, params, ARGAND_JSON_OBJECT)) return scene_fail(s, where, "Object required");
        const uint32_t declared = argand_json_field(x->j, x->component, "params");
        for (uint32_t key = argand_json_first(request, params); key != ARGAND_JSON_NONE; key = argand_json_after(request, params, key)) {
            char *name = name_at(s, request, key);
            const bool known = name && argand_json_field(x->j, declared, name) != ARGAND_JSON_NONE;
            snprintf(where, sizeof where, "%s.params.%s", at, name ? name : "?");
            name_free(s, name);
            if (!known) return scene_fail(s, where, "The component has no such parameter");
        }
    }
    return ARGAND_RESULT_OK;
}

/* ---- expand: what place would run, without running it ---- */

static ArgandResult write_rule(Expansion *x, ArgandJsonWriter *w, uint32_t rule)
{
    argand_json_write_begin(w, '{');
    ArgandResult r = ARGAND_RESULT_OK;
    static const char *const ends[] = {"source", "target"};
    for (int e = 0; e < 2; e++)
        if (argand_json_field(x->j, rule, ends[e]) == ARGAND_JSON_NONE) { argand_json_write_key(w, ends[e]); argand_json_write_text(w, x->id); }
    for (uint32_t key = argand_json_first(x->j, rule); key != ARGAND_JSON_NONE && !r; key = argand_json_after(x->j, rule, key)) {
        r = write_key_of(x, w, x->j, key);
        if (!r) r = write_value(x, w, x->j, key + 1);
    }
    argand_json_write_end(w);
    return r;
}

/* Whether the fields object sets the value at path (dotted): a value on the way that is not a plain object sets all
 * below it. */
static bool sets(const ArgandJson *j, uint32_t fields, const char *path)
{
    char rest[256];
    snprintf(rest, sizeof rest, "%s", path);
    uint32_t at = fields;
    for (char *part = rest; part;) {
        char *dot = strchr(part, '.');
        if (dot) *dot = 0;
        at = plain_object(j, at) ? argand_json_field(j, at, part) : ARGAND_JSON_NONE;
        if (at == ARGAND_JSON_NONE || is_type(j, at, ARGAND_JSON_NULL)) return false;
        if (!dot || !plain_object(j, at)) return true;
        part = dot + 1;
    }
    return false;
}

/* One level of the chain, from the request down: who it is, its parts, and the commands it adds or has. */
typedef struct Level { char *label; const ArgandJson *j; uint32_t parts, commands; } Level;   /* label on the heap */

/* Each leaf of the fields of a part, with the level that set it. */
static void write_leaves(ArgandScene *s, ArgandJsonWriter *w, const ArgandJson *j, uint32_t value, char *path, size_t used, size_t room,
                         const Level *levels, size_t count, const char *id)
{
    if (used && !(plain_object(j, value) && argand_json_token(j, value)->count)) {
        for (size_t l = 0; l < count; l++) {
            const bool here = (levels[l].parts != ARGAND_JSON_NONE && sets(levels[l].j, argand_json_field(levels[l].j, levels[l].parts, id), path)) ||
                              command_with_id_in(levels[l].j, levels[l].commands, id) != ARGAND_JSON_NONE;
            if (!here) continue;
            argand_json_write_key(w, path);
            argand_json_write_text(w, levels[l].label);
            break;
        }
        return;
    }
    for (uint32_t key = argand_json_first(j, value); key != ARGAND_JSON_NONE; key = argand_json_after(j, value, key)) {
        char *name = decoded(s, j, key);
        if (!name) return;
        if (!used && (!strcmp(name, "op") || !strcmp(name, "id") || !strcmp(name, "parent"))) { argand_heap_free(&s->allocator, name); continue; }
        const int n = snprintf(path + used, room - used, "%s%s", used ? "." : "", name);
        argand_heap_free(&s->allocator, name);
        if (n > 0 && used + (size_t)n < room) write_leaves(s, w, j, key + 1, path, used + (size_t)n, room, levels, count, id);
        path[used] = 0;
    }
}

/* "origins": for each part, for each field it has, who set it: "here" (the request), or the pack/component of the
 * level of the chain that did. */
static ArgandResult write_origins(Expansion *x, ArgandJsonWriter *w, const char *pack, const char *component, const ArgandJson *q, uint32_t parts)
{
    ArgandScene *s = x->s;
    Level *levels = NULL;
    size_t count = 0, room = 0;
    char *at_pack = name_part(s, pack, strlen(pack)), *at_name = name_part(s, component, strlen(component));
    ArgandResult r = at_pack && at_name ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    for (bool first = true; !r; first = false) {
        if (count == room) {
            const size_t more = room ? room * 2 : 8;
            Level *grown = (Level *)argand_heap_resize(&s->allocator, levels, more * sizeof *grown);
            if (!grown) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
            levels = grown;
            room = more;
        }
        if (first && parts != ARGAND_JSON_NONE) {
            levels[count] = (Level){name_part(s, "here", 4), q, parts, ARGAND_JSON_NONE};
            if (!levels[count++].label) r = ARGAND_RESULT_ALLOCATION_FAILED;
            continue;
        }
        const ScenePack *p = find_pack(s, at_pack);
        const uint32_t c = p ? component_named(p->source, at_name) : ARGAND_JSON_NONE;
        if (c == ARGAND_JSON_NONE || count > (size_t)s->options.packs.chain + 2) break;
        Level *level = &levels[count++];
        const size_t room = strlen(at_pack) + strlen(at_name) + 2;
        *level = (Level){(char *)argand_heap_alloc(&s->allocator, room), p->source,
                         argand_json_field(p->source, c, "parts"), argand_json_field(p->source, c, "commands")};
        if (!level->label) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
        snprintf(level->label, room, "%s/%s", at_pack, at_name);
        const uint32_t base = argand_json_field(p->source, c, "base");
        if (base == ARGAND_JSON_NONE) break;
        const uint32_t named_pack = argand_json_field(p->source, base, "pack");
        if (named_pack != ARGAND_JSON_NONE) { name_free(s, at_pack); at_pack = name_at(s, p->source, named_pack); }
        name_free(s, at_name);
        at_name = name_at(s, p->source, argand_json_field(p->source, base, "component"));
        if (!at_pack || !at_name) r = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    name_free(s, at_pack);
    name_free(s, at_name);
    if (!r) {
        argand_json_write_key(w, "origins");
        argand_json_write_begin(w, '{');
        const uint32_t commands = argand_json_field(x->j, x->component, "commands");
        for (uint32_t cmd = argand_json_first(x->j, commands); cmd != ARGAND_JSON_NONE; cmd = argand_json_after(x->j, commands, cmd)) {
            char path[256] = "", *id = name_at(s, x->j, argand_json_field(x->j, cmd, "id"));
            const size_t room = id ? strlen(x->id) + strlen(id) + 1 : 0;
            char *real = room ? (char *)argand_heap_alloc(&s->allocator, room) : NULL;
            if (!real) { name_free(s, id); r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
            snprintf(real, room, "%s%s", x->id, id + 3);
            argand_json_write_key(w, real);
            argand_json_write_begin(w, '{');
            write_leaves(s, w, x->j, cmd, path, 0, sizeof path, levels, count, id);
            argand_json_write_end(w);
            name_free(s, real);
            name_free(s, id);
        }
        argand_json_write_end(w);
    }
    for (size_t l = 0; l < count; l++) name_free(s, levels[l].label);
    argand_heap_free(&s->allocator, levels);
    return r;
}

ArgandResult argand_scene_expand(ArgandScene *scene, ArgandByteView request, ArgandJsonWriter *out)
{
    if (!scene || !out || (!request.data && request.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    ArgandJson *q;
    ArgandJsonError error;
    if (argand_json_parse(argand_allocator_arg(&scene->allocator), request, &scene->options.json, &q, &error)) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        return scene_fail(scene, "$", message);
    }
    static const char *const members[] = {"op", "pack", "component", "id", "parent", "palette", "params", "parts", "origins", "targetOp"};
    Check k = {scene, q, ARGAND_JSON_NONE, "$"};
    ArgandResult r = is_type(q, 0, ARGAND_JSON_OBJECT) ? check_members(&k, 0, members, sizeof members / sizeof *members, "") : scene_fail(scene, "$", "Request object required");
    char *id = NULL, *parent = NULL;     /* as long as the request has them */
    char palette[32] = "", target_op[96] = "";
    const uint32_t op = argand_json_field(q, 0, "op");
    if (!r && op != ARGAND_JSON_NONE && !argand_json_string_equal(q, op, "place")) r = scene_fail(scene, "$.op", "place or nothing required");
    char *pack = r ? NULL : name_at(scene, q, argand_json_field(q, 0, "pack"));
    char *component = r || !pack ? NULL : name_at(scene, q, argand_json_field(q, 0, "component"));
    if (!r && !pack) r = scene_fail(scene, "$.pack", "The pack's name required");
    if (!r && !component) r = scene_fail(scene, "$.component", "The component's name required");
    const uint32_t target_at = argand_json_field(q, 0, "targetOp");
    if (!r && target_at != ARGAND_JSON_NONE && !text_of(q, target_at, target_op, sizeof target_op)) r = scene_fail(scene, "$.targetOp", "An op name required");
    const uint32_t id_at = argand_json_field(q, 0, "id");
    if (!r && id_at != ARGAND_JSON_NONE) id = name_at(scene, q, id_at);
    if (!r && ((id_at == ARGAND_JSON_NONE && !target_op[0]) || (id_at != ARGAND_JSON_NONE && (!id || !scene_text_valid_id(scene, id)))))
        r = scene_fail(scene, "$.id", "An element id required");
    const uint32_t parent_at = argand_json_field(q, 0, "parent");
    if (!r && parent_at != ARGAND_JSON_NONE && (!(parent = name_at(scene, q, parent_at)) || !scene_text_valid_id(scene, parent)))
        r = scene_fail(scene, "$.parent", "An element id required");
    const uint32_t palette_at = argand_json_field(q, 0, "palette");
    if (!r && palette_at != ARGAND_JSON_NONE && !text_of(q, palette_at, palette, sizeof palette)) r = scene_fail(scene, "$.palette", "A palette's name required");
    const uint32_t origins = argand_json_field(q, 0, "origins");
    if (!r && origins != ARGAND_JSON_NONE && !is_type(q, origins, ARGAND_JSON_TRUE) && !is_type(q, origins, ARGAND_JSON_FALSE)) r = scene_fail(scene, "$.origins", "true or false required");
    Expansion x = {0};
    if (!r) r = expansion_begin(scene, &x, pack, component, palette, q, argand_json_field(q, 0, "params"), argand_json_field(q, 0, "parts"), id ? id : "", "$");
    const ArgandJson *j = r ? NULL : x.j;
    const uint32_t targets = j ? argand_json_field(j, x.component, "targets") : ARGAND_JSON_NONE;
    const uint32_t fields = target_op[0] && j ? argand_json_field(j, targets, target_op) : ARGAND_JSON_NONE;
    if (!r && target_op[0] && fields == ARGAND_JSON_NONE) r = scene_fail(scene, "$.targetOp", "The component does not apply to an element of that kind");
    if (r) { name_free(scene, pack); name_free(scene, component); name_free(scene, id); name_free(scene, parent); argand_json_destroy(x.owned); argand_json_destroy(q); return r; }
    argand_json_writer_reset(out);
    argand_json_write_begin(out, '{');
    argand_json_write_key(out, "pack"); argand_json_write_text(out, pack);
    argand_json_write_key(out, "component"); argand_json_write_text(out, component);
    argand_json_write_key(out, "root");
    const uint32_t commands = argand_json_field(j, x.component, "commands");
    if (commands != ARGAND_JSON_NONE && id) argand_json_write_text(out, id);
    else argand_json_write_null(out);
    argand_json_write_key(out, "size"); argand_json_write_raw(out, argand_json_span(j, argand_json_field(j, x.component, "size")));
    argand_json_write_key(out, "commands");
    argand_json_write_begin(out, '[');
    for (uint32_t c = id ? argand_json_first(j, commands) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE && !r; c = argand_json_after(j, commands, c))
        r = write_command(&x, out, c, parent);
    argand_json_write_end(out);
    argand_json_write_key(out, "hidden");
    argand_json_write_begin(out, '[');
    const uint32_t hidden = argand_json_field(j, x.component, "hidden");
    for (uint32_t h = id ? argand_json_first(j, hidden) : ARGAND_JSON_NONE; h != ARGAND_JSON_NONE && !r; h = argand_json_after(j, hidden, h)) r = write_value(&x, out, j, h);
    argand_json_write_end(out);
    argand_json_write_key(out, "rules");
    argand_json_write_begin(out, '[');
    const uint32_t rules = argand_json_field(j, x.component, "rules");
    for (uint32_t rule = id ? argand_json_first(j, rules) : ARGAND_JSON_NONE; rule != ARGAND_JSON_NONE && !r; rule = argand_json_after(j, rules, rule)) r = write_rule(&x, out, rule);
    argand_json_write_end(out);
    if (fields != ARGAND_JSON_NONE) {
        argand_json_write_key(out, "fields");
        if (!r) r = write_value(&x, out, j, fields);
    }
    if (!r && is_type(q, origins, ARGAND_JSON_TRUE) && id) r = write_origins(&x, out, pack, component, q, argand_json_field(q, 0, "parts"));
    argand_json_write_end(out);
    argand_json_destroy(x.owned);
    argand_json_destroy(q);
    name_free(scene, pack);
    name_free(scene, component);
    name_free(scene, id);
    name_free(scene, parent);
    if (!r) r = argand_json_writer_status(out);
    return r;
}

/* ---- the place op ---- */

typedef struct RuleValue { const ArgandJson *j; uint32_t value; int live; const char *id; } RuleValue;

static ArgandResult write_rule_value(Expansion *x, ArgandJsonWriter *w, void *user)
{
    const RuleValue *v = (const RuleValue *)user;
    if (v->live) {
        char *path = built(x->s, "/pack/%s/rule/%d", v->id, v->live);
        if (!path) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "expression");
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "path");
        argand_json_write_text(w, path);
        argand_json_write_end(w);
        argand_json_write_end(w);
        name_free(x->s, path);
        return ARGAND_RESULT_OK;
    }
    return write_value(x, w, v->j, v->value);
}

static bool trigger_id_used(const ArgandScene *s, const Model *m, int id)
{
    for (uint32_t i = 0; i < s->options.triggers; i++)
        if (m->triggers[i].used && m->triggers[i].id == id) return true;
    return false;
}

static ArgandResult run_written(ArgandScene *s, Model *m, ArgandJsonWriter *w, const char *at)
{
    const ArgandResult status = argand_json_writer_status(w);
    if (status) return status;
    return scene_run_text(s, m, argand_json_writer_view(w), at);
}

/* A rule as a scene trigger: the event it waits for, and the commands it runs. */
static ArgandResult place_rule_as(ArgandSceneContext *c, Expansion *x, uint32_t rule, int number, const char *at, const char *when,
                                  const char *action, const char *field, const char *from, const char *target, const char *target_id,
                                  const char *path, const char *on, const char *event);

static ArgandResult place_rule(ArgandSceneContext *c, Expansion *x, uint32_t rule, int number, const char *at)
{
    ArgandScene *s = c->scene;
    const ArgandJson *j = x->j;
    char when[96], action[16], field[128] = "";
    text_of(j, argand_json_field(j, rule, "when"), when, sizeof when);
    text_of(j, argand_json_field(j, rule, "do"), action, sizeof action);
    text_of(j, argand_json_field(j, rule, "field"), field, sizeof field);
    char from[16] = "";
    text_of(j, argand_json_field(j, rule, "from"), from, sizeof from);
    /* The ends' ids and the paths are as long as the placed id makes them. */
    const uint32_t source_at = argand_json_field(j, rule, "source"), target_at = argand_json_field(j, rule, "target");
    char *source = source_at == ARGAND_JSON_NONE ? name_part(s, "$id", 3) : name_at(s, j, source_at);
    char *target = target_at == ARGAND_JSON_NONE ? name_part(s, "$id", 3) : name_at(s, j, target_at);
    char *source_id = source ? built(s, "%s%s", x->id, source + 3) : NULL, *target_id = target ? built(s, "%s%s", x->id, target + 3) : NULL;
    char *path = built(s, "/pack/%s/rule/%d", x->id, number), *on = built(s, "/pack/%s/on", x->id);
    char *event = source_id ? built(s, "/element/%s/%s", source_id, when) : NULL;
    ArgandResult r = source && target && source_id && target_id && path && on && event ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r) r = place_rule_as(c, x, rule, number, at, when, action, field, from, target, target_id, path, on, event);
    name_free(s, source); name_free(s, target); name_free(s, source_id); name_free(s, target_id);
    name_free(s, path); name_free(s, on); name_free(s, event);
    return r;
}

static ArgandResult place_rule_as(ArgandSceneContext *c, Expansion *x, uint32_t rule, int number, const char *at, const char *when,
                                  const char *action, const char *field, const char *from, const char *target, const char *target_id,
                                  const char *path, const char *on, const char *event)
{
    ArgandScene *s = c->scene;
    const ArgandJson *j = x->j;
    (void)when;
    /* The free trigger id nearest the top. */
    int trigger = PACK_RULE_ID_TOP;
    while (trigger > 0 && trigger_id_used(s, c->model, trigger)) trigger--;
    if (!trigger) return scene_fail(s, at, "No free rule id");
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (r) return r;
    const bool words = !strcmp(from, "event-text");
    const int live = words || !strcmp(from, "event-value") || !strcmp(from, "event-time") ? number : 0;
    if (live) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op"); argand_json_write_text(w, "define");
        argand_json_write_key(w, "path"); argand_json_write_text(w, path);
        argand_json_write_key(w, "value");
        if (words) argand_json_write_text(w, "");
        else argand_json_write_integer(w, 0);
        argand_json_write_end(w);
        r = run_written(s, c->model, w, at);
        argand_json_writer_reset(w);
    }
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op"); argand_json_write_text(w, "trigger");
    argand_json_write_key(w, "id"); argand_json_write_integer(w, trigger);
    argand_json_write_key(w, "source"); argand_json_write_text(w, on);
    argand_json_write_key(w, "threshold"); argand_json_write_integer(w, 0);
    argand_json_write_key(w, "event"); argand_json_write_text(w, event);
    if (live) {
        argand_json_write_key(w, "target"); argand_json_write_text(w, path);
        if (!strcmp(from, "event-value")) { argand_json_write_key(w, "valueFrom"); argand_json_write_text(w, "intentValue"); }
        else {
            argand_json_write_key(w, "expression");
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, words ? "intentPath" : "time"); argand_json_write_text(w, words ? "/text" : "us");
            argand_json_write_end(w);
        }
    }
    argand_json_write_key(w, "commands");
    argand_json_write_begin(w, '[');
    const uint32_t commands = argand_json_field(j, x->component, "commands");
    const uint32_t target_command = command_with_id(j, x->component, target);
    if (!strcmp(action, "hide") || !strcmp(action, "focus")) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op"); argand_json_write_text(w, !strcmp(action, "hide") ? "remove" : "focus");
        argand_json_write_key(w, "id"); argand_json_write_text(w, target_id);
        argand_json_write_end(w);
    } else if (!strcmp(action, "show")) {
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op"); argand_json_write_text(w, "batch");
        argand_json_write_key(w, "unless"); argand_json_write_text(w, target_id);
        argand_json_write_key(w, "commands");
        argand_json_write_begin(w, '[');
        for (uint32_t cmd = argand_json_first(j, commands); cmd != ARGAND_JSON_NONE && !r; cmd = argand_json_after(j, commands, cmd))
            if (command_within(j, x->component, cmd, target)) r = write_command(x, w, cmd, NULL);
        argand_json_write_end(w);
        argand_json_write_end(w);
    } else {
        /* set: the target's command with the field (a member of its top-level option, for a dotted path) replaced. */
        char top[128];
        snprintf(top, sizeof top, "%s", field);
        char *dot = strchr(top, '.');
        if (dot) *dot = 0;
        RuleValue value = {j, argand_json_field(j, rule, "value"), live, x->id};
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op");
        argand_json_write_raw(w, argand_json_span(j, argand_json_field(j, target_command, "op")));
        argand_json_write_key(w, "id"); argand_json_write_text(w, target_id);
        argand_json_write_key(w, top);
        if (dot) r = write_at_path(x, w, argand_json_field(j, target_command, top), field, write_rule_value, &value);
        else r = write_rule_value(x, w, &value);
        argand_json_write_end(w);
    }
    argand_json_write_end(w);
    argand_json_write_end(w);
    if (!r) r = run_written(s, c->model, w, at);
    argand_json_writer_destroy(w);
    return r;
}

static void arg_text(ArgandSceneArg arg, char *out, size_t capacity)
{
    const ArgandByteView text = argand_scene_text(arg);
    snprintf(out, capacity, "%.*s", (int)text.count, text.data ? text.data : "");
}

static ArgandResult place_expanded(ArgandSceneContext *c, Expansion *ex, const char *pack, const char *component, const char *id, const char *parent,
                                   const char *target, const char *at);

static ArgandResult op_place(ArgandSceneContext *c, const ArgandSceneArgs *args, void *user)
{
    (void)user;
    ArgandScene *s = c->scene;
    char palette[32];
    /* Names and ids as long as they are: an id is bounded by the scene's id_bytes when it is checked. */
    const char *const names[] = {"pack", "component", "id", "parent", "target"};
    char *text[5] = {NULL};
    bool held = true;
    for (int i = 0; i < 5; i++) {
        const ArgandByteView view = argand_scene_text(argand_scene_get(args, names[i]));
        held = held && (text[i] = name_part(s, view.data ? view.data : "", view.count)) != NULL;
    }
    if (!held) { for (int i = 0; i < 5; i++) name_free(s, text[i]); return ARGAND_RESULT_ALLOCATION_FAILED; }
    char *pack = text[0], *component = text[1], *id = text[2], *parent = text[3], *target = text[4];
    arg_text(argand_scene_get(args, "palette"), palette, sizeof palette);
    uint32_t params = ARGAND_JSON_NONE, parts = ARGAND_JSON_NONE;
    const ArgandJson *request = argand_scene_json(argand_scene_get(args, "params"), &params);
    const ArgandJson *changes = argand_scene_json(argand_scene_get(args, "parts"), &parts);
    const char *at = c->at ? c->at : "$";
    Expansion x = {0};
    ArgandResult r = expansion_begin(s, &x, pack, component, palette, request, request ? params : ARGAND_JSON_NONE, ARGAND_JSON_NONE, target[0] ? target : id, at);
    if (!r && changes) r = with_parts(s, &x, pack, component, changes, parts, at);
    if (!r) r = place_expanded(c, &x, pack, component, id, parent, target, at);
    argand_json_destroy(x.owned);
    for (int i = 0; i < 5; i++) name_free(s, text[i]);
    return r;
}

static ArgandResult place_expanded(ArgandSceneContext *c, Expansion *ex, const char *pack, const char *component, const char *id, const char *parent,
                                   const char *target, const char *at)
{
    ArgandScene *s = c->scene;
    Expansion x = *ex;
    char where[SCENE_ERROR_BYTES];
    ArgandResult r;
    const ArgandJson *j = x.j;
    ArgandJsonWriter *w;
    if ((r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w))) return r;
    if (target[0]) {
        /* Applied to an element that is there: merge into its authored fields. */
        const Element *e = scene_element(c->model, target);
        const uint32_t fields = e ? argand_json_field(j, argand_json_field(j, x.component, "targets"), e->op) : ARGAND_JSON_NONE;
        snprintf(where, sizeof where, "%s.target", at);
        if (!e) r = scene_fail(s, where, "Unknown element");
        else if (fields == ARGAND_JSON_NONE) r = scene_fail(s, where, "The component does not apply to an element of that kind");
        if (!r) {
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "op"); argand_json_write_text(w, e->op);
            argand_json_write_key(w, "id"); argand_json_write_text(w, target);
            for (uint32_t member = argand_json_first(j, fields); member != ARGAND_JSON_NONE && !r; member = argand_json_after(j, fields, member)) {
                char *name = decoded(s, j, member);
                if (!name) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
                argand_json_write_key(w, name);
                r = write_merged(&x, w, e->args, argand_json_field(e->args, 0, name), j, member + 1);
                argand_heap_free(&s->allocator, name);
            }
            argand_json_write_end(w);
            if (!r) r = run_written(s, c->model, w, at);
        }
        argand_json_writer_destroy(w);
        return r;
    }
    const uint32_t commands = argand_json_field(j, x.component, "commands");
    snprintf(where, sizeof where, "%s.id", at);
    if (!id[0]) r = scene_fail(s, where, "An id for the component required");
    else if (!scene_text_valid_id(s, id)) r = scene_fail(s, where, "A-Z a-z 0-9 _ - ., as long as the scene allows (id_bytes), required");
    else if (scene_element(c->model, id)) r = scene_fail(s, where, "An element has this id");
    for (size_t i = 0; !r && i < c->model->resource_count; i++)
        if (!strcmp(c->model->resources[i].id, id)) r = scene_fail(s, where, "A resource has this id");
    snprintf(where, sizeof where, "%s.component", at);
    if (!r && commands == ARGAND_JSON_NONE) r = scene_fail(s, where, "The component is applied to an element: give target");
    if (!r) {
        char op[96];
        text_of(j, argand_json_field(j, command_with_id(j, x.component, "$id"), "op"), op, sizeof op);
        const ArgandSceneOp *found = argand_scene_find_op(s, op);
        if (!found || found->kind != ARGAND_SCENE_OP_ELEMENT) r = scene_fail(s, where, "The component's root is not a registered element op");
    }
    size_t index = 0;
    for (uint32_t cmd = r ? ARGAND_JSON_NONE : argand_json_first(j, commands); cmd != ARGAND_JSON_NONE && !r; cmd = argand_json_after(j, commands, cmd), index++) {
        if (command_hidden(j, x.component, cmd)) continue;
        argand_json_writer_reset(w);
        r = write_command(&x, w, cmd, parent[0] ? parent : NULL);
        snprintf(where, sizeof where, "%s (%s/%s commands[%zu])", at, pack, component, index);
        if (!r) r = run_written(s, c->model, w, where);
    }
    const uint32_t rules = argand_json_field(j, x.component, "rules");
    if (!r && rules != ARGAND_JSON_NONE && argand_json_token(j, rules)->count) {
        /* Event rules ride on a value that always holds. */
        char *on = built(s, "/pack/%s/on", id);
        if (!on) { argand_json_writer_destroy(w); return ARGAND_RESULT_ALLOCATION_FAILED; }
        argand_json_writer_reset(w);
        argand_json_write_begin(w, '{');
        argand_json_write_key(w, "op"); argand_json_write_text(w, "define");
        argand_json_write_key(w, "path"); argand_json_write_text(w, on);
        argand_json_write_key(w, "value"); argand_json_write_integer(w, 1);
        argand_json_write_key(w, "readonly"); argand_json_write_bool(w, true);
        argand_json_write_end(w);
        r = run_written(s, c->model, w, at);
        name_free(s, on);
        int number = 1;
        for (uint32_t rule = r ? ARGAND_JSON_NONE : argand_json_first(j, rules); rule != ARGAND_JSON_NONE && !r; rule = argand_json_after(j, rules, rule), number++) {
            snprintf(where, sizeof where, "%s (%s/%s rules[%d])", at, pack, component, number - 1);
            r = place_rule(c, &x, rule, number, where);
        }
    }
    argand_json_writer_destroy(w);
    return r;
}

static const ArgandSceneField place_fields[] = {
    {"pack", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL, "The registered pack's name (argand_scene_register_pack).", NULL, 0, 0, 0, 0},
    {"component", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL, "The component's name within the pack.", NULL, 0, 0, 0, 0},
    {"id", ARGAND_SCENE_STRING, 0, 0, 0, NULL, NULL,
     "The id of the component's root element; every other part's id begins with it and -. Required unless target is given.", NULL, 0, 0, 0, 0},
    {"parent", ARGAND_SCENE_ELEMENT, 0, 0, 0, NULL, NULL, "The element the root goes in; absent, it mounts at the tree root.", NULL, 0, 0, 0, 0},
    {"target", ARGAND_SCENE_ELEMENT, 0, 0, 0, NULL, NULL,
     "Apply the component to this element instead of making one: its fields for the element's kind are merged into the element's.", NULL, 0, 0, 0, 0},
    {"palette", ARGAND_SCENE_CHOICE, 0, 0, 0, "velvet tidal copper pearl ember moss dusk frost desert", "\"velvet\"",
     "The page palette whose roles the component's colours take.", NULL, 0, 0, 0, 0},
    {"params", ARGAND_SCENE_JSON, 0, 0, 0, NULL, NULL, "Values for the component's parameters, by name; absent ones take their defaults.", NULL, 0, 0, 0, 0},
    {"parts", ARGAND_SCENE_JSON, 0, 0, 0, NULL, NULL,
     "Part id ($id, $id-...) to the fields that differ from the component's, merged as a component made from it merges them; null takes a setting away.", NULL, 0, 0, 0, 0},
};

ArgandResult scene_register_place(ArgandScene *scene)
{
    const ArgandSceneOp op = {.name = "place", .help = "Place a component of a registered pack, with its parts, colours from a page palette and its rules (docs/PACKS.md).",
                              .kind = ARGAND_SCENE_OP_COMMAND, .fields = place_fields, .field_count = sizeof place_fields / sizeof *place_fields,
                              .check = NULL, .apply = op_place, .user = NULL, .flags = 0, .realizes = "argand_scene_register_pack argand_scene_expand",
                              .save = NULL, .load = NULL, .collect = NULL};
    return argand_scene_register(scene, &op);
}

/* ---- a component made from what is on the screen ---- */

typedef struct Making {
    ArgandScene *s;
    const char *id;                         /* the root's id: it and what begins with it and - become $id */
    ArgandRgba roles[ARGAND_PAGE_ROLES];
} Making;

/* A colour of the palette as its role ("$a", "$deep/c0"), or -1. */
static int role_named(const Making *m, const char *text, int *alpha)
{
    const size_t n = strlen(text);
    if (text[0] != '#' || (n != 7 && n != 9)) return -1;
    int v[4] = {0, 0, 0, 256};
    for (size_t i = 0; i < (n - 1) / 2; i++) {
        const int high = hex_digit(text[1 + i * 2]), low = hex_digit(text[2 + i * 2]);
        if (high < 0 || low < 0) return -1;
        v[i] = high * 16 + low;
    }
    for (int role = 0; role < ARGAND_PAGE_ROLES; role++)
        if (m->roles[role].red == v[0] && m->roles[role].green == v[1] && m->roles[role].blue == v[2]) { *alpha = v[3]; return role; }
    return -1;
}

/* A value with the palette's colours written as roles, the root's ids as $id and text beginning with $ as $$. */
static ArgandResult write_tokens(Making *m, ArgandJsonWriter *w, const ArgandJson *j, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (t->type == ARGAND_JSON_STRING) {
        char *text = decoded(m->s, j, at);
        if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
        const size_t n = strlen(m->id);
        int alpha = 256;
        const int role = role_named(m, text, &alpha);
        const size_t room = strlen(text) + 24;
        char *out = (char *)argand_heap_alloc(&m->s->allocator, room);
        if (!out) { name_free(m->s, text); return ARGAND_RESULT_ALLOCATION_FAILED; }
        if (role >= 0 && alpha < 256) snprintf(out, room, "$%s/%02x", argand_page_role_name((ArgandPageRole)role), alpha);
        else if (role >= 0) snprintf(out, room, "$%s", argand_page_role_name((ArgandPageRole)role));
        else if (!strncmp(text, m->id, n) && (text[n] == 0 || text[n] == '-')) snprintf(out, room, "$id%s", text + n);
        else if (text[0] == '$') snprintf(out, room, "$%s", text);
        else snprintf(out, room, "%s", text);
        argand_json_write_text(w, out);
        name_free(m->s, out);
        name_free(m->s, text);
        return ARGAND_RESULT_OK;
    }
    if (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) { argand_json_write_raw(w, argand_json_span(j, at)); return ARGAND_RESULT_OK; }
    argand_json_write_begin(w, t->type == ARGAND_JSON_OBJECT ? '{' : '[');
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t c = argand_json_first(j, at); c != ARGAND_JSON_NONE && !r; c = argand_json_after(j, at, c)) {
        if (t->type == ARGAND_JSON_OBJECT) {
            char *key = decoded(m->s, j, c);
            if (!key) return ARGAND_RESULT_ALLOCATION_FAILED;
            argand_json_write_key(w, key);
            name_free(m->s, key);
            r = write_tokens(m, w, j, c + 1);
        } else r = write_tokens(m, w, j, c);
    }
    argand_json_write_end(w);
    return r;
}

static bool inside_root(const Model *model, const Element *e, const char *root)
{
    for (int depth = 0; e && depth < 1 << 20; depth++) {
        if (!strcmp(e->id, root)) return true;
        e = e->parent ? scene_element(model, e->parent) : NULL;
    }
    return false;
}

static int by_order(const void *a, const void *b)
{
    const uint64_t x = (*(const Element *const *)a)->order, y = (*(const Element *const *)b)->order;
    return x < y ? -1 : x > y;
}

/* Whether any string inside the value names the resource. */
static bool names_text(const ArgandJson *j, uint32_t at, const char *id)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (t->type == ARGAND_JSON_STRING) return argand_json_string_equal(j, at, id);
    if (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) return false;
    for (uint32_t c = argand_json_first(j, at); c != ARGAND_JSON_NONE; c = argand_json_after(j, at, c))
        if (names_text(j, t->type == ARGAND_JSON_OBJECT ? c + 1 : c, id)) return true;
    return false;
}

/* The value at a dotted path of an object, or NONE. */
static uint32_t at_path(const ArgandJson *j, uint32_t object, const char *path)
{
    char rest[512];
    snprintf(rest, sizeof rest, "%s", path);
    uint32_t at = object;
    for (char *part = rest; part && at != ARGAND_JSON_NONE;) {
        char *dot = strchr(part, '.');
        if (dot) *dot = 0;
        at = is_type(j, at, ARGAND_JSON_OBJECT) ? argand_json_field(j, at, part) : ARGAND_JSON_NONE;
        part = dot ? dot + 1 : NULL;
    }
    return at;
}

/* The value with the member at path written as what, and the rest as it is. */
static ArgandResult write_replaced(ArgandScene *s, ArgandJsonWriter *w, const ArgandJson *j, uint32_t at, const char *path, const char *what)
{
    const char *dot = strchr(path, '.');
    const size_t n = dot ? (size_t)(dot - path) : strlen(path);
    argand_json_write_begin(w, '{');
    for (uint32_t key = argand_json_first(j, at); key != ARGAND_JSON_NONE; key = argand_json_after(j, at, key)) {
        char *name = decoded(s, j, key);
        if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
        argand_json_write_key(w, name);
        const bool here = strlen(name) == n && !strncmp(name, path, n);
        name_free(s, name);
        if (!here) argand_json_write_raw(w, argand_json_span(j, key + 1));
        else if (dot && is_type(j, key + 1, ARGAND_JSON_OBJECT)) { const ArgandResult r = write_replaced(s, w, j, key + 1, dot + 1, what); if (r) return r; }
        else argand_json_write_text(w, what);
    }
    argand_json_write_end(w);
    return ARGAND_RESULT_OK;
}

/* What differs, part by part: the fields of made that the base does not have as they are (null for one the base has
 * and made has not), member by member inside plain objects. Writes nothing and returns false when they are the same. */
static bool write_difference(ArgandScene *s, ArgandJsonWriter *w, const ArgandJson *b, uint32_t bt, const ArgandJson *a, uint32_t at, bool top)
{
    if (argand_json_equal(b, bt, a, at)) return false;
    if (!plain_object(b, bt) || !plain_object(a, at)) { argand_json_write_raw(w, argand_json_span(a, at)); return true; }
    argand_json_write_begin(w, '{');
    for (uint32_t key = argand_json_first(a, at); key != ARGAND_JSON_NONE; key = argand_json_after(a, at, key)) {
        char *name = decoded(s, a, key);
        if (!name) break;
        if (!(top && (!strcmp(name, "op") || !strcmp(name, "id") || !strcmp(name, "parent")))) {
            const uint32_t there = argand_json_field(b, bt, name);
            if (there == ARGAND_JSON_NONE) { argand_json_write_key(w, name); argand_json_write_raw(w, argand_json_span(a, key + 1)); }
            else if (!argand_json_equal(b, there, a, key + 1)) { argand_json_write_key(w, name); write_difference(s, w, b, there, a, key + 1, false); }
        }
        name_free(s, name);
    }
    for (uint32_t key = argand_json_first(b, bt); key != ARGAND_JSON_NONE; key = argand_json_after(b, bt, key)) {
        char *name = decoded(s, b, key);
        if (!name) break;
        if (argand_json_field(a, at, name) == ARGAND_JSON_NONE && !(top && (!strcmp(name, "op") || !strcmp(name, "id") || !strcmp(name, "parent")))) {
            argand_json_write_key(w, name);
            argand_json_write_null(w);
        }
        name_free(s, name);
    }
    argand_json_write_end(w);
    return true;
}

/* A value with only its $(parameter) tokens replaced by their defaults. */
static ArgandResult write_params_only(Expansion *x, ArgandJsonWriter *w, const ArgandJson *j, uint32_t at)
{
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (t->type == ARGAND_JSON_STRING) {
        char *text = decoded(x->s, j, at);
        if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
        const Token found = token_of(x->s, text);
        ArgandResult r = ARGAND_RESULT_OK;
        if (found.kind == TOKEN_PARAM) r = write_string(x, w, j, at);
        else argand_json_write_raw(w, argand_json_span(j, at));
        name_free(x->s, text);
        return r;
    }
    if (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) { argand_json_write_raw(w, argand_json_span(j, at)); return ARGAND_RESULT_OK; }
    argand_json_write_begin(w, t->type == ARGAND_JSON_OBJECT ? '{' : '[');
    ArgandResult r = ARGAND_RESULT_OK;
    for (uint32_t c = argand_json_first(j, at); c != ARGAND_JSON_NONE && !r; c = argand_json_after(j, at, c)) {
        if (t->type == ARGAND_JSON_OBJECT) {
            r = write_key_of(x, w, j, c);
            if (!r) r = write_params_only(x, w, j, c + 1);
        } else r = write_params_only(x, w, j, c);
    }
    argand_json_write_end(w);
    return r;
}

/* The base's commands with its parameters at their defaults: what the made component is compared with. */
static ArgandResult base_at_defaults(ArgandScene *s, const Resolved *b, ArgandJson **out)
{
    Expansion x = {s, b->j, b->c, NULL, ARGAND_JSON_NONE, "$id", {{0}}, NULL};
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (r) return r;
    /* Only parameters are replaced: ids and roles stay tokens, as they are in what is made. */
    argand_json_write_begin(w, '[');
    const uint32_t commands = argand_json_field(b->j, b->c, "commands");
    for (uint32_t c = argand_json_first(b->j, commands); c != ARGAND_JSON_NONE && !r; c = argand_json_after(b->j, commands, c)) r = write_params_only(&x, w, b->j, c);
    argand_json_write_end(w);
    if (!r) r = argand_json_writer_status(w);
    if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.packs.document, out, NULL);
    argand_json_writer_destroy(w);
    return r;
}

/* What a request asks for, read. */
typedef struct MakeRequest {
    char *element, *name, *palette, *base_pack, *base_name;
    uint32_t title, description, size, params, rules, hidden;
} MakeRequest;

ArgandResult argand_scene_make_component(ArgandScene *scene, ArgandByteView request, ArgandJsonWriter *out)
{
    if (!scene || !out || (!request.data && request.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    ArgandScene *s = scene;
    ArgandJson *q;
    ArgandJsonError error;
    if (argand_json_parse(argand_allocator_arg(&s->allocator), request, &s->options.json, &q, &error)) {
        char message[160];
        snprintf(message, sizeof message, "%s at byte %zu", error.message, error.offset);
        return scene_fail(s, "$", message);
    }
    static const char *const members[] = {"element", "name", "title", "description", "palette", "size", "params", "rules", "hidden", "base"};
    Check k = {s, q, ARGAND_JSON_NONE, "$"};
    MakeRequest m = {0};
    ArgandResult r = is_type(q, 0, ARGAND_JSON_OBJECT) ? check_members(&k, 0, members, sizeof members / sizeof *members, "") : scene_fail(s, "$", "Request object required");
    const Model *model = s->model;
    const Element *root = NULL;
    if (!r) {
        m.element = name_at(s, q, argand_json_field(q, 0, "element"));
        root = m.element ? scene_element(model, m.element) : NULL;
        if (!root) r = scene_fail(s, "$.element", "An element of the scene required");
    }
    if (!r) r = check_name(&k, argand_json_field(q, 0, "name"), ".name", false);
    if (!r) m.name = name_at(s, q, argand_json_field(q, 0, "name"));
    m.title = argand_json_field(q, 0, "title");
    m.description = argand_json_field(q, 0, "description");
    if (!r && m.title != ARGAND_JSON_NONE) r = check_text(&k, 0, "title", true);
    if (!r && m.description != ARGAND_JSON_NONE) r = check_text(&k, 0, "description", true);
    if (!r && argand_json_field(q, 0, "size") != ARGAND_JSON_NONE) r = check_size(&k, 0, "size", true);
    Making making = {s, root ? root->id : "", {{0}}};
    if (!r) {
        m.palette = name_at(s, q, argand_json_field(q, 0, "palette"));
        if (argand_json_field(q, 0, "palette") != ARGAND_JSON_NONE && !m.palette) r = scene_fail(s, "$.palette", "A palette's name required");
        else if (!palette_roles(m.palette ? m.palette : "velvet", making.roles)) r = scene_fail(s, "$.palette", "Unknown page palette");
    }
    /* The size it has on the screen, unless it is given. */
    uint32_t columns = 0, rows = 0;
    const uint32_t size_at = argand_json_field(q, 0, "size");
    if (!r && size_at != ARGAND_JSON_NONE) {
        columns = (uint32_t)argand_json_token(q, size_at + 1)->number;
        rows = (uint32_t)argand_json_token(q, size_at + 2)->number;
    } else if (!r) {
        ArgandNodeGeometry g;
        if (argand_tree_geometry(s->tree, root->node, &g) || !g.placed || !g.bounds.size.columns || !g.bounds.size.rows)
            r = scene_fail(s, "$.size", "The element has no size on the screen yet: give one");
        else { columns = g.bounds.size.columns; rows = g.bounds.size.rows; }
    }
    const uint32_t base = argand_json_field(q, 0, "base");
    if (!r && base != ARGAND_JSON_NONE) {
        static const char *const base_members[] = {"pack", "component"};
        if (!is_type(q, base, ARGAND_JSON_OBJECT) || (r = check_members(&k, base, base_members, 2, ".base")) ||
            !(m.base_pack = name_at(s, q, argand_json_field(q, base, "pack"))) || !(m.base_name = name_at(s, q, argand_json_field(q, base, "component"))))
            r = r ? r : scene_fail(s, "$.base", "{\"pack\", \"component\"} required");
    }

    /* The elements inside it, in the order they were made, and the resources they name. */
    const Element **parts = NULL;
    size_t count = 0;
    if (!r) {
        parts = (const Element **)argand_heap_alloc(&s->allocator, (model->element_count + 1) * sizeof *parts);
        if (!parts) r = ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; !r && i < model->element_count; i++)
            if (inside_root(model, model->elements[i], root->id)) parts[count++] = model->elements[i];
        if (!r) qsort((void *)parts, count, sizeof *parts, by_order);
    }
    ArgandJsonWriter *w = NULL;
    if (!r) r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &w);
    if (!r) {
        argand_json_write_begin(w, '[');
        for (size_t i = 0; !r && i < model->resource_count; i++) {
            const Resource *res = &model->resources[i];
            bool used = !strncmp(res->id, root->id, strlen(root->id)) && res->id[strlen(root->id)] == '-';
            for (size_t p = 0; !used && p < count; p++) used = names_text(parts[p]->args, 0, res->id);
            if (!used) continue;
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "op"); argand_json_write_text(w, res->op);
            argand_json_write_key(w, "id");
            ArgandJson *idj = NULL;
            /* An id is A-Z a-z 0-9 _ - ., so it is a JSON string as it is. */
            char *quoted = built(s, "\"%s\"", res->id);
            if (!quoted) r = ARGAND_RESULT_ALLOCATION_FAILED;
            else if (!argand_json_parse(argand_allocator_arg(&s->allocator), (ArgandByteView){quoted, strlen(quoted)}, NULL, &idj, NULL)) { r = write_tokens(&making, w, idj, 0); argand_json_destroy(idj); }
            name_free(s, quoted);
            for (uint32_t key = argand_json_first(res->args, 0); key != ARGAND_JSON_NONE && !r; key = argand_json_after(res->args, 0, key)) {
                if (argand_json_string_equal(res->args, key, "id") || argand_json_string_equal(res->args, key, "op")) continue;
                char *name = decoded(s, res->args, key);
                if (!name) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
                argand_json_write_key(w, name);
                name_free(s, name);
                r = write_tokens(&making, w, res->args, key + 1);
            }
            argand_json_write_end(w);
        }
        for (size_t p = 0; !r && p < count; p++) {
            const Element *e = parts[p];
            argand_json_write_begin(w, '{');
            argand_json_write_key(w, "op"); argand_json_write_text(w, e->op);
            for (uint32_t key = argand_json_first(e->args, 0); key != ARGAND_JSON_NONE && !r; key = argand_json_after(e->args, 0, key)) {
                /* The root takes its place from place. */
                if (e == root && argand_json_string_equal(e->args, key, "parent")) continue;
                char *name = decoded(s, e->args, key);
                if (!name) { r = ARGAND_RESULT_ALLOCATION_FAILED; break; }
                argand_json_write_key(w, name);
                name_free(s, name);
                r = write_tokens(&making, w, e->args, key + 1);
            }
            argand_json_write_end(w);
        }
        argand_json_write_end(w);
        if (!r) r = argand_json_writer_status(w);
    }
    ArgandJson *made = NULL;
    if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(w), &s->options.packs.document, &made, NULL);
    argand_heap_free(&s->allocator, (void *)parts);

    /* Parameters: a field of a part, at its value now. */
    const uint32_t params = argand_json_field(q, 0, "params");
    if (!r && params != ARGAND_JSON_NONE && !is_type(q, params, ARGAND_JSON_OBJECT)) r = scene_fail(s, "$.params", "Object required");
    for (uint32_t key = r ? ARGAND_JSON_NONE : argand_json_first(q, params); key != ARGAND_JSON_NONE && !r; key = argand_json_after(q, params, key)) {
        char *param = name_at(s, q, key), where[160];
        snprintf(where, sizeof where, ".params.%s", param ? param : "?");
        if ((r = check_name(&k, key, where, true))) { name_free(s, param); break; }
        static const char *const param_members[] = {"part", "field", "help"};
        char *part = name_at(s, q, argand_json_field(q, key + 1, "part")), *field = name_at(s, q, argand_json_field(q, key + 1, "field"));
        const uint32_t command = part ? command_with_id_in(made, 0, part) : ARGAND_JSON_NONE;
        if (!is_type(q, key + 1, ARGAND_JSON_OBJECT) || (r = check_members(&k, key + 1, param_members, 3, where))) r = r ? r : check_fail(&k, where, "{\"part\", \"field\"} required");
        else if (command == ARGAND_JSON_NONE) r = check_fail(&k, where, "part: an id of the component ($id or $id-...) required");
        else if (!field || at_path(made, command, field) == ARGAND_JSON_NONE) r = check_fail(&k, where, "field: a field the part has required");
        name_free(s, param);
        name_free(s, part);
        name_free(s, field);
    }

    /* The component, written out; with a base, only what differs. */
    if (!r) {
        argand_json_writer_reset(out);
        argand_json_write_begin(out, '{');
        argand_json_write_key(out, "name"); argand_json_write_text(out, m.name);
        argand_json_write_key(out, "title");
        if (m.title != ARGAND_JSON_NONE) argand_json_write_raw(out, argand_json_span(q, m.title)); else argand_json_write_text(out, m.name);
        argand_json_write_key(out, "description");
        if (m.description != ARGAND_JSON_NONE) argand_json_write_raw(out, argand_json_span(q, m.description));
        else { char text[160]; snprintf(text, sizeof text, "A %s made from the screen, with what is inside it.", root->op); argand_json_write_text(out, text); }
        argand_json_write_key(out, "size");
        argand_json_write_begin(out, '['); argand_json_write_integer(out, columns); argand_json_write_integer(out, rows); argand_json_write_end(out);
        if (params != ARGAND_JSON_NONE && argand_json_token(q, params)->count) {
            argand_json_write_key(out, "params");
            argand_json_write_begin(out, '{');
            for (uint32_t key = argand_json_first(q, params); key != ARGAND_JSON_NONE; key = argand_json_after(q, params, key)) {
                char *param = name_at(s, q, key), *part = name_at(s, q, argand_json_field(q, key + 1, "part")), *field = name_at(s, q, argand_json_field(q, key + 1, "field"));
                if (param && part && field) {
                    argand_json_write_key(out, param);
                    argand_json_write_begin(out, '{');
                    argand_json_write_key(out, "default");
                    argand_json_write_raw(out, argand_json_span(made, at_path(made, command_with_id_in(made, 0, part), field)));
                    const uint32_t help = argand_json_field(q, key + 1, "help");
                    if (help != ARGAND_JSON_NONE) { argand_json_write_key(out, "help"); argand_json_write_raw(out, argand_json_span(q, help)); }
                    argand_json_write_end(out);
                }
                name_free(s, param); name_free(s, part); name_free(s, field);
            }
            argand_json_write_end(out);
        }
        /* Each part with the fields that are parameters written as their tokens. */
        ArgandJsonWriter *withp = NULL;
        ArgandJson *shown = NULL;
        r = argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &withp);
        if (!r) {
            argand_json_write_begin(withp, '[');
            for (uint32_t c = argand_json_first(made, 0); c != ARGAND_JSON_NONE && !r; c = argand_json_after(made, 0, c)) {
                ArgandJson *now = NULL;
                const ArgandJson *cur = made;
                uint32_t cur_at = c;
                for (uint32_t key = argand_json_first(q, params); key != ARGAND_JSON_NONE && !r; key = argand_json_after(q, params, key)) {
                    char *param = name_at(s, q, key), *part = name_at(s, q, argand_json_field(q, key + 1, "part")), *field = name_at(s, q, argand_json_field(q, key + 1, "field"));
                    if (param && part && field && argand_json_string_equal(cur, argand_json_field(cur, cur_at, "id"), part)) {
                        const size_t room = strlen(param) + 4;
                        char *token = (char *)argand_heap_alloc(&s->allocator, room);
                        ArgandJsonWriter *one = NULL;
                        if (token) snprintf(token, room, "$(%s)", param);
                        r = token ? argand_json_writer_create(argand_allocator_arg(&s->allocator), 0, &one) : ARGAND_RESULT_ALLOCATION_FAILED;
                        if (!r) r = write_replaced(s, one, cur, cur_at, field, token);
                        ArgandJson *next = NULL;
                        if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(one), &s->options.packs.document, &next, NULL);
                        argand_json_writer_destroy(one);
                        name_free(s, token);
                        if (!r) { argand_json_destroy(now); now = next; cur = now; cur_at = 0; }
                    }
                    name_free(s, param); name_free(s, part); name_free(s, field);
                }
                if (!r) argand_json_write_raw(withp, argand_json_span(cur, cur_at));
                argand_json_destroy(now);
            }
            argand_json_write_end(withp);
            if (!r) r = argand_json_writer_status(withp);
            if (!r) r = argand_json_parse(argand_allocator_arg(&s->allocator), argand_json_writer_view(withp), &s->options.packs.document, &shown, NULL);
        }
        argand_json_writer_destroy(withp);
        if (!r && !m.base_pack) {
            argand_json_write_key(out, "commands");
            argand_json_write_raw(out, argand_json_span(shown, 0));
        } else if (!r) {
            /* The base, worked out, its parameters at their defaults, is what the parts are compared with. */
            const ScenePack *bp = find_pack(s, m.base_pack);
            const uint32_t bc = bp ? component_named(bp->json, m.base_name) : ARGAND_JSON_NONE;
            ArgandJson *at_defaults = NULL;
            if (bc == ARGAND_JSON_NONE) r = scene_fail(s, "$.base", "No registered component of that name");
            else {
                const Resolved b = {bp->json, bc, NULL};
                r = base_at_defaults(s, &b, &at_defaults);
            }
            if (!r) {
                argand_json_write_key(out, "base");
                argand_json_write_begin(out, '{');
                argand_json_write_key(out, "pack"); argand_json_write_text(out, m.base_pack);
                argand_json_write_key(out, "component"); argand_json_write_text(out, m.base_name);
                argand_json_write_end(out);
                bool any = false;
                for (uint32_t c = argand_json_first(at_defaults, 0); c != ARGAND_JSON_NONE; c = argand_json_after(at_defaults, 0, c)) {
                    char *id = name_at(s, at_defaults, argand_json_field(at_defaults, c, "id"));
                    const uint32_t mine = id ? command_with_id_in(shown, 0, id) : ARGAND_JSON_NONE;
                    if (mine != ARGAND_JSON_NONE && !argand_json_equal(at_defaults, c, shown, mine)) {
                        if (!any) { argand_json_write_key(out, "parts"); argand_json_write_begin(out, '{'); any = true; }
                        argand_json_write_key(out, id);
                        write_difference(s, out, at_defaults, c, shown, mine, true);
                    }
                    name_free(s, id);
                }
                if (any) argand_json_write_end(out);
                any = false;
                for (uint32_t c = argand_json_first(at_defaults, 0); c != ARGAND_JSON_NONE; c = argand_json_after(at_defaults, 0, c)) {
                    char *id = name_at(s, at_defaults, argand_json_field(at_defaults, c, "id"));
                    if (id && command_with_id_in(shown, 0, id) == ARGAND_JSON_NONE) {
                        if (!any) { argand_json_write_key(out, "without"); argand_json_write_begin(out, '['); any = true; }
                        argand_json_write_text(out, id);
                    }
                    name_free(s, id);
                }
                if (any) argand_json_write_end(out);
                any = false;
                for (uint32_t c = argand_json_first(shown, 0); c != ARGAND_JSON_NONE; c = argand_json_after(shown, 0, c)) {
                    char *id = name_at(s, shown, argand_json_field(shown, c, "id"));
                    if (id && command_with_id_in(at_defaults, 0, id) == ARGAND_JSON_NONE) {
                        if (!any) { argand_json_write_key(out, "commands"); argand_json_write_begin(out, '['); any = true; }
                        argand_json_write_raw(out, argand_json_span(shown, c));
                    }
                    name_free(s, id);
                }
                if (any) argand_json_write_end(out);
            }
            argand_json_destroy(at_defaults);
        }
        argand_json_destroy(shown);
        static const char *const kept[] = {"rules", "hidden"};
        for (size_t i = 0; !r && i < 2; i++) {
            const uint32_t at = argand_json_field(q, 0, kept[i]);
            if (at == ARGAND_JSON_NONE) continue;
            argand_json_write_key(out, kept[i]);
            r = write_tokens(&making, out, q, at);
        }
        argand_json_write_end(out);
        if (!r) r = argand_json_writer_status(out);
    }
    argand_json_destroy(made);
    argand_json_writer_destroy(w);
    name_free(s, m.element); name_free(s, m.name); name_free(s, m.palette); name_free(s, m.base_pack); name_free(s, m.base_name);
    argand_json_destroy(q);
    return r;
}
