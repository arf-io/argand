#include "widgets_internal.h"
#include "glass_internal.h"
#include "skin_internal.h"
#include <argand/focus.h>
#include <argand/widgets.h>

#include "heap_internal.h"
#include "links_internal.h"
#include "property_internal.h"
#include "text_layout_internal.h"
#include "reading_internal.h"

#include <string.h>

typedef union WidgetStyle {
    ArgandLabelStyle label;
    ArgandPanelOptions panel;
    ArgandGlassPanelOptions glass;      /* Begins with its panel, so that all of a panel's code reads it as one. */
    ArgandRuleOptions rule;
} WidgetStyle;

/* What a label or a panel's title says, where it leads and how its letters look. */
typedef struct Words { ArgandByteView text, link; uint32_t letters; bool keys; } Words;

typedef struct WidgetState {
    ArgandAllocator allocator;
    WidgetStyle style;
    ArgandText *text;
    ArgandByteView link;    /* Owned. */
    uint8_t letters;        /* ARGAND_LETTERS_ bits of the label or the title. */
    bool keys;              /* The label is a line of key hints. */
    ArgandClipMask mask;
    ArgandGlyph *glyphs;    /* Owned copy of a rule's pattern glyphs. */
    size_t glyph_count;
} WidgetState;

ARGAND_DECLARE_ALIGNMENT(WidgetState);
ARGAND_DECLARE_ALIGNMENT(ArgandGlyph);
ARGAND_DECLARE_ALIGNMENT(ArgandRowSpan);

static const ArgandAllocator *text_allocator(const WidgetState *state)
{
    return state->allocator.allocate ? &state->allocator : NULL;
}

static uint32_t limit_extent(uint32_t value, ArgandExtentRange range)
{
    if (value < range.min) return range.min;
    return range.bounded && value > range.max ? range.max : value;
}

static ArgandCellSize fit_size(ArgandCellSize size, ArgandConstraints bounds)
{
    return (ArgandCellSize){limit_extent(size.columns, bounds.columns),
                            limit_extent(size.rows, bounds.rows)};
}

static uint32_t add_extent(uint32_t a, uint32_t b)
{
    return a > UINT32_MAX - b ? UINT32_MAX : a + b;
}

static uint32_t subtract_extent(uint32_t extent, uint32_t inset)
{
    return extent > inset ? extent - inset : 0;
}

static ArgandExtentRange text_extent(ArgandExtentRange range)
{
    if (range.min > INT32_MAX) range.min = INT32_MAX;
    if (range.bounded && range.max > INT32_MAX) range.max = INT32_MAX;
    return range;
}

static ArgandTextLayoutOptions layout_options(ArgandLabelStyle style, ArgandConstraints bounds)
{
    bounds.columns = text_extent(bounds.columns);
    bounds.rows = text_extent(bounds.rows);
    return (ArgandTextLayoutOptions){.width=style.width,.bounds=bounds,.wrap=style.wrap,.align=style.align,.base_direction=style.direction,
                                .tab_stop=style.tab_stop,.ellipsis=style.ellipsis};
}

static ArgandResult text_layout(const WidgetState *state, ArgandLabelStyle style,
                                ArgandConstraints bounds, ArgandTextLayout **out)
{
    const ArgandTextLayoutOptions options = layout_options(style, bounds);
    return argand_text_layout_create_borrowed(text_allocator(state), argand_text_bytes(state->text),
                                              &options, out);
}

static ArgandResult measure_text(const WidgetState *state, ArgandLabelStyle style,
                                 ArgandConstraints bounds, ArgandCellSize *out)
{
    ArgandTextLayout *layout;
    ArgandResult result = text_layout(state, style, bounds, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    *out = fit_size(argand_text_layout_size(layout), bounds);
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

/* The cells of one hint, a stop for each row it is on. */
static ArgandResult stop_hint(ArgandPaintContext *paint, ArgandCellPoint origin, const ArgandTextLayout *layout, const ArgandKeyHint *hint)
{
    ArgandCellRect part = {0};
    const size_t count = argand_text_layout_cluster_count(layout);
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i <= count && result == ARGAND_RESULT_OK; ++i) {
        ArgandClusterView at = {0};
        if (i < count) result = argand_text_layout_cluster(layout,i,&at);
        if (result != ARGAND_RESULT_OK) break;
        if (i < count && (at.source.begin == at.source.end || at.source.begin < hint->begin || at.source.begin >= hint->end)) continue;
        if (part.size.columns && (i == count || at.position.y != part.origin.y)) {
            const ArgandCellRect bounds = {{origin.x + part.origin.x,origin.y + part.origin.y},part.size};
            result = argand_paint_stop(paint,&(ArgandFocusStop){.bounds=bounds,.id=argand_key_hint_stop(hint,bounds).id,.data=(int32_t)hint->key,.kind=ARGAND_STOP_KEY});
            part.size.columns = 0;
        }
        if (i == count) break;
        if (!part.size.columns) part = (ArgandCellRect){at.position,{at.columns,1}};
        else {
            const int32_t right = part.origin.x + (int32_t)part.size.columns, end = at.position.x + (int32_t)at.columns;
            if (at.position.x < part.origin.x) part.origin.x = at.position.x;
            part.size.columns = (uint32_t)((end > right ? end : right) - part.origin.x);
        }
    }
    return result;
}

static ArgandResult stop_hints(const WidgetState *state, ArgandPaintContext *paint, ArgandCellPoint origin, const ArgandTextLayout *layout)
{
    const ArgandByteView text = argand_text_layout_source(layout);
    size_t count = 0;
    ArgandResult result = argand_key_hints(text,NULL,0,&count);
    /* The label itself is nothing to go to with Tab, also when it names no key, or none that has room. */
    if (result == ARGAND_RESULT_OK) result = argand_paint_stop(paint,&(ArgandFocusStop){.kind=ARGAND_STOP_COVER});
    if (result != ARGAND_RESULT_OK || !count) return result;
    const size_t all = count;
    ArgandKeyHint *hints = count <= SIZE_MAX / sizeof(*hints) ? argand_heap_alloc(&state->allocator,count * sizeof(*hints)) : NULL;
    if (!hints) return ARGAND_RESULT_ALLOCATION_FAILED;
    result = argand_key_hints(text,hints,all,&count);
    for (size_t i = 0; i < all && result == ARGAND_RESULT_OK; ++i) result = stop_hint(paint,origin,layout,&hints[i]);
    argand_heap_free(&state->allocator,hints);
    return result;
}

static ArgandResult paint_text(const WidgetState *state, ArgandPaintContext *paint, ArgandLabelStyle style,
                               ArgandCellPoint origin, ArgandCellSize area)
{
    if (!state->text || !area.columns || !area.rows) return ARGAND_RESULT_OK;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    const ArgandConstraints bounds = {.columns={.min=area.columns,.max=area.columns,.bounded=true},.rows={.min=0,.max=area.rows,.bounded=true}};
    ArgandTextLayout *layout;
    ArgandResult result = text_layout(state, style, bounds, &layout);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandTextPaintOptions options = {.base={.color=style.color,.link=state->link,.letters=state->letters}};
    result = argand_component_paint_text(paint, origin, layout, &options);
    if (result == ARGAND_RESULT_OK && state->keys) result = stop_hints(state, paint, origin, layout);
    argand_text_layout_destroy(layout);
    return result;
}

static ArgandResult measure_label(const void *value, ArgandMeasureContext *context,
                                  ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const WidgetState *state = value;
    return measure_text(state, state->style.label, bounds, out);
}

static ArgandResult arrange_leaf(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    (void)assigned;
    return argand_layout_child_count(context) ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult paint_label(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const WidgetState *state = value;
    return paint_text(state, paint, state->style.label, (ArgandCellPoint){0}, assigned);
}

static ArgandBoxInsets panel_insets(const ArgandPanelOptions *panel)
{
    ArgandBoxInsets insets = panel->padding;
    if (panel->framed)
        insets = (ArgandBoxInsets){.left=add_extent(insets.left,1),.top=add_extent(insets.top,1),
                                   .right=add_extent(insets.right,1),.bottom=add_extent(insets.bottom,1)};
    return insets;
}

static ArgandExtentRange inner_range(ArgandExtentRange outer, uint32_t inset)
{
    return (ArgandExtentRange){.min = 0, .max = subtract_extent(outer.max,inset), .bounded = outer.bounded};
}

static ArgandLabelStyle title_style(const ArgandPanelOptions *panel)
{
    ArgandLabelStyle style = panel->title.style;
    style.wrap = ARGAND_WRAP_NONE;
    return style;
}

static uint32_t title_inset(const ArgandPanelOptions *panel)
{
    return panel->title_inset ? panel->title_inset : 1;
}

static ArgandResult measure_panel(const void *value, ArgandMeasureContext *context,
                                  ArgandConstraints bounds, ArgandCellSize *out)
{
    const WidgetState *state = value;
    const ArgandPanelOptions *panel = &state->style.panel;
    const size_t count = argand_measure_child_count(context);
    if (count > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandBoxInsets insets = panel_insets(panel);
    const uint32_t horizontal = add_extent(insets.left,insets.right);
    const uint32_t vertical = add_extent(insets.top,insets.bottom);
    ArgandCellSize content = {0};
    if (count) {
        ArgandNodeId child;
        ArgandResult result = argand_measure_child_at(context, 0, &child);
        if (result != ARGAND_RESULT_OK) return result;
        const ArgandConstraints inner = {.columns=inner_range(bounds.columns,horizontal),
                                         .rows=inner_range(bounds.rows,vertical)};
        result = argand_measure_child(context, child, inner, &content);
        if (result != ARGAND_RESULT_OK) return result;
    }
    ArgandCellSize desired = {add_extent(content.columns,horizontal),add_extent(content.rows,vertical)};
    if (state->text) {
        ArgandCellSize title;
        const uint32_t margin = add_extent(title_inset(panel),1);
        const ArgandConstraints strip = {.columns=inner_range(bounds.columns,margin),.rows={.min=0,.max=1,.bounded=true}};
        const ArgandResult result = measure_text(state, title_style(panel), strip, &title);
        if (result != ARGAND_RESULT_OK) return result;
        const uint32_t title_width = add_extent(title.columns,margin);
        if (title_width > desired.columns) desired.columns = title_width;
    }
    *out = fit_size(desired, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_panel(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const WidgetState *state = value;
    const ArgandPanelOptions *panel = &state->style.panel;
    if (!argand_layout_child_count(context)) return ARGAND_RESULT_OK;
    const ArgandBoxInsets insets = panel_insets(panel);
    const ArgandCellSize inner = {subtract_extent(assigned.columns,add_extent(insets.left,insets.right)),
                                  subtract_extent(assigned.rows,add_extent(insets.top,insets.bottom))};
    if (!inner.columns || !inner.rows) return ARGAND_RESULT_OK;
    if (insets.left > INT32_MAX || insets.top > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandNodeId child;
    const ArgandResult result = argand_layout_child_at(context, 0, &child);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect body = {{(int32_t)insets.left,(int32_t)insets.top},inner};
    return argand_layout_place(context, child, body, 0, panel->body_mask);
}

typedef enum Stroke { HORIZONTAL, VERTICAL, TOP_LEFT, TOP_RIGHT, BOTTOM_LEFT, BOTTOM_RIGHT } Stroke;

static const char *stock_stroke(Stroke stroke, bool ascii)
{
    static const char *const unicode[] = {"─","│","┌","┐","└","┘"};
    static const char *const plain[] = {"-","|","+","+","+","+"};
    return ascii ? plain[stroke] : unicode[stroke];
}

static ArgandResult paint_stroke(ArgandPaintContext *paint, int32_t x, int32_t y, Stroke stroke,
                                 const ArgandPanelOptions *panel)
{
    const ArgandBorderGlyphs *set = &panel->glyphs;
    const ArgandGlyph *const glyphs[] = {&set->horizontal,&set->vertical,&set->top_left,&set->top_right,
                                         &set->bottom_left,&set->bottom_right};
    return argand_paint_glyph(paint, (ArgandCellPoint){x,y},
                              argand_glyph_view(glyphs[stroke],stock_stroke(stroke,panel->ascii)), 1, panel->border);
}

static int64_t clip_end(int32_t start, uint32_t extent)
{
    const int64_t end = (int64_t)start + extent;
    const int64_t limit = (int64_t)INT32_MAX + 1;
    return end < limit ? end : limit;
}

static ArgandResult paint_border(const ArgandPanelOptions *panel, ArgandPaintContext *paint,
                                 ArgandCellSize assigned)
{
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    const int64_t left = clip.origin.x, right = clip_end(clip.origin.x,clip.size.columns);
    const int64_t bottom = clip_end(clip.origin.y,clip.size.rows);
    const int64_t far_x = (int64_t)assigned.columns - 1, far_y = (int64_t)assigned.rows - 1;
    for (int64_t y = clip.origin.y; y < bottom; ++y) {
        if (y == 0 || y == far_y) {
            for (int64_t x = left; x < right; ++x) {
                Stroke stroke = HORIZONTAL;
                if (x == 0) stroke = y == 0 ? TOP_LEFT : BOTTOM_LEFT;
                else if (x == far_x) stroke = y == 0 ? TOP_RIGHT : BOTTOM_RIGHT;
                const ArgandResult result = paint_stroke(paint,(int32_t)x,(int32_t)y,stroke,panel);
                if (result != ARGAND_RESULT_OK) return result;
            }
            continue;
        }
        if (left == 0) {
            const ArgandResult result = paint_stroke(paint,0,(int32_t)y,VERTICAL,panel);
            if (result != ARGAND_RESULT_OK) return result;
        }
        if (far_x > 0 && far_x >= left && far_x < right) {
            const ArgandResult result = paint_stroke(paint,(int32_t)far_x,(int32_t)y,VERTICAL,panel);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_panel(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const WidgetState *state = value;
    const ArgandPanelOptions *panel = &state->style.panel;
    ArgandResult result = argand_paint_fill(paint, (ArgandCellRect){{0,0},assigned}, panel->fill);
    if (result == ARGAND_RESULT_OK && panel->background.shade)
        result = argand_paint_shade(paint, (ArgandCellRect){{0,0},assigned}, panel->background.shade,
                                    panel->background.context);
    if (result != ARGAND_RESULT_OK || !panel->framed) return result;
    result = paint_border(panel, paint, assigned);
    const uint32_t inset = title_inset(panel);
    if (result != ARGAND_RESULT_OK || assigned.columns <= inset + 1) return result;
    const ArgandCellSize strip = {assigned.columns - inset - 1, assigned.rows ? 1 : 0};
    return paint_text(state, paint, title_style(panel), (ArgandCellPoint){(int32_t)inset,0}, strip);
}

static ArgandResult paint_glass_panel(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const WidgetState *state = value;
    const ArgandResult result = argand_paint_glass(paint, (ArgandCellRect){{0,0},assigned}, &state->style.glass.glass);
    return result == ARGAND_RESULT_OK ? paint_panel(value, paint, assigned) : result;
}

static ArgandResult measure_rule(const void *value, ArgandMeasureContext *context,
                                 ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = fit_size((ArgandCellSize){1,1}, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_rule(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)assigned;
    const ArgandRuleOptions rule = ((const WidgetState *)value)->style.rule;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    if (rule.vertical && clip.origin.x != 0) return ARGAND_RESULT_OK;
    if (!rule.vertical && clip.origin.y != 0) return ARGAND_RESULT_OK;
    const int32_t start = rule.vertical ? clip.origin.y : clip.origin.x;
    const uint32_t length = rule.vertical ? clip.size.rows : clip.size.columns;
    const int64_t end = clip_end(start,length);
    const char *stock = stock_stroke(rule.vertical ? VERTICAL : HORIZONTAL,rule.ascii);
    for (int64_t i = start; i < end; ++i) {
        const ArgandByteView glyph = argand_glyph_pattern_at(&rule.pattern,i,argand_paint_time(paint),
                                                             argand_paint_motion(paint),stock);
        const ArgandResult result = argand_paint_glyph(paint,
            (ArgandCellPoint){rule.vertical ? 0 : (int32_t)i,rule.vertical ? (int32_t)i : 0},glyph,1,rule.color);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

/* A travelling pattern repaints at each step. A static rule never wakes. */
static ArgandResult update_rule(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    const ArgandGlyphPattern *pattern = &((const WidgetState *)value)->style.rule.pattern;
    if (!pattern->count || !pattern->step_us || info.motion != ARGAND_MOTION_FULL) return ARGAND_RESULT_OK;
    const ArgandTimeUs until_next = pattern->step_us - info.now % pattern->step_us;
    if (until_next <= UINT64_MAX - info.now) reply->next = (ArgandDeadline){.scheduled=true,.at=info.now + until_next};
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static void dispose_widget(void *value)
{
    WidgetState *state = value;
    const ArgandAllocator allocator = state->allocator;
    argand_heap_free(&state->allocator,(void *)(uintptr_t)state->link.data);
    argand_text_destroy(state->text);
    argand_release(&allocator,(void *)state->mask.spans,state->mask.count * sizeof(ArgandRowSpan),
                   ARGAND_ALIGNMENT(ArgandRowSpan));
    if (state->glyphs) argand_release(&allocator,state->glyphs,state->glyph_count * sizeof(*state->glyphs),ARGAND_ALIGNMENT(ArgandGlyph));
    argand_release(&allocator,state,sizeof(*state),ARGAND_ALIGNMENT(WidgetState));
}

static ArgandResult describe_label(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const WidgetState *state = value;
    if (state->link.count)
        return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_LINK,.name=argand_reading_of(state->text),.value=state->link});
    return argand_reading_words(context,ARGAND_ROLE_TEXT,0,state->text);
}

/* A panel with a title, and what is in it. One without is a frame around others. */
static ArgandResult describe_panel(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    (void)assigned;
    const WidgetState *state = value;
    if (!state->text) return ARGAND_RESULT_OK;
    const ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_GROUP,.name=argand_reading_of(state->text),
                                                                          .value=state->link});
    argand_reading_in(context);
    return result;
}

static const ArgandComponentOps label_ops = {
    .measure=measure_label,.layout=arrange_leaf,.update=NULL,.paint=paint_label,.event=NULL,.dispose=dispose_widget
};
const ArgandComponentOps argand_panel_ops = {
    .measure=measure_panel,.layout=arrange_panel,.update=NULL,.paint=paint_panel,.event=NULL,.dispose=dispose_widget
};
static const ArgandComponentOps glass_panel_ops = {
    .measure=measure_panel,.layout=arrange_panel,.update=NULL,.paint=paint_glass_panel,.event=NULL,.dispose=dispose_widget
};
static const ArgandComponentOps rule_ops = {
    .measure=measure_rule,.layout=arrange_leaf,.update=update_rule,.paint=paint_rule,.event=NULL,.dispose=dispose_widget
};

static bool panel_like(const ArgandComponentOps *ops) { return ops == &argand_panel_ops || ops == &glass_panel_ops; }

static ArgandResult copy_widget(const ArgandAllocator *allocator, const ArgandComponentOps *ops,
                                WidgetStyle style, Words words, WidgetState **out)
{
    const ArgandClipMask *mask = NULL;
    if (panel_like(ops)) {
        words = (Words){style.panel.title.text,style.panel.title.link,style.panel.title.letters,false};
        mask = style.panel.body_mask;
        style.panel.title.text = style.panel.title.link = (ArgandByteView){0};
        style.panel.body_mask = NULL;
    }
    if (mask && mask->count && !mask->spans) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (mask && mask->count > SIZE_MAX / sizeof(ArgandRowSpan)) return ARGAND_RESULT_OUT_OF_RANGE;
    WidgetState *state = argand_allocate(allocator,sizeof(*state),ARGAND_ALIGNMENT(WidgetState));
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    *state = (WidgetState){.allocator=*allocator,.style=style,.letters=(uint8_t)words.letters,.keys=words.keys};
    if (mask) {
        state->style.panel.body_mask = &state->mask;
        if (mask->count) {
            const size_t bytes = mask->count * sizeof(ArgandRowSpan);
            ArgandRowSpan *copy = argand_allocate(allocator,bytes,ARGAND_ALIGNMENT(ArgandRowSpan));
            if (!copy) {
                dispose_widget(state);
                return ARGAND_RESULT_ALLOCATION_FAILED;
            }
            memcpy(copy,mask->spans,bytes);
            state->mask = (ArgandClipMask){.spans=copy,.count=mask->count};
        }
    }
    if (ops == &rule_ops && style.rule.pattern.count) {
        const size_t count = style.rule.pattern.count;
        ArgandGlyph *copy = count <= SIZE_MAX / sizeof(*copy) ?
            argand_allocate(allocator,count * sizeof(*copy),ARGAND_ALIGNMENT(ArgandGlyph)) : NULL;
        if (!copy) {
            dispose_widget(state);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(copy,style.rule.pattern.glyphs,count * sizeof(*copy));
        state->glyphs = copy;
        state->glyph_count = count;
        state->style.rule.pattern.glyphs = copy;
    }
    if (words.link.count) {
        char *copy = argand_heap_alloc(allocator,words.link.count);
        if (!copy) {
            dispose_widget(state);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(copy,words.link.data,words.link.count);
        state->link = (ArgandByteView){copy,words.link.count};
    }
    if (words.text.count) {
        const ArgandResult result = argand_text_create(text_allocator(state),words.text,&state->text);
        if (result != ARGAND_RESULT_OK) {
            dispose_widget(state);
            return result;
        }
    }
    *out = state;
    return ARGAND_RESULT_OK;
}

/* A rule's glyphs follow its ticks; a panel's shade is the application's. */
static bool closed_widget(const ArgandComponentOps *ops, const WidgetStyle *style)
{
    return ops == &label_ops || ops == &rule_ops || (panel_like(ops) && !style->panel.background.shade);
}

static ArgandResult mount_widget(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                 const ArgandComponentOps *ops, WidgetStyle style,
                                 Words words, ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (argand_node_null(parent)) {
        if (tree->root != ARGAND_NO_SLOT) return ARGAND_RESULT_INVALID_ARGUMENT;
    } else {
        const ArgandResult result = argand_node_validate(tree,parent);
        if (result != ARGAND_RESULT_OK) return result;
    }
    tree->busy = true;
    WidgetState *state;
    ArgandResult result = copy_widget(&tree->allocator,ops,style,words,&state);
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_tree_mount(tree,parent,ops,state,options,out);
    if (result != ARGAND_RESULT_OK) dispose_widget(state);
    else {
        tree->nodes[out->slot].closed = closed_widget(ops,&style);
        argand_tree_describes(tree,*out,ops == &label_ops ? describe_label : panel_like(ops) ? describe_panel : argand_reading_holder);
    }
    return result;
}

static bool same_bytes(ArgandByteView a, ArgandByteView b)
{
    return a.count == b.count && (!a.count || !memcmp(a.data,b.data,a.count));
}

static bool same_label(const WidgetState *now, const ArgandLabelStyle *style, Words words)
{
    const ArgandLabelStyle *a = &now->style.label;
    const ArgandByteView held = now->text ? argand_text_bytes(now->text) : (ArgandByteView){0};
    return a->width.ambiguous == style->width.ambiguous && a->width.emoji == style->width.emoji && a->wrap == style->wrap &&
        a->align == style->align && a->direction == style->direction && a->tab_stop == style->tab_stop &&
        a->ellipsis == style->ellipsis && !memcmp(&a->color,&style->color,sizeof(a->color)) &&
        same_bytes(held,words.text) && same_bytes(now->link,words.link) && now->letters == words.letters && now->keys == words.keys;
}

static ArgandResult set_widget(ArgandTree *tree, ArgandNodeId node, const ArgandComponentOps *ops,
                               WidgetStyle style, Words words)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree,node);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandNode *mount = &tree->nodes[node.slot];
    if (mount->ops.measure != ops->measure || mount->ops.paint != ops->paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (ops == &label_ops && same_label(mount->state,&style.label,words)) return ARGAND_RESULT_OK;
    tree->busy = true;
    WidgetState *state;
    result = copy_widget(&tree->allocator,ops,style,words,&state);
    if (result == ARGAND_RESULT_OK) {
        WidgetState *old = mount->state;
        mount->state = state;
        mount->closed = closed_widget(ops,&style);
        mount->updated = false; /* A new pattern step reschedules on the next tick. */
        argand_tree_dirty_stock(tree,node.slot,ARGAND_INVALIDATE_LAYOUT);
        dispose_widget(old);
    }
    tree->busy = false;
    return result;
}

static bool valid_label(const ArgandLabelOptions *label)
{
    if (!label || (label->text.count && !label->text.data) || (label->link.count && !argand_link_valid(label->link)) ||
        (label->letters & ~(uint32_t)ARGAND_LETTERS_ALL)) return false;
    const ArgandTextLayoutOptions options = layout_options(label->style,(ArgandConstraints){0});
    return argand_text_layout_options_valid(&options);
}

static bool valid_panel(const ArgandPanelOptions *panel)
{
    return panel && argand_border_glyphs_valid(&panel->glyphs) && panel->title_inset <= INT32_MAX &&
           !panel->title.keys &&
           (!panel->title.text.count || (panel->framed && valid_label(&panel->title)));
}

ArgandResult argand_panel_state_create(const ArgandAllocator *allocator, const ArgandPanelOptions *options, void **out)
{
    if (!valid_panel(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    WidgetState *panel;
    const ArgandResult result = copy_widget(allocator,&argand_panel_ops,(WidgetStyle){.panel=*options},
                                            (Words){0},&panel);
    if (result == ARGAND_RESULT_OK) *out = panel;
    return result;
}

ArgandByteView argand_panel_state_title(const void *panel)
{
    return argand_reading_of(((const WidgetState *)panel)->text);
}

static ArgandResult read_label_text(const void *value, ArgandValue *out)
{
    const WidgetState *state = value;
    *out = (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = argand_text_bytes(state->text)};
    return ARGAND_RESULT_OK;
}

static ArgandResult prepare_label_text(const void *value, ArgandValue text, void **prepared)
{
    const WidgetState *state = value;
    ArgandText *copy;
    const ArgandResult result = argand_text_create(text_allocator(state), text.as.text, &copy);
    if (result == ARGAND_RESULT_OK) *prepared = copy;
    return result;
}

static void finish_label_text(void *value, ArgandValue text, void *prepared, bool commit)
{
    (void)text;
    WidgetState *state = value;
    if (commit) {
        argand_text_destroy(state->text);
        state->text = prepared;
    } else argand_text_destroy(prepared);
}

static ArgandResult read_label_foreground(const void *value, ArgandValue *out)
{
    const WidgetState *state = value;
    *out = (ArgandValue){.kind = ARGAND_VALUE_RGBA, .as.rgba = state->style.label.color.foreground};
    return ARGAND_RESULT_OK;
}

static ArgandResult read_label_background(const void *value, ArgandValue *out)
{
    const WidgetState *state = value;
    *out = (ArgandValue){.kind = ARGAND_VALUE_RGBA, .as.rgba = state->style.label.color.background};
    return ARGAND_RESULT_OK;
}

static void finish_label_foreground(void *value, ArgandValue color, void *prepared, bool commit)
{
    (void)prepared;
    WidgetState *state = value;
    if (commit) state->style.label.color.foreground = color.as.rgba;
}

static void finish_label_background(void *value, ArgandValue color, void *prepared, bool commit)
{
    (void)prepared;
    WidgetState *state = value;
    if (commit) state->style.label.color.background = color.as.rgba;
}

static const ArgandPropertyDescriptor label_properties[] = {
    {.id = ARGAND_PROPERTY_TEXT, .kind = ARGAND_VALUE_TEXT, .invalidation = ARGAND_INVALIDATE_LAYOUT, .read = read_label_text,
     .prepare = prepare_label_text, .finish = finish_label_text},
    {.id = ARGAND_PROPERTY_FOREGROUND, .kind = ARGAND_VALUE_RGBA, .invalidation = ARGAND_INVALIDATE_PAINT, .read = read_label_foreground,
     .prepare = NULL, .finish = finish_label_foreground},
    {.id = ARGAND_PROPERTY_BACKGROUND, .kind = ARGAND_VALUE_RGBA, .invalidation = ARGAND_INVALIDATE_PAINT, .read = read_label_background,
     .prepare = NULL, .finish = finish_label_background}
};

ArgandResult argand_label_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                const ArgandLabelOptions *label, ArgandNodeId *out)
{
    if (!valid_label(label)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = mount_widget(tree,parent,options,&label_ops,
                                             (WidgetStyle){.label=label->style},(Words){label->text,label->link,label->letters,label->keys},out);
    if (result == ARGAND_RESULT_OK)
        argand_property_stock_table(tree, *out, label_properties,
                                    sizeof(label_properties) / sizeof(*label_properties));
    return result;
}

ArgandResult argand_label_set(ArgandTree *tree, ArgandNodeId node, const ArgandLabelOptions *label)
{
    if (!valid_label(label)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return set_widget(tree,node,&label_ops,(WidgetStyle){.label=label->style},(Words){label->text,label->link,label->letters,label->keys});
}

ArgandResult argand_panel_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                const ArgandPanelOptions *panel, ArgandNodeId *out)
{
    if (!valid_panel(panel)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return mount_widget(tree,parent,options,&argand_panel_ops,(WidgetStyle){.panel=*panel},(Words){0},out);
}

ArgandResult argand_panel_set(ArgandTree *tree, ArgandNodeId node, const ArgandPanelOptions *panel)
{
    if (!valid_panel(panel)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return set_widget(tree,node,&argand_panel_ops,(WidgetStyle){.panel=*panel},(Words){0});
}

ArgandResult argand_glass_panel_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                                      const ArgandGlassPanelOptions *panel, ArgandNodeId *out)
{
    if (!panel || !valid_panel(&panel->panel) || !argand_glass_valid(&panel->glass)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return mount_widget(tree,parent,options,&glass_panel_ops,(WidgetStyle){.glass=*panel},(Words){0},out);
}

ArgandResult argand_glass_panel_set(ArgandTree *tree, ArgandNodeId node, const ArgandGlassPanelOptions *panel)
{
    if (!panel || !valid_panel(&panel->panel) || !argand_glass_valid(&panel->glass)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return set_widget(tree,node,&glass_panel_ops,(WidgetStyle){.glass=*panel},(Words){0});
}

ArgandResult argand_rule_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions options,
                               ArgandRuleOptions rule, ArgandNodeId *out)
{
    if (!argand_glyph_pattern_valid(&rule.pattern)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return mount_widget(tree,parent,options,&rule_ops,(WidgetStyle){.rule=rule},(Words){0},out);
}

ArgandResult argand_rule_set(ArgandTree *tree, ArgandNodeId node, ArgandRuleOptions rule)
{
    if (!argand_glyph_pattern_valid(&rule.pattern)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return set_widget(tree,node,&rule_ops,(WidgetStyle){.rule=rule},(Words){0});
}
