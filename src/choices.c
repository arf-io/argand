#include "controls_internal.h"
#include "property_internal.h"
#include "reading_internal.h"

typedef struct ChoiceEntry {
    ArgandText *text;
    bool disabled;
} ChoiceEntry;

typedef struct ChoiceModel {
    ChoiceEntry *entries;
    size_t count, selected;
    uint32_t visible_rows, width;
    ArgandChoiceKind kind;
    ArgandControlStyle style;
} ChoiceModel;

typedef struct Choice {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ChoiceModel model;
    ArgandControlPress press;
    uint64_t revision, pressed_revision;
    bool expanded;
} Choice;

typedef struct ChoicePaint {
    ArgandAllocator allocator;
    size_t first, count;
    uint64_t revision;
    bool header;
} ChoicePaint;

ARGAND_DECLARE_ALIGNMENT(ChoiceEntry);
ARGAND_DECLARE_ALIGNMENT(Choice);
ARGAND_DECLARE_ALIGNMENT(ChoicePaint);

static void dispose_model(const ArgandAllocator *allocator, ChoiceModel model)
{
    if (!model.entries) return;
    for (size_t i = 0; i < model.count; ++i) argand_text_destroy(model.entries[i].text);
    argand_release(allocator,model.entries,model.count * sizeof(*model.entries),ARGAND_ALIGNMENT(ChoiceEntry));
}

static uint32_t wider(uint32_t a, uint32_t b)
{
    return a > b ? a : b;
}

/* Columns reserved before a row label, so that selecting or disabling an
 * entry never moves its text. */
static uint32_t row_columns(const ArgandControlMarks *marks, bool radio)
{
    const uint32_t state = radio ?
        wider(argand_mark_columns(&marks->radio_off),argand_mark_columns(&marks->radio_on)) :
        wider(argand_mark_columns(&marks->list_off),argand_mark_columns(&marks->list_on));
    return wider(state,argand_mark_columns(&marks->choice_disabled));
}

static uint32_t header_columns(const ArgandControlMarks *marks)
{
    return wider(argand_mark_columns(&marks->select_closed),argand_mark_columns(&marks->select_open));
}

static ArgandResult copy_model(const ArgandAllocator *allocator, const ArgandChoiceOptions *options, ChoiceModel *out)
{
    if (!options || options->kind < ARGAND_CHOICE_LIST || options->kind > ARGAND_CHOICE_SELECT ||
        (options->count && !options->entries)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > SIZE_MAX / sizeof(ChoiceEntry) || options->count > INT32_MAX)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (options->selected != ARGAND_CHOICE_NONE) {
        if (options->selected >= options->count) return ARGAND_RESULT_OUT_OF_RANGE;
        if (options->entries[options->selected].disabled) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const ArgandControlMarks *marks = argand_control_marks(&style);
    const uint32_t chrome = wider(row_columns(marks,options->kind == ARGAND_CHOICE_RADIO),
                                  options->kind == ARGAND_CHOICE_SELECT ? header_columns(marks) : 0);
    ChoiceModel model = {.count=options->count,.selected=options->selected,.visible_rows=options->visible_rows,
                         .kind=options->kind,.style=style,.width=chrome};
    if (model.count) {
        model.entries = argand_allocate(allocator,model.count * sizeof(*model.entries),ARGAND_ALIGNMENT(ChoiceEntry));
        if (!model.entries) return ARGAND_RESULT_ALLOCATION_FAILED;
        for (size_t i = 0; i < model.count; ++i) model.entries[i] = (ChoiceEntry){0};
    }
    for (size_t i = 0; i < model.count; ++i) {
        ChoiceEntry *entry = &model.entries[i];
        entry->disabled = options->entries[i].disabled;
        ArgandResult result = argand_text_create(argand_control_allocator(allocator),options->entries[i].label,&entry->text);
        if (result == ARGAND_RESULT_OK) {
            ArgandTextLayout *layout;
            result = argand_control_text_layout(allocator,entry->text,style.width,ARGAND_WRAP_NONE,
                                                (ArgandConstraints){.rows={.min=0,.max=1,.bounded=true}},false,&layout);
            if (result == ARGAND_RESULT_OK) {
                const uint32_t label = argand_text_layout_size(layout).columns;
                const uint32_t width = label > UINT32_MAX - chrome ? UINT32_MAX : label + chrome;
                if (width > model.width) model.width = width;
                argand_text_layout_destroy(layout);
            }
        }
        if (result != ARGAND_RESULT_OK) {
            dispose_model(allocator,model);
            return result;
        }
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

static uint32_t choice_rows(const Choice *choice)
{
    return choice->model.visible_rows && choice->model.visible_rows < choice->model.count ?
        choice->model.visible_rows : (uint32_t)choice->model.count;
}

static ArgandResult measure_choice(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                   ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Choice *choice = value;
    uint32_t rows = choice_rows(choice);
    if (choice->model.kind == ARGAND_CHOICE_SELECT) rows = choice->expanded ? rows + 1 : 1;
    *out = argand_control_fit((ArgandCellSize){choice->model.width,rows},bounds);
    return ARGAND_RESULT_OK;
}

static void dispose_choice_paint(void *value)
{
    ChoicePaint *snapshot = value;
    const ArgandAllocator allocator = snapshot->allocator;
    argand_release(&allocator,snapshot,sizeof(*snapshot),ARGAND_ALIGNMENT(ChoicePaint));
}

static ArgandResult paint_row(const Choice *choice, ArgandPaintContext *paint, ArgandCellSize size, uint32_t row,
                              size_t index, bool header)
{
    const ChoiceModel *model = &choice->model;
    const ChoiceEntry *entry = index == ARGAND_CHOICE_NONE ? NULL : &model->entries[index];
    const bool selected = index != ARGAND_CHOICE_NONE && model->selected == index;
    const ArgandCellStyle colors = entry && entry->disabled ? model->style.normal :
        argand_control_colors(choice->node,model->style,selected && !header);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,(int32_t)row},{size.columns,1}},colors.background);
    const ArgandControlMarks *marks = argand_control_marks(&model->style);
    const bool radio = model->kind == ARGAND_CHOICE_RADIO;
    const ArgandMark *marker = header ? (choice->expanded ? &marks->select_open : &marks->select_closed) :
        entry->disabled ? &marks->choice_disabled :
        radio ? (selected ? &marks->radio_on : &marks->radio_off) :
        (selected ? &marks->list_on : &marks->list_off);
    const uint32_t prefix = header ? header_columns(marks) : row_columns(marks,radio);
    if (result == ARGAND_RESULT_OK) result = argand_mark_paint(paint,marker,0,row,size.columns,colors);
    if (result != ARGAND_RESULT_OK || !entry || size.columns <= prefix) return result;
    return argand_control_draw_label(&choice->allocator,entry->text,model->style.width,paint,
                                     prefix,row,size.columns-prefix,colors);
}

static ArgandResult paint_choice(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const Choice *choice = value;
    const ChoiceModel *model = &choice->model;
    const bool header = model->kind == ARGAND_CHOICE_SELECT;
    size_t count = header && !choice->expanded ? 0 : choice_rows(choice);
    if (count > size.rows - header) count = size.rows - header;
    size_t first = 0;
    if (count && model->selected != ARGAND_CHOICE_NONE && model->selected >= count)
        first = model->selected - count + 1;
    ChoicePaint *snapshot = argand_allocate(&choice->allocator,sizeof(*snapshot),ARGAND_ALIGNMENT(ChoicePaint));
    if (!snapshot) return ARGAND_RESULT_ALLOCATION_FAILED;
    *snapshot = (ChoicePaint){choice->allocator,first,count,choice->revision,header};
    argand_component_attach_paint_data(paint,snapshot,dispose_choice_paint);
    const ArgandCellRect clip = argand_paint_clip(paint);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},model->style.normal.background);
    if (!clip.size.columns || !clip.size.rows) return result;
    const uint32_t top = (uint32_t)clip.origin.y;
    const uint32_t bottom = top + clip.size.rows;
    if (result == ARGAND_RESULT_OK && header && !top)
        result = paint_row(choice,paint,size,0,model->selected,true);
    for (size_t row = top < header ? header : top;
         result == ARGAND_RESULT_OK && row < bottom && row - header < count; ++row)
        result = paint_row(choice,paint,size,(uint32_t)row,first+row-header,false);
    return result;
}

static size_t walk_choice(const ChoiceModel *model, size_t from, bool backwards)
{
    size_t i = from == ARGAND_CHOICE_NONE ? (backwards ? model->count : 0) : (backwards ? from : from + 1);
    if (backwards) {
        while (i) if (!model->entries[--i].disabled) return i;
    } else {
        for (; i < model->count; ++i) if (!model->entries[i].disabled) return i;
    }
    return ARGAND_CHOICE_NONE;
}

static void expand_choice(Choice *choice, bool expanded, ArgandEventReply *reply)
{
    if (choice->expanded != expanded) {
        choice->expanded = expanded;
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    }
}

static ArgandResult choose(Choice *choice, size_t index, ArgandEventContext *context, ArgandEventReply *reply)
{
    if (index == ARGAND_CHOICE_NONE || choice->model.entries[index].disabled || index == choice->model.selected)
        return ARGAND_RESULT_OK;
    const ArgandResult result = argand_control_emit(context,ARGAND_CONTROL_CHOICE_CHANGED,index);
    if (result == ARGAND_RESULT_OK) {
        choice->model.selected = index;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    return result;
}

/* Whether there are entries out of view. */
static bool scrolls(const Choice *choice)
{
    const ArgandPlacement *placement = argand_tree_placement(choice->node.tree,choice->node);
    const ChoicePaint *snapshot = placement ? placement->paint_data : NULL;
    return snapshot && snapshot->count && snapshot->count < choice->model.count;
}

static ArgandResult event_choice(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    Choice *choice = value;
    const ChoiceModel *model = &choice->model;
    const bool select = model->kind == ARGAND_CHOICE_SELECT;
    const bool click = argand_control_press(choice->node,&choice->press,event,reply);
    if (reply->capture == ARGAND_CAPTURE_TAKE) {
        choice->pressed_revision = choice->revision;
        if (scrolls(choice)) reply->yield = ARGAND_PRESS_YIELDS;
    }
    if (event->kind == ARGAND_EVENT_FOCUS_LOSS) expand_choice(choice,false,reply);
    if (click) {
        const ArgandPlacement *placement = argand_tree_placement(choice->node.tree,choice->node);
        const ChoicePaint *snapshot = placement ? placement->paint_data : NULL;
        ArgandCellPoint cell;
        if (!snapshot || snapshot->revision != choice->revision || choice->pressed_revision != choice->revision ||
            !argand_event_local_position(context,&cell) || cell.y < 0) return ARGAND_RESULT_OK;
        if (!cell.y && snapshot->header) {
            expand_choice(choice,!choice->expanded,reply);
            return ARGAND_RESULT_OK;
        }
        const size_t row = (size_t)cell.y - snapshot->header;
        if (row >= snapshot->count || model->entries[snapshot->first + row].disabled) return ARGAND_RESULT_OK;
        const ArgandResult result = choose(choice,snapshot->first+row,context,reply);
        if (result == ARGAND_RESULT_OK && select) expand_choice(choice,false,reply);
        return result;
    }

    const uint32_t key = argand_control_key(event,true);
    if (select && (argand_control_key(event,false) == ARGAND_KEY_ENTER || argand_control_key(event,false) == ' ')) {
        reply->consume = true;
        expand_choice(choice,!choice->expanded,reply);
        return ARGAND_RESULT_OK;
    }
    if (select && key == ARGAND_KEY_ESCAPE && choice->expanded) {
        reply->consume = true;
        expand_choice(choice,false,reply);
        return ARGAND_RESULT_OK;
    }
    const int32_t wheel = event->kind == ARGAND_EVENT_WHEEL ? event->data.wheel.dy : 0;
    const bool backwards = key == ARGAND_KEY_UP || key == ARGAND_KEY_LEFT || key == ARGAND_KEY_END || wheel < 0;
    if (!backwards && key != ARGAND_KEY_DOWN && key != ARGAND_KEY_RIGHT && key != ARGAND_KEY_HOME && wheel <= 0)
        return ARGAND_RESULT_OK;
    reply->consume = true;
    size_t to = walk_choice(model,key == ARGAND_KEY_HOME || key == ARGAND_KEY_END ? ARGAND_CHOICE_NONE : model->selected,backwards);
    /* A finger takes an entry with every row it goes. */
    if (wheel && event->data.wheel.cells)
        for (uint32_t left = (wheel < 0 ? 0u - (uint32_t)wheel : (uint32_t)wheel) - 1; left && to != ARGAND_CHOICE_NONE; --left) {
            const size_t next = walk_choice(model,to,backwards);
            if (next == to || next == ARGAND_CHOICE_NONE) break;
            to = next;
        }
    return choose(choice,to,context,reply);
}

static void dispose_choice(void *value)
{
    Choice *choice = value;
    const ArgandAllocator allocator = choice->allocator;
    dispose_model(&allocator,choice->model);
    argand_release(&allocator,choice,sizeof(*choice),ARGAND_ALIGNMENT(Choice));
}

static ArgandResult describe_choice(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    static const ArgandRole roles[] = {[ARGAND_CHOICE_LIST]=ARGAND_ROLE_LIST,[ARGAND_CHOICE_RADIO]=ARGAND_ROLE_RADIO_GROUP,
                                       [ARGAND_CHOICE_SELECT]=ARGAND_ROLE_SELECT};
    const Choice *choice = value;
    const ChoiceModel *model = &choice->model;
    ReadingPart whole = {.role=roles[model->kind]};
    if (model->kind == ARGAND_CHOICE_SELECT) {
        whole.state = choice->expanded ? ARGAND_READING_EXPANDED : ARGAND_READING_COLLAPSED;
        if (model->selected != ARGAND_CHOICE_NONE) whole.value = argand_reading_of(model->entries[model->selected].text);
    }
    ArgandResult result = argand_reading_say(context,&whole);
    argand_reading_in(context);
    /* The rows of the last paint, as a press finds them. */
    const ChoicePaint *shown = argand_reading_paint_data(context);
    if (!shown || shown->revision != choice->revision) return result;
    for (size_t row = 0; row < shown->count && result == ARGAND_RESULT_OK; ++row) {
        const size_t i = shown->first + row;
        const ChoiceEntry *entry = &model->entries[i];
        const bool radio = model->kind == ARGAND_CHOICE_RADIO;
        result = argand_reading_say(context,&(ReadingPart){
            .role=radio ? ARGAND_ROLE_RADIO : ARGAND_ROLE_LIST_ITEM,
            .state=(i != model->selected ? 0 : radio ? ARGAND_READING_CHECKED : ARGAND_READING_SELECTED) |
                   (entry->disabled ? ARGAND_READING_DISABLED : 0),
            .name=argand_reading_of(entry->text),.place=i+1,.places=model->count,
            .bounds={{0,(int32_t)row+shown->header},{assigned.columns,1}}});
    }
    return result;
}

static const ArgandComponentOps choice_ops = {.measure=measure_choice,.layout=argand_control_leaf,.update=NULL,.paint=paint_choice,.event=event_choice,.dispose=dispose_choice};

static ArgandResult validate_selection(const Choice *choice, size_t selected)
{
    if (selected == ARGAND_CHOICE_NONE) return ARGAND_RESULT_OK;
    if (selected >= choice->model.count) return ARGAND_RESULT_OUT_OF_RANGE;
    return choice->model.entries[selected].disabled ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

static ArgandResult read_choice_selected(const void *value, ArgandValue *out)
{
    const Choice *choice = value;
    const size_t selected = choice->model.selected;
    *out = (ArgandValue){.kind = ARGAND_VALUE_U64,
        .as.u64 = selected == ARGAND_CHOICE_NONE ? UINT64_MAX : (uint64_t)selected};
    return ARGAND_RESULT_OK;
}

static ArgandResult prepare_choice_selected(const void *value, ArgandValue index, void **prepared)
{
    (void)prepared;
    if (index.as.u64 == UINT64_MAX) return ARGAND_RESULT_OK;
    if (index.as.u64 >= SIZE_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    return validate_selection(value, (size_t)index.as.u64);
}

static void finish_choice_selected(void *value, ArgandValue index, void *prepared, bool commit)
{
    (void)prepared;
    Choice *choice = value;
    if (commit) choice->model.selected = index.as.u64 == UINT64_MAX ?
        ARGAND_CHOICE_NONE : (size_t)index.as.u64;
}

static const ArgandPropertyDescriptor choice_property = {
    .id = ARGAND_PROPERTY_SELECTED, .kind = ARGAND_VALUE_U64, .invalidation = ARGAND_INVALIDATE_PAINT,
    .read = read_choice_selected, .prepare = prepare_choice_selected, .finish = finish_choice_selected
};

ArgandResult argand_choice_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandChoiceOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ChoiceModel model;
    result = copy_model(&tree->allocator,options,&model);
    Choice *choice = NULL;
    if (result == ARGAND_RESULT_OK) {
        choice = argand_allocate(&tree->allocator,sizeof(*choice),ARGAND_ALIGNMENT(Choice));
        if (!choice) {
            dispose_model(&tree->allocator,model);
            result = ARGAND_RESULT_ALLOCATION_FAILED;
        }
    }
    tree->busy = false;
    if (result != ARGAND_RESULT_OK) return result;
    *choice = (Choice){.allocator=tree->allocator,.model=model};
    result = argand_tree_mount(tree,parent,&choice_ops,choice,mount,&choice->node);
    if (result == ARGAND_RESULT_OK) {
        tree->nodes[choice->node.slot].closed = true;
        argand_tree_describes(tree,choice->node,describe_choice);
        argand_property_stock_table(tree, choice->node, &choice_property, 1);
        *out = choice->node;
    } else {
        tree->busy = true;
        dispose_choice(choice);
        tree->busy = false;
    }
    return result;
}

static bool same_model(const ChoiceModel *model, const ArgandChoiceOptions *options)
{
    if (!options || options->kind != model->kind || options->count != model->count || (options->count && !options->entries) ||
        options->selected != model->selected || options->visible_rows != model->visible_rows) return false;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_same(&style,&model->style)) return false;
    for (size_t i = 0; i < model->count; ++i)
        if (options->entries[i].disabled != model->entries[i].disabled ||
            !argand_bytes_same(options->entries[i].label,argand_text_bytes(model->entries[i].text))) return false;
    return true;
}

ArgandResult argand_choice_configure(ArgandTree *tree, ArgandNodeId node, const ArgandChoiceOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    ArgandResult result = argand_control_lookup(tree,node,&choice_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    Choice *choice = state;
    /* An open select closes, so that one is configured again. */
    if (!choice->expanded && same_model(&choice->model,options)) return ARGAND_RESULT_OK;
    if (choice->revision == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    ChoiceModel next;
    tree->busy = true;
    result = copy_model(&choice->allocator,options,&next);
    if (result == ARGAND_RESULT_OK) {
        dispose_model(&choice->allocator,choice->model);
        choice->model = next;
        choice->expanded = false;
        ++choice->revision;
        argand_tree_dirty_stock(tree,node.slot,ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_choice_get(const ArgandTree *tree, ArgandNodeId node, ArgandChoiceState *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&choice_ops,&state);
    if (result == ARGAND_RESULT_OK) {
        const Choice *choice = state;
        *out = (ArgandChoiceState){.selected=choice->model.selected,.expanded=choice->expanded};
    }
    return result;
}

ArgandResult argand_choice_set(ArgandTree *tree, ArgandNodeId node, size_t selected)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&choice_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    Choice *choice = state;
    const ArgandResult valid = validate_selection(choice, selected);
    if (valid != ARGAND_RESULT_OK) return valid;
    if (choice->model.selected != selected) {
        choice->model.selected = selected;
        argand_tree_dirty_stock(tree,node.slot,ARGAND_INVALIDATE_PAINT);
    }
    return ARGAND_RESULT_OK;
}
