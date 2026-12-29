/* A line of hints, "n next   esc back", read as the keys it names (argand/focus.h). */
#include <argand/focus.h>
#include <argand/text.h>

#include "focus_internal.h"

#include <string.h>

enum { MOST_AT_ONCE = 32 };      /* The keys that one thing said may name. */

typedef struct Reader {
    ArgandByteView text;
    size_t end;                  /* of the part that is read */
} Reader;

static bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static bool digit(char c) { return c >= '0' && c <= '9'; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
static char at(const Reader *r, size_t i) { return i < r->end ? r->text.data[i] : ' '; }

static size_t letters(const Reader *r, size_t i)
{
    const size_t from = i;
    while (i < r->end && letter(r->text.data[i])) ++i;
    return i - from;
}

static bool is_word(const Reader *r, size_t i, size_t count, const char *word)
{
    if (strlen(word) != count) return false;
    for (size_t k = 0; k < count; ++k) if (lower(r->text.data[i + k]) != word[k]) return false;
    return true;
}

/* A key ends where a word would. */
static bool ends(const Reader *r, size_t i) { return strchr(" /:,;)", at(r, i)) != NULL; }

/* A key that is written with a sign of its own. Signs may stand side by side. */
static uint32_t sign(const Reader *r, size_t i, size_t *next)
{
    static const struct { uint32_t scalar, key; } signs[] = {
        {0x2190, ARGAND_KEY_LEFT}, {0x2191, ARGAND_KEY_UP}, {0x2192, ARGAND_KEY_RIGHT}, {0x2193, ARGAND_KEY_DOWN}, {0x21b5, ARGAND_KEY_ENTER},
        {0x23ce, ARGAND_KEY_ENTER}, {0x21e5, ARGAND_KEY_TAB}, {0x232b, ARGAND_KEY_BACKSPACE}, {0x2326, ARGAND_KEY_DELETE}, {0x2423, ' '}, {0x2212, '-'}};
    uint32_t scalar;
    *next = i;
    if (i >= r->end || argand_utf8_decode(r->text, next, &scalar) != ARGAND_RESULT_OK || scalar < 128) return 0;
    for (size_t k = 0; k < sizeof signs / sizeof *signs; ++k) if (signs[k].scalar == scalar) return signs[k].key;
    return 0;
}

static uint32_t modifier(const Reader *r, size_t i, size_t count)
{
    static const struct { const char *name; uint32_t held; } names[] = {
        {"ctrl", ARGAND_MOD_CONTROL}, {"control", ARGAND_MOD_CONTROL}, {"alt", ARGAND_MOD_ALT}, {"option", ARGAND_MOD_ALT}, {"shift", ARGAND_MOD_SHIFT}};
    for (size_t k = 0; k < sizeof names / sizeof *names; ++k) if (is_word(r, i, count, names[k].name)) return names[k].held;
    return 0;
}

static uint32_t named(const Reader *r, size_t i, size_t count)
{
    static const struct { const char *name; uint32_t key; } names[] = {
        {"up", ARGAND_KEY_UP}, {"down", ARGAND_KEY_DOWN}, {"left", ARGAND_KEY_LEFT}, {"right", ARGAND_KEY_RIGHT}, {"enter", ARGAND_KEY_ENTER}, {"return", ARGAND_KEY_ENTER},
        {"esc", ARGAND_KEY_ESCAPE}, {"escape", ARGAND_KEY_ESCAPE}, {"tab", ARGAND_KEY_TAB}, {"space", ' '}, {"delete", ARGAND_KEY_DELETE}, {"del", ARGAND_KEY_DELETE},
        {"backspace", ARGAND_KEY_BACKSPACE}, {"insert", ARGAND_KEY_INSERT}, {"home", ARGAND_KEY_HOME}, {"end", ARGAND_KEY_END}, {"pgup", ARGAND_KEY_PAGE_UP},
        {"pgdn", ARGAND_KEY_PAGE_DOWN}, {"pageup", ARGAND_KEY_PAGE_UP}, {"pagedown", ARGAND_KEY_PAGE_DOWN}};
    for (size_t k = 0; k < sizeof names / sizeof *names; ++k) if (is_word(r, i, count, names[k].name)) return names[k].key;
    return 0;
}

/* The key that begins here, if one does. */
static bool read_key(const Reader *r, size_t i, ArgandKeyHint *out)
{
    *out = (ArgandKeyHint){.begin = i};
    for (size_t count; (count = letters(r, i)) != 0 && (at(r, i + count) == '+' || at(r, i + count) == '-');) {
        const uint32_t held = modifier(r, i, count);
        if (!held) break;
        if (out->modifiers & held) return false;
        out->modifiers |= held;
        i += count + 1;
    }
    size_t next;
    const size_t word = letters(r, i);
    out->key = sign(r, i, &next);
    if (out->key) {
        if (out->key == '-' && !ends(r, next)) return false;
    } else if (word > 1) {
        out->key = named(r, i, word);
        next = i + word;
        if (!ends(r, next)) return false;
    } else if (word && lower(at(r, i)) == 'f' && digit(at(r, i + 1))) {
        uint32_t number = 0;
        for (next = i + 1; digit(at(r, next)) && number < 100; ++next) number = number * 10 + (uint32_t)(at(r, next) - '0');
        if (!number || number > 12 || !ends(r, next)) return false;
        out->key = ARGAND_KEY_F1 + number - 1;
    } else {
        const char c = lower(at(r, i));
        if (c <= ' ' || c > '~' || strchr("\"'(),;.", c)) return false;
        next = i + 1;
        const char last = lower(at(r, i + 2));
        if (at(r, next) == '-' && ((digit(c) && digit(last)) || (letter(c) && letter(last))) && ends(r, i + 3)) {
            if (last <= c) return false;
            out->more = (uint32_t)(last - c);
            next = i + 3;
        } else if (!ends(r, next)) return false;
        out->key = (uint32_t)c;
    }
    out->end = next;
    const ArgandEvent press = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = out->key, .modifiers = out->modifiers, .state = ARGAND_KEY_PRESS}};
    return out->key && argand_event_validate(&press) == ARGAND_RESULT_OK;
}

static size_t skip(const Reader *r, size_t i)
{
    while (i < r->end && r->text.data[i] == ' ') ++i;
    return i;
}

static bool next_key(const Reader *r, size_t i, bool any, ArgandKeyHint *out, bool *or_else);

/* "a palette", "i choose": a word, unless it stands alone, before a colon or among keys. */
static bool only_a_word(const Reader *r, const ArgandKeyHint *hint)
{
    if ((hint->key != 'a' && hint->key != 'i') || hint->modifiers || hint->more) return false;
    const size_t after = skip(r, hint->end);
    ArgandKeyHint other;
    bool or_else;
    return after < r->end && at(r, after) != ':' && !next_key(r, hint->end, true, &other, &or_else);
}

/* any: also one that is only a word. */
static bool key_here(const Reader *r, size_t i, bool any, ArgandKeyHint *out) { return read_key(r, i, out) && (any || !only_a_word(r, out)); }

/* Another key after one that ended at i: "a b", "a/b", "a, b", "a or b", or two signs side by side. or_else: an "or" is there. */
static bool next_key(const Reader *r, size_t i, bool any, ArgandKeyHint *out, bool *or_else)
{
    size_t next;
    *or_else = false;
    if (sign(r, i, &next)) return key_here(r, i, any, out);
    i = skip(r, i);
    if (at(r, i) == ',' || (at(r, i) == '/' && i < r->end)) i = skip(r, i + 1);
    size_t word = letters(r, i);
    if (is_word(r, i, word, "and") && at(r, i + word) == '/') word += 1 + letters(r, i + word + 1);
    if (is_word(r, i, word, "or") || is_word(r, i, word, "and") || is_word(r, i, word, "and/or")) {
        *or_else = true;
        i = skip(r, i + word);
    }
    return i < r->end && key_here(r, i, any, out);
}

/* One thing said: the keys it begins with, and what they do. */
static size_t read_part(const Reader *r, size_t i, ArgandKeyHint *keys)
{
    size_t count = 0;
    bool or_else = false;
    if (!key_here(r, i, false, &keys[0])) return 0;
    for (count = 1; count < MOST_AT_ONCE && at(r, keys[count - 1].end) != ':'; ++count)
        if (!next_key(r, keys[count - 1].end, false, &keys[count], &or_else)) break;
    /* The words belong to the last key, always after a colon, but not "or click", which is another way to do it. */
    ArgandKeyHint *last = &keys[count - 1];
    if (at(r, last->end) == ':' || (!or_else && at(r, last->end) != ',')) last->end = r->end;
    return count;
}

ArgandResult argand_key_hints(ArgandByteView text, ArgandKeyHint *out, size_t capacity, size_t *count)
{
    if (!count || (capacity && !out) || (text.count && !text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult valid = argand_utf8_validate(text, NULL);
    if (valid != ARGAND_RESULT_OK) return valid;
    *count = 0;
    for (size_t from = 0; from < text.count;) {
        /* A part ends at two spaces, at the end of a line, or at a dot or a bar between spaces. */
        size_t to = from, next = text.count;
        for (; to < text.count; ++to) {
            const char *at_to = text.data + to;
            const size_t left = text.count - to;
            if (*at_to == '\n' || *at_to == '\t') { next = to + 1; break; }
            if (*at_to != ' ') continue;
            if (left == 1 || at_to[1] == ' ') { next = to + 1; break; }
            const size_t mark = left > 2 && !memcmp(at_to + 1, "\xc2\xb7", 2) ? 2 : left > 3 && !memcmp(at_to + 1, "\xe2\x80\xa2", 3) ? 3 : at_to[1] == '|' ? 1 : 0;
            if (mark && (left == mark + 1 || at_to[mark + 1] == ' ')) { next = to + 1 + mark; break; }
        }
        const Reader part = {text, to};
        ArgandKeyHint keys[MOST_AT_ONCE];
        const size_t begin = skip(&part, from), found = begin < to ? read_part(&part, begin, keys) : 0;
        for (size_t i = 0; i < found; ++i, ++*count) if (*count < capacity) out[*count] = keys[i];
        from = next;
    }
    return ARGAND_RESULT_OK;
}

ArgandFocusStop argand_key_hint_stop(const ArgandKeyHint *hint, ArgandCellRect bounds)
{
    if (!hint) return (ArgandFocusStop){0};
    return (ArgandFocusStop){.bounds = bounds, .id = (int32_t)(hint->modifiers | hint->more << 16), .data = (int32_t)hint->key, .kind = ARGAND_STOP_KEY};
}
