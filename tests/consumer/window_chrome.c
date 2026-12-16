#include <argand/window_chrome.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"window chrome consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

static ArgandWindowChrome chrome(ArgandWindowChromeSide side)
{
    ArgandWindowChrome c = {.count=3,.side=side,.control={10,3},.inset=3,.gap=1,.top=1};
    const char *labels[3] = {"Min","Max","Close"};
    const uint32_t glyphs[3] = {0x2212,'+',0xd7};
    const ArgandWindowAction actions[3] = {ARGAND_WINDOW_ACTION_MINIMIZE,ARGAND_WINDOW_ACTION_MAXIMIZE,ARGAND_WINDOW_ACTION_CLOSE};
    for (int i = 0; i < 3; ++i)
        c.controls[i] = (ArgandWindowControl){.action=actions[i],.glyph=argand_glyph_scalar(glyphs[i]),.label={labels[i],strlen(labels[i])},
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
    ArgandWindowChrome right = chrome(ARGAND_WINDOW_CHROME_RIGHT), left = chrome(ARGAND_WINDOW_CHROME_LEFT);
    ArgandCellRect rects[ARGAND_WINDOW_CHROME_MAX_CONTROLS];
    CHECK(argand_window_chrome_layout(&right,60,rects) == ARGAND_RESULT_OK);
    CHECK(rects[0].origin.x == 25 && rects[2].origin.x == 47 && rects[2].origin.y == 1);   /* 60-3-32 */
    CHECK(argand_window_chrome_layout(&left,60,rects) == ARGAND_RESULT_OK && rects[0].origin.x == 3 && rects[1].origin.x == 14);
    CHECK(argand_window_chrome_layout(&right,20,rects) == ARGAND_RESULT_OK && rects[0].origin.x == 0);
    size_t index;
    CHECK(argand_window_chrome_hit(&left,60,(ArgandCellPoint){15,2},&index) == ARGAND_RESULT_OK && index == 1);
    CHECK(argand_window_chrome_hit(&left,60,(ArgandCellPoint){13,2},&index) == ARGAND_RESULT_OK && index == 3);
    ArgandWindowChrome bad = left;
    bad.control.rows = 0;
    CHECK(argand_window_chrome_hit(&bad,60,(ArgandCellPoint){0,0},&index) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = left;
    bad.count = 9;
    CHECK(argand_window_chrome_layout(&bad,60,rects) == ARGAND_RESULT_INVALID_ARGUMENT);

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
          intent.payload.count == 1 && intent.payload.data[0] == 1);
    argand_tree_pop_intent(tree);
    press(tree,37,2,true);
    press(tree,50,2,false);
    CHECK(!argand_tree_peek_intent(tree,&intent));

    /* Replacing the chrome moves the controls; labels are owned copies. */
    char label[] = "Back";
    left.controls[0].label = (ArgandByteView){label,4};
    CHECK(argand_window_chrome_set(tree,bar,&left) == ARGAND_RESULT_OK);
    memcpy(label,"XXXX",4);
    CHECK(argand_tree_tick(tree,1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){60,5}) == ARGAND_RESULT_OK);
    CHECK(at(tree,7,2).glyph.data[0] == 'B');
    /* Centered placement: a one-glyph tool in a three-column face. */
    ArgandWindowChrome tools = {.count=1,.side=ARGAND_WINDOW_CHROME_LEFT,.control={3,1},.placement=ARGAND_WINDOW_CHROME_TEXT_CENTERED};
    tools.controls[0] = (ArgandWindowControl){.action=ARGAND_WINDOW_ACTION_CLOSE,.glyph=argand_glyph_scalar('x'),.label={0},.ink={.foreground=RGB(0xeb989au),.background=RGB(0x302020u)},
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
    puts("window chrome consumer ok");
    return 0;
}
