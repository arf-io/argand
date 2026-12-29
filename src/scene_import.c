/* Reading a program's source for the scene commands in it (docs/SCENE.md,
 * "Importing a program"). The source is text from a stranger: it is lexed,
 * never compiled, run or evaluated. String literals are decoded as the
 * language would decode them, joined where the language joins them (C and
 * Python adjacent literals, Rust concat!, + in Go, Python and TypeScript),
 * and a part put together at run time (a format placeholder, a variable
 * spliced in, a template's ${...}) becomes a hole. A literal that reads as
 * scene JSON once its holes are set aside is a command, a list of them, a
 * scene document, live data or a component pack. */
#include "scene_internal.h"

#include <stdio.h>
#include <string.h>

typedef enum Lang { LANG_C, LANG_RUST, LANG_GO, LANG_PYTHON, LANG_TS } Lang;
static const char *const lang_names[] = {"c", "rust", "go", "python", "typescript"};

typedef enum Kind { K_STRING, K_IDENT, K_NUMBER, K_PUNCT, K_NEWLINE } Kind;

/* A part of a string's text: a range of the decoded pool, or a hole whose
 * expression is source (or format) text. */
typedef struct Piece {
    const char *expr;        /* hole: the expression as written */
    uint32_t from, to;       /* text: the pool range */
    uint32_t expr_length;
    uint32_t line;
    bool hole;
    char quote;              /* a hole whose value goes in quoted (%q, {:?}, !r) */
    bool named;              /* hole: a character given by its name (Python \N{...}) */
} Piece;

/* 24 bytes: the source is at most ARGAND_SCENE_IMPORT_BYTES, so offsets fit 32 bits. */
typedef struct Token {
    uint32_t from, to;       /* in the source */
    uint32_t line;
    uint32_t piece, pieces;  /* K_STRING: its pieces */
    uint8_t kind;
    char punct;
    bool alone;              /* an = that is not part of another operator (==, <=, +=, =>, ...) */
} Token;

typedef struct Mark { uint32_t at, line; } Mark;
typedef struct Comment { uint32_t from, to, line; } Comment;

/* The most names, literals and marks a file may hold, and the most string parts: past them it is refused. */
enum { TOKENS_MAX = 1 << 20, PIECES_MAX = 1 << 19, LINES_MAX = 1 << 20 };
/* The most members one object of a literal may have. */
enum { OBJECT_MEMBERS_MAX = 4096 };

/* A hole as placed in an assembled text. */
typedef struct Placed { size_t at; bool in_string; const Piece *piece; size_t mark; } Placed;   /* mark: where its character is */

typedef struct Import {
    ArgandScene *s;
    const ArgandAllocator *a;
    Lang lang;
    const char *name;
    const char *src;
    size_t n;
    bool failed;
    Token *tokens;
    size_t token_count, token_capacity;
    Piece *pieces;
    size_t piece_count, piece_capacity;
    char *pool;
    size_t pool_count, pool_capacity;
    Mark *marks;
    size_t mark_count, mark_capacity;
    Comment *comments;
    size_t comment_count, comment_capacity;
    /* One run of literals being assembled. */
    Piece *run;
    size_t run_count, run_capacity;
    char *text;
    size_t text_count, text_capacity;
    Mark *text_marks;
    size_t text_mark_count, text_mark_capacity;
    Placed *placed;
    size_t placed_count, placed_capacity;
    /* What is written. */
    ArgandJsonWriter *commands, *feeds, *packs, *screens, *unread, *assumed, *typed;
    size_t command_count, feed_count, pack_count, screens_count, unread_count, assumed_count, calls, typed_count;
    double size[2];
    bool sized;
    char *project;
    size_t project_length;
    uint32_t project_line;
    ArgandResult refused;
    /* Built once, so no lookup scans the file: the token after each open bracket's close; each name assigned in
     * the file, with how often and the first value; the C functions an op of the scene realizes. */
    uint32_t *match;
    struct Binding *bindings;
    size_t binding_capacity;
    bool bound;
    struct Realized *realized;
    size_t realized_capacity;
    /* The first code point of the private-use range a run's holes are written with, and the ranges the run's own
     * text holds (bits 1, 2, 4: U+E000, U+F0000, U+100000), so a hole is never taken for the file's own text. */
    uint32_t sentinel_base;
    unsigned sentinel_taken;
    /* Format placeholders made parts, each counted with the string parts against PIECES_MAX. */
    size_t format_parts;
    /* Notes past the most a list holds: how many, and from which line. */
    size_t unread_more, assumed_more;
    uint32_t unread_more_line, assumed_more_line;
    /* The last note written, so one is not written twice. */
    ArgandJsonWriter *last_list;
    uint32_t last_line;
    char last_what[400];
} Import;

static void refuse(Import *im, uint32_t line, const char *why);

static const ArgandJsonLimits import_limits = {.bytes = 64u << 20, .tokens = 1u << 20, .depth = 64};

/* ---- memory ---- */

static bool grow(Import *im, void **array, size_t *capacity, size_t count, size_t size)
{
    if (count < *capacity) return true;
    const size_t next = *capacity ? *capacity * 2 : 64;
    void *grown = argand_heap_resize(im->a, *array, next * size);
    if (!grown) { im->failed = true; return false; }
    *array = grown;
    *capacity = next;
    return true;
}

#define PUSH(im, array, count, capacity) grow((im), (void **)&(im)->array, &(im)->capacity, (im)->count, sizeof *(im)->array)

static void pool_put(Import *im, const char *bytes, size_t count, uint32_t line)
{
    if (!count) return;
    if (!im->mark_count || im->marks[im->mark_count - 1].line != line) {
        if (im->mark_count >= LINES_MAX) {
            refuse(im, line, "strings over more than 1048576 lines; the import reads programs of up to that many");
            return;
        }
        if (!PUSH(im, marks, mark_count, mark_capacity)) return;
        im->marks[im->mark_count++] = (Mark){(uint32_t)im->pool_count, line};
    }
    while (im->pool_count + count > im->pool_capacity) {
        const size_t next = im->pool_capacity ? im->pool_capacity * 2 : 4096;
        char *grown = (char *)argand_heap_resize(im->a, im->pool, next);
        if (!grown) { im->failed = true; return; }
        im->pool = grown;
        im->pool_capacity = next;
    }
    memcpy(im->pool + im->pool_count, bytes, count);
    im->pool_count += count;
}

static void pool_utf8(Import *im, uint32_t code, uint32_t line)
{
    char b[4];
    size_t n;
    if (code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) code = 0xfffd;
    if (code < 0x80) { b[0] = (char)code; n = 1; }
    else if (code < 0x800) { b[0] = (char)(0xc0 | code >> 6); b[1] = (char)(0x80 | (code & 63)); n = 2; }
    else if (code < 0x10000) { b[0] = (char)(0xe0 | code >> 12); b[1] = (char)(0x80 | (code >> 6 & 63)); b[2] = (char)(0x80 | (code & 63)); n = 3; }
    else { b[0] = (char)(0xf0 | code >> 18); b[1] = (char)(0x80 | (code >> 12 & 63)); b[2] = (char)(0x80 | (code >> 6 & 63)); b[3] = (char)(0x80 | (code & 63)); n = 4; }
    pool_put(im, b, n, line);
}

/* The last mark at or before a pool offset. */
static size_t mark_index(const Import *im, size_t at)
{
    size_t lo = 0, hi = im->mark_count;
    while (hi - lo > 1) {
        const size_t mid = (lo + hi) / 2;
        if (im->marks[mid].at <= at) lo = mid;
        else hi = mid;
    }
    return lo;
}

/* The source line of a pool offset. */
static uint32_t pool_line(const Import *im, size_t at)
{
    return im->mark_count ? im->marks[mark_index(im, at)].line : 1;
}

/* ---- names ---- */

/* A program or a file of an earlier version has other names: they are read here as well as today's. */
static bool starts(const char *text, size_t length, const char *with)
{
    const size_t n = strlen(with);
    return length >= n && !memcmp(text, with, n);
}

/* The lines around the project that an exported program carries. */
static bool is_mark(const char *text, size_t length, const char *which)
{
    static const char name[] = "argand-project-base64";
    const size_t n = sizeof name - 1;
    return starts(text, length, name) && length == n + strlen(which) && !memcmp(text + n, which, length - n);
}

static bool is_call(const char *text, size_t length) { return (length > 7 && starts(text, length, "argand_")); }

static bool is_package(const char *text, size_t length)
{
    return starts(text, length, "arf-io/argand");
}

/* ---- the lexer ---- */

static bool ident_start(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || c >= 0x80; }
static bool ident_char(unsigned char c) { return ident_start(c) || (c >= '0' && c <= '9'); }
static bool digit(char c) { return c >= '0' && c <= '9'; }

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void token_push(Import *im, Kind kind, char punct, size_t from, size_t to, uint32_t line)
{
    if (im->token_count >= TOKENS_MAX) {
        refuse(im, line, "more than 1048576 names, literals and marks; the import reads programs of up to that many");
        return;
    }
    if (!PUSH(im, tokens, token_count, token_capacity)) return;
    im->tokens[im->token_count++] = (Token){(uint32_t)from, (uint32_t)to, line, 0, 0, (uint8_t)kind, punct, false};
}

static const char parts_refusal[] = "more than 524288 parts of strings, format placeholders among them; the import reads programs of up to that many";

static Piece *piece_push(Import *im)
{
    if (im->piece_count + im->format_parts >= PIECES_MAX) {
        refuse(im, im->token_count ? im->tokens[im->token_count - 1].line : 1, parts_refusal);
        return NULL;
    }
    if (!PUSH(im, pieces, piece_count, piece_capacity)) return NULL;
    Piece *p = &im->pieces[im->piece_count++];
    memset(p, 0, sizeof *p);
    return p;
}

/* Text of the string being decoded goes to the pool; open_text starts a text piece. */
typedef struct Lexer { Import *im; size_t i; uint32_t line; size_t text_from; } Lexer;

static void close_text(Lexer *x)
{
    Import *im = x->im;
    if (im->pool_count > x->text_from) {
        Piece *p = piece_push(im);
        if (p) { p->from = x->text_from; p->to = im->pool_count; p->line = pool_line(im, x->text_from); }
    }
    x->text_from = im->pool_count;
}

static bool newline_at(const char *s, size_t n, size_t i, size_t *length)
{
    if (i < n && s[i] == '\n') { *length = 1; return true; }
    if (i + 1 < n && s[i] == '\r' && s[i + 1] == '\n') { *length = 2; return true; }
    return false;
}

/* One escape after a backslash at x->i (which points past the backslash), decoded into the pool. */
static void escape(Lexer *x)
{
    Import *im = x->im;
    const char *s = im->src;
    const size_t n = im->n;
    size_t nl;
    if (newline_at(s, n, x->i, &nl)) {
        /* A continued line: C, Python and TypeScript drop the break; Rust also the indentation after it. */
        x->i += nl;
        ++x->line;
        if (im->lang == LANG_RUST)
            while (x->i < n && (s[x->i] == ' ' || s[x->i] == '\t' || s[x->i] == '\n' || s[x->i] == '\r')) {
                if (s[x->i] == '\n') ++x->line;
                ++x->i;
            }
        return;
    }
    if (x->i >= n) return;
    const char c = s[x->i++];
    char out = 0;
    switch (c) {
    case 'n': out = '\n'; break;
    case 't': out = '\t'; break;
    case 'r': out = '\r'; break;
    case '0':
        if (im->lang == LANG_C || im->lang == LANG_PYTHON || im->lang == LANG_GO) {
            /* An octal escape of up to three digits. */
            unsigned value = 0, k = 0;
            --x->i;
            while (k < 3 && x->i < n && s[x->i] >= '0' && s[x->i] <= '7') { value = value * 8 + (unsigned)(s[x->i++] - '0'); ++k; }
            const char byte = (char)(value & 0xff);
            pool_put(im, &byte, 1, x->line);
            return;
        }
        out = 0;
        pool_put(im, &out, 1, x->line);
        return;
    case 'N':
        if (im->lang == LANG_PYTHON && x->i < n && s[x->i] == '{') {
            /* A character by its Unicode name: the import has no table of names, so it is set aside. */
            const size_t from = x->i - 2;
            while (x->i < n && s[x->i] != '}' && s[x->i] != '\n') ++x->i;
            if (x->i < n && s[x->i] == '}') ++x->i;
            close_text(x);
            Piece *p = piece_push(im);
            if (p) { p->hole = true; p->named = true; p->expr = s + from; p->expr_length = x->i - from; p->line = x->line; }
            x->text_from = im->pool_count;
            return;
        }
        pool_put(im, "\\N", 2, x->line);
        return;
    case 'a': out = 7; break;
    case 'b': out = 8; break;
    case 'f': out = 12; break;
    case 'v': out = 11; break;
    case '\\': case '\'': case '"': case '?': case '`': case '$': case '{': case '}': out = c; break;
    case 'x': {
        /* C reads every hex digit that follows; the others exactly two. */
        unsigned value = 0, k = 0;
        const unsigned most = im->lang == LANG_C ? 64 : 2;
        while (k < most && x->i < n && hex_value(s[x->i]) >= 0) { value = value * 16 + (unsigned)hex_value(s[x->i++]); ++k; }
        if (!k) { pool_put(im, "\\x", 2, x->line); return; }
        if (im->lang == LANG_TS || im->lang == LANG_RUST) pool_utf8(im, value, x->line);
        else { const char byte = (char)(value & 0xff); pool_put(im, &byte, 1, x->line); }
        return;
    }
    case 'u': case 'U': {
        uint32_t value = 0;
        if (x->i < n && s[x->i] == '{' && (im->lang == LANG_RUST || im->lang == LANG_TS)) {
            ++x->i;
            while (x->i < n && s[x->i] != '}') { if (hex_value(s[x->i]) >= 0) value = value * 16 + (uint32_t)hex_value(s[x->i]); ++x->i; }
            if (x->i < n) ++x->i;
            pool_utf8(im, value, x->line);
            return;
        }
        const unsigned want = c == 'U' ? 8 : 4;
        unsigned k = 0;
        while (k < want && x->i < n && hex_value(s[x->i]) >= 0) { value = value * 16 + (uint32_t)hex_value(s[x->i++]); ++k; }
        if (k < want) { pool_put(im, "\\", 1, x->line); pool_put(im, &c, 1, x->line); return; }
        /* A UTF-16 pair written as two escapes (TypeScript). */
        if (value >= 0xd800 && value <= 0xdbff && x->i + 5 < n && s[x->i] == '\\' && s[x->i + 1] == 'u') {
            uint32_t low = 0;
            bool ok = true;
            for (int d = 0; d < 4; ++d) { const int h = hex_value(s[x->i + 2 + (size_t)d]); if (h < 0) ok = false; else low = low * 16 + (uint32_t)h; }
            if (ok && low >= 0xdc00 && low <= 0xdfff) { value = 0x10000 + ((value - 0xd800) << 10) + (low - 0xdc00); x->i += 6; }
        }
        pool_utf8(im, value, x->line);
        return;
    }
    default:
        if (c >= '1' && c <= '7' && (im->lang == LANG_C || im->lang == LANG_PYTHON || im->lang == LANG_GO)) {
            unsigned value = 0, k = 0;
            --x->i;
            while (k < 3 && x->i < n && s[x->i] >= '0' && s[x->i] <= '7') { value = value * 8 + (unsigned)(s[x->i++] - '0'); ++k; }
            const char byte = (char)(value & 0xff);
            pool_put(im, &byte, 1, x->line);
            return;
        }
        /* Unknown: kept as written. */
        pool_put(im, "\\", 1, x->line);
        pool_put(im, &c, 1, x->line);
        return;
    }
    pool_put(im, &out, 1, x->line);
}

static void note(Import *im, ArgandJsonWriter *list, size_t *count, uint32_t line, const char *what_in);

/* How many notes, and typed calls, a list holds: the rest are counted. */
enum { LIST_MAX = 1000 };

/* How deep strings, templates and their ${...} may nest inside one hole before the rest of the file is that hole. */
enum { NEST_MAX = 256 };

/* The end of a hole's expression starting at i: the matching close brace at depth 0 (Python also stops at a
 * conversion ! or a format spec :). Strings and templates inside it are skipped, and a template's ${...} opens
 * another expression: kept on a stack, not by recursion. Deeper than NEST_MAX, the hole ends at the end of the
 * file, and a note says where. */
static size_t expression_end(Import *im, size_t i, uint32_t *line, bool python, size_t *expr_end, char *conversion)
{
    typedef struct Nest { char quote; bool triple; int depth; } Nest;   /* quote 0: an expression, with its bracket depth */
    const char *s = im->src;
    const size_t n = im->n;
    Nest stack[NEST_MAX];
    int top = 0;
    stack[0] = (Nest){0, false, 0};
    *expr_end = 0;
    *conversion = 0;
    const uint32_t first = *line;
    while (i < n) {
        const char c = s[i];
        Nest *t = &stack[top];
        if (!t->quote) {
            if (c == '\n') ++*line;
            if (c == '"' || c == '\'' || c == '`') {
                if (top + 1 >= NEST_MAX) break;
                const bool triple = im->lang == LANG_PYTHON && c != '`' && i + 2 < n && s[i + 1] == c && s[i + 2] == c;
                stack[++top] = (Nest){c, triple, 0};
                i += triple ? 3 : 1;
                continue;
            }
            if (c == '{' || c == '(' || c == '[') ++t->depth;
            else if ((c == ')' || c == ']') && t->depth) --t->depth;
            else if (c == '}') {
                if (!t->depth) {
                    if (!top) { if (!*expr_end) *expr_end = i; return i; }
                    --top;          /* the end of a template's ${...}: back in the template */
                    ++i;
                    continue;
                }
                --t->depth;
            } else if (python && !top && !t->depth && !*expr_end && c == '!' && i + 1 < n && s[i + 1] != '=') {
                *expr_end = i;
                *conversion = s[i + 1];
            } else if (python && !top && !t->depth && !*expr_end && c == ':') *expr_end = i;
            ++i;
            continue;
        }
        /* In a string or a template. */
        if (c == '\\') { i = i + 2 < n ? i + 2 : n; continue; }
        if (c == '\n') {
            ++*line;
            if (!t->triple && t->quote != '`') { --top; ++i; continue; }   /* an unterminated string ends at its line */
        }
        if (t->quote == '`' && c == '$' && i + 1 < n && s[i + 1] == '{') {
            if (top + 1 >= NEST_MAX) break;
            stack[++top] = (Nest){0, false, 0};
            i += 2;
            continue;
        }
        if (c == t->quote) {
            if (!t->triple) { --top; ++i; continue; }
            if (i + 2 < n && s[i + 1] == c && s[i + 2] == c) { --top; i += 3; continue; }
        }
        ++i;
    }
    if (i < n) {
        note(im, im->unread, &im->unread_count, first,
             "strings and templates nested more than 256 deep; the rest of the file is read as one computed part");
        for (; i < n; ++i) if (s[i] == '\n') ++*line;
    }
    if (!*expr_end) *expr_end = n;
    return n;
}

/* A string literal from x->i at its opening quote. raw: no escapes;
 * hashes: Rust raw string's #s; format: Python f-string or a TypeScript template. */
static void lex_string(Lexer *x, char quote, bool triple, bool raw, int hashes, bool format)
{
    Import *im = x->im;
    const char *s = im->src;
    const size_t n = im->n, from = x->i;
    const uint32_t line = x->line;
    const size_t first_piece = im->piece_count;
    x->i += triple ? 3 : 1;
    x->text_from = im->pool_count;
    for (;;) {
        if (x->i >= n) break;
        const char c = s[x->i];
        size_t nl;
        if (c == quote) {
            if (triple) {
                if (x->i + 2 < n && s[x->i + 1] == quote && s[x->i + 2] == quote) { x->i += 3; break; }
            } else if (hashes) {
                int k = 0;
                while (k < hashes && x->i + 1 + (size_t)k < n && s[x->i + 1 + (size_t)k] == '#') ++k;
                if (k == hashes) { x->i += 1 + (size_t)hashes; break; }
            } else { ++x->i; break; }
            pool_put(im, &c, 1, x->line);
            ++x->i;
            continue;
        }
        if (newline_at(s, n, x->i, &nl)) {
            /* Only these hold a line break; elsewhere it ends an unterminated literal. */
            const bool spans = triple || quote == '`' || (im->lang == LANG_RUST);
            if (!spans) break;
            pool_put(im, "\n", 1, x->line);
            x->i += nl;
            ++x->line;
            continue;
        }
        if (c == '\r' && quote == '`' && im->lang == LANG_GO) { ++x->i; continue; }
        if (c == '\\' && !raw) { ++x->i; escape(x); continue; }
        if (c == '\\' && raw && im->lang == LANG_PYTHON && x->i + 1 < n && (s[x->i + 1] == quote || s[x->i + 1] == '\\')) {
            /* A raw Python string keeps the backslash, and the quote after it does not end it. */
            pool_put(im, s + x->i, 2, x->line);
            x->i += 2;
            continue;
        }
        if (format && im->lang == LANG_TS && c == '$' && x->i + 1 < n && s[x->i + 1] == '{') {
            close_text(x);
            uint32_t at = x->line;
            size_t end;
            char conversion;
            const size_t close = expression_end(im, x->i + 2, &x->line, false, &end, &conversion);
            Piece *p = piece_push(im);
            if (p) { p->hole = true; p->expr = s + x->i + 2; p->expr_length = end - (x->i + 2); p->line = at; }
            x->i = close < n ? close + 1 : n;
            x->text_from = im->pool_count;
            continue;
        }
        if (format && im->lang == LANG_PYTHON && (c == '{' || c == '}')) {
            if (x->i + 1 < n && s[x->i + 1] == c) { pool_put(im, &c, 1, x->line); x->i += 2; continue; }
            if (c == '}') { pool_put(im, &c, 1, x->line); ++x->i; continue; }
            close_text(x);
            uint32_t at = x->line;
            size_t end;
            char conversion;
            const size_t close = expression_end(im, x->i + 1, &x->line, true, &end, &conversion);
            Piece *p = piece_push(im);
            if (p) { p->hole = true; p->expr = s + x->i + 1; p->expr_length = end - (x->i + 1); p->line = at; p->quote = conversion == 'r' ? 'r' : 0; }
            x->i = close < n ? close + 1 : n;
            x->text_from = im->pool_count;
            continue;
        }
        pool_put(im, &c, 1, x->line);
        ++x->i;
    }
    close_text(x);
    if (!PUSH(im, tokens, token_count, token_capacity)) return;
    if (im->token_count >= TOKENS_MAX) {
        refuse(im, line, "more than 1048576 names, literals and marks; the import reads programs of up to that many");
        return;
    }
    im->tokens[im->token_count++] = (Token){(uint32_t)from, (uint32_t)x->i, line, (uint32_t)first_piece, (uint32_t)(im->piece_count - first_piece), K_STRING, 0, false};
}

/* A character literal (C, Go, Rust) or a Rust lifetime from x->i at the quote. */
static void lex_char(Lexer *x)
{
    Import *im = x->im;
    const char *s = im->src;
    const size_t n = im->n, from = x->i;
    if (im->lang == LANG_RUST && x->i + 1 < n && s[x->i + 1] != '\\') {
        /* 'a' is a character; 'a, a lifetime or a label. */
        size_t k = x->i + 1;
        if (k < n) {
            const unsigned char c = (unsigned char)s[k];
            k += c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        }
        if (!(k < n && s[k] == '\'')) {
            ++x->i;
            while (x->i < n && ident_char((unsigned char)s[x->i])) ++x->i;
            (void)from;      /* a lifetime: nothing the reader uses */
            return;
        }
    }
    ++x->i;
    while (x->i < n && s[x->i] != '\'' && s[x->i] != '\n') x->i += s[x->i] == '\\' && x->i + 1 < n ? 2 : 1;
    if (x->i < n && s[x->i] == '\'') ++x->i;
    token_push(im, K_NUMBER, 0, from, x->i, x->line);
}

static bool regex_may_start(const Import *im)
{
    if (!im->token_count) return true;
    const Token *t = &im->tokens[im->token_count - 1];
    if (t->kind == K_NUMBER || t->kind == K_STRING) return false;
    if (t->kind == K_PUNCT) return t->punct != ')' && t->punct != ']' && t->punct != '}';
    if (t->kind == K_IDENT) {
        static const char *const words[] = {"return", "typeof", "case", "do", "else", "in", "of", "new", "delete", "void", "throw", "yield", "await", NULL};
        for (const char *const *w = words; *w; ++w)
            if (t->to - t->from == strlen(*w) && !memcmp(im->src + t->from, *w, t->to - t->from)) return true;
        return false;
    }
    return true;
}

/* The word of a preprocessor directive on the line at i ("endif"), or "" when the line is not one. */
static size_t directive_at(const char *s, size_t n, size_t i, char *word, size_t capacity)
{
    while (i < n && (s[i] == ' ' || s[i] == '\t')) ++i;
    size_t k = 0;
    if (i < n && s[i] == '#') {
        ++i;
        while (i < n && (s[i] == ' ' || s[i] == '\t')) ++i;
        while (i < n && k + 1 < capacity && s[i] >= 'a' && s[i] <= 'z') word[k++] = s[i++];
    }
    word[k] = 0;
    return i;
}

/* An #if 0 block, skipped from its directive's line to its #else, #elif or #endif, nested conditionals counted:
 * the compiler never reads it. At an #else the lines after it are read; at an #elif, the #elif line is. */
static void skip_if0(const char *s, size_t n, size_t *i, uint32_t *line)
{
    int depth = 0;
    while (*i < n && s[*i] != '\n') ++*i;
    while (*i < n) {
        ++*i;              /* past the line break */
        ++*line;
        char word[16];
        const size_t after = directive_at(s, n, *i, word, sizeof word);
        if (!strcmp(word, "if") || !strcmp(word, "ifdef") || !strcmp(word, "ifndef")) ++depth;
        else if (!strcmp(word, "endif") || !strcmp(word, "else") || !strcmp(word, "elif")) {
            if (depth && !strcmp(word, "endif")) --depth;
            else if (!depth) {
                if (!strcmp(word, "elif")) return;     /* read from this line */
                *i = after;
                while (*i < n && s[*i] != '\n') ++*i;
                return;
            }
        }
        while (*i < n && s[*i] != '\n') ++*i;
    }
}

static void lex(Import *im)
{
    Lexer x = {im, 0, 1, 0};
    const char *s = im->src;
    const size_t n = im->n;
    int depth = 0;
    bool line_start = true, collecting = false;
    const bool newlines = im->lang == LANG_GO || im->lang == LANG_PYTHON || im->lang == LANG_TS;
    while (x.i < n && !im->failed && !im->refused) {
        const char c = s[x.i];
        size_t nl;
        if (newline_at(s, n, x.i, &nl)) {
            if (newlines && depth <= 0 && im->token_count && im->tokens[im->token_count - 1].kind != K_NEWLINE)
                token_push(im, K_NEWLINE, 0, x.i, x.i + nl, x.line);
            x.i += nl;
            ++x.line;
            line_start = true;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') { ++x.i; continue; }
        if (c == '\\' && newline_at(s, n, x.i + 1, &nl)) { x.i += 1 + nl; ++x.line; continue; }
        const bool slashes = im->lang != LANG_PYTHON;
        if ((slashes && c == '/' && x.i + 1 < n && s[x.i + 1] == '/') || (!slashes && c == '#')) {
            const size_t from = x.i + (slashes ? 2 : 1);
            for (;;) {
                while (x.i < n && s[x.i] != '\n') ++x.i;
                /* In C a backslash ending the line carries the comment on to the next. */
                const bool carried = im->lang == LANG_C && x.i < n && x.i > from &&
                                     (s[x.i - 1] == '\\' || (s[x.i - 1] == '\r' && x.i - 1 > from && s[x.i - 2] == '\\'));
                if (!carried) break;
                ++x.i;
                ++x.line;
            }
            /* Only the carried project's lines are kept: from its first marker on, while comments follow it. */
            const char *body = s + from;
            size_t length = x.i - from;
            while (length && (*body == ' ' || *body == '\t')) { ++body; --length; }
            while (length && (body[length - 1] == ' ' || body[length - 1] == '\t' || body[length - 1] == '\r')) --length;
            if (!collecting && is_mark(body, length, " begin")) collecting = true;
            if (collecting && PUSH(im, comments, comment_count, comment_capacity))
                im->comments[im->comment_count++] = (Comment){(uint32_t)from, (uint32_t)x.i, x.line};
            if (collecting && is_mark(body, length, " end")) collecting = false;
            continue;
            continue;
        }
        if (slashes && c == '/' && x.i + 1 < n && s[x.i + 1] == '*') {
            int nest = 1;
            x.i += 2;
            while (x.i < n && nest) {
                if (s[x.i] == '\n') ++x.line;
                if (s[x.i] == '*' && x.i + 1 < n && s[x.i + 1] == '/') { --nest; x.i += 2; continue; }
                if (im->lang == LANG_RUST && s[x.i] == '/' && x.i + 1 < n && s[x.i + 1] == '*') { ++nest; x.i += 2; continue; }
                ++x.i;
            }
            continue;
        }
        if (im->lang == LANG_C && c == '#' && line_start) {
            /* A directive: an include names a file, not text; the others are read on. */
            size_t k = x.i + 1;
            while (k < n && (s[k] == ' ' || s[k] == '\t')) ++k;
            /* Compared within the text: it need not end in a NUL. */
            const bool skipped = (k + 7 <= n && !memcmp(s + k, "include", 7)) || (k + 6 <= n && !memcmp(s + k, "pragma", 6)) ||
                                 (k + 5 <= n && !memcmp(s + k, "error", 5)) || (k + 7 <= n && !memcmp(s + k, "warning", 7));
            if (k + 2 < n && !memcmp(s + k, "if", 2) && (s[k + 2] == ' ' || s[k + 2] == '\t')) {
                size_t m = k + 2;
                while (m < n && (s[m] == ' ' || s[m] == '\t')) ++m;
                if (m < n && s[m] == '0' && (m + 1 == n || strchr(" \t\r\n/", s[m + 1]))) {
                    skip_if0(s, n, &x.i, &x.line);
                    continue;
                }
            }
            if (skipped) {
                while (x.i < n && s[x.i] != '\n') {
                    if (s[x.i] == '\\' && newline_at(s, n, x.i + 1, &nl)) { x.i += 1 + nl; ++x.line; continue; }
                    ++x.i;
                }
                continue;
            }
            ++x.i;
            continue;
        }
        line_start = false;
        if (ident_start((unsigned char)c)) {
            const size_t from = x.i;
            while (x.i < n && ident_char((unsigned char)s[x.i])) ++x.i;
            const size_t length = x.i - from;
            const char next = x.i < n ? s[x.i] : 0;
            /* A prefix and a quote: a string literal of that kind. */
            if (next == '"' || next == '\'' || (im->lang == LANG_RUST && next == '#')) {
                char prefix[4] = "";
                bool known = false;
                if (length <= 3) {
                    for (size_t k = 0; k < length; ++k) prefix[k] = (char)(s[from + k] | 0x20);
                    prefix[length] = 0;
                }
                if (im->lang == LANG_C) known = next == '"' && (!strcmp(prefix, "l") || !strcmp(prefix, "u") || !strcmp(prefix, "u8")) && (s[from] == 'L' || s[from] == 'u' || s[from] == 'U');
                else if (im->lang == LANG_PYTHON) {
                    known = length <= 2;
                    for (size_t k = 0; known && k < length; ++k) known = strchr("rbuf", prefix[k]) != NULL;
                } else if (im->lang == LANG_RUST) known = !strcmp(prefix, "r") || !strcmp(prefix, "b") || !strcmp(prefix, "br") || !strcmp(prefix, "c") || !strcmp(prefix, "cr");
                if (known && im->lang == LANG_RUST && strchr(prefix, 'r')) {
                    int hashes = 0;
                    while (x.i + (size_t)hashes < n && s[x.i + (size_t)hashes] == '#') ++hashes;
                    if (x.i + (size_t)hashes < n && s[x.i + (size_t)hashes] == '"') {
                        x.i += (size_t)hashes;
                        lex_string(&x, '"', false, true, hashes, false);
                        continue;
                    }
                } else if (known && next == '\'' && im->lang == LANG_RUST) {
                    lex_char(&x);
                    continue;
                } else if (known && (next == '"' || (next == '\'' && im->lang == LANG_PYTHON))) {
                    const bool triple = im->lang == LANG_PYTHON && x.i + 2 < n && s[x.i + 1] == next && s[x.i + 2] == next;
                    lex_string(&x, next, triple, strchr(prefix, 'r') != NULL, 0, im->lang == LANG_PYTHON && strchr(prefix, 'f') != NULL);
                    continue;
                } else if (im->lang == LANG_C && next == '\'' && length <= 2) {
                    lex_char(&x);
                    continue;
                }
            }
            token_push(im, K_IDENT, 0, from, x.i, x.line);
            continue;
        }
        if (digit(c) || (c == '.' && x.i + 1 < n && digit(s[x.i + 1]))) {
            const size_t from = x.i;
            while (x.i < n && (ident_char((unsigned char)s[x.i]) || s[x.i] == '.' ||
                               ((s[x.i] == '+' || s[x.i] == '-') && strchr("eEpP", s[x.i - 1]) && !(x.i >= from + 2 && s[from + 1] == 'x' && strchr("eE", s[x.i - 1])))))
                ++x.i;
            token_push(im, K_NUMBER, 0, from, x.i, x.line);
            continue;
        }
        if (c == '"') {
            const bool triple = im->lang == LANG_PYTHON && x.i + 2 < n && s[x.i + 1] == '"' && s[x.i + 2] == '"';
            lex_string(&x, '"', triple, false, 0, false);
            continue;
        }
        if (c == '\'') {
            if (im->lang == LANG_PYTHON || im->lang == LANG_TS) {
                const bool triple = im->lang == LANG_PYTHON && x.i + 2 < n && s[x.i + 1] == '\'' && s[x.i + 2] == '\'';
                lex_string(&x, '\'', triple, false, 0, false);
            } else lex_char(&x);
            continue;
        }
        if (c == '`' && (im->lang == LANG_GO || im->lang == LANG_TS)) {
            lex_string(&x, '`', false, im->lang == LANG_GO, 0, im->lang == LANG_TS);
            continue;
        }
        if (c == '/' && im->lang == LANG_TS && regex_may_start(im)) {
            const size_t from = x.i;
            bool cls = false;
            ++x.i;
            while (x.i < n && s[x.i] != '\n') {
                if (s[x.i] == '\\') { x.i = x.i + 2 < n ? x.i + 2 : n; continue; }
                if (s[x.i] == '[') cls = true;
                else if (s[x.i] == ']') cls = false;
                else if (s[x.i] == '/' && !cls) { ++x.i; break; }
                ++x.i;
            }
            while (x.i < n && ident_char((unsigned char)s[x.i])) ++x.i;
            token_push(im, K_NUMBER, 0, from, x.i, x.line);
            continue;
        }
        if (c == '(' || c == '[' || (c == '{' && im->lang == LANG_PYTHON)) ++depth;
        if ((c == ')' || c == ']' || (c == '}' && im->lang == LANG_PYTHON)) && depth > 0) --depth;
        /* Only the punctuation the reader looks at is kept: the rest costs memory and tells it nothing. */
        if (strchr("!%()+,.:;=[]{}", c)) {
            token_push(im, K_PUNCT, c, x.i, x.i + 1, x.line);
            if (c == '=' && im->token_count) {
                const bool joined = (x.i && strchr("=<>!+-*/%&|^~", s[x.i - 1])) || (x.i + 1 < n && strchr("=>", s[x.i + 1]));
                im->tokens[im->token_count - 1].alone = !joined;
            }
        }
        ++x.i;
    }
}

/* ---- tokens ---- */

static bool is_punct(const Import *im, size_t k, char c)
{
    return k < im->token_count && im->tokens[k].kind == K_PUNCT && im->tokens[k].punct == c;
}

static bool is_word(const Import *im, size_t k, const char *word)
{
    if (k >= im->token_count || im->tokens[k].kind != K_IDENT) return false;
    const Token *t = &im->tokens[k];
    return t->to - t->from == strlen(word) && !memcmp(im->src + t->from, word, t->to - t->from);
}

/* Whether the punctuation at k stands alone (not part of ==, +=, ++, ...). */
static bool alone(const Import *im, size_t k, const char *before, const char *after)
{
    const Token *t = &im->tokens[k];
    if (k && im->tokens[k - 1].kind == K_PUNCT && im->tokens[k - 1].to == t->from && strchr(before, im->tokens[k - 1].punct)) return false;
    if (k + 1 < im->token_count && im->tokens[k + 1].kind == K_PUNCT && im->tokens[k + 1].from == t->to && strchr(after, im->tokens[k + 1].punct)) return false;
    return true;
}

static bool is_plus(const Import *im, size_t k) { return is_punct(im, k, '+') && alone(im, k, "+", "+="); }

static bool is_assign(const Import *im, size_t k)
{
    return is_punct(im, k, '=') && im->tokens[k].alone;
}

static size_t skip_newlines(const Import *im, size_t k)
{
    while (k < im->token_count && im->tokens[k].kind == K_NEWLINE) ++k;
    return k;
}

/* The token after the bracket that closes the one at k. */
static size_t after_close(const Import *im, size_t k)
{
    if (im->match && k < im->token_count && im->tokens[k].kind == K_PUNCT && strchr("([{", im->tokens[k].punct)) return im->match[k];
    int depth = 0;
    for (; k < im->token_count; ++k) {
        if (im->tokens[k].kind != K_PUNCT) continue;
        const char c = im->tokens[k].punct;
        if (c == '(' || c == '[' || c == '{') ++depth;
        else if (c == ')' || c == ']' || c == '}') { if (--depth <= 0) return k + 1; }
    }
    return k;
}

/* The end of an expression from k: up to a + or a separator at depth 0. */
static size_t operand_end(const Import *im, size_t k, bool stop_at_plus)
{
    const size_t start = k;
    while (k < im->token_count) {
        const Token *t = &im->tokens[k];
        if (t->kind == K_NEWLINE) break;
        if (t->kind == K_PUNCT) {
            const char c = t->punct;
            if (c == '(' || c == '[' || c == '{') { k = after_close(im, k); continue; }
            if (c == ')' || c == ']' || c == '}' || c == ',' || c == ';') break;
            if (stop_at_plus && is_plus(im, k) && k > start) break;
            if (c == '=' && is_assign(im, k)) break;
        }
        ++k;
    }
    return k;
}

static void run_push(Import *im, Piece piece)
{
    if (!PUSH(im, run, run_count, run_capacity)) return;
    im->run[im->run_count++] = piece;
}

static void run_string(Import *im, size_t k)
{
    const Token *t = &im->tokens[k];
    for (size_t p = 0; p < t->pieces; ++p) run_push(im, im->pieces[t->piece + p]);
}

static Piece hole_of(const Import *im, size_t from, size_t to)
{
    Piece p = {0};
    p.hole = true;
    if (from < to) {
        p.expr = im->src + im->tokens[from].from;
        p.expr_length = im->tokens[to - 1].to - im->tokens[from].from;
        p.line = im->tokens[from].line;
    }
    return p;
}

/* Collect the run of literals that starts at the string token k into im->run; returns the token after it. */
static size_t collect_run(Import *im, size_t k)
{
    im->run_count = 0;
    bool joined = false;
    for (;;) {
        if (k < im->token_count && im->tokens[k].kind == K_STRING) {
            run_string(im, k++);
            /* C and Python join literals that stand side by side. */
            if ((im->lang == LANG_C || im->lang == LANG_PYTHON) && k < im->token_count && im->tokens[k].kind == K_STRING) continue;
        } else if (joined) {
            const size_t end = operand_end(im, k, true);
            if (end == k) break;
            run_push(im, hole_of(im, k, end));
            k = end;
        } else break;
        const size_t next = im->lang == LANG_TS ? skip_newlines(im, k) : k;
        if (im->lang != LANG_C && im->lang != LANG_RUST && is_plus(im, next)) {
            const size_t after = skip_newlines(im, next + 1);
            if (after >= im->token_count) break;
            const Token *t = &im->tokens[after];
            if (t->kind == K_PUNCT && (t->punct == ')' || t->punct == ',' || t->punct == ';')) break;
            k = after;
            joined = true;
            continue;
        }
        break;
    }
    return k;
}

/* ---- formats ---- */

typedef struct Arg { size_t from, to; const char *name; size_t name_length; } Arg;
enum { ARGS_MAX = 64 };

/* The arguments of a call from k (the token after the format) to the close bracket. */
static size_t call_args(const Import *im, size_t k, Arg *args, size_t *count, bool named)
{
    *count = 0;
    while (k < im->token_count && is_punct(im, k, ',')) {
        size_t from = k + 1;
        while (from < im->token_count && im->tokens[from].kind == K_NEWLINE) ++from;
        if (from >= im->token_count || is_punct(im, from, ')')) { k = from; break; }
        Arg arg = {from, 0, NULL, 0};
        if (named && im->tokens[from].kind == K_IDENT && is_assign(im, from + 1)) {
            arg.name = im->src + im->tokens[from].from;
            arg.name_length = im->tokens[from].to - im->tokens[from].from;
            arg.from = from + 2;
        }
        arg.to = operand_end(im, arg.from, false);
        if (*count < ARGS_MAX) args[(*count)++] = arg;
        k = arg.to;
    }
    return k;
}

static const Arg *arg_named(const Arg *args, size_t count, const char *name, size_t length)
{
    for (size_t i = 0; i < count; ++i)
        if (args[i].name && args[i].name_length == length && !memcmp(args[i].name, name, length)) return &args[i];
    return NULL;
}

static const Arg *arg_positional(const Arg *args, size_t count, size_t index)
{
    size_t seen = 0;
    for (size_t i = 0; i < count; ++i)
        if (!args[i].name && seen++ == index) return &args[i];
    return NULL;
}

/* One more placeholder made a part: false, with the file refused at its line, past the most parts a file holds. */
static bool format_part(Import *im, size_t at)
{
    if (im->piece_count + ++im->format_parts <= PIECES_MAX) return true;
    refuse(im, pool_line(im, at), parts_refusal);
    return false;
}

/* Rewrite im->run with printf (style 'p') or brace (style 'b') placeholders made holes. */
static void apply_format(Import *im, char style, const Arg *args, size_t arg_count)
{
    Piece *old = im->run;
    const size_t count = im->run_count;
    im->run = NULL;
    im->run_count = im->run_capacity = 0;
    size_t next = 0;
    for (size_t r = 0; r < count && !im->refused; ++r) {
        const Piece piece = old[r];
        if (piece.hole) { run_push(im, piece); continue; }
        size_t at = piece.from;
        for (size_t i = piece.from; i < piece.to && !im->refused; ++i) {
            const char c = im->pool[i];
            if (style == 'p' && c == '%') {
                if (i + 1 < piece.to && im->pool[i + 1] == '%') {
                    run_push(im, (Piece){.hole = false, .quote = 0, .from = at, .to = i + 1, .expr = NULL, .expr_length = 0, .line = pool_line(im, at), .named = false});
                    at = i + 2;
                    ++i;
                    continue;
                }
                size_t j = i + 1;
                const Arg *arg = NULL;
                bool named = false;
                if (j < piece.to && im->pool[j] == '(') { named = true; while (j < piece.to && im->pool[j] != ')') ++j; ++j; }
                if (j < piece.to && im->pool[j] == '[') {
                    size_t index = 0;
                    ++j;
                    while (j < piece.to && digit(im->pool[j])) index = index * 10 + (size_t)(im->pool[j++] - '0');
                    if (j < piece.to && im->pool[j] == ']') ++j;
                    if (index) next = index - 1;
                }
                while (j < piece.to && strchr("-+ #0'", im->pool[j])) ++j;
                while (j < piece.to && (digit(im->pool[j]) || im->pool[j] == '*' || im->pool[j] == '.')) { if (im->pool[j] == '*') ++next; ++j; }
                /* Length modifiers: C's (q among them); Python takes and ignores h, l and L; Go has none. */
                const char *lengths = im->lang == LANG_C ? "hlLqjzt" : im->lang == LANG_PYTHON ? "hlL" : "";
                while (j < piece.to && im->pool[j] && strchr(lengths, im->pool[j])) ++j;
                if (j >= piece.to || !((im->pool[j] >= 'a' && im->pool[j] <= 'z') || (im->pool[j] >= 'A' && im->pool[j] <= 'Z'))) continue;
                const char verb = im->pool[j];
                if (!format_part(im, i)) break;
                if (!named) arg = arg_positional(args, arg_count, next++);
                if (i > at) run_push(im, (Piece){.hole = false, .quote = 0, .from = at, .to = i, .expr = NULL, .expr_length = 0, .line = pool_line(im, at), .named = false});
                Piece hole = arg ? hole_of(im, arg->from, arg->to) : (Piece){.hole = true, .quote = 0, .from = 0, .to = 0, .expr = im->pool + i, .expr_length = j + 1 - i, .line = pool_line(im, i), .named = false};
                hole.line = pool_line(im, i);
                hole.quote = verb == 'q' || verb == 'r' ? verb : 0;
                run_push(im, hole);
                at = j + 1;
                i = j;
            } else if (style == 'b' && (c == '{' || c == '}')) {
                if (i + 1 < piece.to && im->pool[i + 1] == c) {
                    run_push(im, (Piece){.hole = false, .quote = 0, .from = at, .to = i + 1, .expr = NULL, .expr_length = 0, .line = pool_line(im, at), .named = false});
                    at = i + 2;
                    ++i;
                    continue;
                }
                if (c == '}') continue;
                size_t j = i + 1, name_end;
                while (j < piece.to && im->pool[j] != '}' && im->pool[j] != ':' && im->pool[j] != '!') ++j;
                name_end = j;
                char quote = 0;
                while (j < piece.to && im->pool[j] != '}') { if (im->pool[j] == '?' || (im->pool[j] == '!' && j + 1 < piece.to && im->pool[j + 1] == 'r')) quote = 'r'; ++j; }
                if (j >= piece.to) continue;
                if (!format_part(im, i)) break;
                const char *name = im->pool + i + 1;
                const size_t length = name_end - (i + 1);
                const Arg *arg = NULL;
                Piece hole;
                if (!length) arg = arg_positional(args, arg_count, next++);
                else if (digit(name[0])) {
                    size_t index = 0;
                    for (size_t d = 0; d < length && digit(name[d]); ++d) index = index * 10 + (size_t)(name[d] - '0');
                    arg = arg_positional(args, arg_count, index);
                } else arg = arg_named(args, arg_count, name, length);
                if (arg) hole = hole_of(im, arg->from, arg->to);
                else hole = (Piece){.hole = true, .quote = 0, .from = 0, .to = 0, .expr = name, .expr_length = length, .line = pool_line(im, i), .named = false};   /* a name the format captures from its scope */
                hole.line = pool_line(im, i);
                if (!hole.expr_length) { hole.expr = im->pool + i; hole.expr_length = j + 1 - i; }
                hole.quote = quote;
                if (i > at) run_push(im, (Piece){.hole = false, .quote = 0, .from = at, .to = i, .expr = NULL, .expr_length = 0, .line = pool_line(im, at), .named = false});
                run_push(im, hole);
                at = j + 1;
                i = j;
            }
        }
        if (piece.to > at) run_push(im, (Piece){.hole = false, .quote = 0, .from = at, .to = piece.to, .expr = NULL, .expr_length = 0, .line = pool_line(im, at), .named = false});
    }
    argand_heap_free(im->a, old);
}

static bool word_ends(const Import *im, size_t k, const char *suffix)
{
    if (k >= im->token_count || im->tokens[k].kind != K_IDENT) return false;
    const size_t length = im->tokens[k].to - im->tokens[k].from, n = strlen(suffix);
    return length >= n && !memcmp(im->src + im->tokens[k].to - n, suffix, n);
}

/* Whether the run [first, end) is the format of a call, and its arguments: C and Go printf, Rust format!.
 * generic: of any call that passes more arguments after it (callee is set to its name). */
static char format_call(Import *im, size_t first, size_t end, Arg *args, size_t *count, bool generic, const Token **callee)
{
    *count = 0;
    if (im->lang == LANG_PYTHON) {
        if (generic) return 0;
        if (is_punct(im, end, '%') && alone(im, end, "", "=")) {
            const size_t k = end + 1;
            if (is_punct(im, k, '(')) {
                /* A tuple: its items. */
                Arg list[ARGS_MAX];
                size_t n = 0, at = k;
                const size_t close = after_close(im, k) - 1;
                while (at < close) {
                    const size_t from = at + 1;
                    if (from >= close) break;
                    const size_t to = operand_end(im, from, false);
                    if (n < ARGS_MAX) list[n++] = (Arg){from, to < close ? to : close, NULL, 0};
                    at = to;
                    if (!is_punct(im, at, ',')) break;
                }
                memcpy(args, list, n * sizeof *list);
                *count = n;
            } else {
                args[0] = (Arg){k, operand_end(im, k, true), NULL, 0};
                *count = args[0].to > k;
            }
            return 'p';
        }
        if (is_punct(im, end, '.') && is_word(im, end + 1, "format") && is_punct(im, end + 2, '(')) {
            /* .format(a, b, name=c): its arguments as a call's after a first comma. */
            Arg list[ARGS_MAX];
            size_t n = 0, k = end + 2;
            const size_t close = after_close(im, k) - 1;
            while (k < close) {
                size_t from = k + 1;
                if (from >= close) break;
                Arg arg = {from, 0, NULL, 0};
                if (im->tokens[from].kind == K_IDENT && is_assign(im, from + 1)) {
                    arg.name = im->src + im->tokens[from].from;
                    arg.name_length = im->tokens[from].to - im->tokens[from].from;
                    arg.from = from + 2;
                }
                arg.to = operand_end(im, arg.from, false);
                if (n < ARGS_MAX) list[n++] = arg;
                k = arg.to;
                if (!is_punct(im, k, ',')) break;
            }
            memcpy(args, list, n * sizeof *list);
            *count = n;
            return 'b';
        }
        return 0;
    }
    if (im->lang == LANG_TS || !first) return 0;
    /* The bracket the run is an argument of, and that no string argument comes before it. */
    size_t k = first;
    int depth = 0;
    while (k > 0 && first - k <= 400) {
        --k;
        const Token *t = &im->tokens[k];
        if (t->kind == K_STRING && depth == 0) return 0;
        if (t->kind != K_PUNCT) continue;
        if (t->punct == ')' || t->punct == ']' || t->punct == '}') ++depth;
        else if (t->punct == '(' || t->punct == '[' || t->punct == '{') {
            if (depth == 0) break;
            --depth;
        } else if (t->punct == ';' && depth == 0) return 0;
    }
    if (!is_punct(im, k, '(') || !k || first - k > 400) return 0;
    char style = 0;
    if (generic) {
        const size_t name = im->lang == LANG_RUST && is_punct(im, k - 1, '!') && k >= 2 ? k - 2 : k - 1;
        if (im->tokens[name].kind != K_IDENT || !is_punct(im, end, ',')) return 0;
        *callee = &im->tokens[name];
        call_args(im, end, args, count, im->lang == LANG_RUST);
        return im->lang == LANG_RUST ? 'b' : 'p';
    }
    if (im->lang == LANG_RUST && is_punct(im, k - 1, '!') && k >= 2) {
        static const char *const macros[] = {"format", "print", "println", "eprint", "eprintln", "write", "writeln", "format_args", "panic", NULL};
        for (const char *const *m = macros; *m && !style; ++m) if (is_word(im, k - 2, *m)) style = 'b';
    } else if (im->lang == LANG_C && word_ends(im, k - 1, "printf")) style = 'p';
    else if (im->lang == LANG_GO && (word_ends(im, k - 1, "printf") || word_ends(im, k - 1, "Printf") || is_word(im, k - 1, "Errorf") || is_word(im, k - 1, "Appendf")))
        style = 'p';
    if (!style) return 0;
    call_args(im, end, args, count, im->lang == LANG_RUST);
    return style;
}

/* ---- tables ---- */

static uint32_t hash_bytes(const char *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ (unsigned char)p[i]) * 16777619u;
    return h;
}

/* Where each open bracket's close is: the token after it, or the end when it never closes. */
static void match_brackets(Import *im)
{
    if (!im->token_count) return;
    im->match = (uint32_t *)argand_heap_alloc(im->a, im->token_count * sizeof *im->match);
    uint32_t *open = (uint32_t *)argand_heap_alloc(im->a, im->token_count * sizeof *open);
    if (!im->match || !open) { im->failed = true; argand_heap_free(im->a, open); return; }
    size_t depth = 0;
    for (size_t k = 0; k < im->token_count; ++k) {
        const Token *t = &im->tokens[k];
        im->match[k] = (uint32_t)im->token_count;
        if (t->kind != K_PUNCT) continue;
        if (t->punct == '(' || t->punct == '[' || t->punct == '{') open[depth++] = (uint32_t)k;
        else if ((t->punct == ')' || t->punct == ']' || t->punct == '}') && depth) im->match[open[--depth]] = (uint32_t)(k + 1);
    }
    argand_heap_free(im->a, open);
}

/* ---- plain values ---- */

/* A literal token's value: a string without holes, a number, or true/false. */
static bool literal_value(const Import *im, size_t k, const char **text, size_t *length, bool *string)
{
    const Token *t = &im->tokens[k];
    if (t->kind == K_STRING) {
        if (t->pieces > 1) return false;
        if (!t->pieces) { *text = ""; *length = 0; *string = true; return true; }
        const Piece *p = &im->pieces[t->piece];
        if (p->hole) return false;
        *text = im->pool + p->from;
        *length = p->to - p->from;
        *string = true;
        return true;
    }
    if (t->kind == K_NUMBER && digit(im->src[t->from])) {
        *text = im->src + t->from;
        *length = t->to - t->from;
        *string = false;
        for (size_t i = 0; i < *length; ++i) if (!(digit((*text)[i]) || (*text)[i] == '.')) return false;
        return true;
    }
    if (is_word(im, k, "true") || is_word(im, k, "false")) {
        *text = im->src + t->from;
        *length = t->to - t->from;
        *string = false;
        return true;
    }
    return false;
}

static bool terminates(const Import *im, size_t k, uint32_t line)
{
    if (k >= im->token_count) return true;
    const Token *t = &im->tokens[k];
    if (t->kind == K_NEWLINE || t->line > line) return true;
    return t->kind == K_PUNCT && strchr(";,)}", t->punct);
}

/* Where token k assigns the name it is (name = v, name := v, name: T = v, name[] = v, #define name v): the
 * token of the value, or 0; again is set for x += ... and its like, which assigns it without a value to use. */
static size_t assignment_at(const Import *im, size_t k, bool *again)
{
    const Token *t = &im->tokens[k];
    *again = false;
    if (k && is_word(im, k - 1, "define") && k + 1 < im->token_count && im->tokens[k + 1].line == t->line) return k + 1;
    if (is_assign(im, k + 1)) return k + 2;
    if (is_punct(im, k + 1, ':') && is_assign(im, k + 2) && im->tokens[k + 2].from == im->tokens[k + 1].to) return k + 3;
    if (is_punct(im, k + 1, '[') && is_punct(im, k + 2, ']') && is_assign(im, k + 3)) return k + 4;
    if (is_punct(im, k + 1, ':') && im->lang != LANG_GO && im->lang != LANG_C) {
        /* A type annotation: name: T = value. */
        for (size_t j = k + 2; j < im->token_count && j < k + 10; ++j) {
            if (im->tokens[j].kind == K_NEWLINE || is_punct(im, j, ';') || is_punct(im, j, ',') || is_punct(im, j, '(') || is_punct(im, j, ')') || is_punct(im, j, '{')) break;
            if (is_assign(im, j)) return j + 1;
        }
        return 0;
    }
    /* x += 1, x -= 1, ...: an = joined to the operator before it, right after the name. */
    if (is_punct(im, k + 1, '=') && !im->tokens[k + 1].alone && !(k + 2 < im->token_count && is_punct(im, k + 2, '=') && im->tokens[k + 2].from == im->tokens[k + 1].to))
        *again = true;
    if (k + 2 < im->token_count && im->tokens[k + 1].kind == K_PUNCT && strchr("+%", im->tokens[k + 1].punct) && is_punct(im, k + 2, '=') &&
        im->tokens[k + 2].from == im->tokens[k + 1].to)
        *again = true;
    return 0;
}

typedef struct Binding { uint32_t from, length, count, rhs; } Binding;

static Binding *binding_slot(const Import *im, const char *name, size_t length)
{
    const size_t mask = im->binding_capacity - 1;
    for (size_t at = hash_bytes(name, length) & mask;; at = (at + 1) & mask) {
        Binding *b = &im->bindings[at];
        if (!b->length || (b->length == length && !memcmp(im->src + b->from, name, length))) return b;
    }
}

static const Binding *binding_find(const Import *im, const char *name, size_t length)
{
    if (!im->binding_capacity) return NULL;
    const Binding *b = binding_slot(im, name, length);
    return b->length ? b : NULL;
}

/* Every name the file assigns, in one pass: how often, and the token of its first value. */
static void bind_all(Import *im)
{
    im->bound = true;
    size_t sites = 0;
    for (size_t k = 0; k < im->token_count; ++k) {
        bool again;
        if (im->tokens[k].kind == K_IDENT && (assignment_at(im, k, &again) || again)) ++sites;
    }
    size_t capacity = 16;
    while (capacity < sites * 2) capacity *= 2;
    im->bindings = (Binding *)argand_heap_zalloc(im->a, capacity * sizeof *im->bindings);
    if (!im->bindings) { im->failed = true; return; }
    im->binding_capacity = capacity;
    for (size_t k = 0; k < im->token_count; ++k) {
        const Token *t = &im->tokens[k];
        bool again;
        const size_t rhs = t->kind == K_IDENT ? assignment_at(im, k, &again) : 0;
        if (t->kind != K_IDENT || (!rhs && !again)) continue;
        Binding *b = binding_slot(im, im->src + t->from, t->to - t->from);
        if (!b->length) { b->from = (uint32_t)t->from; b->length = (uint32_t)(t->to - t->from); }
        if (!b->count && rhs) b->rhs = (uint32_t)rhs;
        ++b->count;
    }
}

/* The value an expression has when the source makes it plain: a literal, or a
 * name given one literal and never assigned again in the file. line is where. */
static bool plain_value(Import *im, const char *expr, size_t length, const char **text, size_t *text_length, bool *string, uint32_t *line)
{
    while (length && (*expr == ' ' || *expr == '&')) { ++expr; --length; }
    while (length && expr[length - 1] == ' ') --length;
    if (!length) return false;
    if (expr >= im->src && expr < im->src + im->n && im->token_count) {
        /* A literal written in place: the token that starts there. */
        const size_t from = (size_t)(expr - im->src);
        size_t lo = 0, hi = im->token_count;
        while (hi - lo > 1) {
            const size_t mid = (lo + hi) / 2;
            if (im->tokens[mid].from <= from) lo = mid;
            else hi = mid;
        }
        if (im->tokens[lo].from == from && im->tokens[lo].to - im->tokens[lo].from == length && literal_value(im, lo, text, text_length, string)) {
            *line = 0;
            return true;
        }
    }
    for (size_t i = 0; i < length; ++i) if (!ident_char((unsigned char)expr[i])) return false;
    if (digit(expr[0])) return false;
    if (!im->bound) bind_all(im);
    const Binding *b = binding_find(im, expr, length);
    const size_t found = b ? b->count : 0, at = b ? b->rhs : 0;
    if (found != 1 || at >= im->token_count) return false;
    if (!literal_value(im, at, text, text_length, string) || !terminates(im, at + 1, im->tokens[at].line)) return false;
    *line = im->tokens[at].line;
    return true;
}

/* ---- assembling and reading a run ---- */

static void text_put(Import *im, const char *bytes, size_t count, uint32_t line)
{
    if (!count) return;
    if (!im->text_mark_count || im->text_marks[im->text_mark_count - 1].line != line) {
        if (!PUSH(im, text_marks, text_mark_count, text_mark_capacity)) return;
        im->text_marks[im->text_mark_count++] = (Mark){(uint32_t)im->text_count, line};
    }
    while (im->text_count + count + 1 > im->text_capacity) {
        const size_t next = im->text_capacity ? im->text_capacity * 2 : 4096;
        char *grown = (char *)argand_heap_resize(im->a, im->text, next);
        if (!grown) { im->failed = true; return; }
        im->text = grown;
        im->text_capacity = next;
    }
    memcpy(im->text + im->text_count, bytes, count);
    im->text_count += count;
    im->text[im->text_count] = 0;
}

static uint32_t text_line(const Import *im, size_t at)
{
    size_t lo = 0, hi = im->text_mark_count;
    while (hi - lo > 1) {
        const size_t mid = (lo + hi) / 2;
        if (im->text_marks[mid].at <= at) lo = mid;
        else hi = mid;
    }
    return im->text_mark_count ? im->text_marks[lo].line : 1;
}

/* A hole is written into the text as a character of a private use range, its first code point plus the hole's
 * number, inside a string or as a string of its own. The range is one the run's own text does not hold: U+E000 on,
 * or U+F0000 on, or U+100000 on (sentinel_bases). The text is checked as it is written, raw UTF-8 and \u escapes
 * both, so a file's own private-use character is never read as a hole. */
enum { SENTINELS = 0x1900 };
static const uint32_t sentinel_bases[3] = {0xe000, 0xf0000, 0x100000};

static int hex4(const char *b)
{
    int value = 0;
    for (int k = 0; k < 4; ++k) {
        const int digit_value = hex_value(b[k]);
        if (digit_value < 0) return -1;
        value = value * 16 + digit_value;
    }
    return value;
}

/* Which private use ranges text of the file holds, raw or as a \u escape. */
static void note_private_use(Import *im, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)b[i], next = i + 1 < n ? (unsigned char)b[i + 1] : 0;
        if (c == 0xee || (c == 0xef && next >= 0x80 && next < 0xa4)) im->sentinel_taken |= 1;
        else if (c == 0xf3 && next >= 0xb0) im->sentinel_taken |= 2;
        else if (c == 0xf4 && next >= 0x80 && next < 0x90) im->sentinel_taken |= 4;
        else if (c == '\\' && next == 'u' && i + 5 < n) {
            const int v = hex4(b + i + 2);
            if (v >= 0xe000 && v <= 0xf8ff) im->sentinel_taken |= 1;
            else if (v >= 0xdb80 && v <= 0xdbbf) im->sentinel_taken |= 2;
            else if (v >= 0xdbc0 && v <= 0xdbff) im->sentinel_taken |= 4;
        }
    }
}

/* Text of the file into the assembled text (which is checked whole once assembled: a character may be put together
 * from two literals). */
static void content_put(Import *im, const char *b, size_t n, uint32_t line)
{
    text_put(im, b, n, line);
}

/* Which private use ranges the assembled text holds outside the marks written into it, raw or as a \u escape:
 * read across the joins between literals, so no character put together from two of them is missed. */
static void private_use_in_text(Import *im)
{
    const size_t mark_size = im->sentinel_base < 0x10000 ? 3 : 4;
    size_t from = 0;
    for (size_t k = 0; k <= im->placed_count; ++k) {
        const size_t to = k < im->placed_count ? im->placed[k].mark : im->text_count;
        if (to > from) note_private_use(im, im->text + from, to - from);
        from = to + mark_size;
    }
}

static void put_sentinel(Import *im, size_t index, uint32_t line)
{
    if (index < im->placed_count) im->placed[index].mark = im->text_count;    /* not when the hole could not be kept (no memory) */
    const uint32_t code = im->sentinel_base + (uint32_t)(index < SENTINELS ? index : SENTINELS - 1);
    char b[4];
    size_t n;
    if (code < 0x10000) { b[0] = (char)(0xe0 | code >> 12); b[1] = (char)(0x80 | (code >> 6 & 63)); b[2] = (char)(0x80 | (code & 63)); n = 3; }
    else { b[0] = (char)(0xf0 | code >> 18); b[1] = (char)(0x80 | (code >> 12 & 63)); b[2] = (char)(0x80 | (code >> 6 & 63)); b[3] = (char)(0x80 | (code & 63)); n = 4; }
    text_put(im, b, n, line);
}

/* Text for a note, which a host shows or prints: each code point that can move a terminal's cursor, end a line,
 * reorder text or hide in it (C0 and C1 controls, DEL, U+2028, U+2029, bidi controls and marks, U+FEFF) and each
 * byte that does not start UTF-8 becomes ?. */
static void plain_note(const char *in, char *out, size_t capacity)
{
    size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && k + 5 < capacity;) {
        const unsigned char c = *p;
        int n = c < 0x80 ? 1 : c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
        for (int i = 1; i < n; ++i) if ((p[i] & 0xc0) != 0x80) n = 0;
        uint32_t code = n <= 1 ? c : (uint32_t)(c & (0x7f >> n));
        for (int i = 1; i < n; ++i) code = code << 6 | (p[i] & 0x3f);
        const bool unsafe = !n || code < 0x20 || code == 0x7f || (code >= 0x80 && code <= 0x9f) || code == 0x2028 || code == 0x2029 ||
                            (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069) || code == 0x200e || code == 0x200f ||
                            code == 0x061c || code == 0xfeff;
        if (unsafe) out[k++] = '?';
        else { memcpy(out + k, p, (size_t)n); k += (size_t)n; }
        p += n ? (size_t)n : 1;
    }
    out[k] = 0;
}

static void note(Import *im, ArgandJsonWriter *list, size_t *count, uint32_t line, const char *what_in)
{
    if (!list) return;
    /* A list holds LIST_MAX notes; past that they are counted, and one note at the end says how many. */
    if (*count >= LIST_MAX) {
        size_t *more = list == im->unread ? &im->unread_more : &im->assumed_more;
        uint32_t *from = list == im->unread ? &im->unread_more_line : &im->assumed_more_line;
        if (!*more) *from = line;
        ++*more;
        return;
    }
    char what[400];
    plain_note(what_in, what, sizeof what);
    /* The same thing said twice about one line is said once. */
    if (im->last_list == list && im->last_line == line && !strncmp(im->last_what, what, sizeof im->last_what - 1)) return;
    im->last_list = list;
    im->last_line = line;
    snprintf(im->last_what, sizeof im->last_what, "%s", what);
    argand_json_write_begin(list, '{');
    argand_json_write_key(list, "line");
    argand_json_write_integer(list, line);
    argand_json_write_key(list, "what");
    argand_json_write_text(list, what);
    argand_json_write_end(list);
    ++*count;
}

/* The expression as a short quotable text. */
static void expr_text(const Piece *p, char *out, size_t capacity)
{
    size_t n = 0;
    for (size_t i = 0; i < p->expr_length && n + 4 < capacity; ++i) {
        const char c = p->expr[i];
        if (c == '\n' || c == '\r' || c == '\t') { if (n && out[n - 1] != ' ') out[n++] = ' '; continue; }
        out[n++] = c;
    }
    if (p->expr_length && n + 4 >= capacity) { memcpy(out + n, "...", 3); n += 3; }
    out[n] = 0;
}

/* Assemble im->run into im->text: plain values written in, the other holes as sentinels. */
static void assemble_with(Import *im);

static void assemble(Import *im)
{
    for (size_t b = 0; b < 3; ++b) {
        im->sentinel_base = sentinel_bases[b];
        im->sentinel_taken = 0;
        assemble_with(im);
        private_use_in_text(im);
        if (!(im->sentinel_taken & (1u << b)) || im->failed) return;
    }
    /* A run without computed parts writes no marks, and none is looked for: its text may hold all three ranges. */
    if (!im->placed_count) return;
    refuse(im, im->text_mark_count ? im->text_marks[0].line : 1,
           "a literal holds private-use characters of all three ranges the import marks computed parts with");
}

static void assemble_with(Import *im)
{
    im->text_count = 0;
    im->text_mark_count = 0;
    im->placed_count = 0;
    bool in_string = false, escaped = false;
    for (size_t r = 0; r < im->run_count && !im->failed; ++r) {
        const Piece *p = &im->run[r];
        const size_t before = im->text_count;
        if (!p->hole) {
            /* Copied a source line at a time, so the text keeps where each byte came from. */
            for (size_t i = p->from; i < p->to && im->mark_count;) {
                const size_t m = mark_index(im, i);
                const size_t end = m + 1 < im->mark_count && im->marks[m + 1].at < p->to ? im->marks[m + 1].at : p->to;
                content_put(im, im->pool + i, end - i, im->marks[m].line);
                i = end;
            }
        } else {
            const char *value;
            size_t length;
            bool string;
            uint32_t from_line = 0;
            if (p->expr && plain_value(im, p->expr, p->expr_length, &value, &length, &string, &from_line)) {
                if (p->quote && string) {
                    text_put(im, "\"", 1, p->line);
                    for (size_t i = 0; i < length; ++i) {
                        if (value[i] == '"' || value[i] == '\\') text_put(im, "\\", 1, p->line);
                        text_put(im, value + i, 1, p->line);
                    }
                    text_put(im, "\"", 1, p->line);
                } else content_put(im, value, length, p->line);
                if (from_line) {
                    char expr[48], what[200];
                    expr_text(p, expr, sizeof expr);
                    snprintf(what, sizeof what, "`%s` is set once, on line %u, to %s%.*s%s; read with that value", expr, from_line,
                             string ? "\"" : "", (int)(length < 60 ? length : 60), value, string ? "\"" : "");
                    note(im, im->assumed, &im->assumed_count, p->line, what);
                }
            } else {
                if (PUSH(im, placed, placed_count, placed_capacity)) im->placed[im->placed_count++] = (Placed){im->text_count, in_string, p, 0};
                if (in_string) put_sentinel(im, im->placed_count - 1, p->line);
                else { text_put(im, "\"", 1, p->line); put_sentinel(im, im->placed_count - 1, p->line); text_put(im, "\"", 1, p->line); }
                continue;
            }
        }
        for (size_t i = before; i < im->text_count; ++i) {
            const char c = im->text[i];
            if (in_string) {
                if (escaped) escaped = false;
                else if (c == '\\') escaped = true;
                else if (c == '"') in_string = false;
            } else if (c == '"') in_string = true;
        }
    }
}

/* Where a sentinel of the run's range is in text, which hole it is and how many bytes it takes; false when none. */
static bool find_sentinel(const Import *im, const char *text, size_t length, size_t from, size_t *at, size_t *index, size_t *size)
{
    const size_t n = im->sentinel_base < 0x10000 ? 3 : 4;
    if (!im->placed_count) return false;      /* no computed part, no mark */
    for (size_t i = from; i + n <= length; ++i) {
        const unsigned char a = (unsigned char)text[i];
        uint32_t code;
        if (n == 3 && (a == 0xee || a == 0xef)) code = (uint32_t)(a & 15) << 12 | (uint32_t)(text[i + 1] & 63) << 6 | (uint32_t)(text[i + 2] & 63);
        else if (n == 4 && (a == 0xf3 || a == 0xf4))
            code = (uint32_t)(a & 7) << 18 | (uint32_t)(text[i + 1] & 63) << 12 | (uint32_t)(text[i + 2] & 63) << 6 | (uint32_t)(text[i + 3] & 63);
        else continue;
        if (code >= im->sentinel_base && code < im->sentinel_base + SENTINELS) {
            *at = i;
            *index = code - im->sentinel_base;
            if (size) *size = n;
            return true;
        }
    }
    return false;
}

typedef struct Reading {
    Import *im;
    const ArgandJson *j;
    char op[64], id[96];      /* named in a note only: a longer id is shown cut */
    bool computed;            /* the command holds a hole */
    bool lost;                /* its op or id is computed */
    uint32_t line;
} Reading;

/* A token's decoded string, borrowed from a buffer of the import; NULL when too long. */
static char *decoded(Import *im, const ArgandJson *j, uint32_t token, size_t *length)
{
    const ArgandByteView span = argand_json_span(j, token);
    char *out = (char *)argand_heap_alloc(im->a, span.count + 1);
    if (!out) { im->failed = true; return NULL; }
    if (argand_json_string(j, token, out, span.count + 1, length)) { argand_heap_free(im->a, out); return NULL; }
    return out;
}

static const Placed *sentinel_alone(Import *im, const ArgandJson *j, uint32_t token)
{
    if (argand_json_token(j, token)->type != ARGAND_JSON_STRING) return NULL;
    const ArgandByteView span = argand_json_span(j, token);
    size_t at, index, size;
    if (!find_sentinel(im, span.data, span.count, 1, &at, &index, &size) || at != 1 || span.count != size + 2 || index >= im->placed_count) return NULL;
    return im->placed[index].in_string ? NULL : &im->placed[index];
}

static void computed_note(Reading *g, const Placed *placed, const char *path, const char *how)
{
    char expr[48], what[320];
    expr_text(placed->piece, expr, sizeof expr);
    if (placed->piece->named) snprintf(what, sizeof what, "the %s of %s `%s` has a character given by its name, `%s`, which the import does not look up; %s", path, g->op, g->id, expr, how);
    else snprintf(what, sizeof what, "the %s of %s `%s` is computed (from `%s`); %s", path, g->op, g->id, expr, how);
    note(g->im, g->im->unread, &g->im->unread_count, placed->piece->line ? placed->piece->line : g->line, what);
}

/* Write a value with its holes set aside: computed text shown as "…", a computed value left out. */
static void write_clean(Reading *g, ArgandJsonWriter *w, uint32_t at, const char *path, int depth)
{
    const ArgandJson *j = g->j;
    const ArgandJsonToken *t = argand_json_token(j, at);
    if (t->type == ARGAND_JSON_STRING) {
        size_t length = 0, s_at, index;
        char *text = decoded(g->im, j, at, &length);
        if (!text) { argand_json_write_raw(w, argand_json_span(j, at)); return; }
        size_t from = 0;
        char *clean = (char *)argand_heap_alloc(g->im->a, length * 2 + 4);
        size_t n = 0;
        if (!clean) { g->im->failed = true; argand_heap_free(g->im->a, text); return; }
        size_t size;
        while (find_sentinel(g->im, text, length, from, &s_at, &index, &size)) {
            memcpy(clean + n, text + from, s_at - from);
            n += s_at - from;
            memcpy(clean + n, "\xe2\x80\xa6", 3);   /* … */
            n += 3;
            if (index < g->im->placed_count) computed_note(g, &g->im->placed[index], path, "shown as `\xe2\x80\xa6`");
            from = s_at + size;
        }
        memcpy(clean + n, text + from, length - from);
        n += length - from;
        argand_json_write_string(w, (ArgandByteView){clean, n});
        argand_heap_free(g->im->a, clean);
        argand_heap_free(g->im->a, text);
        return;
    }
    if (t->type != ARGAND_JSON_OBJECT && t->type != ARGAND_JSON_ARRAY) { argand_json_write_raw(w, argand_json_span(j, at)); return; }
    const bool object = t->type == ARGAND_JSON_OBJECT;
    argand_json_write_begin(w, object ? '{' : '[');
    size_t item = 0;
    for (uint32_t child = argand_json_first(j, at); child != ARGAND_JSON_NONE; child = argand_json_after(j, at, child), ++item) {
        const uint32_t value = object ? child + 1 : child;
        char sub[200], key[96] = "";
        if (object) {
            size_t length = 0;
            char *name = decoded(g->im, j, child, &length);
            size_t s_at, index;
            if (name && find_sentinel(g->im, name, length, 0, &s_at, &index, NULL)) {
                if (index < g->im->placed_count) computed_note(g, &g->im->placed[index], path[0] ? path : "fields", "a member whose name is computed is left out");
                argand_heap_free(g->im->a, name);
                continue;
            }
            snprintf(key, sizeof key, "%s", name ? name : "?");
            if (name) argand_heap_free(g->im->a, name);
            snprintf(sub, sizeof sub, "%s%s%s", path, path[0] ? "." : "", key);
        } else snprintf(sub, sizeof sub, "%s[%zu]", path[0] ? path : "list", item);
        const Placed *alone_hole = sentinel_alone(g->im, j, value);
        if (alone_hole) {
            computed_note(g, alone_hole, object ? sub : (path[0] ? path : "list"), object ? "left at its default" : "an item left out");
            continue;
        }
        if (object) argand_json_write_key(w, key);
        if (depth > 60) argand_json_write_raw(w, argand_json_span(j, value));
        else write_clean(g, w, value, sub, depth + 1);
    }
    argand_json_write_end(w);
}

static bool has_sentinel(const Import *im, const ArgandByteView span)
{
    size_t at, index;
    return find_sentinel(im, span.data, span.count, 0, &at, &index, NULL);
}

static bool string_member(const ArgandJson *j, uint32_t object, const char *name, char *out, size_t capacity)
{
    const uint32_t at = argand_json_field(j, object, name);
    out[0] = 0;
    return at != ARGAND_JSON_NONE && argand_json_token(j, at)->type == ARGAND_JSON_STRING && !argand_json_string(j, at, out, capacity, NULL);
}

static uint32_t line_of(const Import *im, const ArgandJson *j, uint32_t token)
{
    const ArgandByteView span = argand_json_span(j, token);
    return text_line(im, (size_t)(span.data - argand_json_text(j).data));
}

/* One command object at token at. */
static void read_command(Import *im, const ArgandJson *j, uint32_t at)
{
    Reading g = {im, j, "", "", false, false, line_of(im, j, at)};
    const uint32_t op = argand_json_field(j, at, "op"), id = argand_json_field(j, at, "id");
    const ArgandByteView span = argand_json_span(j, at);
    if ((op != ARGAND_JSON_NONE && has_sentinel(im, argand_json_span(j, op))) || (id != ARGAND_JSON_NONE && has_sentinel(im, argand_json_span(j, id)))) {
        char what[160];
        snprintf(what, sizeof what, "a scene command whose %s is computed; not imported", op != ARGAND_JSON_NONE && has_sentinel(im, argand_json_span(j, op)) ? "op" : "id");
        note(im, im->unread, &im->unread_count, g.line, what);
        return;
    }
    string_member(j, at, "op", g.op, sizeof g.op);
    if (!string_member(j, at, "id", g.id, sizeof g.id)) {
        const uint32_t named = argand_json_field(j, at, "id");
        if (named != ARGAND_JSON_NONE && argand_json_token(j, named)->type == ARGAND_JSON_STRING) {
            const ArgandByteView raw = argand_json_span(j, named);
            snprintf(g.id, sizeof g.id, "%.*s...", (int)(sizeof g.id - 5 < raw.count - 2 ? sizeof g.id - 5 : raw.count - 2), (const char *)raw.data + 1);
        }
    }
    argand_json_write_begin(im->commands, '{');
    argand_json_write_key(im->commands, "line");
    argand_json_write_integer(im->commands, g.line);
    argand_json_write_key(im->commands, "command");
    const bool computed = has_sentinel(im, span);
    if (computed) write_clean(&g, im->commands, at, "", 0);
    else argand_json_write_raw(im->commands, span);
    if (computed) {
        /* Its computed parts were left out: a scene that refuses it may be refusing what is missing. */
        argand_json_write_key(im->commands, "computed");
        argand_json_write_bool(im->commands, true);
    }
    argand_json_write_end(im->commands);
    ++im->command_count;
}

static bool is_command(const ArgandJson *j, uint32_t at)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_OBJECT) return false;
    const uint32_t op = argand_json_field(j, at, "op");
    return op != ARGAND_JSON_NONE && argand_json_token(j, op)->type == ARGAND_JSON_STRING;
}

static bool is_feed(const ArgandJson *j, uint32_t at)
{
    return argand_json_token(j, at)->type == ARGAND_JSON_OBJECT && argand_json_field(j, at, "field") != ARGAND_JSON_NONE && argand_json_field(j, at, "source") != ARGAND_JSON_NONE;
}

/* Whether an array holds only commands and arrays of them (a transaction, or steps). */
static bool command_list(const ArgandJson *j, uint32_t at, int depth)
{
    if (argand_json_token(j, at)->type != ARGAND_JSON_ARRAY || depth > 2) return false;
    bool any = false;
    for (uint32_t c = argand_json_first(j, at); c != ARGAND_JSON_NONE; c = argand_json_after(j, at, c)) {
        if (is_command(j, c) && !is_feed(j, c)) any = true;
        else if (argand_json_token(j, c)->type == ARGAND_JSON_ARRAY && command_list(j, c, depth + 1)) any = true;
        else return false;
    }
    return any;
}

static void read_commands(Import *im, const ArgandJson *j, uint32_t at, int depth)
{
    for (uint32_t c = argand_json_first(j, at); c != ARGAND_JSON_NONE; c = argand_json_after(j, at, c)) {
        if (argand_json_token(j, c)->type == ARGAND_JSON_ARRAY && depth < 4) read_commands(im, j, c, depth + 1);
        else if (is_command(j, c)) read_command(im, j, c);
        else note(im, im->unread, &im->unread_count, line_of(im, j, c), "a step that is not a scene command; not imported");
    }
}

/* Whether the text's brackets close where it ends (outside JSON strings). */
static bool balanced(const char *text, size_t length)
{
    int depth = 0;
    bool in_string = false, escaped = false, opened = false;
    for (size_t i = 0; i < length; ++i) {
        const char c = text[i];
        if (in_string) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') in_string = false;
            continue;
        }
        if (c == '"') in_string = true;
        else if (c == '{' || c == '[') { ++depth; opened = true; }
        else if (c == '}' || c == ']') { if (--depth < 0) return false; }
        else if (depth == 0 && opened && c != ' ' && c != '\n' && c != '\t' && c != '\r') return false;
    }
    return depth == 0 && !in_string;
}

/* Whether text names a scene op: "op" followed by a colon. */
static bool mentions_op(const char *text, size_t length)
{
    for (size_t i = 0; i + 4 <= length; ++i) {
        if (memcmp(text + i, "\"op\"", 4)) continue;
        size_t k = i + 4;
        while (k < length && (text[k] == ' ' || text[k] == '\t' || text[k] == '\n' || text[k] == '\r')) ++k;
        if (k < length && text[k] == ':') return true;
    }
    return false;
}

static void refuse(Import *im, uint32_t line, const char *why)
{
    if (im->refused) return;
    char at[32];
    snprintf(at, sizeof at, "line %u", line);
    im->s->error[0] = 0;
    im->refused = scene_fail(im->s, at, why);
}

/* Read the assembled text of one run. A command that is not valid JSON is
 * refused when last is set; otherwise false is returned, to try it again
 * read as a format. */
static bool read_run(Import *im, bool last)
{
    size_t start = 0;
    while (start < im->text_count && (im->text[start] == ' ' || im->text[start] == '\n' || im->text[start] == '\t' || im->text[start] == '\r')) ++start;
    if (start >= im->text_count || (im->text[start] != '{' && im->text[start] != '[')) return true;
    const uint32_t line = text_line(im, start);
    ArgandJson *j = NULL;
    ArgandJsonError error;
    const ArgandResult parsed = argand_json_parse(argand_allocator_arg(im->a), (ArgandByteView){im->text, im->text_count}, &import_limits, &j, &error);
    /* Out of memory is not invalid JSON: it is said as what it is. */
    if (parsed == ARGAND_RESULT_ALLOCATION_FAILED) { im->failed = true; return true; }
    if (parsed) {
        if (!mentions_op(im->text, im->text_count)) return true;
        char why[260];
        const uint32_t at = text_line(im, error.offset < im->text_count ? error.offset : im->text_count ? im->text_count - 1 : 0);
        if (im->placed_count) {
            snprintf(why, sizeof why, "a scene command put together at run time does not read as JSON with its computed parts set aside (%s); not imported", error.message);
            note(im, im->unread, &im->unread_count, line, why);
        } else if (!balanced(im->text, im->text_count)) {
            note(im, im->unread, &im->unread_count, line, "part of a scene command whose rest is put together at run time; not imported");
        } else {
            if (!last) return false;
            snprintf(why, sizeof why, "a scene command that is not valid JSON: %s", error.message);
            refuse(im, at, why);
        }
        return true;
    }
    /* No object holds more members than a scene command or document can mean: past that, the file is refused. */
    for (uint32_t t = 0; t < (uint32_t)argand_json_count(j); ++t)
        if (argand_json_token(j, t)->type == ARGAND_JSON_OBJECT && argand_json_token(j, t)->count > OBJECT_MEMBERS_MAX) {
            char why[160];
            snprintf(why, sizeof why, "an object with more than %d members; the import reads objects of up to that many", OBJECT_MEMBERS_MAX);
            refuse(im, text_line(im, argand_json_token(j, t)->start), why);
            argand_json_destroy(j);
            return true;
        }
    const ArgandJsonToken *root = argand_json_token(j, 0);
    if (root->type == ARGAND_JSON_OBJECT) {
        char format[40];
        const uint32_t steps = argand_json_field(j, 0, "steps");
        if (string_member(j, 0, "format", format, sizeof format) && scene_pack_format(format)) {
            argand_json_write_begin(im->packs, '{');
            argand_json_write_key(im->packs, "line");
            argand_json_write_integer(im->packs, line);
            argand_json_write_key(im->packs, "pack");
            argand_json_write_raw(im->packs, argand_json_span(j, 0));
            argand_json_write_end(im->packs);
            ++im->pack_count;
        } else if (string_member(j, 0, "schema", format, sizeof format) && !strcmp(format, "argand.screens.v1")) {
            /* Several screens and the way between them: whole or not at all, for a player; its commands are of many scenes. */
            if (has_sentinel(im, argand_json_span(j, 0))) {
                note(im, im->unread, &im->unread_count, line, "a document of several screens with parts put together at run time; not imported");
                argand_json_destroy(j);
                return true;
            }
            argand_json_write_begin(im->screens, '{');
            argand_json_write_key(im->screens, "line");
            argand_json_write_integer(im->screens, line);
            argand_json_write_key(im->screens, "document");
            argand_json_write_raw(im->screens, argand_json_span(j, 0));
            argand_json_write_end(im->screens);
            ++im->screens_count;
        } else if (steps != ARGAND_JSON_NONE && argand_json_token(j, steps)->type == ARGAND_JSON_ARRAY) {
            const uint32_t size = argand_json_field(j, 0, "size");
            if (!im->sized && size != ARGAND_JSON_NONE && argand_json_token(j, size)->type == ARGAND_JSON_ARRAY && argand_json_token(j, size)->count == 2) {
                const uint32_t a = argand_json_first(j, size), b = argand_json_after(j, size, a);
                if (argand_json_token(j, a)->type == ARGAND_JSON_NUMBER && argand_json_token(j, b)->type == ARGAND_JSON_NUMBER) {
                    im->size[0] = argand_json_token(j, a)->number;
                    im->size[1] = argand_json_token(j, b)->number;
                    im->sized = true;
                }
            }
            read_commands(im, j, steps, 0);
        } else if (is_command(j, 0)) read_command(im, j, 0);
    } else if (root->type == ARGAND_JSON_ARRAY && root->count) {
        bool feeds = true;
        for (uint32_t c = argand_json_first(j, 0); c != ARGAND_JSON_NONE && feeds; c = argand_json_after(j, 0, c)) feeds = is_feed(j, c);
        if (feeds) {
            Reading g = {im, j, "live data", "", false, false, line};
            argand_json_write_begin(im->feeds, '{');
            argand_json_write_key(im->feeds, "line");
            argand_json_write_integer(im->feeds, line);
            argand_json_write_key(im->feeds, "entries");
            if (has_sentinel(im, argand_json_span(j, 0))) write_clean(&g, im->feeds, 0, "", 0);
            else argand_json_write_raw(im->feeds, argand_json_span(j, 0));
            argand_json_write_end(im->feeds);
            ++im->feed_count;
        } else if (command_list(j, 0, 0)) read_commands(im, j, 0, 0);
    }
    argand_json_destroy(j);
    return true;
}

/* ---- the carried project ---- */

static void trim(const char **text, size_t *length)
{
    while (*length && (**text == ' ' || **text == '\t')) { ++*text; --*length; }
    while (*length && ((*text)[*length - 1] == ' ' || (*text)[*length - 1] == '\t' || (*text)[*length - 1] == '\r')) --*length;
}

static void read_project(Import *im)
{
    for (size_t c = 0; c < im->comment_count; ++c) {
        const char *text = im->src + im->comments[c].from;
        size_t length = im->comments[c].to - im->comments[c].from;
        trim(&text, &length);
        if (!is_mark(text, length, " begin")) continue;
        const uint32_t line = im->comments[c].line;
        /* The base64 lines that follow, up to the end marker. */
        size_t total = 0, k = c + 1;
        bool closed = false;
        for (; k < im->comment_count; ++k) {
            const char *t = im->src + im->comments[k].from;
            size_t n = im->comments[k].to - im->comments[k].from;
            trim(&t, &n);
            if (is_mark(t, n, " end")) { closed = true; break; }
            total += n;
        }
        char *joined = closed ? (char *)argand_heap_alloc(im->a, total + 1) : NULL;
        if (closed && !joined) im->failed = true;
        size_t at = 0;
        for (size_t m = c + 1; joined && m < k; ++m) {
            const char *t = im->src + im->comments[m].from;
            size_t n = im->comments[m].to - im->comments[m].from;
            trim(&t, &n);
            memcpy(joined + at, t, n);
            at += n;
        }
        size_t count = 0;
        char *bytes = NULL;
        bool ok = joined && !argand_base64_decode((ArgandByteView){joined, at}, NULL, 0, &count);
        if (ok) {
            bytes = (char *)argand_heap_alloc(im->a, count + 1);
            if (!bytes) im->failed = true;
            ok = bytes && !argand_base64_decode((ArgandByteView){joined, at}, bytes, count, &count);
        }
        ArgandJson *j = NULL;
        const ArgandResult parsed = ok ? argand_json_parse(argand_allocator_arg(im->a), (ArgandByteView){bytes, count}, &import_limits, &j, NULL) : ARGAND_RESULT_OK;
        if (parsed == ARGAND_RESULT_ALLOCATION_FAILED) im->failed = true;
        if (ok && !parsed && argand_json_token(j, 0)->type == ARGAND_JSON_OBJECT) {
            im->project = bytes;
            im->project_length = count;
            im->project_line = line;
            bytes = NULL;
        } else note(im, im->unread, &im->unread_count, line, "the Argand Stage project in the comments does not decode; the scene is read from its commands");
        if (j) argand_json_destroy(j);
        argand_heap_free(im->a, bytes);
        argand_heap_free(im->a, joined);
        return;
    }
}

/* ---- Argand calls ---- */

typedef struct Realized { const char *name; size_t length; const char *op; } Realized;

/* Each C function an op of the scene realizes, by name, in a table made the first time it is asked. */
static void realized_all(Import *im)
{
    size_t names = 0;
    for (size_t i = 0; i < im->s->op_count; ++i)
        for (const char *p = im->s->ops[i].op.realizes ? im->s->ops[i].op.realizes : ""; *p; ++p) names += *p != ' ' && (p[1] == ' ' || !p[1]);
    size_t capacity = 16;
    while (capacity < names * 2) capacity *= 2;
    im->realized = (Realized *)argand_heap_zalloc(im->a, capacity * sizeof *im->realized);
    if (!im->realized) { im->failed = true; return; }
    im->realized_capacity = capacity;
    for (size_t i = 0; i < im->s->op_count; ++i)
        for (const char *p = im->s->ops[i].op.realizes ? im->s->ops[i].op.realizes : ""; *p;) {
            while (*p == ' ') ++p;
            const char *end = p;
            while (*end && *end != ' ') ++end;
            if (end > p) {
                size_t at = hash_bytes(p, (size_t)(end - p)) & (capacity - 1);
                while (im->realized[at].name && !(im->realized[at].length == (size_t)(end - p) && !memcmp(im->realized[at].name, p, (size_t)(end - p))))
                    at = (at + 1) & (capacity - 1);
                if (!im->realized[at].name) im->realized[at] = (Realized){p, (size_t)(end - p), im->s->ops[i].op.name};
            }
            p = end;
        }
}

/* The registered op whose realizes list names a C function (argand_label_mount: label), or NULL. */
static const char *op_realizing(Import *im, const char *name, size_t length)
{
    if (!im->realized) realized_all(im);
    if (!im->realized) return NULL;
    for (size_t at = hash_bytes(name, length) & (im->realized_capacity - 1);; at = (at + 1) & (im->realized_capacity - 1)) {
        const Realized *r = &im->realized[at];
        if (!r->name) return NULL;
        if (r->length == length && !memcmp(r->name, name, length)) return r->op;
    }
}

static void count_calls(Import *im)
{
    for (size_t k = 0; k < im->token_count; ++k) {
        const Token *t = &im->tokens[k];
        if (t->kind == K_IDENT && t->to - t->from > 3 && is_call(im->src + t->from, t->to - t->from) && is_punct(im, k + 1, '(')) {
            ++im->calls;
            /* A call the scene vocabulary stands for: which op, by line. Its arguments are not read. */
            const char *op = op_realizing(im, im->src + t->from, t->to - t->from);
            if (op && im->typed && im->typed_count < LIST_MAX) {
                argand_json_write_begin(im->typed, '{');
                argand_json_write_key(im->typed, "line");
                argand_json_write_integer(im->typed, t->line);
                argand_json_write_key(im->typed, "call");
                argand_json_write_string(im->typed, (ArgandByteView){im->src + t->from, t->to - t->from});
                argand_json_write_key(im->typed, "op");
                argand_json_write_text(im->typed, op);
                argand_json_write_end(im->typed);
                ++im->typed_count;
            }
        }
        else if (t->kind == K_STRING && t->pieces == 1 && !im->pieces[t->piece].hole) {
            /* An import of a binding: "github.com/arf-io/argand/...", "@arf-io/argand". */
            const Piece *p = &im->pieces[t->piece];
            const size_t n = p->to - p->from;
            bool binding = false;
            for (size_t i = 0; i < n && !binding; ++i) binding = is_package(im->pool + p->from + i, n - i);
            if (binding) ++im->calls;
        } else if ((im->lang == LANG_PYTHON || im->lang == LANG_RUST) && t->kind == K_IDENT && (is_word(im, k, "import") || is_word(im, k, "from") || is_word(im, k, "use")) &&
                   is_word(im, k + 1, "argand"))
            ++im->calls;
    }
}

/* ---- the whole file ---- */

static bool language_of(const char *name, Lang *out)
{
    const char *dot = name ? strrchr(name, '.') : NULL;
    if (!dot) return false;
    char ext[8] = "";
    const size_t n = strlen(dot + 1);
    if (!n || n >= sizeof ext) return false;
    for (size_t i = 0; i < n; ++i) ext[i] = (char)(dot[1 + i] >= 'A' && dot[1 + i] <= 'Z' ? dot[1 + i] + 32 : dot[1 + i]);
    static const struct { const char *ext; Lang lang; } table[] = {
        {"c", LANG_C}, {"h", LANG_C}, {"rs", LANG_RUST}, {"go", LANG_GO}, {"py", LANG_PYTHON},
        {"ts", LANG_TS}, {"mts", LANG_TS}, {"tsx", LANG_TS},
    };
    for (size_t i = 0; i < sizeof table / sizeof table[0]; ++i)
        if (!strcmp(ext, table[i].ext)) { *out = table[i].lang; return true; }
    return false;
}

/* The first byte that makes the text not text: a NUL or invalid UTF-8; false when there is none. */
static bool binary_at(const char *s, size_t n, size_t *at)
{
    for (size_t i = 0; i < n;) {
        const unsigned char c = (unsigned char)s[i];
        if (!c) { *at = i; return true; }
        if (c < 0x80) { ++i; continue; }
        const size_t more = c >= 0xc2 && c <= 0xdf ? 1 : c >= 0xe0 && c <= 0xef ? 2 : c >= 0xf0 && c <= 0xf4 ? 3 : 0;
        if (!more || i + more >= n) { *at = i; return true; }
        for (size_t k = 1; k <= more; ++k)
            if (((unsigned char)s[i + k] & 0xc0) != 0x80) { *at = i; return true; }
        i += more + 1;
    }
    return false;
}

static void free_import(Import *im)
{
    argand_heap_free(im->a, im->tokens);
    argand_heap_free(im->a, im->pieces);
    argand_heap_free(im->a, im->pool);
    argand_heap_free(im->a, im->marks);
    argand_heap_free(im->a, im->comments);
    argand_heap_free(im->a, im->run);
    argand_heap_free(im->a, im->text);
    argand_heap_free(im->a, im->text_marks);
    argand_heap_free(im->a, im->placed);
    argand_heap_free(im->a, im->project);
    argand_heap_free(im->a, im->match);
    argand_heap_free(im->a, im->bindings);
    argand_heap_free(im->a, im->realized);
    argand_json_writer_destroy(im->commands);
    argand_json_writer_destroy(im->feeds);
    argand_json_writer_destroy(im->packs);
    argand_json_writer_destroy(im->screens);
    argand_json_writer_destroy(im->unread);
    argand_json_writer_destroy(im->assumed);
    argand_json_writer_destroy(im->typed);
}

static void write_list(ArgandJsonWriter *out, const char *key, ArgandJsonWriter *list)
{
    argand_json_write_end(list);
    argand_json_write_key(out, key);
    argand_json_write_raw(out, argand_json_writer_view(list));
}

ArgandResult argand_scene_import(ArgandScene *scene, const char *name, ArgandByteView source, ArgandJsonWriter *out)
{
    if (!scene || !name || !out || (!source.data && source.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (scene->trial) return ARGAND_RESULT_WRONG_PHASE;
    scene->error[0] = 0;
    Import im;
    memset(&im, 0, sizeof im);
    im.s = scene;
    im.a = &scene->allocator;
    im.name = name;
    im.src = source.data ? source.data : "";
    im.n = source.count;
    char why[200];
    const char *slash = strrchr(name, '/');
    const char *base = slash ? slash + 1 : name;
    if (!language_of(name, &im.lang)) {
        snprintf(why, sizeof why, "not a C, Rust, Go, Python or TypeScript source (.c .h .rs .go .py .ts .mts .tsx)");
        return scene_fail(scene, base, why);
    }
    if (source.count > ARGAND_SCENE_IMPORT_BYTES) {
        snprintf(why, sizeof why, "%.1f MiB; the import reads files up to %u MiB", (double)source.count / 1048576.0, (unsigned)(ARGAND_SCENE_IMPORT_BYTES >> 20));
        return scene_fail(scene, base, why);
    }
    size_t bad;
    if (binary_at(im.src, im.n, &bad)) {
        uint32_t line = 1;
        for (size_t i = 0; i < bad; ++i) line += im.src[i] == '\n';
        snprintf(why, sizeof why, "not text: %s at line %u", im.src[bad] ? "a byte that is not UTF-8" : "a NUL byte", line);
        return scene_fail(scene, base, why);
    }
    ArgandResult r = ARGAND_RESULT_OK;
    ArgandJsonWriter **lists[] = {&im.commands, &im.feeds, &im.packs, &im.screens, &im.unread, &im.assumed, &im.typed};
    for (size_t i = 0; i < sizeof lists / sizeof lists[0] && !r; ++i) {
        r = argand_json_writer_create(argand_allocator_arg(im.a), 0, lists[i]);
        if (!r) argand_json_write_begin(*lists[i], '[');
    }
    if (!r) lex(&im);
    if (!r && !im.failed && !im.refused) match_brackets(&im);
    if (!r && !im.failed && !im.refused) {
        read_project(&im);
        Arg args[ARGS_MAX];
        for (size_t k = 0; k < im.token_count && !im.failed && !im.refused;) {
            const Token *t = &im.tokens[k];
            size_t first = k, end;
            if (im.lang == LANG_RUST && is_word(&im, k, "concat") && is_punct(&im, k + 1, '!') && is_punct(&im, k + 2, '(')) {
                /* concat!("a", "b", ...): one literal. */
                im.run_count = 0;
                end = after_close(&im, k + 2);
                for (size_t m = k + 3; m + 1 < end; ++m) if (im.tokens[m].kind == K_STRING) run_string(&im, m);
            } else if (t->kind == K_STRING) {
                end = collect_run(&im, k);
            } else { ++k; continue; }
            size_t arg_count = 0;
            const Token *callee = NULL;
            const char style = format_call(&im, first, end, args, &arg_count, false, &callee);
            char applied = style;
            if (style) apply_format(&im, style, args, arg_count);
            if (im.refused) break;
            assemble(&im);
            if (!im.failed && !read_run(&im, style != 0)) {
                /* Not JSON as written: perhaps the format of a call of the program's own that passes values after it. */
                const char again = format_call(&im, first, end, args, &arg_count, true, &callee);
                if (again) {
                    applied = again;
                    apply_format(&im, again, args, arg_count);
                    if (im.refused) break;
                    assemble(&im);
                }
                const size_t assumed = im.assumed_count, unread = im.unread_count, commands = im.command_count;
                if (!im.failed) read_run(&im, true);
                if (again && !im.refused && (im.command_count > commands || im.unread_count > unread || im.assumed_count > assumed)) {
                    char what[200];
                    snprintf(what, sizeof what, "the text passed to `%.*s` is read as a %s format, with the values after it", (int)(callee->to - callee->from),
                             im.src + callee->from, again == 'b' ? "{}" : "printf");
                    note(&im, im.assumed, &im.assumed_count, im.tokens[first].line, what);
                }
            }
            /* The values a format took are read with it, not again on their own. */
            for (size_t a = 0; applied && a < arg_count; ++a) if (args[a].to > end) end = args[a].to;
            k = end > k ? end : k + 1;
        }
        count_calls(&im);
    }
    for (int k = 0; k < 2 && !r; ++k) {
        const size_t more = k ? im.assumed_more : im.unread_more;
        if (!more) continue;
        char what[160];
        snprintf(what, sizeof what, "and %zu more like these, from this line on, not listed", more);
        ArgandJsonWriter *list = k ? im.assumed : im.unread;
        argand_json_write_begin(list, '{');
        argand_json_write_key(list, "line");
        argand_json_write_integer(list, k ? im.assumed_more_line : im.unread_more_line);
        argand_json_write_key(list, "what");
        argand_json_write_text(list, what);
        argand_json_write_end(list);
    }
    /* A list that could not be written whole is memory that ran out. */
    for (size_t i = 0; i < sizeof lists / sizeof lists[0] && !r; ++i)
        if (*lists[i] && argand_json_writer_status(*lists[i]) != ARGAND_RESULT_OK) im.failed = true;
    if (!r && im.failed) r = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!r && im.refused) r = im.refused;
    if (!r && !im.command_count && !im.feed_count && !im.pack_count && !im.screens_count && !im.project && !im.unread_count && !im.calls)
        r = scene_fail(scene, base, "no scene commands and no Argand calls found");
    if (!r) {
        argand_json_writer_reset(out);
        argand_json_write_begin(out, '{');
        argand_json_write_key(out, "language");
        argand_json_write_text(out, lang_names[im.lang]);
        write_list(out, "commands", im.commands);
        write_list(out, "feeds", im.feeds);
        write_list(out, "packs", im.packs);
        if (im.screens_count) write_list(out, "screens", im.screens);
        if (im.sized) {
            argand_json_write_key(out, "size");
            argand_json_write_begin(out, '[');
            argand_json_write_number(out, im.size[0]);
            argand_json_write_number(out, im.size[1]);
            argand_json_write_end(out);
        }
        if (im.project) {
            argand_json_write_key(out, "project");
            argand_json_write_begin(out, '{');
            argand_json_write_key(out, "line");
            argand_json_write_integer(out, im.project_line);
            argand_json_write_key(out, "text");
            argand_json_write_string(out, (ArgandByteView){im.project, im.project_length});
            argand_json_write_end(out);
        }
        write_list(out, "unread", im.unread);
        write_list(out, "assumed", im.assumed);
        write_list(out, "typed", im.typed);
        argand_json_write_key(out, "calls");
        argand_json_write_integer(out, (int64_t)im.calls);
        argand_json_write_end(out);
        r = argand_json_writer_status(out);
    }
    free_import(&im);
    return r;
}
