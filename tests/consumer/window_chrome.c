#include <argand/window_chrome.h>
#include <argand/scene.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"window chrome consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

static ArgandWindowChrome chrome(ArgandWindowChromeSide side, ArgandWindowControl controls[3])
{
    const ArgandWindowChrome c = {.controls=controls,.count=3,.side=side,.control={10,3},.inset=3,.gap=1,.top=1};
    const char *labels[3] = {"Min","Max","Close"};
    const uint32_t glyphs[3] = {0x2212,'+',0xd7};
    const ArgandWindowAction actions[3] = {ARGAND_WINDOW_ACTION_MINIMIZE,ARGAND_WINDOW_ACTION_MAXIMIZE,ARGAND_WINDOW_ACTION_CLOSE};
    for (int i = 0; i < 3; ++i)
        controls[i] = (ArgandWindowControl){.action=actions[i],.glyph=argand_glyph_scalar(glyphs[i]),.label={labels[i],strlen(labels[i])},
                                              .ink={.foreground=RGB(0xf18c8cu),.background=RGB(0x1e2938u)},.framed=true,.border=argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
    return c;
}

static ArgandCellView at(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static ArgandDispatchResult press(ArgandTree *tree, int32_t x, int32_t y, bool down)
{
    const ArgandEvent event = {.kind=down ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP,
                               .data.pointer={.id=1,.position={x,y},.button=ARGAND_BUTTON_PRIMARY,
                                              .pressed=down ? ARGAND_BUTTON_PRIMARY : 0,.has_position=true}};
    ArgandDispatchResult result;
    CHECK(argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&result) == ARGAND_RESULT_OK);
    return result;
}

int main(void)
{
    ArgandWindowControl right_controls[3], left_controls[3];
    const ArgandWindowChrome right = chrome(ARGAND_WINDOW_CHROME_RIGHT,right_controls), left = chrome(ARGAND_WINDOW_CHROME_LEFT,left_controls);
    ArgandCellRect rects[3];
    CHECK(argand_window_chrome_layout(&right,60,rects,3) == ARGAND_RESULT_OK);
    CHECK(rects[0].origin.x == 25 && rects[2].origin.x == 47 && rects[2].origin.y == 1);   /* 60-3-32 */
    CHECK(argand_window_chrome_layout(&left,60,rects,3) == ARGAND_RESULT_OK && rects[0].origin.x == 3 && rects[1].origin.x == 14);
    CHECK(argand_window_chrome_layout(&right,20,rects,3) == ARGAND_RESULT_OK && rects[0].origin.x == 0);
    /* A capacity below the count is refused and writes nothing. */
    rects[0].origin.x = -7;
    CHECK(argand_window_chrome_layout(&right,60,rects,2) == ARGAND_RESULT_OUT_OF_RANGE && rects[0].origin.x == -7);
    CHECK(argand_window_chrome_layout(&right,60,NULL,0) == ARGAND_RESULT_OUT_OF_RANGE);
    size_t index;
    CHECK(argand_window_chrome_hit(&left,60,(ArgandCellPoint){15,2},&index) == ARGAND_RESULT_OK && index == 1);
    CHECK(argand_window_chrome_hit(&left,60,(ArgandCellPoint){13,2},&index) == ARGAND_RESULT_OK && index == 3);
    ArgandWindowChrome bad = left;
    bad.control.rows = 0;
    CHECK(argand_window_chrome_hit(&bad,60,(ArgandCellPoint){0,0},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = left;
    bad.controls = NULL;   /* A count with no controls. */
    CHECK(argand_window_chrome_layout(&bad,60,rects,3) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_window_chrome_hit(&bad,60,(ArgandCellPoint){0,0},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad.count = 0;         /* No controls at all is an empty row. */
    CHECK(argand_window_chrome_layout(&bad,60,NULL,0) == ARGAND_RESULT_OK);
    CHECK(argand_window_chrome_hit(&bad,60,(ArgandCellPoint){3,1},&index) == ARGAND_RESULT_OK && index == 0);

    ArgandTree *tree;
    ArgandNodeId root, bar;
    const ArgandPanelOptions back = {.fill=RGB(0x101319u)};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=false},&back,&root) == ARGAND_RESULT_OK);
    CHECK(argand_window_chrome_mount(tree,root,(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&right,&bar) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandResult published = argand_tree_publish(tree,(ArgandCellSize){60,5});
    if (published != ARGAND_RESULT_OK) fprintf(stderr,"publish %d\n",(int)published);
    CHECK(published == ARGAND_RESULT_OK);
    /* "- Min" (5 columns) centers in a 10-column control on its middle row. */
    CHECK(!memcmp(at(tree,25,1).glyph.data,"\xe2\x95\xad",3) && !memcmp(at(tree,34,3).glyph.data,"\xe2\x95\xaf",3));
    CHECK(!memcmp(at(tree,27,2).glyph.data,"\xe2\x88\x92",3) && at(tree,29,2).glyph.data[0] == 'M');
    CHECK(at(tree,26,2).style.background.blue == 0x38 && at(tree,24,2).style.background.blue == 0x19);
    /* "x Close" is 7 columns: 7+2 < 10 centers at column (10-7)/2. */
    CHECK(at(tree,48,2).glyph.data[0] == '\xc3' && at(tree,50,2).glyph.data[0] == 'C');

    /* Press and release on one control emit its index. */
    press(tree,37,2,true);
    CHECK(press(tree,38,2,false).consumed);
    ArgandIntentView intent;
    CHECK(argand_tree_peek_intent(tree,&intent) && intent.kind == ARGAND_INTENT_WINDOW_CHROME &&
          intent.payload.count == 8 && intent.payload.data[0] == 1 && !memcmp(intent.payload.data + 1,"\0\0\0\0\0\0\0",7));
    argand_tree_pop_intent(tree);
    press(tree,37,2,true);
    press(tree,50,2,false);
    CHECK(!argand_tree_peek_intent(tree,&intent));

    /* Replacing the chrome moves the controls; the controls and labels are owned copies. */
    char label[] = "Back";
    left_controls[0].label = (ArgandByteView){label,4};
    CHECK(argand_window_chrome_set(tree,bar,&left) == ARGAND_RESULT_OK);
    memcpy(label,"XXXX",4);
    left_controls[0].glyph = argand_glyph_scalar('Q');
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){60,5}) == ARGAND_RESULT_OK);
    CHECK(at(tree,7,2).glyph.data[0] == 'B' && !memcmp(at(tree,5,2).glyph.data,"\xe2\x88\x92",3));
    /* Centered placement: a one-glyph tool in a three-column face. */
    ArgandWindowControl tool[1];
    ArgandWindowChrome tools = {.controls=tool,.count=1,.side=ARGAND_WINDOW_CHROME_LEFT,.control={3,1},.placement=ARGAND_WINDOW_CHROME_TEXT_CENTERED};
    tool[0] = (ArgandWindowControl){.action=ARGAND_WINDOW_ACTION_CLOSE,.glyph=argand_glyph_scalar('x'),.label={0},.ink={.foreground=RGB(0xeb989au),.background=RGB(0x302020u)},
                                              .framed=false,.border={.horizontal={0}}};
    CHECK(argand_window_chrome_set(tree,bar,&tools) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,2,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){60,5}) == ARGAND_RESULT_OK);
    CHECK(at(tree,1,0).glyph.data[0] == 'x' && at(tree,0,0).style.background.red == 0x30);
    tools.placement = ARGAND_WINDOW_CHROME_TEXT_FRAMED;
    CHECK(argand_window_chrome_set(tree,bar,&tools) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,3,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){60,5}) == ARGAND_RESULT_OK);
    CHECK(at(tree,2,0).glyph.data[0] == 'x');
    tools.placement = ARGAND_WINDOW_CHROME_TEXT_MIDDLE;
    tools.control = (ArgandCellSize){6,2};
    CHECK(argand_window_chrome_set(tree,bar,&tools) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,4,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){60,5}) == ARGAND_RESULT_OK);
    CHECK(at(tree,3,1).glyph.data[0] == 'x');                          /* Column 6 / 2, row 2 / 2. */
    tools.placement = (ArgandWindowChromePlacement)7;
    CHECK(argand_window_chrome_set(tree,bar,&tools) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* 300 controls: more than the eight the record once held, and more than one byte of index. */
    enum { MANY = 300 };
    ArgandWindowControl *many = calloc(MANY,sizeof *many);
    ArgandCellRect *many_rects = calloc(MANY,sizeof *many_rects);
    CHECK(many && many_rects);
    for (int i = 0; i < MANY; ++i)
        many[i] = (ArgandWindowControl){.action=ARGAND_WINDOW_ACTION_CUSTOM,.glyph=argand_glyph_scalar('a' + i % 26),
                                        .ink={.foreground=RGB(0xffffffu),.background=RGB(0x202020u)}};
    const ArgandWindowChrome row = {.controls=many,.count=MANY,.side=ARGAND_WINDOW_CHROME_LEFT,.control={1,1}};
    CHECK(argand_window_chrome_layout(&row,MANY,many_rects,MANY) == ARGAND_RESULT_OK && many_rects[MANY - 1].origin.x == MANY - 1);
    CHECK(argand_window_chrome_hit(&row,MANY,(ArgandCellPoint){299,0},&index) == ARGAND_RESULT_OK && index == 299);
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_window_chrome_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&row,&bar) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){MANY,1}) == ARGAND_RESULT_OK);
    CHECK(at(tree,299,0).glyph.data[0] == 'a' + 299 % 26 && at(tree,260,0).glyph.data[0] == 'a' + 260 % 26);
    press(tree,299,0,true);
    CHECK(press(tree,299,0,false).consumed);
    CHECK(argand_tree_peek_intent(tree,&intent) && intent.payload.count == 8 &&
          (uint8_t)intent.payload.data[0] == (299 & 0xff) && (uint8_t)intent.payload.data[1] == (299 >> 8) && !intent.payload.data[2]);
    argand_tree_destroy(tree);
    free(many);
    free(many_rects);

    /* A scene document's chrome with twelve controls, more than the eight the record once held. */
    char doc[2048];
    int at_doc = snprintf(doc,sizeof doc,"[{\"op\":\"window-chrome\",\"id\":\"bar\",\"side\":\"left\",\"control\":{\"columns\":1,\"rows\":1},"
                                         "\"controls\":[");
    for (int i = 0; i < 12; ++i)
        at_doc += snprintf(doc + at_doc,sizeof doc - (size_t)at_doc,"%s{\"action\":\"custom\",\"glyph\":\"%c\",\"ink\":{\"foreground\":\"#ffffff\"}}",
                           i ? "," : "",'a' + i);
    snprintf(doc + at_doc,sizeof doc - (size_t)at_doc,"]}]");
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL,NULL,&scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    const ArgandResult accepted = argand_scene_command(scene,(ArgandByteView){doc,strlen(doc)});
    if (accepted != ARGAND_RESULT_OK) fprintf(stderr,"scene refused: %s\n",argand_scene_error(scene));
    CHECK(accepted == ARGAND_RESULT_OK);
    const ArgandFrame *view;
    CHECK(argand_scene_advance(scene,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && argand_scene_render(scene,(ArgandCellSize){20,1},&view) == ARGAND_RESULT_OK);
    for (int i = 0; i < 12; ++i) {
        ArgandCellView cell;
        CHECK(argand_frame_cell(view,(ArgandCellPoint){i,0},&cell) == ARGAND_RESULT_OK && cell.glyph.data[0] == 'a' + i);
    }
    argand_scene_destroy(scene);
    puts("window chrome consumer ok");
    return 0;
}
