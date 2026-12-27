#include <argand/layout.h>
#include <argand/slider.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"slider consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static ArgandCellSize area = {24,1};

static void publish(ArgandTree *tree)
{
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,area) == ARGAND_RESULT_OK);
}

static ArgandDispatchResult send_text(ArgandTree *tree, ArgandEvent event, const char *text)
{
    ArgandDispatchResult result;
    const ArgandResult r = argand_tree_dispatch(tree,&event,(ArgandByteView){text,text ? strlen(text) : 0},NULL,&result);
    if (r != ARGAND_RESULT_OK) fprintf(stderr,"dispatch of event kind %d gave %d\n",(int)event.kind,(int)r);
    CHECK(r == ARGAND_RESULT_OK);
    publish(tree);
    return result;
}

static void send(ArgandTree *tree, ArgandEvent event) { send_text(tree,event,NULL); }

static ArgandEvent pointer_of(ArgandPointerId id, ArgandEventKind kind, int32_t x, int32_t y)
{
    const uint32_t pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY;
    const uint32_t button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY;
    return (ArgandEvent){.kind=kind,.data.pointer={.id=id,.position={x,y},.button=button,.pressed=pressed,
                                                   .has_position=true}};
}

static ArgandEvent pointer(ArgandEventKind kind, int32_t x, int32_t y) { return pointer_of(1,kind,x,y); }

static void key(ArgandTree *tree, uint32_t k)
{
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=k,.state=ARGAND_KEY_PRESS}});
}

/* A character typed as a person types it: the key, then its text unless the key was consumed. */
static void type(ArgandTree *tree, const char *characters)
{
    for (const char *c = characters; *c; ++c) {
        const char text[2] = {*c,0};
        send_text(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=(uint32_t)(unsigned char)*c,.state=ARGAND_KEY_PRESS}},text);
    }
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

static bool text_at(const ArgandTree *tree, int32_t x, int32_t y, const char *want)
{
    for (size_t i = 0; want[i]; ++i) {
        const char one[2] = {want[i],0};
        if (!glyph(tree,x + (int32_t)i,y,one)) return false;
    }
    return true;
}

static bool focused(const ArgandTree *tree, ArgandNodeId node)
{
    const ArgandNodeId focus = argand_tree_focus(tree);
    return focus.tree == node.tree && focus.slot == node.slot && focus.generation == node.generation;
}

static ArgandSliderState state(const ArgandTree *tree, ArgandNodeId slider)
{
    ArgandSliderState s;
    CHECK(argand_slider_get(tree,slider,&s) == ARGAND_RESULT_OK);
    return s;
}

/* The changes since the last call: how many, and the last of them. */
static size_t changes(ArgandTree *tree, ArgandSliderChange *last)
{
    ArgandIntentView intent;
    size_t count = 0;
    while (argand_tree_peek_intent(tree,&intent)) {
        if (intent.kind == ARGAND_INTENT_SLIDER) {
            CHECK(argand_slider_change_decode(intent,last) == ARGAND_RESULT_OK);
            ++count;
        }
        argand_tree_pop_intent(tree);
    }
    return count;
}

static ArgandTree *with_slider(const ArgandAllocator *allocator, const ArgandSliderOptions *options, ArgandNodeId *slider)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(tree,(ArgandNodeId){0},interactive,options,slider) == ARGAND_RESULT_OK);
    publish(tree);
    return tree;
}

static void drawing_keys_and_typing(void)
{
    /* 0 to 10 in steps of 1, at 3: a 21-cell track, then the value after a space. */
    const ArgandSliderOptions options = {.maximum=10,.step=1,.value=3,.show_value=true};
    ArgandNodeId slider;
    area = (ArgandCellSize){24,1};
    ArgandTree *tree = with_slider(NULL,&options,&slider);
    CHECK(glyph(tree,0,0,"\xe2\x94\x81") && glyph(tree,5,0,"\xe2\x94\x81") && glyph(tree,6,0,"\xe2\x97\x8f"));
    CHECK(glyph(tree,7,0,"\xe2\x94\x80") && glyph(tree,20,0,"\xe2\x94\x80") && glyph(tree,21,0," ") && glyph(tree,22,0,"3"));

    ArgandSliderChange change;
    CHECK(argand_tree_set_focus(tree,slider) == ARGAND_RESULT_OK);
    publish(tree);
    key(tree,ARGAND_KEY_RIGHT);
    CHECK(changes(tree,&change) == 1 && change.value == 4 && change.thumb == 0 && change.done);
    CHECK(state(tree,slider).value == 4 && glyph(tree,8,0,"\xe2\x97\x8f") && glyph(tree,22,0,"4"));
    key(tree,ARGAND_KEY_UP);
    key(tree,ARGAND_KEY_DOWN);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(changes(tree,&change) == 3 && state(tree,slider).value == 3);
    key(tree,ARGAND_KEY_END);
    CHECK(changes(tree,&change) == 1 && change.value == 10 && text_at(tree,22,0,"10"));
    key(tree,ARGAND_KEY_END);
    CHECK(changes(tree,&change) == 0);
    key(tree,ARGAND_KEY_PAGE_DOWN);
    CHECK(changes(tree,&change) == 1 && change.value == 9);
    key(tree,ARGAND_KEY_HOME);
    key(tree,ARGAND_KEY_PAGE_UP);
    CHECK(changes(tree,&change) == 2 && change.value == 1);
    key(tree,' ');
    key(tree,'x');
    CHECK(changes(tree,&change) == 0 && !state(tree,slider).typing);

    /* A number typed after the track, taken on the step; one that does not read, and Escape, drop it. */
    type(tree,"7.6");
    CHECK(state(tree,slider).typing && text_at(tree,21,0,"7.6") && changes(tree,&change) == 0);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(changes(tree,&change) == 1 && change.value == 8 && change.done && !state(tree,slider).typing);
    type(tree,"12");
    key(tree,ARGAND_KEY_BACKSPACE);
    key(tree,ARGAND_KEY_LEFT);
    CHECK(state(tree,slider).typing);
    key(tree,ARGAND_KEY_ENTER);
    CHECK(changes(tree,&change) == 1 && change.value == 1);
    type(tree,"25");
    key(tree,ARGAND_KEY_ENTER);
    CHECK(changes(tree,&change) == 1 && change.value == 10);
    type(tree,"1e");
    key(tree,ARGAND_KEY_ENTER);
    type(tree,"3");
    key(tree,ARGAND_KEY_ESCAPE);
    type(tree,"5");
    key(tree,ARGAND_KEY_BACKSPACE);
    CHECK(changes(tree,&change) == 0 && !state(tree,slider).typing && state(tree,slider).value == 10);
    type(tree,"10");
    key(tree,ARGAND_KEY_ENTER);
    CHECK(changes(tree,&change) == 0);
    type(tree,"0123456789012345678901234567890123456789");
    CHECK(glyph(tree,0,0,"6") && glyph(tree,23,0,"9"));
    CHECK(argand_tree_set_focus(tree,(ArgandNodeId){0}) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(!state(tree,slider).typing && glyph(tree,22,0,"1"));
    argand_tree_destroy(tree);

    /* Without the value shown, typing is drawn over the track's end. */
    const ArgandSliderOptions bare = {.maximum=10,.step=1,.value=3};
    tree = with_slider(NULL,&bare,&slider);
    CHECK(glyph(tree,23,0,"\xe2\x94\x80"));
    CHECK(argand_tree_set_focus(tree,slider) == ARGAND_RESULT_OK);
    publish(tree);
    type(tree,"5");
    CHECK(glyph(tree,23,0,"5"));
    argand_tree_destroy(tree);
}

static void dragging(void)
{
    const ArgandSliderOptions options = {.maximum=10,.step=1,.value=3,.show_value=true};
    ArgandNodeId slider;
    area = (ArgandCellSize){24,1};
    ArgandTree *tree = with_slider(NULL,&options,&slider);
    ArgandSliderChange change;
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,10,0));
    CHECK(changes(tree,&change) == 1 && change.value == 5 && !change.done);
    CHECK(state(tree,slider).dragged == 1 && focused(tree,slider));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,20,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,40,0));
    CHECK(changes(tree,&change) == 1 && change.value == 10 && !change.done);
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,-5,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,0,0));
    CHECK(changes(tree,&change) == 2 && change.value == 0 && change.done && state(tree,slider).dragged == 0);
    /* A press on the value's text, or with another button, is not on the track. */
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,22,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,22,0));
    ArgandEvent other = pointer(ARGAND_EVENT_POINTER_DOWN,4,0);
    other.data.pointer.button = other.data.pointer.pressed = ARGAND_BUTTON_SECONDARY;
    send(tree,other);
    other.kind = ARGAND_EVENT_POINTER_UP;
    other.data.pointer.pressed = 0;
    send(tree,other);
    CHECK(changes(tree,&change) == 0 && state(tree,slider).dragged == 0);
    /* A press that does not move the thumb is told only when it ends. */
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,0,0));
    CHECK(changes(tree,&change) == 0);
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,0,0));
    CHECK(changes(tree,&change) == 1 && change.value == 0 && change.done);
    /* The system taking the pointer away ends the drag where it is. */
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,4,0));
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=1,.reason=ARGAND_CANCEL_HOST}});
    CHECK(changes(tree,&change) == 2 && change.value == 2 && change.done && state(tree,slider).dragged == 0);
    send(tree,(ArgandEvent){.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=1,.reason=ARGAND_CANCEL_HOST}});
    CHECK(changes(tree,&change) == 0);
    /* Configure ends a drag without a word. */
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,8,0));
    CHECK(changes(tree,&change) == 1);
    CHECK(argand_slider_configure(tree,slider,&options) == ARGAND_RESULT_OK);
    publish(tree);
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,8,0));
    CHECK(changes(tree,&change) == 0 && state(tree,slider).value == 3 && state(tree,slider).dragged == 0);
    argand_tree_destroy(tree);
}

static void ranges(void)
{
    /* 0 to 100 with no step, 20 to 80, across 21 cells: the thumbs at cells 4 and 16. */
    const ArgandSliderOptions options = {.maximum=100,.value=20,.high=80,.range=true,.show_value=true};
    ArgandNodeId a, b;
    area = (ArgandCellSize){30,2};
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandNodeId column;
    const ArgandBoxLayout rows = {.kind=ARGAND_BOX_LAYOUT_COLUMN,
                                  .fallback={.columns={.min=30,.max=30,.bounded=true},.rows={.min=1,.max=1,.bounded=true}}};
    CHECK(argand_box_layout_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&rows,&column) == ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(tree,column,interactive,&options,&a) == ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(tree,column,interactive,&options,&b) == ARGAND_RESULT_OK);
    publish(tree);
    /* "20..80" takes 3 + 2 + 3 cells after a space; the track has the rest. */
    CHECK(glyph(tree,4,0,"\xe2\x97\x8f") && glyph(tree,16,0,"\xe2\x97\x8f") && glyph(tree,3,0,"\xe2\x94\x80"));
    CHECK(glyph(tree,10,0,"\xe2\x94\x81") && text_at(tree,22,0,"20..80"));

    ArgandSliderChange change;
    /* Each pointer drags the thumb it pressed, so two move both thumbs of a range at once. */
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_DOWN,14,0));
    send(tree,pointer_of(3,ARGAND_EVENT_POINTER_DOWN,6,0));
    CHECK(state(tree,a).dragged == 3 && state(tree,a).value == 30 && state(tree,a).high == 70);
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_MOVE,18,0));
    send(tree,pointer_of(3,ARGAND_EVENT_POINTER_MOVE,20,0));
    CHECK(state(tree,a).value == 90 && state(tree,a).high == 90);
    changes(tree,&change);
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_UP,18,0));
    CHECK(changes(tree,&change) == 1 && change.thumb == 1 && change.done && change.value == 90 && change.high == 90);
    send(tree,pointer_of(3,ARGAND_EVENT_POINTER_UP,2,0));
    CHECK(state(tree,a).value == 10 && state(tree,a).dragged == 0);
    /* A press takes the focus, and a node that loses the focus loses its pointers (the component protocol's rule), so
     * the press on b ends a's drag, and its end is told. When the input phase lets two sliders move at once, this
     * test changes with it. */
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_DOWN,14,0));
    changes(tree,&change);
    send(tree,pointer_of(2,ARGAND_EVENT_POINTER_DOWN,3,1));
    /* b's change is staged in the press; a's end follows when the focus moves. */
    CHECK(changes(tree,&change) == 2 && change.thumb == 1 && change.done && change.high == 70 && state(tree,b).value == 15);
    CHECK(state(tree,a).dragged == 0 && state(tree,a).high == 70 && state(tree,b).dragged == 1);
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_MOVE,18,0));
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_UP,18,0));
    send(tree,pointer_of(2,ARGAND_EVENT_POINTER_UP,3,1));
    CHECK(state(tree,a).high == 70 && state(tree,b).dragged == 0);
    /* A second pointer on a thumb already held changes nothing. */
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_DOWN,2,0));
    send(tree,pointer_of(2,ARGAND_EVENT_POINTER_DOWN,1,0));
    send(tree,pointer_of(2,ARGAND_EVENT_POINTER_MOVE,10,0));
    CHECK(state(tree,a).value == 10);
    send(tree,pointer_of(2,ARGAND_EVENT_POINTER_UP,10,0));
    send(tree,pointer_of(1,ARGAND_EVENT_POINTER_UP,2,0));

    /* Two thumbs in one place: the drag takes the one on the side it goes. */
    CHECK(argand_slider_set(tree,a,50,50) == ARGAND_RESULT_OK);
    publish(tree);
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,10,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,10,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,14,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,14,0));
    CHECK(state(tree,a).value == 50 && state(tree,a).high == 70 && state(tree,a).thumb == 1);
    CHECK(argand_slider_set(tree,a,50,50) == ARGAND_RESULT_OK);
    publish(tree);
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,10,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_MOVE,6,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,6,0));
    CHECK(state(tree,a).value == 30 && state(tree,a).high == 50 && state(tree,a).thumb == 0);

    /* Space changes the thumb the keys move; with no step a key moves a hundredth, a page a tenth. */
    CHECK(argand_tree_set_focus(tree,a) == ARGAND_RESULT_OK);
    publish(tree);
    changes(tree,&change);
    key(tree,ARGAND_KEY_RIGHT);
    key(tree,' ');
    key(tree,ARGAND_KEY_PAGE_UP);
    CHECK(changes(tree,&change) == 2 && change.thumb == 1 && change.value == 31 && change.high == 60);
    key(tree,ARGAND_KEY_HOME);
    CHECK(changes(tree,&change) == 1 && change.high == 31);
    key(tree,' ');
    key(tree,ARGAND_KEY_END);
    CHECK(changes(tree,&change) == 0 && state(tree,a).value == 31 && state(tree,a).thumb == 0);
    key(tree,ARGAND_KEY_HOME);
    CHECK(changes(tree,&change) == 1 && change.value == 0 && change.high == 31 && change.thumb == 0);
    argand_tree_destroy(tree);
}

static ArgandNodeId column_of(ArgandTree *tree, const ArgandSliderOptions *options, ArgandNodeId *b)
{
    ArgandNodeId column, a;
    const ArgandBoxLayout rows = {.kind=ARGAND_BOX_LAYOUT_COLUMN,
                                  .fallback={.columns={.min=21,.max=21,.bounded=true},.rows={.min=1,.max=1,.bounded=true}}};
    CHECK(argand_box_layout_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&rows,&column) == ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(tree,column,interactive,options,&a) == ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(tree,column,interactive,options,b) == ARGAND_RESULT_OK);
    return a;
}

static void tab(ArgandTree *tree, uint32_t modifiers)
{
    const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_TAB,.modifiers=modifiers,.state=ARGAND_KEY_PRESS}};
    const ArgandDispatchPolicy policy = {.traverse_focus=true};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&event,(ArgandByteView){0},&policy,&result) == ARGAND_RESULT_OK);
    publish(tree);
}

/* Tab takes a typed number and moves the focus on; a number that does not read, and a loss of focus, drop it. */
static void tab_takes_the_number(void)
{
    const ArgandSliderOptions options = {.maximum=10,.step=1,.value=3};
    ArgandTree *tree;
    ArgandNodeId b;
    area = (ArgandCellSize){21,2};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandNodeId a = column_of(tree,&options,&b);
    publish(tree);
    CHECK(argand_tree_set_focus(tree,a) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandSliderChange change;
    type(tree,"7");
    tab(tree,0);
    CHECK(changes(tree,&change) == 1 && change.value == 7 && change.done);
    CHECK(focused(tree,b) && !state(tree,a).typing && state(tree,a).value == 7);
    tab(tree,ARGAND_MOD_SHIFT);
    CHECK(focused(tree,a));
    type(tree,"1e");
    tab(tree,0);
    CHECK(changes(tree,&change) == 0 && focused(tree,b) && !state(tree,a).typing);
    CHECK(argand_tree_set_focus(tree,a) == ARGAND_RESULT_OK);
    publish(tree);
    type(tree,"2");
    CHECK(argand_tree_set_focus(tree,b) == ARGAND_RESULT_OK);
    publish(tree);
    CHECK(changes(tree,&change) == 0 && !state(tree,a).typing && state(tree,a).value == 7);
    argand_tree_destroy(tree);
}

static void vertical_and_ascii(void)
{
    /* 0 to 4 upward over 5 rows, the value on the sixth. */
    const ArgandSliderOptions options = {.maximum=4,.step=1,.value=2,.vertical=true,.show_value=true};
    ArgandNodeId slider;
    area = (ArgandCellSize){3,6};
    ArgandTree *tree = with_slider(NULL,&options,&slider);
    CHECK(glyph(tree,0,0,"\xe2\x94\x82") && glyph(tree,0,1,"\xe2\x94\x82") && glyph(tree,0,2,"\xe2\x97\x8f"));
    CHECK(glyph(tree,0,3,"\xe2\x94\x83") && glyph(tree,0,4,"\xe2\x94\x83") && glyph(tree,0,5,"2"));
    ArgandSliderChange change;
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,0,0));
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,0,0));
    CHECK(changes(tree,&change) == 2 && change.value == 4 && glyph(tree,0,0,"\xe2\x97\x8f"));
    CHECK(argand_tree_set_focus(tree,slider) == ARGAND_RESULT_OK);
    publish(tree);
    type(tree,"1");
    CHECK(glyph(tree,0,5,"1"));
    key(tree,ARGAND_KEY_ENTER);
    CHECK(changes(tree,&change) == 1 && change.value == 1 && glyph(tree,0,3,"\xe2\x97\x8f"));
    argand_tree_destroy(tree);

    const ArgandSliderOptions plain = {.minimum=-1,.maximum=1,.step=0.25,.value=-0.5,.ascii=true,.show_value=true};
    area = (ArgandCellSize){20,1};
    tree = with_slider(NULL,&plain,&slider);
    /* "-0.50" after the track: two decimals for the step, and the room "-1.00" needs. */
    CHECK(glyph(tree,0,0,"=") && glyph(tree,3,0,"O") && glyph(tree,4,0,"-") && text_at(tree,15,0,"-0.50"));
    const ArgandSliderOptions upright = {.maximum=4,.step=1,.value=2,.vertical=true,.ascii=true};
    CHECK(argand_slider_configure(tree,slider,&upright) == ARGAND_RESULT_OK);
    area = (ArgandCellSize){1,5};
    publish(tree);
    CHECK(glyph(tree,0,0,"|") && glyph(tree,0,2,"O") && glyph(tree,0,4,"#"));
    argand_tree_destroy(tree);

    /* As many decimals as the step needs. */
    const ArgandSliderOptions fine = {.maximum=1e-6,.step=1e-7,.value=3e-7,.show_value=true};
    area = (ArgandCellSize){30,1};
    tree = with_slider(NULL,&fine,&slider);
    CHECK(text_at(tree,21,0,"0.0000003"));
    argand_tree_destroy(tree);

    /* Numbers too large for decimals are written as JSON writes them. */
    const ArgandSliderOptions large = {.maximum=1e20,.value=1e20,.show_value=true};
    area = (ArgandCellSize){40,1};
    tree = with_slider(NULL,&large,&slider);
    CHECK(text_at(tree,19,0,"100000000000000000000"));
    argand_tree_destroy(tree);
}

static void refusals(void)
{
    ArgandTree *tree;
    ArgandNodeId slider = {0}, held;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const double nan = NAN, inf = INFINITY;
    const ArgandSliderOptions bad[] = {
        {.minimum=nan},{.maximum=inf},{.minimum=-1e308,.maximum=1e308},{.minimum=2,.maximum=1},{.minimum=1,.maximum=1},
        {.step=-1},{.page=-1},{.step=inf},{.value=2},{.value=-1},{.value=nan},
        {.range=true,.value=0.5,.high=0.25},{.range=true,.high=2},{.range=true,.high=nan},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        CHECK(argand_slider_mount(tree,(ArgandNodeId){0},interactive,&bad[i],&slider) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_mount(tree,(ArgandNodeId){0},interactive,NULL,&slider) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandControlStyle invalid = argand_control_style_default();
    invalid.custom_marks = true;
    invalid.marks.button_open.length = ARGAND_MARK_BYTES + 1;
    const ArgandSliderOptions styled = {.style=&invalid};
    CHECK(argand_slider_mount(tree,(ArgandNodeId){0},interactive,&styled,&slider) == ARGAND_RESULT_INVALID_ARGUMENT);

    /* Zero limits are 0 to 1; a value between steps is taken to the nearest. */
    const ArgandSliderOptions snapped = {.step=0.25,.value=0.3};
    CHECK(argand_slider_mount(tree,(ArgandNodeId){0},interactive,&snapped,&slider) == ARGAND_RESULT_OK);
    CHECK(state(tree,slider).value == 0.25 && state(tree,slider).high == 0.25);
    const ArgandSliderOptions uneven = {.maximum=1,.step=0.3,.value=1};
    CHECK(argand_slider_configure(tree,slider,&uneven) == ARGAND_RESULT_OK);
    CHECK(fabs(state(tree,slider).value - 0.9) < 1e-12);
    CHECK(argand_slider_configure(tree,slider,&bad[0]) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(fabs(state(tree,slider).value - 0.9) < 1e-12);
    CHECK(argand_slider_set(tree,slider,0.31,0) == ARGAND_RESULT_OK && fabs(state(tree,slider).value - 0.3) < 1e-12);
    CHECK(argand_slider_set(tree,slider,nan,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_set(tree,slider,2,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_set(tree,slider,-1,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandSliderOptions range = {.maximum=10,.value=2,.high=8,.range=true};
    CHECK(argand_slider_configure(tree,slider,&range) == ARGAND_RESULT_OK);
    CHECK(argand_slider_set(tree,slider,5,4) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_set(tree,slider,5,11) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_set(tree,slider,5,inf) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_set(tree,slider,4,6) == ARGAND_RESULT_OK && state(tree,slider).high == 6);

    /* Other nodes, other kinds and missing arguments. */
    ArgandSliderState s;
    ArgandTree *other;
    ArgandNodeId box;
    const ArgandBoxLayout layout = {0};
    CHECK(argand_tree_create(NULL,&other) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(other,(ArgandNodeId){0},interactive,&layout,&box) == ARGAND_RESULT_OK);
    CHECK(argand_slider_get(other,box,&s) != ARGAND_RESULT_OK && argand_slider_set(other,box,0,0) != ARGAND_RESULT_OK);
    argand_tree_destroy(other);
    CHECK(argand_slider_get(tree,slider,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_get(NULL,slider,&s) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_set(NULL,slider,0,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_configure(NULL,slider,&range) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_get(tree,(ArgandNodeId){0},&s) != ARGAND_RESULT_OK);
    CHECK(argand_slider_set(tree,(ArgandNodeId){0},0,0) != ARGAND_RESULT_OK);
    CHECK(argand_slider_configure(tree,(ArgandNodeId){0},&range) != ARGAND_RESULT_OK);
    CHECK(argand_slider_mount(NULL,(ArgandNodeId){0},interactive,&range,&held) != ARGAND_RESULT_OK);

    unsigned char payload[21] = {0};
    ArgandSliderChange change;
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER,.payload={(const char *)payload,21}},&change) == ARGAND_RESULT_OK);
    CHECK(change.value == 0 && change.high == 0 && change.thumb == 0 && !change.done);
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER,.payload={(const char *)payload,21}},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER + 1,.payload={(const char *)payload,21}},&change) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER,.payload={(const char *)payload,20}},&change) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER,.payload={NULL,21}},&change) == ARGAND_RESULT_INVALID_ARGUMENT);
    payload[16] = 2;
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER,.payload={(const char *)payload,21}},&change) == ARGAND_RESULT_INVALID_ARGUMENT);
    payload[16] = 0;
    payload[20] = 2;
    CHECK(argand_slider_change_decode((ArgandIntentView){.kind=ARGAND_INTENT_SLIDER,.payload={(const char *)payload,21}},&change) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

static void release(void *left, void *address, size_t count, size_t alignment)
{
    (void)left; (void)count; (void)alignment;
    free(address);
}

static void *maybe(void *refuse, size_t count, size_t alignment)
{
    (void)alignment;
    return *(bool *)refuse ? NULL : malloc(count);
}

/* A change whose intent cannot be staged leaves the slider as it was. */
static void refused_change(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=maybe,.release=release};
    const ArgandSliderOptions options = {.maximum=10,.step=1,.value=3};
    ArgandNodeId slider;
    area = (ArgandCellSize){21,1};
    ArgandTree *tree = with_slider(&allocator,&options,&slider);
    CHECK(argand_tree_set_focus(tree,slider) == ARGAND_RESULT_OK);
    publish(tree);
    ArgandDispatchResult result;
    /* The first character of a number that has no room cannot start it. */
    const ArgandEvent one = {.kind=ARGAND_EVENT_KEY,.data.key={.key='1',.state=ARGAND_KEY_PRESS}};
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&one,(ArgandByteView){"1",1},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(!state(tree,slider).typing);
    const ArgandEvent end = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_END,.state=ARGAND_KEY_PRESS}};
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&end,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,slider).value == 3);
    /* In a drag the tree already holds, a move that cannot be told changes nothing. */
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,4,0));
    CHECK(state(tree,slider).value == 2 && state(tree,slider).dragged == 1);
    const ArgandEvent move = pointer(ARGAND_EVENT_POINTER_MOVE,16,0);
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&move,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,slider).value == 2 && state(tree,slider).dragged == 1);
    send(tree,pointer(ARGAND_EVENT_POINTER_UP,16,0));
    CHECK(state(tree,slider).value == 8 && state(tree,slider).dragged == 0);
    /* A cancel cannot be refused: the drag ends even when its end cannot be told. */
    ArgandSliderChange change;
    send(tree,pointer(ARGAND_EVENT_POINTER_DOWN,4,0));
    changes(tree,&change);
    const ArgandEvent cancel = {.kind=ARGAND_EVENT_POINTER_CANCEL,.data.pointer_cancel={.id=1,.reason=ARGAND_CANCEL_HOST}};
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&cancel,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK);
    refuse = false;
    CHECK(state(tree,slider).dragged == 0 && changes(tree,&change) == 0 && state(tree,slider).value == 2);
    type(tree,"5");
    const ArgandEvent enter = {.kind=ARGAND_EVENT_KEY,.data.key={.key=ARGAND_KEY_ENTER,.state=ARGAND_KEY_PRESS}};
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&enter,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,slider).typing && state(tree,slider).value == 2);
    /* A number that cannot grow stays as it was. */
    type(tree,"000000000000000");
    refuse = true;
    const ArgandEvent seven = {.kind=ARGAND_EVENT_KEY,.data.key={.key='7',.state=ARGAND_KEY_PRESS}};
    CHECK(argand_tree_dispatch(tree,&seven,(ArgandByteView){"7",1},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    CHECK(state(tree,slider).typing && glyph(tree,20,0,"0"));
    /* The room stays after Escape, so the next number needs none. */
    key(tree,ARGAND_KEY_ESCAPE);
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&seven,(ArgandByteView){"7",1},NULL,&result) == ARGAND_RESULT_OK);
    refuse = false;
    CHECK(state(tree,slider).typing);
    argand_tree_destroy(tree);
}

/* Fails the allocation numbered `left` and none after. */
static void *allocate(void *left, size_t count, size_t alignment)
{
    (void)alignment;
    long *n = left;
    return (*n)-- == 0 ? NULL : malloc(count);
}

static void refused_allocations(void)
{
    const ArgandSliderOptions options = {.maximum=10,.step=1,.value=3};
    for (long fail = 0;; ++fail) {
        long left = -1;
        const ArgandAllocator allocator = {.context=&left,.allocate=allocate,.release=release};
        ArgandTree *tree;
        ArgandNodeId slider;
        CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
        left = fail;
        const ArgandResult r = argand_slider_mount(tree,(ArgandNodeId){0},interactive,&options,&slider);
        left = -1;
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){21,1}) == ARGAND_RESULT_OK);
        CHECK(glyph(tree,6,0,r == ARGAND_RESULT_OK ? "\xe2\x97\x8f" : " "));
        argand_tree_destroy(tree);
        if (r == ARGAND_RESULT_OK) break;
        CHECK(fail < 10000);
    }
}

int main(void)
{
    drawing_keys_and_typing();
    dragging();
    ranges();
    tab_takes_the_number();
    vertical_and_ascii();
    refusals();
    refused_change();
    refused_allocations();
    puts("slider: ok");
    return EXIT_SUCCESS;
}
