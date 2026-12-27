/* The marks within a text: emphasis, code, links, breaks. It goes over the text once and makes nodes of it, pairs the
 * marks of emphasis by CommonMark's rules, and goes over the nodes once to write what is seen. No scan for the end of
 * something goes further than the longest address, and the pairing remembers what it looked for in vain, so that the
 * whole is about as long as the text. */
#include "markdown_internal.h"

#include <stdlib.h>
#include <string.h>

typedef enum Kind { SEEN, MARKS, CODE, OPEN_LINK, CLOSE_LINK, BREAK } Kind;

typedef struct Node {
    uint32_t at, count;         /* In the source; for a link, its address in the flow. */
    uint32_t scalar;            /* A character that is written otherwise in the source. */
    uint32_t before, after;     /* Marks: the ones before and after it that are still looked at, plus one. */
    uint32_t left, whole;       /* Marks: how many are not used, and how many there were. */
    uint16_t close_strong, close_soft, open_strong, open_soft;
    uint8_t kind;
    char mark;
    bool can_open, can_close;
} Node;
ARGAND_DECLARE_ALIGNMENT(Node);

typedef struct Bracket { uint32_t node, marks; bool picture; } Bracket;

enum { BRACKETS = 64, RUNS = 64 };

typedef struct Reader {
    ArgandMarkdownInline *in;
    ArgandByteView text;
    Node *nodes;
    size_t count, capacity;
    uint32_t last;                  /* The last of the marks that are looked at, plus one. */
    Bracket brackets[BRACKETS];     /* The [ that are not closed. Those before dead cannot be links: one is in them. */
    uint32_t bracket_count, dead;
    uint32_t ticks[RUNS];           /* Where a run of so many ` was last looked for in vain. */
} Reader;

void argand_markdown_inline_release(ArgandMarkdownInline *in)
{
    argand_release(&in->flow->allocator, in->nodes, in->node_room * sizeof(Node), ARGAND_ALIGNMENT(Node));
    in->nodes = NULL;
    in->node_room = 0;
}

static ArgandResult add(Reader *r, Node node)
{
    if (r->count == r->capacity) {
        const ArgandResult result = argand_flow_room(&r->in->flow->allocator, &r->in->nodes, &r->in->node_room, r->count, 1, sizeof(Node), ARGAND_ALIGNMENT(Node));
        if (result != ARGAND_RESULT_OK) return result;
        r->nodes = r->in->nodes;
        r->capacity = r->in->node_room;
    }
    r->nodes[r->count++] = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult seen(Reader *r, size_t from, size_t to)
{
    if (from == to) return ARGAND_RESULT_OK;
    if (r->count) {
        Node *last = &r->nodes[r->count - 1];
        if (last->kind == SEEN && !last->scalar && last->at + last->count == from) return last->count += (uint32_t)(to - from), ARGAND_RESULT_OK;
    }
    return add(r, (Node){.kind = SEEN, .at = (uint32_t)from, .count = (uint32_t)(to - from)});
}

/* ---- emphasis ---- */

/* Letters outside ASCII are letters, except the signs and the spaces that writing uses most. */
static void neighbour(ArgandByteView text, size_t at, bool before, bool *space, bool *mark)
{
    *space = before ? !at : at >= text.count;
    *mark = false;
    if (*space) return;
    size_t from = before ? at - 1 : at;
    while (before && from && ((unsigned char)text.data[from] & 0xc0) == 0x80) --from;
    uint32_t scalar;
    if (argand_utf8_decode(text, &from, &scalar) != ARGAND_RESULT_OK) return;
    if (scalar < 128) {
        *space = argand_markdown_space((char)scalar);
        *mark = argand_markdown_mark((char)scalar);
    } else {
        *space = scalar == 0xa0 || (scalar >= 0x2000 && scalar <= 0x200a) || scalar == 0x202f || scalar == 0x3000;
        /* Punctuation and signs: Latin's, the general ones, money, arrows, mathematics, shapes, those of East Asia, emoji. */
        static const uint32_t marks[][2] = {{0xa1, 0xa9}, {0xab, 0xac}, {0xae, 0xb1}, {0xb4, 0xb4}, {0xb6, 0xb8}, {0xbb, 0xbb}, {0xbf, 0xbf}, {0xd7, 0xd7},
                                            {0xf7, 0xf7}, {0x2010, 0x2027}, {0x2030, 0x205e}, {0x20a0, 0x20c0}, {0x2190, 0x23ff}, {0x2500, 0x2bff},
                                            {0x3001, 0x3004}, {0x3008, 0x3020}, {0xff01, 0xff0f}, {0xff1a, 0xff20}, {0x1f000, 0x1faff}};
        for (size_t i = 0; i < sizeof marks / sizeof *marks; ++i) *mark = *mark || (scalar >= marks[i][0] && scalar <= marks[i][1]);
    }
}

static ArgandResult add_marks(Reader *r, size_t at, size_t count)
{
    const char mark = r->text.data[at];
    bool space_before, mark_before, space_after, mark_after;
    neighbour(r->text, at, true, &space_before, &mark_before);
    neighbour(r->text, at + count, false, &space_after, &mark_after);
    const bool left = !space_after && (!mark_after || space_before || mark_before);
    const bool right = !space_before && (!mark_before || space_after || mark_after);
    Node node = {.kind = MARKS, .at = (uint32_t)at, .count = (uint32_t)count, .left = (uint32_t)count, .whole = (uint32_t)count, .mark = mark,
                 .can_open = left && (mark != '_' || !right || mark_before), .can_close = right && (mark != '_' || !left || mark_after)};
    if (mark == '~' && count > 2) node.can_open = node.can_close = false;
    const bool looked_at = node.can_open || node.can_close;
    node.before = looked_at ? r->last : 0;
    const ArgandResult result = add(r, node);
    if (result != ARGAND_RESULT_OK || !looked_at) return result;
    if (r->last) r->nodes[r->last - 1].after = (uint32_t)r->count;
    r->last = (uint32_t)r->count;
    return ARGAND_RESULT_OK;
}

static void drop(Reader *r, uint32_t which)
{
    const Node *node = &r->nodes[which - 1];
    if (node->before) r->nodes[node->before - 1].after = node->after;
    if (node->after) r->nodes[node->after - 1].before = node->before;
    else r->last = node->before;
}

static unsigned mark_index(char mark) { return mark == '*' ? 0 : mark == '_' ? 1 : 2; }

/* Pair the marks after this one, and look at none of them again. */
static void pair_marks(Reader *r, uint32_t bottom)
{
    uint32_t vain[3][2][3], closer = bottom ? r->nodes[bottom - 1].after : 0;
    for (unsigned i = 0; i < 3; ++i) for (unsigned k = 0; k < 2; ++k) for (unsigned m = 0; m < 3; ++m) vain[i][k][m] = bottom;
    if (!bottom)
        for (uint32_t at = r->last; at; at = r->nodes[at - 1].before) closer = at;
    while (closer) {
        Node *end = &r->nodes[closer - 1];
        if (!end->can_close) {
            closer = end->after;
            continue;
        }
        uint32_t *stop = &vain[mark_index(end->mark)][end->can_open][end->whole % 3], opener = end->before;
        /* The marks are numbered as they stand, so a place that was dropped since still bounds the search. */
        for (; opener > *stop; opener = r->nodes[opener - 1].before) {
            const Node *begin = &r->nodes[opener - 1];
            if (begin->mark != end->mark || !begin->can_open) continue;
            if (end->mark == '~') {
                if (begin->left == end->left) break;
                continue;
            }
            /* A run that could be either end pairs only with one that does not make a multiple of three with it. */
            if (!(begin->can_close || end->can_open) || (begin->whole + end->whole) % 3 || !(begin->whole % 3 || end->whole % 3)) break;
        }
        const uint32_t next = end->after;
        if (opener <= *stop) {
            *stop = end->before > bottom ? end->before : bottom;
            if (!end->can_open) drop(r, closer);
            closer = next;
            continue;
        }
        Node *begin = &r->nodes[opener - 1];
        const uint32_t used = end->mark == '~' ? end->left : begin->left >= 2 && end->left >= 2 ? 2 : 1;
        const bool strong = used == 2 && end->mark != '~';
        if (strong && begin->open_strong < UINT16_MAX && end->close_strong < UINT16_MAX) ++begin->open_strong, ++end->close_strong;
        if (!strong && begin->open_soft < UINT16_MAX && end->close_soft < UINT16_MAX) ++begin->open_soft, ++end->close_soft;
        begin->left -= used;
        end->left -= used;
        /* What stands between the two is not looked at any more. */
        begin->after = closer;
        end->before = opener;
        if (!begin->left) drop(r, opener);
        if (!end->left) {
            drop(r, closer);
            closer = next;
        }
    }
    /* The text goes on: what was begun is taken for finished. */
    if (r->in->open && !bottom)
        for (uint32_t at = r->last; at; at = r->nodes[at - 1].before) {
            Node *node = &r->nodes[at - 1];
            if (!node->can_open || node->close_soft || node->close_strong) continue;
            if (node->mark == '~' ? node->left == 2 : node->left & 1) ++node->open_soft;
            if (node->mark != '~' && node->left >= 2) ++node->open_strong;
            node->left = 0;
        }
    if (bottom) r->nodes[bottom - 1].after = 0;
    r->last = bottom;
}

/* ---- names of links ---- */

static bool begins(ArgandByteView text, size_t at, const char *with)
{
    const size_t count = strlen(with);
    return at <= text.count && text.count - at >= count && !memcmp(text.data + at, with, count);
}

static size_t skip_spaces(ArgandByteView text, size_t at)
{
    while (at < text.count && argand_markdown_space(text.data[at])) ++at;
    return at;
}

/* From past a [ to its ]; zero if there is none, or if it is too far. */
static size_t label_end(ArgandByteView text, size_t from)
{
    bool any = false;
    for (size_t at = from; at < text.count && at - from <= ARGAND_MARKDOWN_LABEL; ++at) {
        if (text.data[at] == ']') return any ? at : 0;
        if (text.data[at] == '[') return 0;
        if (text.data[at] == '\\' && at + 1 < text.count) ++at;
        any = any || !argand_markdown_space(text.data[at]);
    }
    return 0;
}

/* A name counts in any case, and any spaces in it are one. */
static uint32_t plain_label(ArgandByteView label, char *out)
{
    uint32_t count = 0;
    for (size_t i = 0; i < label.count; ++i) {
        const char c = label.data[i];
        if (!argand_markdown_space(c)) out[count++] = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
        else if (count && out[count - 1] != ' ') out[count++] = ' ';
    }
    return count && out[count - 1] == ' ' ? count - 1 : count;
}

static uint32_t entity(ArgandByteView text, size_t at, uint32_t *scalar);

/* Write an address as a terminal can take it: printable ASCII, the rest as %XX. Zero bytes if it is too long. */
static uint32_t plain_address(ArgandByteView from, char out[ARGAND_MARKDOWN_ADDRESS])
{
    static const char hex[] = "0123456789ABCDEF";
    uint32_t count = 0;
    for (size_t i = 0; i < from.count;) {
        uint32_t scalar = 0;
        const uint32_t named = from.data[i] == '&' ? entity(from, i, &scalar) : 0;
        if (!named && from.data[i] == '\\' && i + 1 < from.count && argand_markdown_mark(from.data[i + 1])) ++i;
        const unsigned char c = named && scalar < 128 ? (unsigned char)scalar : (unsigned char)from.data[i];
        const bool plain = c > ' ' && c < 127;
        i += named && scalar < 128 ? named : 1;
        if (count + (plain ? 1 : 3) > ARGAND_MARKDOWN_ADDRESS) return 0;
        if (plain) out[count++] = (char)c;
        else {
            out[count++] = '%';
            out[count++] = hex[c >> 4];
            out[count++] = hex[c & 15];
        }
    }
    return count;
}

/* An address, in < > or up to a space, with the brackets in it in pairs. False if there is none. */
static bool address_at(ArgandByteView text, size_t *at, ArgandByteView *out)
{
    size_t from = *at, to;
    if (from < text.count && text.data[from] == '<') {
        for (to = ++from; to < text.count && text.data[to] != '>'; ++to) {
            if (text.data[to] == '<' || text.data[to] == '\n' || to - from > ARGAND_MARKDOWN_ADDRESS) return false;
            if (text.data[to] == '\\' && to + 1 < text.count) ++to;
        }
        if (to >= text.count) return false;
        *at = to + 1;
    } else {
        int depth = 0;
        for (to = from; to < text.count; ++to) {
            const char c = text.data[to];
            if (argand_markdown_space(c) || (unsigned char)c < ' ') break;
            if (to - from > ARGAND_MARKDOWN_ADDRESS) return false;
            if (c == '\\' && to + 1 < text.count && argand_markdown_mark(text.data[to + 1])) ++to;
            else if (c == '(' && ++depth > 32) return false;
            else if (c == ')' && --depth < 0) break;
        }
        if (depth > 0 || to == from) return false;
        *at = to;
    }
    *out = (ArgandByteView){text.data + from, to - from};
    return true;
}

/* A title in quotes or brackets is read over. False if one begins and does not end. */
static bool title_at(ArgandByteView text, size_t *at)
{
    if (*at >= text.count || !strchr("\"'(", text.data[*at])) return true;
    const char close = text.data[*at] == '(' ? ')' : text.data[*at];
    for (size_t to = *at + 1; to < text.count && to - *at <= ARGAND_MARKDOWN_ADDRESS; ++to) {
        if (text.data[to] == '\\' && to + 1 < text.count) ++to;
        else if (text.data[to] == close) return *at = to + 1, true;
    }
    return false;
}

void argand_markdown_refs_release(ArgandMarkdownRefs *refs)
{
    argand_release(&refs->allocator, refs->items, refs->room * sizeof *refs->items, sizeof(uint32_t));
    argand_release(&refs->allocator, refs->text, refs->bytes_room, 1);
    refs->items = NULL;
    refs->text = NULL;
    refs->count = refs->room = refs->bytes = refs->bytes_room = 0;
}

ArgandResult argand_markdown_refs_take(ArgandMarkdownRefs *refs, ArgandByteView text, size_t source, size_t *taken)
{
    *taken = 0;
    for (size_t at = 0; at < text.count && text.data[at] == '[';) {
        const size_t name = at + 1, name_end = label_end(text, name);
        if (!name_end || !begins(text, name_end, "]:")) break;
        ArgandByteView address;
        at = skip_spaces(text, name_end + 2);
        if (!address_at(text, &at, &address)) break;
        /* A title may follow, and then the line has to end. */
        const size_t after = at;
        size_t end = skip_spaces(text, at);
        if (end > at && end < text.count && title_at(text, &end))
            while (end < text.count && (text.data[end] == ' ' || text.data[end] == '\t')) ++end;
        else end = after;
        if (end < text.count && text.data[end] != '\n') {
            for (end = after; end < text.count && (text.data[end] == ' ' || text.data[end] == '\t');) ++end;
            if (end < text.count && text.data[end] != '\n') break;
        }
        char label[ARGAND_MARKDOWN_LABEL + 2], plain[ARGAND_MARKDOWN_ADDRESS];
        ArgandMarkdownRef ref = {.label = (uint32_t)refs->bytes, .order = refs->next++, .source = (uint32_t)source};
        ref.label_count = plain_label((ArgandByteView){text.data + name, name_end - name}, label);
        ref.address = ref.label + ref.label_count;
        ref.address_count = plain_address(address, plain);
        ArgandResult result = argand_flow_room(&refs->allocator, &refs->text, &refs->bytes_room, refs->bytes, ref.label_count + ref.address_count, 1, 1);
        if (result == ARGAND_RESULT_OK)
            result = argand_flow_room(&refs->allocator, &refs->items, &refs->room, refs->count, 1, sizeof *refs->items, sizeof(uint32_t));
        if (result != ARGAND_RESULT_OK) return result;
        memcpy(refs->text + ref.label, label, ref.label_count);
        memcpy(refs->text + ref.address, plain, ref.address_count);
        refs->bytes += ref.label_count + ref.address_count;
        refs->items[refs->count++] = ref;
        at = end < text.count ? end + 1 : end;
        *taken = at;
    }
    return ARGAND_RESULT_OK;
}

static int compare_label(const char *a, uint32_t a_count, const char *b, uint32_t b_count)
{
    const int order = memcmp(a, b, a_count < b_count ? a_count : b_count);
    return order ? order : (a_count > b_count) - (a_count < b_count);
}

/* A heap sort, for it takes the text along and does the same everywhere. */
static bool later(const ArgandMarkdownRefs *refs, size_t a, size_t b)
{
    const ArgandMarkdownRef *x = &refs->items[a], *y = &refs->items[b];
    const int order = compare_label(refs->text + x->label, x->label_count, refs->text + y->label, y->label_count);
    return order > 0 || (!order && x->order > y->order);
}

static void sink(ArgandMarkdownRefs *refs, size_t at, size_t count)
{
    for (size_t child; (child = 2 * at + 1) < count; at = child) {
        if (child + 1 < count && later(refs, child + 1, child)) ++child;
        if (!later(refs, child, at)) return;
        const ArgandMarkdownRef other = refs->items[at];
        refs->items[at] = refs->items[child];
        refs->items[child] = other;
    }
}

void argand_markdown_refs_ready(ArgandMarkdownRefs *refs)
{
    for (size_t i = refs->count / 2; i--;) sink(refs, i, refs->count);
    for (size_t i = refs->count; i-- > 1;) {
        const ArgandMarkdownRef first = refs->items[0];
        refs->items[0] = refs->items[i];
        refs->items[i] = first;
        sink(refs, 0, i);
    }
}

ArgandResult argand_markdown_refs_keep(const ArgandMarkdownRefs *refs, size_t before, ArgandMarkdownRefs *out)
{
    ArgandResult result = argand_flow_room(&out->allocator, &out->items, &out->room, 0, refs->count, sizeof *out->items, sizeof(uint32_t));
    if (result == ARGAND_RESULT_OK) result = argand_flow_room(&out->allocator, &out->text, &out->bytes_room, 0, refs->bytes, 1, 1);
    if (result != ARGAND_RESULT_OK) return result;
    if (refs->bytes) memcpy(out->text, refs->text, refs->bytes);
    out->bytes = refs->bytes;
    /* The orders of those that are read next have to be above these, and the first of a name still wins. */
    uint32_t last = 0;
    for (size_t i = 0; i < refs->count; ++i)
        if (refs->items[i].source < before) {
            out->items[out->count++] = refs->items[i];
            if (refs->items[i].order >= last) last = refs->items[i].order + 1;
        }
    out->next = last;
    return ARGAND_RESULT_OK;
}

bool argand_markdown_refs_same(const ArgandMarkdownRefs *a, const ArgandMarkdownRefs *b)
{
    if (a->count != b->count) return false;
    for (size_t i = 0; i < a->count; ++i) {
        const ArgandMarkdownRef *x = &a->items[i], *y = &b->items[i];
        if (compare_label(a->text + x->label, x->label_count, b->text + y->label, y->label_count) || x->source != y->source ||
            compare_label(a->text + x->address, x->address_count, b->text + y->address, y->address_count)) return false;
    }
    return true;
}

static const ArgandMarkdownRef *find_ref(const ArgandMarkdownRefs *refs, ArgandByteView name)
{
    char label[ARGAND_MARKDOWN_LABEL + 2];
    if (!refs->count || name.count > ARGAND_MARKDOWN_LABEL + 1) return NULL;
    const uint32_t count = plain_label(name, label);
    size_t low = 0, high = refs->count;
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        const ArgandMarkdownRef *ref = &refs->items[middle];
        if (compare_label(refs->text + ref->label, ref->label_count, label, count) < 0) low = middle + 1;
        else high = middle;
    }
    if (low == refs->count || compare_label(refs->text + refs->items[low].label, refs->items[low].label_count, label, count)) return NULL;
    return &refs->items[low];
}

/* ---- reading ---- */

/* &amp; &#169; &#xA9;: how many bytes it takes, or zero for something else. */
static uint32_t entity(ArgandByteView text, size_t at, uint32_t *scalar)
{
    static const struct { const char *name; uint32_t scalar; } named[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&nbsp;", 0xa0}, {"&copy;", 0xa9}, {"&reg;", 0xae},
        {"&trade;", 0x2122}, {"&hellip;", 0x2026}, {"&ndash;", 0x2013}, {"&mdash;", 0x2014}, {"&lsquo;", 0x2018}, {"&rsquo;", 0x2019},
        {"&ldquo;", 0x201c}, {"&rdquo;", 0x201d}, {"&laquo;", 0xab}, {"&raquo;", 0xbb}, {"&bull;", 0x2022}, {"&middot;", 0xb7}, {"&deg;", 0xb0},
        {"&times;", 0xd7}, {"&larr;", 0x2190}, {"&uarr;", 0x2191}, {"&rarr;", 0x2192}, {"&darr;", 0x2193}, {"&euro;", 0x20ac}, {"&sect;", 0xa7},
    };
    if (begins(text, at, "&#")) {
        const bool hex = at + 2 < text.count && (text.data[at + 2] | 32) == 'x';
        size_t to = at + 2 + hex;
        const size_t first = to;
        uint32_t value = 0;
        for (; to < text.count && to - first < 7; ++to) {
            const char c = text.data[to], low = (char)(c | 32);
            const int digit = c >= '0' && c <= '9' ? c - '0' : hex && low >= 'a' && low <= 'f' ? low - 'a' + 10 : -1;
            if (digit < 0) break;
            value = value * (hex ? 16 : 10) + (uint32_t)digit;
        }
        if (to == first || to >= text.count || text.data[to] != ';') return 0;
        /* What is no character, and what would steer a terminal, is the sign for that. Tabs and ends of lines are spaces. */
        *scalar = value == 9 || value == 10 || value == 13 ? ' ' : value < 32 || (value >= 0x7f && value < 0xa0) || (value >= 0xd800 && value < 0xe000) || value > 0x10ffff ? 0xfffd : value;
        return (uint32_t)(to + 1 - at);
    }
    for (size_t i = 0; i < sizeof named / sizeof *named; ++i)
        if (begins(text, at, named[i].name)) return *scalar = named[i].scalar, (uint32_t)strlen(named[i].name);
    return 0;
}

/* A link from the bracket to here. No address: it is only shown as one. */
static ArgandResult close_link(Reader *r, Bracket bracket, const char *address, uint32_t count)
{
    uint32_t at;
    ArgandResult result = argand_flow_text(r->in->flow, address, count, &at);
    if (result != ARGAND_RESULT_OK) return result;
    Node *open = &r->nodes[bracket.node];
    *open = (Node){.kind = OPEN_LINK, .at = at, .count = count};
    pair_marks(r, bracket.marks);
    /* A link holds no other link, but it may be in the description of a picture. */
    if (!bracket.picture) r->dead = r->bracket_count;
    return add(r, (Node){.kind = CLOSE_LINK});
}

/* At a ]: a link, or a bracket. */
static ArgandResult close_bracket(Reader *r, size_t *at)
{
    const ArgandByteView text = r->text;
    const size_t here = *at, next = here + 1;
    *at = next;
    if (!r->bracket_count) return seen(r, here, next);
    const Bracket bracket = r->brackets[--r->bracket_count];
    const bool dead = r->bracket_count < r->dead && !bracket.picture;
    if (r->dead > r->bracket_count) r->dead = r->bracket_count;
    if (dead) return seen(r, here, next);
    char plain[ARGAND_MARKDOWN_ADDRESS];
    if (next < text.count && text.data[next] == '(') {
        ArgandByteView address = {0};
        size_t to = skip_spaces(text, next + 1);
        const bool none = to < text.count && text.data[to] == ')';
        if (none || address_at(text, &to, &address)) {
            const size_t gap = skip_spaces(text, to);
            size_t end = gap;
            if ((gap == to || title_at(text, &end)) && (end = skip_spaces(text, end)) < text.count && text.data[end] == ')') {
                *at = end + 1;
                return close_link(r, bracket, plain, plain_address(address, plain));
            }
        }
        if (r->in->open && !memchr(text.data + next, ')', text.count - next) && !memchr(text.data + next, '\n', text.count - next)) {
            *at = text.count;
            return close_link(r, bracket, plain, 0);
        }
    }
    const size_t first = r->nodes[bracket.node].at + (bracket.picture ? 2u : 1u);
    ArgandByteView name = {text.data + first, here - first};
    size_t end = next;
    if (next < text.count && text.data[next] == '[') {
        const size_t to = label_end(text, next + 1);
        if (to) name = (ArgandByteView){text.data + next + 1, to - next - 1}, end = to + 1;
        else if (begins(text, next, "[]")) end = next + 2;
    }
    const ArgandMarkdownRef *ref = find_ref(r->in->refs, name);
    if (!ref) return seen(r, here, next);
    *at = end;
    return close_link(r, bracket, r->in->refs->text + ref->address, ref->address_count);
}

/* <https://example.org> or <somebody@nowhere>: where it ends, or zero. */
static size_t angle_end(ArgandByteView text, size_t at, bool *mail)
{
    size_t colon = 0;
    *mail = false;
    for (size_t to = at + 1; to < text.count && to - at <= ARGAND_MARKDOWN_ADDRESS; ++to) {
        const char c = text.data[to];
        if (c == '>') return (colon && !*mail) || (*mail && !colon) ? to : 0;
        if (argand_markdown_space(c) || c == '<' || (unsigned char)c < ' ') return 0;
        if (c == ':' && !colon && !*mail && to - at > 2) colon = to;
        else if (c == '@' && !colon && to > at + 1) *mail = true;
        else if (!colon && !*mail && !(((c | 32) >= 'a' && (c | 32) <= 'z') || (c >= '0' && c <= '9') || strchr("+.-_", c))) return 0;
    }
    return 0;
}

/* <b>, </b> or <!-- -->: where it ends, or zero. */
static size_t tag_end(ArgandByteView text, size_t at)
{
    const char first = at + 1 < text.count ? text.data[at + 1] : 0;
    if (!((first | 32) >= 'a' && (first | 32) <= 'z') && first != '/' && first != '!' && first != '?') return 0;
    for (size_t to = at + 1; to < text.count && to - at <= ARGAND_MARKDOWN_ADDRESS; ++to) {
        if (text.data[to] == '>') return to + 1;
        if (text.data[to] == '<' || text.data[to] == '\n') return 0;
    }
    return 0;
}

/* An address that stands in the text by itself: where it ends, or zero. */
static size_t bare_end(ArgandByteView text, size_t at)
{
    const bool www = begins(text, at, "www.");
    if (!www && !begins(text, at, "https://") && !begins(text, at, "http://")) return 0;
    if (at && !argand_markdown_space(text.data[at - 1]) && !strchr("*_~(\"'", text.data[at - 1])) return 0;
    const size_t first = at + (www ? 4 : begins(text, at, "https") ? 8 : 7);
    size_t to = first;
    int depth = 0;
    for (; to < text.count && !argand_markdown_space(text.data[to]) && text.data[to] != '<' && (unsigned char)text.data[to] > ' '; ++to) {
        if (to - at > ARGAND_MARKDOWN_ADDRESS) return 0;
        depth += (text.data[to] == '(') - (text.data[to] == ')');
    }
    /* The dot behind it ends the sentence. A bracket that was not opened in it closes something around it. */
    while (to > first && (strchr("?!.,:;*_~'\"", text.data[to - 1]) || (text.data[to - 1] == ')' && depth < 0))) depth += text.data[--to] == ')';
    return to > first ? to : 0;
}

static ArgandResult add_address(Reader *r, size_t from, size_t to, const char *scheme)
{
    char plain[ARGAND_MARKDOWN_ADDRESS + 8];
    const uint32_t lead = (uint32_t)strlen(scheme), count = plain_address((ArgandByteView){r->text.data + from, to - from}, plain + 8);
    if (!count) return seen(r, from, to);
    memcpy(plain + 8 - lead, scheme, lead);
    uint32_t at;
    ArgandResult result = argand_flow_text(r->in->flow, plain + 8 - lead, lead + count, &at);
    if (result == ARGAND_RESULT_OK) result = add(r, (Node){.kind = OPEN_LINK, .at = at, .count = lead + count});
    /* Not joined with what was seen before it. */
    if (result == ARGAND_RESULT_OK) result = add(r, (Node){.kind = SEEN, .at = (uint32_t)from, .count = (uint32_t)(to - from)});
    return result == ARGAND_RESULT_OK ? add(r, (Node){.kind = CLOSE_LINK}) : result;
}

static size_t run_of(ArgandByteView text, size_t at)
{
    size_t to = at;
    while (to < text.count && text.data[to] == text.data[at]) ++to;
    return to - at;
}

/* `code`, or the ` themselves. */
static ArgandResult add_code(Reader *r, size_t *at)
{
    const ArgandByteView text = r->text;
    const size_t run = run_of(text, *at), from = *at + run;
    const bool known = run < RUNS && r->ticks[run] > *at;
    if (!known) {
        for (size_t to = from; to < text.count;) {
            const char *tick = memchr(text.data + to, '`', text.count - to);
            if (!tick) break;
            to = (size_t)(tick - text.data);
            const size_t other = run_of(text, to);
            if (other == run) {
                *at = to + run;
                size_t begin = from, end = to;
                /* A space on both sides keeps a ` in it apart, and is not part of it. */
                bool only = true;
                for (size_t i = from; i < to && only; ++i) only = argand_markdown_space(text.data[i]);
                if (!only && argand_markdown_space(text.data[begin]) && argand_markdown_space(text.data[end - 1])) ++begin, --end;
                return add(r, (Node){.kind = CODE, .at = (uint32_t)begin, .count = (uint32_t)(end - begin)});
            }
            to += other;
        }
        if (run < RUNS) r->ticks[run] = (uint32_t)text.count;
        if (r->in->open && from < text.count) {
            *at = text.count;
            return add(r, (Node){.kind = CODE, .at = (uint32_t)from, .count = (uint32_t)(text.count - from)});
        }
    }
    const size_t begin = *at;
    *at = from;
    return seen(r, begin, from);
}

static ArgandResult read_text(Reader *r)
{
    const ArgandByteView text = r->text;
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t at = 0; at < text.count && result == ARGAND_RESULT_OK;) {
        const char c = text.data[at];
        if (c == '\\' && at + 1 < text.count && text.data[at + 1] == '\n') {
            result = add(r, (Node){.kind = BREAK});
            at = skip_spaces(text, at + 2);
        } else if (c == '\\' && at + 1 < text.count && argand_markdown_mark(text.data[at + 1])) {
            result = add(r, (Node){.kind = SEEN, .at = (uint32_t)at + 1, .count = 1});
            at += 2;
        } else if (c == '\n') {
            /* Two spaces before the end of a line end it here too; otherwise it is a space. */
            size_t spaces = at;
            while (spaces && text.data[spaces - 1] == ' ') --spaces;
            const bool hard = at - spaces >= 2 && spaces;
            if (r->count && r->nodes[r->count - 1].kind == SEEN && !r->nodes[r->count - 1].scalar) {
                Node *last = &r->nodes[r->count - 1];
                const uint32_t back = (uint32_t)(at - spaces) < last->count ? (uint32_t)(at - spaces) : last->count;
                last->count -= back;
            }
            at = skip_spaces(text, at + 1);
            if (at < text.count) result = add(r, hard ? (Node){.kind = BREAK} : (Node){.kind = SEEN, .scalar = ' '});
        } else if (c == '*' || c == '_' || c == '~') {
            const size_t run = run_of(text, at);
            /* At the end of what has come so far it may still become anything. */
            if (!(r->in->open && at + run == text.count)) result = add_marks(r, at, run);
            at += run;
        } else if (c == '`') {
            if (r->in->open && at + run_of(text, at) == text.count) break;
            result = add_code(r, &at);
        } else if (c == '[' || (c == '!' && at + 1 < text.count && text.data[at + 1] == '[')) {
            const uint32_t count = c == '!' ? 2 : 1;
            if (r->bracket_count == BRACKETS) {
                memmove(r->brackets, r->brackets + 1, sizeof r->brackets - sizeof *r->brackets);
                --r->bracket_count;
                if (r->dead) --r->dead;
            }
            r->brackets[r->bracket_count++] = (Bracket){.node = (uint32_t)r->count, .marks = r->last, .picture = c == '!'};
            result = add(r, (Node){.kind = SEEN, .at = (uint32_t)at, .count = count});
            /* Its own node, whatever comes behind it. */
            if (result == ARGAND_RESULT_OK) result = add(r, (Node){.kind = SEEN, .at = (uint32_t)(at + count)});
            at += count;
        } else if (c == ']') result = close_bracket(r, &at);
        else if (c == '&') {
            uint32_t scalar = 0;
            const uint32_t count = entity(text, at, &scalar);
            result = count ? add(r, (Node){.kind = SEEN, .scalar = scalar}) : seen(r, at, at + 1);
            at += count ? count : 1;
        } else if (c == '<') {
            bool mail;
            const size_t end = angle_end(text, at, &mail);
            if (end) {
                result = add_address(r, at + 1, end, mail ? "mailto:" : "");
                at = end + 1;
            } else if (begins(text, at, "<br>") || begins(text, at, "<br/>") || begins(text, at, "<br />")) {
                result = add(r, (Node){.kind = BREAK});
                at = skip_spaces(text, at + (text.data[at + 3] == '>' ? 4 : text.data[at + 3] == '/' ? 5 : 6));
            } else {
                /* HTML is shown as it is, and no mark in it counts. */
                const size_t to = tag_end(text, at);
                result = seen(r, at, to ? to : at + 1);
                at = to ? to : at + 1;
            }
        } else {
            size_t end = (c == 'h' || c == 'w') && !r->bracket_count ? bare_end(text, at) : 0;
            if (end) {
                result = add_address(r, at, end, c == 'w' ? "https://" : "");
                at = end;
                continue;
            }
            for (end = at + 1; end < text.count && !strchr("\\\n*_~`[]!&<hw", text.data[end]);) ++end;
            result = seen(r, at, end);
            at = end;
        }
    }
    if (result != ARGAND_RESULT_OK) return result;
    /* The text goes on in a link: it is shown as one, and its bracket is not. */
    if (r->in->open && r->bracket_count > r->dead) {
        const Bracket bracket = r->brackets[--r->bracket_count];
        result = close_link(r, bracket, "", 0);
    }
    pair_marks(r, 0);
    return result;
}

/* ---- writing ---- */

typedef struct Writer {
    ArgandMarkdownInline *in;
    ArgandMarkdownPiece line;
    void *user;
    ArgandFlowPiece piece;
    uint32_t strong, soft, struck, links;
    uint32_t link, link_count;
} Writer;

static ArgandResult put(Writer *w, const char *bytes, size_t count, bool code)
{
    if (!count) return ARGAND_RESULT_OK;
    ArgandFlow *flow = w->in->flow;
    const uint8_t tone = (uint8_t)(code ? ARGAND_TONE_CODE : w->links ? ARGAND_TONE_LINK : w->strong ? ARGAND_TONE_STRONG :
                                   w->soft ? ARGAND_TONE_EMPHASIS : w->struck ? ARGAND_TONE_STRIKE : w->in->tone);
    /* What the tone cannot say alone: strong within emphasis is both, and a link is underlined whatever else it is. */
    const uint8_t letters = (uint8_t)(code ? 0u : (w->strong ? ARGAND_LETTERS_BOLD : 0u) | (w->soft ? ARGAND_LETTERS_ITALIC : 0u) |
                                                  (w->struck ? ARGAND_LETTERS_STRIKE : 0u) | (w->links ? ARGAND_LETTERS_UNDERLINE : 0u));
    const uint32_t begin = w->piece.count, end = begin + (uint32_t)count;
    ArgandResult result = argand_flow_text(flow, bytes, count, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    w->piece.count = end;
    if (tone == w->in->tone && !w->link_count) return ARGAND_RESULT_OK;
    const ArgandFlowSpan span = {.begin = begin, .end = end, .link = w->link, .link_count = w->link_count, .tone = tone, .letters = letters};
    if (w->piece.spans) {
        ArgandFlowSpan *last = &flow->spans[flow->span_count - 1];
        if (last->end == begin && last->tone == tone && last->letters == letters && last->link == span.link && last->link_count == span.link_count)
            return last->end = end, ARGAND_RESULT_OK;
    }
    result = argand_flow_span(flow, span);
    w->piece.spans += result == ARGAND_RESULT_OK;
    return result;
}

static void begin_piece(Writer *w)
{
    w->piece = (ArgandFlowPiece){.text = (uint32_t)w->in->flow->text_count, .span = (uint32_t)w->in->flow->span_count};
}

static ArgandResult end_piece(Writer *w)
{
    const ArgandFlow *flow = w->in->flow;
    while (w->piece.count && flow->text[w->piece.text + w->piece.count - 1] == ' ') --w->piece.count;
    const ArgandResult result = w->line(w->user, w->piece);
    begin_piece(w);
    return result;
}

static size_t encode(uint32_t scalar, char out[4])
{
    if (scalar < 0x80) return out[0] = (char)scalar, 1;
    if (scalar < 0x800) return out[0] = (char)(0xc0 | scalar >> 6), out[1] = (char)(0x80 | (scalar & 63)), 2;
    if (scalar < 0x10000) return out[0] = (char)(0xe0 | scalar >> 12), out[1] = (char)(0x80 | (scalar >> 6 & 63)), out[2] = (char)(0x80 | (scalar & 63)), 3;
    return out[0] = (char)(0xf0 | scalar >> 18), out[1] = (char)(0x80 | (scalar >> 12 & 63)), out[2] = (char)(0x80 | (scalar >> 6 & 63)),
           out[3] = (char)(0x80 | (scalar & 63)), 4;
}

static ArgandResult write_text(Reader *r, ArgandMarkdownPiece line, void *user)
{
    Writer w = {.in = r->in, .line = line, .user = user};
    ArgandResult result = ARGAND_RESULT_OK;
    begin_piece(&w);
    for (size_t i = 0; i < r->count && result == ARGAND_RESULT_OK; ++i) {
        const Node *node = &r->nodes[i];
        char bytes[4];
        switch ((Kind)node->kind) {
        case SEEN:
            if (node->scalar) result = put(&w, bytes, encode(node->scalar, bytes), false);
            else result = put(&w, r->text.data + node->at, node->count, false);
            break;
        case CODE:
            /* The end of a line in it is a space. */
            for (size_t at = 0; at < node->count && result == ARGAND_RESULT_OK;) {
                const char *from = r->text.data + node->at + at, *end = memchr(from, '\n', node->count - at);
                const size_t count = end ? (size_t)(end - from) : node->count - at;
                result = put(&w, from, count, true);
                if (end && result == ARGAND_RESULT_OK) result = put(&w, " ", 1, true);
                at += count + 1;
            }
            break;
        case MARKS: {
            uint32_t *soft = node->mark == '~' ? &w.struck : &w.soft;
            w.strong -= node->close_strong;
            *soft -= node->close_soft;
            result = put(&w, r->text.data + node->at, node->left, false);
            w.strong += node->open_strong;
            *soft += node->open_soft;
            break;
        }
        case OPEN_LINK:
            if (!w.links++) w.link = node->at, w.link_count = node->count;
            break;
        case CLOSE_LINK:
            if (!--w.links) w.link = w.link_count = 0;
            break;
        case BREAK: result = r->in->cell ? put(&w, "\n", 1, false) : end_piece(&w); break;
        }
    }
    return result == ARGAND_RESULT_OK ? end_piece(&w) : result;
}

ArgandResult argand_markdown_inline(ArgandMarkdownInline *in, ArgandByteView text, ArgandMarkdownPiece line, void *user)
{
    Reader r = {.in = in, .text = text, .nodes = in->nodes, .capacity = in->node_room};
    if (text.count > UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult result = read_text(&r);
    return result == ARGAND_RESULT_OK ? write_text(&r, line, user) : result;
}
