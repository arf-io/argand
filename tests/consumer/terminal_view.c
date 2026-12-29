/* A terminal as a component: what is drawn and how little is drawn again, what reaches the program, scrolling, selecting
 * and copying, and what is refused. */
#include <argand/clipboard.h>
#include <argand/damage.h>
#include <argand/split.h>
#include <argand/terminal_view.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "terminal view consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(array) (sizeof(array) / sizeof *(array))
#define ROW(y, wanted) row_is(tree, y, wanted, __LINE__)
#define SAYS(t, wanted) says(t, wanted, sizeof(wanted) - 1, __LINE__)
#define TOLD(kind) told(tree, ARGAND_TERMINAL_VIEW_##kind, __LINE__)
#define NOTHING() nothing(tree, __LINE__)
#define COPIES(wanted) copies(tree, wanted, __LINE__)
#define CTRL ARGAND_MOD_CONTROL
#define SHIFT ARGAND_MOD_SHIFT

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandDispatchPolicy clipboard = {.traverse_focus=true,.clipboard=true};
static const ArgandCellSize size = {12,4};
static const ArgandTerminalOptions grounded = {.colors={.background={0,0,0,255}}};
static ArgandTimeUs now;

static ArgandByteView text(const char *value) { return (ArgandByteView){value,strlen(value)}; }
static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

static bool same_node(ArgandNodeId a, ArgandNodeId b) { return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation; }

static ArgandCellView cell(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView out;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x,y}, &out));
    return out;
}

static void row_is(const ArgandTree *tree, int32_t y, const char *wanted, int line)
{
    char out[512];
    size_t count = 0, end = 0;
    for (uint32_t x = 0; x < argand_frame_size(argand_tree_frame(tree)).columns; ++x) {
        const ArgandCellView c = cell(tree, (int32_t)x, y);
        if (c.lead.x != (int32_t)x) continue;
        if (c.glyph.count) memcpy(out + count, c.glyph.data, c.glyph.count);
        else out[count] = ' ';
        count += c.glyph.count ? c.glyph.count : 1;
        if (c.glyph.count && *c.glyph.data != ' ') end = count;
        CHECK(count < sizeof out - 32);
    }
    if (end == strlen(wanted) && !memcmp(out, wanted, end)) return;
    fprintf(stderr, "terminal view consumer line %d: row %d is\n  \"%.*s\", not\n  \"%s\"\n", line, (int)y, (int)end, out, wanted);
    exit(EXIT_FAILURE);
}

static void put(ArgandTerminal *t, const char *bytes) { OK(argand_terminal_write(t, text(bytes), NULL)); }

static void says(ArgandTerminal *t, const char *wanted, size_t count, int line)
{
    const ArgandByteView out = argand_terminal_output(t);
    if (out.count != count || (count && memcmp(out.data, wanted, count))) {
        fprintf(stderr, "terminal view consumer line %d: %zu bytes for the program, not %zu:", line, out.count, count);
        for (size_t i = 0; i < out.count; ++i) fprintf(stderr, " %02x", (unsigned)(unsigned char)out.data[i]);
        fputc('\n', stderr);
        exit(EXIT_FAILURE);
    }
    OK(argand_terminal_sent(t, count));
}

static ArgandDispatchResult send(ArgandTree *tree, ArgandEvent input)
{
    ArgandDispatchResult dispatch;
    input.at = now;
    OK(argand_tree_dispatch(tree, &input, (ArgandByteView){0}, &clipboard, &dispatch));
    return dispatch;
}

static bool key(ArgandTree *tree, uint32_t identity, uint32_t modifiers)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=identity,.modifiers=modifiers,.state=ARGAND_KEY_PRESS}}).consumed;
}
static bool type(ArgandTree *tree, const char *what) { return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_TEXT,.data.text=text(what)}).consumed; }

static bool pointer(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y, uint32_t modifiers)
{
    const bool up = kind == ARGAND_EVENT_POINTER_UP;
    return send(tree, (ArgandEvent){.kind=kind,.data.pointer={.id=4,.position={x,y},.has_position=true,.modifiers=modifiers,
                                    .button=kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,.pressed=up ? 0 : ARGAND_BUTTON_PRIMARY}}).consumed;
}
static void press(ArgandTree *tree, int32_t x, int32_t y, uint32_t modifiers) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_DOWN, x, y, modifiers)); }
static void drag(ArgandTree *tree, int32_t x, int32_t y) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_MOVE, x, y, 0)); }
static void lift(ArgandTree *tree, int32_t x, int32_t y) { CHECK(pointer(tree, ARGAND_EVENT_POINTER_UP, x, y, 0)); }
static void swipe(ArgandTree *tree, int32_t x, int32_t y, int32_t to_x, int32_t to_y, uint32_t modifiers)
{
    press(tree, x, y, modifiers);
    drag(tree, to_x, to_y);
    lift(tree, to_x, to_y);
}

static bool wheel(ArgandTree *tree, int32_t dy, uint32_t modifiers)
{
    return send(tree, (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={2,1},.dy=dy,.modifiers=modifiers}}).consumed;
}

static ArgandTerminalViewEvent told(ArgandTree *tree, ArgandTerminalViewEventKind kind, int line)
{
    ArgandEventIntentView head;
    ArgandTerminalViewEvent decoded = {0};
    if (!argand_tree_peek_event_intent(tree, &head) || argand_terminal_view_event_decode(head, &decoded) != ARGAND_RESULT_OK || decoded.kind != kind) {
        fprintf(stderr, "terminal view consumer line %d: told %d, not %d\n", line, (int)decoded.kind, (int)kind);
        exit(EXIT_FAILURE);
    }
    argand_tree_pop_intent(tree);
    return decoded;
}

static void nothing(const ArgandTree *tree, int line)
{
    ArgandEventIntentView head;
    if (!argand_tree_peek_event_intent(tree, &head)) return;
    fprintf(stderr, "terminal view consumer line %d: something was told\n", line);
    exit(EXIT_FAILURE);
}

static void forget(ArgandTree *tree)
{
    ArgandEventIntentView head;
    while (argand_tree_peek_event_intent(tree, &head)) argand_tree_pop_intent(tree);
}

static void copies(ArgandTree *tree, const char *wanted, int line)
{
    const ArgandDispatchResult out = send(tree, (ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key='c',.modifiers=CTRL|SHIFT,.state=ARGAND_KEY_PRESS}});
    const ArgandByteView got = argand_tree_copied(tree);
    if (out.copied == (wanted != NULL) && (!wanted || (got.count == strlen(wanted) && !memcmp(got.data, wanted, got.count)))) return;
    fprintf(stderr, "terminal view consumer line %d: copied %d \"%.*s\", not \"%s\"\n", line, out.copied, (int)got.count, got.data, wanted ? wanted : "");
    exit(EXIT_FAILURE);
}

static ArgandTerminalShown state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandTerminalShown out;
    OK(argand_terminal_view_shown(tree, node, &out));
    return out;
}

static ArgandTerminalInfo info(const ArgandTerminal *t)
{
    ArgandTerminalInfo out;
    OK(argand_terminal_info(t, &out));
    return out;
}

static ArgandTerminal *make(ArgandCellSize cells)
{
    ArgandTerminal *t;
    OK(argand_terminal_create(NULL, &(ArgandTerminalOptions){.size=cells}, &t));
    return t;
}

static void show(ArgandTree *tree)
{
    OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, size));
}

/* A view with the focus. What the focus made it say is dropped. */
static ArgandTree *shown(const ArgandTerminalViewOptions *options, ArgandNodeId *node, ArgandTerminal **t)
{
    ArgandTree *tree;
    now = 1000000;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_terminal_view_mount(tree, root, interactive, options, node));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_set_focus(tree, *node));
    OK(argand_terminal_view_terminal(tree, *node, t));
    show(tree);
    forget(tree);
    return tree;
}

/* How many cells were painted, or -1 for all of them. */
static int32_t painted(const ArgandTree *tree)
{
    ArgandDamageView damage;
    OK(argand_tree_damage(tree, &damage));
    if (damage.reason != ARGAND_DAMAGE_PARTIAL) return -1;
    int32_t count = 0;
    for (size_t i = 0; i < damage.count; ++i) count += (int32_t)(damage.rects[i].size.columns * damage.rects[i].size.rows);
    return count;
}

/* ---------------------------------------------------------------- */

static void drawn(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(NULL, &node, &t);
    CHECK(info(t).size.columns == 12 && info(t).size.rows == 4);       /* It got the room there is. */
    put(t, "one \x1b[31mred\x1b[m\r\n\x1b[1;4;42mbold\x1b[m \xe4\xb8\xad!\r\n\x1b]8;;https://a.example\x1b\\link\x1b]8;;\x1b\\");
    show(tree);
    ROW(0, "one red"); ROW(1, "bold \xe4\xb8\xad!"); ROW(2, "link"); ROW(3, "");
    CHECK(cell(tree, 4, 0).style.foreground.red == 170 && !cell(tree, 4, 0).style.foreground.green);
    CHECK(cell(tree, 0, 1).letters == (ARGAND_LETTERS_BOLD | ARGAND_LETTERS_UNDERLINE) && !cell(tree, 5, 1).letters);
    CHECK(cell(tree, 3, 1).style.background.green == 170 && !cell(tree, 4, 1).style.background.alpha);
    CHECK(cell(tree, 6, 1).lead.x == 5 && cell(tree, 5, 1).glyph_columns == 2);
    CHECK(cell(tree, 3, 2).link.count == 17 && !cell(tree, 4, 2).link.count);

    /* The cursor: a cell filled with its colour with the focus, half as strong without it. */
    const ArgandRgba full = cell(tree, 4, 2).style.background;
    CHECK(full.alpha == 255 && full.red > 200);
    OK(argand_tree_set_focus(tree, (ArgandNodeId){0}));
    show(tree);
    const ArgandRgba half = cell(tree, 4, 2).style.background;
    CHECK(half.alpha && !same(half, full));
    OK(argand_tree_set_focus(tree, node));
    /* A bar and a line where there is nothing, an underline where there is something. */
    put(t, "\x1b[6 q"); show(tree);
    ROW(2, "link\xe2\x96\x8f");
    put(t, "\x1b[4 q"); show(tree);
    ROW(2, "link\xe2\x96\x81");
    put(t, "\b"); show(tree);
    ROW(2, "link");
    CHECK(cell(tree, 3, 2).letters & ARGAND_LETTERS_UNDERLINE && !cell(tree, 3, 2).style.background.alpha);
    /* On a wide glyph it has both cells, also when it stands on the second. */
    put(t, "\x1b[2 q\x1b[2;7H"); show(tree);
    CHECK(same(cell(tree, 5, 1).style.background, full) && same(cell(tree, 6, 1).style.background, full) && !cell(tree, 7, 1).style.background.alpha);
    put(t, "\x1b[?25l"); show(tree);
    CHECK(!cell(tree, 5, 1).style.background.alpha);
    CHECK(argand_tree_focus(tree).slot == node.slot);
    argand_tree_destroy(tree);
}

static void little_again(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(&(ArgandTerminalViewOptions){.own=&grounded,.steady=true}, &node, &t);
    put(t, "a\r\nb\r\nc\x1b[?25l");
    show(tree);
    show(tree);
    CHECK(painted(tree) <= 0);         /* Nothing changed. */
    put(t, "\x1b[2;5Hx"); show(tree);
    CHECK(painted(tree) == 12);        /* One row. */
    ROW(1, "b   x");
    put(t, "\x1b[2;5Hx\x1b[1;1Ha"); show(tree);
    ROW(0, "a"); ROW(1, "b   x");
    CHECK(painted(tree) <= 24);
    put(t, "\x1b[?25h"); show(tree);
    CHECK(painted(tree) == 1);         /* The cursor alone. */
    put(t, "\x1b[4;1H"); show(tree);
    CHECK(painted(tree) == 2);         /* Where it was and where it is. */
    /* A line that scrolls takes every row with it. */
    put(t, "d\r\n"); show(tree);
    ROW(0, "b   x"); ROW(2, "d");
    argand_tree_destroy(tree);
    /* Without a ground of its own what lies beneath the cursor has to come back, and that is a paint of everything. */
    tree = shown(&(ArgandTerminalViewOptions){.steady=true}, &node, &t);
    put(t, "ab"); show(tree);
    put(t, "\r"); show(tree);
    CHECK(painted(tree) == -1 && cell(tree, 0, 0).style.background.alpha && !cell(tree, 2, 0).style.background.alpha);
    argand_tree_destroy(tree);
}

static void waits(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(&(ArgandTerminalViewOptions){.steady=true}, &node, &t);
    put(t, "\x1b[33me\xcc\x81\x1b]8;;https://a.example\x1b\\b\x1b]8;;\x1b\\\x1b[m \xe4\xb8\xad\x1b[?2026h\rhalf\x1b[?25l");
    show(tree);
    ROW(0, "e\xcc\x81" "b \xe4\xb8\xad");        /* The picture is not done: the one before it stays, all of it. */
    CHECK(cell(tree, 0, 0).style.foreground.red == 170 && cell(tree, 1, 0).link.count == 17 && !cell(tree, 2, 0).link.count);
    CHECK(cell(tree, 5, 0).style.background.alpha && cell(tree, 4, 0).lead.x == 3);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == now + 150000);
    put(t, " whole\x1b[?2026l"); show(tree);
    ROW(0, "half whole");
    put(t, "\r\x1b[?2026hHALF"); show(tree);
    ROW(0, "half whole");
    now += 149999; put(t, "!"); show(tree);
    ROW(0, "half whole");
    now += 1; show(tree);
    ROW(0, "HALF!whole");              /* It took too long. */
    put(t, "?"); show(tree);
    ROW(0, "HALF!?hole");
    /* A program that is never without a new picture is seen with the last one that was whole. */
    put(t, "\x1b[?2026l\r\x1b[2Kone\x1b[?2026h\rtwo"); show(tree);
    ROW(0, "one");
    now += 100000; put(t, "\x1b[?2026l\x1b[?2026h\r3"); show(tree);
    ROW(0, "two");
    now += 100000; show(tree);
    ROW(0, "two");
    /* Who scrolls or gives another size sees what there is. */
    OK(argand_tree_publish(tree, (ArgandCellSize){9,4}));
    ROW(0, "3wo");
    put(t, "\x1b[?2026l\x1b[?2026h\r4"); show(tree);
    ROW(0, "4wo");                     /* 12 columns again. */
    put(t, "\x1b[?2026l\r\n2\r\n3\r\n4\r\n5\x1b[?2026h\r6"); show(tree);
    ROW(3, "5");
    OK(argand_terminal_view_scroll(tree, node, 0)); show(tree);
    ROW(0, "4wo");
    OK(argand_terminal_view_scroll(tree, node, ARGAND_TERMINAL_END)); show(tree);
    ROW(3, "6");
    argand_tree_destroy(tree);
}

static void blinks(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(&(ArgandTerminalViewOptions){.own=&grounded}, &node, &t);
    put(t, "\x1b[1 q"); show(tree);
    CHECK(cell(tree, 0, 0).style.background.red && argand_tree_next_update(tree).at == now + 530000);
    now += 530000; show(tree);
    CHECK(!cell(tree, 0, 0).style.background.red && painted(tree) == 1);
    put(t, "x"); show(tree);
    CHECK(cell(tree, 1, 0).style.background.red);        /* It is there at once when something happens. */
    now += 530000; show(tree);
    CHECK(!cell(tree, 1, 0).style.background.red);
    now += 530000;
    OK(argand_tree_tick(tree, now, ARGAND_MOTION_REDUCED));   /* Without motion it is there and stays. */
    OK(argand_tree_publish(tree, size));
    CHECK(cell(tree, 1, 0).style.background.red && !argand_tree_next_update(tree).scheduled);
    OK(argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.steady=true}));
    show(tree);
    CHECK(!argand_tree_next_update(tree).scheduled);
    argand_tree_destroy(tree);
}

static void typing(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(NULL, &node, &t);
    CHECK(type(tree, "a\xc3\xa9") && TOLD(OUTPUT).count == 3);
    CHECK(key(tree, ARGAND_KEY_ENTER, 0) && TOLD(OUTPUT).count == 4);
    SAYS(t, "a\xc3\xa9\r");
    CHECK(key(tree, 'c', CTRL) && key(tree, ARGAND_KEY_TAB, 0) && key(tree, ARGAND_KEY_TAB, SHIFT) && key(tree, ARGAND_KEY_UP, 0));
    SAYS(t, "\x03\t\x1b[Z\x1b[A");
    forget(tree);
    /* Without a selection the copy key does nothing; it is not the program's. */
    COPIES(NULL);
    SAYS(t, ""); NOTHING();
    CHECK(argand_tree_takes_text(tree));
    SAYS(t, ""); NOTHING();
    CHECK(send(tree, (ArgandEvent){.kind=ARGAND_EVENT_PASTE,.data.text=text("p\nq")}).consumed);
    SAYS(t, "p\rq");
    put(t, "\x1b[?2004h");
    CHECK(argand_tree_takes_text(tree));
    CHECK(send(tree, (ArgandEvent){.kind=ARGAND_EVENT_PASTE,.data.text=text("p")}).consumed);
    SAYS(t, "\x1b[200~p\x1b[201~");
    /* The focus, if the program asked. */
    put(t, "\x1b[?1004h");
    OK(argand_tree_set_focus(tree, (ArgandNodeId){0}));
    OK(argand_tree_set_focus(tree, node));
    SAYS(t, "\x1b[O\x1b[I");
    forget(tree);

    /* Tab leaves, and nothing at all arrives. */
    argand_tree_destroy(tree);
    ArgandNodeId split, next;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_split_mount(tree, root, (ArgandMountOptions){.enabled=true,.hit_testable=true}, &(ArgandSplitOptions){.stacked=true}, &split));
    OK(argand_terminal_view_mount(tree, split, interactive, &(ArgandTerminalViewOptions){.tab_leaves=true}, &node));
    OK(argand_terminal_view_terminal(tree, node, &t));
    OK(argand_terminal_view_mount(tree, split, interactive, NULL, &next));
    OK(argand_tree_publish(tree, size));
    OK(argand_tree_set_focus(tree, node));
    OK(argand_tree_publish(tree, size));
    CHECK(key(tree, ARGAND_KEY_TAB, 0) && same_node(argand_tree_focus(tree), next));
    OK(argand_tree_set_focus(tree, node));
    OK(argand_terminal_sent(t, argand_terminal_output(t).count));
    OK(argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.read_only=true}));
    CHECK(!type(tree, "a") && !key(tree, ARGAND_KEY_ENTER, 0) && !argand_tree_takes_text(tree));
    CHECK(!send(tree, (ArgandEvent){.kind=ARGAND_EVENT_PASTE,.data.text=text("p")}).consumed);
    SAYS(t, "");
    CHECK(key(tree, ARGAND_KEY_TAB, 0) && same_node(argand_tree_focus(tree), next));
    argand_tree_destroy(tree);
}

static void scrolls(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(NULL, &node, &t);
    put(t, "0\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n9"); show(tree);
    const uint64_t base = info(t).first;
    ROW(0, "6"); ROW(3, "9");
    CHECK(state(tree, node).follows && state(tree, node).line == base + 6 && state(tree, node).size.columns == 12);
    CHECK(wheel(tree, -1, 0) && TOLD(SCROLLED).line == base + 3);
    show(tree); ROW(0, "3");
    CHECK(!state(tree, node).follows);
    put(t, "\r\na\r\nb"); show(tree);
    ROW(0, "3");                       /* What a person reads stays while the program goes on. */
    CHECK(key(tree, ARGAND_KEY_PAGE_UP, SHIFT) && TOLD(SCROLLED).line == base + 0);
    CHECK(key(tree, ARGAND_KEY_PAGE_UP, SHIFT));           /* No further, and still not the program's. */
    NOTHING();
    SAYS(t, "");
    CHECK(key(tree, ARGAND_KEY_PAGE_DOWN, SHIFT) && TOLD(SCROLLED).line == base + 3);
    CHECK(key(tree, ARGAND_KEY_END, SHIFT) && TOLD(SCROLLED).line == ARGAND_TERMINAL_END);
    show(tree); ROW(3, "b");
    CHECK(key(tree, ARGAND_KEY_HOME, SHIFT) && TOLD(SCROLLED).line == base + 0);
    CHECK(type(tree, "x") && TOLD(SCROLLED).line == ARGAND_TERMINAL_END && TOLD(OUTPUT).count == 1);
    show(tree); ROW(3, "b");
    SAYS(t, "x");
    /* By the program that shows it, without being told. */
    OK(argand_terminal_view_scroll(tree, node, base + 5)); show(tree);
    ROW(0, "5"); NOTHING();
    OK(argand_terminal_view_scroll(tree, node, base + 1000)); show(tree);
    CHECK(state(tree, node).follows);
    /* Lines that go take the view along. */
    OK(argand_terminal_view_scroll(tree, node, 0));
    put(t, "\x1b[3J"); show(tree);
    ROW(0, "8"); CHECK(state(tree, node).follows);
    /* The alternate screen has nothing above it: the wheel is arrow keys there, and Shift with a page is the program's. */
    OK(argand_terminal_sent(t, argand_terminal_output(t).count));
    put(t, "\x1b[?1049hfull"); show(tree);
    CHECK(wheel(tree, -1, 0) && key(tree, ARGAND_KEY_PAGE_UP, SHIFT));
    SAYS(t, "\x1b[A\x1b[A\x1b[A\x1b[5;2~");
    argand_tree_destroy(tree);

    tree = shown(&(ArgandTerminalViewOptions){.read_only=true}, &node, &t);
    put(t, "0\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6"); show(tree);
    const uint64_t begin = info(t).first;
    CHECK(key(tree, ARGAND_KEY_UP, 0) && TOLD(SCROLLED).line == begin + 2 && key(tree, ARGAND_KEY_HOME, 0) && TOLD(SCROLLED).line == begin + 0);
    CHECK(key(tree, ARGAND_KEY_DOWN, 0) && TOLD(SCROLLED).line == begin + 1 && key(tree, ARGAND_KEY_PAGE_DOWN, 0) && TOLD(SCROLLED).line == ARGAND_TERMINAL_END);
    argand_tree_destroy(tree);
}

static void selects(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(NULL, &node, &t);
    put(t, "one two\r\nthree four five six\r\nend"); show(tree);
    const uint64_t base = info(t).first;
    ROW(1, "three four f"); ROW(2, "ive six"); ROW(3, "end");
    swipe(tree, 4, 0, 6, 0, 0);
    CHECK(TOLD(SELECTED).count == 3);
    COPIES("two"); NOTHING();
    show(tree);
    CHECK(cell(tree, 4, 0).style.background.blue == 102 && !cell(tree, 3, 0).style.background.alpha && !cell(tree, 7, 0).style.background.alpha);
    swipe(tree, 6, 0, 4, 0, 0);
    COPIES("two");                     /* Backwards the same. */
    swipe(tree, 11, 1, 2, 2, 0);
    COPIES("five");                    /* A wrapped line is one. */
    swipe(tree, 4, 0, 4, 1, 0);
    COPIES("two\nthree");
    swipe(tree, 1, 1, 1, 0, 0);
    COPIES("ne two\nth");
    swipe(tree, 0, 0, 2, 1, ARGAND_MOD_ALT);
    COPIES("one\nthr");                /* A block. */
    swipe(tree, 2, 1, 0, 0, ARGAND_MOD_ALT);
    COPIES("one\nthr");
    now += 1000000;
    press(tree, 5, 0, 0); lift(tree, 5, 0);
    CHECK(!state(tree, node).selected);
    COPIES(NULL);
    press(tree, 5, 0, 0);
    drag(tree, 7, 1);
    COPIES("two\nthree four");         /* Words, as far as it was dragged. */
    lift(tree, 7, 1);
    now += 1000000;
    for (int i = 0; i < 3; ++i) { press(tree, 2, 1, 0); lift(tree, 2, 1); }
    COPIES("three four five six");
    now += 1000000;
    swipe(tree, 0, 0, 1, 0, 0);
    press(tree, 4, 1, SHIFT); lift(tree, 4, 1);
    COPIES("one two\nthree");
    /* It goes when something in it changes, and stays when something else does. */
    put(t, "\x1b[4;1HEND"); show(tree);
    CHECK(state(tree, node).selected);
    put(t, "\x1b[1;1HO"); show(tree);
    CHECK(!state(tree, node).selected && !cell(tree, 2, 0).style.background.alpha);
    COPIES(NULL);
    forget(tree);
    /* Dragged over the edge it scrolls. */
    put(t, "\x1b[4;1H\r\nlast"); show(tree);
    press(tree, 3, 3, 0);
    drag(tree, 0, -1);
    CHECK(!state(tree, node).follows);
    lift(tree, 0, -1);
    COPIES("One two\nthree four five six\nEND\nlast");
    forget(tree);
    /* What scrolls away with the selection keeps it. */
    put(t, "\r\nmore\r\nmore"); show(tree);
    CHECK(state(tree, node).selected);
    OK(argand_terminal_view_select(tree, node, NULL));
    CHECK(!state(tree, node).selected);
    const ArgandTerminalRange range = {base + 1,base + 1,0,5,false};
    OK(argand_terminal_view_select(tree, node, &range));
    CHECK(state(tree, node).selected && state(tree, node).selection.last_column == 5);
    COPIES("three"); NOTHING();
    CHECK(key(tree, 'a', ARGAND_MOD_SUPER) && TOLD(SELECTED).count > 20);
    CHECK(argand_terminal_view_select(tree, node, &(ArgandTerminalRange){base + 900,base + 900,0,1,false}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(state(tree, node).selected);
    argand_tree_destroy(tree);

    /* Colours of its own. */
    tree = shown(&(ArgandTerminalViewOptions){.selected={.foreground={1,2,3,255},.background={9,8,7,255}}}, &node, &t);
    put(t, "ab"); show(tree);
    OK(argand_terminal_view_select(tree, node, &(ArgandTerminalRange){info(t).top,info(t).top,0,1,false}));
    show(tree);
    CHECK(cell(tree, 0, 0).style.foreground.blue == 3 && cell(tree, 0, 0).style.background.red == 9 && cell(tree, 1, 0).style.foreground.blue != 3);
    argand_tree_destroy(tree);
}

static void mouse(void)
{
    ArgandNodeId node;
    ArgandTerminal *t;
    ArgandTree *tree = shown(NULL, &node, &t);
    put(t, "a\r\nb\r\nc\r\nd\r\ne\x1b[?1002;1006h"); show(tree);
    swipe(tree, 2, 1, 3, 2, 0);
    SAYS(t, "\x1b[<0;3;2M\x1b[<32;4;3M\x1b[<0;4;3m");
    CHECK(!state(tree, node).selected);
    CHECK(wheel(tree, -1, 0));
    SAYS(t, "\x1b[<64;3;2M");
    forget(tree);
    /* Shift is the person's. */
    press(tree, 0, 0, SHIFT); drag(tree, 0, 1); lift(tree, 0, 1);
    SAYS(t, "");
    COPIES("b\nc");
    CHECK(wheel(tree, -1, SHIFT));
    SAYS(t, "");
    /* What is above the screen is not the program's. */
    press(tree, 0, 0, 0); lift(tree, 0, 0);
    SAYS(t, "");
    OK(argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.read_only=true}));
    OK(argand_terminal_view_scroll(tree, node, ARGAND_TERMINAL_END));
    press(tree, 0, 0, 0); lift(tree, 0, 0);
    CHECK(wheel(tree, -1, 0));
    SAYS(t, "");
    /* A held pointer that is taken away selects no further. */
    press(tree, 0, 0, 0);
    send(tree, (ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=4}});
    forget(tree);
    argand_tree_destroy(tree);
}

static void sizes(void)
{
    ArgandNodeId node, second;
    ArgandTerminal *t;
    ArgandTree *tree = shown(NULL, &node, &t);
    put(t, "a long line that wraps"); show(tree);
    ROW(1, "that wraps");
    OK(argand_tree_publish(tree, (ArgandCellSize){30,3}));
    CHECK(info(t).size.columns == 30 && info(t).size.rows == 3 && state(tree, node).size.columns == 30);
    ROW(0, "a long line that wraps");
    /* Its own size is changed: the view gives it back the one there is. */
    OK(argand_terminal_resize(t, (ArgandCellSize){10,3}));
    OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){30,3}));
    CHECK(info(t).size.columns == 30);
    ROW(0, "a long line that wraps");
    for (uint32_t columns = 1; columns < 8; ++columns) for (uint32_t rows = 1; rows < 4; ++rows) OK(argand_tree_publish(tree, (ArgandCellSize){columns,rows}));
    argand_tree_destroy(tree);

    /* Fixed: it keeps its size, and in fewer rows its end or the cursor is shown. */
    t = make((ArgandCellSize){20,6});
    put(t, "1\r\n2\r\n3\r\n4\r\n5\r\n6 is a wide line");
    OK(argand_tree_create(NULL, &tree));
    ArgandNodeId split;
    const double shares[] = {5,2};
    OK(argand_split_mount(tree, root, (ArgandMountOptions){.enabled=true,.hit_testable=true}, &(ArgandSplitOptions){.shares=shares,.count=2,.stacked=true}, &split));
    OK(argand_terminal_view_mount(tree, split, interactive, &(ArgandTerminalViewOptions){.terminal=t,.fixed=true,.steady=true}, &node));
    OK(argand_tree_publish(tree, size));
    CHECK(info(t).size.columns == 20 && info(t).size.rows == 6);
    ROW(0, "3"); ROW(3, "6 is a wide");
    put(t, "\x1b[2;1H"); OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL)); OK(argand_tree_publish(tree, size));
    ROW(0, "2"); ROW(3, "5");
    /* A second view of the same one, and the terminal goes before both. */
    OK(argand_terminal_view_mount(tree, split, interactive, &(ArgandTerminalViewOptions){.terminal=t,.fixed=true,.preferred={5,2}}, &second));
    OK(argand_tree_publish(tree, (ArgandCellSize){20,8}));
    ROW(0, "2"); ROW(6, "2"); ROW(7, "3");
    put(t, "\x1b[2;1Hnew");
    OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){20,8}));
    ROW(0, "new"); ROW(6, "new");
    OK(argand_tree_remove(tree, second));
    put(t, "!");
    argand_terminal_destroy(t);
    OK(argand_tree_tick(tree, now, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){20,8}));
    ROW(0, "");
    OK(argand_terminal_view_terminal(tree, node, &t));
    CHECK(!t);
    CHECK(argand_terminal_view_scroll(tree, node, 0) == ARGAND_RESULT_STALE_REFERENCE && !state(tree, node).selected);
    CHECK(!send(tree, (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={0,0},.dy=1}}).consumed);
    /* It gets one of its own now, with what is asked of it. */
    OK(argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.own=&(ArgandTerminalOptions){.size={9,2}},.fixed=true}));
    OK(argand_terminal_view_terminal(tree, node, &t));
    CHECK(info(t).size.columns == 9);
    put(t, "own");
    OK(argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.fixed=true,.steady=true}));
    ArgandTerminal *still;
    OK(argand_terminal_view_terminal(tree, node, &still));
    CHECK(still == t);
    argand_tree_destroy(tree);
}

static void refused(void)
{
    ArgandNodeId node, label, none = {0};
    ArgandTerminal *t, *other = make(size);
    ArgandTree *tree = shown(NULL, &node, &t);
    ArgandTree *plain;
    ArgandTerminalShown out;
    OK(argand_tree_create(NULL, &plain));
    CHECK(argand_terminal_view_mount(NULL, root, interactive, NULL, &none) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_mount(tree, root, interactive, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_mount(tree, root, interactive, &(ArgandTerminalViewOptions){.preferred={3,0}}, &none) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_mount(tree, root, interactive, &(ArgandTerminalViewOptions){.terminal=other,.own=&(ArgandTerminalOptions){0}}, &none) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_mount(tree, root, interactive, &(ArgandTerminalViewOptions){.own=&(ArgandTerminalOptions){.size={5000,1}}}, &none) != ARGAND_RESULT_OK);
    CHECK(!none.tree);
    CHECK(argand_terminal_view_configure(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.preferred={0,2}}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_shown(tree, node, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_terminal_view_terminal(NULL, node, &t) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_label_mount(plain, root, (ArgandMountOptions){0}, &(ArgandLabelOptions){.text=text("n"),.style={.width={ARGAND_WIDTH_ONE,ARGAND_WIDTH_TWO},.tab_stop=4}}, &label));
    CHECK(argand_terminal_view_shown(plain, label, &out) != ARGAND_RESULT_OK && argand_terminal_view_scroll(plain, label, 0) != ARGAND_RESULT_OK);
    CHECK(argand_terminal_view_select(plain, label, NULL) != ARGAND_RESULT_OK);
    ArgandTerminalViewEvent decoded;
    ArgandIntentField fields[] = {{1,{.kind=ARGAND_VALUE_U64,.as.u64=9}},{2,{.kind=ARGAND_VALUE_U64}},{3,{.kind=ARGAND_VALUE_U64}}};
    ArgandEventIntentView intent = {.intent={.kind=ARGAND_INTENT_TERMINAL},.payload_kind=ARGAND_INTENT_FIELDS,.fields=fields,.field_count=3};
    CHECK(argand_terminal_view_event_decode(intent, &decoded) == ARGAND_RESULT_INVALID_ARGUMENT);
    fields[0].value.as.u64 = ARGAND_TERMINAL_VIEW_SELECTED;
    OK(argand_terminal_view_event_decode(intent, &decoded));
    CHECK(decoded.kind == ARGAND_TERMINAL_VIEW_SELECTED && argand_terminal_view_event_decode(intent, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    fields[2].value.kind = ARGAND_VALUE_I64;
    CHECK(argand_terminal_view_event_decode(intent, &decoded) == ARGAND_RESULT_INVALID_ARGUMENT);
    intent.field_count = 2;
    CHECK(argand_terminal_view_event_decode(intent, &decoded) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    argand_tree_destroy(plain);
    argand_terminal_destroy(other);
}

/* ---------------------------------------------------------------- without memory */

typedef struct Memory { size_t left, held; } Memory;

static void *take(void *context, size_t bytes, size_t alignment)
{
    Memory *memory = context;
    (void)alignment;
    if (!memory->left) return NULL;
    --memory->left;
    void *block = malloc(bytes ? bytes : 1);
    if (block) ++memory->held;
    return block;
}

static void give(void *context, void *block, size_t bytes, size_t alignment)
{
    (void)bytes; (void)alignment;
    if (block) --((Memory *)context)->held;
    free(block);
}

/* Whichever allocation fails, nothing is lost and the view goes on when there is memory again. */
static void memory_ends(void)
{
    bool done = false;
    for (size_t left = 0; !done && left < 4000; ++left) {
        Memory memory = {SIZE_MAX,0};
        const ArgandAllocator allocator = {&memory, take, give};
        ArgandTree *tree;
        OK(argand_tree_create(&allocator, &tree));
        ArgandNodeId node = {0};
        memory.left = left;
        ArgandResult result = argand_terminal_view_mount(tree, root, interactive, NULL, &node);
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        ArgandTerminal *t = NULL;
        if (result == ARGAND_RESULT_OK) {
            result = argand_tree_publish(tree, size);
            OK(argand_terminal_view_terminal(tree, node, &t));
            if (result == ARGAND_RESULT_OK) result = argand_terminal_write(t, text("one\r\ntwo\r\nthree\r\nfour\r\nfive\x1b[?2026h!"), NULL);
            if (result == ARGAND_RESULT_OK) result = argand_tree_tick(tree, 5, ARGAND_MOTION_FULL);
            if (result == ARGAND_RESULT_OK) result = argand_tree_publish(tree, size);
            if (result == ARGAND_RESULT_OK) result = argand_tree_set_focus(tree, node);
            const ArgandEvent events[] = {
                {.kind=ARGAND_EVENT_TEXT,.data.text={"x",1}}, {.kind=ARGAND_EVENT_WHEEL,.data.wheel={.position={0,0},.dy=-1}},
                {.kind=ARGAND_EVENT_SELECT_ALL}, {.kind=ARGAND_EVENT_COPY},
            };
            for (size_t i = 0; i < COUNT(events) && result == ARGAND_RESULT_OK; ++i) {
                ArgandDispatchResult dispatch;
                const size_t waits = argand_terminal_output(t).count;
                result = argand_tree_dispatch(tree, &events[i], (ArgandByteView){0}, NULL, &dispatch);
                if (result != ARGAND_RESULT_OK) CHECK(argand_terminal_output(t).count == waits);
            }
            if (result == ARGAND_RESULT_OK) result = argand_terminal_view_configure(tree, node, &(ArgandTerminalViewOptions){.own=&(ArgandTerminalOptions){0}});
            if (result == ARGAND_RESULT_OK) result = argand_tree_publish(tree, size);
            CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
            done = result == ARGAND_RESULT_OK;
            memory.left = SIZE_MAX;
            OK(argand_tree_tick(tree, 9, ARGAND_MOTION_FULL));
            OK(argand_tree_publish(tree, size));
        }
        argand_tree_destroy(tree);
        CHECK(!memory.held);
    }
    CHECK(done);
}

int main(void)
{
    drawn();
    little_again();
    waits();
    blinks();
    typing();
    scrolls();
    selects();
    mouse();
    sizes();
    refused();
    memory_ends();
    puts("A terminal in a tree: drawn, typed into, scrolled, selected, copied, and given the size there is.");
    return 0;
}
