#include <argand/modal_edit.h>
#include <argand/prompt.h>
#include <argand/scene.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"prompt consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define TEXT(s) ((ArgandByteView){(s),sizeof(s)-1})

static const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandMountOptions focusable = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandRgba ground = {17,16,24,255};

typedef struct Fixture { ArgandTree *tree; ArgandEditor *editor; ArgandNodeId prompt; ArgandTimeUs now; } Fixture;

static void publish(Fixture *f, uint32_t columns, uint32_t rows)
{
    CHECK(argand_tree_tick(f->tree,f->now,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(f->tree,(ArgandCellSize){columns,rows}) == ARGAND_RESULT_OK);
}

/* A prompt of the given width at column x, two rows above the bottom. */
static Fixture fixture(const ArgandPromptOptions *base, uint32_t x, uint32_t columns)
{
    Fixture f = {0};
    ArgandNodeId root, layers, slot;
    CHECK(argand_tree_create(NULL,&f.tree) == ARGAND_RESULT_OK);
    CHECK(argand_editor_create(NULL,(ArgandByteView){0},NULL,&f.editor) == ARGAND_RESULT_OK);
    const ArgandPanelOptions screen = {.fill = ground};
    CHECK(argand_panel_mount(f.tree,(ArgandNodeId){0},display,&screen,&root) == ARGAND_RESULT_OK);
    const ArgandBoxLayout stack = {.kind=ARGAND_BOX_LAYOUT_STACK,.padding={.left=x,.top=0,.right=0,.bottom=2},.gap=0,.horizontal=ARGAND_ALIGN_START,.vertical=ARGAND_ALIGN_END,
                                   .fallback={.columns={.min=columns,.max=columns,.bounded=true},.rows={.min=0,.max=0,.bounded=false},.grow_columns=false,.grow_rows=false},.items=NULL,.item_count=0};
    CHECK(argand_box_layout_mount(f.tree,root,display,&stack,&layers) == ARGAND_RESULT_OK);
    (void)slot;
    ArgandPromptOptions o = *base;
    o.editor = f.editor;
    CHECK(argand_prompt_mount(f.tree,layers,focusable,&o,&f.prompt) == ARGAND_RESULT_OK);
    publish(&f,40,10);
    CHECK(argand_tree_set_focus(f.tree,f.prompt) == ARGAND_RESULT_OK);
    return f;
}

static void destroy(Fixture *f)
{
    argand_tree_destroy(f->tree);
    argand_editor_destroy(f->editor);
}

static ArgandCellView cell(const Fixture *f, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(f->tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static void send(Fixture *f, ArgandEventKind kind, ArgandByteView text)
{
    const ArgandEvent event = {.kind = kind, .at = f->now, .data.text = text};
    ArgandDispatchResult out;
    CHECK(argand_tree_dispatch(f->tree,&event,(ArgandByteView){0},NULL,&out) == ARGAND_RESULT_OK);
}

static size_t drain(Fixture *f, ArgandInputEffect *out, size_t capacity)
{
    size_t count;
    CHECK(argand_prompt_input_effects(f->tree,f->prompt,out,capacity,&count) == ARGAND_RESULT_OK);
    return count;
}

static bool glyph_is(ArgandCellView v, const char *s)
{
    return v.glyph.count == strlen(s) && !memcmp(v.glyph.data,s,v.glyph.count);
}

/* Every record lands on the cell where its glyph is drawn in the next
 * published frame, at the tree time of acceptance, in order. */
static void effects_follow_the_frame(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.insets = (ArgandBoxInsets){.left=2,.top=0,.right=1,.bottom=0};
    o.text = (ArgandTint){.color={228,218,204,255},.alpha=1};
    o.caret.shape = ARGAND_CARET_HIDDEN;
    o.effects = (ArgandInputEffectOptions){.enabled = true, .intensity = .6};
    Fixture f = fixture(&o,0,40);
    f.now = 5000;
    publish(&f,40,10);
    send(&f,ARGAND_EVENT_TEXT,TEXT("ab"));
    f.now = 9000;
    publish(&f,40,10);
    send(&f,ARGAND_EVENT_PASTE,TEXT("cd\nef"));
    ArgandInputEffect r[16];
    const size_t n = drain(&f,r,16);
    CHECK(n == 6);                      /* The hard break is skipped. */
    publish(&f,40,10);
    for (size_t i = 0; i < n; ++i) {
        CHECK(r[i].serial == i + 1 && r[i].intensity == .6);
        CHECK(r[i].kind == (i < 2 ? ARGAND_INPUT_TYPED : ARGAND_INPUT_PASTED));
        CHECK(r[i].at == (i < 2 ? 5000u : 9000u));
        CHECK(r[i].cell.y == 7);
        char text[2] = {r[i].text.utf8[0],0};
        CHECK(glyph_is(cell(&f,r[i].cell.x,r[i].cell.y),text));
    }
    CHECK(r[0].cell.x == 2 && r[5].cell.x == 8);   /* The break keeps a blank column. */
    CHECK(drain(&f,r,16) == 0);
    destroy(&f);
}

/* Paste policies and the per-edit limit, and a scrolled-away cluster
 * reported at the caret. */
static void effect_policies(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.insets = (ArgandBoxInsets){.left=2,.top=0,.right=1,.bottom=0};
    o.effects = (ArgandInputEffectOptions){.enabled = true, .paste = ARGAND_PASTE_BURST, .limit = 3};
    Fixture f = fixture(&o,0,12);
    ArgandInputEffect r[64];
    send(&f,ARGAND_EVENT_PASTE,TEXT("xyz"));
    CHECK(drain(&f,r,64) == 1 && r[0].text.utf8[0] == 'z' && r[0].cell.x == 4);
    send(&f,ARGAND_EVENT_TEXT,TEXT("0123456"));
    size_t n = drain(&f,r,64);
    CHECK(n == 3 && r[0].text.utf8[0] == '4' && r[2].text.utf8[0] == '6');
    /* The marquee keeps the caret on its last column (x 10); the newest
     * clusters sit just left of it. */
    CHECK(r[2].cell.x == 9 && r[1].cell.x == 8);
    o.effects.paste = ARGAND_PASTE_OFF;
    o.editor = f.editor;
    CHECK(argand_prompt_set(f.tree,f.prompt,&o) == ARGAND_RESULT_OK);
    send(&f,ARGAND_EVENT_PASTE,TEXT("q"));
    CHECK(drain(&f,r,64) == 0);
    /* A draft reports the changed middle only. */
    publish(&f,40,10);
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("xyzA0123456q"),12) == ARGAND_RESULT_OK);
    n = drain(&f,r,64);
    CHECK(n == 1 && r[0].kind == ARGAND_INPUT_DRAFTED && r[0].text.utf8[0] == 'A');
    destroy(&f);
}

static ArgandResult wide_caret(void *user, ArgandCaretState *state)
{
    (void)user;
    state->tint_alpha = .5;
    return ARGAND_RESULT_OK;
}

/* Marquee scroll, growth, gutter, prefix, labels and caret styles. */
static void presentation(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.flow = ARGAND_PROMPT_GROW;
    o.min_rows = 1;
    o.max_rows = 3;
    o.insets = (ArgandBoxInsets){.left=1,.top=1,.right=1,.bottom=1};
    o.framed = true;
    o.border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    o.border_ink = (ArgandTint){.color={140,207,196,255},.alpha=1};
    ArgandPromptLabel shown[2];
    o.labels = shown;
    shown[o.label_count++] = (ArgandPromptLabel){.text=TEXT(" T "),.anchor=ARGAND_PROMPT_TOP_LEFT,.offset={2,0},.max_columns=0,.ink={.color={1,2,3,255},.alpha=1},.above=false,.source=ARGAND_PROMPT_LABEL_TEXT};
    shown[o.label_count++] = (ArgandPromptLabel){.text=TEXT("x"),.anchor=ARGAND_PROMPT_BOTTOM_RIGHT,.offset={2,1},.max_columns=0,.ink={.color={4,5,6,255},.alpha=1},.above=false,.source=ARGAND_PROMPT_LABEL_TEXT};
    o.gutter = (ArgandPromptGutter){.enabled=true,.min_columns=3,.ink={.color={131,146,158,255},.alpha=1}};
    o.prefix = argand_mark_text("> ");
    o.prefix_ink = (ArgandTint){.color={9,9,9,255},.alpha=1};
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_TINT, .color = {255,255,255,255}, .style = wide_caret};
    Fixture f = fixture(&o,0,14);
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("abcdefghij\nk"),12) == ARGAND_RESULT_OK);
    publish(&f,40,10);
    /* Text width 14 - 2 - 3 - 2 = 7: rows "abcdefg", "hij", "k". The node is
     * five rows tall and sits two rows above the bottom: rows 3..7. */
    CHECK(glyph_is(cell(&f,0,3),"\xe2\x95\xad") && glyph_is(cell(&f,13,7),"\xe2\x95\xaf"));
    CHECK(glyph_is(cell(&f,2,3)," ") && glyph_is(cell(&f,3,3),"T"));
    CHECK(glyph_is(cell(&f,12,7),"x"));
    CHECK(glyph_is(cell(&f,1,4)," ") && glyph_is(cell(&f,2,4),"1") && glyph_is(cell(&f,2,6),"3"));
    CHECK(glyph_is(cell(&f,4,4),">") && !glyph_is(cell(&f,4,5),">"));
    CHECK(glyph_is(cell(&f,6,4),"a") && glyph_is(cell(&f,12,4),"g") && glyph_is(cell(&f,6,5),"h"));
    CHECK(glyph_is(cell(&f,6,6),"k"));
    /* The caret after "k" tints half way to white. */
    const ArgandRgba bg = cell(&f,7,6).style.background;
    CHECK(bg.red == (uint8_t)floor(ground.red + (255 - ground.red) * .5 + .5));
    destroy(&f);

    ArgandPromptOptions m = argand_prompt_options_default();
    m.insets = (ArgandBoxInsets){.left=2,.top=0,.right=1,.bottom=0};
    m.newline = argand_glyph_text("\xe2\x86\xb5");
    m.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH, .glyph = argand_glyph_text("|"), .color = {1,1,1,255},
                                   .blink_us = 1000, .duty = .5,
                                   .frames = {0}};
    static ArgandGlyph caret_frames[3];
    CHECK(argand_glyph_pattern("123",100,caret_frames,3,&m.caret.frames) == ARGAND_RESULT_OK);
    Fixture g = fixture(&m,0,10);
    for (int i = 0; i < 3; ++i) caret_frames[i] = argand_glyph_text("x");   /* the prompt keeps its own frames */
    CHECK(argand_prompt_draft(g.tree,g.prompt,TEXT("a\nbcdefghij"),11) == ARGAND_RESULT_OK);
    g.now = 250;
    publish(&g,40,10);
    /* Seven columns of text; the caret on the last: "efghij" then caret. */
    CHECK(glyph_is(cell(&g,2,7),"e") && glyph_is(cell(&g,7,7),"j") && glyph_is(cell(&g,8,7),"3"));
    g.now = 600;                                   /* Blinked off. */
    publish(&g,40,10);
    CHECK(cell(&g,8,7).glyph.count == 0);
    CHECK(argand_prompt_draft(g.tree,g.prompt,TEXT("a\nb"),3) == ARGAND_RESULT_OK);
    g.now = 1000;
    publish(&g,40,10);
    CHECK(glyph_is(cell(&g,3,7),"\xe2\x86\xb5"));
    destroy(&g);
}

/* Scalar units, text-row sizing and overhang rows. */
static void layout_options(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.insets = (ArgandBoxInsets){.left=2,.top=0,.right=1,.bottom=0};
    o.unit = ARGAND_PROMPT_SCALAR;
    o.caret.shape = ARGAND_CARET_HIDDEN;
    o.effects = (ArgandInputEffectOptions){.enabled = true};
    Fixture f = fixture(&o,0,40);
    send(&f,ARGAND_EVENT_TEXT,TEXT("e\xcc\x81\xe4\xb8\x96x"));
    ArgandInputEffect r[8];
    CHECK(drain(&f,r,8) == 4);                 /* One record per scalar. */
    publish(&f,40,10);
    CHECK(glyph_is(cell(&f,2,7),"e") && glyph_is(cell(&f,3,7),"\xe2\x97\x8c\xcc\x81"));
    CHECK(glyph_is(cell(&f,4,7),"\xe4\xb8\x96") && cell(&f,4,7).glyph_columns == 1 && glyph_is(cell(&f,5,7),"x"));
    destroy(&f);

    /* A last row of exactly the text width: stock sizing grows a row for
     * the caret; text-row sizing scrolls instead. */
    ArgandPromptOptions g = argand_prompt_options_default();
    g.flow = ARGAND_PROMPT_GROW;
    g.max_rows = 4;
    g.caret.shape = ARGAND_CARET_HIDDEN;
    for (int text_rows = 0; text_rows < 2; ++text_rows) {
        g.size_by_text_rows = text_rows;
        Fixture h = fixture(&g,0,5);
        CHECK(argand_prompt_draft(h.tree,h.prompt,TEXT("abcde"),5) == ARGAND_RESULT_OK);
        publish(&h,40,10);
        ArgandNodeGeometry geometry;
        CHECK(argand_tree_geometry(h.tree,h.prompt,&geometry) == ARGAND_RESULT_OK);
        CHECK(geometry.bounds.size.rows == (text_rows ? 1u : 2u));
        CHECK(text_rows ? cell(&h,0,7).glyph.count == 0 : glyph_is(cell(&h,0,6),"a"));
        destroy(&h);
    }

    /* One overhang row: the caret on the fourth row scrolls three visible
     * rows by one, not two, and is not drawn. */
    g.size_by_text_rows = false;
    g.min_rows = g.max_rows = 3;
    g.overhang_rows = 1;
    g.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH, .glyph = argand_glyph_text("|"), .color = {9,9,9,255}};
    Fixture v = fixture(&g,0,5);
    CHECK(argand_prompt_draft(v.tree,v.prompt,TEXT("a\nb\nc\nd"),7) == ARGAND_RESULT_OK);
    publish(&v,40,10);
    CHECK(glyph_is(cell(&v,0,5),"a") && glyph_is(cell(&v,0,7),"c"));
    CHECK(cell(&v,1,7).glyph.count == 0 && cell(&v,1,8).glyph.count == 0);
    destroy(&v);
}

/* Before-caret tail and head, centring and the text scrim. */
static void show_modes(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.insets = (ArgandBoxInsets){.left=2,.top=0,.right=2,.bottom=0};   /* Six text columns in ten. */
    o.show = ARGAND_PROMPT_SHOW_BEFORE_CARET_TAIL;
    o.text_scrim = (ArgandTint){.color={255,255,255,255},.alpha=.5};
    o.text_mix.rules.rounding = ARGAND_MIX_TRUNCATE_PERMILLE;
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH, .glyph = argand_glyph_text("|"), .color = {1,1,1,255}};
    Fixture f = fixture(&o,0,10);
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("abcdefghij"),8) == ARGAND_RESULT_OK);
    publish(&f,40,10);
    /* The six clusters before the caret, then the caret one past them. */
    CHECK(glyph_is(cell(&f,2,7),"c") && glyph_is(cell(&f,7,7),"h") && glyph_is(cell(&f,8,7),"|"));
    CHECK(cell(&f,9,7).glyph.count == 0);
    CHECK(cell(&f,2,7).style.background.red == ground.red + (255 - ground.red) * 500 / 1000);
    o.show = ARGAND_PROMPT_SHOW_BEFORE_CARET_HEAD;
    o.center = true;
    o.editor = f.editor;
    CHECK(argand_prompt_set(f.tree,f.prompt,&o) == ARGAND_RESULT_OK);
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("abcd"),2) == ARGAND_RESULT_OK);
    publish(&f,40,10);
    /* "ab" centred in six columns: two columns in, caret after. */
    CHECK(glyph_is(cell(&f,4,7),"a") && glyph_is(cell(&f,5,7),"b") && glyph_is(cell(&f,6,7),"|"));
    CHECK(cell(&f,7,7).glyph.count == 0);

    /* A selection tinted above its text mixes over the scrimmed background;
     * a hidden caret that erases clears the glyph under it. */
    o.show = ARGAND_PROMPT_SHOW_ALL;
    o.center = false;
    o.text_scrim = (ArgandTint){.color={0,0,0,255},.alpha=1};
    o.selection = (ArgandTint){.color={200,0,0,255},.alpha=.5};
    o.selection_above = true;
    o.caret.blink_us = 1000;
    o.caret.duty = .5;
    o.caret.erase_hidden = true;
    CHECK(argand_prompt_set(f.tree,f.prompt,&o) == ARGAND_RESULT_OK);
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("abcd"),1) == ARGAND_RESULT_OK);
    ArgandEditorSelection sel = argand_editor_selection(f.editor);
    sel.anchor.offset = 0;
    CHECK(argand_editor_set_selection(f.editor,sel) == ARGAND_RESULT_OK);
    f.now = 600;
    publish(&f,40,10);
    CHECK(cell(&f,2,7).style.background.red == 100 && cell(&f,2,7).style.background.green == 0);
    CHECK(cell(&f,3,7).glyph.count == 1 && cell(&f,3,7).glyph.data[0] == ' ');   /* Erased caret over 'b'. */
    destroy(&f);
}

static ArgandEvent press(uint32_t code)
{
    ArgandEvent event = {.kind = ARGAND_EVENT_KEY};
    event.data.key = (ArgandKeyInput){.key=code,.modifiers=0,.state=ARGAND_KEY_PRESS};
    return event;
}

static void dispatch(Fixture *f, uint32_t code)
{
    const ArgandEvent event = press(code);
    ArgandDispatchResult out;
    CHECK(argand_tree_dispatch(f->tree,&event,(ArgandByteView){0},NULL,&out) == ARGAND_RESULT_OK && out.consumed);
}

/* A hosted modal editor: labels follow its mode and command line, and row
 * motion follows the prompt's own wrapping. */
static void modal_host(void)
{
    static const ArgandModalBinding normal[] = {
        {.chord={.key='i',.modifiers=0},.action=ARGAND_MODAL_ENTER,.value=0,.big=false,.extend=false,.collapse=false,.not_after_operator=false,.next_mode=2},
        {.chord={.key='j',.modifiers=0},.action=ARGAND_MODAL_MOVE,.value=ARGAND_TEXT_MOVE_ROW_DOWN,.big=false,.extend=false,.collapse=false,.not_after_operator=false,.next_mode=0},
        {.chord={.key=':',.modifiers=0},.action=ARGAND_MODAL_COMMAND_LINE,.value=0,.big=false,.extend=false,.collapse=false,.not_after_operator=false,.next_mode=3},
    };
    const ArgandModalMode modes[] = {
        {.label=TEXT("N"),.bindings=normal,.count=3,.inserts=false,.counts=true,.registers=true,.command_line=false,.return_mode=0,.own_caret=false,.caret={0}},
        {.label=TEXT("I"),.bindings=NULL,.count=0,.inserts=true,.counts=false,.registers=false,.command_line=false,.return_mode=0,.own_caret=false,.caret={0}},
        {.label=TEXT("C"),.bindings=NULL,.count=0,.inserts=false,.counts=false,.registers=false,.command_line=true,.return_mode=1,.own_caret=false,.caret={0}},
    };
    ArgandPromptOptions o = argand_prompt_options_default();
    o.flow = ARGAND_PROMPT_GROW;
    o.max_rows = 4;
    o.insets = (ArgandBoxInsets){.left=0,.top=1,.right=0,.bottom=0};
    o.caret.shape = ARGAND_CARET_HIDDEN;
    ArgandPromptLabel sources[2];
    o.labels = sources;
    sources[o.label_count++] = (ArgandPromptLabel){.text=TEXT("x"),.anchor=ARGAND_PROMPT_TOP_LEFT,.offset={0,0},.max_columns=0,.ink={.color={9,9,9,255},.alpha=1},.above=false,
                                                    .source=ARGAND_PROMPT_LABEL_MODE};
    sources[o.label_count++] = (ArgandPromptLabel){.text=TEXT("status"),.anchor=ARGAND_PROMPT_TOP_LEFT,.offset={2,0},.max_columns=0,.ink={.color={9,9,9,255},.alpha=1},.above=false,
                                                    .source=ARGAND_PROMPT_LABEL_STATUS};
    Fixture f = fixture(&o,0,4);
    ArgandModalEditor *modal;
    const ArgandModalOptions options = {.modes=modes,.mode_count=3,.initial_mode=0,.count_limit=0,.unnamed_register='"',.discard_register='_',.search_prefix='/',.word_class=NULL,.word_user=NULL,.execute=NULL,.execute_user=NULL,.not_found={0}};
    CHECK(argand_modal_editor_create(NULL,f.editor,&options,&modal) == ARGAND_RESULT_OK);
    o.editor = f.editor;
    o.modal = modal;
    CHECK(argand_prompt_set(f.tree,f.prompt,&o) == ARGAND_RESULT_OK);
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("abcdefg"),1) == ARGAND_RESULT_OK);
    publish(&f,40,10);
    CHECK(glyph_is(cell(&f,0,5),"N") && glyph_is(cell(&f,2,5),"s"));
    dispatch(&f,'j');
    CHECK(argand_editor_selection(f.editor).active.offset == 5);  /* Four columns: b on row 0, f on row 1. */
    dispatch(&f,':');
    publish(&f,40,10);
    CHECK(glyph_is(cell(&f,0,5),"C") && glyph_is(cell(&f,2,5),":") && cell(&f,3,5).glyph.count == 0);
    dispatch(&f,ARGAND_KEY_ESCAPE);
    CHECK(argand_modal_editor_mode(modal) == 0);
    dispatch(&f,'i');
    CHECK(argand_modal_editor_mode(modal) == 1);
    send(&f,ARGAND_EVENT_TEXT,TEXT("Z"));
    publish(&f,40,10);
    /* Eight clusters in four columns fill two rows; the empty third row
     * grows the prompt by one. */
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(f.tree,f.prompt,&geometry) == ARGAND_RESULT_OK && geometry.bounds.origin.y == 4);
    CHECK(glyph_is(cell(&f,0,4),"I"));
    const ArgandByteView t = argand_text_bytes(argand_editor_text(f.editor));
    CHECK(t.count == 8 && t.data[5] == 'Z');
    destroy(&f);
    argand_modal_editor_destroy(modal);
}

/* Ten labels, more than the eight the record once held, each on its own
 * column of the top border; the prompt keeps its own copy of them. */
static void many_labels(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.flow = ARGAND_PROMPT_GROW;
    o.min_rows = o.max_rows = 1;
    o.insets = (ArgandBoxInsets){.left=1,.top=1,.right=1,.bottom=1};
    o.framed = true;
    o.border = argand_border_glyphs(ARGAND_BORDER_ROUNDED);
    static const char digits[] = "0123456789";
    ArgandPromptLabel labels[10];
    for (int i = 0; i < 10; ++i)
        labels[i] = (ArgandPromptLabel){.text={digits + i,1},.anchor=ARGAND_PROMPT_TOP_LEFT,.offset={2 + i,0},.ink={.color={1,2,3,255},.alpha=1}};
    o.labels = labels;
    o.label_count = 10;
    Fixture f = fixture(&o,0,20);
    for (int i = 0; i < 10; ++i) labels[i].text = (ArgandByteView){"z",1};   /* The prompt's copy is unchanged. */
    f.now = 1;
    CHECK(argand_prompt_draft(f.tree,f.prompt,TEXT("a"),1) == ARGAND_RESULT_OK);
    publish(&f,40,10);
    for (int i = 0; i < 10; ++i) {
        const char want[2] = {digits[i],0};
        CHECK(glyph_is(cell(&f,2 + i,5),want));
    }
    /* A count with no labels is refused. */
    ArgandPromptOptions none = o;
    none.editor = f.editor;
    none.labels = NULL;
    CHECK(argand_prompt_set(f.tree,f.prompt,&none) == ARGAND_RESULT_INVALID_ARGUMENT);
    destroy(&f);

    /* The same ten labels from a scene document: they draw as one run of digits. */
    char doc[2048];
    int at = snprintf(doc,sizeof doc,"{\"op\":\"prompt\",\"id\":\"p\",\"framed\":true,\"insets\":{\"left\":1,\"top\":1,\"right\":1,\"bottom\":1},"
                                     "\"labels\":[");
    for (int i = 0; i < 10; ++i)
        at += snprintf(doc + at,sizeof doc - (size_t)at,"%s{\"text\":\"%d\",\"offset\":{\"x\":%d,\"y\":0},\"ink\":{\"color\":\"#ffffff\",\"alpha\":1}}",
                       i ? "," : "",i,2 + i);
    snprintf(doc + at,sizeof doc - (size_t)at,"]}");
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL,NULL,&scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    const ArgandResult accepted = argand_scene_command(scene,(ArgandByteView){doc,strlen(doc)});
    if (accepted != ARGAND_RESULT_OK) fprintf(stderr,"scene refused: %s\n",argand_scene_error(scene));
    CHECK(accepted == ARGAND_RESULT_OK);
    const ArgandFrame *view;
    CHECK(argand_scene_advance(scene,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK && argand_scene_render(scene,(ArgandCellSize){30,6},&view) == ARGAND_RESULT_OK);
    int runs = 0;
    for (int32_t y = 0; y < 6; ++y)
        for (int32_t x = 0; x + 9 < 30; ++x) {
            int k = 0;
            for (; k < 10; ++k) {
                ArgandCellView c;
                CHECK(argand_frame_cell(view,(ArgandCellPoint){x + k,y},&c) == ARGAND_RESULT_OK);
                if (c.glyph.count != 1 || c.glyph.data[0] != digits[k]) break;
            }
            runs += k == 10;
        }
    CHECK(runs == 1);
    argand_scene_destroy(scene);
}

int main(void)
{
    modal_host();
    show_modes();
    layout_options();
    ArgandPromptOptions bad = argand_prompt_options_default();
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_prompt_mount(tree,(ArgandNodeId){0},focusable,&bad,&node) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    effects_follow_the_frame();
    effect_policies();
    presentation();
    many_labels();
    puts("prompt consumer: ok");
    return 0;
}
