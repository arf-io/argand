/* The keys that are down: what a tree keeps of them, and who hears that they are let go. */
#include <argand/component.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok); exit(1); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

/* A log of what each part heard: its letter, then + press, * repeat, - release, ( focus and ) no focus. */
static char heard[512];
static size_t length;

typedef struct Part { char name; bool takes; size_t down_then, down_updating; ArgandTimeUs every; } Part;

static void hear(char part, char what, uint32_t key)
{
    CHECK(length + 5 < sizeof heard);
    heard[length++] = part;
    heard[length++] = what;
    if (key) heard[length++] = key < 0x80 ? (char)key : key == ARGAND_KEY_TAB ? 'T' : '?';
    heard[length++] = ' ';
    heard[length] = 0;
}

static void expect(const char *text, int line)
{
    if (strcmp(heard, text)) {
        fprintf(stderr, "%s:%d: heard \"%s\", not \"%s\"\n", __FILE__, line, heard, text);
        exit(1);
    }
    length = 0;
    heard[0] = 0;
}
#define EXPECT(text) expect(text, __LINE__)

static ArgandResult event(void *state, ArgandEventContext *context, const ArgandEvent *e, ArgandEventReply *reply)
{
    Part *part = state;
    if (e->kind == ARGAND_EVENT_FOCUS_GAIN) hear(part->name, '(', 0);
    if (e->kind == ARGAND_EVENT_FOCUS_LOSS) hear(part->name, ')', 0);
    if (e->kind != ARGAND_EVENT_KEY || argand_event_phase(context) == ARGAND_EVENT_PREVIEW) return ARGAND_RESULT_OK;
    hear(part->name, "+*-"[e->data.key.state], e->data.key.key);
    const ArgandKeysView down = argand_event_keys_down(context);
    part->down_then = down.count;
    if (e->data.key.state == ARGAND_KEY_RELEASE) CHECK(!argand_keys_have(down, e->data.key.key));
    reply->consume = part->takes;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *state, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Part *part = state;
    part->down_updating = info.keys.count;
    if (part->every) reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + part->every};
    return ARGAND_RESULT_OK;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *preferred)
{
    (void)state;
    for (size_t i = 0; i < argand_measure_child_count(context); ++i) {
        ArgandNodeId child;
        ArgandCellSize size;
        OK(argand_measure_child_at(context, i, &child));
        OK(argand_measure_child(context, child, limits, &size));
    }
    *preferred = (ArgandCellSize){limits.columns.max, limits.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state;
    (void)paint;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    for (size_t i = 0; i < argand_layout_child_count(context); ++i) {
        ArgandNodeId child;
        OK(argand_layout_child_at(context, i, &child));
        OK(argand_layout_place(context, child, (ArgandCellRect){{(int32_t)i, 0}, {1, assigned.rows}}, 0, NULL));
    }
    return ARGAND_RESULT_OK;
}

typedef struct World { ArgandTree *tree; Part root, a, b; ArgandNodeId root_id, a_id, b_id; } World;

static void open_world(World *w, bool releases)
{
    static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint, .event = event, .update = update};
    *w = (World){.root = {.name = 'r'}, .a = {.name = 'a', .takes = true, .every = 1000}, .b = {.name = 'b', .takes = true, .every = 1000}};
    const ArgandMountOptions part = {.enabled = true, .focusable = true, .hit_testable = true};
    /* Not what the world before this one heard when it went. */
    length = 0;
    heard[0] = 0;
    OK(argand_tree_create(NULL, &w->tree));
    OK(argand_tree_mount(w->tree, (ArgandNodeId){0}, &ops, &w->root, (ArgandMountOptions){.enabled = true}, &w->root_id));
    OK(argand_tree_mount(w->tree, w->root_id, &ops, &w->a, part, &w->a_id));
    OK(argand_tree_mount(w->tree, w->root_id, &ops, &w->b, part, &w->b_id));
    OK(argand_tree_set_key_releases(w->tree, releases));
    OK(argand_tree_publish(w->tree, (ArgandCellSize){4, 1}));
    OK(argand_tree_set_focus(w->tree, w->a_id));
    EXPECT("a( ");
}

static ArgandDispatchResult send(ArgandTree *tree, ArgandKeyInput key, ArgandTimeUs at, const ArgandDispatchPolicy *policy)
{
    ArgandDispatchResult out;
    const ArgandEvent e = {.kind = ARGAND_EVENT_KEY, .at = at, .data.key = key};
    OK(argand_tree_dispatch(tree, &e, (ArgandByteView){0}, policy, &out));
    return out;
}
#define DOWN(k) ((ArgandKeyInput){.key = (k)})
#define AGAIN(k) ((ArgandKeyInput){.key = (k), .state = ARGAND_KEY_REPEAT})
#define UP(k) ((ArgandKeyInput){.key = (k), .state = ARGAND_KEY_RELEASE})

static size_t count(const World *w) { return argand_tree_keys_down(w->tree).count; }

static void as_before(void)
{
    World w;
    open_world(&w, false);
    CHECK(!argand_tree_key_releases(w.tree) && !argand_tree_key_hold(w.tree).repeats);
    send(w.tree, DOWN('w'), 10, NULL);
    CHECK(!count(&w) && !argand_event_keys_down(NULL).count && !argand_tree_keys_down(NULL).count);
    OK(argand_tree_set_focus(w.tree, w.b_id));
    /* A release that a host sends is delivered whether or not anybody saw the press. */
    send(w.tree, UP('w'), 20, NULL);
    EXPECT("a+w a) b( b-w ");
    OK(argand_tree_tick(w.tree, 5000000, ARGAND_MOTION_FULL));
    EXPECT("");
    argand_tree_destroy(w.tree);
}

static void several_and_their_places(void)
{
    World w;
    open_world(&w, true);
    /* On a French keyboard the key at W types Z, and the one at A types Q. */
    send(w.tree, (ArgandKeyInput){.key = 'z', .place = 'w'}, 10, NULL);
    send(w.tree, (ArgandKeyInput){.key = 'q', .place = 'a'}, 20, NULL);
    send(w.tree, DOWN(ARGAND_KEY_UP), 30, NULL);
    CHECK(w.a.down_then == 3);
    const ArgandKeysView down = argand_tree_keys_down(w.tree);
    CHECK(down.count == 3 && down.keys[0].key == 'z' && down.keys[0].place == 'w' && down.keys[0].since == 10 && down.keys[2].since == 30);
    CHECK(argand_keys_have_place(down, 'w') && argand_keys_have_place(down, 'a') && !argand_keys_have_place(down, 'z'));
    CHECK(argand_keys_have(down, 'z') && !argand_keys_have(down, 'w') && argand_keys_have_place(down, ARGAND_KEY_UP));
    /* Pressed again, and repeated: still one key, down since the first press. */
    send(w.tree, (ArgandKeyInput){.key = 'z', .place = 'w', .state = ARGAND_KEY_REPEAT}, 40, NULL);
    send(w.tree, (ArgandKeyInput){.key = 'z', .place = 'w'}, 50, NULL);
    CHECK(count(&w) == 3 && argand_tree_keys_down(w.tree).keys[0].since == 10);
    OK(argand_tree_tick(w.tree, 60, ARGAND_MOTION_FULL));
    CHECK(w.a.down_updating == 3 && w.root.down_updating == 3 && !w.b.down_updating);
    EXPECT("a+z a+q a+? a*z a+z ");
    /* The one in the middle goes, with Shift down by now: it is let go as the key that was pressed. */
    send(w.tree, (ArgandKeyInput){.key = 'Q', .place = 'a', .modifiers = ARGAND_MOD_SHIFT, .state = ARGAND_KEY_RELEASE}, 70, NULL);
    EXPECT("a-q ");
    CHECK(count(&w) == 2 && !argand_keys_have_place(argand_tree_keys_down(w.tree), 'a'));
    argand_tree_destroy(w.tree);
}

static void nobody_keeps_a_key(void)
{
    World w;
    open_world(&w, true);
    send(w.tree, DOWN('w'), 10, NULL);
    send(w.tree, DOWN('d'), 11, NULL);
    OK(argand_tree_set_focus(w.tree, w.b_id));
    EXPECT("a+w a+d a-w a-d a) b( ");
    CHECK(!count(&w));
    /* W is let go with its finger: nobody hears it twice. D still repeats, and that is b's. */
    CHECK(send(w.tree, UP('w'), 20, NULL).consumed);
    send(w.tree, AGAIN('d'), 21, NULL);
    CHECK(count(&w) == 1);
    send(w.tree, UP('d'), 22, NULL);
    EXPECT("b*d b-d ");

    /* A component that does not take the key lets those around it hear the press, and the release too. */
    w.b.takes = false;
    send(w.tree, DOWN('x'), 30, NULL);
    OK(argand_tree_set_focus(w.tree, (ArgandNodeId){0}));
    EXPECT("b+x r+x b-x r-x b) ");
    send(w.tree, UP('x'), 31, NULL);

    /* The window goes, and with it the component's focus. */
    OK(argand_tree_set_focus(w.tree, w.a_id));
    send(w.tree, DOWN('w'), 40, NULL);
    ArgandDispatchResult out;
    const ArgandEvent cancel = {.kind = ARGAND_EVENT_HOST_CANCEL, .at = 41, .data.reason = ARGAND_CANCEL_FOCUS_LOSS};
    OK(argand_tree_dispatch(w.tree, &cancel, (ArgandByteView){0}, NULL, &out));
    EXPECT("a( a+w a-w a) ");
    CHECK(!count(&w));

    /* Or only the keyboard does. */
    OK(argand_tree_set_focus(w.tree, w.a_id));
    send(w.tree, DOWN('w'), 50, NULL);
    OK(argand_tree_let_go_keys(w.tree, 51));
    CHECK(!count(&w) && argand_tree_focus(w.tree).slot == w.a_id.slot);
    EXPECT("a( a+w a-w ");
    /* Pressed anew it is a press like any other. */
    send(w.tree, DOWN('w'), 60, NULL);
    send(w.tree, UP('w'), 61, NULL);
    EXPECT("a+w a-w ");

    /* The component goes while a key is down. */
    send(w.tree, DOWN('w'), 70, NULL);
    OK(argand_tree_remove(w.tree, w.a_id));
    OK(argand_tree_publish(w.tree, (ArgandCellSize){4, 1}));
    CHECK(!count(&w));

    /* No releases any more. */
    OK(argand_tree_set_focus(w.tree, w.b_id));
    length = 0;
    w.b.takes = true;
    send(w.tree, DOWN('w'), 80, NULL);
    OK(argand_tree_set_key_releases(w.tree, false));
    EXPECT("b+w b-w ");
    argand_tree_destroy(w.tree);
}

/* Tab moves on for as long as it is down, and each one it leaves hears no more of it. */
static void focus_moves_by_a_key(void)
{
    World w;
    open_world(&w, true);
    w.a.takes = w.b.takes = false;
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    send(w.tree, DOWN(ARGAND_KEY_TAB), 10, &policy);
    send(w.tree, AGAIN(ARGAND_KEY_TAB), 20, &policy);
    CHECK(argand_tree_focus(w.tree).slot == w.a_id.slot);
    CHECK(send(w.tree, UP(ARGAND_KEY_TAB), 30, &policy).consumed);
    EXPECT("a+T r+T a-T r-T a) b( b*T r*T b-T r-T b) a( ");
    argand_tree_destroy(w.tree);
}

static void reserved_keys(void)
{
    World w;
    open_world(&w, true);
    const ArgandKeyChord quit = {.key = 'q', .modifiers = ARGAND_MOD_CONTROL};
    const ArgandDispatchPolicy policy = {.reserved = &quit, .reserved_count = 1};
    const ArgandKeyInput press = {.key = 'q', .modifiers = ARGAND_MOD_CONTROL}, release = {.key = 'q', .modifiers = ARGAND_MOD_CONTROL, .state = ARGAND_KEY_RELEASE};
    CHECK(send(w.tree, press, 10, &policy).reserved && !count(&w));
    CHECK(send(w.tree, release, 11, &policy).reserved);
    EXPECT("");
    /* Pressed as itself, and Control after it: the tree saw it go down. */
    send(w.tree, DOWN('q'), 20, &policy);
    CHECK(!send(w.tree, release, 21, &policy).reserved);
    EXPECT("a+q a-q ");
    argand_tree_destroy(w.tree);
}

static void by_repeats(void)
{
    World w;
    open_world(&w, false);
    OK(argand_tree_set_key_hold(w.tree, (ArgandKeyHold){.repeats = true}));
    send(w.tree, DOWN('w'), 1000, NULL);
    w.a.every = w.b.every = 0;
    OK(argand_tree_tick(w.tree, 2000, ARGAND_MOTION_FULL));
    ArgandDeadline next = argand_tree_next_update(w.tree);
    CHECK(next.scheduled && next.at == 701000 && count(&w) == 1);
    /* A terminal says every repeat as a press. */
    send(w.tree, DOWN('w'), 600000, NULL);
    next = argand_tree_next_update(w.tree);
    CHECK(next.scheduled && next.at == 750000);
    OK(argand_tree_tick(w.tree, 749999, ARGAND_MOTION_FULL));
    EXPECT("a+w a+w ");
    OK(argand_tree_tick(w.tree, 750000, ARGAND_MOTION_FULL));
    EXPECT("a-w ");
    CHECK(!count(&w) && !argand_tree_next_update(w.tree).scheduled);

    /* As long as the program says, changed while a key is down; and off, which lets go. */
    OK(argand_tree_set_key_hold(w.tree, (ArgandKeyHold){.repeats = true, .first_us = 100, .next_us = 10}));
    CHECK(argand_tree_key_hold(w.tree).first_us == 100);
    send(w.tree, DOWN('a'), 800000, NULL);
    send(w.tree, DOWN('b'), 800050, NULL);
    send(w.tree, AGAIN('b'), 800060, NULL);
    OK(argand_tree_tick(w.tree, 800070, ARGAND_MOTION_FULL));
    EXPECT("a+a a+b a*b a-b ");
    CHECK(argand_tree_next_update(w.tree).at == 800100);
    OK(argand_tree_set_key_hold(w.tree, (ArgandKeyHold){0}));
    EXPECT("a-a ");
    send(w.tree, DOWN('a'), 800100, NULL);
    CHECK(!count(&w));
    EXPECT("a+a ");

    /* Near the end of time nothing wraps, and where releases come repeats decide nothing. */
    OK(argand_tree_set_key_hold(w.tree, (ArgandKeyHold){.repeats = true}));
    send(w.tree, DOWN('z'), UINT64_MAX - 5, NULL);
    CHECK(argand_tree_next_update(w.tree).at == UINT64_MAX);
    OK(argand_tree_set_key_releases(w.tree, true));
    send(w.tree, DOWN('z'), UINT64_MAX - 5, NULL);
    CHECK(!argand_tree_next_update(w.tree).scheduled);
    argand_tree_destroy(w.tree);
}

static void more_than_hands_have(void)
{
    World w;
    open_world(&w, true);
    for (uint32_t i = 0; i < ARGAND_KEYS_DOWN_LIMIT + 4u; ++i) send(w.tree, DOWN(0x4e00 + i), i, NULL);
    CHECK(count(&w) == ARGAND_KEYS_DOWN_LIMIT && !argand_keys_have(argand_tree_keys_down(w.tree), 0x4e00 + ARGAND_KEYS_DOWN_LIMIT));
    length = 0;
    /* Twice over, so that more were let go than are remembered. */
    for (int round = 0; round < 2; ++round) {
        OK(argand_tree_let_go_keys(w.tree, 100));
        CHECK(!count(&w));
        length = 0;
        for (uint32_t i = 0; i < ARGAND_KEYS_DOWN_LIMIT; ++i) send(w.tree, DOWN(0x5e00 + i), 100, NULL), length = 0;
        CHECK(count(&w) == ARGAND_KEYS_DOWN_LIMIT);
    }
    argand_tree_destroy(w.tree);
}

static void refusals(void)
{
    World w;
    open_world(&w, true);
    ArgandDispatchResult out;
    ArgandEvent e = {.kind = ARGAND_EVENT_KEY, .data.key = {.key = 'w', .place = 7}};
    CHECK(argand_tree_dispatch(w.tree, &e, (ArgandByteView){0}, NULL, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    e.data.key.place = ARGAND_KEY_F12 + 1;
    CHECK(argand_event_validate(&e) == ARGAND_RESULT_INVALID_ARGUMENT);
    e.data.key.place = ARGAND_KEY_ENTER;
    OK(argand_event_validate(&e));
    CHECK(!count(&w));
    CHECK(argand_tree_set_key_releases(NULL, true) == ARGAND_RESULT_INVALID_ARGUMENT && !argand_tree_key_releases(NULL));
    CHECK(argand_tree_set_key_hold(NULL, (ArgandKeyHold){0}) == ARGAND_RESULT_INVALID_ARGUMENT && !argand_tree_key_hold(NULL).repeats);
    CHECK(argand_tree_let_go_keys(NULL, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(w.tree);
}

int main(void)
{
    as_before();
    several_and_their_places();
    nobody_keeps_a_key();
    focus_moves_by_a_key();
    reserved_keys();
    by_repeats();
    more_than_hands_have();
    refusals();
    puts("keys down ok");
    return 0;
}
