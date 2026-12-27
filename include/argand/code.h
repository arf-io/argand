#ifndef ARGAND_CODE_H
#define ARGAND_CODE_H

#include <argand/component.h>
#include <argand/text.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What a piece of a program's text is. */
typedef enum ArgandCodeKind {
    ARGAND_CODE_PLAIN, ARGAND_CODE_COMMENT, ARGAND_CODE_KEYWORD, ARGAND_CODE_TYPE, ARGAND_CODE_CONSTANT,
    ARGAND_CODE_STRING, ARGAND_CODE_NUMBER, ARGAND_CODE_NAME, ARGAND_CODE_FUNCTION
} ArgandCodeKind;
enum { ARGAND_CODE_KINDS = 9 };

/* A language, as far as its colors go. Every member is a list with spaces between its items, and may be empty. In a list
 * of pairs, what opens is followed by what closes. */
typedef struct ArgandCodeLanguage {
    ArgandByteView names;           /* What it is called, in any case: "c h". */
    ArgandByteView keywords, types, constants;
    ArgandByteView comments;        /* What begins a comment that ends with its line: "//". */
    ArgandByteView comment_pairs;   /* Comments that end where they say, on any line. */
    ArgandByteView strings;         /* Pairs around a string of one line, in which a backslash takes the next character with it. */
    ArgandByteView long_strings;    /* The same over many lines. */
    ArgandByteView raw_strings;     /* Over many lines, and a backslash is only itself. */
    ArgandByteView characters;      /* Marks around one character, such as ' where it also begins other things. */
    ArgandByteView marks;           /* A word right after one of these is a NAME, with the mark: "@" or "$". */
    bool nested_comments;           /* Pairs count: a comment in a comment ends by itself. */
    bool capital_types;             /* A word that begins with a capital and has a small letter is a TYPE. */
    bool keys;                      /* A string before a colon is a NAME. */
    bool any_case;                  /* Words count in any case, as in SQL. */
} ArgandCodeLanguage;

/* The languages the SDK knows: C, Go, Python, Rust, TypeScript with JavaScript, JSON, shell, YAML, TOML and SQL. Their lists
 * last as long as the program. */
size_t argand_code_language_count(void);
ArgandResult argand_code_language_at(size_t index, ArgandCodeLanguage *out);
/* The language of this name: the first of yours that has it, else the SDK's. OUT_OF_RANGE if nobody has it, with out as it
 * was. It borrows the lists of the one it found. */
ArgandResult argand_code_language_find(const ArgandCodeLanguage *own, size_t count, ArgandByteView name, ArgandCodeLanguage *out);

/* What is still open from the lines before. Zero before the first line. */
typedef struct ArgandCodeState { uint32_t open, depth; } ArgandCodeState;
typedef struct ArgandCodeRun { ArgandByteSpan source; ArgandCodeKind kind; } ArgandCodeRun;
/* The next piece of a line, from *at on. The line comes without its end, and its pieces follow each other without gaps.
 * False at the end of the line, where *state is ready for the next. The words are found by their looks and not by
 * reading the program, so that half a program has its colors too. NULL for the language gives one plain piece. */
bool argand_code_next(const ArgandCodeLanguage *language, ArgandByteView line, size_t *at, ArgandCodeState *state, ArgandCodeRun *out);

/* A color of zeroes is the stock one. */
typedef struct ArgandCodeStyle {
    ArgandRgba foreground[ARGAND_CODE_KINDS];
    ArgandRgba background;          /* Behind every line, over the whole width. */
    ArgandRgba numbers;
    ArgandWidthPolicy width;        /* Zeroes: ambiguous characters are one cell wide, emoji two. */
} ArgandCodeStyle;

typedef struct ArgandCodeOptions {
    ArgandByteView text;            /* UTF-8, copied. */
    ArgandByteView language;        /* Empty for plain text. A name that nobody has is INVALID_ARGUMENT. */
    const ArgandCodeLanguage *languages;    /* Yours, asked before the SDK's. Used during the call only. */
    size_t language_count;
    const ArgandCodeStyle *style;   /* NULL: the stock colors. */
    bool wrap;                      /* A line that is too long goes on in the next row. Otherwise it ends in an ellipsis. */
    bool numbers;                   /* Number the lines, */
    uint32_t first_number;          /* from this one on. Zero is 1. */
    uint32_t tab_stop;              /* Zero is 4. */
    size_t max_bytes;               /* A longer text is OUT_OF_RANGE. Zero allows 1 MiB. */
} ArgandCodeOptions;

/* The text of a program, in color. It has no scroll of its own: put it into a viewport (viewport.h), which gives it the
 * size it asks for, all of its lines. Only the lines in view are drawn. */
ArgandResult argand_code_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandCodeOptions *options,
                               ArgandNodeId *out);
/* Replace everything. A failure leaves it as it was. */
ArgandResult argand_code_configure(ArgandTree *tree, ArgandNodeId node, const ArgandCodeOptions *options);

#ifdef __cplusplus
}
#endif
#endif
