#include <argand/layout.h>
#include <argand/palette_command.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"palette-command consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define V(text) ((ArgandByteView){text,sizeof(text)-1})
/* The same, for a static initializer. */
#define T(text) {text,sizeof(text)-1}

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static ArgandCellSize area = {40,10};

/* Item indexes: File 0, New 1, Save 2, Save As 3, a separator 4, Recent 5, notes.txt 6, View 7, Wrap 8, Zoom 9,
 * In 10, Out 11, Help 12. The commands are New, Save, Save As, notes.txt, Wrap, In, Out and Help; In and Out are
 * under Zoom, which is off. */
static const ArgandMenuItem items[] = {
    {.label=T("File")},
    {.label=T("New"),.shortcut=T("Ctrl+N"),.depth=1,.id=1},
    {.label=T("Save"),.shortcut=T("Ctrl+S"),.depth=1,.id=2},
    {.label=T("Save As"),.depth=1,.id=3},
    {.depth=1,.flags=ARGAND_MENU_SEPARATOR},
    {.label=T("Recent"),.depth=1},
    {.label=T("notes.txt"),.depth=2,.id=4},
    {.label=T("View")},
    {.label=T("Wrap"),.depth=1,.id=5,.flags=ARGAND_MENU_CHECKED},
    {.label=T("Zoom"),.depth=1,.flags=ARGAND_MENU_DISABLED},
    {.label=T("In"),.depth=2,.id=6},
    {.label=T("Out"),.depth=2,.id=7},
    {.label=T("Help"),.id=8},
};
static const size_t item_count = sizeof items / sizeof items[0];

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
}

static void send(ArgandTree *tree, ArgandEvent event)
{
    ArgandDispatchResult result;
    const ArgandResult sent = argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&result);
    if (sent != ARGAND_RESULT_OK) fprintf(stderr,"event %d (key %u) refused: %d\n",(int)event.kind,
                                          event.kind == ARGAND_EVENT_KEY ? event.data.key.key : 0u,(int)sent);
    CHECK(sent == ARGAND_RESULT_OK);
    publish(tree);
}

static void key(ArgandTree *tree, uint32_t which, uint32_t modifiers)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=which,.modifiers=modifiers,.state=ARGAND_KEY_PRESS}});
}

static void type(ArgandTree *tree, const char *text)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_TEXT,.data.text={text,strlen(text)}});
}

static void pointer(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y)
{
    send(tree,(ArgandEvent){.kind=kind,.data.pointer={.id=1,.position={x,y},
                                                      .button=kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                                      .pressed=kind == ARGAND_EVENT_POINTER_DOWN ? ARGAND_BUTTON_PRIMARY : 0,
                                                      .has_position=true}});
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    pointer(tree,ARGAND_EVENT_POINTER_DOWN,x,y);
    pointer(tree,ARGAND_EVENT_POINTER_UP,x,y);
}

/* The last command chosen since the last look, or {0, ARGAND_MENU_NONE}. */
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

static ArgandPaletteCommandState state(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandPaletteCommandState s;
    CHECK(argand_palette_command_get(tree,node,&s) == ARGAND_RESULT_OK);
    return s;
}

static size_t match(const ArgandTree *tree, ArgandNodeId node, size_t rank)
{
    size_t item;
    CHECK(argand_palette_command_match(tree,node,rank,&item) == ARGAND_RESULT_OK);
    return item;
}

static bool query_is(const ArgandTree *tree, ArgandNodeId node, const char *want)
{
    ArgandByteView query;
    CHECK(argand_palette_command_query(tree,node,&query) == ARGAND_RESULT_OK);
    return query.count == strlen(want) && (!query.count || !memcmp(query.data,want,query.count));
}

/* A row of the frame as text, an empty cell as a space. */
static const char *row(const ArgandTree *tree, int32_t y)
{
    static char text[512];
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)area.columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        CHECK(at + view.glyph.count < sizeof text);
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    text[at] = 0;
    return text;
}

static ArgandCellStyle colours(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view.style;
}

/* The first column of a row holding a glyph. */
static int32_t column_of(const ArgandTree *tree, int32_t y, const char *glyph)
{
    for (int32_t x = 0; x < (int32_t)area.columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
        if (view.glyph.count == strlen(glyph) && !memcmp(view.glyph.data,glyph,view.glyph.count)) return x;
    }
    CHECK(!"the glyph is on the row");
    return -1;
}

static bool same_rgba(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static ArgandTree *with_palette(const ArgandPaletteCommandOptions *options, ArgandNodeId *node)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_palette_command_mount(tree,(ArgandNodeId){0},interactive,options,node) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(argand_tree_set_focus(tree,*node) == ARGAND_RESULT_OK);
    publish(tree);
    return tree;
}

static void matching(void)
{
    const ArgandPaletteCommandOptions options = {.items=items,.count=item_count,.placeholder=V("Find a command")};
    ArgandNodeId node;
    ArgandTree *tree = with_palette(&options,&node);
    /* An empty query matches every command in the given order; the highlight skips none that can be chosen. */
    ArgandPaletteCommandState s = state(tree,node);
    CHECK(s.commands == 8 && s.matches == 8 && s.highlighted == 1);
    const size_t given[] = {1,2,3,6,8,10,11,12};
    for (size_t i = 0; i < 8; ++i) CHECK(match(tree,node,i) == given[i]);
    CHECK(argand_palette_command_match(tree,node,8,&(size_t){0}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(strstr(row(tree,0),"Find a command") && strstr(row(tree,2),"File \xe2\x80\xba New") && strstr(row(tree,2),"Ctrl+N"));
    CHECK(strstr(row(tree,6),"View \xe2\x80\xba Wrap"));

    /* Characters in order, adjacent ones and word starts first, the given order when equal. */
    CHECK(argand_palette_command_set_query(tree,node,V("sav")) == ARGAND_RESULT_OK);
    publish(tree);
    s = state(tree,node);
    CHECK(s.matches == 2 && match(tree,node,0) == 2 && match(tree,node,1) == 3 && s.highlighted == 2);
    CHECK(query_is(tree,node,"sav"));
    /* "File › Save": the matched S, a and v are in the engaged colour, the rest is not. */
    const ArgandControlStyle style = argand_control_style_default();
    CHECK(strstr(row(tree,2),"File \xe2\x80\xba Save"));
    const int32_t save = column_of(tree,2,"S"), file = column_of(tree,2,"F");
    CHECK(same_rgba(colours(tree,save,2).foreground,style.engaged.background));
    CHECK(same_rgba(colours(tree,save + 2,2).foreground,style.engaged.background));
    CHECK(!same_rgba(colours(tree,save + 3,2).foreground,style.engaged.background));
    CHECK(!same_rgba(colours(tree,file,2).foreground,style.engaged.background));
    CHECK(same_rgba(colours(tree,file,2).background,style.focused.background));

    CHECK(argand_palette_command_set_query(tree,node,V("fs")) == ARGAND_RESULT_OK);
    s = state(tree,node);
    CHECK(s.matches == 3 && match(tree,node,0) == 2 && match(tree,node,1) == 3 && match(tree,node,2) == 6);
    /* Either case, and the start of the second word over the w inside the first. */
    CHECK(argand_palette_command_set_query(tree,node,V("WR")) == ARGAND_RESULT_OK);
    s = state(tree,node);
    CHECK(s.matches == 1 && match(tree,node,0) == 8);
    /* Commands under an item that is off match, but none can be chosen. */
    CHECK(argand_palette_command_set_query(tree,node,V("zo")) == ARGAND_RESULT_OK);
    publish(tree);
    s = state(tree,node);
    CHECK(s.matches == 2 && s.highlighted == ARGAND_MENU_NONE);
    key(tree,ARGAND_KEY_ENTER,0);
    CHECK(chosen(tree).index == ARGAND_MENU_NONE);
    click(tree,3,2);
    CHECK(chosen(tree).index == ARGAND_MENU_NONE);
    CHECK(argand_palette_command_set_query(tree,node,V("qqq")) == ARGAND_RESULT_OK);
    s = state(tree,node);
    CHECK(s.matches == 0 && s.highlighted == ARGAND_MENU_NONE);
    CHECK(argand_palette_command_set_query(tree,node,V("a much longer query than any command's path")) == ARGAND_RESULT_OK);
    CHECK(state(tree,node).matches == 0);
    argand_tree_destroy(tree);
}

static void keys_and_pointer(void)
{
    const ArgandPaletteCommandOptions options = {.items=items,.count=item_count};
    ArgandNodeId node;
    ArgandTree *tree = with_palette(&options,&node);
    /* Down past the commands that are off, and no further than the last. */
    for (int i = 0; i < 4; ++i) key(tree,ARGAND_KEY_DOWN,0);
    CHECK(state(tree,node).highlighted == 8);
    key(tree,ARGAND_KEY_DOWN,0);
    CHECK(state(tree,node).highlighted == 12);
    key(tree,ARGAND_KEY_DOWN,0);
    CHECK(state(tree,node).highlighted == 12);
    key(tree,ARGAND_KEY_UP,0);
    CHECK(state(tree,node).highlighted == 8);
    key(tree,ARGAND_KEY_PAGE_UP,0);
    CHECK(state(tree,node).highlighted == 1);
    key(tree,ARGAND_KEY_PAGE_DOWN,0);
    CHECK(state(tree,node).highlighted == 12);
    key(tree,ARGAND_KEY_ENTER,0);
    ArgandMenuChosen c = chosen(tree);
    CHECK(c.id == 8 && c.index == 12);
    /* Escape is left to whoever shows the palette. */
    ArgandDispatchResult result;
    const ArgandEvent escape = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_ESCAPE,.state=ARGAND_KEY_PRESS}};
    CHECK(argand_tree_dispatch(tree,&escape,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK && !result.consumed);

    /* Typing, Backspace, the caret and the editor's keys. */
    type(tree,"s");
    type(tree,"v");
    CHECK(query_is(tree,node,"sv") && state(tree,node).highlighted == 2);
    key(tree,ARGAND_KEY_BACKSPACE,0);
    CHECK(query_is(tree,node,"s") && state(tree,node).matches == 3);
    key(tree,ARGAND_KEY_HOME,0);
    type(tree,"x");
    CHECK(query_is(tree,node,"xs") && state(tree,node).matches == 0);
    /* Shift with a move selects, and typing replaces the selection. */
    key(tree,ARGAND_KEY_END,0);
    key(tree,ARGAND_KEY_LEFT,ARGAND_MOD_SHIFT);
    type(tree,"a");
    CHECK(query_is(tree,node,"xa") && state(tree,node).matches == 0);
    key(tree,ARGAND_KEY_HOME,0);
    key(tree,ARGAND_KEY_DELETE,0);
    CHECK(query_is(tree,node,"a") && state(tree,node).matches == 3);
    /* A press on the query places the caret. */
    CHECK(argand_palette_command_set_query(tree,node,V("save")) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(strstr(row(tree,0),"save"));
    click(tree,5,0);
    type(tree,"X");
    CHECK(query_is(tree,node,"saXve"));
    /* A query on one line only. */
    CHECK(argand_palette_command_set_query(tree,node,V("a\nb")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(query_is(tree,node,"saXve"));
    CHECK(argand_palette_command_set_query(tree,node,(ArgandByteView){0}) == ARGAND_RESULT_OK);
    publish(tree);

    /* The pointer over a command highlights it and a press chooses it. */
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,4,3);
    CHECK(state(tree,node).highlighted == 2);
    click(tree,4,4);
    c = chosen(tree);
    CHECK(c.id == 3 && c.index == 3 && state(tree,node).highlighted == 3);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,4,7);
    CHECK(state(tree,node).highlighted == 3);
    argand_tree_destroy(tree);
}

static void scrolling_and_looks(void)
{
    const ArgandPaletteCommandOptions options = {.items=items,.count=item_count,.ascii=true};
    ArgandNodeId node;
    area = (ArgandCellSize){40,4};
    ArgandTree *tree = with_palette(&options,&node);
    /* Two rows of commands under the query and the divider; the list follows the highlight. */
    CHECK(row(tree,0)[1] == '>' && row(tree,1)[0] == '-');
    CHECK(strstr(row(tree,2),"File > New") && strstr(row(tree,3),"File > Save"));
    for (int i = 0; i < 3; ++i) key(tree,ARGAND_KEY_DOWN,0);
    CHECK(strstr(row(tree,2),"File > Save As") && strstr(row(tree,3),"File > Recent > notes.txt"));
    key(tree,ARGAND_KEY_UP,0);
    CHECK(strstr(row(tree,2),"File > Save As") && strstr(row(tree,3),"File > Recent > notes.txt"));
    key(tree,ARGAND_KEY_UP,0);
    CHECK(strstr(row(tree,2),"File > Save") && !strstr(row(tree,2),"As"));
    /* Two rows: the query and one command, no divider. */
    area = (ArgandCellSize){40,2};
    publish(tree);
    CHECK(strstr(row(tree,1),"File > Save"));
    /* A query longer than its row keeps the caret in view. */
    area = (ArgandCellSize){12,4};
    CHECK(argand_palette_command_set_query(tree,node,V("abcdefghijklmnop")) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(strstr(row(tree,0),"jklmnop"));
    argand_tree_destroy(tree);
    /* The natural size, in a box that gives its children theirs: the query, the divider and every command; the
     * widest path ("File > Recent > notes.txt", 25 columns) with the mark, the widest shortcut and the spaces. */
    area = (ArgandCellSize){60,24};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandNodeId box;
    CHECK(argand_box_layout_mount(tree,(ArgandNodeId){0},interactive,&(ArgandBoxLayout){0},&box) == ARGAND_RESULT_OK);
    CHECK(argand_palette_command_mount(tree,box,interactive,&options,&node) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,node,&geometry) == ARGAND_RESULT_OK);
    CHECK(geometry.bounds.size.rows == 10 && geometry.bounds.size.columns > 1 + 25 + 2 + 6 + 1);
    argand_tree_destroy(tree);
    area = (ArgandCellSize){40,10};
}

static void configure_and_refusals(void)
{
    ArgandPaletteCommandOptions options = {.items=items,.count=item_count};
    ArgandNodeId node;
    ArgandTree *tree = with_palette(&options,&node);
    CHECK(argand_palette_command_set_query(tree,node,V("o")) == ARGAND_RESULT_OK);
    /* New commands keep the query. */
    const ArgandMenuItem fewer[] = {{.label=V("Open"),.id=20},{.label=V("Close"),.id=21},{.label=V("Quit"),.id=22}};
    options = (ArgandPaletteCommandOptions){.items=fewer,.count=3};
    CHECK(argand_palette_command_configure(tree,node,&options) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandPaletteCommandState s = state(tree,node);
    CHECK(s.commands == 3 && s.matches == 2 && s.highlighted == 0 && query_is(tree,node,"o"));
    /* No commands at all. */
    options = (ArgandPaletteCommandOptions){0};
    CHECK(argand_palette_command_configure(tree,node,&options) == ARGAND_RESULT_OK);
    publish(tree);
    s = state(tree,node);
    CHECK(s.commands == 0 && s.matches == 0 && s.highlighted == ARGAND_MENU_NONE);

    /* Items as a menu refuses them, a bad style, and nothing given; each leaves the palette as it was. */
    const ArgandMenuItem deep_first[] = {{.label=V("Deep"),.depth=1}};
    const ArgandMenuItem jump[] = {{.label=V("A")},{.label=V("B"),.depth=2}};
    const ArgandMenuItem bare_separator[] = {{.flags=ARGAND_MENU_SEPARATOR}};
    const ArgandMenuItem unknown_flag[] = {{.label=V("A"),.flags=1u << 7}};
    const ArgandMenuItem no_label_data[] = {{.label={NULL,3}}};
    const ArgandMenuItem *refused[] = {deep_first,jump,bare_separator,unknown_flag,no_label_data};
    const size_t refused_counts[] = {1,2,1,1,1};
    for (size_t i = 0; i < 5; ++i) {
        options = (ArgandPaletteCommandOptions){.items=refused[i],.count=refused_counts[i]};
        CHECK(argand_palette_command_configure(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    ArgandControlStyle bad = argand_control_style_default();
    bad.width.ambiguous = (ArgandWidthChoice)99;
    options = (ArgandPaletteCommandOptions){.style=&bad};
    CHECK(argand_palette_command_configure(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options = (ArgandPaletteCommandOptions){.count=2};
    CHECK(argand_palette_command_configure(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options = (ArgandPaletteCommandOptions){.placeholder={NULL,2}};
    CHECK(argand_palette_command_configure(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_palette_command_configure(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_palette_command_set_query(tree,node,(ArgandByteView){NULL,1}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_palette_command_set_query(tree,node,V("\xff")) != ARGAND_RESULT_OK);
    CHECK(state(tree,node).commands == 0 && query_is(tree,node,"o"));
    CHECK(argand_palette_command_get(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_palette_command_query(tree,node,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_palette_command_match(tree,node,0,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_palette_command_match(tree,node,0,&(size_t){0}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_palette_command_mount(tree,(ArgandNodeId){0},interactive,NULL,&node) != ARGAND_RESULT_OK);
    /* Another kind of node is not a palette. */
    ArgandNodeId button;
    CHECK(argand_button_mount(tree,node,interactive,V("b"),NULL,&button) == ARGAND_RESULT_OK);
    CHECK(argand_palette_command_get(tree,button,&s) != ARGAND_RESULT_OK);
    CHECK(argand_palette_command_set_query(tree,button,V("x")) != ARGAND_RESULT_OK);
    CHECK(argand_palette_command_configure(NULL,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

static void release(void *context, void *address, size_t count, size_t alignment)
{
    (void)context; (void)count; (void)alignment;
    free(address);
}

/* Fails the allocation numbered `left` and none after. */
static void *allocate(void *left, size_t count, size_t alignment)
{
    (void)alignment;
    long *n = left;
    return (*n)-- == 0 ? NULL : malloc(count);
}

/* Each allocation of a mount, a configure and a query refused in turn: what was there stays, nothing is lost. */
static void refused_allocations(void)
{
    const ArgandPaletteCommandOptions options = {.items=items,.count=item_count,.placeholder=V("Find")};
    for (int stage = 0; stage < 3; ++stage) {
        for (long fail = 0;; ++fail) {
            long left = -1;
            const ArgandAllocator counting = {.context=&left,.allocate=allocate,.release=release};
            ArgandTree *tree;
            ArgandNodeId node;
            CHECK(argand_tree_create(&counting,&tree) == ARGAND_RESULT_OK);
            if (stage) CHECK(argand_palette_command_mount(tree,(ArgandNodeId){0},interactive,&options,&node) == ARGAND_RESULT_OK);
            left = fail;
            ArgandResult r;
            if (!stage) r = argand_palette_command_mount(tree,(ArgandNodeId){0},interactive,&options,&node);
            else if (stage == 1) r = argand_palette_command_configure(tree,node,&options);
            else r = argand_palette_command_set_query(tree,node,V("save as"));
            left = -1;
            CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
            if (stage && r != ARGAND_RESULT_OK) CHECK(state(tree,node).matches == 8 && query_is(tree,node,""));
            CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
            argand_tree_destroy(tree);
            if (r == ARGAND_RESULT_OK) break;
            CHECK(fail < 10000);
        }
    }
}

int main(void)
{
    matching();
    keys_and_pointer();
    scrolling_and_looks();
    configure_and_refusals();
    refused_allocations();
    printf("palette-command: ok\n");
    return 0;
}
