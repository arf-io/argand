#include <argand/focus.h>
#include <argand/notification.h>

#include "controls_internal.h"
#include "reading_internal.h"

#include <math.h>
#include <string.h>

typedef struct Action { uint64_t id; char *label; size_t bytes; double value; bool dismiss, used; } Action;
typedef struct Message {
    uint64_t id, sequence;
    char *text;
    size_t bytes, clusters;
    char *key;                         /* key_bytes of it, or NULL. */
    size_t key_bytes;
    ArgandStatusMode mode;
    uint32_t priority, occurrences, replacements;
    ArgandTimeUs ready_us, start_us, duration_us;
    ArgandCellPoint position;
    ArgandStatusCoalesce coalesce;
    ArgandStatusState state;
    bool important, acknowledged;
    Action *actions;                   /* action_count of them, or NULL. */
    size_t action_count;
} Message;

typedef struct Area {
    ArgandAllocator allocator;
    ArgandNodeId node;
    ArgandStatusAreaOptions options;
    Message *messages;                 /* count of capacity, from the allocator. */
    size_t count, capacity;
    uint64_t next_id, next_sequence;
    ArgandTimeUs available_us, now;
} Area;

ARGAND_DECLARE_ALIGNMENT(Area);
ARGAND_DECLARE_ALIGNMENT(Message);
ARGAND_DECLARE_ALIGNMENT(Action);

static double smoothstep(double p)
{
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    return p * p * (3 - 2 * p);
}

static size_t cluster_count(ArgandByteView text)
{
    ArgandGraphemeIterator it;
    if (argand_grapheme_iterator_init(&it,text) != ARGAND_RESULT_OK) return 0;
    size_t n = 0;
    ArgandByteSpan span;
    bool more;
    while (argand_grapheme_iterator_next(&it,&span,&more) == ARGAND_RESULT_OK && more) ++n;
    return n;
}

static void free_message(Area *a, Message *m)
{
    if (m->text) argand_release(&a->allocator,m->text,m->bytes ? m->bytes : 1,1);
    for (size_t i = 0; m->actions && i < m->action_count; ++i)
        if (m->actions[i].label) argand_release(&a->allocator,m->actions[i].label,m->actions[i].bytes ? m->actions[i].bytes : 1,1);
    if (m->actions) argand_release(&a->allocator,m->actions,m->action_count*sizeof(*m->actions),ARGAND_ALIGNMENT(Action));
    if (m->key) argand_release(&a->allocator,m->key,m->key_bytes,1);
    memset(m,0,sizeof(*m));
}

/* Activation and expiry at time now; queue activation starts a message at
 * the later of its readiness and the area's availability. */
static bool tick(Area *a, ArgandTimeUs now)
{
    bool changed = false;
    if (a->options.layout != ARGAND_STATUS_QUEUE) {
        for (size_t i = 0; i < a->count; ++i) {
            Message *m = &a->messages[i];
            if (m->state == ARGAND_STATUS_QUEUED && m->ready_us <= now) {
                m->state = ARGAND_STATUS_SHOWN;
                m->start_us = m->ready_us;
                changed = true;
            }
            if (m->state == ARGAND_STATUS_SHOWN && m->duration_us && now - m->start_us >= m->duration_us) {
                m->state = ARGAND_STATUS_EXPIRED;
                changed = true;
            }
        }
        return changed;
    }
    for (size_t pass = 0; pass <= a->count; ++pass) {
        Message *active = NULL;
        for (size_t i = 0; i < a->count && !active; ++i)
            if (a->messages[i].state == ARGAND_STATUS_SHOWN) active = &a->messages[i];
        if (active) {
            if (!active->duration_us || now < active->start_us + active->duration_us) break;
            a->available_us = active->start_us + active->duration_us + a->options.gap_us;
            active->state = ARGAND_STATUS_EXPIRED;
            changed = true;
        }
        ArgandTimeUs earliest = UINT64_MAX;
        for (size_t i = 0; i < a->count; ++i)
            if (a->messages[i].state == ARGAND_STATUS_QUEUED && a->messages[i].ready_us < earliest)
                earliest = a->messages[i].ready_us;
        if (earliest == UINT64_MAX) break;
        const ArgandTimeUs start = earliest > a->available_us ? earliest : a->available_us;
        if (start > now) break;
        Message *chosen = NULL;
        for (size_t i = 0; i < a->count; ++i) {
            Message *m = &a->messages[i];
            if (m->state != ARGAND_STATUS_QUEUED || m->ready_us > start) continue;
            if (!chosen || m->priority > chosen->priority ||
                (m->priority == chosen->priority && m->sequence < chosen->sequence)) chosen = m;
        }
        if (!chosen) break;
        chosen->state = ARGAND_STATUS_SHOWN;
        chosen->start_us = start;
        changed = true;
    }
    return changed;
}

static ArgandResult measure_area(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    const size_t children = argand_measure_child_count(context);
    if (children > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){bounds.columns.bounded ? bounds.columns.max : 0,bounds.rows.bounded ? bounds.rows.max : 0};
    if (!children) return ARGAND_RESULT_OK;
    ArgandNodeId child;
    ArgandCellSize ignored;
    ArgandResult r = argand_measure_child_at(context,0,&child);
    const ArgandConstraints exact = {.columns={.min=out->columns,.max=out->columns,.bounded=true},.rows={.min=out->rows,.max=out->rows,.bounded=true}};
    return r == ARGAND_RESULT_OK ? argand_measure_child(context,child,exact,&ignored) : r;
}

static ArgandResult layout_area(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value;
    ArgandNodeId child;
    if (argand_layout_child_count(context) &&
        argand_layout_child_at(context,0,&child) == ARGAND_RESULT_OK)
        return argand_layout_place(context,child,(ArgandCellRect){{0,0},assigned},0,NULL);
    return ARGAND_RESULT_OK;
}

static ArgandResult update_area(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Area *a = value;
    a->now = info.now;
    if (tick(a,info.now)) reply->invalidate = ARGAND_INVALIDATE_PAINT;
    bool animated = false;
    for (size_t i = 0; i < a->count; ++i) animated |= a->messages[i].state <= ARGAND_STATUS_SHOWN;
    if (animated) {
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        reply->next = (ArgandDeadline){.scheduled=true,.at=info.now + 16000};
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult frame(ArgandPaintContext *paint, const ArgandBorderGlyphs *glyphs, ArgandCellRect r, ArgandTint ink)
{
    if (ink.alpha <= 0 || !r.size.columns || !r.size.rows) return ARGAND_RESULT_OK;
    const ArgandBorderGlyphs stock = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    #define PICK(m) (glyphs->m.length ? (ArgandByteView){glyphs->m.utf8,glyphs->m.length} : \
                     (ArgandByteView){stock.m.utf8,stock.m.length})
    const ArgandByteView h = PICK(horizontal), v = PICK(vertical), tl = PICK(top_left), tr = PICK(top_right),
                     bl = PICK(bottom_left), br = PICK(bottom_right);
    #undef PICK
    const int32_t x = r.origin.x, y = r.origin.y, right = x + (int32_t)r.size.columns - 1,
                  bottom = y + (int32_t)r.size.rows - 1;
    ArgandResult s = ARGAND_RESULT_OK;
    for (int32_t xx = x + 1; xx < right && s == ARGAND_RESULT_OK; ++xx) {
        s = argand_paint_mix_glyph(paint,(ArgandCellPoint){xx,y},h,ink.color,ink.alpha,NULL);
        if (s == ARGAND_RESULT_OK && r.size.rows > 1) s = argand_paint_mix_glyph(paint,(ArgandCellPoint){xx,bottom},h,ink.color,ink.alpha,NULL);
    }
    for (int32_t yy = y + 1; yy < bottom && s == ARGAND_RESULT_OK; ++yy) {
        s = argand_paint_mix_glyph(paint,(ArgandCellPoint){x,yy},v,ink.color,ink.alpha,NULL);
        if (s == ARGAND_RESULT_OK && r.size.columns > 1) s = argand_paint_mix_glyph(paint,(ArgandCellPoint){right,yy},v,ink.color,ink.alpha,NULL);
    }
    if (s == ARGAND_RESULT_OK) s = argand_paint_mix_glyph(paint,(ArgandCellPoint){x,y},tl,ink.color,ink.alpha,NULL);
    if (s == ARGAND_RESULT_OK && r.size.columns > 1) s = argand_paint_mix_glyph(paint,(ArgandCellPoint){right,y},tr,ink.color,ink.alpha,NULL);
    if (s == ARGAND_RESULT_OK && r.size.rows > 1) {
        s = argand_paint_mix_glyph(paint,(ArgandCellPoint){x,bottom},bl,ink.color,ink.alpha,NULL);
        if (s == ARGAND_RESULT_OK && r.size.columns > 1)
            s = argand_paint_mix_glyph(paint,(ArgandCellPoint){right,bottom},br,ink.color,ink.alpha,NULL);
    }
    return s;
}

/* Clusters wrap at width and at hard breaks. Rows are counted as status
 * text: one row plus a row per break or wrap. */
static uint32_t text_rows(ArgandByteView text, uint32_t width)
{
    if (width < 1) return 1;
    ArgandGraphemeIterator it;
    if (argand_grapheme_iterator_init(&it,text) != ARGAND_RESULT_OK) return 1;
    uint32_t rows = 1, col = 0;
    ArgandByteSpan span;
    bool more;
    while (argand_grapheme_iterator_next(&it,&span,&more) == ARGAND_RESULT_OK && more) {
        if (text.data[span.begin] == '\n') { ++rows; col = 0; continue; }
        if (col >= width) { ++rows; col = 0; }
        ++col;
    }
    return rows;
}

typedef struct Box { int64_t x, y, right, bottom; } Box;

static ArgandResult run_text(ArgandPaintContext *paint, ArgandByteView text, int64_t x, int64_t y, uint32_t width, ArgandTint ink, Box clip)
{
    if (ink.alpha <= 0 || width < 1) return ARGAND_RESULT_OK;
    ArgandGraphemeIterator it;
    ArgandResult r = argand_grapheme_iterator_init(&it,text);
    int64_t cx = x, cy = y;
    ArgandByteSpan span;
    bool more;
    while (r == ARGAND_RESULT_OK && (r = argand_grapheme_iterator_next(&it,&span,&more)) == ARGAND_RESULT_OK && more) {
        if (text.data[span.begin] == '\n') { cx = x; ++cy; continue; }
        if (cx - x >= width) { cx = x; ++cy; }
        if (cx >= clip.x && cx < clip.right && cy >= clip.y && cy < clip.bottom) {
            const ArgandByteView g = text.data[span.begin] == '\t' ? (ArgandByteView){" ",1} :
                (ArgandByteView){text.data + span.begin,span.end - span.begin};
            r = argand_paint_mix_glyph(paint,(ArgandCellPoint){(int32_t)cx,(int32_t)cy},g,ink.color,ink.alpha,NULL);
        }
        ++cx;
    }
    return r;
}

static ArgandTint scaled(ArgandTint t, double by) { t.alpha *= by; return t; }

static ArgandResult paint_area(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandTimeUs now = argand_paint_time(paint);
    /* The message timeline is a pure function of time: settle it for the
     * painted instant even if no update ran since the last post. */
    Area *a = (Area *)value;
    a->now = now;
    tick(a,now);
    const ArgandStatusAreaOptions *o = &a->options;
    const bool full = argand_paint_motion(paint) == ARGAND_MOTION_FULL;
    size_t shown = 0;
    for (size_t i = 0; i < a->count; ++i) shown += a->messages[i].state == ARGAND_STATUS_SHOWN;
    if (!shown && o->hide_empty) return ARGAND_RESULT_OK;
    ArgandResult r = ARGAND_RESULT_OK;
    if (o->fill.alpha > 0) r = argand_paint_mix_fill(paint,(ArgandCellRect){{0,0},size},o->fill.color,o->fill.alpha,&o->fill_mix);
    if (r == ARGAND_RESULT_OK && o->framed) r = frame(paint,&o->border,(ArgandCellRect){{0,0},size},o->border_ink);
    const int64_t pad = (int64_t)o->padding + (o->framed ? 1 : 0);
    const int64_t iw = (int64_t)size.columns - 2 * pad, ih = (int64_t)size.rows - 2 * pad;
    if (r != ARGAND_RESULT_OK || iw < 1 || ih < 1) return r;
    const Box inner = {pad,pad,pad + iw,pad + ih};
    int64_t order = 0;
    for (size_t k = 0; k < a->count && r == ARGAND_RESULT_OK; ++k) {
        const Message *m = &a->messages[k];
        if (m->state != ARGAND_STATUS_SHOWN) continue;
        const double age = (double)(now - m->start_us) / 1e6;
        double alpha = o->text.alpha;
        if (m->mode == ARGAND_STATUS_FADE || m->mode == ARGAND_STATUS_HORIZONTAL_FADE || m->mode == ARGAND_STATUS_VERTICAL_FADE) {
            const double fade = (double)o->fade_us / 1e6 + .000001;
            alpha *= smoothstep(age / fade);
            if (m->duration_us) alpha *= smoothstep(((double)m->duration_us / 1e6 - age) / fade);
        }
        if (!full) alpha = o->text.alpha;
        const ArgandByteView text = {m->text,m->bytes};
        const uint32_t lines = text_rows(text,(uint32_t)iw);
        double scroll_x = 0, scroll_y = 0;
        if (m->mode == ARGAND_STATUS_HORIZONTAL || m->mode == ARGAND_STATUS_HORIZONTAL_FADE) {
            const double period = (double)m->clusters + iw + 4;
            scroll_x = age * o->speed_x;
            scroll_x -= period * floor(scroll_x / period);
            if ((int64_t)m->clusters <= iw) scroll_x = 0;
        }
        if (m->mode == ARGAND_STATUS_VERTICAL || m->mode == ARGAND_STATUS_VERTICAL_FADE) {
            const double period = (double)lines + ih + 1;
            scroll_y = age * o->speed_y;
            scroll_y -= period * floor(scroll_y / period);
        }
        if (!full) scroll_x = scroll_y = 0;
        const bool marquee = m->mode == ARGAND_STATUS_HORIZONTAL || m->mode == ARGAND_STATUS_HORIZONTAL_FADE;
        const int64_t row0 = o->layout == ARGAND_STATUS_DIRECT ? m->position.y : order;
        int64_t col = o->layout == ARGAND_STATUS_DIRECT ? m->position.x : 0, row = row0;
        ArgandGraphemeIterator it;
        r = argand_grapheme_iterator_init(&it,text);
        size_t index = 0;
        ArgandByteSpan span;
        bool more;
        while (r == ARGAND_RESULT_OK && (r = argand_grapheme_iterator_next(&it,&span,&more)) == ARGAND_RESULT_OK && more) {
            if (text.data[span.begin] == '\n') { ++row; col = 0; ++index; continue; }
            if (!marquee && col >= iw) { ++row; col = 0; }
            const int64_t x = pad + col - (int64_t)scroll_x, y = pad + row - (int64_t)scroll_y;
            if (x >= inner.x && x < inner.right && y >= inner.y && y < inner.bottom) {
                ArgandTint ink = {.color=o->text.color,.alpha=alpha};
                if (o->ink) {
                    ink.alpha = 1;
                    r = o->ink(o->ink_user,m->id,index,(ArgandCellPoint){(int32_t)x,(int32_t)y},now,&ink);
                    ink.alpha *= o->text.alpha > 0 ? alpha / o->text.alpha : 0;
                }
                if (r == ARGAND_RESULT_OK)
                    r = argand_paint_mix_glyph(paint,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                               (ArgandByteView){text.data + span.begin,span.end - span.begin},
                                               ink.color,ink.alpha,NULL);
            }
            ++col;
            ++index;
        }
        int64_t action_row = row0 + lines, action_col = 0, action_height = 0;
        for (size_t b = 0; b < m->action_count && r == ARGAND_RESULT_OK; ++b) {
            const Action *act = &m->actions[b];
            const ArgandByteView label = {act->label,act->bytes};
            const int64_t count = (int64_t)cluster_count(label);
            int64_t width = count + 4;
            if (width > iw) width = iw;
            if (width < 3) continue;
            const int64_t height = 2 + (count + width - 3) / (width - 2);
            if (action_col && action_col + width > iw) { action_row += action_height; action_col = 0; action_height = 0; }
            if (action_row + height > ih) continue;
            const int64_t bx = pad + action_col, by = pad + action_row;
            if (alpha > .01 && by < (int64_t)size.rows && by + height > 0) {
                const ArgandStatusActionStyle *style = act->used ? &o->action_used : &o->action;
                const ArgandCellRect rect = {{(int32_t)bx,(int32_t)by},{(uint32_t)width,(uint32_t)height}};
                if (style->fill.alpha > 0)
                    r = argand_paint_mix_fill(paint,rect,style->fill.color,style->fill.alpha * alpha,&o->fill_mix);
                if (r == ARGAND_RESULT_OK) r = frame(paint,&o->action_border,rect,scaled(style->border,alpha));
                if (r == ARGAND_RESULT_OK)
                    r = run_text(paint,label,bx + 1,by + 1,(uint32_t)(width - 2),scaled(style->label,alpha),
                                 (Box){0,0,(int64_t)size.columns,(int64_t)size.rows});
            }
            action_col += width + 1;
            if (height > action_height) action_height = height;
        }
        order += (m->action_count ? action_row + action_height - row0 : (int64_t)lines) + o->margin;
    }
    return r;
}

/* Where the messages that show lie, and after each one its actions, in the order they are painted. Without an action it is
 * the message itself, which scrolling moves about. What visit answers ends the walk unless it is OK. */
typedef ArgandResult (*AreaVisit)(void *user, const Message *message, const Action *action, ArgandCellRect rect);

static ArgandResult walk_area(const Area *a, ArgandCellSize size, AreaVisit visit, void *user)
{
    const ArgandStatusAreaOptions *o = &a->options;
    const int64_t pad = (int64_t)o->padding + (o->framed ? 1 : 0);
    const int64_t iw = (int64_t)size.columns - 2 * pad, ih = (int64_t)size.rows - 2 * pad;
    if (iw < 1 || ih < 1) return ARGAND_RESULT_OK;
    int64_t order = 0;
    for (size_t k = 0; k < a->count; ++k) {
        const Message *m = &a->messages[k];
        if (m->state != ARGAND_STATUS_SHOWN) continue;
        const int64_t row0 = o->layout == ARGAND_STATUS_DIRECT ? m->position.y : order;
        const uint32_t lines = text_rows((ArgandByteView){m->text,m->bytes},(uint32_t)iw);
        if (row0 < ih && row0 + lines > 0) {
            const ArgandResult result = visit(user,m,NULL,(ArgandCellRect){{(int32_t)pad,(int32_t)(pad + row0)},{(uint32_t)iw,lines}});
            if (result != ARGAND_RESULT_OK) return result;
        }
        int64_t action_row = row0 + lines, action_col = 0, action_height = 0;
        for (size_t b = 0; b < m->action_count; ++b) {
            const int64_t count = (int64_t)cluster_count((ArgandByteView){m->actions[b].label,m->actions[b].bytes});
            int64_t width = count + 4 > iw ? iw : count + 4;
            if (width < 3) continue;
            const int64_t height = 2 + (count + width - 3) / (width - 2);
            if (action_col && action_col + width > iw) { action_row += action_height; action_col = 0; action_height = 0; }
            if (action_row + height > ih) continue;
            const ArgandResult result = visit(user,m,&m->actions[b],(ArgandCellRect){{(int32_t)(pad + action_col),(int32_t)(pad + action_row)},
                                                                                     {(uint32_t)width,(uint32_t)height}});
            if (result != ARGAND_RESULT_OK) return result;
            action_col += width + 1;
            if (height > action_height) action_height = height;
        }
        order += (m->action_count ? action_row + action_height - row0 : (int64_t)lines) + o->margin;
    }
    return ARGAND_RESULT_OK;
}

/* Tab goes over the buttons that can still be pressed. The area by itself does nothing, so it is no place for it. */
typedef struct Buttons { ArgandPaintContext *paint; } Buttons;

static ArgandResult button_stop(void *user, const Message *message, const Action *action, ArgandCellRect rect)
{
    if (!action || action->used) return ARGAND_RESULT_OK;
    return argand_paint_stop(((Buttons *)user)->paint,&(ArgandFocusStop){.bounds=rect,.id=(int32_t)(message->id & INT32_MAX),
                                                                         .data=(int32_t)(action - message->actions)});
}

static ArgandResult paint_with_stops(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    ArgandResult r = paint_area(value,paint,size);
    if (r == ARGAND_RESULT_OK) r = argand_paint_stop(paint,&(ArgandFocusStop){.bounds={{0,0},size},.kind=ARGAND_STOP_COVER});
    return r == ARGAND_RESULT_OK ? walk_area(value,size,button_stop,&(Buttons){paint}) : r;
}

typedef struct ActionAt { ArgandLocalPosition point; const Message *message; const Action *action; } ActionAt;

static ArgandResult action_at(void *user, const Message *message, const Action *action, ArgandCellRect rect)
{
    ActionAt *at = user;
    if (!action || at->action || at->point.x < rect.origin.x || at->point.x >= rect.origin.x + (int64_t)rect.size.columns ||
        at->point.y < rect.origin.y || at->point.y >= rect.origin.y + (int64_t)rect.size.rows) return ARGAND_RESULT_OK;
    at->message = message;
    at->action = action;
    return ARGAND_RESULT_OK;
}

static ArgandResult tell_message(void *user, const Message *message, const Action *action, ArgandCellRect rect)
{
    ReadingContext *context = user;
    if (action) return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_BUTTON,.name={action->label,action->bytes},.bounds=rect,
                                                                 .state=action->used ? ARGAND_READING_DISABLED : 0});
    return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_STATUS,.name={message->text,message->bytes},.bounds=rect});
}

static ArgandResult describe_area(const void *value, ReadingContext *context, ArgandCellSize size)
{
    return walk_area(value,size,tell_message,context);
}

static ArgandResult event_area(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Area *a = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET || event->kind != ARGAND_EVENT_POINTER_DOWN) return ARGAND_RESULT_OK;
    ArgandLocalPosition p;
    ArgandNodeGeometry geometry;
    if (!argand_component_local_position(context,&p) || argand_tree_geometry(a->node.tree,a->node,&geometry) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_OK;
    ActionAt at = {.point=p};
    (void)walk_area(a,geometry.bounds.size,action_at,&at);
    if (!at.action) return ARGAND_RESULT_OK;
    reply->consume = true;
    Message *m = &a->messages[at.message - a->messages];
    Action *act = &m->actions[at.action - m->actions];
    if (act->used) return ARGAND_RESULT_OK;
    const ArgandIntentField fields[] = {
        {.id=1,.value={.kind=ARGAND_VALUE_U64,.as.u64=m->id}},
        {.id=2,.value={.kind=ARGAND_VALUE_U64,.as.u64=act->id}},
        {.id=3,.value={.kind=ARGAND_VALUE_REAL,.as.real=act->value}}
    };
    const ArgandResult r = argand_event_emit_fields(context,ARGAND_INTENT_STATUS,fields,3);
    if (r != ARGAND_RESULT_OK) return r;
    act->used = true;
    if (act->dismiss) {
        m->state = ARGAND_STATUS_DISMISSED;
        a->available_us = a->now + a->options.gap_us;
        tick(a,a->now);
    }
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static void dispose_area(void *value)
{
    Area *a = value;
    const ArgandAllocator allocator = a->allocator;
    for (size_t i = 0; i < a->count; ++i) free_message(a,&a->messages[i]);
    if (a->messages) argand_release(&allocator,a->messages,a->capacity*sizeof(*a->messages),ARGAND_ALIGNMENT(Message));
    argand_release(&allocator,a,sizeof(*a),ARGAND_ALIGNMENT(Area));
}

static const ArgandComponentOps area_ops = {.measure=measure_area,.layout=layout_area,.update=update_area,.paint=paint_with_stops,.event=event_area,.dispose=dispose_area};

static bool tint_ok(ArgandTint t) { return isfinite(t.alpha) && t.alpha >= 0 && t.alpha <= 1; }

static ArgandResult validate(const ArgandStatusAreaOptions *o)
{
    if (!o || !tint_ok(o->fill) || !tint_ok(o->border_ink) || !tint_ok(o->text) || o->layout > ARGAND_STATUS_DIRECT ||
        !isfinite(o->speed_x) || !isfinite(o->speed_y) || o->fill_mix.ink > ARGAND_MIX_INK_ALL ||
        o->fill_mix.erase > ARGAND_MIX_ERASE_ALL)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandStatusActionStyle *styles[2] = {&o->action,&o->action_used};
    for (int i = 0; i < 2; ++i)
        if (!tint_ok(styles[i]->fill) || !tint_ok(styles[i]->border) || !tint_ok(styles[i]->label))
            return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_status_area_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                      const ArgandStatusAreaOptions *options, ArgandNodeId *out)
{
    ArgandResult r = argand_control_validate_mount(tree,parent,out);
    if (r == ARGAND_RESULT_OK) r = validate(options);
    if (r != ARGAND_RESULT_OK) return r;
    tree->busy = true;
    Area *a = argand_allocate(&tree->allocator,sizeof(*a),ARGAND_ALIGNMENT(Area));
    tree->busy = false;
    if (!a) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(a,0,sizeof(*a));
    a->allocator = tree->allocator;
    a->options = *options;
    a->next_id = 1;
    a->now = tree->watermark;
    r = argand_tree_mount(tree,parent,&area_ops,a,mount,&a->node);
    if (r == ARGAND_RESULT_OK) {
        argand_tree_describes(tree,a->node,describe_area);
        *out = a->node;
    } else dispose_area(a);
    return r;
}

static ArgandResult lookup(const ArgandTree *tree, ArgandNodeId node, Area **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *state;
    const ArgandResult r = argand_control_lookup(tree,node,&area_ops,&state);
    if (r == ARGAND_RESULT_OK) *out = state;
    return r;
}

ArgandResult argand_status_area_set(ArgandTree *tree, ArgandNodeId node, const ArgandStatusAreaOptions *options)
{
    Area *a;
    ArgandResult r = lookup(tree,node,&a);
    if (r == ARGAND_RESULT_OK && tree->busy) r = ARGAND_RESULT_WRONG_PHASE;
    if (r == ARGAND_RESULT_OK) r = validate(options);
    if (r != ARGAND_RESULT_OK) return r;
    a->options = *options;
    tree->nodes[node.slot].updated = false;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

static size_t limit_of(uint32_t set, uint32_t stock) { return set ? set : stock; }

/* Forget the oldest finished message, keeping the order of the rest; an important one waits for its
 * acknowledgement. False when none can go. */
static bool forget_finished(Area *a)
{
    size_t oldest = SIZE_MAX;
    for (size_t i = 0; i < a->count; ++i)
        if (a->messages[i].state >= ARGAND_STATUS_EXPIRED && (!a->messages[i].important || a->messages[i].acknowledged) &&
            (oldest == SIZE_MAX || a->messages[i].sequence < a->messages[oldest].sequence)) oldest = i;
    if (oldest == SIZE_MAX) return false;
    free_message(a,&a->messages[oldest]);
    memmove(&a->messages[oldest],&a->messages[oldest + 1],(a->count - oldest - 1)*sizeof(*a->messages));
    --a->count;
    return true;
}

/* Room for one more message within the limit: forget finished ones past it, then grow the storage. */
static ArgandResult room(Area *a)
{
    const size_t most = limit_of(a->options.max_messages,ARGAND_STATUS_MAX_MESSAGES);
    while (a->count >= most && forget_finished(a)) {}
    if (a->count >= most) return ARGAND_RESULT_OUT_OF_RANGE;
    if (a->count < a->capacity) return ARGAND_RESULT_OK;
    size_t next = a->capacity ? a->capacity * 2 : 8;
    if (next > most) next = most;
    if (next > SIZE_MAX / sizeof(*a->messages)) return ARGAND_RESULT_OUT_OF_RANGE;
    Message *grown = argand_allocate(&a->allocator,next*sizeof(*grown),ARGAND_ALIGNMENT(Message));
    if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (a->count) memcpy(grown,a->messages,a->count*sizeof(*grown));
    if (a->messages) argand_release(&a->allocator,a->messages,a->capacity*sizeof(*a->messages),ARGAND_ALIGNMENT(Message));
    a->messages = grown;
    a->capacity = next;
    return ARGAND_RESULT_OK;
}

static char *copy(Area *a, ArgandByteView text)
{
    char *out = argand_allocate(&a->allocator,text.count ? text.count : 1,1);
    if (out && text.count) memcpy(out,text.data,text.count);
    return out;
}

static bool same_content(const Message *m, const ArgandStatusMessage *n, ArgandTimeUs duration)
{
    if (m->bytes != n->text.count || (n->text.count && memcmp(m->text,n->text.data,n->text.count)) ||
        m->mode != n->mode || m->priority != n->priority || m->important != n->important ||
        m->duration_us != duration || m->position.x != n->position.x || m->position.y != n->position.y ||
        m->action_count != n->action_count) return false;
    for (size_t i = 0; i < n->action_count; ++i) {
        const Action *x = &m->actions[i];
        const ArgandStatusAction *y = &n->actions[i];
        if (x->id != y->id || x->bytes != y->label.count || (y->label.count && memcmp(x->label,y->label.data,x->bytes)) ||
            x->value != y->value || x->dismiss != y->dismiss) return false;
    }
    return true;
}

ArgandResult argand_status_post(ArgandTree *tree, ArgandNodeId node, const ArgandStatusMessage *message, uint64_t *id)
{
    Area *a;
    ArgandResult r = lookup(tree,node,&a);
    if (r != ARGAND_RESULT_OK) return r;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const ArgandStatusMessage *n = message;
    if (!n || (n->text.count && !n->text.data) || argand_utf8_validate(n->text,NULL) != ARGAND_RESULT_OK ||
        n->mode > ARGAND_STATUS_VERTICAL_FADE || n->priority > 100 || n->coalesce > ARGAND_STATUS_COALESCE_REPLACE_QUEUED ||
        (n->action_count && !n->actions) ||
        (n->key.count && !n->key.data) || (n->coalesce && (!n->key.count || n->important)) ||
        (n->dwell_per_cluster_us && n->duration_us) || n->min_duration_us > n->max_duration_us)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (n->action_count > limit_of(a->options.max_actions,ARGAND_STATUS_MAX_ACTIONS) ||
        n->action_count > SIZE_MAX / sizeof(Action) ||
        n->key.count > limit_of(a->options.max_key_bytes,ARGAND_STATUS_MAX_KEY_BYTES))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < n->action_count; ++i) {
        if (!n->actions[i].id || !n->actions[i].label.count || !n->actions[i].label.data ||
            argand_utf8_validate(n->actions[i].label,NULL) != ARGAND_RESULT_OK || !isfinite(n->actions[i].value))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t k = 0; k < i; ++k) if (n->actions[k].id == n->actions[i].id) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    const ArgandTimeUs now = tree->watermark;
    const size_t clusters = cluster_count(n->text);
    ArgandTimeUs duration = n->duration_us;
    if (n->dwell_per_cluster_us) {
        const ArgandTimeUs high = n->max_duration_us ? n->max_duration_us : 60000000;
        const ArgandTimeUs low = n->min_duration_us ? n->min_duration_us : 1000000;
        duration = n->dwell_per_cluster_us * clusters;
        duration = duration < low ? low : duration > high ? high : duration;
    }
    Message *replace = NULL;
    if (n->coalesce) {
        for (size_t i = 0; i < a->count; ++i) {
            Message *m = &a->messages[i];
            if (m->state >= ARGAND_STATUS_EXPIRED || m->key_bytes != n->key.count || memcmp(m->key,n->key.data,n->key.count) ||
                (n->coalesce == ARGAND_STATUS_COALESCE_REPLACE_QUEUED && m->state != ARGAND_STATUS_QUEUED)) continue;
            if (!replace || m->sequence < replace->sequence) replace = m;
        }
        if (replace && (replace->important || replace->coalesce != n->coalesce)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (replace && n->coalesce == ARGAND_STATUS_COALESCE_COUNT) {
            if (!same_content(replace,n,duration)) return ARGAND_RESULT_INVALID_ARGUMENT;
            ++replace->occurrences;
            if (id) *id = replace->id;
            return ARGAND_RESULT_OK;
        }
    }
    uint64_t ident = replace ? replace->id : n->id;
    Message *slot = replace;
    if (!slot) {
        if (!ident) {
            for (bool taken = true; taken; ++a->next_id) {
                ident = a->next_id;
                taken = false;
                for (size_t i = 0; i < a->count; ++i) taken |= a->messages[i].id == ident;
            }
        }
        for (size_t i = 0; i < a->count && !slot; ++i) if (a->messages[i].id == ident) slot = &a->messages[i];
        if (slot && slot->important && !slot->acknowledged) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (!slot) {
            const ArgandResult made = room(a);
            if (made != ARGAND_RESULT_OK) return made;
            slot = &a->messages[a->count++];
            memset(slot,0,sizeof(*slot));
            slot->sequence = 0;
        }
    }
    Message fresh = {0};
    fresh.text = copy(a,n->text);
    bool failed = !fresh.text;
    if (!failed && n->key.count) {
        fresh.key = copy(a,n->key);
        fresh.key_bytes = n->key.count;
        failed = !fresh.key;
    }
    if (!failed && n->action_count) {
        fresh.actions = argand_allocate(&a->allocator,n->action_count*sizeof(*fresh.actions),ARGAND_ALIGNMENT(Action));
        failed = !fresh.actions;
        if (!failed) {
            memset(fresh.actions,0,n->action_count*sizeof(*fresh.actions));
            fresh.action_count = n->action_count;
        }
    }
    for (size_t i = 0; i < n->action_count && !failed; ++i) {
        fresh.actions[i] = (Action){n->actions[i].id,copy(a,n->actions[i].label),n->actions[i].label.count,
                                    n->actions[i].value,n->actions[i].dismiss,false};
        failed = !fresh.actions[i].label;
    }
    if (failed) {
        free_message(a,&fresh);
        if (!slot->text && slot == &a->messages[a->count - 1]) --a->count;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    fresh.id = ident;
    fresh.bytes = n->text.count;
    fresh.clusters = clusters;
    fresh.mode = n->mode;
    fresh.priority = n->priority;
    fresh.ready_us = fresh.start_us = n->ready_us ? n->ready_us : now;
    fresh.duration_us = duration;
    fresh.position = n->position;
    fresh.coalesce = n->coalesce;
    fresh.important = n->important;
    fresh.occurrences = 1;
    fresh.state = ARGAND_STATUS_QUEUED;
    if (replace) {
        fresh.sequence = replace->sequence;
        fresh.replacements = replace->replacements + 1;
    } else fresh.sequence = ++a->next_sequence;
    free_message(a,slot);
    *slot = fresh;
    tick(a,now);
    if (id) *id = ident;
    tree->nodes[node.slot].updated = false; /* The new message schedules its own updates. */
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

static Message *message(Area *a, uint64_t id)
{
    for (size_t i = 0; i < a->count; ++i) if (a->messages[i].id == id) return &a->messages[i];
    return NULL;
}

ArgandResult argand_status_record(const ArgandTree *tree, ArgandNodeId node, uint64_t id, ArgandStatusRecord *out)
{
    Area *a;
    ArgandResult r = lookup(tree,node,&a);
    if (r != ARGAND_RESULT_OK) return r;
    const Message *m = out ? message(a,id) : NULL;
    if (!m) return out ? ARGAND_RESULT_OUT_OF_RANGE : ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandStatusRecord){.id=m->id,.state=m->state,.shown_at=m->start_us,.duration_us=m->duration_us,.occurrences=m->occurrences,.replacements=m->replacements,.important=m->important,
                                .acknowledged=m->acknowledged};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_status_acknowledge(ArgandTree *tree, ArgandNodeId node, uint64_t id)
{
    Area *a;
    ArgandResult r = lookup(tree,node,&a);
    if (r != ARGAND_RESULT_OK) return r;
    Message *m = message(a,id);
    if (!m) return ARGAND_RESULT_OUT_OF_RANGE;
    m->acknowledged = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_status_dismiss(ArgandTree *tree, ArgandNodeId node, uint64_t id)
{
    Area *a;
    ArgandResult r = lookup(tree,node,&a);
    if (r != ARGAND_RESULT_OK) return r;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Message *m = message(a,id);
    if (!m) return ARGAND_RESULT_OUT_OF_RANGE;
    m->state = ARGAND_STATUS_DISMISSED;
    a->available_us = tree->watermark + a->options.gap_us;
    tick(a,tree->watermark);
    tree->nodes[node.slot].updated = false;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_status_event_decode(ArgandEventIntentView intent, ArgandStatusEvent *out)
{
    if (!out || intent.intent.kind != ARGAND_INTENT_STATUS || intent.payload_kind != ARGAND_INTENT_FIELDS ||
        intent.field_count != 3 || !intent.fields || intent.fields[0].value.kind != ARGAND_VALUE_U64 ||
        intent.fields[1].value.kind != ARGAND_VALUE_U64 || intent.fields[2].value.kind != ARGAND_VALUE_REAL)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandStatusEvent){.message=intent.fields[0].value.as.u64,.action=intent.fields[1].value.as.u64,.value=intent.fields[2].value.as.real};
    return ARGAND_RESULT_OK;
}
