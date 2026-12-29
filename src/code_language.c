/* The languages that code is colored in, and the scanner that does it. The scanner knows words, strings, comments and
 * numbers, and nothing of a grammar, so every line costs about its length. */
#include <argand/code.h>

#include <string.h>

#define L(text) {text, sizeof(text) - 1}

static const ArgandCodeLanguage languages[] = {
    {.names = L("c h cc cpp cxx c++ hpp hh objc m"),
     .keywords = L("auto break case catch class const const_cast constexpr continue default delete do dynamic_cast else enum explicit export extern final for "
                   "friend goto if inline namespace new noexcept operator override private protected public register reinterpret_cast restrict return "
                   "sizeof static static_assert static_cast struct switch template this throw try typedef typename union using virtual volatile while "
                   "_Alignas _Alignof _Atomic _Generic _Noreturn _Static_assert _Thread_local"),
     .types = L("bool char char16_t char32_t double float int int8_t int16_t int32_t int64_t intptr_t long ptrdiff_t short signed size_t ssize_t "
                "uint8_t uint16_t uint32_t uint64_t uintptr_t unsigned void wchar_t _Bool _Complex FILE"),
     .constants = L("NULL nullptr true false EOF stdin stdout stderr"),
     .comments = L("//"), .comment_pairs = L("/* */"), .strings = L("\" \""), .characters = L("'"), .marks = L("#"), .capital_types = true},
    {.names = L("go golang"),
     .keywords = L("break case chan const continue default defer else fallthrough for func go goto if import interface map package range return "
                   "select struct switch type var"),
     .types = L("any bool byte comparable complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 "
                "uint32 uint64 uintptr"),
     .constants = L("true false nil iota"),
     .comments = L("//"), .comment_pairs = L("/* */"), .strings = L("\" \""), .raw_strings = L("` `"), .characters = L("'")},
    {.names = L("python py python3 pyi"),
     .keywords = L("and as assert async await break case class continue def del elif else except finally for from global if import in is lambda "
                   "match nonlocal not or pass raise return try while with yield"),
     .types = L("bool bytes bytearray complex dict float frozenset int list object set str tuple type"),
     .constants = L("True False None self cls NotImplemented __name__"),
     .comments = L("#"), .strings = L("\" \" ' '"), .long_strings = L("\"\"\" \"\"\" ''' '''"), .marks = L("@"), .capital_types = true},
    {.names = L("rust rs"),
     .keywords = L("as async await break const continue crate dyn else enum extern fn for if impl in let loop match mod move mut pub ref return "
                   "self static struct super trait type unsafe use where while"),
     .types = L("bool char f32 f64 i8 i16 i32 i64 i128 isize str u8 u16 u32 u64 u128 usize Self"),
     .constants = L("true false None Some Ok Err"),
     .comments = L("//"), .comment_pairs = L("/* */"), .long_strings = L("\" \""), .raw_strings = L("r#\" \"# r\" \""), .characters = L("'"),
     .marks = L("#! '"), .nested_comments = true, .capital_types = true},
    {.names = L("typescript ts tsx javascript js jsx mjs cjs mts node"),
     .keywords = L("abstract as async await break case catch class const continue debugger declare default delete do else enum export extends "
                   "finally for from function get if implements import in infer instanceof interface keyof let namespace new of private protected "
                   "public readonly return satisfies set static super switch throw try type typeof var void while with yield"),
     .types = L("any bigint boolean never number object string symbol unknown"),
     .constants = L("true false null undefined NaN Infinity this globalThis"),
     .comments = L("//"), .comment_pairs = L("/* */"), .strings = L("\" \" ' '"), .long_strings = L("` `"), .marks = L("@"), .capital_types = true},
    {.names = L("json jsonc json5"), .constants = L("true false null"),
     .comments = L("//"), .comment_pairs = L("/* */"), .strings = L("\" \""), .keys = true},
    {.names = L("shell sh bash zsh fish console shellscript"),
     .keywords = L("break case continue do done elif else esac exit export fi for function if in local readonly return select set shift source "
                   "then trap unset until while"),
     .constants = L("true false"),
     .comments = L("#"), .long_strings = L("\" \""), .raw_strings = L("' '"), .marks = L("$ -- -")},
    {.names = L("yaml yml"), .constants = L("true false null yes no on off"), .comments = L("#"), .strings = L("\" \" ' '"), .marks = L("& *"), .keys = true},
    {.names = L("toml ini cfg conf"), .constants = L("true false"), .comments = L("# ;"), .strings = L("\" \" ' '"),
     .long_strings = L("\"\"\" \"\"\""), .raw_strings = L("''' '''")},
    {.names = L("sql"),
     .keywords = L("add all alter and as asc begin between by case check column commit constraint create cross default delete desc distinct drop else end "
                   "exists foreign from full group having if in index inner insert intersect into is join key left like limit not offset on or order "
                   "outer primary references replace returning right rollback select set table then transaction trigger union unique update using "
                   "values view when where with"),
     .types = L("bigint binary blob boolean char character date decimal double float int integer interval json numeric real serial smallint text time "
                "timestamp uuid varchar"),
     .constants = L("true false null"), .comments = L("--"), .comment_pairs = L("/* */"), .raw_strings = L("' '"), .strings = L("\" \""), .any_case = true},
};

size_t argand_code_language_count(void) { return sizeof languages / sizeof *languages; }

ArgandResult argand_code_language_at(size_t index, ArgandCodeLanguage *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= argand_code_language_count()) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = languages[index];
    return ARGAND_RESULT_OK;
}

/* ---- lists ---- */

/* The next item of a list; empty at its end. */
static ArgandByteView item(ArgandByteView list, size_t *at)
{
    while (*at < list.count && list.data[*at] == ' ') ++*at;
    const size_t first = *at;
    while (*at < list.count && list.data[*at] != ' ') ++*at;
    return (ArgandByteView){list.data ? list.data + first : NULL, *at - first};
}

static char small(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same(ArgandByteView a, ArgandByteView b, bool any_case)
{
    if (a.count != b.count) return false;
    for (size_t i = 0; i < a.count; ++i)
        if (any_case ? small(a.data[i]) != small(b.data[i]) : a.data[i] != b.data[i]) return false;
    return true;
}

static bool listed(ArgandByteView list, ArgandByteView word, bool any_case)
{
    ArgandByteView next;
    for (size_t at = 0; (next = item(list, &at)).count;)
        if (same(next, word, any_case)) return true;
    return false;
}

ArgandResult argand_code_language_find(const ArgandCodeLanguage *own, size_t count, ArgandByteView name, ArgandCodeLanguage *out)
{
    if (!out || (count && !own) || (name.count && !name.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < count; ++i)
        if (listed(own[i].names, name, true)) return *out = own[i], ARGAND_RESULT_OK;
    for (size_t i = 0; i < argand_code_language_count(); ++i)
        if (listed(languages[i].names, name, true)) return *out = languages[i], ARGAND_RESULT_OK;
    return ARGAND_RESULT_OUT_OF_RANGE;
}

/* ---- the scanner ---- */

static bool starts(ArgandByteView line, size_t at, ArgandByteView with)
{
    return with.count && line.count - at >= with.count && !memcmp(line.data + at, with.data, with.count);
}

/* The longest item that the line goes on with: """ before ". In a list of pairs, what it is closed by, and where in the
 * list the pair stands, from 1. */
static ArgandByteView opens(ArgandByteView list, bool pairs, ArgandByteView line, size_t at, ArgandByteView *closes, uint32_t *place)
{
    ArgandByteView found = {0}, next;
    uint32_t nth = 0;
    for (size_t from = 0; (next = item(list, &from)).count;) {
        const ArgandByteView end = pairs ? item(list, &from) : (ArgandByteView){0};
        ++nth;
        if (next.count <= found.count || !starts(line, at, next)) continue;
        found = next;
        if (closes) *closes = end;
        if (place) *place = nth;
    }
    return found;
}

static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool capital(char c) { return c >= 'A' && c <= 'Z'; }
/* Letters outside ASCII are taken for part of a word. */
static bool letter(char c) { return (c >= 'a' && c <= 'z') || capital(c) || c == '_' || (unsigned char)c >= 128; }

static size_t word_end(ArgandByteView line, size_t at)
{
    while (at < line.count && (letter(line.data[at]) || digit(line.data[at]))) ++at;
    return at;
}

static size_t skip_spaces(ArgandByteView line, size_t at)
{
    while (at < line.count && (line.data[at] == ' ' || line.data[at] == '\t')) ++at;
    return at;
}

/* 12, 0x1F, 1_000, 2.5e-3, 10ms: digits and what hangs on them. */
static size_t number_end(ArgandByteView line, size_t at)
{
    const bool hex = line.data[at] == '0' && at + 1 < line.count && small(line.data[at + 1]) == 'x';
    for (++at; at < line.count; ++at) {
        const char c = line.data[at];
        if (letter(c) || digit(c)) continue;
        if (c == '.' && at + 1 < line.count && digit(line.data[at + 1])) continue;
        if ((c == '+' || c == '-') && !hex && small(line.data[at - 1]) == 'e' && at + 1 < line.count && digit(line.data[at + 1])) continue;
        break;
    }
    return at;
}

/* What can be open at the end of a line: a kind of pair, and which of its list. */
enum { OPEN_COMMENT = 1, OPEN_LONG, OPEN_RAW, OPEN_KINDS };

static ArgandByteView pair_list(const ArgandCodeLanguage *language, uint32_t kind)
{
    return kind == OPEN_COMMENT ? language->comment_pairs : kind == OPEN_LONG ? language->long_strings : language->raw_strings;
}

/* The nth pair of a list; false if it has none. */
static bool pair_at(ArgandByteView list, uint32_t nth, ArgandByteView *open, ArgandByteView *close)
{
    size_t at = 0;
    do {
        *open = item(list, &at);
        *close = item(list, &at);
    } while (--nth && close->count);
    return close->count != 0;
}

/* From inside a pair to past its end, or to the end of the line with *state saying what is open. */
static size_t inside(const ArgandCodeLanguage *language, ArgandByteView line, size_t at, uint32_t kind, uint32_t nth, uint32_t depth, ArgandCodeState *state)
{
    ArgandByteView open, close;
    *state = (ArgandCodeState){0};
    if (!pair_at(pair_list(language, kind), nth, &open, &close)) return at;
    while (at < line.count) {
        if (kind == OPEN_LONG && line.data[at] == '\\') at += at + 1 < line.count ? 2 : 1;
        else if (starts(line, at, close)) {
            at += close.count;
            if (!--depth) return at;
        } else if (kind == OPEN_COMMENT && language->nested_comments && starts(line, at, open)) {
            at += open.count;
            if (depth < UINT32_MAX) ++depth;
        } else ++at;
    }
    *state = (ArgandCodeState){(nth - 1) * OPEN_KINDS + kind, depth};
    return line.count;
}

/* A string of one line. Without its end it goes to the end of the line. */
static size_t string_end(ArgandByteView line, size_t at, ArgandByteView close)
{
    while (at < line.count) {
        if (line.data[at] == '\\') at += at + 1 < line.count ? 2 : 1;
        else if (starts(line, at, close)) return at + close.count;
        else ++at;
    }
    return line.count;
}

/* One character between two marks, or an escape such as \n, \x7f or \u{1F600}; zero if it is something else. */
static size_t character_end(ArgandByteView line, size_t at, ArgandByteView mark)
{
    size_t in = at + mark.count;
    if (in >= line.count) return 0;
    if (line.data[in] == '\\') {
        const size_t limit = line.count - in > 12 ? in + 12 : line.count;
        for (in += 2; in < limit && !starts(line, in, mark);) ++in;
    } else {
        uint32_t scalar;
        if (starts(line, in, mark) || argand_utf8_decode(line, &in, &scalar) != ARGAND_RESULT_OK) return 0;
    }
    return in < line.count && starts(line, in, mark) ? in + mark.count : 0;
}

static ArgandCodeKind word_kind(const ArgandCodeLanguage *language, ArgandByteView line, size_t from, size_t to)
{
    const ArgandByteView word = {line.data + from, to - from};
    const bool any = language->any_case;
    if (listed(language->keywords, word, any)) return ARGAND_CODE_KEYWORD;
    if (listed(language->types, word, any)) return ARGAND_CODE_TYPE;
    if (listed(language->constants, word, any)) return ARGAND_CODE_CONSTANT;
    if (to < line.count && line.data[to] == '(') return ARGAND_CODE_FUNCTION;
    if (language->capital_types && capital(word.data[0]))
        for (size_t i = 1; i < word.count; ++i)
            if (word.data[i] >= 'a' && word.data[i] <= 'z') return ARGAND_CODE_TYPE;
    return ARGAND_CODE_PLAIN;
}

/* What begins at this byte, and where it ends. PLAIN with *end unchanged: nothing but this byte. */
static ArgandCodeKind piece(const ArgandCodeLanguage *language, ArgandByteView line, size_t at, size_t *end, ArgandCodeState *state)
{
    const char c = line.data[at];
    ArgandByteView close = {0}, found;
    uint32_t nth = 0;
    if (letter(c) || digit(c)) {
        /* r"..." begins like a word. */
        if ((found = opens(language->raw_strings, true, line, at, &close, &nth)).count) {
            *end = inside(language, line, at + found.count, OPEN_RAW, nth, 1, state);
            return ARGAND_CODE_STRING;
        }
        *end = digit(c) ? number_end(line, at) : word_end(line, at);
        return digit(c) ? ARGAND_CODE_NUMBER : word_kind(language, line, at, *end);
    }
    if (opens(language->comments, false, line, at, NULL, NULL).count) {
        *end = line.count;
        return ARGAND_CODE_COMMENT;
    }
    if ((found = opens(language->comment_pairs, true, line, at, &close, &nth)).count) {
        *end = inside(language, line, at + found.count, OPEN_COMMENT, nth, 1, state);
        return ARGAND_CODE_COMMENT;
    }
    if ((found = opens(language->long_strings, true, line, at, &close, &nth)).count) {
        *end = inside(language, line, at + found.count, OPEN_LONG, nth, 1, state);
        return ARGAND_CODE_STRING;
    }
    if ((found = opens(language->raw_strings, true, line, at, &close, &nth)).count) {
        *end = inside(language, line, at + found.count, OPEN_RAW, nth, 1, state);
        return ARGAND_CODE_STRING;
    }
    if ((found = opens(language->strings, true, line, at, &close, NULL)).count) {
        *end = string_end(line, at + found.count, close);
        const size_t next = skip_spaces(line, *end);
        return language->keys && next < line.count && line.data[next] == ':' ? ARGAND_CODE_NAME : ARGAND_CODE_STRING;
    }
    if ((found = opens(language->characters, false, line, at, NULL, NULL)).count) {
        const size_t to = character_end(line, at, found);
        if (to) return *end = to, ARGAND_CODE_STRING;
    }
    if ((found = opens(language->marks, false, line, at, NULL, NULL)).count) {
        const size_t to = word_end(line, at + found.count);
        /* a-b is no option, and x*y no anchor: the mark begins a word of its own. */
        const bool own = !at || !(letter(line.data[at - 1]) || digit(line.data[at - 1]) || line.data[at - 1] == ')');
        if (own && to > at + found.count) return *end = to, ARGAND_CODE_NAME;
    }
    return ARGAND_CODE_PLAIN;
}

bool argand_code_next(const ArgandCodeLanguage *language, ArgandByteView line, size_t *at, ArgandCodeState *state, ArgandCodeRun *out)
{
    if (!at || !state || !out || *at >= line.count || !line.data) return false;
    const size_t first = *at;
    if (!language) {
        *at = line.count;
        *out = (ArgandCodeRun){{first, line.count}, ARGAND_CODE_PLAIN};
        return true;
    }
    if (state->open) {
        const uint32_t kind = state->open % OPEN_KINDS, nth = state->open / OPEN_KINDS + 1;
        const size_t end = kind ? inside(language, line, first, kind, nth, state->depth ? state->depth : 1, state) : first;
        if (end > first) {
            *at = end;
            *out = (ArgandCodeRun){{first, end}, kind == OPEN_COMMENT ? ARGAND_CODE_COMMENT : ARGAND_CODE_STRING};
            return true;
        }
        *state = (ArgandCodeState){0};
    }
    /* Plain pieces that follow each other are one. */
    size_t begin = first;
    while (begin < line.count) {
        size_t end = begin + 1;
        ArgandCodeState after = *state;
        const ArgandCodeKind kind = piece(language, line, begin, &end, &after);
        if (kind != ARGAND_CODE_PLAIN) {
            if (begin > first) break;
            *state = after;
            *at = end;
            *out = (ArgandCodeRun){{first, end}, kind};
            return true;
        }
        begin = end;
    }
    *at = begin;
    *out = (ArgandCodeRun){{first, begin}, ARGAND_CODE_PLAIN};
    return true;
}
