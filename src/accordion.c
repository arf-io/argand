#include <argand/accordion.h>
#include <argand/skin.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

/* A title's row: the mark in the second column and the title from the fourth. */
#define TITLE_X 3u

typedef struct Section {
    ArgandText *text;
    uint32_t columns;
    bool open;
} Section;

typedef struct AccordionModel {
    Section *sections;
    size_t count;
    ArgandControlStyle style;
    bool single, fill, ascii;
} AccordionModel;

typedef struct Accordion {
    ArgandAllocator allocator;
    ArgandNodeId node;
    AccordionModel model;
    size_t current;
} Accordion;

ARGAND_DECLARE_ALIGNMENT(Section);
ARGAND_DECLARE_ALIGNMENT(Accordion);

static const ArgandComponentOps accordion_ops;

/* ---- the model ---- */

static void dispose_model(const ArgandAllocator *allocator, AccordionModel model)
{
    if (!model.sections) return;
    for (size_t i = 0; i < model.count; ++i) argand_text_destroy(model.sections[i].text);
    argand_release(allocator,model.sections,model.count*sizeof(Section),ARGAND_ALIGNMENT(Section));
}

static ArgandResult copy_title(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandWidthPolicy width, Section *out)
{
    if (!bytes.count) return ARGAND_RESULT_OK;
    ArgandResult result = argand_text_create(argand_control_allocator(allocator),bytes,&out->text);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandTextLayout *layout;
    result = argand_control_text_layout(allocator,out->text,width,ARGAND_WRAP_NONE,
                                        (ArgandConstraints){.rows={.min=0,.max=1,.bounded=true}},false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    out->columns = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_model(const ArgandAllocator *allocator, const ArgandAccordionOptions *options, AccordionModel *out)
{
    if (!options || (options->count && !options->titles)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t open = 0;
    for (size_t i = 0; i < options->count; ++i) {
        if (options->titles[i].count && !options->titles[i].data) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (options->open && options->open[i]) ++open;
    }
    if (options->single && open > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > INT32_MAX || options->count > SIZE_MAX / sizeof(Section)) return ARGAND_RESULT_OUT_OF_RANGE;
    AccordionModel model = {.count=options->count,.style=style,.single=options->single,.fill=options->fill,.ascii=options->ascii};
    if (model.count) {
        model.sections = argand_allocate(allocator,model.count*sizeof(Section),ARGAND_ALIGNMENT(Section));
        if (!model.sections) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < model.count; ++i) model.sections[i] = (Section){.open=options->open && options->open[i]};
        for (size_t i = 0; i < model.count; ++i) {
            const ArgandResult result = copy_title(allocator,options->titles[i],style.width,&model.sections[i]);
            if (result != ARGAND_RESULT_OK) {
                dispose_model(allocator,model);
                return result;
            }
        }
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

static size_t opened(const AccordionModel *model)
{
    size_t open = 0;
    for (size_t i = 0; i < model->count; ++i) open += model->sections[i].open;
    return open;
}

/* ---- measure and layout ---- */

static ArgandResult measure_accordion(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const Accordion *accordion = value;
    const AccordionModel *model = &accordion->model;
    /* A body is as wide as the node at most and as tall as it likes. */
    const ArgandConstraints body = {.columns={.min=0,.max=bounds.columns.max,.bounded=bounds.columns.bounded}};
    uint64_t columns = 0, rows = model->count;
    for (size_t i = 0; i < model->count; ++i)
        if ((uint64_t)model->sections[i].columns + TITLE_X + 1 > columns) columns = (uint64_t)model->sections[i].columns + TITLE_X + 1;
    ArgandNodeId child = {0};
    for (size_t i = 0;; ++i) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize size;
        result = argand_measure_child(context,child,i < model->count ? body : (ArgandConstraints){0},&size);
        if (result != ARGAND_RESULT_OK) return result;
        if (i >= model->count || !model->sections[i].open) continue;
        if (size.columns > columns) columns = size.columns;
        rows += size.rows;
    }
    if (bounds.columns.bounded) columns = bounds.columns.max;
    if (model->fill && bounds.rows.bounded) rows = bounds.rows.max;
    *out = argand_control_fit((ArgandCellSize){columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns,
                                               rows > UINT32_MAX ? UINT32_MAX : (uint32_t)rows},bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_accordion(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Accordion *accordion = value;
    const AccordionModel *model = &accordion->model;
    /* Every title keeps its row first; the bodies have the rows left. */
    const uint32_t titles = model->count < size.rows ? (uint32_t)model->count : size.rows;
    uint32_t left = size.rows - titles, share = 0, extra = 0;
    const size_t open = opened(model);
    if (model->fill && open) {
        share = (uint32_t)(left / open);
        extra = (uint32_t)(left % open);
    }
    uint32_t y = 0;
    size_t nth = 0;
    ArgandNodeId child = {0};
    for (size_t i = 0;; ++i) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        if (i >= model->count || y >= size.rows) continue;
        ++y;
        if (!model->sections[i].open) continue;
        uint32_t rows;
        if (model->fill) {
            rows = share + (nth++ < extra ? 1 : 0);
        } else {
            ArgandCellSize wanted;
            if ((result = argand_layout_child_size(context,child,&wanted)) != ARGAND_RESULT_OK) return result;
            rows = wanted.rows < left ? wanted.rows : left;
            left -= rows;
        }
        if (!rows) continue;
        result = argand_layout_place(context,child,(ArgandCellRect){{0,(int32_t)y},{size.columns,rows}},0,NULL);
        if (result != ARGAND_RESULT_OK) return result;
        y += rows;
    }
    return ARGAND_RESULT_OK;
}

/* ---- where the titles are ----
 * A title stands on the row after the last row of what came before it: the title before, or that title's body as an
 * arrangement placed it. Paint reads the arrangement being painted; the pointer reads the one last published, which
 * is what the person sees. */

typedef const ArgandPlacement *(*Lookup)(const void *from, ArgandNodeId node);

static const ArgandPlacement *painted(const void *from, ArgandNodeId node)
{
    return argand_paint_placement(from, node);
}

static const ArgandPlacement *shown(const void *from, ArgandNodeId node)
{
    (void)from;
    return argand_tree_placement(node.tree, node);
}

typedef struct Titles {
    const Accordion *accordion;
    const ArgandPlacement *self;
    Lookup lookup;
    const void *from;
    size_t section;
    int64_t row;
    uint32_t slot;
} Titles;

static Titles titles_of(const Accordion *accordion, Lookup lookup, const void *from)
{
    const ArgandTree *tree = accordion->node.tree;
    return (Titles){.accordion=accordion,.self=lookup(from, accordion->node),.lookup=lookup,.from=from,
                    .slot=tree->nodes[accordion->node.slot].first};
}

static void next_title(Titles *t)
{
    const ArgandTree *tree = t->accordion->node.tree;
    int64_t row = t->row + 1;
    if (t->accordion->model.sections[t->section].open && t->slot != ARGAND_NO_SLOT && t->self) {
        const ArgandPlacement *body = t->lookup(t->from, argand_node_ref(tree, t->slot));
        if (body)
            row = (int64_t)body->surface.bounds.origin.y - t->self->surface.bounds.origin.y + body->surface.bounds.size.rows;
    }
    t->row = row;
    ++t->section;
    if (t->slot != ARGAND_NO_SLOT) t->slot = tree->nodes[t->slot].next;
}

/* ---- paint ---- */

static ArgandResult paint_title(const Accordion *accordion, ArgandPaintContext *paint, size_t i, uint32_t y, uint32_t columns)
{
    const AccordionModel *model = &accordion->model;
    const ArgandCellStyle colors = i == accordion->current ? argand_control_colors(accordion->node,model->style,false)
                                                           : model->style.normal;
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,(int32_t)y},{columns,1}},colors.background);
    const ArgandGlyph mark = argand_glyph_text(model->sections[i].open ? (model->ascii ? "v" : "\xe2\x96\xbe")
                                                                       : (model->ascii ? ">" : "\xe2\x96\xb8"));
    if (result == ARGAND_RESULT_OK && columns > 1)
        result = argand_paint_glyph(paint,(ArgandCellPoint){1,(int32_t)y},(ArgandByteView){.data=mark.utf8,.count=mark.length},1,colors);
    const ArgandText *text = model->sections[i].text;
    if (result == ARGAND_RESULT_OK && text && columns > TITLE_X)
        result = argand_control_draw_label(&accordion->allocator,text,model->style.width,paint,TITLE_X,y,columns-TITLE_X,colors);
    return result;
}

static ArgandResult paint_accordion(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Accordion *accordion = value;
    if (!size.rows || !size.columns) return ARGAND_RESULT_OK;
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},accordion->model.style.normal.background);
    for (Titles t = titles_of(accordion, painted, paint);
         result == ARGAND_RESULT_OK && t.section < accordion->model.count && t.row >= 0 && t.row < size.rows; next_title(&t))
        result = paint_title(accordion,paint,t.section,(uint32_t)t.row,size.columns);
    return result;
}

/* Each title, and the body that stands open under it. */
static ArgandResult describe_accordion(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Accordion *accordion = value;
    const size_t count = accordion->model.count;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_GROUP});
    argand_reading_in(context);
    ArgandNodeId body = {0};
    bool bodies = true;
    for (Titles t = titles_of(accordion, shown, NULL); result == ARGAND_RESULT_OK && t.section < count; next_title(&t)) {
        const Section *section = &accordion->model.sections[t.section];
        if (t.row >= 0 && t.row < size.rows)
            result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_SECTION,.name=argand_reading_of(section->text),
                .state=(section->open ? ARGAND_READING_EXPANDED : ARGAND_READING_COLLAPSED) |
                       (t.section == accordion->current ? ARGAND_READING_HIGHLIGHTED : 0),
                .place=t.section+1,.places=count,.bounds={{0,(int32_t)t.row},{size.columns,1}}});
        if (bodies) body = argand_reading_next(context,body);
        bodies = !argand_node_null(body);
        argand_reading_in(context);
        if (bodies && result == ARGAND_RESULT_OK) result = argand_reading_child(context,body);
        argand_reading_out(context);
    }
    return result;
}

/* ---- input ---- */

static void raise_to(ArgandEventReply *reply, ArgandInvalidation level)
{
    if (reply->invalidate < level) reply->invalidate = level;
}

static void set_open(AccordionModel *model, size_t index, bool open)
{
    if (open && model->single)
        for (size_t i = 0; i < model->count; ++i) model->sections[i].open = false;
    model->sections[index].open = open;
}

/* A person's change: the intent is staged before anything changes. */
static ArgandResult toggle(Accordion *accordion, size_t index, ArgandEventContext *context, ArgandEventReply *reply)
{
    const bool open = !accordion->model.sections[index].open;
    unsigned char payload[9];
    for (int i = 0; i < 8; ++i) payload[i] = (unsigned char)((uint64_t)index >> (8*i));
    payload[8] = open;
    const ArgandResult result = argand_event_emit(context,ARGAND_INTENT_ACCORDION,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
    if (result != ARGAND_RESULT_OK) return result;
    set_open(&accordion->model, index, open);
    accordion->current = index;
    raise_to(reply, ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

static ArgandResult key_accordion(Accordion *accordion, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    const size_t count = accordion->model.count;
    /* Only keys to the accordion itself: a key from inside a body stays the body's. */
    if (!count || key->state == ARGAND_KEY_RELEASE || argand_event_phase(context) != ARGAND_EVENT_TARGET || key->modifiers)
        return ARGAND_RESULT_OK;
    const size_t at = accordion->current;
    const bool open = accordion->model.sections[at].open;
    size_t next;
    switch (key->key) {
    case ARGAND_KEY_UP: if (!at) return ARGAND_RESULT_OK; next = at - 1; break;
    case ARGAND_KEY_DOWN: if (at + 1 >= count) return ARGAND_RESULT_OK; next = at + 1; break;
    case ARGAND_KEY_HOME: next = 0; break;
    case ARGAND_KEY_END: next = count - 1; break;
    case ARGAND_KEY_RIGHT: if (open) return ARGAND_RESULT_OK; reply->consume = true; return toggle(accordion, at, context, reply);
    case ARGAND_KEY_LEFT: if (!open) return ARGAND_RESULT_OK; reply->consume = true; return toggle(accordion, at, context, reply);
    case ARGAND_KEY_ENTER: case ' ': reply->consume = true; return toggle(accordion, at, context, reply);
    default: return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    if (next != at) {
        accordion->current = next;
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult press_accordion(Accordion *accordion, ArgandEventContext *context, ArgandEventReply *reply)
{
    /* A press on a title reaches the accordion as its target; one inside a body is the body's. */
    const ArgandPlacement *placement = argand_tree_placement(accordion->node.tree, accordion->node);
    ArgandCellPoint at;
    if (!placement || argand_event_phase(context) != ARGAND_EVENT_TARGET || !argand_event_local_position(context, &at))
        return ARGAND_RESULT_OK;
    const ArgandCellSize size = placement->surface.bounds.size;
    if (at.x < 0 || (uint32_t)at.x >= size.columns) return ARGAND_RESULT_OK;
    for (Titles t = titles_of(accordion, shown, NULL); t.section < accordion->model.count && t.row < size.rows; next_title(&t)) {
        if (t.row != at.y) continue;
        reply->consume = true;
        const ArgandTree *tree = accordion->node.tree;
        const bool focus = tree->nodes[accordion->node.slot].options.focusable &&
                           !argand_node_same(argand_tree_focus(tree), accordion->node);
        const ArgandResult result = toggle(accordion, t.section, context, reply);
        if (result == ARGAND_RESULT_OK && focus) reply->focus = true;
        return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event_accordion(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Accordion *accordion = value;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_accordion(accordion, context, &event->data.key, reply);
    case ARGAND_EVENT_POINTER_DOWN:
        return press_accordion(accordion, context, reply);
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        if (argand_event_phase(context) == ARGAND_EVENT_TARGET) raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_accordion(void *value)
{
    Accordion *accordion = value;
    const ArgandAllocator allocator = accordion->allocator;
    dispose_model(&allocator,accordion->model);
    argand_release(&allocator,accordion,sizeof(*accordion),ARGAND_ALIGNMENT(Accordion));
}

static const ArgandComponentOps accordion_ops = {.measure=measure_accordion,.layout=arrange_accordion,.update=NULL,
                                                 .paint=paint_accordion,.event=event_accordion,.dispose=dispose_accordion};

/* Allocations made outside callbacks are marked busy, as the other stock parts do. */
static ArgandResult new_model(ArgandTree *tree, const ArgandAllocator *allocator, const ArgandAccordionOptions *options,
                              AccordionModel *out)
{
    tree->busy = true;
    const ArgandResult result = copy_model(allocator,options,out);
    tree->busy = false;
    return result;
}

ArgandResult argand_accordion_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                    const ArgandAccordionOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    AccordionModel model;
    if ((result = new_model(tree,&tree->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Accordion *accordion = argand_allocate(&tree->allocator,sizeof(*accordion),ARGAND_ALIGNMENT(Accordion));
    if (!accordion) dispose_model(&tree->allocator,model);
    tree->busy = false;
    if (!accordion) return ARGAND_RESULT_ALLOCATION_FAILED;
    *accordion = (Accordion){.allocator=tree->allocator,.model=model};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&accordion_ops,accordion,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_accordion(accordion);
        tree->busy = false;
        return result;
    }
    accordion->node = node;
    argand_tree_describes(tree,node,describe_accordion);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_accordion(const ArgandTree *tree, ArgandNodeId node, Accordion **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&accordion_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_accordion_configure(ArgandTree *tree, ArgandNodeId node, const ArgandAccordionOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Accordion *accordion;
    ArgandResult result = get_accordion(tree,node,&accordion);
    if (result != ARGAND_RESULT_OK) return result;
    AccordionModel model;
    if ((result = new_model(tree,&accordion->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    dispose_model(&accordion->allocator,accordion->model);
    tree->busy = false;
    accordion->model = model;
    if (accordion->current >= model.count) accordion->current = model.count ? model.count - 1 : 0;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_accordion_set(ArgandTree *tree, ArgandNodeId node, size_t index, bool open)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Accordion *accordion;
    const ArgandResult result = get_accordion(tree,node,&accordion);
    if (result != ARGAND_RESULT_OK) return result;
    if (index >= accordion->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    set_open(&accordion->model, index, open);
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_accordion_is_open(const ArgandTree *tree, ArgandNodeId node, size_t index, bool *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Accordion *accordion;
    const ArgandResult result = get_accordion(tree,node,&accordion);
    if (result != ARGAND_RESULT_OK) return result;
    if (index >= accordion->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = accordion->model.sections[index].open;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_accordion_get(const ArgandTree *tree, ArgandNodeId node, ArgandAccordionState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Accordion *accordion;
    const ArgandResult result = get_accordion(tree,node,&accordion);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandAccordionState){.current=accordion->current,.opened=opened(&accordion->model)};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_accordion_toggled_decode(ArgandIntentView intent, ArgandAccordionToggled *out)
{
    if (!out || intent.kind != ARGAND_INTENT_ACCORDION || intent.payload.count != 9 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t index = 0;
    for (int i = 7; i >= 0; --i) index = index << 8 | bytes[i];
    if (index > SIZE_MAX || bytes[8] > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandAccordionToggled){.index=(size_t)index,.open=bytes[8] != 0};
    return ARGAND_RESULT_OK;
}
