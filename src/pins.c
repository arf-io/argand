#include "component_internal.h"
#include "controls_internal.h"
#include "pins_internal.h"
#include "reading_internal.h"

#include <math.h>
#include <string.h>

typedef struct Pins {
    ArgandAllocator allocator;
    ArgandPinsOptions options;
} Pins;

typedef struct Pin {
    ArgandAllocator allocator;
    ArgandPin pin;
    PinSpot spot;
    ArgandPinReport report;        /* What the last arrangement made of it. */
} Pin;

ARGAND_DECLARE_ALIGNMENT(Pins);
ARGAND_DECLARE_ALIGNMENT(Pin);

/* One pin while the pins are arranged. The two pointers lie side by side in arrays of their own for the view. */
typedef struct Turn { Pin *state; ArgandNodeId node; } Turn;
typedef const ArgandPin *PinRef;
typedef PinSpot *SpotRef;
ARGAND_DECLARE_ALIGNMENT(Turn);
ARGAND_DECLARE_ALIGNMENT(PinRef);
ARGAND_DECLARE_ALIGNMENT(SpotRef);

static const ArgandComponentOps pin_ops;

static bool is_pin(ArgandNodeId node) { return node.tree->nodes[node.slot].ops.measure == pin_ops.measure; }

static ArgandExtentRange loose(ArgandExtentRange range) { range.min = 0; return range; }

static uint32_t within(ArgandExtentRange range, uint32_t value)
{
    if (range.bounded && value > range.max) return range.max;
    return value < range.min ? range.min : value;
}

/* The largest of the children; of the pins node, the largest that is not a pin. */
static ArgandResult measure_children(ArgandMeasureContext *context, ArgandConstraints bounds, bool pins, ArgandCellSize *out)
{
    ArgandCellSize most = {0,0};
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        const bool pin = pins && is_pin(child);
        const ArgandConstraints asked = pin ? (ArgandConstraints){loose(bounds.columns),loose(bounds.rows)} : bounds;
        ArgandCellSize size;
        if ((result = argand_measure_child(context,child,asked,&size)) != ARGAND_RESULT_OK) return result;
        if (pin) continue;
        if (size.columns > most.columns) most.columns = size.columns;
        if (size.rows > most.rows) most.rows = size.rows;
    }
    *out = (ArgandCellSize){within(bounds.columns,most.columns),within(bounds.rows,most.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_pins(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    return measure_children(context,bounds,true,out);
}

static ArgandResult measure_pin(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    return measure_children(context,bounds,false,out);
}

static ArgandResult fill(ArgandLayoutContext *context, ArgandCellSize size)
{
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK || !child.tree) return result;
        if ((result = argand_layout_place(context,child,(ArgandCellRect){{0,0},size},0,NULL)) != ARGAND_RESULT_OK) return result;
    }
}

static ArgandResult arrange_pin(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)value;
    return fill(context,size);
}

/* Who chooses first. The turns are in the order of their mounting. */
static bool before(const Pin *a, const Pin *b)
{
    if (a->pin.rank != b->pin.rank) return a->pin.rank > b->pin.rank;
    return a->spot.depth < b->spot.depth;
}

static bool apart(ArgandCellRect a, ArgandCellRect b, uint32_t gap)
{
    const int64_t wide = gap, high = gap > 1 ? gap-1 : 0;
    return (int64_t)a.origin.x+a.size.columns+wide <= b.origin.x || (int64_t)b.origin.x+b.size.columns+wide <= a.origin.x ||
           (int64_t)a.origin.y+a.size.rows+high <= b.origin.y || (int64_t)b.origin.y+b.size.rows+high <= a.origin.y;
}

/* One of the places a pin may take, the wanted one first: whole and on that very side, or none there. */
static bool place_at(const ArgandPin *pin, ArgandCellRect at, ArgandCellSize size, ArgandCellSize area, unsigned choice,
                     ArgandCellRect *rect, ArgandPlaceSide *side)
{
    if (pin->over) {
        const int64_t x = at.origin.x+((int64_t)at.size.columns-size.columns)/2, y = at.origin.y+((int64_t)at.size.rows-size.rows)/2;
        if (choice || x < 0 || y < 0 || x+size.columns > area.columns || y+size.rows > area.rows) return false;
        *rect = (ArgandCellRect){{(int32_t)x,(int32_t)y},size};
        *side = pin->side;
        return true;
    }
    const bool upright = pin->side == ARGAND_PLACE_BELOW || pin->side == ARGAND_PLACE_ABOVE;
    const ArgandPlaceSide across = upright ? ARGAND_PLACE_RIGHT : ARGAND_PLACE_BELOW;
    const ArgandPlaceSide wanted = (ArgandPlaceSide)((choice < 2 ? (unsigned)pin->side : (unsigned)across)^(choice&1u));
    ArgandPlaced placed;
    if (argand_place(at,size,(ArgandCellRect){{0,0},area},wanted,pin->align,&placed) != ARGAND_RESULT_OK ||
        placed.side != wanted || placed.smaller || !apart(placed.rect,at,0)) return false;
    *rect = placed.rect;
    *side = wanted;
    return true;
}

static ArgandResult place_all(const Pins *pins, ArgandLayoutContext *context, ArgandCellSize area, Turn *turns, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        Pin *pin = turns[i].state;
        const PinSpot *spot = &pin->spot;
        pin->report = (ArgandPinReport){.depth=spot->state == PIN_SPOT_NONE || spot->state == PIN_SPOT_OUTSIDE ? 0 : spot->depth};
        if (spot->state == PIN_SPOT_NONE) continue;
        pin->report.state = spot->state == PIN_SPOT_OUTSIDE ? ARGAND_PIN_OUTSIDE :
                            spot->state == PIN_SPOT_BEHIND && !pin->pin.through ? ARGAND_PIN_BEHIND : ARGAND_PIN_CROWDED;
        if (pin->report.state != ARGAND_PIN_CROWDED) continue;
        ArgandCellSize size;
        ArgandResult result = argand_layout_child_size(context,turns[i].node,&size);
        if (result != ARGAND_RESULT_OK) return result;
        if (!size.columns || !size.rows) continue;
        for (unsigned choice = 0; choice < 4 && pin->report.state != ARGAND_PIN_SHOWN; ++choice) {
            ArgandCellRect rect;
            ArgandPlaceSide side;
            if (!place_at(&pin->pin,spot->at,size,area,choice,&rect,&side)) continue;
            bool room = true;
            for (size_t j = 0; j < i && room && !pins->options.crowd; ++j)
                room = turns[j].state->report.state != ARGAND_PIN_SHOWN || apart(rect,turns[j].state->report.at,pins->options.gap);
            if (!room) continue;
            /* The first that took its place lies on top. */
            const size_t under = count-i;
            result = argand_layout_place(context,turns[i].node,rect,under > INT32_MAX ? INT32_MAX : (int32_t)under,NULL);
            if (result != ARGAND_RESULT_OK) return result;
            pin->report.state = ARGAND_PIN_SHOWN;
            pin->report.at = rect;
            pin->report.side = side;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange_pins(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Pins *pins = value;
    const ArgandNode *view = NULL;
    size_t count = 0;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        const ArgandNode *node = &child.tree->nodes[child.slot];
        if (is_pin(child)) {
            ++count;
            ((Pin *)node->state)->report = (ArgandPinReport){0};
            continue;
        }
        if (!view && node->spots) view = node;
        if ((result = argand_layout_place(context,child,(ArgandCellRect){{0,0},size},0,NULL)) != ARGAND_RESULT_OK) return result;
    }
    if (!view || !count) return ARGAND_RESULT_OK;
    if (count > SIZE_MAX/sizeof(Turn)) return ARGAND_RESULT_OUT_OF_RANGE;
    Turn *turns = argand_allocate(&pins->allocator,count*sizeof(*turns),ARGAND_ALIGNMENT(Turn));
    PinRef *asked = argand_allocate(&pins->allocator,count*sizeof(*asked),ARGAND_ALIGNMENT(PinRef));
    SpotRef *answers = argand_allocate(&pins->allocator,count*sizeof(*answers),ARGAND_ALIGNMENT(SpotRef));
    ArgandResult result = turns && asked && answers ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    size_t at = 0;
    child = (ArgandNodeId){0};
    while (result == ARGAND_RESULT_OK && at < count) {
        result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK || !is_pin(child)) continue;
        Pin *pin = child.tree->nodes[child.slot].state;
        turns[at] = (Turn){pin,child};
        asked[at] = &pin->pin;
        answers[at++] = &pin->spot;
    }
    if (result == ARGAND_RESULT_OK)
        result = view->spots(view->state,size,argand_layout_time(context),argand_layout_motion(context),asked,answers,count);
    for (size_t i = 1; result == ARGAND_RESULT_OK && i < count; ++i) {
        const Turn turn = turns[i];
        size_t k = i;
        for (; k && before(turn.state,turns[k-1].state); --k) turns[k] = turns[k-1];
        turns[k] = turn;
    }
    if (result == ARGAND_RESULT_OK) result = place_all(pins,context,size,turns,count);
    argand_release(&pins->allocator,answers,count*sizeof(*answers),ARGAND_ALIGNMENT(SpotRef));
    argand_release(&pins->allocator,asked,count*sizeof(*asked),ARGAND_ALIGNMENT(PinRef));
    argand_release(&pins->allocator,turns,count*sizeof(*turns),ARGAND_ALIGNMENT(Turn));
    return result;
}

static ArgandResult paint_nothing(const void *value, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)value; (void)paint; (void)assigned;
    return ARGAND_RESULT_OK;
}

static void dispose_pins(void *value)
{
    const ArgandAllocator allocator = ((Pins *)value)->allocator;
    argand_release(&allocator,value,sizeof(Pins),ARGAND_ALIGNMENT(Pins));
}

static void dispose_pin(void *value)
{
    const ArgandAllocator allocator = ((Pin *)value)->allocator;
    argand_release(&allocator,value,sizeof(Pin),ARGAND_ALIGNMENT(Pin));
}

static const ArgandComponentOps pins_ops = {.measure=measure_pins,.layout=arrange_pins,.paint=paint_nothing,.dispose=dispose_pins};
static const ArgandComponentOps pin_ops = {.measure=measure_pin,.layout=arrange_pin,.paint=paint_nothing,.dispose=dispose_pin};

static bool valid_pin(const ArgandPin *pin)
{
    return isfinite(pin->point.x) && isfinite(pin->point.y) && isfinite(pin->point.z) &&
           (unsigned)pin->side <= (unsigned)ARGAND_PLACE_LEFT && (unsigned)pin->align <= (unsigned)ARGAND_ALIGN_END;
}

/* Give a new node its state, which is the caller's copy of `size` bytes with the allocator already in it. */
static ArgandResult mount_state(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandComponentOps *ops,
                                const void *from, size_t size, size_t alignment, ArgandNodeId *out)
{
    tree->busy = true;
    void *state = argand_allocate(&tree->allocator,size,alignment);
    if (state) memcpy(state,from,size);
    tree->busy = false;
    if (!state) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandNodeId node;
    const ArgandResult result = argand_tree_mount(tree,parent,ops,state,mount,&node);
    if (result == ARGAND_RESULT_OK) {
        argand_tree_describes(tree,node,argand_reading_holder);
        *out = node;
    } else {
        tree->busy = true;
        argand_release(&tree->allocator,state,size,alignment);
        tree->busy = false;
    }
    return result;
}

ArgandResult argand_pins_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandPinsOptions *options, ArgandNodeId *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    const Pins state = {.allocator=tree->allocator,.options=options ? *options : (ArgandPinsOptions){0}};
    return mount_state(tree,parent,mount,&pins_ops,&state,sizeof(state),ARGAND_ALIGNMENT(Pins),out);
}

ArgandResult argand_pins_set(ArgandTree *tree, ArgandNodeId node, const ArgandPinsOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&pins_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    ((Pins *)state)->options = *options;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pin_mount(ArgandTree *tree, ArgandNodeId pins, ArgandMountOptions mount, const ArgandPin *pin,
                              ArgandNodeId *out)
{
    if (!tree || !pin || !out || !valid_pin(pin)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *parent;
    const ArgandResult result = argand_control_lookup(tree,pins,&pins_ops,&parent);
    if (result != ARGAND_RESULT_OK) return result;
    const Pin state = {.allocator=tree->allocator,.pin=*pin};
    return mount_state(tree,pins,mount,&pin_ops,&state,sizeof(state),ARGAND_ALIGNMENT(Pin),out);
}

ArgandResult argand_pin_set(ArgandTree *tree, ArgandNodeId node, const ArgandPin *pin)
{
    if (!tree || !pin || !valid_pin(pin)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&pin_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    ((Pin *)state)->pin = *pin;
    argand_tree_dirty(tree,ARGAND_INVALIDATE_LAYOUT);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pin_report(const ArgandTree *tree, ArgandNodeId node, ArgandPinReport *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&pin_ops,&state);
    if (result != ARGAND_RESULT_OK) return result;
    *out = ((const Pin *)state)->report;
    return ARGAND_RESULT_OK;
}
