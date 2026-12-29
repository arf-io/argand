/* Everything that can be clicked, by keyboard: the stops of a component that draws its own, their order, Enter and Space,
 * the mark, dialogs, what is not in view, a tree within another, what keeps Tab, and leaving for what is around. */
#include <argand/clipboard.h>
#include <argand/color.h>
#include <argand/color_map.h>
#include <argand/focus.h>
#include <argand/damage.h>
#include <argand/layout.h>
#include <argand/modal.h>
#include <argand/viewport.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "focus consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandMountOptions live = {.enabled = true, .focusable = true, .hit_testable = true};
static const ArgandCellSize SIZE = {40, 12};
static const ArgandDispatchPolicy tabs = {.traverse_focus = true};
static const ArgandRgba paper = {20, 24, 40, 255}, ink = {150, 160, 190, 255};

/* A component that draws what it is given and does what is clicked, as a program's page does. */
enum { ROOM = 40 };
typedef struct Page {
    ArgandFocusStop stops[ROOM];
    int count, clicked, data, clicks, moves, keys;
    uint32_t last_key;
    bool typing, uses_tab, quiet, lenient, bare, opens;
    ArgandCellPoint at;
    bool hovering;
    ArgandCellPoint over;
    ArgandTree *inner;
    int shown, first, last, asked;      /* sections, for what is not in view */
    const char *drawn;                  /* this sign in every cell, or an x in every other one */
    int bright;                         /* so many cells of the row of the first stop are white */
    ArgandTree *asks;                   /* this tree is asked while painting who has the focus: */
} Page;
static ArgandNodeId painted_focus;

static ArgandResult page_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)state;
    ArgandNodeId child = {0};
    ArgandCellSize size;
    while (argand_measure_child_after(context, child, &child) == ARGAND_RESULT_OK && child.tree) OK(argand_measure_child(context, child, limits, &size));
    *out = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult page_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    ArgandNodeId child = {0};
    for (int i = 0; argand_layout_child_after(context, child, &child) == ARGAND_RESULT_OK && child.tree; ++i)
        OK(argand_layout_place(context, child, (ArgandCellRect){{0, (int32_t)size.rows - 2 + i}, {size.columns, 1}}, i, NULL));
    return ARGAND_RESULT_OK;
}
static ArgandResult page_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Page *page = state;
    if (page->asks) painted_focus = argand_tree_focus(page->asks);
    if (page->bare) OK(argand_paint_glyph(paint, (ArgandCellPoint){1, 0}, (ArgandByteView){"o", 1}, 1, (ArgandCellStyle){.foreground = ink}));
    else OK(argand_paint_fill(paint, (ArgandCellRect){{0, 0}, size}, paper));
    for (int32_t y = 0; y < (int32_t)size.rows && !page->bare; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; x += page->drawn ? 1 : 2)
            OK(argand_paint_glyph(paint, (ArgandCellPoint){x, y}, page->drawn ? (ArgandByteView){page->drawn, strlen(page->drawn)} : (ArgandByteView){"x", 1}, 1, (ArgandCellStyle){.foreground = ink, .background = paper}));
    if (page->bright > 0) OK(argand_paint_fill(paint, (ArgandCellRect){page->stops[0].bounds.origin, {(uint32_t)page->bright, 1}}, (ArgandRgba){255, 255, 255, 255}));
    if (page->bright < 0) OK(argand_paint_fill(paint, (ArgandCellRect){{0, 0}, {size.columns, 4}}, (ArgandRgba){255, 255, 255, 255}));   /* and all around it */
    ArgandResult result = ARGAND_RESULT_OK;
    for (int i = 0; i < page->count && result == ARGAND_RESULT_OK; ++i) result = argand_paint_stop(paint, &page->stops[i]);
    CHECK(page->lenient || result == ARGAND_RESULT_OK);
    return result;
}
static ArgandResult page_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Page *page = state;
    ArgandCellPoint at;
    if (event->kind == ARGAND_EVENT_PASTE) { reply->consume = page->typing; return ARGAND_RESULT_OK; }
    if (event->kind == ARGAND_EVENT_TEXT) { reply->consume = page->typing; return ARGAND_RESULT_OK; }
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) { ++page->moves; page->hovering = event->data.pointer.has_position; if (page->hovering) CHECK(argand_event_local_position(context, &page->over)); }
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) { reply->capture = ARGAND_CAPTURE_TAKE; reply->consume = true; }
    if (event->kind == ARGAND_EVENT_POINTER_UP) {
        reply->capture = ARGAND_CAPTURE_RELEASE;
        reply->consume = true;
        if (!argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
        page->at = at;
        for (int i = page->count - 1; i >= 0; --i) {
            const ArgandCellRect r = page->stops[i].bounds;
            if (at.x < r.origin.x || at.y < r.origin.y || at.x >= r.origin.x + (int32_t)r.size.columns || at.y >= r.origin.y + (int32_t)r.size.rows) continue;
            page->clicked = page->stops[i].id;
            page->data = page->stops[i].data;
            ++page->clicks;
            if (page->opens) page->typing = true;
            break;
        }
    }
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) {
        ++page->keys;
        page->last_key = event->data.key.key;
        if (page->inner && event->data.key.key == ARGAND_KEY_TAB) {
            ArgandDispatchResult out;
            OK(argand_tree_dispatch(page->inner, event, (ArgandByteView){0}, &tabs, &out));
            reply->consume = out.consumed;
            return ARGAND_RESULT_OK;
        }
        reply->consume = event->data.key.key != ARGAND_KEY_TAB ? !page->quiet : page->uses_tab || page->typing;
    }
    return ARGAND_RESULT_OK;
}
static const ArgandComponentOps page_ops = {.measure = page_measure, .layout = page_layout, .paint = page_paint, .event = page_event};

static ArgandNodeId mount(ArgandTree *tree, ArgandNodeId parent, Page *page)
{
    ArgandNodeId node;
    OK(argand_tree_mount(tree, parent, &page_ops, page, live, &node));
    return node;
}
static ArgandNodeId root;     /* of the page that was made last */
static void draw(ArgandTree *tree)
{
    OK(argand_tree_invalidate(tree, root, ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
}
static ArgandDispatchResult give(ArgandTree *tree, uint32_t key, uint32_t modifiers, const char *text)
{
    ArgandDispatchResult out;
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = key, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}};
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){text, text ? strlen(text) : 0}, &tabs, &out));
    return out;
}
static bool tab(ArgandTree *tree) { return give(tree, ARGAND_KEY_TAB, 0, NULL).consumed; }
static bool back(ArgandTree *tree) { return give(tree, ARGAND_KEY_TAB, ARGAND_MOD_SHIFT, NULL).consumed; }
static void pointer(ArgandTree *tree, ArgandEventKind kind, int x, int y)
{
    ArgandDispatchResult out;
    const ArgandEvent event = {.kind = kind, .data.pointer = {.position = {x, y}, .has_position = true, .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                                              .pressed = kind == ARGAND_EVENT_POINTER_DOWN ? ARGAND_BUTTON_PRIMARY : 0}};
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, &tabs, &out));
}
/* The id of the stop with the focus; -1: none has it. */
static int here(const ArgandTree *tree)
{
    ArgandFocusStop stop;
    return argand_tree_focus_stop(tree, NULL, &stop) ? stop.id : -1;
}
/* The id of the stop a press at a cell of the tree is on; -1: on none. 0: on a component that says none. */
static int at(const ArgandTree *tree, int x, int y)
{
    ArgandFocusStop stop = {.id = -9};
    ArgandNodeId node = {0};
    const bool found = argand_tree_stop_at(tree, (ArgandCellPoint){x, y}, &node, &stop);
    CHECK(found ? node.tree == tree : stop.id == -9 && !node.tree);
    return found ? stop.id : -1;
}
static void add(Page *page, int id, int x, int y, int w, int h)
{
    page->stops[page->count++] = (ArgandFocusStop){.bounds = {{x, y}, {(uint32_t)w, (uint32_t)h}}, .id = id};
}
static ArgandTree *one(Page *page, ArgandNodeId *node)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    const ArgandNodeId made = mount(tree, (ArgandNodeId){0}, page);
    root = made;
    if (node) *node = made;
    OK(argand_tree_publish(tree, SIZE));
    OK(argand_tree_set_focus(tree, made));
    return tree;
}

static void order(void)
{
    Page page = {0};
    add(&page, 3, 0, 4, 6, 1);
    add(&page, 2, 20, 1, 6, 1);
    add(&page, 1, 2, 1, 6, 1);
    add(&page, 4, 2, 6, 8, 3);
    page.stops[page.count++] = (ArgandFocusStop){.bounds = {{30, 0}, {4, 1}}, .id = 9, .section = 1};     /* a footer, though it is at the top */
    page.stops[page.count++] = (ArgandFocusStop){.bounds = {{12, 6}, {4, 1}}, .id = 4};                   /* the rest of 4 */
    page.stops[page.count++] = (ArgandFocusStop){.bounds = {{50, 6}, {4, 1}}, .id = 77};                  /* outside: nobody can click it */
    ArgandTree *tree = one(&page, NULL);
    CHECK(here(tree) == -1 && !argand_tree_focus_by_key(tree));
    const int want[] = {1, 2, 3, 4, 9, 1, 2};
    for (size_t i = 0; i < sizeof want / sizeof *want; ++i) { CHECK(tab(tree)); CHECK(here(tree) == want[i]); draw(tree); CHECK(here(tree) == want[i]); }
    CHECK(argand_tree_focus_by_key(tree));
    const int other[] = {1, 9, 4, 3, 2, 1};
    for (size_t i = 0; i < sizeof other / sizeof *other; ++i) { CHECK(back(tree)); CHECK(here(tree) == other[i]); }
    /* It keeps the one it has while that moves, and goes on from where it was when that is gone. */
    CHECK(tab(tree) && here(tree) == 2);
    page.stops[1].bounds.origin = (ArgandCellPoint){20, 5};
    draw(tree);
    CHECK(here(tree) == 2 && tab(tree) && here(tree) == 4 && back(tree) && here(tree) == 2);
    page.stops[1] = page.stops[--page.count];
    draw(tree);
    CHECK(here(tree) == -1 && tab(tree) && here(tree) == 4);
    argand_tree_destroy(tree);
    puts("order: by section, row and column, both ways, round, and with what moves or goes");
}

static void keys(void)
{
    Page page = {0};
    add(&page, 1, 0, 0, 20, 5);
    add(&page, 2, 8, 2, 4, 1);      /* over the middle of the first */
    add(&page, 3, 0, 8, 6, 1);
    ArgandTree *tree = one(&page, NULL);
    /* Before Tab the keys are the program's. */
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == 0 && page.keys == 1);
    CHECK(tab(tree) && here(tree) == 1);
    CHECK(page.keys == 1);          /* and Tab was not one of them */
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == 1 && page.clicked == 1 && page.keys == 1);
    CHECK(here(tree) == 1 && !page.hovering && page.moves == 2);     /* the pointer came and went */
    CHECK(tab(tree) && here(tree) == 2 && give(tree, ' ', 0, " ").consumed && page.clicks == 2 && page.clicked == 2);
    CHECK(tab(tree) && here(tree) == 3 && give(tree, ' ', 0, NULL).consumed && page.clicked == 3);
    /* A key that is held does not press again, and one with others is the program's. */
    ArgandDispatchResult out;
    const ArgandEvent held = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_ENTER, .modifiers = 0, .state = ARGAND_KEY_REPEAT}};
    OK(argand_tree_dispatch(tree, &held, (ArgandByteView){0}, &tabs, &out));
    CHECK(page.clicks == 3 && out.consumed);
    CHECK(give(tree, ARGAND_KEY_ENTER, ARGAND_MOD_CONTROL, NULL).consumed && page.clicks == 3 && page.last_key == ARGAND_KEY_ENTER);
    CHECK(give(tree, ARGAND_KEY_ENTER, ARGAND_MOD_NUM_LOCK, NULL).consumed && page.clicks == 4);
    CHECK(give(tree, ARGAND_KEY_DOWN, 0, NULL).consumed && page.last_key == ARGAND_KEY_DOWN);
    /* An arrow the program used moved something of its own: Enter is the program's then, until the next Tab. */
    CHECK(here(tree) == -1 && give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == 4 && page.last_key == ARGAND_KEY_ENTER);
    CHECK(tab(tree) && here(tree) == 1 && back(tree) && here(tree) == 3);
    CHECK(give(tree, 'm', 0, NULL).consumed && here(tree) == 3);
    /* The pointer takes the mark away, and Tab goes on from where it pressed. */
    pointer(tree, ARGAND_EVENT_POINTER_MOVE, 1, 0);
    CHECK(here(tree) == 3);
    /* One that rests there is where it was after a press with the keys. */
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == 5 && page.clicked == 3);
    CHECK(page.hovering && page.over.x == 1 && page.over.y == 0);
    const ArgandEvent left = {.kind = ARGAND_EVENT_POINTER_MOVE};
    OK(argand_tree_dispatch(tree, &left, (ArgandByteView){0}, &tabs, &out));
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == 6 && !page.hovering);
    pointer(tree, ARGAND_EVENT_POINTER_DOWN, 9, 2);
    CHECK(here(tree) == -1 && !argand_tree_focus_by_key(tree));
    pointer(tree, ARGAND_EVENT_POINTER_UP, 9, 2);
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == 7);     /* the click itself, and no key */
    CHECK(tab(tree) && here(tree) == 3);
    argand_tree_destroy(tree);
    /* Without the policy nothing is different. */
    tree = one(&page, NULL);
    page.keys = 0;
    const ArgandEvent plain = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = ARGAND_KEY_TAB, .modifiers = 0, .state = ARGAND_KEY_PRESS}};
    OK(argand_tree_dispatch(tree, &plain, (ArgandByteView){0}, NULL, &out));
    CHECK(!out.consumed && page.keys == 1 && here(tree) == -1);
    argand_tree_destroy(tree);
    puts("keys: Enter and Space are a click, a held key is one press, and the rest is the program's");
}

static void typing(void)
{
    Page page = {.typing = true};
    add(&page, 1, 0, 0, 6, 1);
    add(&page, 2, 0, 2, 6, 1);
    ArgandNodeId node;
    ArgandTree *tree = one(&page, &node);
    CHECK(tab(tree) && here(tree) == -1 && page.last_key == ARGAND_KEY_TAB);       /* what is typed into has it */
    page.typing = false;
    CHECK(tab(tree) && here(tree) == 1);
    page.typing = true;
    page.quiet = true;
    const int before = page.clicks;
    CHECK(give(tree, ' ', 0, " ").text_delivered && page.clicks == before);        /* a space is written */
    CHECK(here(tree) == -1);                                                       /* and who writes has left the stop */
    page.typing = page.quiet = false;
    CHECK(tab(tree) && here(tree) == 2);
    /* A stop that opens something to type into: the next Enter ends that, and does not press again. */
    page.opens = true;
    const int pressed = page.clicks;
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == pressed + 1 && page.typing && here(tree) == -1);
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && page.clicks == pressed + 1 && page.last_key == ARGAND_KEY_ENTER);
    page.typing = page.opens = false;
    CHECK(back(tree) && here(tree) == 1 && tab(tree) && here(tree) == 2);
    /* For one component. */
    CHECK(argand_tree_tab(tree, node) == ARGAND_TAB_AUTOMATIC);
    page.uses_tab = true;
    page.keys = 0;
    CHECK(tab(tree) && page.keys == 0 && here(tree) == 1);
    OK(argand_tree_set_tab(tree, node, ARGAND_TAB_KEPT));
    CHECK(tab(tree) && page.keys == 1 && here(tree) == 1);
    OK(argand_tree_set_tab(tree, node, ARGAND_TAB_TAKEN));
    page.typing = true;
    CHECK(tab(tree) && page.keys == 1 && here(tree) == 2);
    OK(argand_tree_set_tab(tree, node, ARGAND_TAB_PASSED));
    CHECK(tab(tree) && here(tree) == -1);
    CHECK(argand_tree_set_tab(tree, node, (ArgandTabUse)9) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_tab(NULL, node, ARGAND_TAB_KEPT) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("typing: a field keeps Tab and Space while something is typed, and each component has its setting");
}

/* What the program chooses with keys of its own is where Tab goes on from. */
static void chosen(void)
{
    Page page = {0};
    for (int i = 1; i <= 5; ++i) add(&page, i, 0, i, 6, 1);
    ArgandFocusStop *choice = &page.stops[page.count++];
    *choice = (ArgandFocusStop){.id = 3, .kind = ARGAND_STOP_CHOSEN};
    ArgandTree *tree = one(&page, NULL);
    draw(tree);
    CHECK(here(tree) == -1 && !argand_tree_focus_by_key(tree));                /* nothing is marked by that */
    CHECK(tab(tree) && here(tree) == 4 && back(tree) && here(tree) == 3 && back(tree) && here(tree) == 2);
    /* A marked stop stays, whatever is chosen then, and Tab goes on from it. */
    choice->id = 5;
    draw(tree);
    CHECK(here(tree) == 2 && tab(tree) && here(tree) == 3);
    /* A key of the program takes the mark away and moves the choice. */
    CHECK(give(tree, ARGAND_KEY_UP, 0, NULL).consumed && here(tree) == -1);
    choice->id = 1;
    draw(tree);
    CHECK(here(tree) == -1 && tab(tree) && here(tree) == 2);
    /* A click counts for more than what it chose elsewhere, until a key of the program chooses. */
    pointer(tree, ARGAND_EVENT_POINTER_DOWN, 1, 4);
    pointer(tree, ARGAND_EVENT_POINTER_UP, 1, 4);
    choice->id = 2;
    draw(tree);
    CHECK(here(tree) == -1 && tab(tree) && here(tree) == 5);
    pointer(tree, ARGAND_EVENT_POINTER_DOWN, 1, 4);
    pointer(tree, ARGAND_EVENT_POINTER_UP, 1, 4);
    CHECK(give(tree, ARGAND_KEY_UP, 0, NULL).consumed);
    choice->id = 1;
    draw(tree);
    CHECK(tab(tree) && here(tree) == 2);
    /* With what is not there Tab begins again. What is drawn before a dialog chooses nothing. */
    CHECK(give(tree, ARGAND_KEY_UP, 0, NULL).consumed);
    choice->id = 99;
    draw(tree);
    CHECK(tab(tree) && here(tree) == 1);
    CHECK(give(tree, ARGAND_KEY_UP, 0, NULL).consumed);
    choice->id = 4;
    page.stops[page.count++] = (ArgandFocusStop){.kind = ARGAND_STOP_ALONE};
    add(&page, 11, 0, 2, 6, 1);
    add(&page, 12, 0, 3, 6, 1);
    add(&page, 13, 0, 4, 6, 1);
    page.stops[page.count++] = (ArgandFocusStop){.id = 12, .kind = ARGAND_STOP_CHOSEN};
    draw(tree);
    CHECK(here(tree) == -1 && tab(tree) && here(tree) == 13 && tab(tree) && here(tree) == 11);
    argand_tree_destroy(tree);
    puts("chosen: Tab goes on from what the program chose by itself, once for each choice, with no mark");
}

static void dialog(void)
{
    Page page = {0};
    add(&page, 1, 0, 0, 6, 1);
    add(&page, 2, 0, 2, 6, 1);
    ArgandTree *tree = one(&page, NULL);
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.leaves = true}));
    CHECK(tab(tree) && tab(tree) && here(tree) == 2);
    /* Drawn over all of it. */
    CHECK(at(tree, 5, 0) == 1 && at(tree, 6, 0) == -1 && at(tree, 5, 2) == 2 && at(tree, 10, 5) == -1);
    page.stops[page.count++] = (ArgandFocusStop){.bounds = {{0, 0}, {40, 12}}, .kind = ARGAND_STOP_COVER};
    add(&page, 5, 10, 5, 6, 1);
    add(&page, 6, 20, 5, 6, 1);
    draw(tree);
    CHECK(at(tree, 5, 0) == -1 && at(tree, 10, 5) == 5 && at(tree, 20, 5) == 6 && at(tree, 19, 5) == -1);
    CHECK(here(tree) == -1 && tab(tree) && here(tree) == 5 && tab(tree) && here(tree) == 6 && !argand_tree_tab_leaves(tree, true));
    page.count = 2;
    draw(tree);
    CHECK(here(tree) == 2);                                                        /* back to what opened it */
    /* Or in a corner, and alone. */
    page.stops[page.count++] = (ArgandFocusStop){.kind = ARGAND_STOP_ALONE};
    add(&page, 5, 10, 5, 6, 1);
    add(&page, 6, 20, 5, 6, 1);
    draw(tree);
    CHECK(at(tree, 5, 0) == -1 && at(tree, 10, 5) == 5);
    CHECK(tab(tree) && here(tree) == 5 && tab(tree) && here(tree) == 6 && !argand_tree_tab_leaves(tree, false));
    CHECK(tab(tree) && here(tree) == 5 && back(tree) && here(tree) == 6);          /* it keeps the focus until it closes */
    page.count = 2;
    draw(tree);
    CHECK(here(tree) == 2 && !tab(tree));
    argand_tree_destroy(tree);
    puts("dialog: it keeps the focus, whatever it covers, and gives it back");
}

static bool same_node(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }
/* A button draws itself as the focused one, by argand_tree_focus. When Tab has left the tree it must not, or two things on the
 * screen look chosen: it, and what has the focus outside. */
static void looks_left(void)
{
    Page page = {0};
    add(&page, 1, 0, 0, 6, 1);
    ArgandNodeId node;
    ArgandTree *tree = one(&page, &node);
    page.asks = tree;
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_NONE, .leaves = true}));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(tab(tree) && here(tree) == 1);
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, node));
    CHECK(!tab(tree));                                                             /* out, and painted anew for that */
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, (ArgandNodeId){0}));
    CHECK(same_node(argand_tree_focus(tree), node));                       /* the place is kept all the same */
    CHECK(tab(tree));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, node));
    OK(argand_tree_focus_outside(tree));                                           /* the host says it */
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, (ArgandNodeId){0}));
    CHECK(give(tree, ARGAND_KEY_DOWN, 0, NULL).consumed);                          /* a key it used: it is in again */
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, node));
    OK(argand_tree_focus_outside(tree));
    OK(argand_tree_publish(tree, SIZE));
    pointer(tree, ARGAND_EVENT_POINTER_DOWN, 1, 0);                                /* and so with a press on it */
    pointer(tree, ARGAND_EVENT_POINTER_UP, 1, 0);
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, node));
    OK(argand_tree_focus_outside(tree));
    OK(argand_tree_publish(tree, SIZE));
    OK(argand_tree_set_focus(tree, node));                                         /* the program names a place; where the focus is, the host knows */
    OK(argand_tree_publish(tree, SIZE));
    CHECK(same_node(painted_focus, (ArgandNodeId){0}));
    argand_tree_destroy(tree);
    puts("leaving: nothing is drawn as focused while the focus is outside");
}

static void leaving(void)
{
    Page page = {0}, second = {0};
    add(&page, 1, 0, 0, 6, 1);
    add(&page, 2, 0, 2, 6, 1);
    add(&second, 7, 0, 0, 6, 1);
    ArgandNodeId node;
    ArgandTree *tree = one(&page, &node);
    (void)mount(tree, node, &second);
    draw(tree);
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.leaves = true}));
    OK(argand_tree_focus_outside(tree));
    CHECK(!argand_tree_tab_leaves(tree, false) && !argand_tree_tab_leaves(tree, true));
    CHECK(tab(tree) && here(tree) == 1 && argand_tree_tab_leaves(tree, true) && !argand_tree_tab_leaves(tree, false));
    CHECK(tab(tree) && here(tree) == 2 && tab(tree) && here(tree) == 7 && argand_tree_tab_leaves(tree, false));
    CHECK(!tab(tree) && here(tree) == -1);
    CHECK(tab(tree) && here(tree) == 1 && !back(tree) && here(tree) == -1);
    CHECK(back(tree) && here(tree) == 7 && back(tree) && here(tree) == 2);
    OK(argand_tree_set_focus_options(tree, NULL));                                 /* while it runs */
    CHECK(tab(tree) && here(tree) == 7 && tab(tree) && here(tree) == 1 && !argand_tree_tab_leaves(tree, true));
    /* Who comes in with Tab goes to the first stop, and types nothing into what had the focus before. */
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.leaves = true}));
    OK(argand_tree_set_focus(tree, node));
    page.typing = true;
    page.keys = 0;
    OK(argand_tree_focus_outside(tree));
    CHECK(tab(tree) && page.keys == 0 && here(tree) == 1);
    OK(argand_tree_set_tab(tree, node, ARGAND_TAB_KEPT));
    OK(argand_tree_focus_outside(tree));
    CHECK(tab(tree) && page.keys == 0 && here(tree) == 1 && tab(tree) && page.keys == 1);
    OK(argand_tree_focus_outside(tree));                                           /* a key it used: the focus is in it again */
    CHECK(give(tree, ARGAND_KEY_DOWN, 0, NULL).consumed && tab(tree) && page.keys == 3);
    argand_tree_destroy(tree);
    puts("leaving: after the last and before the first Tab is for what is around, when that is asked for");
}

/* A page of which one section is in view. */
static bool bring(void *user, const ArgandFocusReveal *reveal, int32_t *section)
{
    Page *page = user;
    const int64_t next = (int64_t)(reveal->from < page->first ? page->first - 1 : reveal->from > page->last ? page->last + 1 : reveal->from) + (reveal->reverse ? -1 : 1);
    if (next < page->first || next > page->last) return false;
    if (!reveal->asking) { page->asked = (int)next; }
    *section = (int32_t)next;
    return true;
}
static void scroll(Page *page, int section)
{
    page->shown = section;
    page->count = 0;
    page->stops[page->count++] = (ArgandFocusStop){.bounds = {{0, 0}, {5, 1}}, .id = 100, .section = 0};
    page->stops[page->count++] = (ArgandFocusStop){.bounds = {{0, 11}, {5, 1}}, .id = 200, .section = 1000};
    page->stops[page->count++] = (ArgandFocusStop){.bounds = {{3, 4}, {5, 1}}, .id = 1, .data = section, .section = section};
    page->stops[page->count++] = (ArgandFocusStop){.bounds = {{3, 6}, {5, 1}}, .id = 2, .data = section, .section = section};
}
static void beyond(void)
{
    Page page = {.first = 1, .last = 4};
    scroll(&page, 1);
    ArgandNodeId node;
    ArgandTree *tree = one(&page, &node);
    OK(argand_tree_set_focus_reveal(tree, node, bring, &page));
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.leaves = true}));
    CHECK(tab(tree) && here(tree) == 100);
    ArgandFocusStop stop;
    for (int section = 1; section <= 4; ++section) {
        page.asked = 0;
        CHECK(!argand_tree_tab_leaves(tree, false) && page.asked == 0);
        CHECK(tab(tree) && page.asked == section);
        if (section > 1) {
            CHECK(here(tree) == -1);                                               /* it is on its way */
            draw(tree);
            CHECK(here(tree) == -1 && give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed);
            scroll(&page, section);
            draw(tree);
        }
        CHECK(argand_tree_focus_stop(tree, NULL, &stop) && stop.id == 1 && stop.data == section);
        CHECK(tab(tree) && argand_tree_focus_stop(tree, NULL, &stop) && stop.id == 2 && stop.data == section);
    }
    CHECK(tab(tree) && here(tree) == 200 && argand_tree_tab_leaves(tree, false));
    CHECK(back(tree) && argand_tree_focus_stop(tree, NULL, &stop) && stop.id == 2 && stop.data == 4);
    CHECK(back(tree) && back(tree) && page.asked == 3);
    CHECK(back(tree) && page.asked == 2);                                          /* who does not wait goes further */
    scroll(&page, 2);
    draw(tree);
    CHECK(argand_tree_focus_stop(tree, NULL, &stop) && stop.id == 2 && stop.data == 2);
    CHECK(page.clicks == 0);
    CHECK(argand_tree_set_focus_reveal(NULL, node, bring, &page) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    /* The library's own viewport brings what has the focus into view. */
    OK(argand_tree_create(NULL, &tree));
    ArgandNodeId port, column, items[8];
    OK(argand_viewport_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, (ArgandViewportOptions){.scroll_rows = true}, &port));
    const ArgandBoxLayout four = {.kind = ARGAND_BOX_LAYOUT_COLUMN, .fallback = {.rows = {4, 4, true}, .grow_columns = true}};
    OK(argand_box_layout_mount(tree, port, (ArgandMountOptions){.enabled = true}, &four, &column));
    Page rows[8] = {0};
    for (int i = 0; i < 8; ++i) {
        rows[i].quiet = true;
        OK(argand_tree_mount(tree, column, &page_ops, &rows[i], live, &items[i]));
    }
    OK(argand_tree_publish(tree, SIZE));
    for (int i = 0; i < 8; ++i) {
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        ArgandNodeGeometry g;
        const ArgandNodeId focus = argand_tree_focus(tree);
        CHECK(focus.slot == items[i].slot);
        OK(argand_tree_geometry(tree, focus, &g));
        CHECK(g.clip.size.rows == 4);
    }
    CHECK(tab(tree));
    OK(argand_tree_publish(tree, SIZE));
    ArgandViewportView view;
    OK(argand_viewport_view(tree, port, &view));
    CHECK(argand_tree_focus(tree).slot == items[0].slot && view.effective.rows == 0);
    argand_tree_destroy(tree);
    puts("beyond: a section that is not in view is brought there, and so is what is in a viewport");
}

static void inner(void)
{
    Page page = {0}, inside = {0};
    add(&page, 1, 0, 0, 6, 1);
    add(&page, 2, 0, 2, 6, 1);
    add(&inside, 11, 0, 0, 6, 1);
    add(&inside, 12, 0, 2, 6, 1);
    page.inner = one(&inside, NULL);
    ArgandNodeId node;
    ArgandTree *tree = one(&page, &node);
    OK(argand_tree_set_focus_options(page.inner, &(ArgandFocusOptions){.leaves = true}));
    OK(argand_tree_focus_outside(page.inner));
    OK(argand_tree_set_tab(tree, node, ARGAND_TAB_INNER));
    for (int turn = 0; turn < 2; ++turn) {
        CHECK(tab(tree) && here(page.inner) == 11 && here(tree) == -1);
        CHECK(tab(tree) && here(page.inner) == 12 && here(tree) == -1);
        CHECK(tab(tree) && here(page.inner) == -1 && here(tree) == 1);
        CHECK(tab(tree) && here(page.inner) == -1 && here(tree) == 2);
    }
    CHECK(back(tree) && here(tree) == 1);
    CHECK(back(tree) && here(tree) == -1 && here(page.inner) == 12);
    CHECK(back(tree) && here(page.inner) == 11 && back(tree) && here(tree) == 2 && here(page.inner) == -1);
    /* From nowhere the tree within is asked first the other way too. */
    OK(argand_tree_focus_outside(page.inner));
    ArgandTree *other = one(&page, &node);
    OK(argand_tree_set_tab(other, node, ARGAND_TAB_INNER));
    CHECK(back(other) && here(page.inner) == 12 && here(other) == -1);
    CHECK(back(other) && here(page.inner) == 11 && back(other) && here(other) == 2 && here(page.inner) == -1);
    /* What begins to show a tree of its own is asked first, wherever Tab was in it before; saying so again changes nothing. */
    OK(argand_tree_set_tab(other, node, ARGAND_TAB_AUTOMATIC));
    CHECK(tab(other) && here(other) == 1);
    OK(argand_tree_focus_outside(page.inner));
    OK(argand_tree_set_tab(other, node, ARGAND_TAB_INNER));
    CHECK(here(other) == -1);
    CHECK(tab(other) && here(page.inner) == 11 && here(other) == -1);
    CHECK(tab(other) && tab(other) && here(other) == 1 && here(page.inner) == -1);
    OK(argand_tree_set_tab(other, node, ARGAND_TAB_INNER));
    CHECK(here(other) == 1 && tab(other) && here(other) == 2);
    argand_tree_destroy(other);
    argand_tree_destroy(tree);
    argand_tree_destroy(page.inner);
    puts("inner: a tree within a component is gone through at its place");
}

/* How far the mark differs from what was there, and whether what is written can still be read. */
typedef enum Marked { ALL, EDGE, LINE } Marked;
static void look(const ArgandFrame *before, const ArgandFrame *after, ArgandCellRect at, Marked how)
{
    const bool edge = how != ALL;
    for (int32_t y = 0; y < (int32_t)SIZE.rows; ++y)
        for (int32_t x = 0; x < (int32_t)SIZE.columns; ++x) {
            ArgandCellView a, b;
            OK(argand_frame_cell(before, (ArgandCellPoint){x, y}, &a));
            OK(argand_frame_cell(after, (ArgandCellPoint){x, y}, &b));
            const int32_t dx = x - at.origin.x, dy = y - at.origin.y;
            const bool in = dx >= 0 && dy >= 0 && dx < (int32_t)at.size.columns && dy < (int32_t)at.size.rows;
            const bool on = in && (!edge || !dx || !dy || dx == (int32_t)at.size.columns - 1 || dy == (int32_t)at.size.rows - 1);
            if (how == LINE && on) {
                /* A thin line on what was there: seen by 3 to 1 at least, and nothing behind it is changed. */
                CHECK(!memcmp(&a.style.background, &b.style.background, sizeof a.style.background));
                if (a.glyph.count == 1 && a.glyph.data[0] == 'x') CHECK(b.glyph.count == 1 && b.glyph.data[0] == 'x');
                else CHECK(b.glyph.count == 3 && (uint8_t)b.glyph.data[0] == 0xe2 && ((uint8_t)b.glyph.data[1] == 0x94 || (uint8_t)b.glyph.data[1] == 0x95));
                CHECK(argand_color_contrast(b.style.foreground, b.style.background) >= 3);
                continue;
            }
            CHECK(a.glyph.count == b.glyph.count && !memcmp(a.glyph.data ? a.glyph.data : "", b.glyph.data ? b.glyph.data : "", a.glyph.count));
            if (!on) { CHECK(!memcmp(&a.style.background, &b.style.background, sizeof a.style.background)); continue; }
            CHECK(argand_color_contrast(a.style.background, b.style.background) >= 4.5);
            if (b.glyph.count) CHECK(argand_color_contrast(b.style.foreground, b.style.background) >= 4.5);
        }
}
static void mark(void)
{
    const ArgandRgba grounds[][2] = {{{20, 24, 40, 255}, {150, 160, 190, 255}}, {{250, 250, 245, 255}, {60, 60, 60, 255}},
                                     {{120, 120, 120, 255}, {130, 130, 130, 255}}, {{200, 30, 30, 255}, {90, 10, 10, 255}}};
    for (size_t g = 0; g < sizeof grounds / sizeof *grounds; ++g) {
        ArgandColorMap *map = NULL;
        const ArgandColorPair pairs[] = {{paper, grounds[g][0]}, {ink, grounds[g][1]}};
        OK(argand_color_map_create(NULL, pairs, 2, &map));
        for (int style = 0; style <= ARGAND_GLYPHS_SHAPES_SEXTANTS; ++style) {
            Page page = {0};
            add(&page, 1, 3, 1, 8, 1);
            add(&page, 2, 5, 3, 12, 5);
            ArgandTree *tree = one(&page, NULL);
            OK(argand_tree_set_glyph_style(tree, (ArgandGlyphStyle)style));
            OK(argand_tree_set_color_map(tree, map));
            draw(tree);
            ArgandFrame *plain = NULL;
            OK(argand_frame_copy(NULL, argand_tree_frame(tree), &plain));
            CHECK(tab(tree) && argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE);
            OK(argand_tree_publish(tree, SIZE));
            look(plain, argand_tree_frame(tree), page.stops[0].bounds, ALL);
            CHECK(tab(tree));
            OK(argand_tree_publish(tree, SIZE));
            look(plain, argand_tree_frame(tree), page.stops[1].bounds, LINE);
            /* Every setting, while it runs. */
            OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_EDGE}));
            OK(argand_tree_publish(tree, SIZE));
            look(plain, argand_tree_frame(tree), page.stops[1].bounds, EDGE);
            OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_FILL}));
            OK(argand_tree_publish(tree, SIZE));
            look(plain, argand_tree_frame(tree), page.stops[1].bounds, ALL);
            OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_EDGE, .color = {255, 200, 0, 255}}));
            OK(argand_tree_publish(tree, SIZE));
            ArgandCellView cell;
            OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){5, 3}, &cell));
            CHECK(cell.style.background.red == 255 && cell.style.background.green == 200 && cell.style.background.blue == 0);
            OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_NONE}));
            OK(argand_tree_publish(tree, SIZE));
            look(plain, argand_tree_frame(tree), (ArgandCellRect){0}, ALL);
            /* The pointer takes it away. */
            OK(argand_tree_set_focus_options(tree, NULL));
            OK(argand_tree_publish(tree, SIZE));
            pointer(tree, ARGAND_EVENT_POINTER_DOWN, 30, 11);
            OK(argand_tree_publish(tree, SIZE));
            look(plain, argand_tree_frame(tree), (ArgandCellRect){0}, ALL);
            argand_frame_destroy(plain);
            argand_tree_destroy(tree);
        }
        argand_color_map_destroy(map);
    }
    Page page = {0};
    ArgandTree *tree = one(&page, NULL);
    CHECK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = (ArgandFocusMark)7}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_focus_options(NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* What has no color is shown by what is written. */
    add(&page, 1, 3, 1, 8, 1);
    add(&page, 2, 4, 3, 13, 5);
    ArgandTerminalColors mono = {.depth = ARGAND_DEPTH_MONO};
    OK(argand_tree_set_terminal_colors(tree, &mono));
    draw(tree);
    CHECK(tab(tree));
    OK(argand_tree_publish(tree, SIZE));
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){3, 1}, &cell));
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == '[');
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){4, 1}, &cell));
    CHECK(cell.glyph.data[0] == 'x' && cell.letters & ARGAND_LETTERS_UNDERLINE && cell.letters & ARGAND_LETTERS_BOLD);
    argand_tree_destroy(tree);
    ArgandFocusMark which;
    const char *names[] = {"automatic", "fill", "edge", "none"};
    for (int i = 0; i < 4; ++i) CHECK(argand_focus_mark_parse(names[i], &which) == ARGAND_RESULT_OK && which == (ArgandFocusMark)i);
    const char *others[] = {"calm", "fill", "strong", "none"};
    for (int i = 0; i < 4; ++i) CHECK(argand_focus_mark_parse(others[i], &which) == ARGAND_RESULT_OK && which == (ArgandFocusMark)i);
    CHECK(argand_focus_mark_parse("glow", &which) == ARGAND_RESULT_INVALID_ARGUMENT && which == ARGAND_FOCUS_MARK_NONE);
    CHECK(argand_focus_mark_parse(NULL, &which) == ARGAND_RESULT_INVALID_ARGUMENT);
    puts("mark: seen and read on dark, light, gray and red, in every glyph style, and where there is no color");
}

/* Letters that nobody can read, as those of a page behind smoked glass, are not brought out by the mark. */
static void unseen(void)
{
    const ArgandRgba behind[] = {{36, 22, 36, 255}, {40, 22, 41, 255}, {226, 193, 209, 255}};
    for (int i = 0; i < 3; ++i) {
        ArgandColorMap *map = NULL;
        const ArgandColorPair pairs[] = {{paper, {39, 21, 40, 255}}, {ink, behind[i]}};
        OK(argand_color_map_create(NULL, pairs, 2, &map));
        Page page = {.drawn = "T"};
        add(&page, 1, 3, 1, 8, 1);
        ArgandTree *tree = one(&page, NULL);
        OK(argand_tree_set_color_map(tree, map));
        draw(tree);
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){4, 1}, &cell));
        const double seen = argand_color_contrast(cell.style.foreground, cell.style.background);
        CHECK(argand_color_contrast(cell.style.background, (ArgandRgba){39, 21, 40, 255}) >= 4.5);
        CHECK(i < 2 ? seen < 1.1 : seen >= 4.5);
        argand_tree_destroy(tree);
        argand_color_map_destroy(map);
    }
    puts("unseen: what could not be read before cannot be read in the mark");
}

/* An edge over a picture is whole: no block of the picture bites a piece out of it. Lines and letters stay. */
static void whole_edge(void)
{
    static const struct { const char *drawn; bool stays; } signs[] = {{"\xe2\x96\x88", false}, {"\xe2\xa3\xbf", false}, {"\xf0\x9f\xac\x82", false}, {"\xf0\x9c\xb4\x80", false},
                                                                       {"\xe2\x94\x80", true}, {"\xe2\x97\x8f", true}, {"A", true}};
    for (size_t i = 0; i < sizeof signs / sizeof *signs; ++i) {
        Page page = {.drawn = signs[i].drawn};
        add(&page, 1, 3, 1, 8, 1);
        add(&page, 2, 5, 3, 12, 5);
        ArgandTree *tree = one(&page, NULL);
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_EDGE}));
        draw(tree);
        const size_t count = strlen(signs[i].drawn);
        ArgandCellView cell;
        /* One row is filled, and what is in it stays. */
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){4, 1}, &cell));
        CHECK(cell.glyph.count == count && !memcmp(cell.glyph.data, signs[i].drawn, count));
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        for (int32_t y = 3; y < 8; ++y)
            for (int32_t x = 5; x < 17; ++x) {
                OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &cell));
                const bool within = y > 3 && y < 7 && x > 5 && x < 16;
                if (within || signs[i].stays) CHECK(cell.glyph.count == count && !memcmp(cell.glyph.data, signs[i].drawn, count));
                else CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == ' ');
            }
        /* And it is back when the mark is gone. */
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_NONE}));
        OK(argand_tree_publish(tree, SIZE));
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){5, 3}, &cell));
        CHECK(cell.glyph.count == count && !memcmp(cell.glyph.data, signs[i].drawn, count));
        argand_tree_destroy(tree);
    }
    puts("whole edge: a picture under it takes no bite out of it");
}

/* The calm mark: a thin line that takes the place of pictures and lines, while letters stay and take its color. */
static ArgandCellView at_cell(ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &cell));
    return cell;
}
static bool shows(ArgandCellView cell, const char *glyph) { return cell.glyph.count == strlen(glyph) && !memcmp(cell.glyph.data, glyph, cell.glyph.count); }
static bool colored(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

static void calm(void)
{
    static const struct { const char *drawn; bool line; } signs[] = {{" ", true}, {"\xe2\x96\x88", true}, {"\xe2\xa3\xbf", true}, {"\xf0\x9f\xac\x82", true},
                                                                      {"\xf0\x9c\xb4\x80", true}, {"\xe2\x94\x83", true}, {"\xe2\x97\x8f", false}, {"A", false}};
    for (size_t i = 0; i < sizeof signs / sizeof *signs; ++i) for (int plain = 0; plain < 2; ++plain) {
        Page page = {.drawn = signs[i].drawn};
        add(&page, 1, 5, 3, 12, 5);
        ArgandTree *tree = one(&page, NULL);
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.ascii = plain}));
        draw(tree);
        const ArgandCellView was = at_cell(tree, 5, 3), inner = at_cell(tree, 8, 5);
        const ArgandRgba behind = was.style.background;
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        const ArgandCellView corner = at_cell(tree, 5, 3), top = at_cell(tree, 9, 3), side = at_cell(tree, 16, 5), last = at_cell(tree, 16, 7), within = at_cell(tree, 8, 5);
        CHECK(within.glyph.count == inner.glyph.count && colored(within.style.foreground, inner.style.foreground));
        if (signs[i].line) {
            CHECK(shows(corner, plain ? "+" : "\xe2\x95\xad") && shows(top, plain ? "-" : "\xe2\x94\x80") && shows(side, plain ? "|" : "\xe2\x94\x82") &&
                  shows(last, plain ? "+" : "\xe2\x95\xaf"));
            CHECK(colored(top.style.background, behind) && colored(top.style.foreground, (ArgandRgba){255, 191, 0, 255}));
        } else {
            /* Nothing but letters: a line there is none, so the edge is filled, and what is written stays. */
            CHECK(shows(top, signs[i].drawn) && !colored(top.style.background, behind) && shows(side, signs[i].drawn));
        }
        /* And it is back when the mark is gone. */
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.mark = ARGAND_FOCUS_MARK_NONE}));
        OK(argand_tree_publish(tree, SIZE));
        const ArgandCellView back = at_cell(tree, 5, 3);
        CHECK(back.glyph.count == was.glyph.count && !memcmp(back.glyph.data ? back.glyph.data : "", was.glyph.data ? was.glyph.data : "", was.glyph.count));
        argand_tree_destroy(tree);
    }
    /* Two rows are filled, three have the line. */
    for (uint32_t rows = 2; rows < 4; ++rows) {
        Page page = {0};
        add(&page, 1, 5, 3, 12, rows);
        ArgandTree *tree = one(&page, NULL);
        draw(tree);
        const ArgandRgba behind = at_cell(tree, 5, 3).style.background;
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        CHECK(colored(at_cell(tree, 5, 3).style.background, behind) == (rows == 3));
        argand_tree_destroy(tree);
    }
    puts("calm: a thin line round pictures and lines, letters stay, small things are filled");
}

/* A program's accent is taken where it is seen by 3 to 1, and only there. */
static void accent(void)
{
    static const struct { ArgandRgba wish; bool taken; } wishes[] = {{{240, 67, 79, 255}, true}, {{90, 200, 190, 255}, true}, {{40, 44, 70, 255}, false}, {{0, 0, 0, 255}, false}};
    for (size_t i = 0; i < sizeof wishes / sizeof *wishes; ++i) {
        ArgandColorMap *map = NULL;
        const ArgandColorPair pairs[] = {{paper, {20, 24, 40, 255}}, {ink, {150, 160, 190, 255}}};
        OK(argand_color_map_create(NULL, pairs, 2, &map));
        Page page = {0};
        add(&page, 1, 5, 3, 12, 5);
        ArgandTree *tree = one(&page, NULL);
        OK(argand_tree_set_color_map(tree, map));
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.accent = wishes[i].wish}));
        draw(tree);
        CHECK(tab(tree));
        OK(argand_tree_publish(tree, SIZE));
        ArgandCellView top = at_cell(tree, 9, 3);
        CHECK(colored(top.style.foreground, wishes[i].taken ? wishes[i].wish : (ArgandRgba){255, 191, 0, 255}));
        CHECK(argand_color_contrast(top.style.foreground, top.style.background) >= 3);
        /* It changes with the palette, while the mark is there, and gives way to a color that the program sets. */
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.accent = {200, 220, 120, 255}}));
        CHECK(argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE);
        OK(argand_tree_publish(tree, SIZE));
        CHECK(colored(at_cell(tree, 9, 3).style.foreground, (ArgandRgba){200, 220, 120, 255}));
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.accent = {200, 220, 120, 255}, .color = {1, 2, 3, 255}}));
        OK(argand_tree_publish(tree, SIZE));
        CHECK(colored(at_cell(tree, 9, 3).style.foreground, (ArgandRgba){1, 2, 3, 255}));
        /* Taken back, that color goes, even one that would be seen as well. */
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.accent = {200, 220, 120, 255}, .color = {250, 250, 250, 255}}));
        OK(argand_tree_publish(tree, SIZE));
        CHECK(colored(at_cell(tree, 9, 3).style.foreground, (ArgandRgba){250, 250, 250, 255}));
        OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.accent = {200, 220, 120, 255}}));
        OK(argand_tree_publish(tree, SIZE));
        CHECK(colored(at_cell(tree, 9, 3).style.foreground, (ArgandRgba){200, 220, 120, 255}));
        argand_tree_destroy(tree);
        argand_color_map_destroy(map);
    }
    puts("accent: a program's color where it is seen, the library's where it is not");
}

/* Over a picture that moves the mark keeps its color: a few bright cells that come and go do not make it flicker. */
static ArgandRgba marked_in(ArgandTree *tree, Page *page, int bright)
{
    page->bright = bright;
    OK(argand_tree_invalidate(tree, root, ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), page->stops[0].bounds.origin, &cell));
    return cell.style.background;
}
static void steady(void)
{
    Page page = {0};
    add(&page, 1, 3, 1, 12, 1);
    add(&page, 2, 3, 6, 12, 1);
    ArgandTree *tree = one(&page, NULL);
    draw(tree);
    CHECK(tab(tree));
    const ArgandRgba amber = marked_in(tree, &page, 0);
    CHECK(amber.red == 255 && amber.green == 191 && amber.blue == 0);
    for (int i = 0; i < 12; ++i) {
        const ArgandRgba now = marked_in(tree, &page, i % 4 * 3);
        CHECK(now.red == amber.red && now.green == amber.green && now.blue == amber.blue);
    }
    /* What is under it changes for good: then the mark does too, and goes on with what it has. */
    const ArgandRgba other = marked_in(tree, &page, -1);
    CHECK(argand_color_contrast(other, (ArgandRgba){255, 255, 255, 255}) >= 3);
    /* A color of the program's own is kept whatever is under it. */
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.color = {250, 250, 250, 255}}));
    CHECK(marked_in(tree, &page, -1).red == 250);
    OK(argand_tree_set_focus_options(tree, NULL));
    /* Elsewhere it is chosen anew. */
    CHECK(tab(tree));
    OK(argand_tree_publish(tree, SIZE));
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree), page.stops[1].bounds.origin, &cell));
    CHECK(cell.style.background.red == 255 && cell.style.background.green == 191);
    argand_tree_destroy(tree);
    puts("steady: a moving picture does not change the mark's color, another ground does");
}

/* A window of the library's own, over a page that draws its own. */
static void modal(void)
{
    Page page = {0}, asks = {0};
    add(&page, 1, 0, 0, 6, 1);
    add(&page, 2, 0, 2, 6, 1);
    add(&asks, 5, 0, 0, 3, 1);
    add(&asks, 6, 4, 0, 3, 1);
    ArgandTree *tree;
    ArgandNodeId stack, layer;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_modal_stack_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &stack));
    const ArgandNodeId under = mount(tree, stack, &page);
    OK(argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.leaves = true}));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(tab(tree) && tab(tree) && here(tree) == 2 && argand_tree_tab_leaves(tree, false));
    OK(argand_modal_push(tree, stack, &(ArgandModalLayerOptions){.bounds = {{10, 4}, {20, 3}}, .dismissible = true}, &layer));
    (void)mount(tree, layer, &asks);
    OK(argand_tree_publish(tree, SIZE));
    for (int turn = 0; turn < 2; ++turn) {
        CHECK(tab(tree) && here(tree) == 5 && !argand_tree_tab_leaves(tree, true));
        CHECK(tab(tree) && here(tree) == 6 && !argand_tree_tab_leaves(tree, false));
    }
    CHECK(give(tree, ARGAND_KEY_ENTER, 0, NULL).consumed && asks.clicked == 6 && !page.clicks);
    bool removed;
    OK(argand_modal_dismiss(tree, stack, false, &removed));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(removed && argand_tree_focus(tree).slot == under.slot && tab(tree) && here(tree) == 1);
    argand_tree_destroy(tree);
    puts("modal: the keys stay in the top layer, and are given back");
}

/* Stops of a node that is painted alone. */
static void parts(void)
{
    Page page = {0}, second = {.bare = true};
    add(&page, 1, 0, 0, 6, 1);
    add(&second, 7, 0, 0, 6, 1);
    add(&second, 8, 8, 0, 6, 1);
    ArgandNodeId node;
    ArgandTree *tree = one(&page, &node);
    const ArgandNodeId below = mount(tree, node, &second);
    OK(argand_tree_publish(tree, SIZE));
    second.stops[1].id = 9;
    OK(argand_tree_invalidate(tree, below, ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    ArgandDamageView damage;
    OK(argand_tree_damage(tree, &damage));
    CHECK(damage.reason == ARGAND_DAMAGE_PARTIAL);
    CHECK(tab(tree) && here(tree) == 1 && tab(tree) && here(tree) == 7 && tab(tree) && here(tree) == 9 && tab(tree) && here(tree) == 1);
    /* With the mark in the frame all of it is painted, so that none is left behind. */
    OK(argand_tree_publish(tree, SIZE));
    OK(argand_tree_invalidate(tree, below, ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(argand_tree_damage(tree, &damage) == ARGAND_RESULT_OK && damage.reason != ARGAND_DAMAGE_PARTIAL);
    argand_tree_destroy(tree);
    puts("parts: a node that is painted alone says its stops again");
}

/* Memory that runs out at the n-th time, and what is still held. */
typedef struct Heap { long left; size_t held; } Heap;
static void *take(void *context, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    (void)alignment;
    if (heap->left-- <= 0) return NULL;
    heap->held += bytes;
    return malloc(bytes);
}
static void give_back(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)alignment;
    if (address) ((Heap *)context)->held -= bytes;
    free(address);
}
static void memory(void)
{
    int failed = 0;
    for (long left = 0;; ++left) {
        Heap heap = {.left = left};
        const ArgandAllocator allocator = {&heap, take, give_back};
        Page page = {.lenient = true};
        for (int i = 0; i < ROOM; ++i) add(&page, i, 0, i % 12, 6, 1);
        ArgandTree *tree = NULL;
        ArgandNodeId node;
        ArgandResult result = argand_tree_create(&allocator, &tree);
        if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree, (ArgandNodeId){0}, &page_ops, &page, live, &node);
        for (int i = 0; i < 3 && result == ARGAND_RESULT_OK; ++i) {
            OK(argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT));
            result = argand_tree_publish(tree, SIZE);
        }
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        failed += result != ARGAND_RESULT_OK;
        argand_tree_destroy(tree);
        CHECK(!heap.held);
        if (result == ARGAND_RESULT_OK) break;
    }
    CHECK(failed > 10);
    puts("memory: every time it can run out, and all of it is given back");
}

/* What nobody asked for is not there: with stops and without a Tab a frame is what it was. */
static void unasked(void)
{
    Page with = {0}, without = {0};
    add(&with, 1, 3, 1, 8, 1);
    add(&with, 2, 5, 3, 12, 5);
    ArgandTree *a = one(&with, NULL);
    ArgandTree *b = one(&without, NULL);
    for (int i = 0; i < 2; ++i) {
        look(argand_tree_frame(b), argand_tree_frame(a), (ArgandCellRect){0}, ALL);
        pointer(a, ARGAND_EVENT_POINTER_DOWN, 4, 1);
        pointer(a, ARGAND_EVENT_POINTER_UP, 4, 1);
        pointer(b, ARGAND_EVENT_POINTER_DOWN, 4, 1);
        pointer(b, ARGAND_EVENT_POINTER_UP, 4, 1);
        OK(argand_tree_publish(a, SIZE));
        OK(argand_tree_publish(b, SIZE));
    }
    argand_tree_destroy(a);
    argand_tree_destroy(b);
    puts("unasked: no mark without a key");
}

static void refused(void)
{
    CHECK(argand_paint_stop(NULL, &(ArgandFocusStop){0}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!argand_tree_focus_stop(NULL, NULL, NULL) && !argand_tree_tab_leaves(NULL, false) && !argand_tree_focus_by_key(NULL) && !argand_tree_stop_at(NULL, (ArgandCellPoint){0, 0}, NULL, NULL));
    CHECK(argand_tree_focus_outside(NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* An unknown kind fails the paint, and the frame that was there stays. */
    Page page = {0};
    add(&page, 1, 0, 0, 4, 1);
    ArgandTree *tree = one(&page, NULL);
    CHECK(tab(tree) && here(tree) == 1);
    page.stops[page.count++] = (ArgandFocusStop){.bounds = {{0, 0}, {4, 1}}, .kind = (ArgandStopKind)5};
    page.lenient = true;
    OK(argand_tree_invalidate(tree, root, ARGAND_INVALIDATE_PAINT));
    CHECK(argand_tree_publish(tree, SIZE) == ARGAND_RESULT_INVALID_ARGUMENT && here(tree) == 1);
    argand_tree_destroy(tree);
    puts("refused: what is not there and what is unknown");
}

int main(void)
{
    order();
    keys();
    typing();
    chosen();
    dialog();
    leaving();
    looks_left();
    beyond();
    inner();
    mark();
    unseen();
    whole_edge();
    calm();
    accent();
    steady();
    modal();
    parts();
    memory();
    unasked();
    refused();
    return 0;
}
