#include <argand/controls.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"controls consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandNodeId root = {0};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};

static ArgandByteView bytes(const char *s) { return (ArgandByteView){s,strlen(s)}; }

static bool same(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static ArgandDispatchResult input(ArgandTree *tree, ArgandEvent event, ArgandByteView text)
{
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&event,text,NULL,&result) == ARGAND_RESULT_OK);
    return result;
}

static ArgandDispatchResult key(ArgandTree *tree, uint32_t identity, ArgandKeyState state)
{
    return input(tree,(ArgandEvent){.kind=ARGAND_EVENT_KEY,.data.key={.key=identity,.modifiers=0,.state=state}},(ArgandByteView){0});
}

static void pointer(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y)
{
    const ArgandPointerInput p = {.id=4,.position={x,y},.has_position=true,
        .button=kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
        .pressed=kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY};
    (void)input(tree,(ArgandEvent){.kind=kind,.data.pointer=p},(ArgandByteView){0});
}

static void click(ArgandTree *tree, int32_t x, int32_t y)
{
    pointer(tree,ARGAND_EVENT_POINTER_DOWN,x,y);
    pointer(tree,ARGAND_EVENT_POINTER_UP,x,y);
}

static void intent(ArgandTree *tree, ArgandNodeId source, ArgandControlEventKind kind, uint64_t value)
{
    ArgandIntentView view;
    ArgandControlEvent event;
    CHECK(argand_tree_peek_intent(tree,&view) && same(view.source,source));
    CHECK(argand_control_event_decode(view,&event) == ARGAND_RESULT_OK);
    CHECK(event.kind == kind && event.value == value);
    argand_tree_pop_intent(tree);
}

static void no_intent(ArgandTree *tree)
{
    ArgandIntentView view;
    CHECK(!argand_tree_peek_intent(tree,&view));
}

static ArgandCellView cell(ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static void glyph(ArgandTree *tree, int32_t x, int32_t y, const char *expected)
{
    const ArgandByteView actual = cell(tree,x,y).glyph;
    const size_t count = strlen(expected);
    if (actual.count != count || (count && memcmp(actual.data,expected,count))) {
        fprintf(stderr,"cell (%d,%d): expected '%s', got '%.*s'\n",
                x,y,expected,(int)actual.count,actual.data ? actual.data : "");
        exit(EXIT_FAILURE);
    }
}

static void press_controls(void)
{
    ArgandTree *tree;
    ArgandNodeId box, button, item, checkbox, rule;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.fallback={.grow_columns=true}};
    CHECK(argand_box_layout_mount(tree,root,display,&column,&box) == ARGAND_RESULT_OK);
    char label[] = "Build";
    CHECK(argand_button_mount(tree,box,interactive,bytes(label),NULL,&button) == ARGAND_RESULT_OK);
    label[0] = 'x';
    CHECK(argand_item_mount(tree,box,interactive,bytes("Notes"),NULL,false,&item) == ARGAND_RESULT_OK);
    CHECK(argand_checkbox_mount(tree,box,interactive,bytes("Archive"),NULL,false,&checkbox) == ARGAND_RESULT_OK);
    const ArgandRuleOptions rule_options = {.ascii=true,.color=argand_control_style_default().normal};
    CHECK(argand_rule_mount(tree,box,display,rule_options,&rule) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){14,4}) == ARGAND_RESULT_OK);
    glyph(tree,1,0,"B");
    glyph(tree,3,3,"-");
    CHECK(argand_tree_set_focus(tree,button) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){14,4}) == ARGAND_RESULT_OK);
    CHECK(cell(tree,0,0).style.background.red == argand_control_style_default().focused.background.red);
    CHECK(key(tree,ARGAND_KEY_ENTER,ARGAND_KEY_PRESS).consumed);
    intent(tree,button,ARGAND_CONTROL_ACTIVATED,0);
    CHECK(!key(tree,ARGAND_KEY_ENTER,ARGAND_KEY_REPEAT).consumed);
    const ArgandEvent space = {.kind=ARGAND_EVENT_KEY,.data.key={.key=' ',.modifiers=0,.state=ARGAND_KEY_PRESS}};
    const ArgandDispatchResult space_result = input(tree,space,bytes(" "));
    CHECK(space_result.consumed && !space_result.text_delivered);
    intent(tree,button,ARGAND_CONTROL_ACTIVATED,0);

    bool value = false;
    pointer(tree,ARGAND_EVENT_POINTER_DOWN,2,0);
    CHECK(argand_button_pressed(tree,button,&value) == ARGAND_RESULT_OK && value);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,2,1);
    CHECK(argand_button_pressed(tree,button,&value) == ARGAND_RESULT_OK && !value);
    pointer(tree,ARGAND_EVENT_POINTER_UP,2,1);
    no_intent(tree);
    click(tree,2,0);
    intent(tree,button,ARGAND_CONTROL_ACTIVATED,0);
    pointer(tree,ARGAND_EVENT_POINTER_DOWN,2,0);
    CHECK(argand_tree_set_focus(tree,item) == ARGAND_RESULT_OK);
    CHECK(argand_button_pressed(tree,button,&value) == ARGAND_RESULT_OK && !value);
    pointer(tree,ARGAND_EVENT_POINTER_UP,2,0);
    no_intent(tree);

    CHECK(key(tree,' ',ARGAND_KEY_PRESS).consumed);
    intent(tree,item,ARGAND_CONTROL_ITEM_CHANGED,1);
    CHECK(argand_item_get(tree,item,&value) == ARGAND_RESULT_OK && value);
    CHECK(argand_item_set(tree,item,false) == ARGAND_RESULT_OK);
    no_intent(tree);
    click(tree,1,2);
    CHECK(same(argand_tree_focus(tree),checkbox));
    intent(tree,checkbox,ARGAND_CONTROL_CHECKBOX_CHANGED,1);
    CHECK(argand_checkbox_get(tree,checkbox,&value) == ARGAND_RESULT_OK && value);
    CHECK(key(tree,ARGAND_KEY_ENTER,ARGAND_KEY_PRESS).consumed);
    intent(tree,checkbox,ARGAND_CONTROL_CHECKBOX_CHANGED,0);
    CHECK(argand_checkbox_set(tree,checkbox,true) == ARGAND_RESULT_OK);
    no_intent(tree);
    CHECK(argand_checkbox_get(tree,item,&value) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_remove(tree,checkbox) == ARGAND_RESULT_OK);
    CHECK(argand_checkbox_get(tree,checkbox,&value) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    puts("button, item, checkbox: focus, capture, cancellation, change, activation, silent setters");
}

static void choice_controls(void)
{
    char first[] = "Alpha";
    const ArgandChoiceEntry entries[] = {{.label={first,5},.disabled=false},{.label={"Hold",4},.disabled=true},
        {.label={"Add",3},.disabled=false},{.label={"Write",5},.disabled=false}};
    for (ArgandChoiceKind kind = ARGAND_CHOICE_LIST; kind <= ARGAND_CHOICE_SELECT; ++kind) {
        ArgandTree *tree;
        ArgandNodeId choice;
        ArgandChoiceState state;
        const ArgandChoiceOptions options = {.kind=kind,.entries=entries,.count=4,.selected=0,.visible_rows=2,.style=NULL};
        CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
        first[0] = 'A';
        CHECK(argand_choice_mount(tree,root,interactive,&options,&choice) == ARGAND_RESULT_OK);
        first[0] = 'x';
        CHECK(argand_tree_publish(tree,(ArgandCellSize){12,3}) == ARGAND_RESULT_OK);
        glyph(tree,kind == ARGAND_CHOICE_SELECT ? 2 : 4,0,"A");
        CHECK(argand_tree_set_focus(tree,choice) == ARGAND_RESULT_OK);
        CHECK(key(tree,ARGAND_KEY_DOWN,ARGAND_KEY_PRESS).consumed);
        intent(tree,choice,ARGAND_CONTROL_CHOICE_CHANGED,2);
        CHECK(argand_choice_get(tree,choice,&state) == ARGAND_RESULT_OK && state.selected == 2 && !state.expanded);
        CHECK(argand_choice_set(tree,choice,1) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_choice_set(tree,choice,7) == ARGAND_RESULT_OUT_OF_RANGE);

        // The old frame still shows indices zero and one. Row one is disabled.
        if (kind != ARGAND_CHOICE_SELECT) {
            click(tree,4,1);
            no_intent(tree);
        } else {
            CHECK(key(tree,ARGAND_KEY_ENTER,ARGAND_KEY_PRESS).consumed);
            CHECK(argand_choice_get(tree,choice,&state) == ARGAND_RESULT_OK && state.expanded);
        }
        CHECK(argand_tree_publish(tree,(ArgandCellSize){12,3}) == ARGAND_RESULT_OK);
        const int32_t row = kind == ARGAND_CHOICE_SELECT ? 2 : 1;
        glyph(tree,4,row,"A");
        click(tree,4,row);
        no_intent(tree);
        CHECK(argand_choice_get(tree,choice,&state) == ARGAND_RESULT_OK && !state.expanded);
        CHECK(key(tree,ARGAND_KEY_END,ARGAND_KEY_PRESS).consumed);
        intent(tree,choice,ARGAND_CONTROL_CHOICE_CHANGED,3);
        CHECK(argand_choice_set(tree,choice,ARGAND_CHOICE_NONE) == ARGAND_RESULT_OK);
        no_intent(tree);
        CHECK(key(tree,ARGAND_KEY_HOME,ARGAND_KEY_PRESS).consumed);
        intent(tree,choice,ARGAND_CONTROL_CHOICE_CHANGED,0);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){12,3}) == ARGAND_RESULT_OK);

        // Replacing the model while a pointer is down cannot activate new rows.
        pointer(tree,ARGAND_EVENT_POINTER_DOWN,4,0);
        const ArgandChoiceEntry replacement[] = {{.label={"New",3},.disabled=false}};
        const ArgandChoiceOptions next = {.kind=kind,.entries=replacement,.count=1,.selected=ARGAND_CHOICE_NONE,.visible_rows=1,.style=NULL};
        CHECK(argand_choice_configure(tree,choice,&next) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){12,3}) == ARGAND_RESULT_OK);
        pointer(tree,ARGAND_EVENT_POINTER_UP,4,0);
        no_intent(tree);
        CHECK(argand_choice_get(tree,choice,&state) == ARGAND_RESULT_OK && state.selected == ARGAND_CHOICE_NONE && !state.expanded);
        if (kind == ARGAND_CHOICE_SELECT) {
            click(tree,1,0);
            CHECK(argand_choice_get(tree,choice,&state) == ARGAND_RESULT_OK && state.expanded);
            CHECK(argand_tree_set_focus(tree,root) == ARGAND_RESULT_OK);
            CHECK(argand_choice_get(tree,choice,&state) == ARGAND_RESULT_OK && !state.expanded);
        }
        argand_tree_destroy(tree);
    }
    puts("list, radio, select: disabled entries, navigation, committed rows, model replacement");
}

static void indicators(void)
{
    ArgandTree *tree;
    ArgandNodeId box, cursor, wait, progress, scrollbar;
    const ArgandControlStyle colors = argand_control_style_default();
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.fallback={.grow_columns=true}};
    const ArgandProgressOptions initial = {.value=3,.maximum=8,.filled=colors.engaged,.remaining=colors.normal,.vertical=false};
    const ArgandScrollBarOptions bar = {.content=40,.viewport=10,.offset=100,.thumb=colors.engaged,.track=colors.normal,.vertical=false};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree,root,display,&column,&box) == ARGAND_RESULT_OK);
    CHECK(argand_cursor_mount(tree,box,display,(ArgandCursorOptions){.style=colors.normal,.phase_us=10,.visible=true},&cursor) == ARGAND_RESULT_OK);
    CHECK(argand_wait_mount(tree,box,display,(ArgandWaitOptions){.style=colors.normal,.phase_us=10,.ascii=true},&wait) == ARGAND_RESULT_OK);
    CHECK(argand_progress_mount(tree,box,display,initial,&progress) == ARGAND_RESULT_OK);
    CHECK(argand_scrollbar_mount(tree,box,interactive,bar,&scrollbar) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 10);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"█");
    glyph(tree,0,1,"|");
    glyph(tree,2,2,"█");
    glyph(tree,3,2," ");
    glyph(tree,5,3,"─");
    glyph(tree,6,3,"█");
    CHECK(argand_tree_tick(tree,10,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"");
    glyph(tree,0,1,"/");
    CHECK(argand_tree_tick(tree,20,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"█");
    glyph(tree,0,1,"|");
    CHECK(argand_wait_set(tree,wait,(ArgandWaitOptions){.style=colors.normal,.phase_us=0,.ascii=false}) == ARGAND_RESULT_OK);
    CHECK(argand_cursor_set(tree,cursor,(ArgandCursorOptions){.style=colors.normal,.phase_us=0,.visible=false}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,UINT64_MAX,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);

    ArgandProgressOptions next = initial, queried_progress;
    next.maximum = 0;
    CHECK(argand_progress_set(tree,progress,next) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_progress_get(tree,progress,&queried_progress) == ARGAND_RESULT_OK && queried_progress.value == 3);
    next.value = next.maximum = UINT32_MAX;
    CHECK(argand_progress_set(tree,progress,next) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,scrollbar) == ARGAND_RESULT_OK);
    CHECK(key(tree,ARGAND_KEY_PAGE_UP,ARGAND_KEY_PRESS).consumed);
    intent(tree,scrollbar,ARGAND_CONTROL_SCROLL_CHANGED,20);
    CHECK(key(tree,ARGAND_KEY_END,ARGAND_KEY_REPEAT).consumed);
    intent(tree,scrollbar,ARGAND_CONTROL_SCROLL_CHANGED,30);
    CHECK(key(tree,ARGAND_KEY_END,ARGAND_KEY_PRESS).consumed);
    no_intent(tree);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,1,"⠋");
    glyph(tree,7,2,"█");
    glyph(tree,7,3,"█");
    glyph(tree,0,3,"━");
    ArgandScrollBarOptions queried;
    CHECK(argand_scrollbar_get(tree,scrollbar,&queried) == ARGAND_RESULT_OK && queried.offset == 30);
    CHECK(argand_scrollbar_set(tree,scrollbar,(ArgandScrollBarOptions){.content=2,.viewport=3,.offset=5,.thumb=bar.thumb,.track=bar.track,.vertical=false}) == ARGAND_RESULT_OK);
    CHECK(argand_scrollbar_get(tree,scrollbar,&queried) == ARGAND_RESULT_OK && queried.offset == 0);
    no_intent(tree);
    argand_tree_destroy(tree);

    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandBoxLayout inset = {.kind=ARGAND_BOX_LAYOUT_ROW,.padding={.left=1}};
    CHECK(argand_box_layout_mount(tree,root,display,&inset,&box) == ARGAND_RESULT_OK);
    CHECK(argand_scrollbar_mount(tree,box,interactive,bar,&scrollbar) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){9,1}) == ARGAND_RESULT_OK);
    pointer(tree,ARGAND_EVENT_POINTER_DOWN,1,0);
    intent(tree,scrollbar,ARGAND_CONTROL_SCROLL_CHANGED,0);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,10,0);
    intent(tree,scrollbar,ARGAND_CONTROL_SCROLL_CHANGED,30);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,INT32_MIN,0);
    intent(tree,scrollbar,ARGAND_CONTROL_SCROLL_CHANGED,0);
    ArgandScrollBarOptions longer = bar;
    longer.content = 50;
    longer.offset = 0;
    CHECK(argand_scrollbar_set(tree,scrollbar,longer) == ARGAND_RESULT_OK);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,10,0);
    no_intent(tree);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){9,1}) == ARGAND_RESULT_OK);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,10,0);
    intent(tree,scrollbar,ARGAND_CONTROL_SCROLL_CHANGED,40);
    pointer(tree,ARGAND_EVENT_POINTER_UP,10,0);
    CHECK(!argand_tree_capture(tree,4).tree);
    argand_tree_destroy(tree);
    puts("cursor, wait, progress, scrollbar: explicit deadlines, reduced motion, ratios, keyboard and drag");
}

static void editor_view(void)
{
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId view, panel;
    CHECK(argand_editor_create(NULL,bytes("ab\nאב\nlast"),NULL,&editor) == ARGAND_RESULT_OK);
    CHECK(argand_editor_set_undo_limit(editor,4) == ARGAND_RESULT_OK);
    ArgandEditorBinding bindings[] = {
        {.chord={.key=ARGAND_KEY_END,.modifiers=0},.action=ARGAND_EDITOR_ACTION_MOVE,.move=ARGAND_TEXT_MOVE_DOCUMENT_END,.slot=0,.extend=false,.repeat=false},
        {.chord={.key='z',.modifiers=ARGAND_MOD_CONTROL},.action=ARGAND_EDITOR_ACTION_UNDO,.move=0,.slot=0,.extend=false,.repeat=false}
    };
    const ArgandEditorKeyMap keys = {.bindings=bindings,.count=2,.registers=NULL};
    const ArgandEditorViewOptions options = {.editor=editor,.keys=&keys,.wrap=ARGAND_WRAP_NONE,
        .follow_caret=true,.show_caret=true,.submit_on_enter=true};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandPanelOptions frame = {.framed=true,.ascii=true,.border=argand_control_style_default().normal};
    CHECK(argand_panel_mount(tree,root,display,&frame,&panel) == ARGAND_RESULT_OK);
    CHECK(argand_editor_view_mount(tree,panel,interactive,&options,&view) == ARGAND_RESULT_OK);
    bindings[0].chord.key = ARGAND_KEY_HOME;
    ArgandCellSize offset;
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_WRONG_PHASE);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"+");
    glyph(tree,1,1,"a");
    glyph(tree,3,2,"ב");
    CHECK(argand_tree_set_focus(tree,view) == ARGAND_RESULT_OK);
    CHECK(key(tree,ARGAND_KEY_END,ARGAND_KEY_PRESS).consumed);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && offset.rows == 1 && offset.columns == 1);

    const ArgandEvent printable = {.kind=ARGAND_EVENT_KEY,.data.key={.key=0xe9,.modifiers=0,.state=ARGAND_KEY_PRESS}};
    CHECK(input(tree,printable,bytes("é")).text_delivered);
    intent(tree,view,ARGAND_CONTROL_EDITOR_CHANGED,0);
    CHECK(argand_editor_text(editor) && argand_text_bytes(argand_editor_text(editor)).count == strlen("ab\nאב\nlasté"));
    const ArgandEditorSelection prior = argand_editor_selection(editor);
    click(tree,1,1);
    CHECK(argand_editor_selection(editor).active.offset == prior.active.offset);
    CHECK(!argand_tree_capture(tree,4).tree);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,5}) == ARGAND_RESULT_OK);
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && !offset.rows && !offset.columns);
    click(tree,6,2);
    CHECK(argand_editor_selection(editor).active.offset == strlen("ab\nא"));

    CHECK(key(tree,ARGAND_KEY_ENTER,ARGAND_KEY_PRESS).consumed);
    intent(tree,view,ARGAND_CONTROL_EDITOR_SUBMITTED,0);
    CHECK(key(tree,ARGAND_KEY_ENTER,ARGAND_KEY_REPEAT).consumed);
    no_intent(tree);
    const ArgandEvent undo = {.kind=ARGAND_EVENT_KEY,.data.key={.key='z',.modifiers=ARGAND_MOD_CONTROL,.state=ARGAND_KEY_PRESS}};
    CHECK(input(tree,undo,(ArgandByteView){0}).consumed);
    intent(tree,view,ARGAND_CONTROL_EDITOR_CHANGED,0);
    CHECK(input(tree,undo,(ArgandByteView){0}).consumed);
    no_intent(tree);
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);

    const ArgandEditorOptions read_only = {.lines=ARGAND_EDITOR_MULTILINE,.read_only=true};
    CHECK(argand_editor_create(NULL,bytes("zero\none\ntwo\nthree"),&read_only,&editor) == ARGAND_RESULT_OK);
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandEditorViewOptions reader = {.editor=editor,.wrap=ARGAND_WRAP_CLUSTER,.scroll_keys=true};
    CHECK(argand_editor_view_mount(tree,root,interactive,&reader,&view) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,2}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,view) == ARGAND_RESULT_OK);
    CHECK(key(tree,ARGAND_KEY_END,ARGAND_KEY_PRESS).consumed);
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && !offset.rows);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"t");
    glyph(tree,1,0,"w");
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && offset.rows == 2);
    const ArgandEvent paste = {.kind=ARGAND_EVENT_PASTE,.data.text={"change",6}};
    CHECK(!input(tree,paste,(ArgandByteView){0}).consumed);
    no_intent(tree);
    CHECK(argand_editor_view_scroll(tree,view,(ArgandCellSize){UINT32_MAX,UINT32_MAX}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,4}) == ARGAND_RESULT_OK);
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && !offset.rows && !offset.columns);
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);

    /* A word fills its row, and a space is typed behind it: the space hangs over the edge, and the caret is seen on the
     * last cell. The next letter begins the next row, with the caret behind it. */
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_editor_create(NULL,bytes("one two"),NULL,&editor) == ARGAND_RESULT_OK);
    const ArgandEditorViewOptions words = {.editor=editor,.wrap=ARGAND_WRAP_WORD,.show_caret=true,.follow_caret=true};
    CHECK(argand_editor_view_mount(tree,(ArgandNodeId){0},interactive,&words,&view) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){7,3}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,view) == ARGAND_RESULT_OK);
    const ArgandRgba shown = argand_control_style_default().engaged.background;
    const struct { const char *typed; ArgandCellPoint caret; } steps[] = {{"",{6,0}},{" ",{6,0}},{" ",{6,0}},{"x",{1,1}}};
    for (size_t i = 0; i < sizeof steps / sizeof *steps; ++i) {
        const size_t end = argand_text_bytes(argand_editor_text(editor)).count;
        CHECK(argand_editor_set_selection(editor,(ArgandEditorSelection){{.offset=end},{.offset=end}}) == ARGAND_RESULT_OK);
        if (*steps[i].typed) CHECK(argand_editor_replace_selection(editor,bytes(steps[i].typed)) == ARGAND_RESULT_OK);
        CHECK(argand_tree_invalidate(tree,view,ARGAND_INVALIDATE_LAYOUT) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){7,3}) == ARGAND_RESULT_OK);
        unsigned carets = 0;
        for (int32_t y = 0; y < 3; ++y)
            for (int32_t x = 0; x < 7; ++x) {
                ArgandCellView cell;
                CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&cell) == ARGAND_RESULT_OK);
                if (memcmp(&cell.style.background,&shown,sizeof shown)) continue;
                ++carets;
                CHECK(x == steps[i].caret.x && y == steps[i].caret.y);
            }
        CHECK(carets == 1);
    }
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    puts("editor and reader: framed layout, bidi pointer, associated text, caret scroll, undo and submit");
}

static ArgandResult sentinel_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    *out = (ArgandCellSize){bounds.columns.min,bounds.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult sentinel_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult sentinel_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)paint;
    (void)assigned;
    return *(const bool *)state ? ARGAND_RESULT_UNSUPPORTED_CAPABILITY : ARGAND_RESULT_OK;
}

static void *allocate(void *refuse, size_t count, size_t alignment)
{
    (void)alignment;
    return *(bool *)refuse ? NULL : malloc(count);
}

static void release(void *refuse, void *address, size_t count, size_t alignment)
{
    (void)refuse;
    (void)count;
    (void)alignment;
    free(address);
}

static void refused_button_release(void)
{
    bool refuse = false;
    const ArgandAllocator allocator = {.context=&refuse,.allocate=allocate,.release=release};
    ArgandTree *tree;
    ArgandNodeId button;
    CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,root,interactive,bytes("Apply"),NULL,&button) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    pointer(tree,ARGAND_EVENT_POINTER_DOWN,1,0);
    ArgandEvent press = {.kind=ARGAND_EVENT_POINTER_DOWN,.data.pointer={
        .id=4,.position={1,0},.button=ARGAND_BUTTON_SECONDARY,
        .pressed=ARGAND_BUTTON_PRIMARY | ARGAND_BUTTON_SECONDARY,.has_position=true}};
    (void)input(tree,press,(ArgandByteView){0});
    CHECK(same(argand_tree_capture(tree,4),button));

    ArgandEvent up = press;
    up.kind = ARGAND_EVENT_POINTER_UP;
    up.data.pointer.button = ARGAND_BUTTON_PRIMARY;
    up.data.pointer.pressed = ARGAND_BUTTON_SECONDARY;
    ArgandDispatchResult result;
    refuse = true;
    CHECK(argand_tree_dispatch(tree,&up,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    refuse = false;
    bool pressed;
    CHECK(argand_button_pressed(tree,button,&pressed) == ARGAND_RESULT_OK && !pressed);
    CHECK(!argand_tree_capture(tree,4).tree);
    no_intent(tree);
    up.data.pointer.button = ARGAND_BUTTON_SECONDARY;
    up.data.pointer.pressed = 0;
    CHECK(input(tree,up,(ArgandByteView){0}).consumed);
    click(tree,1,0);
    intent(tree,button,ARGAND_CONTROL_ACTIVATED,0);
    argand_tree_destroy(tree);
    puts("button refusal: primary release clears capture with another button held");
}

/* What is selected is coloured, wherever it lies in the text, and nothing else is. */
static void editor_selected(void)
{
    static const struct { size_t anchor, active; const char *shown; } cases[] = {
        {0,2,"##....|......"}, {2,0,"##....|......"}, {3,5,"...##.|......"}, {5,4,"....#.|......"},
        {4,9,"....##|##...."}, {12,8,"......|.####."}, {6,6,"......|......"}};
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId view;
    CHECK(argand_editor_create(NULL,bytes("abcdef\nghijk"),NULL,&editor) == ARGAND_RESULT_OK);
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandEditorViewOptions options = {.editor=editor};
    CHECK(argand_editor_view_mount(tree,root,interactive,&options,&view) == ARGAND_RESULT_OK);
    const ArgandRgba engaged = argand_control_style_default().engaged.background;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        CHECK(argand_editor_set_selection(editor,(ArgandEditorSelection){{.offset=cases[i].anchor},{.offset=cases[i].active}}) == ARGAND_RESULT_OK);
        CHECK(argand_tree_invalidate(tree,view,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){6,2}) == ARGAND_RESULT_OK);
        for (int32_t at = 0; at < 13; ++at) {
            if (at == 6) continue;
            ArgandCellView cell;
            CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){at % 7,at / 7},&cell) == ARGAND_RESULT_OK);
            CHECK(!memcmp(&cell.style.background,&engaged,sizeof engaged) == (cases[i].shown[at] == '#'));
        }
    }
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
}

static void editor_transactions(void)
{
    static const ArgandComponentOps sentinel = {.measure=sentinel_measure,.layout=sentinel_layout,.update=NULL,.paint=sentinel_paint,.event=NULL,.dispose=NULL};
    bool fail_paint = false, fail_alloc = false;
    const ArgandAllocator allocator = {.context=&fail_alloc,.allocate=allocate,.release=release};
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId stack, view, sibling;
    CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_editor_create(NULL,bytes(""),NULL,&editor) == ARGAND_RESULT_OK);
    const ArgandBoxLayout box = {.kind=ARGAND_BOX_LAYOUT_STACK,.fallback={.grow_columns=true,.grow_rows=true}};
    CHECK(argand_box_layout_mount(tree,root,display,&box,&stack) == ARGAND_RESULT_OK);
    const ArgandEditorViewOptions options = {.editor=editor,.wrap=ARGAND_WRAP_CLUSTER};
    CHECK(argand_editor_view_mount(tree,stack,interactive,&options,&view) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree,stack,&sentinel,&fail_paint,display,&sibling) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,view) == ARGAND_RESULT_OK);
    click(tree,3,1);
    CHECK(argand_editor_selection(editor).active.offset == 0);
    CHECK(!key(tree,ARGAND_KEY_BACKSPACE,ARGAND_KEY_PRESS).consumed);
    no_intent(tree);

    const ArgandEvent paste = {.kind=ARGAND_EVENT_PASTE,.data.text={"abcdefghi",9}};
    fail_alloc = true;
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&paste,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_text_bytes(argand_editor_text(editor)).count == 0);
    no_intent(tree);
    fail_alloc = false;
    CHECK(input(tree,paste,(ArgandByteView){0}).consumed);
    intent(tree,view,ARGAND_CONTROL_EDITOR_CHANGED,0);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,1,"e");
    const ArgandFrame *committed = argand_tree_frame(tree);
    CHECK(argand_editor_view_scroll(tree,view,(ArgandCellSize){0,99}) == ARGAND_RESULT_OK);
    fail_paint = true;
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,2}) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(committed == argand_tree_frame(tree));
    ArgandCellSize offset;
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && offset.rows == 0);
    click(tree,0,1);
    CHECK(argand_editor_selection(editor).active.offset == 4);

    pointer(tree,ARGAND_EVENT_POINTER_DOWN,0,0);
    pointer(tree,ARGAND_EVENT_POINTER_MOVE,4,0);
    pointer(tree,ARGAND_EVENT_POINTER_UP,4,0);
    CHECK(argand_editor_selected_text(editor).count == 4);
    fail_paint = false;
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,2}) == ARGAND_RESULT_OK);
    CHECK(argand_editor_view_offset(tree,view,&offset) == ARGAND_RESULT_OK && offset.rows == 1);
    glyph(tree,0,0,"d");
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    puts("editor transactions: empty input, refused change intent, failed resize, published selection");
}

int main(void)
{
    ArgandControlEvent decoded = {.kind=ARGAND_CONTROL_SCROLL_CHANGED,.value=20};
    CHECK(argand_control_event_decode((ArgandIntentView){0},&decoded) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(decoded.kind == ARGAND_CONTROL_SCROLL_CHANGED && decoded.value == 20);
    press_controls();
    choice_controls();
    indicators();
    editor_view();
    editor_selected();
    refused_button_release();
    editor_transactions();
    return EXIT_SUCCESS;
}
