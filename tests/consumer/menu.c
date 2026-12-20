#include <argand/menu.h>
#include <argand/window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"menu consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct Probe { int pointer, keys; } Probe;

static ArgandResult probe_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)context;
    return argand_paint_fill(paint,(ArgandCellRect){{0,0},assigned},(ArgandRgba){10,20,30,255});
}

static ArgandResult probe_event(void *context, ArgandEventContext *event_context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Probe *p = context;
    if (argand_event_phase(event_context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) p->pointer++;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.key == 'x') { p->keys++; reply->consume = true; }
    return ARGAND_RESULT_OK;
}

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};

static ArgandByteView text(const char *s) { return (ArgandByteView){.data=s,.count=strlen(s)}; }

static ArgandMenuItem items[] = {
    {.label={"File",4},.id=1},                                                   /* 0 */
    {.label={"New",3},.shortcut={"^N",2},.depth=1,.id=10},                       /* 1 */
    {.label={"Open",4},.depth=1,.id=11},                                         /* 2 */
    {.depth=1,.flags=ARGAND_MENU_SEPARATOR},                                     /* 3 */
    {.label={"Recent",6},.depth=1,.id=12},                                       /* 4 */
    {.label={"a.txt",5},.depth=2,.id=30},                                        /* 5 */
    {.label={"b.txt",5},.depth=2,.id=31,.flags=ARGAND_MENU_CHECKED},            /* 6 */
    {.label={"Quit",4},.depth=1,.id=13},                                         /* 7 */
    {.label={"Edit",4},.id=2},                                                   /* 8 */
    {.label={"Undo",4},.depth=1,.id=20,.flags=ARGAND_MENU_DISABLED},             /* 9 */
    {.label={"Redo",4},.depth=1,.id=21},                                         /* 10 */
    {.label={"Help",4},.id=3},                                                   /* 11 */
};
#define COUNT (sizeof items / sizeof items[0])

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
}

static ArgandDispatchResult send(ArgandTree *tree, ArgandEvent event)
{
    const ArgandDispatchPolicy policy = {.traverse_focus=true};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&result) == ARGAND_RESULT_OK);
    publish(tree);
    return result;
}

static ArgandEvent pointer(ArgandEventKind kind, int32_t x, int32_t y)
{
    const uint32_t pressed = kind == ARGAND_EVENT_POINTER_DOWN ? ARGAND_BUTTON_PRIMARY : 0;
    return (ArgandEvent){.kind=kind,.data.pointer={.id=1,.position={x,y},.button=kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                                   .pressed=pressed,.has_position=true}};
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,x,y));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,x,y));
}

static void key(ArgandTree *tree, uint32_t k)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=k,.state=ARGAND_KEY_PRESS}});
}

static bool glyph(const ArgandTree *tree, int32_t x, int32_t y, const char *want)
{
    ArgandCellView view;
    if (argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) != ARGAND_RESULT_OK) return false;
    const bool blank = !strcmp(want," ") && (!view.glyph.count || (view.glyph.count == 1 && view.glyph.data[0] == ' '));
    const bool same = blank || (view.glyph.count == strlen(want) && !memcmp(view.glyph.data,want,view.glyph.count));
    if (!same) fprintf(stderr,"cell %d,%d is '%.*s', not '%s'\n",x,y,(int)view.glyph.count,view.glyph.data,want);
    return same;
}

static ArgandMenuState state(const ArgandTree *tree, ArgandNodeId menu)
{
    ArgandMenuState s;
    CHECK(argand_menu_get(tree,menu,&s) == ARGAND_RESULT_OK);
    return s;
}

/* The item chosen last, and the intent queue emptied. */
static ArgandMenuChosen chosen(ArgandTree *tree)
{
    ArgandIntentView intent;
    ArgandMenuChosen out = {0,ARGAND_MENU_NONE};
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_MENU) CHECK(argand_menu_chosen_decode(intent,&out) == ARGAND_RESULT_OK);
        argand_tree_pop_intent(tree);
    }
    return out;
}

static void drawing_and_keys(void)
{
    ArgandTree *tree;
    ArgandNodeId menu, content;
    Probe probe = {0};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandMenuOptions options = {.items=items,.count=COUNT};
    CHECK(argand_menu_mount(tree,(ArgandNodeId){0},interactive,&options,&menu) == ARGAND_RESULT_OK);
    const ArgandPanelContentProvider provider = {.context=&probe,.preferred={1,1},.paint=probe_paint,.event=probe_event};
    CHECK(argand_panel_content_mount(tree,menu,interactive,&provider,&content) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(argand_tree_set_focus(tree,content) == ARGAND_RESULT_OK);
    publish(tree);

    /* The bar, and the content below it. */
    CHECK(glyph(tree,1,0,"F") && glyph(tree,7,0,"E") && glyph(tree,13,0,"H"));
    CHECK(!state(tree,menu).active && state(tree,menu).open == 0);
    key(tree,'x');
    CHECK(probe.keys == 1);

    /* A press on File opens its list below it, framed, over the content. */
    click(tree,2,0);
    CHECK(state(tree,menu).open == 1 && state(tree,menu).highlighted == ARGAND_MENU_NONE && probe.pointer == 0);
    CHECK(glyph(tree,0,1,"\xe2\x94\x8c") && glyph(tree,2,2,"N") && glyph(tree,2,3,"O") && glyph(tree,1,4,"\xe2\x94\x80"));
    CHECK(glyph(tree,10,2,"^") && glyph(tree,12,5,"\xe2\x96\xb8") && glyph(tree,2,6,"Q") && glyph(tree,14,1,"\xe2\x94\x90"));

    /* Keys go to the menu while it is open, not to the focused content. */
    key(tree,'x');
    CHECK(probe.keys == 1);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,menu).highlighted == 1);
    key(tree,ARGAND_KEY_DOWN);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,menu).highlighted == 4);          /* past the separator */
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(state(tree,menu).open == 2 && state(tree,menu).highlighted == 5);
    const int32_t label = 17 + (int32_t)argand_control_marks_default().checkbox_on.length + 1;
    CHECK(glyph(tree,15,4,"\xe2\x94\x8c") && glyph(tree,label,5,"a") && glyph(tree,label,6,"b"));   /* beside Recent's row */
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,menu).highlighted == 6);
    key(tree,ARGAND_KEY_ENTER);
    ArgandMenuChosen c = chosen(tree);
    CHECK(c.id == 31 && c.index == 6);
    CHECK(state(tree,menu).open == 0 && !state(tree,menu).active);
    CHECK(glyph(tree,2,2," "));                         /* the list is gone */

    /* F10 enters the bar; disabled items are passed over; Escape steps back. */
    key(tree,ARGAND_KEY_F10);
    CHECK(state(tree,menu).active && state(tree,menu).highlighted == 0);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(state(tree,menu).highlighted == 8);
    key(tree,ARGAND_KEY_DOWN);
    CHECK(state(tree,menu).open == 1 && state(tree,menu).highlighted == 10);
    key(tree,ARGAND_KEY_UP);
    CHECK(state(tree,menu).highlighted == 10);           /* Undo is disabled: Redo is the only one */
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,menu).open == 1 && state(tree,menu).highlighted == 1);   /* File's list, first row */
    key(tree,'q');
    CHECK(state(tree,menu).highlighted == 7);
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(state(tree,menu).open == 0 && state(tree,menu).active);
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(!state(tree,menu).active);
    key(tree,'x');
    CHECK(probe.keys == 2);

    /* A bar name with no list is chosen at once. */
    click(tree,13,0);
    c = chosen(tree);
    CHECK(c.id == 3 && c.index == 11 && !state(tree,menu).active);

    /* The pointer over a row highlights it and opens its list; a press outside closes all and goes no further. */
    click(tree,2,0);
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,3,5));
    CHECK(state(tree,menu).open == 2 && state(tree,menu).highlighted == ARGAND_MENU_NONE);
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,3,3));
    CHECK(state(tree,menu).open == 1 && state(tree,menu).highlighted == 2);
    click(tree,25,8);
    CHECK(state(tree,menu).open == 0 && probe.pointer == 0);
    click(tree,25,8);
    CHECK(probe.pointer == 1);

    /* A press on File's name again closes its list; a press on a row chooses it. */
    click(tree,2,0);
    click(tree,2,0);
    CHECK(state(tree,menu).open == 0);
    click(tree,2,0);
    click(tree,3,3);
    c = chosen(tree);
    CHECK(c.id == 11 && state(tree,menu).open == 0);

    /* At the pointer, in the corner: above it and moved left. */
    CHECK(argand_menu_open_at(tree,menu,(ArgandCellPoint){28,9}) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(state(tree,menu).open == 1 && glyph(tree,21,4,"\xe2\x94\x8c") && glyph(tree,23,5,"F"));
    key(tree,ARGAND_KEY_ESCAPE);
    CHECK(state(tree,menu).open == 0 && !state(tree,menu).active);

    /* Configure closes the lists and keeps the content. */
    click(tree,2,0);
    const ArgandMenuItem one[] = {{.label={"Go",2},.id=7}};
    const ArgandMenuOptions small = {.items=one,.count=1,.ascii=true};
    CHECK(argand_menu_configure(tree,menu,&small) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(state(tree,menu).open == 0 && glyph(tree,1,0,"G") && glyph(tree,7,0," "));
    CHECK(argand_menu_close(tree,menu) == ARGAND_RESULT_OK);

    /* Refused, and nothing changed. */
    ArgandMenuItem bad[] = {{.label={"A",1}},{.label={"B",1},.depth=2}};
    ArgandMenuOptions refused = {.items=bad,.count=2};
    CHECK(argand_menu_configure(tree,menu,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);   /* two deeper */
    bad[1] = (ArgandMenuItem){.flags=ARGAND_MENU_SEPARATOR};
    CHECK(argand_menu_configure(tree,menu,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);   /* a line on the bar */
    bad[1] = (ArgandMenuItem){.label={"B",1},.flags=1u << 9};
    CHECK(argand_menu_configure(tree,menu,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad[0] = (ArgandMenuItem){.label={"A",1},.depth=1};
    bad[1] = (ArgandMenuItem){.label={"B",1}};
    CHECK(argand_menu_configure(tree,menu,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);   /* the first not on the bar */
    ArgandMenuItem under_line[] = {{.label={"A",1}},{.depth=1,.flags=ARGAND_MENU_SEPARATOR},{.label={"C",1},.depth=2}};
    refused = (ArgandMenuOptions){.items=under_line,.count=3};
    CHECK(argand_menu_configure(tree,menu,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    refused = (ArgandMenuOptions){.items=NULL,.count=2};
    CHECK(argand_menu_configure(tree,menu,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_menu_configure(tree,menu,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_menu_get(tree,content,&(ArgandMenuState){0}) != ARGAND_RESULT_OK);
    publish(tree);
    CHECK(glyph(tree,1,0,"G"));
    const ArgandMenuOptions empty = {0};
    CHECK(argand_menu_configure(tree,menu,&empty) == ARGAND_RESULT_OK);
    CHECK(argand_menu_open_at(tree,menu,(ArgandCellPoint){0,0}) == ARGAND_RESULT_OUT_OF_RANGE);
    ArgandMenuChosen ignored;
    CHECK(argand_menu_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_CONTROL},&ignored) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_menu_chosen_decode((ArgandIntentView){.kind=ARGAND_INTENT_MENU,.payload=text("short")},&ignored) == ARGAND_RESULT_INVALID_ARGUMENT);

    /* A removed menu is a stale reference. */
    CHECK(argand_tree_remove(tree,menu) == ARGAND_RESULT_OK);
    CHECK(argand_menu_configure(tree,menu,&options) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(argand_menu_close(tree,menu) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
}

static void release(void *left, void *address, size_t count, size_t alignment);

static void *maybe(void *refuse, size_t count, size_t alignment)
{
    (void)alignment;
    return *(bool *)refuse ? NULL : malloc(count);
}

/* A choice whose intent cannot be staged leaves the menu as it was. */
static void refused_choice(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    ArgandTree *tree;
    ArgandNodeId menu;
    CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
    const ArgandMenuOptions options = {.items=items,.count=COUNT};
    CHECK(argand_menu_mount(tree,(ArgandNodeId){0},interactive,&options,&menu) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandEvent down = pointer(ARGAND_EVENT_POINTER_DOWN,13,0);
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&down,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(!state(tree,menu).active && state(tree,menu).open == 0);
    click(tree,2,0);
    CHECK(state(tree,menu).open == 1);
    down = pointer(ARGAND_EVENT_POINTER_DOWN,3,2);
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&down,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,menu).open == 1 && state(tree,menu).active);
    argand_tree_destroy(tree);
}

/* Fails the allocation numbered `left` and none after. */
static void *allocate(void *left, size_t count, size_t alignment)
{
    (void)alignment;
    long *n = left;
    return (*n)-- == 0 ? NULL : malloc(count);
}

static void release(void *left, void *address, size_t count, size_t alignment)
{
    (void)left; (void)count; (void)alignment;
    free(address);
}

static void refused_allocations(void)
{
    const ArgandMenuItem one[] = {{.label={"Go",2},.id=7}};
    const ArgandMenuOptions small = {.items=one,.count=1};
    const ArgandMenuOptions options = {.items=items,.count=COUNT};
    bool configured = false, mounted = false;
    for (long fail = 0; !configured || !mounted; ++fail) {
        const bool before = mounted;
        long left = -1;
        const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
        ArgandTree *tree;
        ArgandNodeId menu;
        CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
        if (!mounted) {
            left = fail;
            const ArgandResult r = argand_menu_mount(tree,(ArgandNodeId){0},interactive,&options,&menu);
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            mounted = r == ARGAND_RESULT_OK;
            if (!mounted) {
                CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
                argand_tree_destroy(tree);
                continue;
            }
        } else {
            CHECK(argand_menu_mount(tree,(ArgandNodeId){0},interactive,&small,&menu) == ARGAND_RESULT_OK);
        }
        CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
        left = fail;
        const ArgandResult r = argand_menu_configure(tree,menu,&options);
        left = -1;
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
        if (r == ARGAND_RESULT_OK) configured = true;
        CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
        CHECK(glyph(tree,1,0,r == ARGAND_RESULT_OK || !before ? "F" : "G"));
        CHECK(argand_menu_open_at(tree,menu,(ArgandCellPoint){1,1}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){30,10}) == ARGAND_RESULT_OK);
        argand_tree_destroy(tree);
        CHECK(fail < 10000);
    }
}

int main(void)
{
    drawing_and_keys();
    refused_allocations();
    refused_choice();
    printf("menu: ok\n");
    return 0;
}
