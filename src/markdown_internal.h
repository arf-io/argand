#ifndef ARGAND_MARKDOWN_INTERNAL_H
#define ARGAND_MARKDOWN_INTERNAL_H

#include <argand/markdown.h>

#include "flow_internal.h"

/* The longest address and the longest name of one. Both bound how far a scan can go for nothing. */
enum { ARGAND_MARKDOWN_ADDRESS = 2048, ARGAND_MARKDOWN_LABEL = 512 };

/* What a link by name leads to: "[name]: address" in the text. */
typedef struct ArgandMarkdownRef {
    uint32_t label, label_count, address, address_count, order;
    uint32_t source;            /* Where the block that gives it begins. */
} ArgandMarkdownRef;

typedef struct ArgandMarkdownRefs {
    ArgandAllocator allocator;
    ArgandMarkdownRef *items;       /* In the order of their names once they are ready, the first of a name first. */
    size_t count, room;
    char *text;
    size_t bytes, bytes_room;
    uint32_t next;                  /* The order of the next one. */
} ArgandMarkdownRefs;

void argand_markdown_refs_release(ArgandMarkdownRefs *refs);
/* Take the definitions that a paragraph begins with; how many bytes of it they are. */
ArgandResult argand_markdown_refs_take(ArgandMarkdownRefs *refs, ArgandByteView text, size_t source, size_t *taken);
/* Copy those of blocks that begin before this byte. */
ArgandResult argand_markdown_refs_keep(const ArgandMarkdownRefs *refs, size_t before, ArgandMarkdownRefs *out);
bool argand_markdown_refs_same(const ArgandMarkdownRefs *a, const ArgandMarkdownRefs *b);
void argand_markdown_refs_ready(ArgandMarkdownRefs *refs);

/* A text without its blocks: the marks in it are read, and what is seen goes into the flow. */
typedef struct ArgandMarkdownInline {
    ArgandFlow *flow;
    const ArgandMarkdownRefs *refs;
    bool open;                      /* The text goes on. */
    bool cell;                      /* One piece in any case, with the breaks in it. */
    uint8_t tone;                   /* Of what has no marks. */
    void *nodes;                    /* Kept between calls; freed by argand_markdown_inline_release. */
    size_t node_room;
} ArgandMarkdownInline;

/* One piece for every line of it that ends with a break: the pieces go to line, with user. */
typedef ArgandResult (*ArgandMarkdownPiece)(void *user, ArgandFlowPiece piece);
ArgandResult argand_markdown_inline(ArgandMarkdownInline *in, ArgandByteView text, ArgandMarkdownPiece line, void *user);
void argand_markdown_inline_release(ArgandMarkdownInline *in);

/* The most quotes and lists within each other, and the most columns of a table, that the options may ask for. */
enum { ARGAND_MARKDOWN_DEPTH = 64, ARGAND_MARKDOWN_COLUMNS = 256 };

typedef struct ArgandMarkdownReading {
    const ArgandCodeLanguage *languages;
    size_t language_count;
    uint32_t max_depth, max_columns;
    bool ascii;
} ArgandMarkdownReading;

/* The names of links in the whole text, ready to be looked up: those that old has from before this byte, where a block
 * begins, and those that are read from there on. */
ArgandResult argand_markdown_names(const ArgandMarkdownReading *how, const ArgandMarkdownRefs *old, ArgandByteView text, size_t from, bool open, ArgandMarkdownRefs *out);
/* Read from this byte on, where a block begins, and add the blocks to the page. */
ArgandResult argand_markdown_read(const ArgandMarkdownReading *how, ArgandByteView text, size_t from, bool open, const ArgandMarkdownRefs *refs, ArgandFlowPage *page);

/* ASCII only, as Markdown counts them. */
static inline bool argand_markdown_space(char c) { return c == ' ' || c == '\t' || c == '\n'; }
static inline bool argand_markdown_mark(char c)
{
    return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

#endif
