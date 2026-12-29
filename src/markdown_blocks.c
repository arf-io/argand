/* The blocks of Markdown, line by line as CommonMark reads them: which of the open quotes and items a line goes on with,
 * what it opens, and what is left of it. A paragraph is collected and read when it ends; everything else is written at
 * once. Each block at the top is a flow of its own. */
#include "markdown_internal.h"

#include <stdio.h>
#include <string.h>

typedef enum Leaf { NOTHING, PARAGRAPH, FENCE, INDENTED, TABLE } Leaf;

typedef struct Level {
    bool quote;
    bool fresh;                 /* Nothing of it is written yet, so its mark is still to come. */
    bool empty;                 /* An item that had no text so far. */
    uint8_t mark_bytes, mark_cells;
    uint32_t content;           /* An item: how far its text is in from where the level around it begins. */
    char mark[40];
} Level;

typedef struct List { char sign; uint32_t number; } List;

typedef struct Blocks {
    const ArgandMarkdownReading *how;
    ArgandMarkdownRefs *refs;
    bool collecting;            /* The first reading, for the names of links. */
    ArgandFlowPage *page;
    ArgandFlow *flow;
    ArgandMarkdownInline in;
    Level levels[ARGAND_MARKDOWN_DEPTH];
    List lists[ARGAND_MARKDOWN_DEPTH + 1];      /* The last item at each depth, as long as another would go on with it. */
    uint32_t count;
    Leaf leaf;
    bool blank;                 /* An empty line since the last one that was written. */
    uint8_t tone;               /* Of the paragraph or heading that is being written. */
    char *text;                 /* A paragraph so far. */
    size_t text_count, text_room;
    char fence;
    uint32_t fence_count, fence_in, waiting;    /* Empty lines of indented code that only count when more of it comes. */
    bool any, known;
    ArgandCodeLanguage language;
    ArgandCodeState state;
    uint32_t table, columns;
} Blocks;

/* ---- a line and where it is read ---- */

typedef struct Cursor {
    ArgandByteView line;
    size_t at;
    uint32_t column, spare;     /* What is left of a tab that was taken in part. */
} Cursor;

static uint32_t indent(const Cursor *c)
{
    uint32_t columns = c->spare;
    for (size_t i = c->at; i < c->line.count; ++i) {
        if (c->line.data[i] == ' ') ++columns;
        else if (c->line.data[i] == '\t') columns += 4 - (c->column + columns) % 4;
        else break;
    }
    return columns;
}

static void advance(Cursor *c, uint32_t columns)
{
    while (columns) {
        if (c->spare) {
            const uint32_t take = c->spare < columns ? c->spare : columns;
            c->spare -= take;
            c->column += take;
            columns -= take;
        } else if (c->at < c->line.count && c->line.data[c->at] == ' ') ++c->at, ++c->column, --columns;
        else if (c->at < c->line.count && c->line.data[c->at] == '\t') ++c->at, c->spare = 4 - c->column % 4;
        else return;
    }
}

static void take(Cursor *c, uint32_t bytes) { c->at += bytes; c->column += bytes; }

static bool ended(const Cursor *c)
{
    for (size_t i = c->at; i < c->line.count; ++i)
        if (c->line.data[i] != ' ' && c->line.data[i] != '\t') return false;
    return true;
}

/* What is left of the line. The line that ends a page has no bytes to point at. */
static ArgandByteView rest(const Cursor *c) { return (ArgandByteView){c->line.data ? c->line.data + c->at : NULL, c->line.count - c->at}; }

static ArgandByteView trimmed(ArgandByteView text)
{
    while (text.count && (text.data[0] == ' ' || text.data[0] == '\t')) ++text.data, --text.count;
    while (text.count && (text.data[text.count - 1] == ' ' || text.data[text.count - 1] == '\t')) --text.count;
    return text;
}

/* ---- writing ---- */

/* What stands before a line, from this many levels. */
static ArgandResult before(Blocks *b, uint32_t levels, bool marks, uint32_t *at, uint32_t *bytes, uint32_t *cells)
{
    static const char spaces[] = "                                        ";
    const char *const bar = b->how->ascii ? "| " : "\xe2\x96\x8e ";
    ArgandResult result = argand_flow_text(b->flow, NULL, 0, at);
    *cells = 0;
    for (uint32_t i = 0; i < levels && result == ARGAND_RESULT_OK; ++i) {
        const Level *level = &b->levels[i];
        if (level->quote) result = argand_flow_text(b->flow, bar, strlen(bar), NULL);
        else if (marks && level->fresh) result = argand_flow_text(b->flow, level->mark, level->mark_bytes, NULL);
        else result = argand_flow_text(b->flow, spaces, level->mark_cells, NULL);
        *cells += level->quote ? 2u : level->mark_cells;
    }
    *bytes = (uint32_t)b->flow->text_count - *at;
    return result;
}

/* Give a line what stands before it, after an empty one where the source has one. */
static ArgandResult lead(Blocks *b, ArgandFlowLine *line)
{
    ArgandResult result = ARGAND_RESULT_OK;
    uint32_t cells;
    line->before_tone = ARGAND_TONE_MARK;
    if (b->blank && b->flow->line_count) {
        ArgandFlowLine gap = {.before_tone = ARGAND_TONE_MARK};
        uint32_t old = 0;
        while (old < b->count && !b->levels[old].fresh) ++old;
        result = before(b, old, false, &gap.before, &gap.before_count, &gap.indent);
        if (result == ARGAND_RESULT_OK) result = argand_flow_line(b->flow, gap);
    }
    b->blank = false;
    if (result == ARGAND_RESULT_OK) result = before(b, b->count, true, &line->before, &line->before_count, &line->indent);
    if (result == ARGAND_RESULT_OK) result = before(b, b->count, false, &line->after, &line->after_count, &cells);
    for (uint32_t i = 0; i < b->count; ++i) b->levels[i].fresh = false;
    return result;
}

static ArgandResult write_line(Blocks *b, ArgandFlowLine line)
{
    const ArgandResult result = lead(b, &line);
    return result == ARGAND_RESULT_OK ? argand_flow_line(b->flow, line) : result;
}

static ArgandResult write_piece(void *user, ArgandFlowPiece piece)
{
    Blocks *b = user;
    return write_line(b, (ArgandFlowLine){.piece = piece, .tone = b->tone});
}

static ArgandResult write_text(Blocks *b, ArgandByteView text, uint8_t tone)
{
    b->tone = b->in.tone = tone;
    return argand_markdown_inline(&b->in, text, write_piece, b);
}

/* ---- opening and closing ---- */

/* Something begins with this many levels around it. At the top that is a block of its own, unless an item goes on with
 * the list before it. */
static ArgandResult begin(Blocks *b, uint32_t depth, char sign, size_t source)
{
    const bool on = sign && b->lists[depth].sign == sign;
    for (uint32_t i = depth + 1; i <= ARGAND_MARKDOWN_DEPTH && b->lists[i].sign; ++i) b->lists[i].sign = 0;
    if (!on) b->lists[depth].sign = 0;
    if (depth || (on && b->flow)) return ARGAND_RESULT_OK;
    /* A paragraph of nothing but names for links left nothing to see. */
    if (b->flow && !b->flow->line_count) {
        b->flow->source = source;
        b->blank = false;
        return ARGAND_RESULT_OK;
    }
    ArgandResult result = argand_flow_page_room(b->page, 1);
    if (result == ARGAND_RESULT_OK) result = argand_flow_block(&b->page->allocator, &b->flow);
    if (result != ARGAND_RESULT_OK) return b->flow = NULL, result;
    b->page->blocks[b->page->count++] = b->flow;
    b->flow->source = source;
    b->in.flow = b->flow;
    b->blank = false;
    return ARGAND_RESULT_OK;
}

/* Take the names of links from the beginning of the paragraph. */
static ArgandResult take_refs(Blocks *b, size_t *taken)
{
    static const ArgandMarkdownRefs none = {0};
    *taken = 0;
    if (!b->text_count || b->text[0] != '[') return ARGAND_RESULT_OK;
    if (b->collecting) return argand_markdown_refs_take(b->refs, (ArgandByteView){b->text, b->text_count}, b->flow->source, taken);
    ArgandMarkdownRefs again = none;
    again.allocator = b->page->allocator;
    const ArgandResult result = argand_markdown_refs_take(&again, (ArgandByteView){b->text, b->text_count}, 0, taken);
    argand_markdown_refs_release(&again);
    return result;
}

static ArgandResult close_leaf(Blocks *b)
{
    const Leaf leaf = b->leaf;
    ArgandResult result = ARGAND_RESULT_OK;
    b->leaf = NOTHING;
    if (leaf == PARAGRAPH) {
        size_t taken;
        result = take_refs(b, &taken);
        const ArgandByteView text = trimmed((ArgandByteView){b->text + taken, b->text_count - taken});
        if (result == ARGAND_RESULT_OK && text.count) result = write_text(b, text, ARGAND_TONE_TEXT);
        b->text_count = 0;
    } else if (leaf == FENCE && !b->any) {
        result = write_line(b, (ArgandFlowLine){.kind = ARGAND_FLOW_CODE});
    }
    return result;
}

static ArgandResult close_to(Blocks *b, uint32_t count)
{
    ArgandResult result = close_leaf(b);
    /* An item without a text still has its mark. */
    if (result == ARGAND_RESULT_OK && b->count > count && b->levels[b->count - 1].fresh && !b->levels[b->count - 1].quote)
        result = write_line(b, (ArgandFlowLine){.tone = ARGAND_TONE_TEXT});
    if (b->count > count) b->count = count;
    return result;
}

static ArgandResult start(Blocks *b, uint32_t depth, char sign, size_t source)
{
    const ArgandResult result = close_to(b, depth);
    return result == ARGAND_RESULT_OK ? begin(b, depth, sign, source) : result;
}

static ArgandResult collect(Blocks *b, ArgandByteView text)
{
    const bool more = b->text_count != 0;
    const ArgandResult result = argand_flow_room(&b->page->allocator, &b->text, &b->text_room, b->text_count, text.count + 1, 1, 1);
    if (result != ARGAND_RESULT_OK) return result;
    if (more) b->text[b->text_count++] = '\n';
    if (text.count) memcpy(b->text + b->text_count, text.data, text.count);
    b->text_count += text.count;
    return ARGAND_RESULT_OK;
}

/* ---- code ---- */

static ArgandResult write_code(Blocks *b, const Cursor *c)
{
    ArgandByteView text = rest(c);
    ArgandResult result = ARGAND_RESULT_OK;
    if (c->spare) {
        b->text_count = 0;
        result = collect(b, (ArgandByteView){"   ", c->spare});
        if (result == ARGAND_RESULT_OK) result = argand_flow_room(&b->page->allocator, &b->text, &b->text_room, b->text_count, text.count, 1, 1);
        if (result != ARGAND_RESULT_OK) return result;
        if (text.count) memcpy(b->text + b->text_count, text.data, text.count);
        text = (ArgandByteView){b->text, b->text_count + text.count};
        b->text_count = 0;
    }
    ArgandFlowLine like = {.kind = ARGAND_FLOW_CODE};
    b->any = true;
    result = lead(b, &like);
    return result == ARGAND_RESULT_OK ? argand_flow_code(b->flow, b->known ? &b->language : NULL, text, &b->state, like) : result;
}

/* ``` or ~~~, and behind it the language. */
static bool fence_at(ArgandByteView text, char *mark, uint32_t *count, ArgandByteView *info)
{
    uint32_t run = 0;
    if (!text.count || (text.data[0] != '`' && text.data[0] != '~')) return false;
    while (run < text.count && text.data[run] == text.data[0]) ++run;
    *info = trimmed((ArgandByteView){text.data + run, text.count - run});
    if (run < 3 || (text.data[0] == '`' && info->count && memchr(info->data, '`', info->count))) return false;
    *mark = text.data[0];
    *count = run;
    return true;
}

static ArgandResult open_code(Blocks *b, Leaf leaf, ArgandByteView info)
{
    size_t word = 0;
    while (word < info.count && info.data[word] != ' ' && info.data[word] != '\t' && info.data[word] != ',') ++word;
    b->leaf = leaf;
    b->state = (ArgandCodeState){0};
    b->any = false;
    b->waiting = 0;
    /* A language that nobody knows is plain: it is the writer's word and no mistake of the program. */
    b->known = word && argand_code_language_find(b->how->languages, b->how->language_count, (ArgandByteView){info.data, word}, &b->language) == ARGAND_RESULT_OK;
    return ARGAND_RESULT_OK;
}

/* ---- the kinds of lines ---- */

static uint32_t heading_at(ArgandByteView text, ArgandByteView *title)
{
    uint32_t level = 0;
    while (level < text.count && text.data[level] == '#') ++level;
    if (!level || level > 6 || (level < text.count && text.data[level] != ' ' && text.data[level] != '\t')) return 0;
    *title = trimmed((ArgandByteView){text.data + level, text.count - level});
    /* The # behind it are only for looks. */
    size_t end = title->count;
    while (end && title->data[end - 1] == '#') --end;
    if (!end || title->data[end - 1] == ' ' || title->data[end - 1] == '\t') *title = trimmed((ArgandByteView){title->data, end});
    return level;
}

/* Only these marks and spaces, and how many. */
static size_t only(ArgandByteView text, char mark, bool spaces)
{
    size_t count = 0;
    text = trimmed(text);
    for (size_t i = 0; i < text.count; ++i) {
        if (text.data[i] == mark) ++count;
        else if (!spaces || (text.data[i] != ' ' && text.data[i] != '\t')) return 0;
    }
    return count;
}

static bool rule_at(ArgandByteView text) { return only(text, '-', true) >= 3 || only(text, '*', true) >= 3 || only(text, '_', true) >= 3; }

/* - + * or a number with . or ): how many bytes, or zero. */
static uint32_t item_at(ArgandByteView text, char *sign, uint32_t *number)
{
    uint32_t at = 0;
    *number = 0;
    if (text.count && strchr("-+*", text.data[0]) && text.data[0]) at = 1;
    else {
        while (at < text.count && at < 9 && text.data[at] >= '0' && text.data[at] <= '9') *number = *number * 10 + (uint32_t)(text.data[at++] - '0');
        if (!at || at >= text.count || (text.data[at] != '.' && text.data[at] != ')')) return 0;
        ++at;
    }
    *sign = text.data[at - 1];
    return at == text.count || text.data[at] == ' ' || text.data[at] == '\t' ? at : 0;
}

static ArgandResult write_heading(Blocks *b, ArgandByteView title, uint32_t level)
{
    ArgandResult result = write_text(b, title, (uint8_t)(ARGAND_TONE_HEADING + level - 1));
    if (result == ARGAND_RESULT_OK && level <= 2) result = write_line(b, (ArgandFlowLine){.kind = ARGAND_FLOW_RULE, .heavy = level == 1});
    return result;
}

static ArgandResult open_item(Blocks *b, char sign, uint32_t number, uint32_t content, Cursor *c)
{
    static const char *const bullets[] = {"\xe2\x80\xa2 ", "\xe2\x97\xa6 ", "\xe2\x96\xaa "};
    Level level = {.fresh = true, .empty = ended(c), .content = content};
    uint32_t depth = 0;
    int bytes;
    for (uint32_t i = 0; i < b->count; ++i) depth += !b->levels[i].quote;
    List *list = &b->lists[b->count];
    /* The first number counts, and the rest go on from it. */
    list->number = list->sign == sign ? list->number + 1 : number;
    list->sign = sign;
    if (sign == '.' || sign == ')') bytes = snprintf(level.mark, sizeof level.mark, "%lu%c ", (unsigned long)list->number, sign);
    else bytes = snprintf(level.mark, sizeof level.mark, "%s", b->how->ascii ? "- " : bullets[depth % 3]);
    level.mark_bytes = (uint8_t)bytes;
    level.mark_cells = sign == '.' || sign == ')' ? (uint8_t)bytes : 2;
    const ArgandByteView text = rest(c);
    if (!c->spare && text.count > 3 && text.data[0] == '[' && text.data[2] == ']' && text.data[3] == ' ' && strchr(" xX", text.data[1]) && text.data[1]) {
        memcpy(level.mark + level.mark_bytes, text.data[1] == ' ' ? "[ ] " : "[x] ", 5);
        level.mark_bytes += 4;
        level.mark_cells += 4;
        take(c, 4);
    }
    b->levels[b->count++] = level;
    return ARGAND_RESULT_OK;
}

/* ---- tables ---- */

/* The next cell of a row; false after the last. The | around the row are not between cells. */
static bool next_cell(ArgandByteView row, size_t *at, ArgandByteView *cell)
{
    if (*at >= row.count) return false;
    size_t to = *at;
    while (to < row.count && row.data[to] != '|') to += row.data[to] == '\\' && to + 1 < row.count ? 2 : 1;
    if (to > row.count) to = row.count;
    *cell = trimmed((ArgandByteView){row.data + *at, to - *at});
    *at = to + 1;
    return true;
}

static ArgandByteView row_of(ArgandByteView line)
{
    line = trimmed(line);
    if (line.count && line.data[0] == '|') ++line.data, --line.count;
    if (line.count && line.data[line.count - 1] == '|' && !(line.count > 1 && line.data[line.count - 2] == '\\')) --line.count;
    return line;
}

static uint32_t cells_of(ArgandByteView row)
{
    ArgandByteView cell;
    uint32_t count = 0;
    for (size_t at = 0; count < UINT32_MAX && next_cell(row, &at, &cell);) ++count;
    return count;
}

/* :--, --: or :-: for every cell. */
static bool divides(ArgandByteView row)
{
    ArgandByteView cell;
    size_t at = 0;
    while (next_cell(row, &at, &cell)) {
        if (cell.count && cell.data[0] == ':') ++cell.data, --cell.count;
        if (cell.count && cell.data[cell.count - 1] == ':') --cell.count;
        if (!cell.count || only(cell, '-', false) != cell.count) return false;
    }
    return at != 0;
}

typedef struct Cell { ArgandFlowPiece piece; } Cell;
static ArgandResult keep_piece(void *user, ArgandFlowPiece piece) { return ((Cell *)user)->piece = piece, ARGAND_RESULT_OK; }

static ArgandResult write_row(Blocks *b, ArgandByteView row, uint8_t tone)
{
    /* The texts of the cells first, for they come one after another in the flow. */
    Cell cells[ARGAND_MARKDOWN_COLUMNS] = {0};
    ArgandByteView cell;
    size_t at = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    b->in.cell = true;
    b->in.tone = tone;
    for (uint32_t c = 0; c < b->columns && result == ARGAND_RESULT_OK && next_cell(row, &at, &cell); ++c) {
        /* \| is a | for the cell, in code too. */
        b->text_count = 0;
        result = argand_flow_room(&b->page->allocator, &b->text, &b->text_room, 0, cell.count + 1, 1, 1);
        for (size_t i = 0; i < cell.count && result == ARGAND_RESULT_OK; ++i) {
            if (cell.data[i] == '\\' && i + 1 < cell.count && cell.data[i + 1] == '|') ++i;
            b->text[b->text_count++] = cell.data[i];
        }
        if (result == ARGAND_RESULT_OK) result = argand_markdown_inline(&b->in, (ArgandByteView){b->text, b->text_count}, keep_piece, &cells[c]);
    }
    b->in.cell = false;
    b->text_count = 0;
    const ArgandFlowPiece all = {.span = (uint32_t)b->flow->cell_count, .spans = b->columns};
    for (uint32_t c = 0; c < b->columns && result == ARGAND_RESULT_OK; ++c) result = argand_flow_cell(b->flow, cells[c].piece);
    return result == ARGAND_RESULT_OK ? write_line(b, (ArgandFlowLine){.kind = ARGAND_FLOW_ROW, .piece = all, .table = b->table, .tone = tone}) : result;
}

/* The last line of the paragraph is a heading row and this one divides it from the rows to come. */
static ArgandResult try_table(Blocks *b, ArgandByteView line, bool *made)
{
    size_t from = b->text_count;
    while (from && b->text[from - 1] != '\n') --from;
    const ArgandByteView head = row_of((ArgandByteView){b->text + from, b->text_count - from}), row = row_of(line);
    *made = false;
    if (!memchr(b->text + from, '|', b->text_count - from) || !divides(row)) return ARGAND_RESULT_OK;
    const uint32_t columns = cells_of(head);
    if (columns != cells_of(row) || columns > b->how->max_columns) return ARGAND_RESULT_OK;
    /* What the paragraph had before is its own text. The heading is kept aside, for the buffer is used again. */
    char *copy = argand_allocate(&b->page->allocator, head.count + 1, 1);
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    const size_t room = head.count + 1;
    if (head.count) memcpy(copy, head.data, head.count);
    b->text_count = from ? from - 1 : 0;
    ArgandResult result = close_leaf(b);
    if (from) b->blank = true;
    ArgandFlowTable table = {(uint32_t)b->flow->column_count, columns};
    ArgandByteView cell;
    for (size_t at = 0; result == ARGAND_RESULT_OK && next_cell(row, &at, &cell);) {
        const bool start_mark = cell.data[0] == ':', end_mark = cell.data[cell.count - 1] == ':';
        result = argand_flow_column(b->flow, start_mark && end_mark ? ARGAND_ALIGN_CENTER : end_mark ? ARGAND_ALIGN_END : ARGAND_ALIGN_START);
    }
    if (result == ARGAND_RESULT_OK) result = argand_flow_table(b->flow, table, &b->table);
    b->columns = columns;
    b->leaf = TABLE;
    if (result == ARGAND_RESULT_OK) result = write_row(b, (ArgandByteView){copy, head.count}, ARGAND_TONE_STRONG);
    if (result == ARGAND_RESULT_OK) result = write_line(b, (ArgandFlowLine){.kind = ARGAND_FLOW_ROW_RULE, .table = b->table});
    argand_release(&b->page->allocator, copy, room, 1);
    *made = true;
    return result;
}

/* A cell that is longer than what is laid out at once would be slow each time it is seen: such a row is text. */
static bool fits(ArgandByteView row)
{
    ArgandByteView cell;
    for (size_t at = 0; next_cell(row, &at, &cell);)
        if (cell.count > ARGAND_FLOW_LONGEST) return false;
    return true;
}

/* ---- one line ---- */

static ArgandResult read_line(Blocks *b, ArgandByteView line, size_t source)
{
    Cursor c = {.line = line};
    uint32_t matched = 0;
    ArgandResult result = ARGAND_RESULT_OK;
    for (; matched < b->count; ++matched) {
        const Level *level = &b->levels[matched];
        const uint32_t in = indent(&c);
        if (level->quote) {
            Cursor d = c;
            advance(&d, in);
            if (in > 3 || d.at >= line.count || line.data[d.at] != '>') break;
            take(&d, 1);
            if (indent(&d)) advance(&d, 1);
            c = d;
        } else if (ended(&c)) {
            /* An item may begin with one empty line and not with two. */
            if (level->empty) break;
        } else if (in >= level->content) advance(&c, level->content);
        else break;
    }
    if (!ended(&c))
        for (uint32_t i = 0; i < matched; ++i) b->levels[i].empty = false;
    if (matched == b->count && b->leaf == FENCE) {
        const uint32_t in = indent(&c);
        Cursor d = c;
        char mark;
        uint32_t count;
        ArgandByteView info;
        advance(&d, in);
        if (in < 4 && fence_at(rest(&d), &mark, &count, &info) && mark == b->fence && count >= b->fence_count && !info.count) return close_leaf(b);
        advance(&c, in < b->fence_in ? in : b->fence_in);
        return write_code(b, &c);
    }
    if (matched == b->count && b->leaf == INDENTED) {
        if (ended(&c)) return ++b->waiting, ARGAND_RESULT_OK;
        if (indent(&c) >= 4) {
            const Cursor empty = {0};
            for (; b->waiting && result == ARGAND_RESULT_OK; --b->waiting) result = write_code(b, &empty);
            advance(&c, 4);
            return result == ARGAND_RESULT_OK ? write_code(b, &c) : result;
        }
        if (b->waiting) b->blank = true;
        result = close_leaf(b);
    }
    if (b->leaf != PARAGRAPH && matched < b->count) result = close_to(b, matched);
    while (result == ARGAND_RESULT_OK && !ended(&c)) {
        const uint32_t in = indent(&c);
        if (in >= 4) {
            if (b->leaf == PARAGRAPH || b->leaf == TABLE) break;
            result = start(b, matched, 0, source);
            if (result == ARGAND_RESULT_OK) result = open_code(b, INDENTED, (ArgandByteView){0});
            advance(&c, 4);
            return result == ARGAND_RESULT_OK ? write_code(b, &c) : result;
        }
        Cursor d = c;
        advance(&d, in);
        const ArgandByteView text = rest(&d);
        ArgandByteView title;
        uint32_t count, number;
        char mark;
        if (text.data[0] == '>' && matched < b->how->max_depth) {
            result = start(b, matched, 0, source);
            if (result != ARGAND_RESULT_OK) return result;
            b->levels[b->count++] = (Level){.quote = true, .fresh = true};
            ++matched;
            take(&d, 1);
            if (indent(&d)) advance(&d, 1);
            c = d;
            continue;
        }
        if ((count = heading_at(text, &title)) != 0) {
            result = start(b, matched, 0, source);
            return result == ARGAND_RESULT_OK ? write_heading(b, title, count) : result;
        }
        if (fence_at(text, &mark, &count, &title)) {
            result = start(b, matched, 0, source);
            b->fence = mark;
            b->fence_count = count;
            b->fence_in = in;
            return result == ARGAND_RESULT_OK ? open_code(b, FENCE, title) : result;
        }
        if (b->leaf == PARAGRAPH && matched == b->count && (only(text, '=', false) || only(text, '-', false))) {
            size_t taken;
            result = take_refs(b, &taken);
            const ArgandByteView own = trimmed((ArgandByteView){b->text + taken, b->text_count - taken});
            /* Nothing but names for links: there is no text that it could make a heading. */
            if (result != ARGAND_RESULT_OK || !own.count) {
                b->text_count = 0;
                break;
            }
            b->leaf = NOTHING;
            result = write_heading(b, own, text.data[0] == '=' ? 1 : 2);
            b->text_count = 0;
            return result;
        }
        if (rule_at(text)) {
            result = start(b, matched, 0, source);
            return result == ARGAND_RESULT_OK ? write_line(b, (ArgandFlowLine){.kind = ARGAND_FLOW_RULE}) : result;
        }
        if (matched < b->how->max_depth && (count = item_at(text, &mark, &number)) != 0) {
            Cursor e = d;
            take(&e, count);
            const uint32_t gap = indent(&e);
            const bool empty = ended(&e);
            /* In the middle of a paragraph a number may be a year, and a - alone a dash. */
            if (b->leaf == PARAGRAPH && matched == b->count && (empty || ((mark == '.' || mark == ')') && number != 1))) break;
            const uint32_t text_in = empty || gap > 4 ? 1 : gap;
            result = start(b, matched, mark, source);
            if (result != ARGAND_RESULT_OK) return result;
            if (!empty) advance(&e, text_in);
            else e.at = line.count, e.spare = 0;
            result = open_item(b, mark, number, in + count + text_in, &e);
            ++matched;
            c = e;
            continue;
        }
        break;
    }
    if (result != ARGAND_RESULT_OK) return result;
    if (ended(&c)) {
        /* It ends a paragraph and a quote, and an item only if that had nothing yet. */
        const bool new_item = b->count && b->levels[b->count - 1].empty && matched == b->count;
        if (matched < b->count) result = close_to(b, matched);
        else if (b->leaf != NOTHING) result = close_leaf(b);
        if (!new_item) b->blank = true;
        return result;
    }
    advance(&c, indent(&c));
    if (b->leaf == TABLE) {
        const ArgandByteView row = row_of(rest(&c));
        if (fits(row)) return write_row(b, row, ARGAND_TONE_TEXT);
        result = close_leaf(b);
        b->blank = true;
    }
    if (b->leaf == PARAGRAPH) {
        /* A line that goes on with a paragraph may leave out the marks around it. */
        bool made = false;
        if (matched == b->count) result = try_table(b, rest(&c), &made);
        return result == ARGAND_RESULT_OK && !made ? collect(b, rest(&c)) : result;
    }
    if (result == ARGAND_RESULT_OK) result = start(b, matched, 0, source);
    if (result != ARGAND_RESULT_OK) return result;
    b->leaf = PARAGRAPH;
    b->text_count = 0;
    return collect(b, rest(&c));
}

/* ---- the text ---- */

/* The end of a text that goes on may be only the beginning of a mark: - of a rule or an item, | of a table. */
static bool may_become(const Blocks *b, ArgandByteView line)
{
    line = trimmed(line);
    if (!line.count || (b->leaf != TABLE && b->leaf != FENCE && line.data[0] == '|')) return true;
    /* [name]: https://... has to come whole, or every piece of it would be another address. */
    if (b->leaf != FENCE && line.data[0] == '[')
        for (size_t i = 1; i < line.count; ++i)
            if (line.data[i] == ']') return i + 1 == line.count || line.data[i + 1] == ':';
    for (size_t i = 0; i < line.count; ++i)
        if (!strchr("-=#*+>`~|:_ \t.)", line.data[i]) && !(line.data[i] >= '0' && line.data[i] <= '9' && i < 9 && b->leaf != FENCE)) return false;
    return b->leaf != FENCE || line.data[0] == b->fence;
}

static ArgandResult read_all(Blocks *b, ArgandByteView text, size_t from, bool open)
{
    ArgandResult result = ARGAND_RESULT_OK;
    ArgandByteView line;
    for (size_t at = from, begin_at = from; result == ARGAND_RESULT_OK && argand_flow_next_line(text, &at, &line); begin_at = at) {
        if (open && at > text.count && may_become(b, line)) break;
        result = read_line(b, line, begin_at);
    }
    if (result != ARGAND_RESULT_OK) return result;
    if (open && b->leaf == PARAGRAPH) {
        size_t last = b->text_count;
        while (last && b->text[last - 1] != '\n') --last;
        if (last < b->text_count && b->text[last] == '|') b->text_count = last ? last - 1 : 0;
    }
    b->in.open = open && b->leaf == PARAGRAPH;
    result = close_to(b, 0);
    /* The last block may have had nothing to show. */
    if (result == ARGAND_RESULT_OK && b->flow && !b->flow->line_count) argand_flow_block_release(b->page->blocks[--b->page->count]);
    return result;
}

static ArgandResult read_with(const ArgandMarkdownReading *how, ArgandByteView text, size_t from, bool open, ArgandMarkdownRefs *refs, bool collecting, ArgandFlowPage *page)
{
    Blocks b = {.how = how, .refs = refs, .collecting = collecting, .page = page};
    b.in.refs = refs;
    const ArgandResult result = read_all(&b, text, from, open);
    if (b.in.flow) {
        ArgandFlow any = {.allocator = page->allocator};
        b.in.flow = &any;
        argand_markdown_inline_release(&b.in);
    }
    argand_release(&page->allocator, b.text, b.text_room, 1);
    return result;
}

ArgandResult argand_markdown_names(const ArgandMarkdownReading *how, const ArgandMarkdownRefs *old, ArgandByteView text, size_t from, bool open, ArgandMarkdownRefs *out)
{
    ArgandFlowPage page = {.allocator = old->allocator};
    *out = (ArgandMarkdownRefs){.allocator = old->allocator};
    ArgandResult result = argand_markdown_refs_keep(old, from, out);
    if (result == ARGAND_RESULT_OK) result = read_with(how, text, from, open, out, true, &page);
    argand_flow_page_release(&page);
    if (result == ARGAND_RESULT_OK) argand_markdown_refs_ready(out);
    else argand_markdown_refs_release(out);
    return result;
}

ArgandResult argand_markdown_read(const ArgandMarkdownReading *how, ArgandByteView text, size_t from, bool open, const ArgandMarkdownRefs *refs, ArgandFlowPage *page)
{
    ArgandMarkdownRefs known = *refs;       /* It is only read in. */
    return read_with(how, text, from, open, &known, false, page);
}
