#include <argand/json.h>
#include <argand/skin.h>
#include <argand/slider.h>

#include <math.h>
#include <string.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

/* Room for any number as text: the JSON spelling of a large one runs long. */
#define TEXT_MAX 1100u

typedef struct Settings {
    double minimum, maximum, step, page, value, high;
    int places;                 /* decimals the value is shown with */
    bool range, vertical, show_value, ascii;
    ArgandControlStyle style;
} Settings;

typedef struct Slider {
    ArgandAllocator allocator;
    ArgandNodeId node;
    Settings is;
    uint32_t thumb;             /* the thumb keys and typing move */
    bool dragging[2];           /* each thumb's drag, and the pointer holding it */
    ArgandPointerId pointer[2];
    bool tie;                   /* the low thumb's drag began on both thumbs: its first move picks the thumb */
    char *typed;                /* the number being typed, grown as it is typed */
    size_t typed_count, typed_capacity;
    bool typing;
} Slider;

ARGAND_DECLARE_ALIGNMENT(Slider);

static const ArgandComponentOps slider_ops;
static size_t format(double v, int places, char *out);
static int places(const Settings *is);

/* ---- values ---- */

static bool bounded(double x) { return x == x && x - x == 0; }

/* A value inside the range and on the step: minimum + k * step, never past the maximum. */
static double snap(const Settings *is, double v)
{
    if (v < is->minimum) v = is->minimum;
    if (v > is->maximum) v = is->maximum;
    if (is->step <= 0) return v;
    double k = floor((v - is->minimum) / is->step + 0.5);
    const double top = floor((is->maximum - is->minimum) / is->step + 1e-9);
    if (k > top) k = top;
    const double out = is->minimum + k * is->step;
    return out > is->maximum ? is->maximum : out;
}

static ArgandResult read_options(const ArgandSliderOptions *o, Settings *out)
{
    if (!o) return ARGAND_RESULT_INVALID_ARGUMENT;
    double minimum = o->minimum, maximum = o->maximum;
    if (minimum == 0 && maximum == 0) maximum = 1;
    if (!bounded(minimum) || !bounded(maximum) || !bounded(maximum - minimum) || !bounded(o->step) || !bounded(o->page) ||
        !bounded(o->value) || (o->range && !bounded(o->high)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!(minimum < maximum) || o->step < 0 || o->page < 0 || o->value < minimum || o->value > maximum ||
        (o->range && (o->high < o->value || o->high > maximum)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = o->style ? *o->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (Settings){.minimum=minimum,.maximum=maximum,.step=o->step,.page=o->page,.range=o->range,.vertical=o->vertical,
                      .show_value=o->show_value,.ascii=o->ascii,.style=style};
    out->places = places(out);
    out->value = snap(out, o->value);
    out->high = o->range ? snap(out, o->high) : out->value;
    return ARGAND_RESULT_OK;
}

/* ---- the value as text ---- */

/* The fewest decimals that write x exactly, as JSON reads numbers back; 17 when none up to that does. */
static int places_of(double x)
{
    char text[TEXT_MAX];
    if (!(fabs(x) < 1e17)) return 0;
    for (int d = 0; d < 17; ++d) {
        double back;
        const size_t length = format(x, d, text);
        if (argand_json_decimal((ArgandByteView){.data=text,.count=length},&back) == ARGAND_RESULT_OK && back == x) return d;
    }
    return 17;
}

/* Decimals enough for the step and the minimum it counts from; without a step, two, one or none by the range. */
static int places(const Settings *is)
{
    if (is->step > 0) {
        const int a = places_of(is->step), b = places_of(is->minimum);
        return a > b ? a : b;
    }
    const double range = is->maximum - is->minimum;
    return range >= 100 ? 0 : range >= 10 ? 1 : 2;
}

static size_t format(double v, int places, char *out)
{
    double scale = 1;
    for (int i = 0; i < places; ++i) scale *= 10;
    const double magnitude = fabs(v) * scale;
    if (!(magnitude < 1.8e19)) {
        size_t length;
        if (argand_json_number_format(v, out, TEXT_MAX, &length) != ARGAND_RESULT_OK) length = 0;
        return length;
    }
    uint64_t q = (uint64_t)floor(magnitude + 0.5);
    const bool nonzero = q != 0;
    char digits[24];
    int n = 0;
    do {
        digits[n++] = (char)('0' + q % 10);
        q /= 10;
    } while (q || n <= places);
    size_t length = 0;
    if (v < 0 && nonzero) out[length++] = '-';
    for (int i = n - 1; i >= 0; --i) {
        out[length++] = digits[i];
        if (i == places && places) out[length++] = '.';
    }
    return length;
}

/* The text after the track: the value, or both ends of a range joined by "..". */
static size_t label_text(const Slider *s, char *out)
{
    const int places = s->is.places;
    size_t length = format(s->is.value, places, out);
    if (!s->is.range) return length;
    out[length++] = '.';
    out[length++] = '.';
    return length + format(s->is.high, places, out + length);
}

/* The width that text keeps whatever the value, so the track does not move. */
static uint32_t label_width(const Slider *s)
{
    if (!s->is.show_value) return 0;
    char text[TEXT_MAX];
    const int places = s->is.places;
    const size_t low = format(s->is.minimum, places, text), high = format(s->is.maximum, places, text);
    const size_t one = low > high ? low : high;
    const size_t width = s->is.range ? 2 * one + 2 : one;
    return width > INT32_MAX ? INT32_MAX : (uint32_t)width;
}

/* ---- geometry ---- */

/* The cells of the track and the room left for the text, along the slider. */
static uint32_t track_cells(const Slider *s, ArgandCellSize size, uint32_t *text_at)
{
    const uint32_t along = s->is.vertical ? size.rows : size.columns;
    const uint32_t label = label_width(s), room = label ? (s->is.vertical ? 1 : label + 1) : 0;
    const uint32_t cells = along > room ? along - room : along;
    *text_at = cells < along ? cells + (s->is.vertical ? 0 : 1) : along;
    return cells;
}

static int64_t cell_of(const Slider *s, uint32_t cells, double v)
{
    if (cells <= 1) return 0;
    const double at = (v - s->is.minimum) / (s->is.maximum - s->is.minimum) * (cells - 1);
    return (int64_t)floor(at + 0.5);
}

static double value_at(const Slider *s, uint32_t cells, int64_t cell)
{
    if (cell < 0) cell = 0;
    if (cell > (int64_t)cells - 1) cell = (int64_t)cells - 1;
    if (cells <= 1) return s->is.minimum;
    return snap(&s->is, s->is.minimum + (double)cell / (cells - 1) * (s->is.maximum - s->is.minimum));
}

/* ---- measure and paint ---- */

static ArgandResult measure_slider(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    const Slider *s = value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t label = label_width(s);
    const ArgandCellSize want = s->is.vertical ? (ArgandCellSize){label > 1 ? label : 1, 8 + (label ? 1u : 0u)}
                                               : (ArgandCellSize){20 + (label ? label + 1 : 0), 1};
    *out = argand_control_fit(want, bounds);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_glyph(ArgandPaintContext *paint, int64_t along, int64_t across, bool vertical, const char *glyph,
                                ArgandCellStyle colors)
{
    const ArgandCellPoint at = vertical ? (ArgandCellPoint){(int32_t)across,(int32_t)along} : (ArgandCellPoint){(int32_t)along,(int32_t)across};
    return argand_paint_glyph(paint,at,(ArgandByteView){.data=glyph,.count=strlen(glyph)},1,colors);
}

static ArgandResult paint_text(ArgandPaintContext *paint, uint32_t x, uint32_t y, const char *text, size_t length,
                               uint32_t room, ArgandCellStyle colors)
{
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < length && i < room && result == ARGAND_RESULT_OK; ++i)
        result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)(x+i),(int32_t)y},(ArgandByteView){.data=text+i,.count=1},1,colors);
    return result;
}

static ArgandResult paint_slider(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Slider *s = value;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &s->is.style;
    const bool vertical = s->is.vertical, ascii = s->is.ascii;
    /* The track dimmed halfway to the background, the filled part and thumbs in the engaged color. */
    const ArgandRgba fg = style->normal.foreground, bg = style->normal.background;
    const ArgandCellStyle line = {.foreground={(uint8_t)((fg.red + bg.red) / 2),(uint8_t)((fg.green + bg.green) / 2),
                                               (uint8_t)((fg.blue + bg.blue) / 2),fg.alpha},.background=bg};
    const ArgandCellStyle lit = {.foreground=style->engaged.background,.background=bg};
    const bool focused = argand_node_same(argand_tree_focus(s->node.tree), s->node);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},bg);
    uint32_t text_at;
    const uint32_t cells = track_cells(s, size, &text_at);
    const int64_t low = cell_of(s, cells, s->is.value), high = cell_of(s, cells, s->is.high);
    const int64_t from = s->is.range ? low : 0, to = s->is.range ? high : low;
    const char *track = ascii ? (vertical ? "|" : "-") : (vertical ? "\xe2\x94\x82" : "\xe2\x94\x80");
    const char *fill = ascii ? (vertical ? "#" : "=") : (vertical ? "\xe2\x94\x83" : "\xe2\x94\x81");
    const char *thumb = ascii ? "O" : "\xe2\x97\x8f";
    for (int64_t i = 0; i < (int64_t)cells && result == ARGAND_RESULT_OK; ++i) {
        const int64_t along = vertical ? (int64_t)cells - 1 - i : i;
        const bool filled = i >= from && i <= to;
        result = paint_glyph(paint,along,0,vertical,filled ? fill : track,filled ? lit : line);
    }
    for (uint32_t t = 0; t < (s->is.range ? 2u : 1u) && result == ARGAND_RESULT_OK; ++t) {
        const int64_t i = t ? high : low;
        const int64_t along = vertical ? (int64_t)cells - 1 - i : i;
        const ArgandCellStyle colors = focused && t == s->thumb ? style->focused : lit;
        result = paint_glyph(paint,along,0,vertical,thumb,colors);
    }
    char text[TEXT_MAX];
    if (s->typing && result == ARGAND_RESULT_OK) {
        /* After the track, moved back over its end as far as the number needs. */
        const uint32_t count = (uint32_t)s->typed_count;
        if (vertical) result = paint_text(paint,0,text_at < size.rows ? text_at : size.rows - 1,s->typed,count,size.columns,style->focused);
        else {
            const uint32_t fit = size.columns > count ? size.columns - count : 0;
            const uint32_t x = text_at < fit ? text_at : fit, skip = count > size.columns ? count - size.columns : 0;
            result = paint_text(paint,x,0,s->typed + skip,count - skip,size.columns - x,style->focused);
        }
    } else if (s->is.show_value && text_at < (vertical ? size.rows : size.columns) && result == ARGAND_RESULT_OK) {
        const size_t length = label_text(s, text);
        result = vertical ? paint_text(paint,0,text_at,text,length,size.columns,style->normal)
                          : paint_text(paint,text_at,0,text,length,size.columns-text_at,style->normal);
    }
    return result;
}

static ArgandResult describe_slider(const void *value, ReadingContext *context, ArgandCellSize size)
{
    (void)size;
    char text[TEXT_MAX];
    return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_SLIDER,.value={text,label_text(value, text)}});
}

/* ---- input ---- */

static ArgandResult emit_change(ArgandEventContext *context, double value, double high, uint32_t thumb, bool done)
{
    unsigned char payload[21];
    uint64_t a, b;
    memcpy(&a,&value,sizeof a);
    memcpy(&b,&high,sizeof b);
    for (int i = 0; i < 8; ++i) {
        payload[i] = (unsigned char)(a >> (8*i));
        payload[8+i] = (unsigned char)(b >> (8*i));
    }
    for (int i = 0; i < 4; ++i) payload[16+i] = (unsigned char)(thumb >> (8*i));
    payload[20] = done ? 1 : 0;
    return argand_event_emit(context,ARGAND_INTENT_SLIDER,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
}

/* Move a thumb to `v`, inside the range, on the step and never past the other thumb. The change is staged before
 * anything changes; nothing is told when nothing changes, except the end of a drag. */
static ArgandResult move(Slider *s, uint32_t thumb, double v, bool done, bool end, ArgandEventContext *context,
                         ArgandEventReply *reply)
{
    v = snap(&s->is, v);
    double value = s->is.value, high = s->is.high;
    if (thumb == 0) {
        if (s->is.range && v > high) v = high;
        value = v;
        if (!s->is.range) high = v;
    } else {
        if (v < value) v = value;
        high = v;
    }
    if (value == s->is.value && high == s->is.high && !end) return ARGAND_RESULT_OK;
    const ArgandResult result = emit_change(context, value, high, thumb, done);
    if (result != ARGAND_RESULT_OK) return result;
    s->is.value = value;
    s->is.high = high;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static double typed_value(const Slider *s, bool *reads)
{
    double v = 0;
    *reads = argand_json_decimal((ArgandByteView){.data=s->typed,.count=s->typed_count},&v) == ARGAND_RESULT_OK && bounded(v);
    return v;
}

/* While a number is typed, named keys are its, except Tab, which takes the number and moves the focus on; a character
 * is left unconsumed, so its text reaches the slider. */
static ArgandResult typed_key(Slider *s, ArgandEventContext *context, uint32_t key, ArgandEventReply *reply)
{
    if (key < ARGAND_KEY_ESCAPE) return ARGAND_RESULT_OK;
    if (key == ARGAND_KEY_TAB) {
        bool reads;
        const double v = typed_value(s, &reads);
        if (reads) {
            const ArgandResult result = move(s, s->thumb, v, true, false, context, reply);
            if (result != ARGAND_RESULT_OK) return result;
        }
        s->typing = false;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (key == ARGAND_KEY_ESCAPE) {
        s->typing = false;
    } else if (key == ARGAND_KEY_BACKSPACE) {
        if (s->typed_count) --s->typed_count;
        if (!s->typed_count) s->typing = false;
    } else if (key == ARGAND_KEY_ENTER) {
        bool reads;
        const double v = typed_value(s, &reads);
        if (reads) {
            const ArgandResult result = move(s, s->thumb, v, true, false, context, reply);
            if (result != ARGAND_RESULT_OK) return result;
        }
        s->typing = false;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult key_slider(Slider *s, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    if (key->state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    if (s->typing) return typed_key(s, context, key->key, reply);
    if (key->modifiers & ~(uint32_t)(ARGAND_MOD_NUM_LOCK | ARGAND_MOD_CAPS_LOCK)) return ARGAND_RESULT_OK;
    const double range = s->is.maximum - s->is.minimum;
    const double unit = s->is.step > 0 ? s->is.step : range / 100;
    const double page = s->is.page > 0 ? s->is.page : (range / 10 > s->is.step ? range / 10 : s->is.step);
    const double at = s->thumb ? s->is.high : s->is.value;
    double to;
    switch (key->key) {
    case ARGAND_KEY_LEFT: case ARGAND_KEY_DOWN: to = at - unit; break;
    case ARGAND_KEY_RIGHT: case ARGAND_KEY_UP: to = at + unit; break;
    case ARGAND_KEY_PAGE_DOWN: to = at - page; break;
    case ARGAND_KEY_PAGE_UP: to = at + page; break;
    case ARGAND_KEY_HOME: to = s->is.minimum; break;
    case ARGAND_KEY_END: to = s->is.maximum; break;
    case ' ':
        if (!s->is.range) return ARGAND_RESULT_OK;
        reply->consume = true;
        s->thumb ^= 1u;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    default: return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    return move(s, s->thumb, to, true, false, context, reply);
}

static bool typable(char c)
{
    return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E';
}

static ArgandResult text_slider(Slider *s, ArgandByteView text, ArgandEventReply *reply)
{
    if (!text.count || !text.data) return ARGAND_RESULT_OK;
    for (size_t i = 0; i < text.count; ++i)
        if (!typable(text.data[i])) return ARGAND_RESULT_OK;
    const size_t kept = s->typing ? s->typed_count : 0;
    if (text.count > SIZE_MAX - kept) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t need = kept + text.count;
    if (need > s->typed_capacity) {
        size_t capacity = s->typed_capacity ? s->typed_capacity : 16;
        while (capacity < need) capacity = capacity > SIZE_MAX / 2 ? need : capacity * 2;
        char *grown = argand_allocate(&s->allocator,capacity,1);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (kept) memcpy(grown,s->typed,kept);
        if (s->typed) argand_release(&s->allocator,s->typed,s->typed_capacity,1);
        s->typed = grown;
        s->typed_capacity = capacity;
    }
    memcpy(s->typed + kept,text.data,text.count);
    s->typed_count = need;
    s->typing = true;
    reply->consume = true;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult pointer_slider(Slider *s, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPointerInput *pointer = &event->data.pointer;
    const ArgandPlacement *placement = argand_tree_placement(s->node.tree, s->node);
    ArgandCellPoint at;
    if (!placement || !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    uint32_t text_at;
    const uint32_t cells = track_cells(s, placement->surface.bounds.size, &text_at);
    if (!cells) return ARGAND_RESULT_OK;
    const int64_t along = s->is.vertical ? at.y : at.x;
    const int64_t cell = s->is.vertical ? (int64_t)cells - 1 - along : along;
    const double v = value_at(s, cells, cell);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        if (pointer->button != ARGAND_BUTTON_PRIMARY || along < 0 || along >= (int64_t)cells) return ARGAND_RESULT_OK;
        uint32_t thumb = 0;
        bool tie = false;
        if (s->is.range) {
            const int64_t low = cell_of(s, cells, s->is.value), high = cell_of(s, cells, s->is.high);
            const int64_t to_low = cell > low ? cell - low : low - cell, to_high = cell > high ? cell - high : high - cell;
            tie = low == high && cell == low && !s->dragging[0] && !s->dragging[1];
            thumb = !tie && (to_high < to_low || (to_high == to_low && cell > high)) ? 1u : 0u;
        }
        reply->consume = true;
        if (s->dragging[thumb]) return ARGAND_RESULT_OK;
        s->tie = tie;
        const ArgandResult result = move(s, thumb, v, false, false, context, reply);
        if (result != ARGAND_RESULT_OK) return result;
        s->dragging[thumb] = true;
        s->pointer[thumb] = pointer->id;
        s->thumb = thumb;
        s->typing = false;
        reply->capture = ARGAND_CAPTURE_TAKE;
        reply->focus = s->node.tree->nodes[s->node.slot].options.focusable;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    }
    for (uint32_t t = 0; t < 2; ++t) {
        if (!s->dragging[t] || s->pointer[t] != pointer->id) continue;
        reply->consume = true;
        if (t == 0 && s->tie && v != s->is.value) {
            /* Both thumbs were pressed in one place: the drag takes the one on the side it goes. */
            s->tie = false;
            if (v > s->is.high) {
                s->dragging[0] = false;
                s->dragging[1] = true;
                s->pointer[1] = pointer->id;
                s->thumb = t = 1;
            }
        }
        if (event->kind == ARGAND_EVENT_POINTER_MOVE) return move(s, t, v, false, false, context, reply);
        if (event->kind != ARGAND_EVENT_POINTER_UP) return ARGAND_RESULT_OK;
        const ArgandResult result = move(s, t, v, true, true, context, reply);
        if (result != ARGAND_RESULT_OK) return result;
        s->dragging[t] = false;
        reply->capture = ARGAND_CAPTURE_RELEASE;
        return ARGAND_RESULT_OK;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event_slider(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Slider *s = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_slider(s, context, &event->data.key, reply);
    case ARGAND_EVENT_TEXT:
        return text_slider(s, event->data.text, reply);
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
        return pointer_slider(s, context, event, reply);
    case ARGAND_EVENT_POINTER_CANCEL:
        for (uint32_t t = 0; t < 2; ++t) {
            if (!s->dragging[t] || s->pointer[t] != event->data.pointer_cancel.id) continue;
            /* The drag is over where it stands, whatever else happens, since a cancel cannot be refused; its end
             * is told, so the drag can be one undo step. */
            s->dragging[t] = false;
            reply->invalidate = ARGAND_INVALIDATE_PAINT;
            const ArgandResult result = emit_change(context, s->is.value, s->is.high, t, true);
            if (result != ARGAND_RESULT_OK) return result;
        }
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        if (event->kind == ARGAND_EVENT_FOCUS_LOSS) s->typing = false;
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_slider(void *value)
{
    Slider *s = value;
    const ArgandAllocator allocator = s->allocator;
    if (s->typed) argand_release(&allocator,s->typed,s->typed_capacity,1);
    argand_release(&allocator,s,sizeof(*s),ARGAND_ALIGNMENT(Slider));
}

static const ArgandComponentOps slider_ops = {.measure=measure_slider,.layout=argand_control_leaf,.update=NULL,.paint=paint_slider,
                                               .event=event_slider,.dispose=dispose_slider};

ArgandResult argand_slider_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandSliderOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    Settings is;
    if ((result = read_options(options,&is)) != ARGAND_RESULT_OK) return result;
    tree->busy = true;
    Slider *s = argand_allocate(&tree->allocator,sizeof(*s),ARGAND_ALIGNMENT(Slider));
    tree->busy = false;
    if (!s) return ARGAND_RESULT_ALLOCATION_FAILED;
    *s = (Slider){.allocator=tree->allocator,.is=is};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&slider_ops,s,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_slider(s);
        tree->busy = false;
        return result;
    }
    s->node = node;
    argand_tree_describes(tree,node,describe_slider);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_slider(const ArgandTree *tree, ArgandNodeId node, Slider **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&slider_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_slider_configure(ArgandTree *tree, ArgandNodeId node, const ArgandSliderOptions *options)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Slider *s;
    ArgandResult result = get_slider(tree,node,&s);
    if (result != ARGAND_RESULT_OK) return result;
    Settings is;
    if ((result = read_options(options,&is)) != ARGAND_RESULT_OK) return result;
    s->is = is;
    s->thumb = 0;
    s->dragging[0] = s->dragging[1] = false;
    s->typing = false;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_slider_set(ArgandTree *tree, ArgandNodeId node, double value, double high)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Slider *s;
    const ArgandResult result = get_slider(tree,node,&s);
    if (result != ARGAND_RESULT_OK) return result;
    const Settings *is = &s->is;
    if (!bounded(value) || value < is->minimum || value > is->maximum ||
        (is->range && (!bounded(high) || high < value || high > is->maximum)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    s->is.value = snap(is, value);
    s->is.high = is->range ? snap(is, high) : s->is.value;
    s->typing = false;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_PAINT);
}

ArgandResult argand_slider_get(const ArgandTree *tree, ArgandNodeId node, ArgandSliderState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Slider *s;
    const ArgandResult result = get_slider(tree,node,&s);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandSliderState){.value=s->is.value,.high=s->is.high,.thumb=s->thumb,
                               .dragged=(s->dragging[0] ? 1u : 0u) | (s->dragging[1] ? 2u : 0u),.typing=s->typing};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_slider_change_decode(ArgandIntentView intent, ArgandSliderChange *out)
{
    if (!out || intent.kind != ARGAND_INTENT_SLIDER || intent.payload.count != 21 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t a = 0, b = 0;
    uint32_t thumb = 0;
    for (int i = 7; i >= 0; --i) {
        a = a << 8 | bytes[i];
        b = b << 8 | bytes[8+i];
    }
    for (int i = 3; i >= 0; --i) thumb = thumb << 8 | bytes[16+i];
    double value, high;
    memcpy(&value,&a,sizeof value);
    memcpy(&high,&b,sizeof high);
    if (thumb > 1 || bytes[20] > 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandSliderChange){.value=value,.high=high,.thumb=thumb,.done=bytes[20] == 1};
    return ARGAND_RESULT_OK;
}
