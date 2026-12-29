#include "flow_internal.h"

#include "controls_internal.h"
#include "reading_internal.h"

#include <stdio.h>

enum { TAB_STOP = 4, MAX_BYTES = 1 << 20 };

typedef struct Code { ArgandFlowPage page; } Code;
ARGAND_DECLARE_ALIGNMENT(Code);

static const ArgandRgba stock[ARGAND_CODE_KINDS] = {
    [ARGAND_CODE_PLAIN] = {214, 220, 230, 255}, [ARGAND_CODE_COMMENT] = {122, 134, 153, 255}, [ARGAND_CODE_KEYWORD] = {202, 152, 240, 255},
    [ARGAND_CODE_TYPE] = {122, 204, 230, 255}, [ARGAND_CODE_CONSTANT] = {250, 156, 120, 255}, [ARGAND_CODE_STRING] = {164, 214, 138, 255},
    [ARGAND_CODE_NUMBER] = {247, 186, 110, 255}, [ARGAND_CODE_NAME] = {238, 206, 128, 255}, [ARGAND_CODE_FUNCTION] = {134, 176, 255, 255},
};

bool argand_code_tones(const ArgandCodeStyle *style, ArgandCellStyle *tones, ArgandRgba *background)
{
    static const ArgandCodeStyle none = {0};
    ArgandWidthPolicy width;
    if (!style) style = &none;
    for (size_t i = 0; i < ARGAND_CODE_KINDS; ++i) tones[i] = (ArgandCellStyle){.foreground = argand_flow_color(style->foreground[i], stock[i])};
    tones[ARGAND_TONE_NUMBERS] = (ArgandCellStyle){.foreground = argand_flow_color(style->numbers, (ArgandRgba){92, 104, 122, 255})};
    *background = argand_flow_color(style->background, (ArgandRgba){22, 27, 36, 255});
    return argand_flow_width(style->width, &width);
}

ArgandResult argand_flow_code(ArgandFlow *flow, const ArgandCodeLanguage *language, ArgandByteView text, ArgandCodeState *state, ArgandFlowLine like)
{
    ArgandCodeRun run;
    size_t at = 0;
    like.kind = ARGAND_FLOW_CODE;
    like.tone = ARGAND_CODE_PLAIN;
    if (text.count > UINT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    like.piece = (ArgandFlowPiece){.count = (uint32_t)text.count, .span = (uint32_t)flow->span_count};
    ArgandResult result = argand_flow_text(flow, text.data, text.count, &like.piece.text);
    while (result == ARGAND_RESULT_OK && argand_code_next(language, text, &at, state, &run))
        if (run.kind != ARGAND_CODE_PLAIN)
            result = argand_flow_span(flow, (ArgandFlowSpan){.begin = (uint32_t)run.source.begin, .end = (uint32_t)run.source.end, .tone = (uint8_t)run.kind});
    like.piece.spans = (uint32_t)flow->span_count - like.piece.span;
    return result == ARGAND_RESULT_OK ? argand_flow_line(flow, like) : result;
}

static ArgandResult fill_page(const ArgandCodeOptions *options, const ArgandCodeLanguage *language, ArgandFlowPage *page)
{
    ArgandFlow *flow;
    ArgandResult result = argand_flow_page_room(page, 1);
    if (result == ARGAND_RESULT_OK) result = argand_flow_block(&page->allocator, &flow);
    if (result != ARGAND_RESULT_OK) return result;
    page->blocks[page->count++] = flow;
    uint64_t number = options->first_number ? options->first_number : 1, last = number;
    ArgandByteView line;
    for (size_t at = 0; argand_flow_next_line(options->text, &at, &line);) ++last;
    char text[32];
    const int digits = options->numbers ? snprintf(text, sizeof text, "%llu", (unsigned long long)(last - 1)) : 0;
    ArgandCodeState state = {0};
    for (size_t at = 0; result == ARGAND_RESULT_OK && argand_flow_next_line(options->text, &at, &line); ++number) {
        ArgandFlowLine like = {.before_tone = ARGAND_TONE_NUMBERS};
        if (digits) {
            like.indent = like.before_count = (uint32_t)snprintf(text, sizeof text, "%*llu  ", digits, (unsigned long long)number);
            result = argand_flow_text(flow, text, like.before_count, &like.before);
        }
        if (result == ARGAND_RESULT_OK) result = argand_flow_code(flow, language, line, &state, like);
    }
    return result;
}

/* A page of these options, built beside the one that is shown. */
static ArgandResult new_page(ArgandTree *tree, const ArgandAllocator *allocator, const ArgandCodeOptions *options, ArgandFlowPage *out)
{
    ArgandCodeLanguage language;
    if (!options || (options->text.count && !options->text.data)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandFlowPage page = {.allocator = *allocator, .look = {.wrap_code = options->wrap, .tab_stop = options->tab_stop ? options->tab_stop : TAB_STOP}};
    if (!argand_code_tones(options->style, page.tones, &page.background)) return ARGAND_RESULT_INVALID_ARGUMENT;
    (void)argand_flow_width(options->style ? options->style->width : (ArgandWidthPolicy){0}, &page.look.width);
    if (options->language.count || options->language_count) {
        const ArgandResult found = argand_code_language_find(options->languages, options->language_count, options->language, &language);
        if (found != ARGAND_RESULT_OK && options->language.count) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (options->text.count > (options->max_bytes ? options->max_bytes : (size_t)MAX_BYTES)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result = argand_utf8_validate(options->text, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    result = fill_page(options, options->language.count ? &language : NULL, &page);
    if (result != ARGAND_RESULT_OK) argand_flow_page_release(&page);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) *out = page;
    return result;
}

static void dispose_code(void *state)
{
    Code *code = state;
    const ArgandAllocator allocator = code->page.allocator;
    argand_flow_page_release(&code->page);
    argand_release(&allocator, code, sizeof *code, ARGAND_ALIGNMENT(Code));
}

static const ArgandComponentOps code_ops = {
    .measure = argand_flow_page_measure, .layout = argand_control_leaf, .paint = argand_flow_page_paint, .dispose = dispose_code,
};

ArgandResult argand_code_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandCodeOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree, parent, out);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandFlowPage page;
    result = new_page(tree, &tree->allocator, options, &page);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Code *code = argand_allocate(&tree->allocator, sizeof *code, ARGAND_ALIGNMENT(Code));
    if (!code) argand_flow_page_release(&page);
    tree->busy = false;
    if (!code) return ARGAND_RESULT_ALLOCATION_FAILED;
    code->page = page;
    result = argand_tree_mount(tree, parent, &code_ops, code, mount, out);
    if (result == ARGAND_RESULT_OK) {
        tree->nodes[out->slot].closed = true;
        argand_tree_describes(tree, *out, argand_flow_page_describe);
    } else {
        tree->busy = true;
        dispose_code(code);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_code_configure(ArgandTree *tree, ArgandNodeId node, const ArgandCodeOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult result = argand_control_lookup(tree, node, &code_ops, &state);
    if (result != ARGAND_RESULT_OK) return result;
    Code *code = state;
    ArgandFlowPage page;
    result = new_page(tree, &code->page.allocator, options, &page);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    argand_flow_page_release(&code->page);
    tree->busy = false;
    code->page = page;
    return argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_LAYOUT);
}
