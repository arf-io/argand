#include <argand/style.h>
#include "property_internal.h"
#include "text_paint_internal.h"

#include <string.h>

typedef struct StyleRule {
    ArgandStyleRule rule;
    unsigned specificity;
} StyleRule;

struct ArgandStyleSheet {
    ArgandAllocator allocator;
    StyleRule *rules;
    char *text;
    size_t count, text_bytes;
};

ARGAND_DECLARE_ALIGNMENT(ArgandStyleSheet);
ARGAND_DECLARE_ALIGNMENT(StyleRule);
ARGAND_DECLARE_ALIGNMENT(ArgandStyleElement);
ARGAND_DECLARE_ALIGNMENT(ArgandPropertyWrite);

static unsigned state_count(uint64_t mask)
{
    unsigned count = 0;
    for (; mask; mask &= mask - 1) ++count;
    return count;
}

static unsigned specificity(ArgandStyleCondition condition)
{
    return (condition.role != 0) + (condition.region != 0) +
           state_count(condition.require | condition.forbid);
}

static bool scalar(uint32_t codepoint)
{
    return codepoint <= 0x10ffff && (codepoint < 0xd800 || codepoint > 0xdfff);
}

static ArgandResult check_rule(const ArgandStyleRule *rule)
{
    const ArgandStyleSelector *selector = &rule->selector;
    if (!rule->property || selector->relation < ARGAND_STYLE_SELF || selector->relation > ARGAND_STYLE_ANCESTOR ||
        (selector->subject.require & selector->subject.forbid) ||
        (selector->ancestor.require & selector->ancestor.forbid) ||
        (selector->relation == ARGAND_STYLE_SELF && specificity(selector->ancestor)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (selector->match_bytes && selector->bytes.begin > selector->bytes.end)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (selector->match_characters &&
        (!scalar(selector->first_scalar) || !scalar(selector->last_scalar) ||
         selector->first_scalar > selector->last_scalar))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return argand_value_validate(rule->value);
}

void argand_style_sheet_destroy(ArgandStyleSheet *sheet)
{
    if (!sheet) return;
    const ArgandAllocator allocator = sheet->allocator;
    argand_release(&allocator, sheet->text, sheet->text_bytes, 1);
    argand_release(&allocator, sheet->rules, sheet->count * sizeof(*sheet->rules), ARGAND_ALIGNMENT(StyleRule));
    argand_release(&allocator, sheet, sizeof(*sheet), ARGAND_ALIGNMENT(ArgandStyleSheet));
}

ArgandResult argand_style_sheet_create(const ArgandAllocator *allocator, const ArgandStyleRule *rules,
                                size_t count, ArgandStyleSheet **out)
{
    ArgandAllocator selected;
    if (!out || (count && !rules) || !argand_allocator_get(allocator, &selected))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(StyleRule) || count > SIZE_MAX / sizeof(*rules))
        return ARGAND_RESULT_OUT_OF_RANGE;
    size_t text_bytes = 0;
    for (size_t i = 0; i < count; ++i) {
        const ArgandResult result = check_rule(&rules[i]);
        if (result != ARGAND_RESULT_OK) return result;
        if (rules[i].value.kind == ARGAND_VALUE_TEXT) {
            const size_t length = rules[i].value.as.text.count;
            if (length > SIZE_MAX - text_bytes) return ARGAND_RESULT_OUT_OF_RANGE;
            text_bytes += length;
        }
    }
    ArgandStyleSheet *sheet = argand_allocate(&selected, sizeof(*sheet), ARGAND_ALIGNMENT(ArgandStyleSheet));
    if (!sheet) return ARGAND_RESULT_ALLOCATION_FAILED;
    *sheet = (ArgandStyleSheet){.allocator=selected, .count=count, .text_bytes=text_bytes};
    if (count) sheet->rules = argand_allocate(&selected, count * sizeof(*sheet->rules), ARGAND_ALIGNMENT(StyleRule));
    if (text_bytes) sheet->text = argand_allocate(&selected, text_bytes, 1);
    if ((count && !sheet->rules) || (text_bytes && !sheet->text)) {
        argand_style_sheet_destroy(sheet);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    size_t offset = 0;
    for (size_t i = 0; i < count; ++i) {
        ArgandStyleRule rule = rules[i];
        ArgandValue *value = &rule.value;
        if (value->kind == ARGAND_VALUE_TEXT) {
            const size_t length = value->as.text.count;
            if (length) {
                memcpy(sheet->text + offset, value->as.text.data, length);
                value->as.text.data = sheet->text + offset;
                offset += length;
            } else value->as.text.data = NULL;
        }
        const ArgandStyleSelector selector = rule.selector;
        unsigned score = specificity(selector.subject) + (selector.text_region != 0) +
            (selector.cluster_id != 0) + selector.match_bytes + selector.match_characters;
        if (selector.relation != ARGAND_STYLE_SELF)
            score += 1 + (selector.relation == ARGAND_STYLE_PARENT) + specificity(selector.ancestor);
        sheet->rules[i] = (StyleRule){rule, score};
    }
    *out = sheet;
    return ARGAND_RESULT_OK;
}

static ArgandResult check_sheets(ArgandStyleSheets sheets)
{
    if (sheets.count && !sheets.items) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (sheets.count > SIZE_MAX / sizeof(*sheets.items)) return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < sheets.count; ++i)
        if (!sheets.items[i]) return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

static ArgandResult check_path(ArgandStylePath path)
{
    if (path.ancestor_count && !path.ancestors) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (path.ancestor_count > SIZE_MAX / sizeof(*path.ancestors)) return ARGAND_RESULT_OUT_OF_RANGE;
    return ARGAND_RESULT_OK;
}

static ArgandResult check_regions(const ArgandStyleRegion *regions, size_t count, size_t bytes)
{
    if (count && !regions) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > SIZE_MAX / sizeof(*regions)) return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < count; ++i) {
        if (!regions[i].tag) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (regions[i].bytes.begin > regions[i].bytes.end || regions[i].bytes.end > bytes)
            return ARGAND_RESULT_OUT_OF_RANGE;
    }
    return ARGAND_RESULT_OK;
}

static bool condition(ArgandStyleCondition test, ArgandStyleElement element)
{
    return (!test.role || test.role == element.role) &&
           (!test.region || test.region == element.region) &&
           (test.require & element.states) == test.require && !(test.forbid & element.states);
}

static bool in_span(ArgandByteSpan span, size_t byte)
{
    return span.begin <= byte && byte < span.end;
}

static bool region_matches(const ArgandStyleSubject *subject, ArgandStyleTag tag)
{
    for (size_t i = 0; i < subject->region_count; ++i) {
        const ArgandStyleRegion region = subject->regions[i];
        if (region.tag == tag && in_span(region.bytes, subject->text.begin)) return true;
    }
    return false;
}

static bool character_matches(const ArgandStyleSubject *subject, const ArgandStyleSelector *selector)
{
    const ArgandByteView slice = {subject->source.data + subject->text.begin,
                                  subject->text.end - subject->text.begin};
    size_t offset = 0;
    while (offset < slice.count) {
        uint32_t cp;
        if (argand_utf8_decode(slice, &offset, &cp) != ARGAND_RESULT_OK) return false;
        if (cp >= selector->first_scalar && cp <= selector->last_scalar) return true;
    }
    return false;
}

static bool selector_matches(const ArgandStyleSubject *subject, const ArgandStyleSelector *selector)
{
    const ArgandStylePath path = subject->path;
    if (!condition(selector->subject, path.element)) return false;
    if (selector->relation != ARGAND_STYLE_SELF) {
        bool matched = false;
        for (size_t i = 0; i < path.ancestor_count; ++i) {
            if (condition(selector->ancestor, path.ancestors[i])) {
                matched = true;
                break;
            }
            if (selector->relation == ARGAND_STYLE_PARENT) break;
        }
        if (!matched) return false;
    }
    if (!selector->text_region && !selector->cluster_id &&
        !selector->match_bytes && !selector->match_characters) return true;
    if (subject->text.begin == subject->text.end) return false;
    if (selector->cluster_id && selector->cluster_id != subject->cluster_id) return false;
    if (selector->match_bytes && !in_span(selector->bytes, subject->text.begin)) return false;
    if (selector->text_region && !region_matches(subject, selector->text_region)) return false;
    return !selector->match_characters || character_matches(subject, selector);
}

static const StyleRule *resolve(ArgandStyleSheets sheets, const ArgandStyleSubject *subject, ArgandPropertyId property)
{
    const StyleRule *winner = NULL;
    for (size_t i = 0; i < sheets.count; ++i) {
        const ArgandStyleSheet *sheet = sheets.items[i];
        for (size_t j = 0; j < sheet->count; ++j) {
            const StyleRule *rule = &sheet->rules[j];
            if (rule->rule.property != property) continue;
            if (winner && (winner->rule.override > rule->rule.override ||
                (winner->rule.override == rule->rule.override && winner->specificity > rule->specificity)))
                continue;
            if (selector_matches(subject, &rule->rule.selector)) winner = rule;
        }
    }
    return winner;
}

ArgandResult argand_style_resolve(ArgandStyleSheets sheets, const ArgandStyleSubject *subject, ArgandPropertyId property,
                           bool *matched, ArgandValue *out)
{
    if (!subject || !property || !matched || !out || (subject->source.count && !subject->source.data))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (subject->text.begin > subject->text.end || subject->text.end > subject->source.count)
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result = check_sheets(sheets);
    if (result == ARGAND_RESULT_OK) result = check_path(subject->path);
    if (result == ARGAND_RESULT_OK)
        result = check_regions(subject->regions, subject->region_count, subject->source.count);
    if (result != ARGAND_RESULT_OK) return result;
    if (subject->text.begin != subject->text.end) {
        const ArgandByteView text = {subject->source.data + subject->text.begin,
                                subject->text.end - subject->text.begin};
        result = argand_utf8_validate(text, NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    const StyleRule *rule = resolve(sheets, subject, property);
    *matched = rule != NULL;
    if (rule) *out = rule->rule.value;
    return ARGAND_RESULT_OK;
}

static ArgandStyleElement element_for(const ArgandStyleMount *mounts, size_t count, uint32_t slot)
{
    for (size_t i = 0; i < count; ++i)
        if (mounts[i].node.slot == slot) return mounts[i].element;
    return (ArgandStyleElement){0};
}

static size_t ancestor_count(const ArgandTree *tree, uint32_t slot)
{
    size_t count = 0;
    for (slot = tree->nodes[slot].parent; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        ++count;
    return count;
}

static ArgandStylePath tree_path(const ArgandTree *tree, uint32_t slot, const ArgandStyleMount *mounts,
                                 size_t mount_count, ArgandStyleElement *ancestors)
{
    ArgandStylePath path = {.element=element_for(mounts, mount_count, slot), .ancestors=ancestors};
    for (slot = tree->nodes[slot].parent; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        ancestors[path.ancestor_count++] = element_for(mounts, mount_count, slot);
    return path;
}

ArgandResult argand_tree_apply_styles(ArgandTree *tree, ArgandStyleSheets sheets, const ArgandStyleMount *mounts,
                               size_t mount_count, const ArgandPropertyRef *targets, size_t target_count)
{
    if (!tree || (mount_count && !mounts) || (target_count && !targets))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (mount_count > SIZE_MAX / sizeof(*mounts) || target_count > SIZE_MAX / sizeof(*targets) ||
        target_count > SIZE_MAX / sizeof(ArgandPropertyWrite)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandResult result = check_sheets(sheets);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < mount_count; ++i) {
        result = argand_node_validate(tree, mounts[i].node);
        if (result != ARGAND_RESULT_OK) return result;
        for (size_t j = 0; j < i; ++j)
            if (mounts[i].node.slot == mounts[j].node.slot) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    size_t depth = 0;
    for (size_t i = 0; i < target_count; ++i) {
        ArgandAttachedProperty property;
        result = argand_property_lookup(tree, targets[i], true, &property);
        if (result != ARGAND_RESULT_OK) return result;
        for (size_t j = 0; j < i; ++j)
            if (targets[i].node.slot == targets[j].node.slot && targets[i].id == targets[j].id)
                return ARGAND_RESULT_INVALID_ARGUMENT;
        const size_t length = ancestor_count(tree, targets[i].node.slot);
        if (length > depth) depth = length;
    }
    if (!target_count || !sheets.count) return ARGAND_RESULT_OK;
    if (depth > SIZE_MAX / sizeof(ArgandStyleElement)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t path_bytes = depth * sizeof(ArgandStyleElement);
    const size_t write_bytes = target_count * sizeof(ArgandPropertyWrite);
    tree->busy = true;
    ArgandStyleElement *ancestors = depth ?
        argand_allocate(&tree->allocator, path_bytes, ARGAND_ALIGNMENT(ArgandStyleElement)) : NULL;
    ArgandPropertyWrite *writes = argand_allocate(&tree->allocator, write_bytes, ARGAND_ALIGNMENT(ArgandPropertyWrite));
    if (!writes || (depth && !ancestors)) result = ARGAND_RESULT_ALLOCATION_FAILED;
    size_t count = 0;
    for (size_t i = 0; i < target_count && result == ARGAND_RESULT_OK; ++i) {
        const ArgandPropertyRef target = targets[i];
        const ArgandStyleSubject subject = {.path=tree_path(tree, target.node.slot, mounts, mount_count, ancestors)};
        const StyleRule *rule = resolve(sheets, &subject, target.id);
        if (!rule) continue;
        ArgandAttachedProperty property;
        result = argand_property_lookup(tree, target, true, &property);
        if (result == ARGAND_RESULT_OK && property.info.kind != rule->rule.value.kind)
            result = ARGAND_RESULT_INVALID_ARGUMENT;
        if (result == ARGAND_RESULT_OK)
            writes[count++] = (ArgandPropertyWrite){.property=property, .value=rule->rule.value};
    }
    if (result == ARGAND_RESULT_OK) result = argand_property_write_batch(tree, writes, count);
    argand_release(&tree->allocator, writes, write_bytes, ARGAND_ALIGNMENT(ArgandPropertyWrite));
    argand_release(&tree->allocator, ancestors, path_bytes, ARGAND_ALIGNMENT(ArgandStyleElement));
    tree->busy = false;
    return result;
}

typedef struct StyleTextDrawing {
    const ArgandTextStyles *styles;
    ArgandByteView source;
} StyleTextDrawing;

static ArgandResult resolve_text(void *context, ArgandClusterView cluster, ArgandTextPaintStyle *style)
{
    const StyleTextDrawing *drawing = context;
    const ArgandTextStyles *styles = drawing->styles;
    ArgandStyleSubject subject = {.path=styles->path, .source=drawing->source,
        .text=cluster.id ? cluster.source : (ArgandByteSpan){0}, .cluster_id=cluster.id,
        .regions=styles->regions, .region_count=styles->region_count};
    const StyleRule *foreground = resolve(styles->sheets, &subject, ARGAND_PROPERTY_FOREGROUND);
    const StyleRule *background = resolve(styles->sheets, &subject, ARGAND_PROPERTY_BACKGROUND);
    if ((foreground && foreground->rule.value.kind != ARGAND_VALUE_RGBA) ||
        (background && background->rule.value.kind != ARGAND_VALUE_RGBA))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (foreground) {
        style->color.foreground = foreground->rule.value.as.rgba;
        style->foreground = NULL;
    }
    if (background) {
        style->color.background = background->rule.value.as.rgba;
        style->background = NULL;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult styled_text(const ArgandSurfaceView *view, ArgandCellPoint position, const ArgandTextLayout *layout,
                             const ArgandTextPaintOptions *options, const ArgandTextStyles *styles,
                             bool mounted, ArgandOwnerToken owner)
{
    if (!layout || !styles) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandByteView source = argand_text_layout_source(layout);
    ArgandResult result = check_sheets(styles->sheets);
    if (result == ARGAND_RESULT_OK) result = check_path(styles->path);
    if (result == ARGAND_RESULT_OK) result = check_regions(styles->regions, styles->region_count, source.count);
    if (result != ARGAND_RESULT_OK) return result;
    StyleTextDrawing drawing = {styles, source};
    return argand_text_paint_resolved(view, position, layout, options, resolve_text, &drawing, mounted, owner);
}

ArgandResult argand_style_text_paint(const ArgandSurfaceView *view, ArgandCellPoint position, const ArgandTextLayout *layout,
                              const ArgandTextPaintOptions *paint, const ArgandTextStyles *styles)
{
    return styled_text(view, position, layout, paint, styles, false, 0);
}

ArgandResult argand_paint_styled_text(ArgandPaintContext *paint, ArgandCellPoint position, const ArgandTextLayout *layout,
                                      const ArgandTextPaintOptions *options, const ArgandTextStyles *styles)
{
    return paint ? styled_text(paint->surface, position, layout, options, styles, true, paint->owner) :
        ARGAND_RESULT_INVALID_ARGUMENT;
}
