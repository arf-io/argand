#include <argand/controls.h>
#include <argand/editor.h>
#include <argand/plot.h>
#include <argand/present.h>
#include <argand/prompt.h>
#include <argand/surface.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"skin consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandNodeId root;
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandCellStyle ink = {.foreground={113,194,188,255},.background={17,23,30,255}};
static const ArgandCellStyle dim = {.foreground={41,66,70,255},.background={17,23,30,255}};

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

static void row(ArgandTree *tree, int32_t y, const char *const *expected, int32_t count)
{
    for (int32_t x = 0; x < count; ++x) glyph(tree,x,y,expected[x]);
}

static void glyph_values(void)
{
    CHECK(argand_glyph_text("█").length == 3 && argand_glyph_text("#").length == 1);
    CHECK(argand_glyph_scalar(0x2588).length == 3 && !memcmp(argand_glyph_scalar(0x2588).utf8,"█",3));
    CHECK(!argand_glyph_text("").length && !argand_glyph_text(NULL).length);
    CHECK(!argand_glyph_text("ab").length);        /* two clusters */
    CHECK(!argand_glyph_text("漢").length);        /* two columns */
    CHECK(!argand_glyph_text("\xff").length);          /* malformed */
    CHECK(!argand_glyph_text("\xe2\x80\x8b").length);  /* zero width */
    /* A lone combining mark takes one column on a dotted circle: a glyph. */
    CHECK(argand_glyph_text("\xcc\x81").length == 2 && argand_glyph_valid(argand_glyph_text("\xcc\x81")));
    CHECK(!argand_glyph_scalar(0x110000).length);
    CHECK(argand_glyph_valid((ArgandGlyph){0}) && argand_glyph_valid(argand_glyph_text("│")));
    ArgandGlyph broken = argand_glyph_text("│");
    broken.length = 2;
    CHECK(!argand_glyph_valid(broken));
    CHECK(argand_glyph_ramp(ARGAND_RAMP_EIGHTHS_RIGHT).count == 9 && argand_glyph_ramp(ARGAND_RAMP_BRAILLE_RIGHT).count == 3);
    CHECK(argand_glyph_ramp(ARGAND_RAMP_ASCII).count == 2 && !argand_glyph_ramp((ArgandGlyphRampKind)99).count);
    ArgandGlyph cells[16];
    ArgandGlyphPattern pattern;
    CHECK(argand_glyph_pattern("─·_‾-━",150000,cells,16,&pattern) == ARGAND_RESULT_OK);
    CHECK(pattern.count == 6 && pattern.glyphs == cells && pattern.step_us == 150000 && !memcmp(pattern.glyphs[5].utf8,"━",3));
    /* Nine glyphs, more than the eight a pattern once held. */
    CHECK(argand_glyph_pattern("123456789",0,cells,9,&pattern) == ARGAND_RESULT_OK && pattern.count == 9 &&
          pattern.glyphs[8].utf8[0] == '9');
    /* Too little room or bad text writes nothing. */
    CHECK(argand_glyph_pattern("abcdefghij",0,cells,9,&pattern) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_glyph_pattern("ab",0,NULL,2,&pattern) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_glyph_pattern("a漢",0,cells,16,&pattern) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_glyph_pattern("a\xff",0,cells,16,&pattern) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_glyph_pattern(NULL,0,cells,16,&pattern) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_glyph_pattern("ab",0,cells,16,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(pattern.count == 9 && cells[0].utf8[0] == '1');
    CHECK(argand_glyph_pattern("",7,NULL,0,&pattern) == ARGAND_RESULT_OK && !pattern.count && !pattern.glyphs && pattern.step_us == 7);
    CHECK(!memcmp(argand_border_glyphs(ARGAND_BORDER_ROUNDED).top_left.utf8,"╭",3));
    CHECK(!argand_border_glyphs((ArgandBorderStyle)99).horizontal.length);
    puts("glyph, ramp, pattern, border: inline values, validation and presets");
}

static void progress(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandProgressOptions options = {.value=21,.maximum=64,.filled=ink,.remaining=dim};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_progress_mount(tree,root,display,options,&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    /* 21 of 64 over eight cells is two full cells and five eighths. */
    row(tree,0,(const char *const[]){"█","█","▋"," "," "," "," "," "},8);
    CHECK(cell(tree,2,0).style.foreground.red == ink.foreground.red);
    CHECK(cell(tree,2,0).style.background.red == dim.background.red);

    options.ramp = argand_glyph_ramp(ARGAND_RAMP_BRAILLE_RIGHT);
    options.value = 20;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"⣿","⣿","⡇"," "," "," "," "," "},8);

    options.ramp = (ArgandGlyphRamp){0};
    options.ascii = true;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"#","#","-","-","-","-","-","-"},8);

    options.ascii = false;
    options.reversed = true;
    options.value = 32;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){" "," "," "," ","█","█","█","█"},8);

    options.vertical = true;
    options.value = 20;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){1,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,3,"█");
    glyph(tree,0,2,"▂");
    glyph(tree,0,1," ");

    ArgandGlyph two[2] = {argand_glyph_text("·"),argand_glyph_text("◆")};
    options.ramp = (ArgandGlyphRamp){two,2};
    options.vertical = options.reversed = false;
    options.value = 32;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"◆","◆","·","·"},4);

    /* The bar keeps its own steps: scribbling on the caller's changes
     * nothing it draws, and the same steps from another buffer change
     * nothing at all (the publish after it finds nothing invalidated). */
    two[1] = argand_glyph_text("x");
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"◆","◆","·","·","·"},5);
    const ArgandGlyph again[2] = {argand_glyph_text("·"),argand_glyph_text("◆")};
    options.ramp.steps = again;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,1}) == ARGAND_RESULT_OK);
    ArgandDamageView damage;
    CHECK(argand_tree_damage(tree,&damage) == ARGAND_RESULT_OK && damage.reason == ARGAND_DAMAGE_EXPLICIT && !damage.count);

    /* Seventeen steps, more than the nine a ramp once held, resolve a
     * sixteenth of a cell: 41 of 64 over two cells is 20 sixteenths. */
    ArgandGlyph many[17];
    for (int i = 0; i < 17; ++i) many[i] = argand_glyph_scalar((uint32_t)('a' + i));
    options.ramp = (ArgandGlyphRamp){many,17};
    options.value = 41;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"q","e"},2);
    /* At the 32-bit edge the arithmetic is exact: 32 sixteenths times
     * (2^32 - 2) / (2^32 - 1) rounds down to 31, and the full value is 32. */
    options.maximum = UINT32_MAX;
    options.value = UINT32_MAX - 1;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"q","p"},2);
    options.value = UINT32_MAX;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"q","q"},2);
    options.maximum = 64;

    options.ramp = (ArgandGlyphRamp){two,2};
    two[1] = argand_glyph_text("◆");
    options.value = 32;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    options.ramp.count = 1;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.ramp = (ArgandGlyphRamp){NULL,2};
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.ramp = (ArgandGlyphRamp){two,2};
    two[1].length = 0;
    CHECK(argand_progress_set(tree,node,options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"◆","◆","·","·"},4);
    argand_tree_destroy(tree);
    puts("progress: stock eighths, braille, ASCII, reversed, vertical and caller ramps");
}

static void scrollbar_cursor_wait(void)
{
    ArgandTree *tree;
    ArgandNodeId box, bar, cursor, wait;
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.fallback={.grow_columns=true}};
    ArgandScrollBarOptions options = {.content=40,.viewport=10,.offset=30,.thumb=ink,.track=dim};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree,root,display,&column,&box) == ARGAND_RESULT_OK);
    CHECK(argand_scrollbar_mount(tree,box,interactive,options,&bar) == ARGAND_RESULT_OK);
    CHECK(argand_cursor_mount(tree,box,display,(ArgandCursorOptions){.style=ink,.visible=true,
        .glyph=argand_glyph_text("▁")},&cursor) == ARGAND_RESULT_OK);
    ArgandGlyph spin[5];
    ArgandGlyphPattern frames;
    CHECK(argand_glyph_pattern("◐◓◑◒◇",0,spin,5,&frames) == ARGAND_RESULT_OK);
    CHECK(argand_wait_mount(tree,box,display,(ArgandWaitOptions){.style=ink,.phase_us=10,.frames=frames},&wait) == ARGAND_RESULT_OK);
    for (int i = 0; i < 5; ++i) spin[i] = argand_glyph_text("x");   /* the mark keeps its own frames */
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"─","─","─","─","─","─","█","█"},8);
    glyph(tree,0,1,"▁");
    glyph(tree,0,2,"◐");
    CHECK(argand_tree_tick(tree,40,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    glyph(tree,0,2,"◇");                            /* the fifth of five frames */
    CHECK(argand_tree_set_focus(tree,bar) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"━","━","━","━","━","━","█","█"},8);

    options.thumb_glyph = argand_glyph_text("▓");
    options.track_glyph = argand_glyph_text("░");
    options.focused_thumb_glyph = argand_glyph_text("◆");
    CHECK(argand_scrollbar_set(tree,bar,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"░","░","░","░","░","░","◆","◆"},8);
    CHECK(argand_tree_set_focus(tree,root) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    glyph(tree,7,0,"▓");

    options = (ArgandScrollBarOptions){.content=40,.viewport=10,.thumb=ink,.track=dim,.ascii=true};
    CHECK(argand_scrollbar_set(tree,bar,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,bar) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"@","@",".",".",".",".",".","."},8);
    options.vertical = true;
    options.ascii = false;
    CHECK(argand_scrollbar_set(tree,bar,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_focus(tree,root) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,10}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"█");
    glyph(tree,0,7,"│");
    options.track_glyph.length = ARGAND_GLYPH_BYTES + 1;
    CHECK(argand_scrollbar_set(tree,bar,options) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandGlyph wide = {.utf8="ab",.length=2};
    CHECK(argand_cursor_set(tree,cursor,(ArgandCursorOptions){.style=ink,.visible=true,.glyph=wide})
          == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Any glyph the constructors return is accepted, a lone mark included. */
    CHECK(argand_cursor_set(tree,cursor,(ArgandCursorOptions){.style=ink,.visible=true,.glyph=argand_glyph_text("\xcc\x81")})
          == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,10}) == ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
    puts("scrollbar, cursor, wait: stock strokes, focus strokes, caller glyphs and ASCII");
}

static void rule_and_frame(void)
{
    ArgandTree *tree;
    ArgandNodeId box, rule, panel, inner;
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.fallback={.grow_columns=true}};
    ArgandGlyph strokes[6];
    ArgandRuleOptions options = {.color=ink};
    CHECK(argand_glyph_pattern("─·_‾-━",150,strokes,6,&options.pattern) == ARGAND_RESULT_OK);
    ArgandPanelOptions frame = {.framed=true,.border=ink,.glyphs=argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree,root,display,&column,&box) == ARGAND_RESULT_OK);
    CHECK(argand_rule_mount(tree,box,display,options,&rule) == ARGAND_RESULT_OK);
    strokes[0] = strokes[1] = argand_glyph_text("x");   /* the rule keeps its own glyphs */
    CHECK(argand_panel_mount(tree,box,display,&frame,&panel) == ARGAND_RESULT_OK);
    CHECK(argand_rule_mount(tree,panel,display,(ArgandRuleOptions){.color=ink},&inner) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 150);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"─","·","_","‾","-","━","─","·"},8);
    row(tree,1,(const char *const[]){"╭","─","─","─","─","─","─","╮"},8);
    glyph(tree,0,2,"│");
    glyph(tree,1,2,"─");
    row(tree,3,(const char *const[]){"╰","─","─","─","─","─","─","╯"},8);

    /* The pattern travels one glyph per step and holds still under reduced motion. */
    CHECK(argand_tree_tick(tree,310,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"_","‾","-","━","─","·","_","‾"},8);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 450);
    CHECK(argand_tree_tick(tree,450,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"─","·","_","‾","-","━","─","·"},8);
    CHECK(!argand_tree_next_update(tree).scheduled);

    options.pattern = (ArgandGlyphPattern){0};
    CHECK(argand_rule_set(tree,rule,options) == ARGAND_RESULT_OK);
    frame.glyphs = (ArgandBorderGlyphs){.top_left=argand_glyph_text("◆"),.horizontal=argand_glyph_text("═")};
    CHECK(argand_panel_set(tree,panel,&frame) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,460,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    glyph(tree,3,0,"─");
    row(tree,1,(const char *const[]){"◆","═","═","═","═","═","═","┐"},8);
    frame.glyphs = argand_border_glyphs(ARGAND_BORDER_HEAVY);
    frame.glyphs.vertical.length = ARGAND_GLYPH_BYTES + 1;
    CHECK(argand_panel_set(tree,panel,&frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.pattern = (ArgandGlyphPattern){.glyphs = NULL, .count = 2};
    CHECK(argand_rule_set(tree,rule,options) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandGlyph broken_strokes[2] = {argand_glyph_text("-"),{{0},0}};
    options.pattern = (ArgandGlyphPattern){.glyphs = broken_strokes, .count = 2};
    CHECK(argand_rule_set(tree,rule,options) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A ten-glyph pattern, more than the eight a pattern once held, repeats
     * all ten along the rule. */
    ArgandGlyph digits[10];
    CHECK(argand_glyph_pattern("0123456789",0,digits,10,&options.pattern) == ARGAND_RESULT_OK);
    CHECK(argand_rule_set(tree,rule,options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){12,4}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"0","1","2","3","4","5","6","7","8","9","0","1"},12);
    argand_tree_destroy(tree);
    puts("rule, panel: travelling patterns, reduced motion, border presets and single strokes");
}

static ArgandByteView bytes(const char *s) { return (ArgandByteView){s,strlen(s)}; }

static void control_marks(void)
{
    CHECK(argand_mark_text("[x] ").length == 4 && argand_mark_text("● ").length == 4);
    CHECK(!argand_mark_text("漢").length && !argand_mark_text("\xff").length && !argand_mark_text(NULL).length);
    CHECK(!argand_mark_text("123456789012345678901234").length);
    CHECK(!memcmp(argand_control_marks_default().checkbox_on.utf8,"[x] ",4));

    ArgandTree *tree;
    ArgandNodeId box, button, item, check, radio, select;
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.fallback={.grow_columns=true}};
    ArgandControlStyle style = argand_control_style_default();
    CHECK(!style.custom_marks && style.marks.button_open.length == 1);
    style.custom_marks = true;
    style.marks = (ArgandControlMarks){
        .button_open = argand_mark_text("▐"), .button_close = argand_mark_text("▌"),
        .item_off = argand_mark_text("○ "), .item_on = argand_mark_text("● "),
        .checkbox_off = argand_mark_text("□ "), .checkbox_on = argand_mark_text("■■ "),
        .radio_off = argand_mark_text("◇ "), .radio_on = argand_mark_text("◆ "),
        .choice_disabled = argand_mark_text("× "),
        .select_closed = argand_mark_text("▾ "), .select_open = argand_mark_text("▴ "),
    };
    const ArgandChoiceEntry entries[] = {{.label=bytes("One"),.disabled=false},{.label=bytes("Two"),.disabled=true},{.label=bytes("Six"),.disabled=false}};
    const ArgandChoiceOptions radios = {.kind=ARGAND_CHOICE_RADIO,.entries=entries,.count=3,.selected=0,.visible_rows=0,.style=&style};
    const ArgandChoiceOptions picker = {.kind=ARGAND_CHOICE_SELECT,.entries=entries,.count=3,.selected=2,.visible_rows=0,.style=&style};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree,root,display,&column,&box) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,box,interactive,bytes("Go"),&style,&button) == ARGAND_RESULT_OK);
    CHECK(argand_item_mount(tree,box,interactive,bytes("It"),&style,true,&item) == ARGAND_RESULT_OK);
    CHECK(argand_checkbox_mount(tree,box,interactive,bytes("Ck"),&style,false,&check) == ARGAND_RESULT_OK);
    CHECK(argand_choice_mount(tree,box,interactive,&radios,&radio) == ARGAND_RESULT_OK);
    CHECK(argand_choice_mount(tree,box,interactive,&picker,&select) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,7}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"▐","G","o","","","","","▌"},8);
    row(tree,1,(const char *const[]){"●"," ","I","t"},4);
    /* The unchecked box reserves the three columns of the checked mark. */
    row(tree,2,(const char *const[]){"□"," ","","C","k"},5);
    row(tree,3,(const char *const[]){"◆"," ","O","n","e"},5);
    row(tree,4,(const char *const[]){"×"," ","T","w","o"},5);
    row(tree,5,(const char *const[]){"◇"," ","S","i","x"},5);
    row(tree,6,(const char *const[]){"▾"," ","S","i","x"},5);
    CHECK(argand_item_set(tree,item,false) == ARGAND_RESULT_OK);
    CHECK(argand_checkbox_set(tree,check,true) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,7}) == ARGAND_RESULT_OK);
    row(tree,1,(const char *const[]){"○"," ","I","t"},4);
    row(tree,2,(const char *const[]){"■","■"," ","C","k"},5);
    argand_tree_destroy(tree);

    /* Empty marks draw the label alone, from the first column. */
    style.marks = (ArgandControlMarks){0};
    const ArgandChoiceOptions bare = {.kind=ARGAND_CHOICE_SELECT,.entries=entries,.count=3,.selected=0,.visible_rows=0,.style=&style};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree,root,display,&column,&box) == ARGAND_RESULT_OK);
    CHECK(argand_button_mount(tree,box,interactive,bytes("Go"),&style,&button) == ARGAND_RESULT_OK);
    CHECK(argand_item_mount(tree,box,interactive,bytes("It"),&style,true,&item) == ARGAND_RESULT_OK);
    CHECK(argand_choice_mount(tree,box,interactive,&bare,&select) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"G","o",""},3);
    row(tree,1,(const char *const[]){"I","t",""},3);
    row(tree,2,(const char *const[]){"O","n","e"},3);

    /* A wide or malformed mark is refused before anything is mounted. */
    ArgandNodeId refused = {0};
    style.marks.item_on = (ArgandMark){.utf8="漢",.length=3};
    CHECK(argand_item_mount(tree,box,interactive,bytes("It"),&style,true,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    style.marks.item_on = (ArgandMark){.utf8="ok",.length=ARGAND_MARK_BYTES + 1};
    CHECK(argand_choice_mount(tree,box,interactive,&bare,&refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    style.custom_marks = false;                    /* Unused marks are not inspected. */
    CHECK(argand_item_mount(tree,box,interactive,bytes("It"),&style,true,&refused) == ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
    puts("control marks: caller glyphs, reserved width, empty marks, stock fallback and refusal");
}

static bool same_rgb(ArgandRgba a, uint8_t red, uint8_t green, uint8_t blue)
{
    return a.red == red && a.green == green && a.blue == blue;
}

static void sample_averages(void)
{
    ArgandCellSamples samples = {0};
    samples.pixels[0] = (ArgandCanvasPixel){.color={200,0,0,255},.covered=true};
    samples.pixels[1] = (ArgandCanvasPixel){.color={101,0,0,255},.covered=true};
    ArgandSampledCell cell, stock;
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_SRGB},&cell) == ARGAND_RESULT_OK);
    CHECK(!memcmp(cell.glyph,"⠉",3) && same_rgb(cell.style.foreground,151,0,0));
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_SRGB_FLOOR},&cell) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell.style.foreground,150,0,0));
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_LAST},&cell) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell.style.foreground,101,0,0));
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_LINEAR},&cell) == ARGAND_RESULT_OK);
    CHECK(argand_cell_sample(&samples,ARGAND_GLYPHS_BRAILLE,&stock) == ARGAND_RESULT_OK);
    CHECK(!memcmp(&cell,&stock,sizeof(cell)) && cell.style.foreground.red > 151);

    /* Red and blue: OKLab passes near grey-purple, the hue rules keep the chroma. */
    samples.pixels[0].color = (ArgandRgba){255,0,0,255};
    samples.pixels[1].color = (ArgandRgba){0,0,255,255};
    ArgandSampledCell lab, lch, hsl;
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_OKLAB},&lab) == ARGAND_RESULT_OK);
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_OKLCH},&lch) == ARGAND_RESULT_OK);
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=ARGAND_AVERAGE_HSL},&hsl) == ARGAND_RESULT_OK);
    CHECK(lab.style.foreground.red && lab.style.foreground.blue && lch.style.foreground.red &&
          lch.style.foreground.blue);
    CHECK(lch.style.foreground.green < lab.style.foreground.green);
    CHECK(same_rgb(hsl.style.foreground,255,0,255));
    /* A transparent sample carries no weight in any rule. */
    samples.pixels[1].color = (ArgandRgba){0,255,0,0};
    for (int rule = ARGAND_AVERAGE_LINEAR; rule <= ARGAND_AVERAGE_LAST; ++rule) {
        CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=(ArgandSampleAverage)rule},&cell)
              == ARGAND_RESULT_OK);
        CHECK(same_rgb(cell.style.foreground,255,0,0));
    }
    cell = stock;
    CHECK(argand_cell_sample_with(&samples,(ArgandSampleOptions){.mode=ARGAND_GLYPHS_BRAILLE,.average=(ArgandSampleAverage)99},&cell)
          == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!memcmp(&cell,&stock,sizeof(cell)));
    puts("sample averages: linear, sRGB, floor, OKLab, OKLCH, HSL, last and transparent weight");
}

static const ArgandRgba red = {255,0,0,255}, blue = {0,0,255,255}, clear_ink = {17,23,30,255};

static ArgandResult hue_by_slot(void *user, ArgandDigitsSegment segment, ArgandRgba *color)
{
    unsigned *calls = user;
    ++*calls;
    *color = segment.slot ? blue : red;
    if (segment.now >= 100) color->green = 200;
    return ARGAND_RESULT_OK;
}

static void charts(void)
{
    ArgandTree *tree;
    ArgandNodeId plot;
    ArgandPlotDatum data[4] = {{.point={0,1},.color=red},{.point={1,.5},.color=blue}};
    ArgandPlotOptions options = {.kind=ARGAND_PLOT_BARS,.data=data,.count=2,.domain={.x={.min=0,.max=1},.y={.min=0,.max=1}},
        .sampling=ARGAND_GLYPHS_BRAILLE,.sample_colors=true,.foreground=red,.background=clear_ink};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_plot_mount(tree,root,display,&options,&plot) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"⣿","⣿","⣤","⣤"},4);

    /* Whole-sample slots with one cell between bars. */
    options.bar_fill = 1;
    options.bar_snap = true;
    options.bar_gap = 2;
    CHECK(argand_plot_set(tree,plot,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"⣿","","⣤",""},4);
    /* A narrower fill insets both edges of each slot. */
    options.bar_fill = .5;
    options.bar_gap = 0;
    CHECK(argand_plot_set(tree,plot,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"","⣿","⣿","","","⣤","⣤",""},8);
    /* Growing bars rise from the baseline. A wipe uncovers them from the left. */
    options.reveal = (ArgandPlotReveal){.start_us=0,.duration_us=100,.easing=ARGAND_LINEAR,.style=ARGAND_PLOT_REVEAL_GROW};
    CHECK(argand_plot_set(tree,plot,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,50,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"","⣤","⣤","","","⣀","⣀",""},8);
    options.reveal.style = ARGAND_PLOT_REVEAL_WIPE;
    CHECK(argand_plot_set(tree,plot,&options) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,50,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"","⣿","⣿","","","","",""},8);
    options.bar_fill = 1.5;
    CHECK(argand_plot_set(tree,plot,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.bar_fill = 0;
    options.reveal.style = (ArgandPlotRevealStyle)9;
    CHECK(argand_plot_set(tree,plot,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* Two equal slices: the first is the right half from twelve o'clock. */
    ArgandPlotOptions pie = {.kind=ARGAND_PLOT_PIE,.data=data,.count=2,.sampling=ARGAND_GLYPHS_BRAILLE,
        .sample_colors=true,.background=clear_ink};
    data[0].point.y = data[1].point.y = 1;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_plot_mount(tree,root,display,&pie,&plot) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell(tree,5,1).style.foreground,255,0,0) && same_rgb(cell(tree,2,1).style.foreground,0,0,255));
    pie.start_degrees = 180;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell(tree,5,1).style.foreground,0,0,255) && same_rgb(cell(tree,2,1).style.foreground,255,0,0));
    pie.start_degrees = 0;
    pie.counterclockwise = true;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell(tree,2,1).style.foreground,255,0,0));
    /* A half sweep packs both slices into the right half. A visible arc cuts it short. */
    pie.counterclockwise = false;
    pie.sweep_degrees = 180;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell(tree,5,0).style.foreground,255,0,0) && same_rgb(cell(tree,5,3).style.foreground,0,0,255));
    glyph(tree,2,1,"");
    pie.visible_degrees = 90;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell(tree,5,0).style.foreground,255,0,0));
    glyph(tree,5,3,"");
    /* An inset rim clears the outermost samples. */
    pie.sweep_degrees = pie.visible_degrees = 0;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    CHECK(cell(tree,7,1).glyph.count);
    pie.rim_inset = 2;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,4}) == ARGAND_RESULT_OK);
    glyph(tree,7,1,"");
    pie.sweep_degrees = 400;
    CHECK(argand_plot_set(tree,plot,&pie) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* Sample centers put the unit range on the first and last sample. */
    ArgandPlotOptions points = {.kind=ARGAND_PLOT_SCATTER,.data=data,.count=1,.domain={.x={.min=0,.max=1},.y={.min=0,.max=1}},
        .sampling=ARGAND_GLYPHS_BRAILLE,.foreground=red,.background=clear_ink};
    data[0].point = (ArgandPoint){.9,1};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_plot_mount(tree,root,display,&points,&plot) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    glyph(tree,3,0,"⠈");
    points.sample_centers = true;
    CHECK(argand_plot_set(tree,plot,&points) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    glyph(tree,3,0,"⠁");
    data[0].point = (ArgandPoint){3.0/7,2.0/3};
    points.marker = ARGAND_PLOT_MARK_PLUS;
    CHECK(argand_plot_set(tree,plot,&points) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    glyph(tree,1,0,"⠺");                           /* the centre, the left arm and both vertical arms */
    glyph(tree,2,0,"⠂");
    points.marker = (ArgandPlotMarker)7;
    CHECK(argand_plot_set(tree,plot,&points) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);

    /* Seven-segment digits fill the box and take their ink from a callback. */
    ArgandNodeId digits;
    unsigned calls = 0;
    ArgandDigitsOptions number = {.value=7,.foreground=red,.background=clear_ink,.face=ARGAND_DIGITS_SEGMENTS,
        .minimum_digits=2,.sampling=ARGAND_GLYPHS_BRAILLE,.ink={.color=hue_by_slot,.user=&calls,.repaint_us=100}};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_digits_mount(tree,root,display,&number,&digits) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 100);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    CHECK(calls == 9);                             /* six segments of zero and three of seven */
    /* Two digits of three cells, one clear cell between them. */
    row(tree,0,(const char *const[]){"⣤","⠛","⣤","","","⠛","⣤",""},8);
    row(tree,1,(const char *const[]){"⠛","","⠛","","","","⠛",""},8);
    row(tree,2,(const char *const[]){"⠛","⣤","⠛","","","","⠛",""},8);
    CHECK(same_rgb(cell(tree,0,0).style.foreground,255,0,0) && same_rgb(cell(tree,6,2).style.foreground,0,0,255));
    CHECK(argand_tree_tick(tree,100,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,3}) == ARGAND_RESULT_OK);
    CHECK(same_rgb(cell(tree,0,0).style.foreground,255,200,0));
    /* A wider stroke, a taller box and reduced motion. */
    number.stroke = 4;
    CHECK(argand_digits_set(tree,digits,&number) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,200,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){16,6}) == ARGAND_RESULT_OK);
    glyph(tree,2,0,"⣿");
    glyph(tree,0,1,"⣿");
    glyph(tree,2,2,"");
    /* The strokes face takes a caller glyph, and zero padding widens it. */
    number = (ArgandDigitsOptions){.value=7,.foreground=red,.background=clear_ink,.minimum_digits=2,
        .glyph=argand_glyph_text("▓")};
    CHECK(argand_digits_set(tree,digits,&number) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){8,5}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"▓","▓","▓","","▓","▓","▓",""},8);
    row(tree,1,(const char *const[]){"▓","","▓","","","","▓",""},8);
    number.face = (ArgandDigitsFace)5;
    CHECK(argand_digits_set(tree,digits,&number) == ARGAND_RESULT_INVALID_ARGUMENT);
    number.face = ARGAND_DIGITS_STROKES;
    number.minimum_digits = 20;
    CHECK(argand_digits_set(tree,digits,&number) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("charts and digits: bar slots, grow, pie start and sweep, sample centers, plus marks, segments");
}

typedef struct Hook { unsigned glyphs, before, after; bool drop, fail; } Hook;

static ArgandResult hook_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    Hook *hook = user;
    ++hook->glyphs;
    if (hook->fail) return ARGAND_RESULT_OUT_OF_RANGE;
    if (hook->drop && cell->lead.x == 1) *keep = false;
    /* Recolor by position and time, and swap the last cell's glyph. */
    cell->style.foreground.red = (uint8_t)(cell->lead.x * 10 + cell->now);
    if ((uint32_t)cell->lead.x + 1 == cell->assigned.columns) cell->glyph = (ArgandByteView){"»",2};
    return ARGAND_RESULT_OK;
}

static ArgandResult hook_before(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    ++((Hook *)user)->before;
    return argand_paint_fill(paint,(ArgandCellRect){{0,0},assigned},(ArgandRgba){9,9,9,255});
}

static ArgandResult hook_after(void *user, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    ++((Hook *)user)->after;
    (void)assigned;
    return argand_paint_glyph(paint,(ArgandCellPoint){0,0},(ArgandByteView){"*",1},1,ink);
}

typedef struct TextHook { char seen[64]; unsigned count, fills; } TextHook;

/* Upper-case each letter, tint it by column, and move the last one over the space. */
static ArgandResult text_glyph(void *user, ArgandPaintCell *cell, bool *keep)
{
    TextHook *hook = user;
    static char upper[64][2];
    (void)keep;
    if (cell->glyph.count == 1 && hook->count < sizeof(hook->seen)) {
        const char letter = cell->glyph.data[0];
        hook->seen[hook->count] = letter;
        if (letter >= 'a' && letter <= 'z') {
            upper[hook->count][0] = (char)(letter - 32);
            cell->glyph = (ArgandByteView){upper[hook->count],1};
        }
        if (letter == '!') cell->lead.x = 2;
    }
    ++hook->count;
    cell->style.foreground = (ArgandRgba){(uint8_t)(cell->lead.x * 20),0,0,255};
    return ARGAND_RESULT_OK;
}

static ArgandResult text_fill(void *user, ArgandPaintFill *fill, bool *keep)
{
    TextHook *hook = user;
    ++hook->fills;
    (void)keep;
    fill->color = (ArgandRgba){0,0,77,255};
    fill->bounds.size.columns = fill->assigned.columns - 1;
    return ARGAND_RESULT_OK;
}

/* The per-glyph callback is offered text that a component draws through a
 * text layout, and the fill callback is offered its background. */
static void hook_text(void)
{
    ArgandTree *tree;
    ArgandNodeId label, panel;
    TextHook state = {{0},0,0};
    const ArgandPaintHook hook = {.glyph=text_glyph,.fill=text_fill,.user=&state};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandLabelStyle style = {.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=8,.color=ink};
    const ArgandLabelOptions text = {.text={"ab c!",5},.style=style};
    CHECK(argand_panel_mount(tree,root,display,&(ArgandPanelOptions){.fill={5,5,5,255},
          .padding={.top=1}},&panel) == ARGAND_RESULT_OK);
    CHECK(argand_label_mount(tree,panel,display,&text,&label) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_paint_hook(tree,label,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,2}) == ARGAND_RESULT_OK);
    CHECK(state.count >= 4 && !memcmp(state.seen,"ab",2) && strchr(state.seen,'c') && strchr(state.seen,'!'));
    row(tree,1,(const char *const[]){"A","B","!","C","",""},6);
    CHECK(cell(tree,1,1).style.foreground.red == 20 && cell(tree,3,1).style.foreground.red == 60);

    /* The same hook on the panel recolors its fill and leaves the label alone. */
    state = (TextHook){{0},0,0};
    CHECK(argand_tree_set_paint_hook(tree,label,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_paint_hook(tree,panel,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){6,2}) == ARGAND_RESULT_OK);
    CHECK(state.fills == 1 && !state.count);
    CHECK(cell(tree,0,0).style.background.blue == 77 && cell(tree,5,0).style.background.blue != 77);
    row(tree,1,(const char *const[]){"a","b"," ","c","!",""},6);
    argand_tree_destroy(tree);
    puts("paint hook: label text glyphs and panel fills are offered to the callbacks");
}

static ArgandResult tap_recolor(void *user, ArgandPlacedGlyph *glyph, bool *keep)
{
    ++*(unsigned *)user;
    (void)keep;
    glyph->style.foreground.red = (uint8_t)(100 + glyph->position.x);
    return ARGAND_RESULT_OK;
}

/* A tap on a plain surface view, away from any tree: positions are relative
 * to its origin, child views inherit it, and an unusable origin is refused. */
static void surface_tap(void)
{
    ArgandFrame *frame;
    ArgandSurfaceView view, child;
    unsigned seen = 0;
    ArgandSurfaceTap tap = {.glyph=tap_recolor,.user=&seen,.origin={2,0}};
    CHECK(argand_frame_create(NULL,(ArgandCellSize){8,2},&frame) == ARGAND_RESULT_OK);
    CHECK(argand_surface_root(frame,&view) == ARGAND_RESULT_OK);
    view.tap = &tap;
    CHECK(argand_surface_glyph(&view,(ArgandCellPoint){5,0},(ArgandByteView){"a",1},1,ink,0) == ARGAND_RESULT_OK);
    ArgandCellView seen_cell;
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){5,0},&seen_cell) == ARGAND_RESULT_OK);
    CHECK(seen == 1 && seen_cell.style.foreground.red == 103);
    CHECK(argand_surface_child(&view,(ArgandCellRect){{4,1},{4,1}},NULL,&child) == ARGAND_RESULT_OK);
    CHECK(child.tap == &tap);
    CHECK(argand_surface_glyph(&child,(ArgandCellPoint){1,0},(ArgandByteView){"b",1},1,ink,0) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){5,1},&seen_cell) == ARGAND_RESULT_OK);
    CHECK(seen == 2 && seen_cell.style.foreground.red == 103);
    tap.origin.x = INT32_MIN;
    CHECK(argand_surface_glyph(&view,(ArgandCellPoint){0,0},(ArgandByteView){"c",1},1,ink,0) == ARGAND_RESULT_OUT_OF_RANGE);
    tap.glyph = NULL;
    CHECK(argand_surface_glyph(&view,(ArgandCellPoint){0,0},(ArgandByteView){"c",1},1,ink,0) == ARGAND_RESULT_OK);
    CHECK(seen == 2);
    argand_frame_destroy(frame);
    puts("surface tap: origin-relative positions, inherited by child views, bad origin refused");
}

typedef struct Reduce { ArgandPaletteView palette; unsigned calls; bool fail_last; unsigned limit; } Reduce;

static ArgandResult reduce_color(void *user, const ArgandFrameColor *color, ArgandRgba *out)
{
    Reduce *reduce = user;
    if (reduce->fail_last && ++reduce->calls == reduce->limit) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t index;
    const ArgandResult result = argand_palette_nearest_encoded(reduce->palette,color->color,&index);
    if (result != ARGAND_RESULT_OK) return result;
    *out = reduce->palette.colors[index];
    out->alpha = color->color.alpha;
    return ARGAND_RESULT_OK;
}

static ArgandResult reduce_frame(void *user, ArgandFrame *frame, ArgandTimeUs now, ArgandMotionPolicy motion)
{
    (void)now; (void)motion;
    return argand_frame_map_colors(frame,reduce_color,user);
}

/* A post-process sees the whole painted frame before it is published. */
static void post_process(void)
{
    static const ArgandRgba three[] = {{0,0,0,255},{255,255,255,255},{255,0,0,255}};
    Reduce reduce = {{.colors=three,.count=3},0,false,0};
    size_t index;
    /* Encoded distance, lowest index on ties: (128,128,128) is as far from black as from white. */
    CHECK(argand_palette_nearest_encoded(reduce.palette,(ArgandRgba){200,30,30,255},&index) == ARGAND_RESULT_OK && index == 2);
    CHECK(argand_palette_nearest_encoded((ArgandPaletteView){.colors=three,.count=2},(ArgandRgba){128,128,128,0},&index) == ARGAND_RESULT_OK && index == 1);
    CHECK(argand_palette_nearest_encoded((ArgandPaletteView){.colors=three,.count=2},(ArgandRgba){127,127,127,255},&index) == ARGAND_RESULT_OK && index == 0);
    CHECK(argand_palette_nearest_encoded((ArgandPaletteView){.colors=NULL,.count=0},(ArgandRgba){0},&index) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandTree *tree;
    ArgandNodeId panel, label;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    const ArgandLabelStyle style = {.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=8,.color={.foreground={230,40,20,255},.background={0}}};
    CHECK(argand_panel_mount(tree,root,display,&(ArgandPanelOptions){.fill={20,10,30,255}},&panel) == ARGAND_RESULT_OK);
    CHECK(argand_label_mount(tree,panel,display,&(ArgandLabelOptions){.text={"hi",2},.style=style},&label) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    CHECK(cell(tree,0,0).style.foreground.red == 230 && cell(tree,3,0).style.background.blue == 30);
    CHECK(argand_tree_set_post_process(tree,reduce_frame,&reduce) == ARGAND_RESULT_OK);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"h");
    CHECK(cell(tree,0,0).style.foreground.red == 255 && cell(tree,0,0).style.foreground.green == 0);
    CHECK(cell(tree,3,0).style.background.red == 0 && cell(tree,3,0).style.background.blue == 0);
    /* A failing pass fails the publish and keeps the last frame; a failing
     * colour map changes nothing in its frame. */
    reduce = (Reduce){{.colors=three,.count=2},0,true,3};
    CHECK(argand_tree_invalidate(tree,panel,ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(cell(tree,0,0).style.foreground.red == 255 && cell(tree,0,0).style.foreground.green == 0);
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){2,1},&frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame,(ArgandCellPoint){0,0},(ArgandByteView){"a",1},1,(ArgandCellStyle){.foreground={200,200,200,255},.background={9,9,9,255}},0) == ARGAND_RESULT_OK);
    reduce = (Reduce){{.colors=three,.count=3},0,true,2};
    CHECK(argand_frame_map_colors(frame,reduce_color,&reduce) == ARGAND_RESULT_OUT_OF_RANGE);
    ArgandCellView view;
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){0,0},&view) == ARGAND_RESULT_OK && view.style.foreground.red == 200 &&
          view.style.background.red == 9);
    reduce.fail_last = false;
    CHECK(argand_frame_map_colors(frame,reduce_color,&reduce) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){0,0},&view) == ARGAND_RESULT_OK && view.style.foreground.red == 255 &&
          view.style.background.red == 0);
    CHECK(argand_frame_map_colors(frame,NULL,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
    CHECK(argand_tree_set_post_process(tree,NULL,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    CHECK(cell(tree,0,0).style.foreground.red == 230);
    argand_tree_destroy(tree);
    puts("post-process: palette reduction of a published frame, failure keeps the last frame");
}

static void paint_hook(void)
{
    ArgandTree *tree;
    ArgandNodeId rule;
    Hook state = {0};
    ArgandPaintHook hook = {.glyph=hook_glyph,.user=&state};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_rule_mount(tree,root,display,(ArgandRuleOptions){.color=ink},&rule) == ARGAND_RESULT_OK);
    CHECK(argand_tree_set_paint_hook(tree,rule,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_tick(tree,3,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    CHECK(state.glyphs == 4);
    row(tree,0,(const char *const[]){"─","─","─","»"},4);
    CHECK(cell(tree,2,0).style.foreground.red == 23);

    /* Drop one glyph, paint beneath and above, and repaint on a cadence. */
    state = (Hook){.drop=true};
    hook.before = hook_before;
    hook.after = hook_after;
    hook.repaint_us = 100;
    CHECK(argand_tree_set_paint_hook(tree,rule,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 3);
    CHECK(argand_tree_tick(tree,3,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 103);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    CHECK(state.before == 1 && state.after == 1 && state.glyphs == 4);
    row(tree,0,(const char *const[]){"*","","─","»"},4);
    CHECK(cell(tree,1,0).style.background.red == 9);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    CHECK(argand_tree_tick(tree,103,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_PAINT);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    CHECK(cell(tree,2,0).style.foreground.red == 123);
    CHECK(argand_tree_tick(tree,203,ARGAND_MOTION_REDUCED) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(argand_tree_tick(tree,204,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == 204);

    /* Replace the component's own paint, then fail a frame and keep the last one. */
    state = (Hook){0};
    hook.replace = true;
    hook.repaint_us = 0;
    CHECK(argand_tree_set_paint_hook(tree,rule,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    CHECK(!state.glyphs && state.before == 1 && state.after == 1);
    row(tree,0,(const char *const[]){"*","","",""},4);
    hook.replace = false;
    state.fail = true;
    CHECK(argand_tree_set_paint_hook(tree,rule,&hook) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OUT_OF_RANGE);
    row(tree,0,(const char *const[]){"*","","",""},4);

    CHECK(argand_tree_set_paint_hook(tree,rule,NULL) == ARGAND_RESULT_OK);
    CHECK(!argand_tree_next_update(tree).scheduled);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    row(tree,0,(const char *const[]){"─","─","─","─"},4);
    CHECK(argand_tree_set_paint_hook(NULL,rule,&hook) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_set_paint_hook(tree,root,&hook) != ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
    puts("paint hook: restyle, drop, underlay, overlay, replace, cadence, reduced motion and failure");
    hook_text();
    surface_tap();
    post_process();
}

typedef struct Written { char bytes[256]; size_t count; } Written;

static ArgandResult collect(void *context, ArgandByteView bytes)
{
    Written *w = context;
    CHECK(w->count + bytes.count < sizeof w->bytes);
    memcpy(w->bytes + w->count,bytes.data,bytes.count);
    w->count += bytes.count;
    w->bytes[w->count] = 0;
    return ARGAND_RESULT_OK;
}

/* A lone combining mark is a cell's glyph as given. The presenter writes
 * it on a dotted circle; a prompt stores it bare only when asked to. */
static void lone_marks(void)
{
    ArgandTree *tree;
    ArgandNodeId cursor;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_cursor_mount(tree,root,display,(ArgandCursorOptions){.style=ink,.visible=true,.glyph=argand_glyph_text("\xcc\x81")},&cursor)
          == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,1}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"\xcc\x81");
    Written plain = {.count = 0};
    ArgandAnsiPresenter presenter = {.capabilities = {.color=ARGAND_COLOR_TRUECOLOR,.interactive=false,.utf8=true,.glyphs=ARGAND_GLYPH_SET_HALF_BLOCKS|ARGAND_GLYPH_SET_BRAILLE,
                                                      .width={ARGAND_WIDTH_ONE,ARGAND_WIDTH_TWO}},
                                     .matte={0,0,0,255},.write=collect,.write_context=&plain};
    CHECK(argand_ansi_present(&presenter,argand_tree_frame(tree),NULL,0) == ARGAND_RESULT_OK);
    CHECK(!strcmp(plain.bytes,"\xe2\x97\x8c\xcc\x81  \n"));
    presenter.capabilities.utf8 = false;
    plain.count = 0;
    CHECK(argand_ansi_present(&presenter,argand_tree_frame(tree),NULL,0) == ARGAND_RESULT_OK && !strcmp(plain.bytes,"?  \n"));
    argand_tree_destroy(tree);

    for (int bare = 0; bare < 2; bare++) {
        ArgandEditor *editor;
        ArgandNodeId prompt;
        CHECK(argand_editor_create(NULL,(ArgandByteView){"e\xcc\x81",3},NULL,&editor) == ARGAND_RESULT_OK);
        CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
        ArgandPromptOptions options = argand_prompt_options_default();
        options.editor = editor;
        options.unit = ARGAND_PROMPT_SCALAR;
        options.bare_marks = bare;
        CHECK(argand_prompt_mount(tree,root,display,&options,&prompt) == ARGAND_RESULT_OK);
        CHECK(argand_tree_publish(tree,(ArgandCellSize){6,1}) == ARGAND_RESULT_OK);
        int found = 0;
        for (int32_t x = 0; x < 6; x++) {
            const ArgandCellView view = cell(tree,x,0);
            if (bare && view.glyph.count == 2 && !memcmp(view.glyph.data,"\xcc\x81",2)) found++;
            if (!bare && view.glyph.count == 5 && !memcmp(view.glyph.data,"\xe2\x97\x8c\xcc\x81",5)) found++;
        }
        CHECK(found == 1);
        argand_tree_destroy(tree);
        argand_editor_destroy(editor);
    }
    puts("lone marks: stored as given, presented on a dotted circle, bare in a scalar prompt on request");
}

int main(void)
{
    glyph_values();
    lone_marks();
    progress();
    scrollbar_cursor_wait();
    rule_and_frame();
    control_marks();
    sample_averages();
    charts();
    paint_hook();
    return 0;
}
