#include <argand/focus.h>
#include <argand/notification.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"status_area consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define TEXT(s) ((ArgandByteView){(s),sizeof(s)-1})

static const ArgandMountOptions display = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandMountOptions interactive = {.enabled=true,.focusable=true,.hit_testable=true};
static const ArgandRgba ground = {17,16,24,255}, ink = {113,194,188,255};

typedef struct Fixture { ArgandTree *tree; ArgandNodeId area; ArgandTimeUs now; } Fixture;

static void publish(Fixture *f)
{
    CHECK(argand_tree_tick(f->tree,f->now,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(f->tree,(ArgandCellSize){40,12}) == ARGAND_RESULT_OK);
}

/* An area of 30 x 5 at (2, 3). */
static Fixture fixture(const ArgandStatusAreaOptions *options)
{
    Fixture f = {0};
    ArgandNodeId root, slot;
    const ArgandPanelOptions screen = {.fill = ground};
    CHECK(argand_tree_create(NULL,&f.tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(f.tree,(ArgandNodeId){0},display,&screen,&root) == ARGAND_RESULT_OK);
    const ArgandBoxLayout place = {.kind=ARGAND_BOX_LAYOUT_STACK,.padding={.left=2,.top=3,.right=0,.bottom=0},.gap=0,.horizontal=ARGAND_ALIGN_START,.vertical=ARGAND_ALIGN_START,
                                   .fallback={.columns={.min=30,.max=30,.bounded=true},.rows={.min=5,.max=5,.bounded=true},.grow_columns=false,.grow_rows=false},.items=NULL,.item_count=0};
    CHECK(argand_box_layout_mount(f.tree,root,display,&place,&slot) == ARGAND_RESULT_OK);
    CHECK(argand_status_area_mount(f.tree,slot,interactive,options,&f.area) == ARGAND_RESULT_OK);
    publish(&f);
    return f;
}

static ArgandCellView cell(const Fixture *f, int32_t x, int32_t y)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(argand_tree_frame(f->tree),(ArgandCellPoint){x,y},&view) == ARGAND_RESULT_OK);
    return view;
}

static bool glyph_is(ArgandCellView v, const char *s) { return v.glyph.count == strlen(s) && !memcmp(v.glyph.data,s,v.glyph.count); }
static uint8_t mix(uint8_t a, uint8_t b, double t) { return (uint8_t)floor(a + (b - a) * t + .5); }

static ArgandStatusMessage text(const char *s, ArgandStatusMode mode, ArgandTimeUs duration)
{
    return (ArgandStatusMessage){.text = {s,strlen(s)}, .mode = mode, .duration_us = duration};
}

static ArgandStatusRecord record(const Fixture *f, uint64_t id)
{
    ArgandStatusRecord r;
    CHECK(argand_status_record(f->tree,f->area,id,&r) == ARGAND_RESULT_OK);
    return r;
}

/* A queue shows one message at a time, highest priority first among the
 * ready ones, waits the gap after each, and starts dwell when shown. */
static void queue(void)
{
    ArgandStatusAreaOptions o = {.layout = ARGAND_STATUS_QUEUE, .gap_us = 300000, .text = {.color=ink,.alpha=1}};
    Fixture f = fixture(&o);
    uint64_t a, b, c;
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("a"), .duration_us = 400000},&a) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("b"), .duration_us = 100000},&b) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("c"), .priority = 9, .dwell_per_cluster_us = 10,
                                                                  .min_duration_us = 200000, .max_duration_us = 900000},&c) == ARGAND_RESULT_OK);
    CHECK(record(&f,a).state == ARGAND_STATUS_SHOWN && record(&f,c).duration_us == 200000);
    f.now = 750000;
    publish(&f);
    CHECK(record(&f,a).state == ARGAND_STATUS_EXPIRED);
    CHECK(record(&f,c).state == ARGAND_STATUS_SHOWN && record(&f,c).shown_at == 700000);
    CHECK(record(&f,b).state == ARGAND_STATUS_QUEUED);
    CHECK(glyph_is(cell(&f,2,3),"c"));
    /* Count coalescing keeps one record. */
    ArgandStatusMessage repeat = text("again",ARGAND_STATUS_STATIC,0);
    repeat.key = TEXT("k");
    repeat.coalesce = ARGAND_STATUS_COALESCE_COUNT;
    uint64_t r1, r2;
    CHECK(argand_status_post(f.tree,f.area,&repeat,&r1) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&repeat,&r2) == ARGAND_RESULT_OK);
    CHECK(r1 == r2 && record(&f,r1).occurrences == 2);
    /* An unacknowledged important message cannot be replaced. */
    ArgandStatusMessage important = text("keep",ARGAND_STATUS_STATIC,0);
    important.id = 77;
    important.important = true;
    CHECK(argand_status_post(f.tree,f.area,&important,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&important,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_status_acknowledge(f.tree,f.area,77) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&important,NULL) == ARGAND_RESULT_OK);
    argand_tree_destroy(f.tree);
}

/* Mixed fill and frame; a marquee scrolls by speed; a fade eases in. */
static void motion(void)
{
    ArgandStatusAreaOptions o = {.fill = {.color={18,32,40,255},.alpha=.5}, .framed = true, .border = argand_border_glyphs(ARGAND_BORDER_DOUBLE),
                                 .border_ink = {.color=ink,.alpha=.7}, .speed_x = 10, .fade_us = 400000, .text = {.color=ink,.alpha=1}};
    Fixture f = fixture(&o);
    const char *wide = "0123456789abcdefghijklmnopqrstuvwxyz";
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = {wide,strlen(wide)}, .mode = ARGAND_STATUS_HORIZONTAL},
                             NULL) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("fade"), .mode = ARGAND_STATUS_FADE},NULL) == ARGAND_RESULT_OK);
    publish(&f);
    CHECK(cell(&f,3,6).glyph.count == 0);  /* The fade starts transparent. */
    f.now = 500000;
    publish(&f);
    /* Frame at (2,3), text inside it at (3,4). 0.5 s at 10 cells per
     * second scrolls five clusters. */
    CHECK(glyph_is(cell(&f,2,3),"\xe2\x95\x94"));
    const ArgandRgba bg = {mix(17,18,.5),mix(16,32,.5),mix(24,40,.5),255};
    const ArgandCellView frame = cell(&f,2,3);
    CHECK(frame.style.background.red == bg.red && frame.style.background.green == bg.green);
    CHECK(frame.style.foreground.red == mix(bg.red,ink.red,.7));
    CHECK(glyph_is(cell(&f,3,4),"5"));
    /* The marquee still counts its wrapped rows (36 clusters in 28 columns). */
    const ArgandCellView faded = cell(&f,3,6);
    CHECK(glyph_is(faded,"f") && faded.style.foreground.red == ink.red);
    argand_tree_destroy(f.tree);
}

static void actions(void)
{
    ArgandStatusAreaOptions o = {.text = {.color=ink,.alpha=1}, .action = {.fill={.color={39,67,61,255},.alpha=.78},.border={.color=ink,.alpha=.9},.label={.color=ink,.alpha=1}},
                                 .action_used = {.fill={.color={23,38,43,255},.alpha=.78},.border={.color=ink,.alpha=.4},.label={.color=ink,.alpha=.45}},
                                 .action_border = argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
    Fixture f = fixture(&o);
    static const ArgandStatusAction buttons[] = {{.id=4,.label={"Go",2},.value=2.5,.dismiss=false},{.id=5,.label={"Stop",4},.value=-1,.dismiss=true}};
    ArgandStatusMessage m = text("Pick one",ARGAND_STATUS_POP,0);
    m.actions = buttons;
    m.action_count = 2;
    uint64_t id;
    CHECK(argand_status_post(f.tree,f.area,&m,&id) == ARGAND_RESULT_OK);
    publish(&f);
    /* Text on row 3, buttons below: "Go" is 6 x 3 at (2, 4), "Stop" 8 x 3 at (9, 4). */
    CHECK(glyph_is(cell(&f,2,4),"\xe2\x95\xad") && glyph_is(cell(&f,3,5),"G") && glyph_is(cell(&f,10,5),"S"));
    const ArgandEvent down = {.kind = ARGAND_EVENT_POINTER_DOWN, .data.pointer = {.id = 1, .position = {3,5},
                              .button = ARGAND_BUTTON_PRIMARY, .pressed = ARGAND_BUTTON_PRIMARY, .has_position = true}};
    ArgandDispatchResult out;
    CHECK(argand_tree_dispatch(f.tree,&down,(ArgandByteView){0},NULL,&out) == ARGAND_RESULT_OK && out.consumed);
    ArgandEventIntentView intent;
    ArgandStatusEvent event;
    CHECK(argand_tree_peek_event_intent(f.tree,&intent) && argand_status_event_decode(intent,&event) == ARGAND_RESULT_OK);
    CHECK(event.message == id && event.action == 4 && event.value == 2.5);
    argand_tree_pop_intent(f.tree);
    publish(&f);
    CHECK(cell(&f,3,5).style.foreground.red == mix(cell(&f,3,5).style.background.red,ink.red,.45));
    argand_tree_destroy(f.tree);
}

static bool key(Fixture *f, uint32_t which)
{
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    const ArgandEvent press = {.kind = ARGAND_EVENT_KEY, .at = f->now, .data.key = {.key = which, .state = ARGAND_KEY_PRESS}};
    ArgandDispatchResult out;
    CHECK(argand_tree_dispatch(f->tree,&press,(ArgandByteView){0},&policy,&out) == ARGAND_RESULT_OK);
    publish(f);
    return out.consumed;
}

static bool on_button(const Fixture *f, int32_t x, int32_t y, int32_t columns)
{
    ArgandFocusStop stop;
    return argand_tree_focus_stop(f->tree,NULL,&stop) && stop.bounds.origin.x == x && stop.bounds.origin.y == y && stop.bounds.size.columns == (uint32_t)columns;
}

static uint64_t chosen(Fixture *f)
{
    ArgandEventIntentView intent;
    ArgandStatusEvent event;
    if (!argand_tree_peek_event_intent(f->tree,&intent)) return 0;
    CHECK(argand_status_event_decode(intent,&event) == ARGAND_RESULT_OK);
    argand_tree_pop_intent(f->tree);
    return event.action;
}

/* Tab goes over the buttons of the messages, and Enter does what a press does. An area with none is walked past. */
static void by_key(void)
{
    ArgandStatusAreaOptions o = {.text = {.color=ink,.alpha=1}, .action = {.fill={.color={39,67,61,255},.alpha=.78},.border={.color=ink,.alpha=.9},.label={.color=ink,.alpha=1}},
                                 .action_used = {.fill={.color={23,38,43,255},.alpha=.78},.border={.color=ink,.alpha=.4},.label={.color=ink,.alpha=.45}}};
    Fixture f = fixture(&o);
    key(&f,ARGAND_KEY_TAB);
    CHECK(!argand_tree_focus(f.tree).tree);
    ArgandStatusMessage m = text("Only words",ARGAND_STATUS_POP,0);
    uint64_t words, id;
    CHECK(argand_status_post(f.tree,f.area,&m,&words) == ARGAND_RESULT_OK);
    publish(&f);
    key(&f,ARGAND_KEY_TAB);
    CHECK(!argand_tree_focus(f.tree).tree);
    CHECK(argand_status_dismiss(f.tree,f.area,words) == ARGAND_RESULT_OK);
    static const ArgandStatusAction buttons[] = {{.id=4,.label={"Go",2},.value=2.5,.dismiss=false},{.id=5,.label={"Stop",4},.value=-1,.dismiss=true}};
    m = text("Pick one",ARGAND_STATUS_POP,0);
    m.actions = buttons;
    m.action_count = 2;
    CHECK(argand_status_post(f.tree,f.area,&m,&id) == ARGAND_RESULT_OK);
    publish(&f);
    CHECK(key(&f,ARGAND_KEY_TAB) && on_button(&f,0,1,6) && !chosen(&f));
    CHECK(key(&f,ARGAND_KEY_TAB) && on_button(&f,7,1,8));
    CHECK(key(&f,ARGAND_KEY_TAB) && on_button(&f,0,1,6));
    CHECK(key(&f,ARGAND_KEY_ENTER) && chosen(&f) == 4);
    /* One that was pressed is none any more. */
    CHECK(key(&f,ARGAND_KEY_TAB) && on_button(&f,7,1,8) && key(&f,ARGAND_KEY_TAB) && on_button(&f,7,1,8));
    CHECK(key(&f,ARGAND_KEY_ENTER) && chosen(&f) == 5);
    ArgandFocusStop stop;
    CHECK(!argand_tree_focus_stop(f.tree,NULL,&stop));
    argand_tree_destroy(f.tree);
    puts("by key: the buttons of a message are reached and pressed, and an area without any is walked past");
}

/* A wait sequence longer than a glyph pattern, mixed over the cell. */
static void wait_sequence(void)
{
    ArgandTree *tree;
    ArgandNodeId root, node;
    const ArgandPanelOptions screen = {.fill = ground};
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},display,&screen,&root) == ARGAND_RESULT_OK);
    char frames[] = "0123456789ABCDEF";
    const ArgandWaitOptions o = {.phase_us = 70000, .sequence = {frames,16}, .ink = ink, .ink_alpha = .5};
    CHECK(argand_wait_mount(tree,root,display,o,&node) == ARGAND_RESULT_OK);
    frames[0] = 'X';                    /* The sequence is copied. */
    CHECK(argand_tree_tick(tree,70000 * 13 + 1,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){1,1}) == ARGAND_RESULT_OK);
    ArgandCellView v;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&v) == ARGAND_RESULT_OK);
    CHECK(glyph_is(v,"D") && v.style.foreground.green == mix(16,ink.green,.5));
    CHECK(argand_tree_tick(tree,70000 * 16,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){1,1}) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&v) == ARGAND_RESULT_OK && glyph_is(v,"0"));
    const ArgandWaitOptions wide = {.sequence = TEXT("a\xe7\x95\x8c")};
    CHECK(argand_wait_set(tree,node,wide) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

/* The limits are the options': past 48 messages a full area forgets the oldest finished one, and refuses only when
 * all it keeps are live; actions and key bytes follow their settings. */
static void limits(void)
{
    ArgandStatusAreaOptions o = {.text = {.color=ink,.alpha=1}};
    Fixture f = fixture(&o);
    uint64_t first = 0, id = 0;
    for (int i = 0; i < 200; ++i) {
        CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("tick"), .duration_us = 1000},&id) == ARGAND_RESULT_OK);
        if (!i) first = id;
        f.now += 2000;
        publish(&f);
    }
    ArgandStatusRecord r;
    CHECK(argand_status_record(f.tree,f.area,first,&r) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_status_record(f.tree,f.area,id,&r) == ARGAND_RESULT_OK && r.state == ARGAND_STATUS_EXPIRED);
    /* Live messages are never forgotten: 48 that never expire fill it. */
    for (int i = 0; i < ARGAND_STATUS_MAX_MESSAGES; ++i)
        CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("stay")},NULL) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("one more")},NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    o.max_messages = 100;
    CHECK(argand_status_area_set(f.tree,f.area,&o) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&(ArgandStatusMessage){.text = TEXT("one more")},NULL) == ARGAND_RESULT_OK);
    const ArgandStatusAction five[] = {{.id=1,.label=TEXT("a")},{.id=2,.label=TEXT("b")},{.id=3,.label=TEXT("c")},
                                       {.id=4,.label=TEXT("d")},{.id=5,.label=TEXT("e")}};
    ArgandStatusMessage asking = {.text = TEXT("pick"), .actions = five, .action_count = 5};
    CHECK(argand_status_post(f.tree,f.area,&asking,NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    o.max_actions = 5;
    CHECK(argand_status_area_set(f.tree,f.area,&o) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&asking,NULL) == ARGAND_RESULT_OK);
    char key[100];
    memset(key,'k',sizeof key);
    ArgandStatusMessage keyed = {.text = TEXT("keyed"), .key = {key,ARGAND_STATUS_MAX_KEY_BYTES + 1}};
    CHECK(argand_status_post(f.tree,f.area,&keyed,NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    keyed.key.count = ARGAND_STATUS_MAX_KEY_BYTES;
    CHECK(argand_status_post(f.tree,f.area,&keyed,NULL) == ARGAND_RESULT_OK);
    o.max_key_bytes = sizeof key;
    CHECK(argand_status_area_set(f.tree,f.area,&o) == ARGAND_RESULT_OK);
    keyed.key.count = sizeof key;
    keyed.coalesce = ARGAND_STATUS_COALESCE_COUNT;
    uint64_t k1, k2;
    CHECK(argand_status_post(f.tree,f.area,&keyed,&k1) == ARGAND_RESULT_OK);
    CHECK(argand_status_post(f.tree,f.area,&keyed,&k2) == ARGAND_RESULT_OK && k1 == k2);
    argand_tree_destroy(f.tree);
}

static uint64_t post(const Fixture *f, const char *s, ArgandResult expected)
{
    const ArgandStatusMessage m = text(s,ARGAND_STATUS_STATIC,0);
    uint64_t id = 0;
    CHECK(argand_status_post(f->tree,f->area,&m,&id) == expected);
    return id;
}

/* An area of the stock limit holds 48 messages. One more takes the place of the oldest that has finished, expired
 * or dismissed, and the rest keep the order they came in; only live messages, and important ones not yet
 * acknowledged, fill it. A board that announces for ever, dismissing each announcement as the next comes, never
 * runs out. */
static void long_life(void)
{
    const ArgandStatusAreaOptions o = {.text = {.color=ink,.alpha=1}};
    Fixture f = fixture(&o);
    ArgandStatusRecord r;
    const uint64_t a = post(&f,"A",ARGAND_RESULT_OK), x = post(&f,"X",ARGAND_RESULT_OK), c = post(&f,"C",ARGAND_RESULT_OK);
    CHECK(argand_status_dismiss(f.tree,f.area,x) == ARGAND_RESULT_OK);
    for (int i = 3; i < 48; ++i) CHECK(argand_status_dismiss(f.tree,f.area,post(&f,"gone",ARGAND_RESULT_OK)) == ARGAND_RESULT_OK);
    const uint64_t d = post(&f,"D",ARGAND_RESULT_OK);     /* the 49th, in the place X had */
    CHECK(argand_status_record(f.tree,f.area,x,&r) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(record(&f,a).state == ARGAND_STATUS_SHOWN && record(&f,c).state == ARGAND_STATUS_SHOWN && record(&f,d).state == ARGAND_STATUS_SHOWN);
    publish(&f);
    CHECK(glyph_is(cell(&f,2,3),"A") && glyph_is(cell(&f,2,4),"C") && glyph_is(cell(&f,2,5),"D"));
    uint64_t last = d;
    for (int i = 0; i < 200; ++i) {
        const uint64_t next = post(&f,"next",ARGAND_RESULT_OK);
        CHECK(argand_status_dismiss(f.tree,f.area,last) == ARGAND_RESULT_OK);
        last = next;
    }
    CHECK(record(&f,a).state == ARGAND_STATUS_SHOWN && record(&f,last).state == ARGAND_STATUS_SHOWN);
    argand_tree_destroy(f.tree);

    /* 48 live messages: one more is refused until one of them is dismissed. */
    f = fixture(&o);
    const uint64_t first = post(&f,"live",ARGAND_RESULT_OK);
    for (int i = 1; i < 48; ++i) post(&f,"live",ARGAND_RESULT_OK);
    post(&f,"one more",ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_status_dismiss(f.tree,f.area,first) == ARGAND_RESULT_OK);
    post(&f,"one more",ARGAND_RESULT_OK);
    argand_tree_destroy(f.tree);

    /* 48 important messages that have expired keep their places until one is acknowledged. */
    f = fixture(&o);
    ArgandStatusMessage urgent = text("urgent",ARGAND_STATUS_STATIC,100000);
    urgent.important = true;
    uint64_t oldest = 0, id = 0;
    for (int i = 0; i < 48; ++i) {
        CHECK(argand_status_post(f.tree,f.area,&urgent,&id) == ARGAND_RESULT_OK);
        if (!i) oldest = id;
    }
    f.now = 200000;
    publish(&f);
    CHECK(record(&f,oldest).state == ARGAND_STATUS_EXPIRED);
    post(&f,"later",ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_status_acknowledge(f.tree,f.area,oldest) == ARGAND_RESULT_OK);
    post(&f,"later",ARGAND_RESULT_OK);
    CHECK(argand_status_record(f.tree,f.area,oldest,&r) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_tree_destroy(f.tree);
}

int main(void)
{
    queue();
    limits();
    motion();
    actions();
    by_key();
    wait_sequence();
    long_life();
    puts("status_area consumer: ok");
    return 0;
}
