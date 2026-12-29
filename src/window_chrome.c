#include <argand/window_chrome.h>
#include <argand/text_paint.h>

#include "allocator.h"
#include "controls_internal.h"
#include "skin_internal.h"
#include "reading_internal.h"

#include <string.h>

typedef struct ChromeState {
    ArgandAllocator allocator;
    ArgandWindowChrome chrome;
    void *block;                /* The controls, then all label bytes, owned. */
    size_t bytes;
    size_t pressed;             /* Index pressed, or count. */
    ArgandNodeId mount;
    ArgandPointerId pointer;
} ChromeState;

ARGAND_DECLARE_ALIGNMENT(ChromeState);
ARGAND_DECLARE_ALIGNMENT(ArgandWindowControl);

static const ArgandComponentOps chrome_ops;

static bool valid_chrome(const ArgandWindowChrome *chrome)
{
    if (!chrome || (chrome->count && !chrome->controls) || chrome->count > (size_t)INT32_MAX || !chrome->control.columns ||
        !chrome->control.rows || chrome->control.columns > INT32_MAX || chrome->control.rows > INT32_MAX ||
        chrome->inset > INT32_MAX || chrome->gap > INT32_MAX || chrome->top > INT32_MAX ||
        (chrome->side != ARGAND_WINDOW_CHROME_RIGHT && chrome->side != ARGAND_WINDOW_CHROME_LEFT) ||
        chrome->placement < ARGAND_WINDOW_CHROME_TEXT_FRAMED || chrome->placement > ARGAND_WINDOW_CHROME_TEXT_MIDDLE)
        return false;
    for (size_t i = 0; i < chrome->count; ++i) {
        const ArgandWindowControl *c = &chrome->controls[i];
        if (c->action < ARGAND_WINDOW_ACTION_CLOSE || c->action > ARGAND_WINDOW_ACTION_CUSTOM ||
            !argand_glyph_valid(c->glyph) || (c->label.count && !c->label.data) ||
            !argand_border_glyphs_valid(&c->border)) return false;
    }
    return true;
}

/* The first control's column; the row must end by INT32_MAX. The count is
 * at most INT32_MAX (valid_chrome), so the products fit in 64 bits. */
static ArgandResult chrome_start(const ArgandWindowChrome *chrome, uint32_t width, int64_t *start)
{
    const int64_t w = chrome->control.columns, n = (int64_t)chrome->count;
    const int64_t total = n ? n * w + (n - 1) * (int64_t)chrome->gap : 0;
    int64_t s = chrome->side == ARGAND_WINDOW_CHROME_LEFT ? (int64_t)chrome->inset : (int64_t)width - chrome->inset - total;
    if (s < 0) s = 0;
    if (s + total > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    *start = s;
    return ARGAND_RESULT_OK;
}

static ArgandCellRect control_rect(const ArgandWindowChrome *chrome, int64_t start, size_t i)
{
    const int64_t step = (int64_t)chrome->control.columns + chrome->gap;
    return (ArgandCellRect){{(int32_t)(start + (int64_t)i * step),(int32_t)chrome->top},chrome->control};
}

ArgandResult argand_window_chrome_layout(const ArgandWindowChrome *chrome, uint32_t width, ArgandCellRect *out,
                                         size_t capacity)
{
    if ((!out && capacity) || !valid_chrome(chrome)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (capacity < chrome->count) return ARGAND_RESULT_OUT_OF_RANGE;
    int64_t start;
    const ArgandResult result = chrome_start(chrome,width,&start);
    if (result != ARGAND_RESULT_OK) return result;
    for (size_t i = 0; i < chrome->count; ++i) out[i] = control_rect(chrome,start,i);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_chrome_hit(const ArgandWindowChrome *chrome, uint32_t width, ArgandCellPoint point, size_t *index)
{
    if (!index || !valid_chrome(chrome)) return ARGAND_RESULT_INVALID_ARGUMENT;
    int64_t start;
    const ArgandResult result = chrome_start(chrome,width,&start);
    if (result != ARGAND_RESULT_OK) return result;
    *index = chrome->count;
    for (size_t i = 0; i < chrome->count; ++i) {
        const ArgandCellRect r = control_rect(chrome,start,i);
        if (point.x >= r.origin.x && point.y >= r.origin.y &&
            (int64_t)point.x < (int64_t)r.origin.x + r.size.columns &&
            (int64_t)point.y < (int64_t)r.origin.y + r.size.rows) {
            *index = i;
            break;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_chrome(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const ChromeState *state = value;
    (void)context;
    const ArgandWindowChrome *c = &state->chrome;
    const uint64_t n = c->count;
    const uint64_t columns = (uint64_t)c->inset + n * c->control.columns + (n ? (n - 1) * c->gap : 0);
    const uint64_t rows = (uint64_t)c->top + c->control.rows;
    *out = argand_control_fit((ArgandCellSize){columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns,
                                               rows > UINT32_MAX ? UINT32_MAX : (uint32_t)rows}, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_stroke(ArgandPaintContext *paint, ArgandCellRect r, int32_t x, int32_t y, ArgandGlyph glyph,
                                 const char *stock, ArgandRgba ink)
{
    const ArgandByteView bytes = glyph.length ? (ArgandByteView){glyph.utf8,glyph.length} : (ArgandByteView){stock,strlen(stock)};
    return argand_paint_glyph(paint,(ArgandCellPoint){r.origin.x+x,r.origin.y+y},bytes,1,(ArgandCellStyle){.foreground=ink,.background={0}});
}

static ArgandResult paint_frame(ArgandPaintContext *paint, ArgandCellRect r, const ArgandWindowControl *c)
{
    const int32_t w = (int32_t)r.size.columns, h = (int32_t)r.size.rows;
    const ArgandBorderGlyphs *g = &c->border;
    const ArgandRgba ink = c->ink.foreground;
    if (w < 2 || h < 2) return ARGAND_RESULT_OK;
    ArgandResult result = ARGAND_RESULT_OK;
    for (int32_t x = 1; x < w - 1 && result == ARGAND_RESULT_OK; ++x) {
        result = paint_stroke(paint,r,x,0,g->horizontal,"\xe2\x94\x80",ink);
        if (result == ARGAND_RESULT_OK) result = paint_stroke(paint,r,x,h-1,g->horizontal,"\xe2\x94\x80",ink);
    }
    for (int32_t y = 1; y < h - 1 && result == ARGAND_RESULT_OK; ++y) {
        result = paint_stroke(paint,r,0,y,g->vertical,"\xe2\x94\x82",ink);
        if (result == ARGAND_RESULT_OK) result = paint_stroke(paint,r,w-1,y,g->vertical,"\xe2\x94\x82",ink);
    }
    if (result == ARGAND_RESULT_OK) result = paint_stroke(paint,r,0,0,g->top_left,"\xe2\x94\x8c",ink);
    if (result == ARGAND_RESULT_OK) result = paint_stroke(paint,r,w-1,0,g->top_right,"\xe2\x94\x90",ink);
    if (result == ARGAND_RESULT_OK) result = paint_stroke(paint,r,0,h-1,g->bottom_left,"\xe2\x94\x94",ink);
    if (result == ARGAND_RESULT_OK) result = paint_stroke(paint,r,w-1,h-1,g->bottom_right,"\xe2\x94\x98",ink);
    return result;
}

static ArgandResult paint_text(const ChromeState *state, ArgandPaintContext *paint, ArgandCellRect r, const ArgandWindowControl *c)
{
    char text[ARGAND_GLYPH_BYTES + 1 + 512];
    size_t n = 0;
    if (c->glyph.length) {
        memcpy(text,c->glyph.utf8,c->glyph.length);
        n = c->glyph.length;
        if (c->label.count) text[n++] = ' ';
    }
    ArgandByteView source = {text,n};
    char *joined = NULL;
    const size_t total = n + c->label.count;
    if (total > sizeof(text)) {
        joined = argand_allocate(&state->allocator,total,1);
        if (!joined) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(joined,text,n);
        source.data = joined;
    }
    if (c->label.count) memcpy((char *)source.data + n,c->label.data,c->label.count);
    source.count = total;
    ArgandResult result = ARGAND_RESULT_OK;
    if (total) {
        const ArgandWidthPolicy width = {.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO};
        ArgandTextLayout *line;
        const ArgandTextLayoutOptions measure = {.width=width,.bounds={.columns={.min=0,.max=INT32_MAX,.bounded=false},.rows={.min=0,.max=1,.bounded=true}},
                                                 .wrap=ARGAND_WRAP_NONE,.tab_stop=4};
        result = argand_text_layout_create_borrowed(argand_control_allocator(&state->allocator),source,&measure,&line);
        if (result == ARGAND_RESULT_OK) {
            const uint32_t columns = argand_text_layout_size(line).columns;
            argand_text_layout_destroy(line);
            const uint32_t w = r.size.columns, h = r.size.rows;
            const uint32_t x = state->chrome.placement == ARGAND_WINDOW_CHROME_TEXT_MIDDLE ? w / 2 :
                state->chrome.placement == ARGAND_WINDOW_CHROME_TEXT_CENTERED ?
                (columns < w ? (w - columns) / 2 : 0) : columns + 2 < w ? (w - columns) / 2 : (w > 2 ? 2 : 0);
            const uint32_t y = h / 2;
            const ArgandTextLayoutOptions wrapped = {.width=width,.bounds={.columns={.min=0,.max=w-x,.bounded=true},.rows={.min=0,.max=h-y,.bounded=true}},
                                                     .wrap=ARGAND_WRAP_CLUSTER,.tab_stop=4};
            ArgandTextLayout *layout;
            result = argand_text_layout_create_borrowed(argand_control_allocator(&state->allocator),source,&wrapped,&layout);
            if (result == ARGAND_RESULT_OK) {
                const ArgandTextPaintOptions options = {.base={.color={.foreground=c->ink.foreground,.background={0}}}};
                result = argand_component_paint_text(paint,(ArgandCellPoint){r.origin.x+(int32_t)x,r.origin.y+(int32_t)y},
                                                     layout,&options);
                argand_text_layout_destroy(layout);
            }
        }
    }
    if (joined) argand_release(&state->allocator,joined,total,1);
    return result;
}

static ArgandResult paint_chrome(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const ChromeState *state = value;
    int64_t start = 0;
    ArgandResult result = chrome_start(&state->chrome,assigned.columns,&start);
    for (size_t i = 0; i < state->chrome.count && result == ARGAND_RESULT_OK; ++i) {
        const ArgandWindowControl *c = &state->chrome.controls[i];
        const ArgandCellRect rect = control_rect(&state->chrome,start,i);
        if (c->ink.background.alpha) result = argand_paint_fill(paint,rect,c->ink.background);
        if (result == ARGAND_RESULT_OK && c->framed) result = paint_frame(paint,rect,c);
        if (result == ARGAND_RESULT_OK) result = paint_text(state,paint,rect,c);
    }
    return result;
}

static ArgandResult event_chrome(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    ChromeState *state = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind != ARGAND_EVENT_POINTER_DOWN && event->kind != ARGAND_EVENT_POINTER_UP) return ARGAND_RESULT_OK;
    ArgandCellPoint local;
    if (!argand_event_local_position(context,&local)) return ARGAND_RESULT_OK;
    ArgandNodeGeometry geometry;
    size_t index = state->chrome.count;
    if (argand_tree_geometry(state->mount.tree,state->mount,&geometry) != ARGAND_RESULT_OK ||
        argand_window_chrome_hit(&state->chrome,geometry.bounds.size.columns,local,&index) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        state->pressed = index;
        state->pointer = event->data.pointer.id;
        if (index < state->chrome.count) {
            reply->consume = true;
            reply->capture = ARGAND_CAPTURE_TAKE;
        }
        return ARGAND_RESULT_OK;
    }
    const size_t pressed = state->pressed;
    state->pressed = state->chrome.count;
    if (pressed >= state->chrome.count || pressed != index || event->data.pointer.id != state->pointer)
        return ARGAND_RESULT_OK;
    reply->consume = true;
    reply->capture = ARGAND_CAPTURE_RELEASE;
    char bytes[8];
    for (unsigned i = 0; i < 8; ++i) bytes[i] = (char)(uint8_t)((uint64_t)index >> (i * 8));
    return argand_event_emit(context,ARGAND_INTENT_WINDOW_CHROME,(ArgandByteView){bytes,sizeof bytes});
}

static void release_block(ChromeState *state)
{
    if (state->block) argand_release(&state->allocator,state->block,state->bytes,ARGAND_ALIGNMENT(ArgandWindowControl));
    state->block = NULL;
    state->bytes = 0;
}

static void dispose_chrome(void *value)
{
    ChromeState *state = value;
    const ArgandAllocator allocator = state->allocator;
    release_block(state);
    argand_release(&allocator,state,sizeof(*state),ARGAND_ALIGNMENT(ChromeState));
}

static const ArgandComponentOps chrome_ops = {.measure=measure_chrome,.layout=argand_control_leaf,.update=NULL,.paint=paint_chrome,.event=event_chrome,.dispose=dispose_chrome};

/* Copy the chrome with its controls and labels moved into one owned block. */
static ArgandResult adopt(ChromeState *state, const ArgandWindowChrome *chrome)
{
    if (chrome->count > SIZE_MAX / sizeof(ArgandWindowControl)) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t bytes = chrome->count * sizeof(ArgandWindowControl);
    for (size_t i = 0; i < chrome->count; ++i) {
        if (chrome->controls[i].label.count > SIZE_MAX - bytes) return ARGAND_RESULT_OUT_OF_RANGE;
        bytes += chrome->controls[i].label.count;
    }
    void *block = bytes ? argand_allocate(&state->allocator,bytes,ARGAND_ALIGNMENT(ArgandWindowControl)) : NULL;
    if (bytes && !block) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandWindowControl *controls = block;
    char *labels = (char *)block + chrome->count * sizeof(ArgandWindowControl);
    size_t at = 0;
    for (size_t i = 0; i < chrome->count; ++i) {
        const ArgandByteView label = chrome->controls[i].label;
        controls[i] = chrome->controls[i];
        if (label.count) memcpy(labels + at,label.data,label.count);
        controls[i].label = (ArgandByteView){label.count ? labels + at : NULL,label.count};
        at += label.count;
    }
    release_block(state);
    state->chrome = *chrome;
    state->chrome.controls = chrome->count ? controls : NULL;
    state->block = block;
    state->bytes = bytes;
    state->pressed = chrome->count;
    return ARGAND_RESULT_OK;
}

/* A mark is no word, so what a control does is its value. */
static ArgandResult describe_chrome(const void *value, ReadingContext *context, ArgandCellSize assigned)
{
    static const char *const actions[] = {[ARGAND_WINDOW_ACTION_CLOSE]="close",[ARGAND_WINDOW_ACTION_MINIMIZE]="minimize",
                                          [ARGAND_WINDOW_ACTION_MAXIMIZE]="maximize",[ARGAND_WINDOW_ACTION_BACKGROUND]="background"};
    const ChromeState *state = value;
    int64_t start = 0;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_GROUP});
    if (result == ARGAND_RESULT_OK) result = chrome_start(&state->chrome,assigned.columns,&start);
    argand_reading_in(context);
    for (size_t i = 0; i < state->chrome.count && result == ARGAND_RESULT_OK; ++i) {
        const ArgandWindowControl *control = &state->chrome.controls[i];
        const char *action = (size_t)control->action < sizeof(actions) / sizeof(*actions) ? actions[control->action] : NULL;
        result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_BUTTON,.name=control->label,
            .value={action,action ? strlen(action) : 0},.bounds=control_rect(&state->chrome,start,i)});
    }
    argand_reading_out(context);
    return result;
}

ArgandResult argand_window_chrome_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                        const ArgandWindowChrome *chrome, ArgandNodeId *out)
{
    if (!valid_chrome(chrome)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    ChromeState *state = argand_allocate(&tree->allocator,sizeof(*state),ARGAND_ALIGNMENT(ChromeState));
    if (state) {
        *state = (ChromeState){.allocator=tree->allocator};
        result = adopt(state,chrome);
    } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,parent,&chrome_ops,state,mount,out);
    if (result == ARGAND_RESULT_OK) {
        state->mount = *out;
        argand_tree_describes(tree,*out,describe_chrome);
    }
    if (result != ARGAND_RESULT_OK && state) {
        tree->busy = true;
        dispose_chrome(state);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_window_chrome_set(ArgandTree *tree, ArgandNodeId node, const ArgandWindowChrome *chrome)
{
    if (!valid_chrome(chrome)) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *value;
    ArgandResult result = argand_control_lookup(tree,node,&chrome_ops,&value);
    if (result != ARGAND_RESULT_OK) return result;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    tree->busy = true;
    result = adopt(value,chrome);
    tree->busy = false;
    if (result == ARGAND_RESULT_OK) result = argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
    return result;
}
