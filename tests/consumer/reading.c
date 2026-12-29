/* Reading the screen as text (reading.h): what is told, what is left out, and what is refused. What each stock component
 * tells is in scene_reading.c. */
#include <argand/controls.h>
#include <argand/form.h>
#include <argand/layout.h>
#include <argand/modal.h>
#include <argand/reading.h>
#include <argand/scene.h>
#include <argand/viewport.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"reading line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define BYTES(text) ((ArgandByteView){text,sizeof(text)-1})

typedef struct Heap { size_t attempts, fail_at, live; } Heap;

static void *allocate(void *value, size_t bytes, size_t alignment)
{
    (void)alignment;
    Heap *heap = value;
    if (++heap->attempts == heap->fail_at) return NULL;
    void *block = malloc(bytes);
    if (block) ++heap->live;
    return block;
}

static void release(void *value, void *block, size_t bytes, size_t alignment)
{
    (void)bytes, (void)alignment;
    Heap *heap = value;
    CHECK(heap->live);
    --heap->live;
    free(block);
}

static const ArgandNodeId none = {0};
static const ArgandMountOptions shown = {.enabled=true,.hit_testable=true}, keyed = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandCellSize screen = {30,8};

static ArgandNodeId box_of(ArgandTree *tree, ArgandNodeId parent, ArgandBoxLayoutKind kind, bool grow)
{
    ArgandNodeId node;
    OK(argand_box_layout_mount(tree,parent,shown,&(ArgandBoxLayout){.kind=kind,.fallback={.grow_columns=grow,.grow_rows=grow}},&node));
    return node;
}

static ArgandNodeId box(ArgandTree *tree, ArgandNodeId parent, ArgandBoxLayoutKind kind) { return box_of(tree,parent,kind,false); }

static ArgandNodeId label(ArgandTree *tree, ArgandNodeId parent, ArgandByteView text)
{
    ArgandNodeId node;
    OK(argand_label_mount(tree,parent,shown,&(ArgandLabelOptions){.text=text,
        .style={.width={ARGAND_WIDTH_ONE,ARGAND_WIDTH_TWO},.tab_stop=4,.color={.foreground={255,255,255,255}}}},&node));
    return node;
}

static ArgandNodeId button(ArgandTree *tree, ArgandNodeId parent, ArgandByteView text)
{
    ArgandNodeId node;
    OK(argand_button_mount(tree,parent,keyed,text,NULL,&node));
    return node;
}

static bool reads_with(const ArgandTree *tree, ArgandReadingOptions options, const char *expected)
{
    ArgandReading *reading;
    char text[2048];
    size_t count;
    OK(argand_tree_read(tree,&options,&reading));
    OK(argand_reading_text(reading,text,sizeof(text),&count));
    argand_reading_destroy(reading);
    const bool same = count == strlen(expected) && !memcmp(text,expected,count);
    if (!same) fprintf(stderr,"%.*s",(int)count,text);
    return same;
}

static bool reads(const ArgandTree *tree, const char *expected) { return reads_with(tree,(ArgandReadingOptions){0},expected); }

/* A component of a program: three cells that say "abc" over a line of blocks. */
static ArgandResult own_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state, (void)context, (void)constraints;
    *preferred = (ArgandCellSize){5,3};
    return ARGAND_RESULT_OK;
}

static ArgandResult own_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state, (void)context, (void)assigned;
    return ARGAND_RESULT_OK;
}

typedef struct Own { ArgandTree *tree; ArgandResult inside; } Own;

static ArgandResult own_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    static const char *const rows[2][4] = {{"a","b"," ","c"},{"\xe2\x96\x88","\xe2\x94\x80","\xe2\xa0\x81","\xe2\x96\x88"}};
    const Own *own = state;
    (void)assigned;
    ArgandReading *reading = NULL;
    ((Own *)own)->inside = argand_tree_read(own->tree,NULL,&reading);
    CHECK(!reading);
    ArgandResult result = ARGAND_RESULT_OK;
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4 && result == ARGAND_RESULT_OK; ++x)
            result = argand_paint_glyph(paint,(ArgandCellPoint){x,y},(ArgandByteView){rows[y][x],strlen(rows[y][x])},1,
                                        (ArgandCellStyle){.foreground={255,255,255,255}});
    return result;
}

static const ArgandComponentOps own_ops = {.measure=own_measure,.layout=own_layout,.paint=own_paint};

static void order_and_items(void)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    ArgandReading *reading = NULL;
    CHECK(argand_tree_read(tree,NULL,&reading) == ARGAND_RESULT_WRONG_PHASE && !reading);
    const ArgandNodeId column = box(tree,none,ARGAND_BOX_LAYOUT_COLUMN), first = label(tree,column,BYTES("One \"quoted\"\nof two lines"));
    const ArgandNodeId press = button(tree,column,BYTES("Go"));
    ArgandNodeId check;
    OK(argand_checkbox_mount(tree,column,(ArgandMountOptions){0},BYTES("Off"),NULL,true,&check));
    OK(argand_tree_publish(tree,screen));
    OK(argand_tree_set_focus(tree,press));
    OK(argand_tree_publish(tree,screen));
    CHECK(reads(tree,"text \"One \\\"quoted\\\"\\nof two lines\"\nbutton \"Go\", focused\ncheckbox \"Off\", disabled, checked\n"));

    OK(argand_tree_read(tree,NULL,&reading));
    CHECK(argand_reading_count(reading) == 3 && argand_reading_count(NULL) == 0);
    ArgandReadingItem item = {.places=77};
    CHECK(argand_reading_item(reading,3,&item) == ARGAND_RESULT_OUT_OF_RANGE && item.places == 77);
    CHECK(argand_reading_item(NULL,0,&item) == ARGAND_RESULT_INVALID_ARGUMENT && argand_reading_item(reading,0,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_reading_item(reading,1,&item));
    CHECK(item.role == ARGAND_ROLE_BUTTON && item.state == ARGAND_READING_FOCUSED && item.node.slot == press.slot && !item.level);
    CHECK(item.bounds.origin.y == 2 && item.bounds.size.rows == 1 && item.name.count == 2 && !item.value.count && !item.places);

    /* It is a copy: the tree goes on and goes away, and it stays. */
    OK(argand_tree_remove(tree,first));
    OK(argand_tree_publish(tree,screen));
    CHECK(reads(tree,"button \"Go\", focused\ncheckbox \"Off\", disabled, checked\n"));
    argand_tree_destroy(tree);
    OK(argand_reading_item(reading,0,&item));
    CHECK(item.role == ARGAND_ROLE_TEXT && item.name.count == 25 && !memcmp(item.name.data,"One",3));

    /* As text: how much room it needs, and nothing written into too little. */
    char text[128];
    size_t need = 0;
    CHECK(argand_reading_text(reading,NULL,0,&need) == ARGAND_RESULT_INSUFFICIENT_BUFFER && need == 91);
    memset(text,'#',sizeof(text));
    CHECK(argand_reading_text(reading,text,need - 1,NULL) == ARGAND_RESULT_INSUFFICIENT_BUFFER && text[0] == '#');
    OK(argand_reading_text(reading,text,need,NULL));
    CHECK(text[need - 1] == '\n' && text[need] == '#');
    CHECK(argand_reading_text(NULL,text,8,NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_reading_text(reading,NULL,8,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_reading_destroy(reading);
    argand_reading_destroy(NULL);
    CHECK(argand_tree_read(NULL,NULL,&reading) == ARGAND_RESULT_INVALID_ARGUMENT);

    for (int role = 0; role <= ARGAND_ROLE_HEADING; ++role) CHECK(argand_role_name((ArgandRole)role) && *argand_role_name((ArgandRole)role));
    CHECK(!argand_role_name((ArgandRole)(ARGAND_ROLE_HEADING + 1)) && !argand_role_name((ArgandRole)-1));
}

/* What nobody can see is not told: scrolled out, under something, without a place. */
static void unseen(void)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    const ArgandNodeId stack = box_of(tree,none,ARGAND_BOX_LAYOUT_STACK,true);
    ArgandNodeId view;
    OK(argand_viewport_mount(tree,stack,shown,(ArgandViewportOptions){.scroll_rows=true,.requested={0,2}},&view));
    const ArgandNodeId column = box(tree,view,ARGAND_BOX_LAYOUT_COLUMN);
    label(tree,column,BYTES("above"));
    label(tree,column,BYTES("half\nseen\nhere"));
    for (int i = 0; i < 9; ++i) label(tree,column,BYTES("row"));
    label(tree,column,BYTES("below"));
    OK(argand_tree_publish(tree,(ArgandCellSize){12,3}));
    CHECK(reads(tree,"text \"seen\\nhere\"\ntext \"row\"\n"));
    /* A panel over all of it. */
    ArgandNodeId panel;
    OK(argand_panel_mount(tree,stack,shown,&(ArgandPanelOptions){.fill={20,20,20,255}},&panel));
    label(tree,panel,BYTES("front"));
    OK(argand_tree_publish(tree,(ArgandCellSize){12,3}));
    CHECK(reads(tree,"text \"front\"\n"));
    /* Mounted since the last picture: it is told once it has a place. */
    OK(argand_tree_remove(tree,panel));
    label(tree,column,BYTES("new"));
    OK(argand_viewport_set(tree,view,(ArgandViewportOptions){.scroll_rows=true,.requested={0,99}}));
    CHECK(reads(tree,""));
    OK(argand_tree_publish(tree,(ArgandCellSize){12,3}));
    CHECK(reads(tree,"text \"row\"\ntext \"below\"\ntext \"new\"\n"));
    argand_tree_destroy(tree);
}

static void dialogs(void)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    ArgandNodeId stack, layer;
    OK(argand_modal_stack_mount(tree,none,shown,&stack));
    const ArgandNodeId column = box(tree,stack,ARGAND_BOX_LAYOUT_COLUMN);
    label(tree,column,BYTES("Readings"));
    button(tree,column,BYTES("Leave"));
    OK(argand_modal_push(tree,stack,&(ArgandModalLayerOptions){.bounds={{4,3},{20,4}},.dismissible=true},&layer));
    button(tree,layer,BYTES("Really"));
    OK(argand_tree_set_name(tree,layer,BYTES("Leave?")));
    OK(argand_tree_publish(tree,screen));
    OK(argand_tree_publish(tree,screen));
    CHECK(reads(tree,"text \"Readings\", behind\nbutton \"Leave\", behind\ndialog \"Leave?\"\n  button \"Really\", focused\n"));
    CHECK(reads_with(tree,(ArgandReadingOptions){.front_only=true},"dialog \"Leave?\"\n  button \"Really\", focused\n"));
    bool removed;
    OK(argand_modal_dismiss(tree,stack,false,&removed));
    OK(argand_tree_publish(tree,screen));
    CHECK(removed && reads_with(tree,(ArgandReadingOptions){.front_only=true},"text \"Readings\"\nbutton \"Leave\"\n"));
    argand_tree_destroy(tree);
}

static void names(void)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL,&tree));
    const ArgandNodeId column = box(tree,none,ARGAND_BOX_LAYOUT_COLUMN), press = button(tree,column,BYTES("Go"));
    Own own = {.tree=tree};
    ArgandNodeId drawn;
    OK(argand_tree_mount(tree,column,&own_ops,&own,shown,&drawn));
    OK(argand_tree_publish(tree,screen));
    CHECK(own.inside == ARGAND_RESULT_WRONG_PHASE);
    /* What a program draws itself is told by its words, without blocks and lines. */
    CHECK(reads(tree,"button \"Go\"\ntext \"ab c\"\n"));
    const ArgandFrame *before = argand_tree_frame(tree);
    char given[] = "Start the kettle";
    OK(argand_tree_set_name(tree,press,(ArgandByteView){given,16}));
    given[0] = '#';
    OK(argand_tree_set_name(tree,drawn,BYTES("Kettle")));
    OK(argand_tree_set_name(tree,column,BYTES(" Kitchen ")));
    CHECK(reads(tree,"group \"Kitchen\"\n  button \"Start the kettle\"\n  image \"Kettle\"\n"));
    CHECK(!argand_tree_pending(tree) && argand_tree_frame(tree) == before);
    ArgandByteView name;
    OK(argand_tree_name(tree,press,&name));
    CHECK(name.count == 16 && !memcmp(name.data,"Start",5));
    CHECK(argand_tree_set_name(tree,press,BYTES("\xff")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_name(tree,press,(ArgandByteView){NULL,3}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_name(NULL,press,BYTES("x")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_name(tree,press,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_tree_name(tree,press,&name));
    CHECK(name.count == 16);
    OK(argand_tree_set_name(tree,press,(ArgandByteView){0}));
    OK(argand_tree_name(tree,press,&name));
    CHECK(!name.count && !name.data);
    OK(argand_tree_set_name(tree,column,(ArgandByteView){0}));
    CHECK(reads(tree,"button \"Go\"\nimage \"Kettle\"\n"));
    /* A node that is gone, and the one that has its place now: no name is left. */
    OK(argand_tree_remove(tree,drawn));
    CHECK(argand_tree_set_name(tree,drawn,BYTES("x")) == ARGAND_RESULT_STALE_REFERENCE && argand_tree_name(tree,drawn,&name) == ARGAND_RESULT_STALE_REFERENCE);
    OK(argand_tree_mount(tree,column,&own_ops,&own,shown,&drawn));
    OK(argand_tree_name(tree,drawn,&name));
    CHECK(!name.count);
    argand_tree_destroy(tree);
}

/* A secret is never told, whichever component shows it. */
static void secrets(void)
{
    ArgandTree *tree;
    ArgandEditor *editor;
    OK(argand_tree_create(NULL,&tree));
    OK(argand_editor_create(NULL,BYTES("hunter2"),NULL,&editor));
    const ArgandNodeId column = box(tree,none,ARGAND_BOX_LAYOUT_COLUMN);
    ArgandNodeId view, form;
    OK(argand_editor_view_mount(tree,column,keyed,&(ArgandEditorViewOptions){.editor=editor},&view));
    const ArgandFormField field = {.name=BYTES("key"),.label=BYTES("Key"),.kind=ARGAND_FORM_SECRET,.text=BYTES("swordfish")};
    OK(argand_form_mount(tree,column,keyed,&(ArgandFormOptions){.fields=&field,.field_count=1},&form));
    OK(argand_tree_publish(tree,screen));
    CHECK(reads(tree,"text field = \"hunter2\"\nform\n  text field \"Key\", highlighted, secret\n  button \"Send\"\n"));
    OK(argand_editor_set_private(editor,true));
    CHECK(reads(tree,"text field, secret\nform\n  text field \"Key\", highlighted, secret\n  button \"Send\"\n"));
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
}

/* Every allocation that fails leaves the tree and the answer as they were. */
static void memory(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {&heap,allocate,release};
    ArgandTree *tree;
    OK(argand_tree_create(&allocator,&tree));
    const ArgandNodeId column = box(tree,none,ARGAND_BOX_LAYOUT_COLUMN);
    Own own = {.tree=tree};
    ArgandNodeId drawn;
    OK(argand_tree_mount(tree,column,&own_ops,&own,shown,&drawn));
    for (int i = 0; i < 20; ++i) label(tree,column,BYTES("a line that takes its room"));
    OK(argand_tree_publish(tree,(ArgandCellSize){30,30}));
    const size_t live = heap.live;
    size_t failures = 0;
    ArgandReading *reading = NULL;
    for (;; ++failures) {
        heap.fail_at = heap.attempts + 1 + failures;
        const ArgandResult result = argand_tree_read(tree,NULL,&reading);
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && !reading && heap.live == live);
    }
    heap.fail_at = 0;
    CHECK(failures > 6 && argand_reading_count(reading) == 21);
    argand_reading_destroy(reading);
    CHECK(heap.live == live);
    OK(argand_tree_set_name(tree,drawn,BYTES("kept")));
    heap.fail_at = heap.attempts + 1;
    CHECK(argand_tree_set_name(tree,drawn,BYTES("lost")) == ARGAND_RESULT_ALLOCATION_FAILED);
    ArgandByteView name;
    OK(argand_tree_name(tree,drawn,&name));
    CHECK(name.count == 4 && !memcmp(name.data,"kept",4));
    argand_tree_destroy(tree);
    CHECK(!heap.live);
}

/* The field "says" of a scene. */
static void scenes(void)
{
    ArgandScene *scene;
    const ArgandFrame *frame;
    OK(argand_scene_create(NULL,NULL,&scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_command(scene,BYTES("{\"op\":\"slider\",\"id\":\"s\",\"maximum\":9,\"step\":1,\"value\":3,\"says\":\"Loudness\"}")));
    OK(argand_scene_render(scene,screen,&frame));
    CHECK(reads(argand_scene_tree(scene),"slider \"Loudness\" = \"3\"\n"));
    OK(argand_scene_command(scene,BYTES("{\"op\":\"slider\",\"id\":\"s\",\"value\":4}")));
    OK(argand_scene_render(scene,screen,&frame));
    CHECK(reads(argand_scene_tree(scene),"slider \"Loudness\" = \"4\"\n"));
    CHECK(argand_scene_command(scene,BYTES("{\"op\":\"slider\",\"id\":\"s\",\"says\":7}")) != ARGAND_RESULT_OK);
    OK(argand_scene_command(scene,BYTES("{\"op\":\"slider\",\"id\":\"s\",\"says\":\"\"}")));
    OK(argand_scene_render(scene,screen,&frame));
    CHECK(reads(argand_scene_tree(scene),"slider = \"4\"\n"));
    argand_scene_destroy(scene);
    /* A name that the program gave stays when the scene, which says none, changes the element. */
    OK(argand_scene_create(NULL,NULL,&scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_command(scene,BYTES("{\"op\":\"slider\",\"id\":\"s\",\"maximum\":9,\"step\":1,\"value\":3}")));
    OK(argand_scene_render(scene,screen,&frame));
    ArgandNodeId node;
    OK(argand_tree_hit(argand_scene_tree(scene),(ArgandCellPoint){0,0},&node));
    OK(argand_tree_set_name(argand_scene_tree(scene),node,BYTES("Mine")));
    OK(argand_scene_command(scene,BYTES("{\"op\":\"slider\",\"id\":\"s\",\"value\":5}")));
    OK(argand_scene_render(scene,screen,&frame));
    CHECK(reads(argand_scene_tree(scene),"slider \"Mine\" = \"5\"\n"));
    argand_scene_destroy(scene);
}

/* A list that is closed is told only as closed; open, what stands in it is told too, below what opened it. */
static ArgandScene *scene_of(const char *json, ArgandCellSize size)
{
    ArgandScene *scene;
    const ArgandFrame *frame;
    OK(argand_scene_create(NULL,NULL,&scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_command(scene,(ArgandByteView){json,strlen(json)}));
    OK(argand_scene_render(scene,size,&frame));
    return scene;
}

static void send(ArgandScene *scene, ArgandCellSize size, ArgandEvent event)
{
    ArgandDispatchResult routed;
    const ArgandFrame *frame;
    OK(argand_scene_dispatch(scene,&event,(ArgandByteView){0},NULL,&routed));
    OK(argand_scene_render(scene,size,&frame));
}

static void key(ArgandScene *scene, ArgandCellSize size, uint32_t code)
{
    send(scene,size,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=code,.state=ARGAND_KEY_PRESS}});
}

static void press(ArgandScene *scene, ArgandCellSize size, int32_t x, int32_t y)
{
    for (int up = 0; up < 2; ++up)
        send(scene,size,(ArgandEvent){.kind=up ? ARGAND_EVENT_POINTER_UP : ARGAND_EVENT_POINTER_DOWN,
            .data.pointer={.id=1,.position={x,y},.button=ARGAND_BUTTON_PRIMARY,.pressed=up ? 0 : ARGAND_BUTTON_PRIMARY,.has_position=true}});
}

static void open_lists(void)
{
    const ArgandCellSize size = {40,12}, narrow = {20,8};
    ArgandScene *scene = scene_of("{\"op\":\"menu\",\"id\":\"m\",\"items\":[{\"label\":\"File\",\"id\":1,\"items\":["
        "{\"label\":\"New\",\"shortcut\":\"Ctrl+N\",\"id\":10},{\"separator\":true},"
        "{\"label\":\"Recent\",\"id\":12,\"items\":[{\"label\":\"notes.md\",\"id\":30,\"checked\":true}]},"
        "{\"label\":\"Quit\",\"id\":13,\"disabled\":true}]},{\"label\":\"Help\",\"id\":3}]}",size);
    CHECK(reads(argand_scene_tree(scene),
        "menu bar\n"
        "  menu item \"File\", collapsed\n"
        "  menu item \"Help\"\n"));
    press(scene,size,1,0);
    CHECK(reads(argand_scene_tree(scene),
        "menu bar, focused\n"
        "  menu item \"File\", expanded, highlighted\n"
        "    menu\n"
        "      menu item \"New\" = \"Ctrl+N\"\n"
        "      menu item \"Recent\", collapsed\n"
        "      menu item \"Quit\", disabled\n"
        "  menu item \"Help\"\n"));
    key(scene,size,ARGAND_KEY_DOWN);
    key(scene,size,ARGAND_KEY_DOWN);
    key(scene,size,ARGAND_KEY_RIGHT);
    CHECK(reads(argand_scene_tree(scene),
        "menu bar, focused\n"
        "  menu item \"File\", expanded, highlighted\n"
        "    menu\n"
        "      menu item \"New\" = \"Ctrl+N\"\n"
        "      menu item \"Recent\", expanded, highlighted\n"
        "        menu\n"
        "          menu item \"notes.md\", checked, highlighted\n"
        "      menu item \"Quit\", disabled\n"
        "  menu item \"Help\"\n"));
    argand_scene_destroy(scene);

    scene = scene_of("{\"op\":\"tabs\",\"id\":\"t\",\"names\":[\"Summary\",\"Details\",\"History\",\"Owners\"]}",narrow);
    CHECK(reads(argand_scene_tree(scene),
        "tab list\n"
        "  tab \"Summary\", selected, 1 of 4\n"
        "  select, collapsed\n"));
    press(scene,narrow,10,0);
    key(scene,narrow,ARGAND_KEY_DOWN);
    CHECK(reads(argand_scene_tree(scene),
        "tab list, focused\n"
        "  tab \"Summary\", selected, 1 of 4\n"
        "  select, expanded\n"
        "    tab \"Details\", 2 of 4\n"
        "    tab \"History\", highlighted, 3 of 4\n"
        "    tab \"Owners\", 4 of 4\n"));
    argand_scene_destroy(scene);

    scene = scene_of("{\"op\":\"breadcrumb\",\"id\":\"b\",\"parts\":[\"Home\",\"Projects\",\"Argand\",\"docs\"]}",narrow);
    CHECK(reads(argand_scene_tree(scene),
        "group\n"
        "  link \"Home\", 1 of 4\n"
        "  select, collapsed\n"
        "  link \"docs\", selected, 4 of 4\n"));
    press(scene,narrow,8,0);
    key(scene,narrow,ARGAND_KEY_DOWN);
    CHECK(reads(argand_scene_tree(scene),
        "group, focused\n"
        "  link \"Home\", 1 of 4\n"
        "  select, expanded\n"
        "    link \"Projects\", 2 of 4\n"
        "    link \"Argand\", highlighted, 3 of 4\n"
        "  link \"docs\", selected, highlighted, 4 of 4\n"));
    argand_scene_destroy(scene);
}

/* The buttons of a message. */
static void message_buttons(void)
{
    const ArgandCellSize size = {34,6};
    ArgandScene *scene = scene_of("{\"op\":\"status-area\",\"id\":\"s\",\"messages\":[{\"id\":1,\"text\":\"Deploy is ready\",\"actions\":["
        "{\"id\":1,\"label\":\"Go\"},{\"id\":2,\"label\":\"Wait\"}]}]}",size);
    CHECK(reads(argand_scene_tree(scene),
        "status \"Deploy is ready\"\n"
        "button \"Go\"\n"
        "button \"Wait\"\n"));
    argand_scene_destroy(scene);
}

int main(void)
{
    order_and_items();
    unseen();
    dialogs();
    names();
    secrets();
    memory();
    scenes();
    open_lists();
    message_buttons();
    puts("reading: all well");
    return 0;
}
