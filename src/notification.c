#include <argand/notification.h>

#include "controls_internal.h"
#include "surface_internal.h"
#include "reading_internal.h"

typedef struct NoticeAction { ArgandText *label; uint64_t id; bool disabled; } NoticeAction;
typedef struct NoticeContent {
    ArgandText *title, *message, *dismiss_label;
    NoticeAction *actions;            /* action_count of them, from the allocator. */
    size_t action_count;
    uint64_t id;
    ArgandTimeUs expires;
    uint32_t columns, message_rows;
    ArgandControlStyle style;
    bool dismissible, dismiss_on_action;
} NoticeContent;

typedef struct Notice {
    ArgandAllocator allocator;
    ArgandNodeId mount;
    NoticeContent *content;
    ArgandNotificationStatus status;
    uint64_t revision, selected;
    ArgandControlPress press;
    size_t held;
    bool enabled;
} Notice;
typedef struct NoticePaint { ArgandAllocator allocator; uint64_t revision; } NoticePaint;

ARGAND_DECLARE_ALIGNMENT(NoticeContent);
ARGAND_DECLARE_ALIGNMENT(NoticeAction);
ARGAND_DECLARE_ALIGNMENT(Notice);
ARGAND_DECLARE_ALIGNMENT(NoticePaint);

#define NO_ACTION SIZE_MAX

ArgandNotificationOptions argand_notification_options_default(void)
{
    return (ArgandNotificationOptions){.columns=32,.message_rows=2,.style=argand_control_style_default(),
                                    .dismissible=true,.dismiss_label={"Dismiss",7}};
}

static void release_content(const ArgandAllocator *allocator, NoticeContent *content)
{
    if (!content) return;
    argand_text_destroy(content->title);
    argand_text_destroy(content->message);
    argand_text_destroy(content->dismiss_label);
    for (size_t i = 0; content->actions && i < content->action_count; ++i) argand_text_destroy(content->actions[i].label);
    if (content->actions)
        argand_release(allocator,content->actions,content->action_count*sizeof(*content->actions),ARGAND_ALIGNMENT(NoticeAction));
    argand_release(allocator,content,sizeof(*content),ARGAND_ALIGNMENT(NoticeContent));
}

static ArgandResult copy_text(const ArgandAllocator *allocator, ArgandByteView value, ArgandText **out)
{
    return value.count ? argand_text_create(argand_control_allocator(allocator),value,out) : ARGAND_RESULT_OK;
}

static ArgandResult make_content(const ArgandAllocator *allocator, const ArgandNotificationOptions *options, NoticeContent **out)
{
    if (!options || !options->id || !argand_control_style_valid(options->style) ||
        (options->action_count && !options->actions)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->action_count > (options->max_actions ? options->max_actions : ARGAND_NOTIFICATION_MAX_ACTIONS) ||
        options->action_count > SIZE_MAX / sizeof(NoticeAction) || options->message_rows > INT32_MAX ||
        options->columns > INT32_MAX)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if ((options->message.count && !options->message_rows) ||
        (options->dismissible && !options->dismiss_label.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < options->action_count; ++i) {
        const ArgandNotificationAction action = options->actions[i];
        if (!action.id || !action.label.count) return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j)
            if (options->actions[j].id == action.id) return ARGAND_RESULT_INVALID_ARGUMENT;
    }

    NoticeContent *content = argand_allocate(allocator,sizeof(*content),ARGAND_ALIGNMENT(NoticeContent));
    if (!content) return ARGAND_RESULT_ALLOCATION_FAILED;
    *content = (NoticeContent){
        .action_count=options->action_count,.id=options->id,.expires=options->expires_at,
        .columns=options->columns,.message_rows=options->message.count ? options->message_rows : 0,
        .style=options->style,.dismissible=options->dismissible,.dismiss_on_action=options->dismiss_on_action
    };
    if (content->action_count) {
        content->actions = argand_allocate(allocator,content->action_count*sizeof(*content->actions),ARGAND_ALIGNMENT(NoticeAction));
        if (!content->actions) {
            argand_release(allocator,content,sizeof(*content),ARGAND_ALIGNMENT(NoticeContent));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        for (size_t i = 0; i < content->action_count; ++i) content->actions[i] = (NoticeAction){0};
    }
    ArgandResult result = copy_text(allocator,options->title,&content->title);
    if (result == ARGAND_RESULT_OK) result = copy_text(allocator,options->message,&content->message);
    if (result == ARGAND_RESULT_OK && options->dismissible)
        result = copy_text(allocator,options->dismiss_label,&content->dismiss_label);
    for (size_t i = 0; result == ARGAND_RESULT_OK && i < content->action_count; ++i) {
        const ArgandNotificationAction action = options->actions[i];
        content->actions[i] = (NoticeAction){NULL,action.id,action.disabled};
        result = copy_text(allocator,action.label,&content->actions[i].label);
    }
    if (result == ARGAND_RESULT_OK) *out = content;
    else release_content(allocator,content);
    return result;
}

static void dispose_notice(void *value)
{
    Notice *notice = value;
    const ArgandAllocator allocator = notice->allocator;
    release_content(&allocator,notice->content);
    argand_release(&allocator,notice,sizeof(*notice),ARGAND_ALIGNMENT(Notice));
}

static uint32_t action_start(const NoticeContent *content)
{
    return (content->title != NULL) + content->message_rows;
}

static size_t actions_shown(const NoticeContent *content)
{
    return content->action_count + content->dismissible;
}

static bool active(const Notice *notice) { return notice->status == ARGAND_NOTIFICATION_ACTIVE; }

static ArgandResult measure_notice(const void *value, ArgandMeasureContext *context,
                                ArgandConstraints bounds, ArgandCellSize *out)
{
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Notice *notice = value;
    const NoticeContent *content = notice->content;
    const ArgandCellSize desired = active(notice) ?
        (ArgandCellSize){content->columns,action_start(content)+(uint32_t)actions_shown(content)} : (ArgandCellSize){0};
    *out = argand_control_fit(desired,bounds);
    return ARGAND_RESULT_OK;
}

static void state_changed(Notice *notice, ArgandNotificationStatus status)
{
    ArgandTree *tree = (ArgandTree *)notice->mount.tree;
    ArgandNode *node = &tree->nodes[notice->mount.slot];
    notice->status = status;
    notice->press = (ArgandControlPress){0};
    notice->held = NO_ACTION;
    node->options.enabled = active(notice) && notice->enabled;
    node->deadline = (ArgandDeadline){.scheduled=active(notice) && notice->content->expires != 0,.at=notice->content->expires};
}

static bool expires_now(const Notice *notice, ArgandTimeUs now)
{
    return active(notice) && notice->content->expires && now >= notice->content->expires;
}

static ArgandResult update_notice(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Notice *notice = value;
    if (expires_now(notice,info.now)) {
        state_changed(notice,ARGAND_NOTIFICATION_EXPIRED);
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    } else if (active(notice) && notice->content->expires)
        reply->next = (ArgandDeadline){.scheduled=true,.at=notice->content->expires};
    return ARGAND_RESULT_OK;
}

static void dispose_notice_paint(void *value)
{
    NoticePaint *paint = value;
    const ArgandAllocator allocator = paint->allocator;
    argand_release(&allocator,paint,sizeof(*paint),ARGAND_ALIGNMENT(NoticePaint));
}

static ArgandResult paint_message(const Notice *notice, ArgandPaintContext *paint, uint32_t x,
                                  uint32_t columns, uint32_t rows, ArgandCellStyle colors)
{
    const NoticeContent *content = notice->content;
    if (!content->message || !columns || !rows) return ARGAND_RESULT_OK;
    const uint32_t y = content->title != NULL;
    if (rows <= y) return ARGAND_RESULT_OK;
    const uint32_t available = rows-y < content->message_rows ? rows-y : content->message_rows;
    const ArgandConstraints bounds = {.columns={.min=0,.max=columns,.bounded=true},.rows={.min=0,.max=available,.bounded=true}};
    ArgandTextLayout *layout;
    ArgandResult result = argand_control_text_layout(&notice->allocator,content->message,content->style.width,
                                              ARGAND_WRAP_WORD,bounds,false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandTextPaintOptions style = {.base={.color=colors}};
    result = argand_component_paint_text(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},layout,&style);
    argand_text_layout_destroy(layout);
    return result;
}

static ArgandResult paint_actions(const Notice *notice, ArgandPaintContext *paint, ArgandCellSize size,
                                  uint32_t x, uint32_t columns, ArgandCellStyle colors)
{
    const NoticeContent *content = notice->content;
    const uint32_t start = action_start(content);
    if (!columns) return ARGAND_RESULT_OK;
    for (size_t i = 0; i < actions_shown(content) && start+i < size.rows; ++i) {
        const uint32_t row = start+(uint32_t)i;
        if (i == content->action_count) {
            const ArgandResult result = argand_control_draw_label(&notice->allocator,content->dismiss_label,
                                                                  content->style.width,paint,x,row,columns,colors);
            if (result != ARGAND_RESULT_OK) return result;
            continue;
        }
        const NoticeAction *action = &content->actions[i];
        ArgandCellStyle style = colors;
        if (action->disabled)
            style.foreground = (ArgandRgba){style.foreground.red/2,style.foreground.green/2,
                                            style.foreground.blue/2,style.foreground.alpha};
        else if (action->id == notice->selected ||
                 (notice->held == i && argand_control_pressed(notice->mount,notice->press))) {
            style = content->style.engaged;
            const ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,(int32_t)row},{size.columns,1}},style.background);
            if (result != ARGAND_RESULT_OK) return result;
        }
        const ArgandResult result = argand_control_draw_label(&notice->allocator,action->label,content->style.width,
                                                              paint,x,row,columns,style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_notice(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Notice *notice = value;
    if (!active(notice) || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandCellRect clip = argand_paint_clip(paint);
    if (!clip.size.columns || !clip.size.rows) return ARGAND_RESULT_OK;
    NoticePaint *published = argand_allocate(&notice->allocator,sizeof(*published),ARGAND_ALIGNMENT(NoticePaint));
    if (!published) return ARGAND_RESULT_ALLOCATION_FAILED;
    *published = (NoticePaint){notice->allocator,notice->revision};
    argand_component_attach_paint_data(paint,published,dispose_notice_paint);
    const NoticeContent *content = notice->content;
    const ArgandCellStyle colors = argand_control_colors(notice->mount,content->style,false);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},colors.background);
    if (result != ARGAND_RESULT_OK) return result;
    const uint32_t x = size.columns > 2 ? 1 : 0;
    const uint32_t columns = size.columns - 2*x;
    result = argand_control_draw_label(&notice->allocator,content->title,content->style.width,paint,x,0,columns,colors);
    if (result != ARGAND_RESULT_OK) return result;
    result = paint_message(notice,paint,x,columns,size.rows,colors);
    if (result != ARGAND_RESULT_OK) return result;
    return paint_actions(notice,paint,size,x,columns,colors);
}

static size_t pointer_action(const Notice *notice, ArgandEventContext *context, const ArgandEvent *event)
{
    ArgandCellPoint local;
    if (!argand_control_pointer_inside(notice->mount,&event->data.pointer) ||
        !argand_event_local_position(context,&local) || local.y < (int32_t)action_start(notice->content))
        return NO_ACTION;
    const size_t i = (size_t)local.y - action_start(notice->content);
    if (i >= actions_shown(notice->content)) return NO_ACTION;
    return i == notice->content->action_count || !notice->content->actions[i].disabled ? i : NO_ACTION;
}

static bool row_visible(const ArgandPlacement *place, uint32_t local)
{
    const ArgandCellRect clip = place->surface.clip;
    if (local >= place->surface.bounds.size.rows) return false;
    const int64_t y = (int64_t)place->surface.bounds.origin.y + local;
    if (y < clip.origin.y || y >= (int64_t)clip.origin.y+clip.size.rows) return false;
    const int64_t end = (int64_t)clip.origin.x+clip.size.columns;
    for (int64_t x = clip.origin.x; x < end; ++x)
        if (argand_surface_contains_frame(&place->surface,(ArgandCellPoint){(int32_t)x,(int32_t)y})) return true;
    return false;
}

/* An action a key can reach: enabled, on a row that shows. */
static bool shown_action(const NoticeContent *content, const ArgandPlacement *place, size_t i)
{
    return !content->actions[i].disabled && row_visible(place,action_start(content)+(uint32_t)i);
}

static size_t key_action(const Notice *notice, const ArgandPlacement *place, bool reverse, bool advance)
{
    const NoticeContent *content = notice->content;
    size_t count = 0, selected = NO_ACTION;
    for (size_t i = 0; i < content->action_count; ++i) {
        if (!shown_action(content,place,i)) continue;
        if (content->actions[i].id == notice->selected) selected = count;
        ++count;
    }
    if (!count) return NO_ACTION;
    /* Which of the shown actions, counting from zero, then its index among all of them. */
    size_t want = selected == NO_ACTION ? (reverse ? count-1 : 0) : !advance ? selected
                : reverse ? (selected+count-1)%count : (selected+1)%count;
    for (size_t i = 0; i < content->action_count; ++i)
        if (shown_action(content,place,i) && !want--) return i;
    return NO_ACTION;
}

static ArgandResult activate(Notice *notice, ArgandEventContext *context, size_t action, ArgandEventReply *reply)
{
    const NoticeContent *content = notice->content;
    const bool dismiss = action == content->action_count;
    const uint64_t id = dismiss ? 0 : content->actions[action].id;
    const ArgandIntentField fields[] = {
        {.id=1,.value={.kind=ARGAND_VALUE_U64,.as.u64=dismiss ? ARGAND_NOTIFICATION_DISMISSED_EVENT : ARGAND_NOTIFICATION_PERFORMED}},
        {.id=2,.value={.kind=ARGAND_VALUE_U64,.as.u64=content->id}},
        {.id=3,.value={.kind=ARGAND_VALUE_U64,.as.u64=id}}
    };
    const ArgandResult result = argand_event_emit_fields(context,ARGAND_INTENT_NOTIFICATION,fields,3);
    if (result != ARGAND_RESULT_OK) return result;
    if (dismiss || content->dismiss_on_action) {
        state_changed(notice,ARGAND_NOTIFICATION_DISMISSED);
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
    } else {
        notice->selected = id;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
    }
    reply->consume = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult event_notice(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Notice *notice = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET || !active(notice)) return ARGAND_RESULT_OK;
    if (expires_now(notice,event->at)) {
        state_changed(notice,ARGAND_NOTIFICATION_EXPIRED);
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    }
    const ArgandPlacement *place = argand_tree_placement(notice->mount.tree,notice->mount);
    const NoticePaint *published = place ? place->paint_data : NULL;
    if (!published || published->revision != notice->revision) return ARGAND_RESULT_OK;

    const uint32_t key = argand_control_key(event,false);
    if (key == ARGAND_KEY_ESCAPE && notice->content->dismissible)
        return activate(notice,context,notice->content->action_count,reply);
    if (key == ARGAND_KEY_UP || key == ARGAND_KEY_DOWN) {
        const size_t index = key_action(notice,place,key == ARGAND_KEY_UP,true);
        if (index != NO_ACTION) {
            notice->selected = notice->content->actions[index].id;
            reply->consume = true;
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
        }
        return ARGAND_RESULT_OK;
    }
    if (key == ARGAND_KEY_ENTER || key == ' ') {
        const size_t index = key_action(notice,place,false,false);
        return index == NO_ACTION ? ARGAND_RESULT_OK : activate(notice,context,index,reply);
    }
    size_t target = NO_ACTION;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_UP)
        target = pointer_action(notice,context,event);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && target == NO_ACTION) return ARGAND_RESULT_OK;
    const bool released = argand_control_press(notice->mount,&notice->press,event,reply);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && reply->capture == ARGAND_CAPTURE_TAKE) notice->held = target;
    if (released && target != NO_ACTION && target == notice->held)
        return activate(notice,context,target,reply);
    return ARGAND_RESULT_OK;
}

static ArgandResult describe_notice(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Notice *notice = value;
    const NoticeContent *content = notice->content;
    if (!active(notice)) return ARGAND_RESULT_OK;
    const bool titled = content->title != NULL;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_ALERT,
        .name=argand_reading_of(titled ? content->title : content->message),.value=argand_reading_of(titled ? content->message : NULL)});
    argand_reading_in(context);
    const uint32_t start = action_start(content);
    for (size_t i = 0; i < actions_shown(content) && start + i < size.rows && result == ARGAND_RESULT_OK; ++i) {
        const NoticeAction *action = i < content->action_count ? &content->actions[i] : NULL;
        result = argand_reading_say(context,&(ReadingPart){
            .role=ARGAND_ROLE_BUTTON,.name=argand_reading_of(action ? action->label : content->dismiss_label),
            .state=!action ? 0 : action->disabled ? ARGAND_READING_DISABLED : action->id == notice->selected ? ARGAND_READING_HIGHLIGHTED : 0,
            .bounds={{0,(int32_t)(start+i)},{size.columns,1}}});
    }
    return result;
}

static const ArgandComponentOps notice_ops = {
    .measure=measure_notice,.layout=argand_control_leaf,.update=update_notice,.paint=paint_notice,.event=event_notice,.dispose=dispose_notice
};

ArgandResult argand_notification_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandNotificationOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Notice *notice = argand_allocate(&tree->allocator,sizeof(*notice),ARGAND_ALIGNMENT(Notice));
    if (notice) {
        *notice = (Notice){.allocator=tree->allocator,.revision=1,.enabled=mount.enabled,.held=NO_ACTION};
        result = make_content(&tree->allocator,options,&notice->content);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,parent,&notice_ops,notice,mount,out);
    if (result == ARGAND_RESULT_OK) {
        notice->mount = *out;
        argand_tree_describes(tree,*out,describe_notice);
        state_changed(notice,expires_now(notice,tree->watermark) ? ARGAND_NOTIFICATION_EXPIRED : ARGAND_NOTIFICATION_ACTIVE);
    } else if (notice) {
        tree->busy = true;
        dispose_notice(notice);
        tree->busy = false;
    }
    return result;
}

static ArgandResult lookup(const ArgandTree *tree, ArgandNodeId node, Notice **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&notice_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_notification_set(ArgandTree *tree, ArgandNodeId node, const ArgandNotificationOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Notice *notice;
    ArgandResult result = lookup(tree,node,&notice);
    if (result != ARGAND_RESULT_OK) return result;
    if (notice->revision == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    tree->busy = true;
    NoticeContent *next;
    result = make_content(&tree->allocator,options,&next);
    if (result == ARGAND_RESULT_OK) {
        release_content(&notice->allocator,notice->content);
        notice->content = next;
        ++notice->revision;
        notice->selected = 0;
        const bool expired = next->expires && tree->watermark >= next->expires;
        state_changed(notice,expired ? ARGAND_NOTIFICATION_EXPIRED : ARGAND_NOTIFICATION_ACTIVE);
        argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    }
    tree->busy = false;
    return result;
}

ArgandResult argand_notification_get(const ArgandTree *tree, ArgandNodeId node, ArgandNotificationState *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Notice *notice;
    const ArgandResult result = lookup(tree,node,&notice);
    if (result == ARGAND_RESULT_OK)
        *out = (ArgandNotificationState){.id=notice->content->id,.selected_action=notice->selected,.expires_at=notice->content->expires,
                                    .status=notice->status};
    return result;
}

ArgandResult argand_notification_dismiss(ArgandTree *tree, ArgandNodeId node)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Notice *notice;
    const ArgandResult result = lookup(tree,node,&notice);
    if (result == ARGAND_RESULT_OK && active(notice)) {
        state_changed(notice,ARGAND_NOTIFICATION_DISMISSED);
        argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    }
    return result;
}

ArgandResult argand_notification_event_decode(ArgandEventIntentView intent, ArgandNotificationEvent *out)
{
    if (!out || intent.intent.kind != ARGAND_INTENT_NOTIFICATION || intent.payload_kind != ARGAND_INTENT_FIELDS ||
        intent.field_count != 3 || !intent.fields) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandIntentField *fields = intent.fields;
    for (uint32_t i = 0; i < 3; ++i)
        if (fields[i].id != i+1 || fields[i].value.kind != ARGAND_VALUE_U64) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t kind = fields[0].value.as.u64, id = fields[1].value.as.u64, action = fields[2].value.as.u64;
    if (!id || (kind != ARGAND_NOTIFICATION_PERFORMED && kind != ARGAND_NOTIFICATION_DISMISSED_EVENT) ||
        (kind == ARGAND_NOTIFICATION_PERFORMED) != (action != 0)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandNotificationEvent){.kind=(ArgandNotificationEventKind)kind,.notification=id,.action=action};
    return ARGAND_RESULT_OK;
}
