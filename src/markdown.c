/* Markdown as a component: it keeps the source, and the blocks that were read from it (markdown_blocks.c). New text is
 * read from the last block that it can still change. */
#include "controls_internal.h"
#include "markdown_internal.h"
#include "reading_internal.h"

#include <string.h>

enum { TAB_STOP = 4, MAX_BYTES = 1 << 20, MAX_DEPTH = 16, MAX_COLUMNS = 32 };

typedef struct Markdown {
    ArgandFlowPage page;
    char *text;
    size_t count, room;
    size_t whole;                   /* Its bytes up to the last character that has come whole. */
    bool open;
    size_t max_bytes;
    ArgandMarkdownReading how;      /* Its languages are the copy below. */
    ArgandCodeLanguage *languages;
    char *words;
    size_t words_count;
    ArgandMarkdownRefs refs;
} Markdown;
ARGAND_DECLARE_ALIGNMENT(Markdown);
ARGAND_DECLARE_ALIGNMENT(ArgandCodeLanguage);

/* ---- what the options give ---- */

static bool set_colors(const ArgandMarkdownStyle *style, ArgandFlowPage *page)
{
    static const ArgandMarkdownStyle none = {0};
    static const ArgandRgba headings[6] = {{255, 214, 122, 255}, {147, 214, 255, 255}, {164, 228, 178, 255}, {232, 178, 255, 255}, {255, 184, 150, 255}, {186, 198, 216, 255}};
    ArgandRgba behind_code;
    if (!style) style = &none;
    const bool well = argand_code_tones(style->blocks, page->tones, &behind_code);
    const struct { int tone; ArgandRgba given, stock; } colors[] = {
        {ARGAND_TONE_TEXT, style->text, {196, 204, 218, 255}}, {ARGAND_TONE_MARK, style->marks, {104, 118, 140, 255}},
        {ARGAND_TONE_STRONG, style->strong, {255, 255, 255, 255}}, {ARGAND_TONE_EMPHASIS, style->emphasis, {178, 226, 220, 255}},
        {ARGAND_TONE_STRIKE, style->strike, {120, 130, 146, 255}}, {ARGAND_TONE_LINK, style->link, {120, 184, 255, 255}},
        {ARGAND_TONE_CODE, style->code, {250, 190, 140, 255}},
    };
    for (size_t i = 0; i < sizeof colors / sizeof *colors; ++i) page->tones[colors[i].tone] = (ArgandCellStyle){.foreground = argand_flow_color(colors[i].given, colors[i].stock)};
    for (size_t i = 0; i < 6; ++i) page->tones[ARGAND_TONE_HEADING + i] = (ArgandCellStyle){.foreground = argand_flow_color(style->heading[i], headings[i])};
    page->tones[ARGAND_TONE_CODE].background = argand_flow_color(style->code_background, (ArgandRgba){40, 46, 58, 255});
    page->background = style->background;
    page->look.fill = behind_code;
    page->look.mark_tone = ARGAND_TONE_MARK;
    return argand_flow_width(style->width, &page->look.width) && well;
}

/* The languages and their words, for they are asked for as long as text comes. */
enum { LISTS = 11 };
static void lists_of(ArgandCodeLanguage *language, ArgandByteView *lists[LISTS])
{
    ArgandByteView *const all[LISTS] = {&language->names, &language->keywords, &language->types, &language->constants, &language->comments,
                                        &language->comment_pairs, &language->strings, &language->long_strings, &language->raw_strings, &language->characters, &language->marks};
    memcpy(lists, all, sizeof all);
}

static ArgandResult copy_languages(Markdown *m, const ArgandMarkdownOptions *options)
{
    if (!options->language_count) return ARGAND_RESULT_OK;
    if (!options->languages) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->language_count > SIZE_MAX / sizeof *m->languages) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandAllocator *a = &m->page.allocator;
    m->languages = argand_allocate(a, options->language_count * sizeof *m->languages, ARGAND_ALIGNMENT(ArgandCodeLanguage));
    if (!m->languages) return ARGAND_RESULT_ALLOCATION_FAILED;
    m->how.languages = m->languages;
    m->how.language_count = options->language_count;
    memcpy(m->languages, options->languages, options->language_count * sizeof *m->languages);
    for (int pass = 0; pass < 2; ++pass) {
        size_t at = 0;
        for (size_t i = 0; i < options->language_count; ++i) {
            ArgandByteView *lists[LISTS];
            lists_of(&m->languages[i], lists);
            for (int k = 0; k < LISTS; ++k) {
                if (lists[k]->count && !lists[k]->data) return ARGAND_RESULT_INVALID_ARGUMENT;
                if (lists[k]->count > SIZE_MAX - at) return ARGAND_RESULT_OUT_OF_RANGE;
                if (pass && lists[k]->count) {
                    memcpy(m->words + at, lists[k]->data, lists[k]->count);
                    lists[k]->data = m->words + at;
                }
                at += lists[k]->count;
            }
        }
        if (pass || !at) break;
        m->words = argand_allocate(a, at, 1);
        if (!m->words) return ARGAND_RESULT_ALLOCATION_FAILED;
        m->words_count = at;
    }
    return ARGAND_RESULT_OK;
}

/* ---- the text ---- */

static void release_text(Markdown *m)
{
    argand_flow_page_release(&m->page);
    argand_markdown_refs_release(&m->refs);
    argand_release(&m->page.allocator, m->text, m->room, 1);
    m->text = NULL;
    m->count = m->room = m->whole = 0;
}

/* How far the text has come in whole characters from a place that is one's beginning. False for what is no UTF-8. */
static bool whole_to(ArgandByteView text, size_t from, bool open, size_t *whole)
{
    /* Only the last three bytes can belong to a character that is not whole. */
    size_t end = text.count;
    if (open)
        for (size_t back = 1; back <= 3 && back <= text.count - from; ++back) {
            const unsigned char c = (unsigned char)text.data[text.count - back];
            if ((c & 0xc0) == 0x80) continue;
            const unsigned need = c >= 0xf0 && c < 0xf5 ? 4 : c >= 0xe0 ? 3 : c >= 0xc2 ? 2 : 1;
            if (c < 0xf5 && need > back) end = text.count - back;
            break;
        }
    *whole = end;
    if (argand_utf8_validate((ArgandByteView){text.data + from, end - from}, NULL) != ARGAND_RESULT_OK) return false;
    /* What waits has to be able to become one. */
    if (end < text.count) {
        char bytes[4] = {0};
        size_t at = 0;
        uint32_t scalar;
        const size_t have = text.count - end;
        memcpy(bytes, text.data + end, have);
        const unsigned char c = (unsigned char)bytes[0];
        const size_t need = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2;
        for (size_t i = have; i < need; ++i) bytes[i] = (char)(i > 1 ? 0x80 : c == 0xe0 ? 0xa0 : c == 0xf0 ? 0x90 : 0x80);
        return argand_utf8_decode((ArgandByteView){bytes, need}, &at, &scalar) == ARGAND_RESULT_OK;
    }
    return true;
}

static bool has_names(const char *text, size_t from, size_t to)
{
    while (from + 1 < to) {
        const char *found = memchr(text + from, ']', to - from - 1);
        if (!found) return false;
        if (found[1] == ':') return true;
        from = (size_t)(found - text) + 1;
    }
    return false;
}

static bool gives_from(const ArgandMarkdownRefs *refs, size_t from)
{
    for (size_t i = 0; i < refs->count; ++i)
        if (refs->items[i].source >= from) return true;
    return false;
}

/* The buffer holds this many bytes now: read what is new. Nothing changes if it fails. */
static ArgandResult take_text(Markdown *m, size_t count, bool open)
{
    size_t whole;
    if (!whole_to((ArgandByteView){m->text, count}, m->whole, open, &whole)) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* A block is finished when another began on a line that had its end. */
    size_t line = m->whole, keep = m->page.count;
    while (line && m->text[line - 1] != '\n') --line;
    while (keep && m->page.blocks[keep - 1]->source >= line) --keep;
    if (keep) --keep;
    size_t from = keep ? m->page.blocks[keep]->source : 0;
    const ArgandByteView text = {m->text, whole};
    ArgandMarkdownRefs refs = m->refs;
    /* What a kept block said does not change; what is read again may say it no longer. */
    bool names = has_names(m->text, from, whole) || gives_from(&m->refs, from);
    ArgandResult result = ARGAND_RESULT_OK;
    if (names) {
        result = argand_markdown_names(&m->how, &m->refs, text, from, open, &refs);
        if (result != ARGAND_RESULT_OK) return result;
        if (argand_markdown_refs_same(&m->refs, &refs)) {
            argand_markdown_refs_release(&refs);
            refs = m->refs;
            names = false;
        } else keep = from = 0;     /* A name may be used long before it is given. */
    }
    ArgandFlowPage fresh = {.allocator = m->page.allocator};
    result = argand_markdown_read(&m->how, text, from, open, &refs, &fresh);
    if (result == ARGAND_RESULT_OK) result = argand_flow_page_room(&m->page, fresh.count);
    if (result != ARGAND_RESULT_OK) {
        argand_flow_page_release(&fresh);
        if (names) argand_markdown_refs_release(&refs);
        return result;
    }
    /* A block that came out as it was stays, with its rows. */
    for (size_t i = keep; i < m->page.count; ++i) {
        ArgandFlow *old = m->page.blocks[i];
        if (i - keep < fresh.count && argand_flow_same(old, fresh.blocks[i - keep])) {
            old->source = fresh.blocks[i - keep]->source;
            argand_flow_block_release(fresh.blocks[i - keep]);
            fresh.blocks[i - keep] = old;
        } else argand_flow_block_release(old);
    }
    if (fresh.count) memcpy(m->page.blocks + keep, fresh.blocks, fresh.count * sizeof *fresh.blocks);
    m->page.count = keep + fresh.count;
    fresh.count = 0;
    argand_flow_page_release(&fresh);
    if (names) {
        argand_markdown_refs_release(&m->refs);
        m->refs = refs;
    }
    m->count = count;
    m->whole = whole;
    m->open = open;
    return ARGAND_RESULT_OK;
}

static ArgandResult add_text(Markdown *m, ArgandByteView more, bool open)
{
    if (more.count > m->max_bytes - m->count) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandResult result = argand_flow_room(&m->page.allocator, &m->text, &m->room, m->count, more.count + 1, 1, 1);
    if (result != ARGAND_RESULT_OK) return result;
    if (more.count) memcpy(m->text + m->count, more.data, more.count);
    return take_text(m, m->count + more.count, open);
}

/* ---- the component ---- */

static void release_all(Markdown *m)
{
    release_text(m);
    argand_release(&m->page.allocator, m->languages, m->how.language_count * sizeof *m->languages, ARGAND_ALIGNMENT(ArgandCodeLanguage));
    argand_release(&m->page.allocator, m->words, m->words_count, 1);
}

static ArgandResult fill(Markdown *m, const ArgandMarkdownOptions *options)
{
    ArgandResult result = copy_languages(m, options);
    if (result == ARGAND_RESULT_OK) result = add_text(m, options->text, options->open);
    if (result != ARGAND_RESULT_OK) release_all(m);
    return result;
}

/* All of the options but the text and the languages. */
static ArgandResult settings(const ArgandAllocator *allocator, const ArgandMarkdownOptions *options, Markdown *out)
{
    if (!options || (options->text.count && !options->text.data) || options->max_depth > ARGAND_MARKDOWN_DEPTH || options->max_columns > ARGAND_MARKDOWN_COLUMNS)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    Markdown m = {
        .page = {.allocator = *allocator, .gap = 1, .look = {.wrap_code = true, .code_margin = 1, .ascii = options->ascii, .tab_stop = options->tab_stop ? options->tab_stop : TAB_STOP,
                                                                .letters = !options->plain}},
        .max_bytes = options->max_bytes ? options->max_bytes : (size_t)MAX_BYTES, .refs = {.allocator = *allocator},
        .how = {.max_depth = options->max_depth ? options->max_depth : MAX_DEPTH, .max_columns = options->max_columns ? options->max_columns : MAX_COLUMNS, .ascii = options->ascii}};
    if (!set_colors(options->style, &m.page)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = m;
    return ARGAND_RESULT_OK;
}

static ArgandResult make(ArgandTree *tree, const ArgandAllocator *allocator, const ArgandMarkdownOptions *options, Markdown *out)
{
    Markdown m;
    ArgandResult result = settings(allocator, options, &m);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    result = fill(&m, options);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) *out = m;
    return result;
}

/* Whether these options give what is there, but for the text. */
static bool same_settings(const Markdown *m, const Markdown *other, const ArgandMarkdownOptions *options)
{
    const ArgandFlowLook *a = &m->page.look, *b = &other->page.look;
    if (memcmp(m->page.tones, other->page.tones, sizeof m->page.tones) || memcmp(&m->page.background, &other->page.background, sizeof m->page.background) ||
        memcmp(&a->fill, &b->fill, sizeof a->fill) || a->width.ambiguous != b->width.ambiguous || a->width.emoji != b->width.emoji || a->tab_stop != b->tab_stop ||
        a->ascii != b->ascii || a->letters != b->letters || m->max_bytes != other->max_bytes || m->how.max_depth != other->how.max_depth || m->how.max_columns != other->how.max_columns ||
        m->how.language_count != options->language_count || (options->language_count && !options->languages)) return false;
    for (size_t i = 0; i < options->language_count; ++i) {
        ArgandCodeLanguage given = options->languages[i], own = m->languages[i];
        ArgandByteView *x[LISTS], *y[LISTS];
        lists_of(&given, x);
        lists_of(&own, y);
        for (int k = 0; k < LISTS; ++k)
            if ((x[k]->count && !x[k]->data) || !argand_bytes_same(*x[k], *y[k])) return false;
        if (given.nested_comments != own.nested_comments || given.capital_types != own.capital_types || given.keys != own.keys || given.any_case != own.any_case) return false;
    }
    return true;
}

static void dispose_markdown(void *state)
{
    Markdown *m = state;
    const ArgandAllocator allocator = m->page.allocator;
    release_all(m);
    argand_release(&allocator, m, sizeof *m, ARGAND_ALIGNMENT(Markdown));
}

static const ArgandComponentOps markdown_ops = {
    .measure = argand_flow_page_measure, .layout = argand_control_leaf, .paint = argand_flow_page_paint, .dispose = dispose_markdown,
};

ArgandResult argand_markdown_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMarkdownOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    Markdown made;
    result = make(tree, &tree->allocator, options, &made);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Markdown *m = argand_allocate(&tree->allocator, sizeof *m, ARGAND_ALIGNMENT(Markdown));
    if (!m) release_all(&made);
    tree->busy = false;
    if (!m) return ARGAND_RESULT_ALLOCATION_FAILED;
    *m = made;
    result = argand_tree_mount(tree, parent, &markdown_ops, m, mount, out);
    if (result == ARGAND_RESULT_OK) {
        tree->nodes[out->slot].closed = true;
        argand_tree_describes(tree, *out, argand_flow_page_describe);
    } else {
        tree->busy = true;
        dispose_markdown(m);
        tree->busy = false;
    }
    return result;
}

static ArgandResult get(const ArgandTree *tree, ArgandNodeId node, Markdown **out)
{
    void *state;
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandResult result = argand_control_lookup(tree, node, &markdown_ops, &state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_markdown_configure(ArgandTree *tree, ArgandNodeId node, const ArgandMarkdownOptions *options)
{
    Markdown *m, made;
    ArgandResult result = get(tree, node, &m);
    if (result == ARGAND_RESULT_OK) result = settings(&m->page.allocator, options, &made);
    if (result != ARGAND_RESULT_OK) return result;
    if (same_settings(m, &made, options)) return argand_markdown_set(tree, node, options->text, options->open);
    result = make(tree, &m->page.allocator, options, &made);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    release_all(m);
    tree->busy = false;
    *m = made;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_markdown_append(ArgandTree *tree, ArgandNodeId node, ArgandByteView more, bool open)
{
    Markdown *m;
    ArgandResult result = get(tree, node, &m);
    if (result != ARGAND_RESULT_OK) return result;
    if (more.count && !more.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!more.count && open == m->open) return ARGAND_RESULT_OK;
    tree->busy = true;
    result = add_text(m, more, open);
    tree->busy = false;
    return result == ARGAND_RESULT_OK ? argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT) : result;
}

ArgandResult argand_markdown_set(ArgandTree *tree, ArgandNodeId node, ArgandByteView text, bool open)
{
    Markdown *m;
    ArgandResult result = get(tree, node, &m);
    if (result != ARGAND_RESULT_OK) return result;
    if (text.count && !text.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (text.count >= m->count && (!m->count || !memcmp(text.data, m->text, m->count)))
        return argand_markdown_append(tree, node, (ArgandByteView){text.data ? text.data + m->count : NULL, text.count - m->count}, open);
    /* The same but for the text: it is read beside the old one. */
    Markdown other = *m;
    other.page.blocks = NULL;
    other.page.count = other.page.room = 0;
    other.text = NULL;
    other.count = other.room = other.whole = 0;
    other.refs = (ArgandMarkdownRefs){.allocator = m->page.allocator};
    tree->busy = true;
    result = add_text(&other, text, open);
    if (result == ARGAND_RESULT_OK) release_text(m);
    else release_text(&other);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    *m = other;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_markdown_view(const ArgandTree *tree, ArgandNodeId node, ArgandMarkdownView *out)
{
    void *state;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_control_lookup(tree, node, &markdown_ops, &state);
    if (result != ARGAND_RESULT_OK) return result;
    const Markdown *m = state;
    *out = (ArgandMarkdownView){m->count, m->page.count, m->open};
    return ARGAND_RESULT_OK;
}
