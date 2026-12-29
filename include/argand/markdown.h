#ifndef ARGAND_MARKDOWN_H
#define ARGAND_MARKDOWN_H

#include <argand/code.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A color of zeroes is the stock one. Every emphasis is a color and, unless the options say plain, the letters that go
 * with it (frame.h): strong is bold, emphasis slanted, struck is struck, a link underlined, a heading bold. A terminal
 * that shows no such letters shows the colors. */
typedef struct ArgandMarkdownStyle {
    ArgandRgba text;
    ArgandRgba marks;               /* Bullets and numbers, the bar of a quote, rules, the lines of a table. */
    ArgandRgba heading[6];          /* From the largest down. */
    ArgandRgba strong, emphasis, strike, link;
    ArgandRgba code, code_background;   /* In a line of text. */
    ArgandRgba background;          /* Behind everything. Zeroes leave what is there. */
    const ArgandCodeStyle *blocks;  /* Blocks of code (code.h). NULL: the stock colors. Its width is not used. */
    ArgandWidthPolicy width;        /* Zeroes: ambiguous characters are one cell wide, emoji two. */
} ArgandMarkdownStyle;

typedef struct ArgandMarkdownOptions {
    ArgandByteView text;            /* UTF-8, copied. */
    bool open;                      /* More of it is on its way. What is begun at its end, such as **bold or a link, is shown as
                                     * if it were finished, and a mark that could still become anything waits. */
    const ArgandMarkdownStyle *style;       /* NULL: the stock colors. */
    const ArgandCodeLanguage *languages;    /* Yours for blocks of code, asked before the SDK's. Copied. */
    size_t language_count;
    bool ascii;                     /* - * + | in place of lines, bullets and bars. */
    uint32_t tab_stop;              /* In blocks of code. Zero is 4. */
    size_t max_bytes;               /* A longer text is OUT_OF_RANGE. Zero allows 1 MiB. */
    uint32_t max_depth;             /* Quotes and lists within each other, and at most 64. What is deeper stays text. Zero is 16. */
    uint32_t max_columns;           /* Of a table. One with more stays text. Zero is 32. */
    bool plain;                     /* Emphasis as colors alone: nothing bold, slanted, underlined or struck. */
} ArgandMarkdownOptions;

/* Markdown, laid out for the width there is: headings, paragraphs, bulleted, numbered and task lists, quotes, code, tables
 * and rules; *emphasis*, **strong**, ~~struck~~, `code`, [links](https://example.org), [by name][ref], <https://...> and
 * bare addresses; backslashes and &entities;. Text that is no Markdown is shown as it is, and so is HTML, except that <br>
 * ends a line. A picture is its description, leading to its address. It is not all of CommonMark: docs/areas/markdown.md has
 * what differs.
 *
 * It has no scroll of its own: put it into a viewport (viewport.h). Links lead where they say in a terminal and on a page
 * that have links (present.h). */
ArgandResult argand_markdown_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMarkdownOptions *options,
                                   ArgandNodeId *out);
/* Replace everything; where only the text is another one, as argand_markdown_set. A failure of this or of the next two leaves
 * it as it was. */
ArgandResult argand_markdown_configure(ArgandTree *tree, ArgandNodeId node, const ArgandMarkdownOptions *options);
/* Replace the text and keep the rest. When it begins with the text that is there, only what is new is read. */
ArgandResult argand_markdown_set(ArgandTree *tree, ArgandNodeId node, ArgandByteView text, bool open);
/* Add to the text, as it arrives. While it is open it may end within a character, whose rest comes with the next call.
 * Blocks that are finished are not read again, so a long answer costs no more per word than a short one. */
ArgandResult argand_markdown_append(ArgandTree *tree, ArgandNodeId node, ArgandByteView more, bool open);

typedef struct ArgandMarkdownView {
    size_t bytes;                   /* Of the text so far. */
    size_t blocks;                  /* Paragraphs, lists, tables and so on, one under another. */
    bool open;
} ArgandMarkdownView;
ArgandResult argand_markdown_view(const ArgandTree *tree, ArgandNodeId node, ArgandMarkdownView *out);

#ifdef __cplusplus
}
#endif
#endif
