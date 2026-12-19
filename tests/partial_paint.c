/* A stock component whose options change is painted alone.
 *
 * One change is one node painted, and no cell outside that node's clip. What the tree cannot follow is painted with
 * it, as it was before a setter named its node: a component of the application's, or a callback of the application's
 * in a stock one, may draw from the value the program has just set. After each step the frame is compared, field by
 * field of every cell, with the frame of a new tree in the same state, painted from nothing. */
#include "../src/component_internal.h"
#include "../src/frame_internal.h"
#include "bench/counting_allocator.h"
#include <argand/controls.h>
#include <argand/paint.h>
#include <argand/property.h>
#include <argand/scene.h>
#include <argand/shade.h>
#include <argand/widgets.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); \
} } while (0)
#define OK(expr) CHECK((expr) == ARGAND_RESULT_OK)

static const ArgandMountOptions still = {.enabled = true}, live = {.enabled = true, .focusable = true, .hit_testable = true};
static const ArgandRgba ink = {220, 225, 230, 255}, dim = {50, 65, 80, 255};

typedef enum Focus { NOWHERE, ON_SCROLL, ON_BUTTON, ON_ITEM, ON_BOX, ON_LIST } Focus;

/* Everything the nodes paint from. The gauge is the application's own component: it writes the bar's value as a
 * letter, and nothing tells the tree that it does. */
typedef struct Screen {
    CountingHeap heap;
    ArgandTree *tree;
    ArgandCellSize size;
    ArgandNodeId panel, column, title, bar, scroll, button, item, box, list, gauge, veil;
    ArgandProgressOptions bar_options;
    ArgandScrollBarOptions scroll_options;
    ArgandRgba title_ink;
    bool with_gauge;            /* Mount the gauge. */
    bool with_scroll;           /* Mount the scroll bar. */
    bool with_veil;             /* Mount a label over the bar's row. */
    bool shaded;                /* The panel has a shade of the application's. */
    bool hooked;                /* The title has a paint hook of the application's. */
    ArgandControlStyle press_style;
    bool selected, checked;     /* The item's and the checkbox's. */
    ArgandChoiceKind kind;
    size_t row;                 /* The selected one. */
    bool pressed;               /* A pointer holds the button down. */
    Focus focus;
} Screen;

static ArgandResult gauge_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    (void)limits;
    *out = (ArgandCellSize){1, 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult gauge_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult gauge_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Screen *screen = state;
    (void)assigned;
    const char letter = (char)('a' + screen->bar_options.value % 26);
    return argand_paint_glyph(paint, (ArgandCellPoint){0, 0}, (ArgandByteView){&letter, 1}, 1, (ArgandCellStyle){.foreground = ink});
}

/* A panel's background that follows the bar's value too. */
static ArgandResult tint(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const Screen *screen = context;
    (void)sample;
    (void)keep;
    out->style.background = (ArgandRgba){(uint8_t)(screen->bar_options.value * 20), 40, 60, 255};
    return ARGAND_RESULT_OK;
}

static ArgandResult mark(void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    return gauge_paint(context, paint, assigned);
}

static const ArgandComponentOps gauge_ops = {.measure = gauge_measure, .layout = gauge_layout, .paint = gauge_paint};

static ArgandLabelOptions title(const Screen *screen, const char *text)
{
    return (ArgandLabelOptions){.text = {text, strlen(text)},
                                .style = {.width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .tab_stop = 4,
                                          .color = {.foreground = screen->title_ink}}};
}

static ArgandResult key(Screen *screen, uint32_t code)
{
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = code, .state = ARGAND_KEY_PRESS}};
    ArgandDispatchResult dispatched;
    const ArgandResult result = argand_tree_dispatch(screen->tree, &event, (ArgandByteView){0}, NULL, &dispatched);
    argand_tree_pop_intent(screen->tree);
    return result;
}

static ArgandResult pointer(Screen *screen, ArgandEventKind kind, ArgandNodeId over, int32_t x)
{
    ArgandNodeGeometry at;
    OK(argand_tree_geometry(screen->tree, over, &at));
    const ArgandEvent event = {.kind = kind, .data.pointer = {
        .id = 1, .position = {at.bounds.origin.x + x, at.bounds.origin.y}, .has_position = true,
        .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY, .pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY}};
    ArgandDispatchResult dispatched;
    const ArgandResult result = argand_tree_dispatch(screen->tree, &event, (ArgandByteView){0}, NULL, &dispatched);
    argand_tree_pop_intent(screen->tree);
    return result;
}

static ArgandNodeId focused(const Screen *screen)
{
    const ArgandNodeId at[] = {{0}, screen->scroll, screen->button, screen->item, screen->box, screen->list};
    return at[screen->focus];
}

static void move_focus(Screen *screen, Focus focus)
{
    screen->focus = focus;
    OK(argand_tree_set_focus(screen->tree, focused(screen)));
}

static void mount(Screen *screen)
{
    const ArgandPanelOptions panel = {.fill = {20, 28, 36, 255}, .framed = true, .border = {.foreground = dim},
                                      .background = {screen->shaded ? tint : NULL, screen}};
    const ArgandBoxLayout column = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.grow_columns = true}};
    const ArgandLabelOptions name = title(screen, "Transfer"), veil = title(screen, "over");
    const ArgandAllocator allocator = counting_allocator(&screen->heap);
    OK(argand_tree_create(&allocator, &screen->tree));
    ArgandTree *tree = screen->tree;
    OK(argand_panel_mount(tree, (ArgandNodeId){0}, still, &panel, &screen->panel));
    OK(argand_box_layout_mount(tree, screen->panel, still, &column, &screen->column));
    OK(argand_label_mount(tree, screen->column, still, &name, &screen->title));
    if (screen->with_veil) {
        /* The bar and a label share one place. */
        const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK};
        ArgandNodeId both;
        OK(argand_box_layout_mount(tree, screen->column, still, &stack, &both));
        OK(argand_progress_mount(tree, both, still, screen->bar_options, &screen->bar));
        OK(argand_label_mount(tree, both, still, &veil, &screen->veil));
    } else OK(argand_progress_mount(tree, screen->column, still, screen->bar_options, &screen->bar));
    if (screen->with_scroll) OK(argand_scrollbar_mount(tree, screen->column, live, screen->scroll_options, &screen->scroll));
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_ROW, .gap = 1};
    ArgandNodeId presses;
    OK(argand_box_layout_mount(tree, screen->column, still, &row, &presses));
    OK(argand_button_mount(tree, presses, live, (ArgandByteView){"Go", 2}, &screen->press_style, &screen->button));
    OK(argand_item_mount(tree, presses, live, (ArgandByteView){"it", 2}, &screen->press_style, screen->selected, &screen->item));
    OK(argand_checkbox_mount(tree, presses, live, (ArgandByteView){"on", 2}, &screen->press_style, screen->checked, &screen->box));
    const ArgandChoiceEntry rows[] = {{.label = {"one", 3}}, {.label = {"two", 3}}, {.label = {"off", 3}, .disabled = true}, {.label = {"four", 4}}};
    const ArgandChoiceOptions list = {.kind = screen->kind, .entries = rows, .count = 4, .selected = screen->row,
                                      .visible_rows = 3, .style = &screen->press_style};
    OK(argand_choice_mount(tree, screen->column, live, &list, &screen->list));
    if (screen->with_gauge) OK(argand_tree_mount(tree, screen->column, &gauge_ops, screen, still, &screen->gauge));
    if (screen->hooked) {
        const ArgandPaintHook hook = {.after = mark, .user = screen};
        OK(argand_tree_set_paint_hook(tree, screen->title, &hook));
    }
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, screen->size));
    if (screen->pressed) OK(pointer(screen, ARGAND_EVENT_POINTER_DOWN, screen->button, 0));
    if (screen->focus) move_focus(screen, screen->focus);
    if (screen->pressed || screen->focus) OK(argand_tree_publish(tree, screen->size));
}

static const Screen first = {
    .size = {24, 14}, .with_scroll = true,
    .bar_options = {.value = 3, .maximum = 10, .filled = {.foreground = {80, 170, 200, 255}}, .remaining = {.foreground = {50, 65, 80, 255}}},
    .scroll_options = {.content = 60, .viewport = 20, .offset = 12, .thumb = {.foreground = {220, 225, 230, 255}}, .track = {.foreground = {50, 65, 80, 255}}},
    .title_ink = {220, 225, 230, 255},
    .press_style = {.normal = {.foreground = {220, 225, 230, 255}, .background = {30, 40, 50, 255}}, .engaged = {.foreground = {20, 20, 20, 255}, .background = {80, 170, 200, 255}},
                    .focused = {.foreground = {20, 20, 20, 255}, .background = {240, 220, 140, 255}}, .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}}
};

static void same_cells(const ArgandFrame *a, const ArgandFrame *b, int line)
{
    CHECK(a->size.columns == b->size.columns && a->size.rows == b->size.rows);
    for (size_t i = 0; i < (size_t)a->size.columns * a->size.rows; ++i) {
        const FrameCell *p = &a->cells[i], *q = &b->cells[i];
        const ArgandByteView g = argand_frame_glyph_view(p), h = argand_frame_glyph_view(q);
        if (g.count != h.count || (g.count && memcmp(g.data, h.data, g.count)) ||
            memcmp(&p->foreground, &q->foreground, sizeof p->foreground) || p->glyph_owner != q->glyph_owner ||
            memcmp(&p->background.color, &q->background.color, sizeof p->background.color) ||
            p->background.owner != q->background.owner || p->columns != q->columns ||
            p->continuation != q->continuation || p->attached_background != q->attached_background) {
            fprintf(stderr, "line %d: cell %zu,%zu is stale\n", line, i % a->size.columns, i / a->size.columns);
            exit(EXIT_FAILURE);
        }
    }
}

/* Publish: `painted` nodes alone, or every node for `reason`; and the frame is what a new tree shows. */
#define publish(screen, reason, painted) publish_at(screen, reason, painted, __LINE__)
static void publish_at(Screen *screen, ArgandDamageReason reason, uint64_t painted, int line)
{
    const uint64_t before = screen->tree->render.nodes_painted;
    OK(argand_tree_publish(screen->tree, screen->size));
    const ArgandTreeDamage *damage = argand_tree_damage_record(screen->tree);
    const uint64_t nodes = screen->tree->render.nodes_painted - before;
    if (damage->reason != reason || (reason == ARGAND_DAMAGE_PARTIAL && nodes != painted)) {
        fprintf(stderr, "line %d: reason %d, not %d; %u nodes painted, not %u\n", line, (int)damage->reason, (int)reason,
                (unsigned)nodes, (unsigned)painted);
        exit(EXIT_FAILURE);
    }
    Screen *fresh = malloc(sizeof *fresh);
    CHECK(fresh);
    *fresh = *screen;
    fresh->heap = (CountingHeap){0};
    mount(fresh);
    same_cells(argand_tree_frame(screen->tree), argand_tree_frame(fresh->tree), line);
    argand_tree_destroy(fresh->tree);
    free(fresh);
}

/* The last publish changed cells in this node's clip only. */
static void only(const Screen *screen, ArgandNodeId node)
{
    const ArgandTreeDamage *damage = argand_tree_damage_record(screen->tree);
    const ArgandCellRect clip = argand_render_clip(argand_tree_placement(screen->tree, node), screen->size);
    CHECK(damage->count == 1 && clip.size.columns && clip.size.rows);
    CHECK(!memcmp(&damage->rects[0], &clip, sizeof clip));
}

static void set_bar(Screen *screen) { OK(argand_progress_set(screen->tree, screen->bar, screen->bar_options)); }

static void a_progress_bar_is_painted_alone(void)
{
    Screen screen = first;
    mount(&screen);
    ArgandProgressOptions *bar = &screen.bar_options;
    /* Up, to the end, back to nothing: what the longer bar drew is gone. */
    const uint32_t values[] = {4, 10, 0, 7};
    for (size_t i = 0; i < sizeof values / sizeof *values; ++i) {
        bar->value = values[i];
        set_bar(&screen);
        publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
        only(&screen, screen.bar);
    }
    bar->reversed = true;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    bar->ascii = true;
    bar->maximum = 9;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    /* Opaque backgrounds of its own. */
    bar->filled.background = (ArgandRgba){10, 60, 80, 255};
    bar->remaining.background = (ArgandRgba){5, 10, 15, 255};
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    bar->value = 2;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    /* By its property. */
    bar->value = 8;
    OK(argand_tree_property_set(screen.tree, (ArgandPropertyRef){screen.bar, ARGAND_PROPERTY_VALUE}, (ArgandValue){.kind = ARGAND_VALUE_U64, .as.u64 = 8}));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.bar);
    argand_tree_destroy(screen.tree);
}

/* Where the component itself moved: what it says is what a new tree is given. */
static void read_scroll(Screen *screen, uint32_t offset)
{
    const uint32_t before = screen->scroll_options.offset;
    OK(argand_scrollbar_get(screen->tree, screen->scroll, &screen->scroll_options));
    CHECK(screen->scroll_options.offset == offset && offset != before);
}

static void a_scroll_bar_is_painted_alone(void)
{
    Screen screen = first;
    mount(&screen);
    ArgandScrollBarOptions *scroll = &screen.scroll_options;
    /* Down, to the end, back up: the thumb leaves track behind it. */
    const uint32_t offsets[] = {20, 40, 0, 31};
    for (size_t i = 0; i < sizeof offsets / sizeof *offsets; ++i) {
        scroll->offset = offsets[i];
        OK(argand_scrollbar_set(screen.tree, screen.scroll, *scroll));
        publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
        only(&screen, screen.scroll);
    }
    scroll->offset = 5;
    OK(argand_tree_property_set(screen.tree, (ArgandPropertyRef){screen.scroll, ARGAND_PROPERTY_OFFSET}, (ArgandValue){.kind = ARGAND_VALUE_U64, .as.u64 = 5}));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.scroll);

    /* The focus, a key, a drag and the focus gone: what the component answers to an event names its node too. */
    move_focus(&screen, ON_SCROLL);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.scroll);
    OK(key(&screen, ARGAND_KEY_RIGHT));
    read_scroll(&screen, 6);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(pointer(&screen, ARGAND_EVENT_POINTER_DOWN, screen.scroll, 0));
    read_scroll(&screen, 0);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(pointer(&screen, ARGAND_EVENT_POINTER_MOVE, screen.scroll, 21));
    read_scroll(&screen, 40);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.scroll);
    OK(pointer(&screen, ARGAND_EVENT_POINTER_UP, screen.scroll, 21));
    move_focus(&screen, NOWHERE);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);

    /* Both bars at once are two nodes. */
    screen.bar_options.value = 9;
    set_bar(&screen);
    scroll->offset = 3;
    OK(argand_scrollbar_set(screen.tree, screen.scroll, *scroll));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 2);
    argand_tree_destroy(screen.tree);

    /* What the application draws from the focus or the offset follows an event too. */
    screen = first;
    screen.with_gauge = true;
    mount(&screen);
    move_focus(&screen, ON_SCROLL);
    screen.bar_options.value = 5;       /* As a program might, in answer to the same key. */
    OK(argand_progress_set(screen.tree, screen.bar, screen.bar_options));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 3);
    argand_tree_destroy(screen.tree);

    /* No row left for it inside the panel: no cell changes. */
    screen = first;
    screen.size.rows = 2;
    mount(&screen);
    screen.scroll_options.offset = 0;
    OK(argand_scrollbar_set(screen.tree, screen.scroll, screen.scroll_options));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 0);
    CHECK(!argand_tree_damage_record(screen.tree)->count);
    argand_tree_destroy(screen.tree);
}

static void a_press_is_painted_alone(void)
{
    Screen screen = first;
    mount(&screen);
    /* By the program. */
    screen.selected = true;
    OK(argand_item_set(screen.tree, screen.item, true));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.item);
    OK(argand_item_set(screen.tree, screen.item, true));
    CHECK(argand_tree_pending(screen.tree) == ARGAND_INVALIDATE_NONE);
    screen.checked = true;
    OK(argand_checkbox_set(screen.tree, screen.box, true));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.box);
    screen.selected = false;
    OK(argand_tree_property_set(screen.tree, (ArgandPropertyRef){screen.item, ARGAND_PROPERTY_SELECTED}, (ArgandValue){.kind = ARGAND_VALUE_BOOL}));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);

    /* The focus goes from one to the next: the one it left and the one it reached. */
    move_focus(&screen, ON_BUTTON);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.button);
    move_focus(&screen, ON_ITEM);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 2);
    OK(key(&screen, ' '));
    screen.selected = true;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    move_focus(&screen, NOWHERE);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);

    /* Down, off it, on it again and up. A press takes the focus with it. */
    OK(pointer(&screen, ARGAND_EVENT_POINTER_DOWN, screen.button, 0));
    screen.pressed = true;
    screen.focus = ON_BUTTON;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(pointer(&screen, ARGAND_EVENT_POINTER_MOVE, screen.button, -1));
    screen.pressed = false;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(pointer(&screen, ARGAND_EVENT_POINTER_MOVE, screen.button, 0));
    screen.pressed = true;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(pointer(&screen, ARGAND_EVENT_POINTER_UP, screen.button, 0));
    screen.pressed = false;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.button);

    /* Held when the focus is taken from it: the press is cancelled, and no longer shown. */
    OK(pointer(&screen, ARGAND_EVENT_POINTER_DOWN, screen.button, 0));
    screen.pressed = true;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    move_focus(&screen, ON_SCROLL);
    screen.pressed = false;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 2);
    argand_tree_destroy(screen.tree);

    /* A background only while focused: when the focus goes, the panel's is back. */
    screen = first;
    screen.press_style.normal.background = (ArgandRgba){0};
    mount(&screen);
    move_focus(&screen, ON_BUTTON);
    OK(argand_tree_publish(screen.tree, screen.size));
    move_focus(&screen, NOWHERE);
    publish(&screen, ARGAND_DAMAGE_REPLAN, 0);
    argand_tree_destroy(screen.tree);
}

static void a_choice_is_painted_alone(ArgandChoiceKind kind)
{
    Screen screen = first;
    screen.kind = kind;
    mount(&screen);
    /* By the program: also the row that makes a short list scroll, and none. */
    const size_t rows[] = {1, 3, 0, ARGAND_CHOICE_NONE, 1};
    for (size_t i = 0; i < sizeof rows / sizeof *rows; ++i) {
        screen.row = rows[i];
        OK(argand_choice_set(screen.tree, screen.list, rows[i]));
        publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
        only(&screen, screen.list);
    }
    screen.row = 0;
    OK(argand_tree_property_set(screen.tree, (ArgandPropertyRef){screen.list, ARGAND_PROPERTY_SELECTED}, (ArgandValue){.kind = ARGAND_VALUE_U64}));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);

    /* By a person: the focus, two keys (the second steps over the disabled row), a click. */
    move_focus(&screen, ON_LIST);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.list);
    OK(key(&screen, ARGAND_KEY_DOWN));
    screen.row = 1;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(key(&screen, ARGAND_KEY_DOWN));
    screen.row = 3;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    if (kind == ARGAND_CHOICE_SELECT) {
        /* Opened, it asks for more rows. */
        OK(key(&screen, ARGAND_KEY_ENTER));
        OK(argand_tree_publish(screen.tree, screen.size));
        CHECK(argand_tree_damage_record(screen.tree)->reason == ARGAND_DAMAGE_LAYOUT);
        OK(key(&screen, ARGAND_KEY_ESCAPE));
        publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    } else {
        OK(pointer(&screen, ARGAND_EVENT_POINTER_DOWN, screen.list, 0));
        OK(pointer(&screen, ARGAND_EVENT_POINTER_UP, screen.list, 0));
        ArgandChoiceState state;
        OK(argand_choice_get(screen.tree, screen.list, &state));
        screen.row = state.selected;
        CHECK(screen.row == 1);         /* The first row shown of a list that has scrolled. */
        publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    }
    move_focus(&screen, ON_BUTTON);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 2);
    argand_tree_destroy(screen.tree);
}

/* A label's colours are the other paint of a node this far down that a property writes. */
static void a_label_colour_is_painted_alone(void)
{
    Screen screen = first;
    mount(&screen);
    screen.title_ink = (ArgandRgba){250, 200, 90, 255};
    OK(argand_tree_property_set(screen.tree, (ArgandPropertyRef){screen.title, ARGAND_PROPERTY_FOREGROUND},
                                (ArgandValue){.kind = ARGAND_VALUE_RGBA, .as.rgba = screen.title_ink}));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    only(&screen, screen.title);
    argand_tree_destroy(screen.tree);
}

static void what_a_bar_cannot_be_painted_alone_over(void)
{
    /* A background that mixes with what is beneath: whole from then on, and until after it is gone. */
    Screen screen = first;
    mount(&screen);
    screen.bar_options.filled.background = (ArgandRgba){200, 0, 0, 120};
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_REPLAN, 0);
    screen.bar_options.value = 6;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_BENEATH, 0);
    /* A bar that turns round asks for another size. */
    screen.bar_options.filled.background = (ArgandRgba){0};
    screen.bar_options.vertical = true;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    /* An invalidation that names no node, in the same step. */
    screen.bar_options.value = 1;
    set_bar(&screen);
    argand_tree_dirty(screen.tree, ARGAND_INVALIDATE_PAINT);
    publish(&screen, ARGAND_DAMAGE_UNNAMED, 0);
    argand_tree_destroy(screen.tree);

    screen = first;
    screen.with_veil = true;
    mount(&screen);
    screen.bar_options.value = 9;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_OVERLAP, 0);
    argand_tree_destroy(screen.tree);
}

/* Nothing told the tree that these draw the bar's value. They never had to: a setter painted every node. */
static void what_the_tree_cannot_follow_is_painted_with_it(void)
{
    Screen screen = first;
    screen.with_gauge = true;
    mount(&screen);
    screen.bar_options.value = 8;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 2);
    /* Named by the program: its word for what changed, and only that. */
    OK(argand_tree_invalidate(screen.tree, screen.bar, ARGAND_INVALIDATE_PAINT));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    argand_tree_destroy(screen.tree);

    screen = first;
    screen.shaded = true;
    mount(&screen);
    screen.bar_options.value = 8;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_BENEATH, 0);
    /* Without its shade the panel is the tree's own again. */
    screen.shaded = false;
    const ArgandPanelOptions plain = {.fill = {20, 28, 36, 255}, .framed = true, .border = {.foreground = dim}};
    OK(argand_panel_set(screen.tree, screen.panel, &plain));
    publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    screen.bar_options.value = 2;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    argand_tree_destroy(screen.tree);

    screen = first;
    screen.hooked = true;
    mount(&screen);
    screen.bar_options.value = 8;
    set_bar(&screen);
    publish(&screen, ARGAND_DAMAGE_HOOK, 0);
    argand_tree_destroy(screen.tree);
}

/* A setter given what is there already does nothing: no publish is asked for and nothing is allocated. */
#define nothing(screen, expr) do { \
    const size_t calls = (screen).heap.calls; \
    OK(expr); \
    CHECK(argand_tree_pending((screen).tree) == ARGAND_INVALIDATE_NONE && (screen).heap.calls == calls); \
} while (0)

static void the_same_again_does_nothing(void)
{
    Screen screen = first;
    screen.kind = ARGAND_CHOICE_SELECT;
    mount(&screen);
    ArgandTree *tree = screen.tree;
    const ArgandLabelOptions name = title(&screen, "Transfer");
    const ArgandChoiceEntry rows[] = {{.label = {"one", 3}}, {.label = {"two", 3}}, {.label = {"off", 3}, .disabled = true}, {.label = {"four", 4}}};
    ArgandChoiceOptions list = {.kind = ARGAND_CHOICE_SELECT, .entries = rows, .count = 4, .visible_rows = 3, .style = &screen.press_style};
    ArgandControlStyle style = screen.press_style;
    nothing(screen, argand_progress_set(tree, screen.bar, screen.bar_options));
    nothing(screen, argand_scrollbar_set(tree, screen.scroll, screen.scroll_options));
    nothing(screen, argand_label_set(tree, screen.title, &name));
    nothing(screen, argand_button_configure(tree, screen.button, (ArgandByteView){"Go", 2}, &style));
    nothing(screen, argand_item_configure(tree, screen.item, (ArgandByteView){"it", 2}, &style));
    nothing(screen, argand_checkbox_configure(tree, screen.box, (ArgandByteView){"on", 2}, &style));
    nothing(screen, argand_item_set(tree, screen.item, false));
    nothing(screen, argand_choice_set(tree, screen.list, 0));
    nothing(screen, argand_choice_configure(tree, screen.list, &list));
    OK(argand_tree_property_set(tree, (ArgandPropertyRef){screen.bar, ARGAND_PROPERTY_VALUE}, (ArgandValue){.kind = ARGAND_VALUE_U64, .as.u64 = screen.bar_options.value}));
    OK(argand_tree_property_set(tree, (ArgandPropertyRef){screen.title, ARGAND_PROPERTY_TEXT}, (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = {"Transfer", 8}}));
    OK(argand_tree_property_set(tree, (ArgandPropertyRef){screen.title, ARGAND_PROPERTY_FOREGROUND}, (ArgandValue){.kind = ARGAND_VALUE_RGBA, .as.rgba = ink}));
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);

    /* Each of these differs in one field, and is seen. */
    ArgandProgressOptions bar = screen.bar_options;
    bar.ramp = argand_glyph_ramp(ARGAND_RAMP_ASCII);
    OK(argand_progress_set(tree, screen.bar, bar));
    screen.bar_options = bar;
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    screen.scroll_options.focused_track_glyph = argand_glyph_text("=");
    OK(argand_scrollbar_set(tree, screen.scroll, screen.scroll_options));
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    const ArgandLabelOptions other = title(&screen, "Transfar");
    OK(argand_label_set(tree, screen.title, &other));
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    OK(argand_label_set(tree, screen.title, &name));
    publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    style.width.ambiguous = ARGAND_WIDTH_TWO;
    OK(argand_button_configure(tree, screen.button, (ArgandByteView){"Go", 2}, &style));
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    OK(argand_button_configure(tree, screen.button, (ArgandByteView){"Go", 2}, &screen.press_style));
    publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    const ArgandChoiceEntry renamed[] = {rows[0], rows[1], rows[2], {.label = {"five", 4}}};
    list.entries = renamed;
    OK(argand_choice_configure(tree, screen.list, &list));
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    list.entries = rows;
    OK(argand_choice_configure(tree, screen.list, &list));
    publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    /* An open select given its rows again closes, as it did. */
    move_focus(&screen, ON_LIST);
    OK(key(&screen, ARGAND_KEY_ENTER));
    OK(argand_tree_publish(tree, screen.size));
    OK(argand_choice_configure(tree, screen.list, &list));
    publish(&screen, ARGAND_DAMAGE_LAYOUT, 0);
    argand_tree_destroy(tree);
}

/* Publish, and the number of leaves measured for it. */
static void measured(Screen *screen, ArgandDamageReason reason, uint64_t painted, uint64_t leaves, int line)
{
    const uint64_t before = screen->tree->render.leaves_measured;
    publish_at(screen, reason, painted, line);
    const uint64_t now = screen->tree->render.leaves_measured - before;
    if (now == leaves) return;
    fprintf(stderr, "line %d: %u leaves measured, not %u\n", line, (unsigned)now, (unsigned)leaves);
    exit(EXIT_FAILURE);
}

static void a_leaf_is_measured_when_it_changes(void)
{
    Screen screen = first;
    screen.kind = ARGAND_CHOICE_SELECT;
    mount(&screen);
    ArgandTree *tree = screen.tree;
    screen.bar_options.value = 8;
    set_bar(&screen);
    measured(&screen, ARGAND_DAMAGE_PARTIAL, 1, 0, __LINE__);
    /* One label longer: one label measured. */
    const char *const names[] = {"Transfer of one file", "Transfer"};
    for (size_t i = 0; i < 2; ++i) {
        const ArgandLabelOptions name = title(&screen, names[i]);
        OK(argand_label_set(tree, screen.title, &name));
        const uint64_t before = tree->render.leaves_measured;
        OK(argand_tree_publish(tree, screen.size));
        CHECK(tree->render.leaves_measured - before == 1);
        CHECK(argand_tree_placement(tree, screen.title)->preferred.columns == strlen(names[i]));
    }
    /* By its property. */
    OK(argand_tree_property_set(tree, (ArgandPropertyRef){screen.title, ARGAND_PROPERTY_TEXT}, (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = {"Tran", 4}}));
    OK(argand_tree_property_set(tree, (ArgandPropertyRef){screen.title, ARGAND_PROPERTY_TEXT}, (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = {"Transfer", 8}}));
    measured(&screen, ARGAND_DAMAGE_LAYOUT, 0, 1, __LINE__);
    /* A bar that turns, a button with another label and back, and a select that opens and closes. */
    screen.scroll_options.vertical = true;
    OK(argand_scrollbar_set(tree, screen.scroll, screen.scroll_options));
    measured(&screen, ARGAND_DAMAGE_LAYOUT, 0, 1, __LINE__);
    OK(argand_button_configure(tree, screen.button, (ArgandByteView){"Gone", 4}, &screen.press_style));
    OK(argand_tree_publish(tree, screen.size));
    OK(argand_button_configure(tree, screen.button, (ArgandByteView){"Go", 2}, &screen.press_style));
    measured(&screen, ARGAND_DAMAGE_LAYOUT, 0, 1, __LINE__);
    move_focus(&screen, ON_LIST);
    publish(&screen, ARGAND_DAMAGE_PARTIAL, 1);
    OK(key(&screen, ARGAND_KEY_ENTER));
    const uint32_t rows = argand_tree_placement(tree, screen.list)->preferred.rows;
    OK(argand_tree_publish(tree, screen.size));
    CHECK(argand_tree_placement(tree, screen.list)->preferred.rows == rows + 3);
    OK(key(&screen, ARGAND_KEY_ESCAPE));
    measured(&screen, ARGAND_DAMAGE_LAYOUT, 0, 1, __LINE__);
    /* Another width: every leaf again, once. */
    screen.size.columns = 20;
    measured(&screen, ARGAND_DAMAGE_RESIZE, 0, 7, __LINE__);
    argand_tree_destroy(tree);

    /* An application's own leaf is asked at every publish, as it always was. */
    screen = first;
    screen.with_gauge = true;
    mount(&screen);
    screen.bar_options.value = 8;
    set_bar(&screen);
    measured(&screen, ARGAND_DAMAGE_PARTIAL, 2, 1, __LINE__);
    argand_tree_destroy(screen.tree);
}

/* A box without children is a leaf: a spacer, as wide as its padding. */
static void an_empty_box_is_measured_when_it_changes(void)
{
    const ArgandCellSize size = {20, 2};
    const ArgandBoxLayout row = {.kind = ARGAND_BOX_LAYOUT_ROW};
    ArgandBoxLayout space = {.kind = ARGAND_BOX_LAYOUT_ROW, .padding = {.left = 2}};
    ArgandTree *tree;
    ArgandNodeId root, spacer, bar;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, still, &row, &root));
    OK(argand_box_layout_mount(tree, root, still, &space, &spacer));
    OK(argand_progress_mount(tree, root, still, first.bar_options, &bar));
    for (uint32_t left = 2; left < 6; left += 3) {
        space.padding.left = left;
        OK(argand_box_layout_set(tree, spacer, &space));
        OK(argand_tree_publish(tree, size));
        CHECK(argand_tree_placement(tree, bar)->surface.bounds.origin.x == (int32_t)left);
    }
    argand_tree_destroy(tree);
}

static void command(ArgandScene *scene, const char *text)
{
    CHECK(argand_scene_command(scene, (ArgandByteView){text, strlen(text)}) == ARGAND_RESULT_OK);
}

static void a_scene_told_the_same_keeps_its_frame(void)
{
    const ArgandCellSize size = {24, 6};
    const ArgandFrame *shown, *again;
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    command(scene, "[{\"op\":\"box\",\"id\":\"root\",\"kind\":\"column\",\"item\":{\"growColumns\":true}},"
                   "{\"op\":\"label\",\"id\":\"name\",\"parent\":\"root\",\"text\":\"Transfer\"},"
                   "{\"op\":\"button\",\"id\":\"go\",\"parent\":\"root\",\"label\":\"Go\"},"
                   "{\"op\":\"progress\",\"id\":\"bar\",\"parent\":\"root\",\"maximum\":10,\"value\":2}]");
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &shown));
    const ArgandTree *tree = argand_scene_tree(scene);
    const uint64_t publishes = tree->render.publishes, painted = tree->render.nodes_painted;
    command(scene, "[{\"op\":\"progress\",\"id\":\"bar\",\"value\":2},{\"op\":\"label\",\"id\":\"name\",\"text\":\"Transfer\"},"
                   "{\"op\":\"button\",\"id\":\"go\",\"label\":\"Go\"}]");
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    OK(argand_scene_render(scene, size, &again));
    CHECK(again == shown && tree->render.publishes == publishes && tree->render.nodes_painted == painted);
    command(scene, "{\"op\":\"progress\",\"id\":\"bar\",\"value\":3}");
    OK(argand_scene_render(scene, size, &again));
    CHECK(tree->render.publishes == publishes + 1 && tree->render.nodes_painted == painted + 1);
    argand_scene_destroy(scene);
}

int main(void)
{
    a_progress_bar_is_painted_alone();
    a_scroll_bar_is_painted_alone();
    a_press_is_painted_alone();
    a_choice_is_painted_alone(ARGAND_CHOICE_LIST);
    a_choice_is_painted_alone(ARGAND_CHOICE_RADIO);
    a_choice_is_painted_alone(ARGAND_CHOICE_SELECT);
    a_label_colour_is_painted_alone();
    what_a_bar_cannot_be_painted_alone_over();
    what_the_tree_cannot_follow_is_painted_with_it();
    the_same_again_does_nothing();
    a_leaf_is_measured_when_it_changes();
    an_empty_box_is_measured_when_it_changes();
    a_scene_told_the_same_keeps_its_frame();
    puts("A stock component that changes is painted alone, and with it only what the tree cannot follow.");
    return 0;
}
