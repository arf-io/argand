/* The events file of a program of several screens (docs/PROJECTS.md): what happens at which
 * time, so that two programs, or two runs of one, draw the same cells. */
#include "scene_project_internal.h"

#include <argand/clipboard.h>
#include <argand/text.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { SCRIPT_BYTES = 16 * 1024 * 1024, SCRIPT_LINES = 65536, SCRIPT_LAST_MS = 3600000 };

typedef enum Word {
    WORD_KEY, WORD_TEXT, WORD_PASTE, WORD_MOVE, WORD_DOWN, WORD_UP, WORD_CLICK, WORD_WHEEL,
    WORD_RAISE, WORD_SET, WORD_GO, WORD_WEBHOOK, WORD_ANSWER, WORD_FAULT, WORD_DUMP, WORD_COUNT
} Word;
static const char *const words[WORD_COUNT] = {
    "key", "text", "paste", "move", "down", "up", "click", "wheel", "raise", "set", "go", "webhook", "answer", "fault", "dump",
};

struct ScriptLine {
    ArgandTimeUs at;
    uint32_t number;               /* In the file, from 1. */
    Word word;
    char *name, *rest;             /* Inside the project's copy of the text. */
    size_t length;                 /* Of rest. */
    double value;
    uint32_t key, modifiers, button;
    bool held;
    int32_t x, y, dy;
};

/* The next word of a line, which is cut off there; "" at its end. */
static char *cut(char **at)
{
    char *start = *at + strspn(*at, " \t"), *end = start + strcspn(start, " \t");
    if (*end) *end++ = 0;
    *at = end + strspn(end, " \t");
    return start;
}

static bool whole(const char *text, int32_t *out)
{
    const bool below = *text == '-';
    int64_t value = 0;
    text += below;
    if (!*text) return false;
    for (; *text; text++) {
        if (*text < '0' || *text > '9' || (value = value * 10 + (*text - '0')) > 1000000) return false;
    }
    *out = (int32_t)(below ? -value : value);
    return true;
}

/* Milliseconds, to the microsecond. */
static bool moment(const char *text, ArgandTimeUs *out)
{
    ArgandTimeUs us = 0;
    int digits = 0, after = -1;
    for (; *text; text++) {
        if (*text == '.' && after < 0 && digits) { after = 0; continue; }
        if (*text < '0' || *text > '9' || after == 3) return false;
        if (after >= 0) after++;
        digits++;
        us = us * 10 + (ArgandTimeUs)(*text - '0');
        if (us > (ArgandTimeUs)SCRIPT_LAST_MS * 1000) return false;
    }
    if (!digits || after == 0) return false;
    for (after = after < 0 ? 0 : after; after < 3; after++) us *= 10;
    *out = us;
    return us <= (ArgandTimeUs)SCRIPT_LAST_MS * 1000;
}

static bool key_of(const char *name, uint32_t *key)
{
    static const struct { const char *name; uint32_t key; } named[] = {
        {"escape", ARGAND_KEY_ESCAPE}, {"enter", ARGAND_KEY_ENTER}, {"tab", ARGAND_KEY_TAB}, {"backspace", ARGAND_KEY_BACKSPACE},
        {"insert", ARGAND_KEY_INSERT}, {"delete", ARGAND_KEY_DELETE}, {"home", ARGAND_KEY_HOME}, {"end", ARGAND_KEY_END},
        {"pageup", ARGAND_KEY_PAGE_UP}, {"pagedown", ARGAND_KEY_PAGE_DOWN}, {"up", ARGAND_KEY_UP}, {"down", ARGAND_KEY_DOWN},
        {"left", ARGAND_KEY_LEFT}, {"right", ARGAND_KEY_RIGHT}, {"space", ' '}, {"f1", ARGAND_KEY_F1}, {"f2", ARGAND_KEY_F2},
        {"f3", ARGAND_KEY_F3}, {"f4", ARGAND_KEY_F4}, {"f5", ARGAND_KEY_F5}, {"f6", ARGAND_KEY_F6}, {"f7", ARGAND_KEY_F7},
        {"f8", ARGAND_KEY_F8}, {"f9", ARGAND_KEY_F9}, {"f10", ARGAND_KEY_F10}, {"f11", ARGAND_KEY_F11}, {"f12", ARGAND_KEY_F12},
    };
    for (size_t i = 0; i < sizeof named / sizeof *named; i++)
        if (!strcmp(name, named[i].name)) { *key = named[i].key; return true; }
    size_t offset = 0;
    const size_t length = strlen(name);
    return length && !argand_utf8_decode((ArgandByteView){name, length}, &offset, key) && offset == length && *key >= 0x20 && *key != 0x7f;
}

/* The words after a key or a place. */
static const char *extras(char *rest, ScriptLine *line)
{
    const bool key = line->word == WORD_KEY, button = line->word == WORD_DOWN || line->word == WORD_UP || line->word == WORD_CLICK;
    line->button = ARGAND_BUTTON_PRIMARY;
    for (char *w; *(w = cut(&rest));) {
        if (!strcmp(w, "ctrl")) line->modifiers |= ARGAND_MOD_CONTROL;
        else if (!strcmp(w, "shift")) line->modifiers |= ARGAND_MOD_SHIFT;
        else if (!strcmp(w, "alt")) line->modifiers |= ARGAND_MOD_ALT;
        else if (key && !strcmp(w, "held")) line->held = true;
        else if (button && !strcmp(w, "right")) line->button = ARGAND_BUTTON_SECONDARY;
        else return key ? "After a key come only ctrl, shift, alt and held" : button ? "After a place come only ctrl, shift, alt and right" : "After a place come only ctrl, shift and alt";
    }
    return NULL;
}

/* A number, and then the payload: either may be missing. */
static ArgandResult raised(ArgandSceneProject *p, ScriptLine *line)
{
    char *after = line->rest;
    size_t length = strcspn(after, " \t");
    if (!length || !strchr("-0123456789", *after)) return ARGAND_RESULT_OK;
    const ArgandResult r = argand_json_decimal((ArgandByteView){after, length}, &line->value);
    if (r) return scene_project_fail(p, r, "raise", "The number after the event is no number");
    after += length;
    line->rest = after + strspn(after, " \t");
    line->length = strlen(line->rest);
    return ARGAND_RESULT_OK;
}

/* What a source sends, written as a JSON string where it has more than one line. */
static ArgandResult unquoted(ArgandSceneProject *p, ScriptLine *line)
{
    if (line->rest[0] != '"' || p->sources[scene_project_find_source(p, line->name)].reads == READS_JSON) return ARGAND_RESULT_OK;
    ArgandJson *j = NULL;
    ArgandJsonError error = {0};
    ArgandResult r = argand_json_parse(argand_allocator_arg(&p->allocator), (ArgandByteView){line->rest, line->length}, NULL, &j, &error);
    if (!r && argand_json_token(j, 0)->type != ARGAND_JSON_STRING) r = ARGAND_RESULT_INVALID_ARGUMENT;
    /* It is never longer than what stands for it. */
    if (!r) r = argand_json_string(j, 0, line->rest, line->length + 1, &line->length);
    argand_json_destroy(j);
    return r ? scene_project_fail(p, r, "answer", error.message[0] ? error.message : "It is no JSON string") : r;
}

static const char *known(const ArgandSceneProject *p, const ScriptLine *line)
{
    if (line->word == WORD_SET) return scene_project_find_field(p, line->name) < 0 ? "No shared field has this id" : NULL;
    if (line->word != WORD_GO) return scene_project_find_source(p, line->name) < 0 ? "No connection has this id" : NULL;
    bool found = !strcmp(line->name, "back") || scene_project_find_screen(p, line->name) >= 0;
    for (size_t i = 0; i < p->move_count && !found; i++) found = !strcmp(p->moves[i].id, line->name);
    return found ? NULL : "No move and no screen has this id";
}

/* "at 1200 key b", without its end. */
static ArgandResult read_line(ArgandSceneProject *p, char *at, ScriptLine *line)
{
    if (strcmp(cut(&at), "at")) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "line", "It begins with \"at\", a time in milliseconds and a word, such as: at 1200 key b");
    if (!moment(cut(&at), &line->at)) return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "at", "The time is milliseconds, up to an hour, with at most three digits after the point");
    const char *word = cut(&at);
    for (line->word = 0; line->word < WORD_COUNT && strcmp(word, words[line->word]);) line->word++;
    if (line->word == WORD_COUNT)
        return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, word, "The words are key, text, paste, move, down, up, click, wheel, raise, set, go, webhook, answer, fault and dump");
    const char *why = NULL;
    switch (line->word) {
    case WORD_KEY:
        line->rest = cut(&at);
        line->length = strlen(line->rest);
        why = key_of(line->rest, &line->key) ? extras(at, line) : "It is one character, or a name such as enter, pageup or f1";
        break;
    case WORD_TEXT: case WORD_PASTE: case WORD_DUMP:
        line->rest = at;
        line->length = strlen(at);
        if (!line->length) why = line->word == WORD_DUMP ? "It names the file" : "There is nothing to type";
        break;
    case WORD_MOVE: case WORD_DOWN: case WORD_UP: case WORD_CLICK: case WORD_WHEEL:
        if (!whole(cut(&at), &line->x) || !whole(cut(&at), &line->y) || (line->word == WORD_WHEEL && !whole(cut(&at), &line->dy)))
            why = line->word == WORD_WHEEL ? "It is a column, a row and how far, all whole numbers" : "It is a column and a row, both whole numbers";
        else why = extras(at, line);
        break;
    case WORD_RAISE:
        line->name = cut(&at);
        line->rest = at;
        line->length = strlen(at);
        if (!scene_event_path(line->name) || !strncmp(line->name, "/project/", 9)) why = "It is no path of an event, such as /app/order-in";
        else return raised(p, line);
        break;
    default:
        line->name = cut(&at);
        line->rest = at;
        line->length = strlen(at);
        why = known(p, line);
        if (!why && (line->word == WORD_ANSWER || line->word == WORD_WEBHOOK)) return unquoted(p, line);
        if (!why && line->word == WORD_SET && !line->length) why = "The value is missing";
    }
    return why ? scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, word, why) : ARGAND_RESULT_OK;
}

void scene_project_script_clear(ArgandSceneProject *p)
{
    argand_heap_free(&p->allocator, p->script);
    argand_heap_free(&p->allocator, p->script_text);
    p->script = NULL;
    p->script_text = NULL;
    p->script_count = p->script_next = 0;
}

/* The failure that stands, with the line it was in. */
static ArgandResult in_line(ArgandSceneProject *p, ArgandResult r, uint32_t number)
{
    char why[sizeof p->error], where[32];
    memcpy(why, p->error[0] ? p->error : "There is no memory for it", p->error[0] ? sizeof why : sizeof "There is no memory for it");
    snprintf(where, sizeof where, "line %u", (unsigned)number);
    return scene_project_fail(p, r, where, why);
}

ArgandResult argand_scene_project_script(ArgandSceneProject *p, ArgandByteView text)
{
    if (!p || (!text.data && text.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    p->error[0] = 0;
    if (text.count > SCRIPT_BYTES) return scene_project_fail(p, ARGAND_RESULT_OUT_OF_RANGE, "events", "The file is larger than 16 MiB");
    if (text.count && (memchr(text.data, 0, text.count) || argand_utf8_validate(text, NULL)))
        return scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "events", "The file is no text in UTF-8");
    size_t lines = 1;
    for (size_t i = 0; i < text.count; i++) lines += ((const char *)text.data)[i] == '\n';
    if (lines > SCRIPT_LINES) return scene_project_fail(p, ARGAND_RESULT_OUT_OF_RANGE, "events", "The file has more than 65536 lines");
    char *copy = scene_project_copy(p, text);
    ScriptLine *script = argand_heap_zalloc(&p->allocator, lines * sizeof *script);
    ArgandResult r = copy && script ? ARGAND_RESULT_OK : scene_project_fail(p, ARGAND_RESULT_ALLOCATION_FAILED, "events", "There is no memory for it");
    size_t count = 0;
    uint32_t number = 0;
    for (char *at = copy, *end; !r && at; at = end) {
        end = strchr(at, '\n');
        if (end) *end++ = 0;
        const size_t length = strlen(at);
        if (length && at[length - 1] == '\r') at[length - 1] = 0;
        at += strspn(at, " \t");
        number++;
        if (!*at || *at == '#') continue;
        script[count].number = number;
        r = read_line(p, at, &script[count]);
        if (!r && count && script[count].at < script[count - 1].at) r = scene_project_fail(p, ARGAND_RESULT_INVALID_ARGUMENT, "at", "The time is before that of the line above");
        if (r) r = in_line(p, r, number);
        else count++;
    }
    if (r) {
        argand_heap_free(&p->allocator, copy);
        argand_heap_free(&p->allocator, script);
        return r;
    }
    scene_project_script_clear(p);
    p->script = script;
    p->script_text = copy;
    p->script_count = count;
    return ARGAND_RESULT_OK;
}

static ArgandResult input(ArgandSceneProject *p, const ArgandEvent *event, ArgandByteView text)
{
    const ArgandDispatchPolicy policy = {.traverse_focus = true, .clipboard = true};
    ArgandDispatchResult routed;
    ArgandResult r = argand_scene_project_dispatch(p, event, text, &policy, &routed);
    /* The key of a hint that was pressed comes after it, as a person's does. */
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    ArgandByteView types;
    while (!r && argand_scene_project_take_pressed_key(p, &key.data.key, &types)) r = argand_scene_project_dispatch(p, &key, types, &policy, &routed);
    return r;
}

static ArgandResult press(ArgandSceneProject *p, uint32_t key, uint32_t modifiers, bool held, ArgandByteView text)
{
    ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .at = p->now};
    event.data.key = (ArgandKeyInput){.key = key, .modifiers = modifiers, .state = held ? ARGAND_KEY_REPEAT : ARGAND_KEY_PRESS};
    const bool types = key < ARGAND_KEY_ESCAPE && !(modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT));
    return input(p, &event, types ? text : (ArgandByteView){0});
}

static ArgandResult point(ArgandSceneProject *p, ArgandEventKind kind, const ScriptLine *line)
{
    if (kind == ARGAND_EVENT_POINTER_DOWN) p->script_buttons |= line->button;
    else if (kind == ARGAND_EVENT_POINTER_UP) p->script_buttons &= ~line->button;
    ArgandEvent event = {.kind = kind, .at = p->now};
    event.data.pointer = (ArgandPointerInput){.id = 1, .position = {line->x, line->y}, .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : line->button,
                                              .pressed = p->script_buttons, .has_position = true, .modifiers = line->modifiers};
    return input(p, &event, (ArgandByteView){0});
}

static ArgandResult run_line(ArgandSceneProject *p, const ScriptLine *line)
{
    const ArgandByteView rest = {line->rest, line->length};
    ArgandEvent event = {.at = p->now};
    ArgandResult r = ARGAND_RESULT_OK;
    switch (line->word) {
    case WORD_KEY: return press(p, line->key, line->modifiers, line->held, line->key == ' ' ? (ArgandByteView){" ", 1} : rest);
    case WORD_TEXT:
        for (size_t at = 0; at < rest.count && !r;) {
            const size_t start = at;
            uint32_t scalar;
            r = argand_utf8_decode(rest, &at, &scalar);
            if (!r) r = press(p, scalar, 0, false, (ArgandByteView){line->rest + start, at - start});
        }
        return r;
    case WORD_PASTE:
        event.kind = ARGAND_EVENT_PASTE;
        event.data.text = rest;
        return input(p, &event, (ArgandByteView){0});
    case WORD_MOVE: return point(p, ARGAND_EVENT_POINTER_MOVE, line);
    case WORD_DOWN: return point(p, ARGAND_EVENT_POINTER_DOWN, line);
    case WORD_UP: return point(p, ARGAND_EVENT_POINTER_UP, line);
    case WORD_CLICK:
        r = point(p, ARGAND_EVENT_POINTER_MOVE, line);
        if (!r) r = point(p, ARGAND_EVENT_POINTER_DOWN, line);
        return r ? r : point(p, ARGAND_EVENT_POINTER_UP, line);
    case WORD_WHEEL:
        event.kind = ARGAND_EVENT_WHEEL;
        event.data.wheel = (ArgandWheelInput){.position = {line->x, line->y}, .dy = line->dy, .modifiers = line->modifiers};
        return input(p, &event, (ArgandByteView){0});
    case WORD_RAISE: return argand_scene_project_raise(p, line->name, line->value, rest);
    case WORD_SET: return argand_scene_project_set(p, line->name, rest);
    case WORD_GO: return argand_scene_project_go(p, line->name);
    case WORD_FAULT: return argand_scene_project_fault(p, line->name, line->length ? line->rest : "it did not answer");
    default: return argand_scene_project_deliver(p, line->name, rest);
    }
}

ArgandResult scene_project_script_run(ArgandSceneProject *p, ArgandTimeUs now)
{
    for (; p->script_next < p->script_count; p->script_next++) {
        const ScriptLine *line = &p->script[p->script_next];
        if (line->at > now || line->word == WORD_DUMP) break;
        /* Input goes to what was drawn last, and a program need not draw every frame. One that cannot be drawn says so
         * when it is. */
        const ArgandFrame *drawn;
        if (line->word <= WORD_WHEEL && !p->moving && p->shown_screen != p->screen) (void)argand_scene_render(p->screens[p->screen].scene, p->size, &drawn);
        const ArgandResult r = run_line(p, line);
        if (r) { p->script_next++; return in_line(p, r, line->number); }
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_scene_project_script_dump(ArgandSceneProject *p, ArgandByteView *path, bool *present)
{
    if (!p || !path || !present) return ARGAND_RESULT_INVALID_ARGUMENT;
    *path = (ArgandByteView){0};
    const ScriptLine *line = p->script_next < p->script_count ? &p->script[p->script_next] : NULL;
    if ((*present = line && line->word == WORD_DUMP && line->at <= p->now)) {
        *path = (ArgandByteView){line->rest, line->length};
        p->script_next++;
    }
    return ARGAND_RESULT_OK;
}

size_t argand_scene_project_script_left(const ArgandSceneProject *p) { return p ? p->script_count - p->script_next : 0; }
