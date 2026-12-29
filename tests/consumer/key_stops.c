/* Hints of keys that can be pressed: by pointer, by finger and with Tab and Enter, for the component the reader works with,
 * through a host's own way of giving a key. */
#include <argand/focus.h>
#include <argand/layout.h>
#include <argand/scene.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "key stops line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize SIZE = {40, 12};
static const int FOOT = 11;
static const ArgandKeyChord quits[] = {{.key = 'q'}};
static const ArgandDispatchPolicy policy = {.traverse_focus = true, .reserved = quits, .reserved_count = 1};

/* A list above, and a line of hints below it. Each remembers what it heard. */
typedef struct Part {
    ArgandFocusStop stops[12];
    int count, downs, ups, moves, keys, enters, releases;
    uint32_t key, modifiers;
    char text[8];
    bool lenient, ignores, foot, fails;
    ArgandKeyInput inner;                    /* The key a tree within it pressed. */
    ArgandResult answer;
} Part;

static ArgandResult part_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    const Part *part = state;
    ArgandNodeId child = {0};
    ArgandCellSize size;
    while (argand_measure_child_after(context, child, &child) == ARGAND_RESULT_OK && child.tree) OK(argand_measure_child(context, child, limits, &size));
    *out = (ArgandCellSize){limits.columns.max, part->foot ? 1 : limits.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult part_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    ArgandNodeId child = {0};
    while (argand_layout_child_after(context, child, &child) == ARGAND_RESULT_OK && child.tree)
        OK(argand_layout_place(context, child, (ArgandCellRect){{0, FOOT}, {size.columns, 1}}, 1, NULL));
    return ARGAND_RESULT_OK;
}
static ArgandResult part_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Part *part = state;
    OK(argand_paint_fill(paint, (ArgandCellRect){{0, 0}, size}, (ArgandRgba){20, 24, 40, 255}));
    ArgandResult result = ARGAND_RESULT_OK;
    for (int i = 0; i < part->count && result == ARGAND_RESULT_OK; ++i) result = argand_paint_stop(paint, &part->stops[i]);
    CHECK(part->lenient || result == ARGAND_RESULT_OK);
    return result;
}
static ArgandResult part_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Part *part = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) ++part->moves;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        ++part->downs;
        reply->consume = reply->focus = true;
        if (part->inner.key) {
            part->answer = argand_event_press_key(context, &part->inner);
            return part->fails ? ARGAND_RESULT_INVALID_ARGUMENT : part->answer;
        }
    }
    if (event->kind == ARGAND_EVENT_POINTER_UP) ++part->ups;
    if (event->kind == ARGAND_EVENT_TEXT && event->data.text.count < sizeof part->text) {
        memcpy(part->text, event->data.text.data, event->data.text.count);
        part->text[event->data.text.count] = 0;
    }
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state == ARGAND_KEY_RELEASE) ++part->releases;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && event->data.key.key != ARGAND_KEY_TAB) {
        ++part->keys;
        if (event->data.key.key == ARGAND_KEY_ENTER) ++part->enters;
        part->key = event->data.key.key;
        part->modifiers = event->data.key.modifiers;
        reply->consume = !part->ignores && !(part->key >= ' ' && part->key < 127);     /* What types something is heard as text too. */
    }
    return ARGAND_RESULT_OK;
}
static const ArgandComponentOps part_ops = {.measure = part_measure, .layout = part_layout, .paint = part_paint, .event = part_event};

static Part list, foot;
static ArgandTree *tree;
static ArgandNodeId list_node, foot_node;

static void add(Part *part, ArgandStopKind kind, int32_t id, int32_t data, int x, int y, int columns)
{
    CHECK(part->count < 12);
    part->stops[part->count++] = (ArgandFocusStop){.bounds = {{x, y}, {(uint32_t)columns, 1}}, .id = id, .data = data, .kind = kind};
}
static void draw(void)
{
    OK(argand_tree_invalidate(tree, list_node, ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_invalidate(tree, foot_node, ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
}
/* Two things in the list, and "n next   1-9 colour   esc back" below. */
static void begin(void)
{
    static const ArgandMountOptions live = {.enabled = true, .focusable = true, .hit_testable = true};
    list = (Part){0};
    foot = (Part){.foot = true, .ignores = true};
    add(&list, ARGAND_STOP_CLICK, 1, 0, 2, 1, 10);
    add(&list, ARGAND_STOP_CLICK, 2, 0, 2, 3, 10);
    add(&foot, ARGAND_STOP_KEY, 0, 'n', 0, 0, 6);
    add(&foot, ARGAND_STOP_KEY, 8 << 16, '1', 9, 0, 10);
    add(&foot, ARGAND_STOP_KEY, 0, ARGAND_KEY_ESCAPE, 22, 0, 8);
    OK(argand_tree_create(NULL, &tree));
    OK(argand_tree_mount(tree, (ArgandNodeId){0}, &part_ops, &list, live, &list_node));
    OK(argand_tree_mount(tree, list_node, &part_ops, &foot, live, &foot_node));
    draw();
}
static void end(void) { argand_tree_destroy(tree); }

static ArgandDispatchResult key(uint32_t code, uint32_t modifiers, const char *text)
{
    ArgandDispatchResult out;
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = code, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}};
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){text, text ? strlen(text) : 0}, &policy, &out));
    return out;
}
static ArgandDispatchResult point(ArgandPointerId id, ArgandEventKind kind, uint32_t button, int x, int y)
{
    ArgandDispatchResult out;
    const ArgandEvent event = {.kind = kind, .data.pointer = {.id = id, .position = {x, y}, .has_position = true, .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : button,
                                                              .pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : button}};
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, &policy, &out));
    return out;
}
static void click(ArgandPointerId id, int x, int y)
{
    (void)point(id, ARGAND_EVENT_POINTER_DOWN, ARGAND_BUTTON_PRIMARY, x, y);
    (void)point(id, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_PRIMARY, x, y);
}
/* What a host does after each dispatch. The key it gave, 0: none. */
static uint32_t host(void)
{
    ArgandKeyInput made = {0}, second;
    ArgandByteView text;
    if (!argand_tree_take_pressed_key(tree, &made, &text)) return 0;
    CHECK(!argand_tree_take_pressed_key(tree, &second, NULL) && made.state == ARGAND_KEY_PRESS);
    ArgandDispatchResult out;
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY, .data.key = made};
    OK(argand_tree_dispatch(tree, &event, text, &policy, &out));
    return out.reserved ? made.key | 1u << 31 : made.key;
}
static bool on(ArgandNodeId node)
{
    const ArgandNodeId now = argand_tree_focus(tree);
    return now.tree == node.tree && now.slot == node.slot && now.generation == node.generation;
}
static bool stands_on(int32_t data)
{
    ArgandFocusStop stop;
    return argand_tree_focus_by_key(tree) && argand_tree_focus_stop(tree, NULL, &stop) && stop.data == data;
}

static void pressed(void)
{
    begin();
    OK(argand_tree_set_focus(tree, list_node));
    /* The pointer presses the key, and the line of hints does not hear of it. */
    CHECK(point(0, ARGAND_EVENT_POINTER_DOWN, ARGAND_BUTTON_PRIMARY, 3, FOOT).consumed && !host());
    CHECK(point(0, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_PRIMARY, 3, FOOT).consumed);
    CHECK(host() == 'n' && !host());
    CHECK(!foot.downs && !foot.ups && on(list_node));
    CHECK(list.keys == 1 && list.key == 'n' && !strcmp(list.text, "n") && !foot.keys);
    /* The key itself does what it did. */
    (void)key('n', 0, "n");
    CHECK(list.keys == 2 && !host());
    /* Away from it before it comes up, nothing: also when it went down elsewhere, or on another hint. */
    (void)point(0, ARGAND_EVENT_POINTER_DOWN, ARGAND_BUTTON_PRIMARY, 3, FOOT);
    (void)point(0, ARGAND_EVENT_POINTER_MOVE, ARGAND_BUTTON_PRIMARY, 3, 6);
    (void)point(0, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_PRIMARY, 3, 6);
    CHECK(!host() && !list.downs && !list.ups);
    (void)point(0, ARGAND_EVENT_POINTER_DOWN, ARGAND_BUTTON_PRIMARY, 3, FOOT);
    (void)point(0, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_PRIMARY, 23, FOOT);
    CHECK(!host());
    (void)point(0, ARGAND_EVENT_POINTER_DOWN, ARGAND_BUTTON_PRIMARY, 3, 6);
    (void)point(0, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_PRIMARY, 3, FOOT);
    CHECK(!host() && list.downs == 1);
    /* Another button is the component's. */
    foot.ups = 0;
    (void)point(0, ARGAND_EVENT_POINTER_DOWN, ARGAND_BUTTON_SECONDARY, 3, FOOT);
    (void)point(0, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_SECONDARY, 3, FOOT);
    CHECK(!host() && foot.downs == 1 && foot.ups == 1);
    /* Between two hints is no hint, and one that is drawn over is none. */
    click(0, 7, FOOT);
    CHECK(!host() && foot.downs == 2);
    add(&foot, ARGAND_STOP_COVER, 0, 0, 0, 0, 6);
    draw();
    click(0, 3, FOOT);
    CHECK(!host() && foot.downs == 3);
    /* "1-9": each press is the next one, and after the last comes the first. */
    for (uint32_t i = 0; i < 11; ++i) {
        click(0, 12, FOOT);
        CHECK(host() == '1' + i % 9);
    }
    end();
    puts("pressed: a click on a hint is its key, for what the reader works with");
}

/* Where keys are let go as well, the tree lets go of the one a hint pressed, for no finger is on it. */
static void let_go(void)
{
    begin();
    OK(argand_tree_set_focus(tree, list_node));
    click(0, 3, FOOT);
    CHECK(host() == 'n' && list.keys == 1 && !list.releases);
    OK(argand_tree_set_key_releases(tree, true));
    for (int i = 1; i < 4; ++i) {
        click(0, 3, FOOT);
        CHECK(host() == 'n' && list.keys == 1 + i && list.releases == i && !argand_tree_keys_down(tree).count);
    }
    /* One that somebody holds stays down when its hint is pressed too, and goes with its own release. */
    (void)key('n', 0, "n");
    CHECK(argand_tree_keys_down(tree).count == 1);
    click(0, 3, FOOT);
    CHECK(host() == 'n' && list.releases == 3 && argand_tree_keys_down(tree).count == 1);
    const ArgandEvent up = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'n', .state = ARGAND_KEY_RELEASE}};
    ArgandDispatchResult out;
    OK(argand_tree_dispatch(tree, &up, (ArgandByteView){0}, &policy, &out));
    CHECK(list.releases == 4 && !argand_tree_keys_down(tree).count && !foot.releases);
    end();
    puts("let go: a pressed hint leaves no key down");
}

static void by_key(void)
{
    begin();
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && on(list_node) && key(ARGAND_KEY_TAB, 0, NULL).consumed && on(list_node));
    list.keys = 0;
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && on(foot_node) && stands_on('n'));
    /* Enter and Space, as often as one likes: the key is for the list, which is where the reader came from. */
    for (int i = 1; i <= 3; ++i) {
        CHECK(i == 2 ? key(' ', 0, " ").consumed : key(ARGAND_KEY_ENTER, 0, NULL).consumed);
        CHECK(host() == 'n' && list.keys == i && list.key == 'n' && !strcmp(list.text, "n") && !list.enters);
        CHECK(stands_on('n') && on(foot_node) && !foot.keys && !foot.downs && !foot.moves);
        draw();
    }
    /* Also after going on to another hint. */
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && stands_on('1') && key(ARGAND_KEY_ENTER, 0, NULL).consumed && host() == '1' && list.key == '1');
    CHECK(key(ARGAND_KEY_ENTER, 0, NULL).consumed && host() == '2' && list.key == '2');
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && stands_on(ARGAND_KEY_ESCAPE) && key(ARGAND_KEY_ENTER, 0, NULL).consumed && host() == ARGAND_KEY_ESCAPE);
    CHECK(list.key == ARGAND_KEY_ESCAPE && stands_on(ARGAND_KEY_ESCAPE));
    /* What is typed is the hints' own, as before. */
    (void)key('x', 0, "x");
    CHECK(foot.key == 'x' && foot.keys == 1);
    /* When what it came from is not there for it any more, the key is for what has the focus. */
    OK(argand_tree_set_mount_options(tree, list_node, (ArgandMountOptions){.enabled = true, .hit_testable = true}));
    draw();
    CHECK(stands_on(ARGAND_KEY_ESCAPE) && key(ARGAND_KEY_ENTER, 0, NULL).consumed && host() == ARGAND_KEY_ESCAPE && foot.key == ARGAND_KEY_ESCAPE);
    end();
    /* A made key with other ones held says so, and types nothing. */
    begin();
    foot.count = 0;
    add(&foot, ARGAND_STOP_KEY, ARGAND_MOD_CONTROL, 's', 0, 0, 6);
    add(&foot, ARGAND_STOP_KEY, ARGAND_MOD_SHIFT, 'r', 9, 0, 6);
    add(&foot, ARGAND_STOP_KEY, 0, 'q', 20, 0, 6);
    add(&foot, ARGAND_STOP_KEY, 0, ARGAND_KEY_TAB, 30, 0, 6);
    draw();
    OK(argand_tree_set_focus(tree, list_node));
    click(0, 1, FOOT);
    CHECK(host() == 's' && list.modifiers == ARGAND_MOD_CONTROL && !list.text[0]);
    click(0, 10, FOOT);
    CHECK(host() == 'r' && list.modifiers == ARGAND_MOD_SHIFT && !strcmp(list.text, "R"));
    /* The key a host keeps for itself is the host's. */
    list.keys = 0;
    click(0, 21, FOOT);
    CHECK(host() == ('q' | 1u << 31) && !list.keys);
    /* Tab is Tab. */
    click(0, 31, FOOT);
    CHECK(host() == ARGAND_KEY_TAB && on(list_node) && argand_tree_focus_by_key(tree));
    end();
    puts("by key: Tab goes to the hints, Enter and Space press them again and again");
}

static void by_finger(void)
{
    volatile double zero = 0;
    begin();
    /* As large as it is drawn, until a host says how large a finger is. */
    click(1, 3, FOOT);
    CHECK(host() == 'n');
    click(1, 3, FOOT - 1);
    CHECK(!host() && list.downs == 1);
    OK(argand_tree_set_finger_size(tree, (ArgandCellSize){8, 3}));
    CHECK(argand_tree_finger_size(tree).columns == 8 && argand_tree_finger_size(tree).rows == 3);
    /* The last line of the screen has no room below: it takes it above. */
    for (int up = 0; up < 3; ++up) {
        click(1, 3, FOOT - up);
        CHECK(host() == 'n');
    }
    CHECK(list.downs == 1);
    click(1, 3, FOOT - 3);
    CHECK(!host() && list.downs == 2);
    /* It is not for the mouse. */
    OK(argand_tree_set_finger_size(tree, (ArgandCellSize){0}));
    click(1, 3, FOOT - 1);
    CHECK(!host() && list.downs == 3);
    OK(argand_tree_set_finger_size(tree, (ArgandCellSize){8, 3}));
    /* What is large enough as it is drawn stays so, and between two that are not the nearer one is meant. */
    click(1, 6, FOOT);
    CHECK(host() == 'n');
    click(1, 21, FOOT);
    CHECK(!host());
    OK(argand_tree_set_finger_size(tree, (ArgandCellSize){16, 3}));
    click(1, 7, FOOT);
    CHECK(host() == 'n');
    click(1, 8, FOOT);
    CHECK(host() == '1');
    click(1, 21, FOOT);
    CHECK(host() == ARGAND_KEY_ESCAPE);
    OK(argand_tree_set_finger_size(tree, (ArgandCellSize){8, 3}));
    /* What can be clicked itself is not taken by a hint near it. */
    add(&list, ARGAND_STOP_CLICK, 3, 0, 0, FOOT - 1, 10);
    draw();
    click(1, 3, FOOT - 1);
    CHECK(!host() && list.downs == 4);
    /* And back to how it was drawn. */
    OK(argand_tree_set_finger_size(tree, (ArgandCellSize){0, 0}));
    click(1, 15, FOOT - 1);
    CHECK(!host() && list.downs == 5);
    end();
    /* In pixels: as many cells as it takes, and none for what is no size. */
    const ArgandCellSize large = argand_finger_cells(ARGAND_FINGER_PIXELS, 7.2, 14.4), exact = argand_finger_cells(44, 11, 22);
    CHECK(large.columns == 7 && large.rows == 4 && exact.columns == 4 && exact.rows == 2);
    CHECK(argand_finger_cells(1, 9, 18).rows == 1 && argand_finger_cells(1e300, 1e-300, 1).columns == 256);
    CHECK(!argand_finger_cells(0, 9, 18).rows && !argand_finger_cells(44, 0, -1).columns && !argand_finger_cells(0.0 / zero, 9, 0.0 / zero).rows);
    puts("by finger: large enough for one, and the nearest is meant");
}

static void within_another(void)
{
    begin();
    list.inner = (ArgandKeyInput){.key = 'm'};
    click(0, 30, 6);
    CHECK(list.answer == ARGAND_RESULT_OK && host() == 'm' && list.key == 'm' && !strcmp(list.text, "m"));
    /* A callback that fails pressed nothing. */
    list.fails = true;
    ArgandDispatchResult out;
    const ArgandEvent down = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.position = {30, 6}, .has_position = true, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY}};
    CHECK(argand_tree_dispatch(tree, &down, (ArgandByteView){0}, &policy, &out) != ARGAND_RESULT_OK && !host());
    (void)point(0, ARGAND_EVENT_POINTER_UP, ARGAND_BUTTON_PRIMARY, 30, 6);
    /* Nor did one that names no key. */
    list.fails = false;
    list.inner.key = 0x7f;
    CHECK(argand_tree_dispatch(tree, &down, (ArgandByteView){0}, &policy, &out) != ARGAND_RESULT_OK && list.answer == ARGAND_RESULT_INVALID_ARGUMENT && !host());
    end();
    puts("within another: a key pressed in a tree of its own");
}

/* What a hint pressed waits for a loop that publishes before it takes it, also when nothing has the focus; so does the finger. */
static void a_publish_between(void)
{
    ArgandTree *alone;
    ArgandNodeId node;
    ArgandKeyInput pressed = {0};
    ArgandByteView typed = {0};
    ArgandDispatchResult out;
    const ArgandLabelOptions label = {.text = {"1-9 colour", 10}, .keys = true, .style = {.width = {1, 2}, .wrap = ARGAND_WRAP_WORD, .tab_stop = 4}};
    OK(argand_tree_create(NULL, &alone));
    OK(argand_label_mount(alone, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &label, &node));
    OK(argand_tree_publish(alone, SIZE));
    const ArgandCellSize finger = argand_finger_cells(ARGAND_FINGER_PIXELS, 9, 18);
    OK(argand_tree_set_finger_size(alone, finger));
    for (uint32_t wanted = '1'; wanted <= '3'; ++wanted) {
        ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
        OK(argand_tree_dispatch(alone, &event, (ArgandByteView){0}, NULL, &out));
        event.kind = ARGAND_EVENT_POINTER_UP;
        event.data.pointer.pressed = 0;
        OK(argand_tree_dispatch(alone, &event, (ArgandByteView){0}, NULL, &out));
        OK(argand_tree_publish(alone, SIZE));
        CHECK(argand_tree_take_pressed_key(alone, &pressed, &typed) && pressed.key == wanted && typed.count == 1 && (uint8_t)typed.data[0] == wanted);
        CHECK(!argand_tree_take_pressed_key(alone, &pressed, &typed));
        CHECK(argand_tree_finger_size(alone).columns == finger.columns && argand_tree_finger_size(alone).rows == finger.rows);
    }
    argand_tree_destroy(alone);
}

/* Where the window is narrow the line goes on in the next row, between two hints, and each is pressed where it stands. */
static void in_two_rows(void)
{
    static const struct { int x, y; uint32_t key; } places[] = {{0, 0, 'n'}, {4, 0, 'p'}, {0, 1, 'm'}, {7, 1, 'm'}, {11, 1, 'r'}};
    static const char text[] = "n p model   m mirror   r reset";
    static const ArgandLabelOptions label = {.text = {text, sizeof text - 1}, .keys = true, .style = {.width = {1, 2}, .wrap = ARGAND_WRAP_GROUP, .tab_stop = 4}};
    static const ArgandCellSize narrow = {18, 3};
    ArgandTree *alone;
    ArgandNodeId node;
    ArgandDispatchResult out;
    OK(argand_tree_create(NULL, &alone));
    OK(argand_label_mount(alone, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &label, &node));
    OK(argand_tree_publish(alone, narrow));
    for (size_t i = 0; i < sizeof places / sizeof *places; ++i) {
        ArgandKeyInput pressed = {0};
        ArgandByteView typed;
        ArgandEvent event = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .position = {places[i].x, places[i].y}, .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
        OK(argand_tree_dispatch(alone, &event, (ArgandByteView){0}, NULL, &out));
        event.kind = ARGAND_EVENT_POINTER_UP;
        event.data.pointer.pressed = 0;
        OK(argand_tree_dispatch(alone, &event, (ArgandByteView){0}, NULL, &out));
        CHECK(argand_tree_take_pressed_key(alone, &pressed, &typed) && pressed.key == places[i].key);
    }
    argand_tree_destroy(alone);
}

/* A label that is a line of hints. */
static void in_a_label(void)
{
    static const char text[] = "↑ ↓ choose   esc back   click a name";
    ArgandLabelOptions label = {.text = {text, sizeof text - 1}, .style = {.width = {1, 2}, .wrap = ARGAND_WRAP_WORD, .tab_stop = 4, .color = {.foreground = {200, 200, 200, 255}}}};
    begin();
    foot.count = 0;
    static const ArgandMountOptions live = {.enabled = true, .focusable = true, .hit_testable = true};
    ArgandNodeId hints;
    OK(argand_tree_remove(tree, foot_node));
    label.keys = true;
    OK(argand_label_mount(tree, list_node, live, &label, &hints));
    OK(argand_tree_set_focus(tree, list_node));
    OK(argand_tree_publish(tree, SIZE));
    /* "↑", "↓ choose", "esc back", and nothing for what only a pointer does. */
    click(0, 0, FOOT);
    CHECK(host() == ARGAND_KEY_UP);
    click(0, 9, FOOT);
    CHECK(host() == ARGAND_KEY_DOWN && list.key == ARGAND_KEY_DOWN);
    click(0, 13, FOOT);
    CHECK(host() == ARGAND_KEY_ESCAPE);
    click(0, 26, FOOT);
    CHECK(!host());
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && key(ARGAND_KEY_TAB, 0, NULL).consumed && key(ARGAND_KEY_TAB, 0, NULL).consumed);
    CHECK(on(hints) && stands_on(ARGAND_KEY_UP) && key(ARGAND_KEY_ENTER, 0, NULL).consumed && host() == ARGAND_KEY_UP && list.key == ARGAND_KEY_UP && stands_on(ARGAND_KEY_UP));
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && stands_on(ARGAND_KEY_DOWN) && key(ARGAND_KEY_TAB, 0, NULL).consumed && stands_on(ARGAND_KEY_ESCAPE));
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && on(list_node));
    /* A line without a key is no stop, nor is it one when the hints are only text again. */
    label.text = (ArgandByteView){"click a name", 12};
    OK(argand_label_set(tree, hints, &label));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(key(ARGAND_KEY_TAB, 0, NULL).consumed && on(list_node) && key(ARGAND_KEY_TAB, 0, NULL).consumed && on(list_node));
    label.keys = false;
    label.text = (ArgandByteView){text, sizeof text - 1};
    OK(argand_label_set(tree, hints, &label));
    OK(argand_tree_publish(tree, SIZE));
    click(0, 13, FOOT);
    CHECK(!host());
    /* A panel's title is a title. */
    ArgandNodeId none;
    label.keys = true;
    CHECK(argand_panel_mount(tree, list_node, live, &(ArgandPanelOptions){.framed = true, .title = label}, &none) == ARGAND_RESULT_INVALID_ARGUMENT);
    end();
    puts("in a label: its hints are pressed, and its other words are not");
}

/* The same in a scene: the word "keys" is all of it. */
static void in_a_scene(void)
{
    static const char with[] = "{\"op\":\"label\",\"id\":\"hints\",\"text\":\"n next   esc back\",\"keys\":true}";
    static const char without[] = "{\"op\":\"label\",\"id\":\"hints\",\"text\":\"n next   esc back\",\"keys\":false}";
    ArgandScene *scene;
    const ArgandFrame *frame;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    tree = argand_scene_tree(scene);
    /* From without to with and back, on the same element. */
    for (int round = 0; round < 3; ++round) {
        const char *json = round == 1 ? with : without;
        const ArgandResult said = argand_scene_command(scene, (ArgandByteView){json, strlen(json)});
        if (said) fprintf(stderr, "%s\n", argand_scene_error(scene));
        OK(said);
        OK(argand_scene_render(scene, SIZE, &frame));
        click(0, 10, 0);
        CHECK(host() == (round == 1 ? ARGAND_KEY_ESCAPE : 0));
        (void)key(ARGAND_KEY_TAB, 0, NULL);
        CHECK(argand_tree_focus_by_key(tree) == (round == 1) && (argand_tree_focus(tree).tree == NULL) == (round != 1));
        if (round == 1) CHECK(stands_on('n') && key(ARGAND_KEY_ENTER, 0, NULL).consumed && host() == 'n');
    }
    argand_scene_destroy(scene);
}

static void refused(void)
{
    begin();
    static const struct { int32_t id, data; } bad[] = {{0, 0}, {0, -5}, {0, 7}, {0, 0x7f}, {-1, 'a'}, {1 << 15, 'a'}, {2 << 16, '~'}, {1 << 16, ARGAND_KEY_F12}};
    foot.lenient = true;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        foot.count = 0;
        add(&foot, ARGAND_STOP_KEY, bad[i].id, bad[i].data, 0, 0, 6);
        OK(argand_tree_invalidate(tree, foot_node, ARGAND_INVALIDATE_PAINT));
        CHECK(argand_tree_publish(tree, SIZE) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    foot.count = 0;
    draw();
    CHECK(argand_tree_set_finger_size(NULL, (ArgandCellSize){1, 1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_finger_size(tree, (ArgandCellSize){300, 1}) == ARGAND_RESULT_INVALID_ARGUMENT && !argand_tree_finger_size(tree).columns);
    ArgandKeyInput made;
    CHECK(!argand_tree_take_pressed_key(NULL, &made, NULL) && !argand_tree_take_pressed_key(tree, NULL, NULL) && !argand_tree_take_pressed_key(tree, &made, NULL));
    CHECK(argand_event_press_key(NULL, &made) != ARGAND_RESULT_OK && !argand_tree_finger_size(NULL).rows);
    end();
    puts("refused: no key, one that is unknown, and more than there are");
}

int main(void)
{
    pressed();
    let_go();
    by_key();
    by_finger();
    within_another();
    a_publish_between();
    in_a_label();
    in_two_rows();
    in_a_scene();
    refused();
    return 0;
}
