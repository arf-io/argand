#include <argand/input.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Input consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define BYTES(value) ((ArgandByteView){value,sizeof(value)-1})

static ArgandInputRead read_input(ArgandInputDecoder *decoder, ArgandTimeUs time, ArgandByteView bytes,
                                  ArgandInputStatus expected)
{
    ArgandInputRead out;
    CHECK(argand_input_read(decoder,bytes,time,&out) == ARGAND_RESULT_OK);
    CHECK(out.status == expected);
    CHECK(out.consumed <= bytes.count);
    if (expected == ARGAND_INPUT_READY) CHECK(argand_event_validate(&out.event) == ARGAND_RESULT_OK);
    return out;
}

static ArgandInputRead complete(ArgandInputDecoder *decoder, ArgandTimeUs time, ArgandByteView bytes,
                                ArgandInputStatus expected)
{
    const ArgandInputRead out = read_input(decoder,time,bytes,expected);
    CHECK(out.consumed == bytes.count);
    return out;
}

static void equal_text(ArgandByteView actual, ArgandByteView expected)
{
    CHECK(actual.count == expected.count);
    CHECK(!expected.count || memcmp(actual.data,expected.data,expected.count) == 0);
}

static void key(ArgandInputRead out, uint32_t id, uint32_t mods, ArgandKeyState state, ArgandByteView text)
{
    CHECK(out.status == ARGAND_INPUT_READY && out.event.kind == ARGAND_EVENT_KEY);
    CHECK(out.event.data.key.key == id && out.event.data.key.modifiers == mods);
    CHECK(out.event.data.key.state == state);
    equal_text(out.key_text,text);
}

static void fragments(ArgandInputDecoder *decoder, ArgandByteView input, size_t split, ArgandInputRead *out)
{
    if (split)
        complete(decoder,3,(ArgandByteView){input.data,split},ARGAND_INPUT_PENDING);
    *out = complete(decoder,4,(ArgandByteView){input.data + split,input.count - split},ARGAND_INPUT_READY);
    CHECK(out->event.at == 4);
}

static void fragmented_keyboard_and_paste(void)
{
    const struct {
        ArgandByteView bytes;
        uint32_t key, modifiers;
        ArgandKeyState state;
        ArgandByteView text;
        ArgandKeyboardProtocol protocol;
    } samples[] = {
        {BYTES("é"),0xe9,0,ARGAND_KEY_PRESS,BYTES("é")},
        {BYTES("界"),0x754c,0,ARGAND_KEY_PRESS,BYTES("界")},
        {BYTES("🙂"),0x1f642,0,ARGAND_KEY_PRESS,BYTES("🙂")},
        {BYTES("\x1b" "界"),0x754c,ARGAND_MOD_ALT,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[1;6A"),ARGAND_KEY_UP,ARGAND_MOD_CONTROL|ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b" "OR"),ARGAND_KEY_F3,0,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[24~"),ARGAND_KEY_F12,0,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[Z"),ARGAND_KEY_TAB,ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[1;9D"),ARGAND_KEY_LEFT,ARGAND_MOD_META,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[27;3;120~"),'x',ARGAND_MOD_ALT,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[1;2R"),ARGAND_KEY_F3,ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[97;9u"),'a',ARGAND_MOD_META,ARGAND_KEY_PRESS,{0}},
        {BYTES("\x1b[97;6:2u"),'a',ARGAND_MOD_SHIFT|ARGAND_MOD_CONTROL,ARGAND_KEY_REPEAT,{0},ARGAND_KEYBOARD_KITTY},
        {BYTES("\x1b[1;9:3A"),ARGAND_KEY_UP,ARGAND_MOD_SUPER,ARGAND_KEY_RELEASE,{0},ARGAND_KEYBOARD_KITTY},
        {BYTES("\x1b[1;9A"),ARGAND_KEY_UP,ARGAND_MOD_SUPER,ARGAND_KEY_PRESS,{0},ARGAND_KEYBOARD_KITTY},
        {BYTES("\x1b[97;1:2u"),'a',0,ARGAND_KEY_REPEAT,{0},ARGAND_KEYBOARD_KITTY},
        {BYTES("\x1b[97:65:97;2;65:769u"),'a',ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,BYTES("A\xcc\x81"),ARGAND_KEYBOARD_KITTY},
        {BYTES("\x1b[97;66u"),'a',ARGAND_MOD_CAPS_LOCK|ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,{0},ARGAND_KEYBOARD_KITTY}
    };
    for (size_t i = 0; i < sizeof(samples)/sizeof(samples[0]); ++i) {
        for (size_t split = 0; split < samples[i].bytes.count; ++split) {
            ArgandInputDecoder *decoder;
            const ArgandInputOptions options = {.escape_delay=25000,.paste_limit=1024,.keyboard=samples[i].protocol};
            CHECK(argand_input_create(NULL,&options,&decoder) == ARGAND_RESULT_OK);
            ArgandInputRead out;
            fragments(decoder,samples[i].bytes,split,&out);
            key(out,samples[i].key,samples[i].modifiers,samples[i].state,samples[i].text);
            argand_input_destroy(decoder);
        }
    }

    const ArgandByteView paste = BYTES("\x1b[200~é\0\r\n\x1b[20\x1b[201~");
    const ArgandByteView content = BYTES("é\0\r\n\x1b[20");
    for (size_t split = 0; split < paste.count; ++split) {
        ArgandInputDecoder *decoder;
        CHECK(argand_input_create(NULL,NULL,&decoder) == ARGAND_RESULT_OK);
        ArgandInputRead out;
        fragments(decoder,paste,split,&out);
        CHECK(out.event.kind == ARGAND_EVENT_PASTE && !out.key_text.count);
        equal_text(out.event.data.text,content);
        argand_input_destroy(decoder);
    }
    ArgandInputDecoder *decoder;
    const ArgandInputOptions kitty = {.escape_delay=25000,.paste_limit=1024,.keyboard=ARGAND_KEYBOARD_KITTY};
    CHECK(argand_input_create(NULL,&kitty,&decoder) == ARGAND_RESULT_OK);
    for (size_t i = 0; i + 1 < paste.count; ++i)
        complete(decoder,20,(ArgandByteView){paste.data+i,1},ARGAND_INPUT_PENDING);
    const ArgandInputRead out = complete(decoder,20,(ArgandByteView){paste.data+paste.count-1,1},ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_PASTE);
    equal_text(out.event.data.text,content);
    const ArgandInputRead text = complete(decoder,21,BYTES("\x1b[0;;229:769u"),ARGAND_INPUT_READY);
    CHECK(text.event.kind == ARGAND_EVENT_TEXT);
    equal_text(text.event.data.text,BYTES("å\xcc\x81"));
    complete(decoder,22,BYTES("\x1b[1;2R"),ARGAND_INPUT_DISCARDED);
    argand_input_destroy(decoder);
}

static void time_and_input_recovery(void)
{
    const ArgandInputOptions options = {.escape_delay=10,.paste_limit=4,.keyboard=ARGAND_KEYBOARD_XTERM};
    ArgandInputDecoder *decoder;
    CHECK(argand_input_create(NULL,&options,&decoder) == ARGAND_RESULT_OK);
    complete(decoder,100,BYTES("\x1b"),ARGAND_INPUT_PENDING);
    ArgandTimeUs deadline;
    CHECK(argand_input_deadline(decoder,&deadline) && deadline == 110);
    complete(decoder,109,(ArgandByteView){0},ARGAND_INPUT_PENDING);
    ArgandInputRead out = read_input(decoder,110,BYTES("A"),ARGAND_INPUT_READY);
    key(out,ARGAND_KEY_ESCAPE,0,ARGAND_KEY_PRESS,(ArgandByteView){0});
    CHECK(!out.consumed && out.event.at == 100 && !argand_input_deadline(decoder,&deadline));
    key(complete(decoder,110,BYTES("A"),ARGAND_INPUT_READY),'a',ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,BYTES("A"));
    CHECK(argand_input_read(decoder,BYTES("a"),109,&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(out.event.data.key.key == ARGAND_KEY_ESCAPE);
    key(complete(decoder,111,BYTES("\x03"),ARGAND_INPUT_READY),'c',ARGAND_MOD_CONTROL,ARGAND_KEY_PRESS,(ArgandByteView){0});
    key(complete(decoder,111,BYTES("\0"),ARGAND_INPUT_READY),' ',ARGAND_MOD_CONTROL,ARGAND_KEY_PRESS,(ArgandByteView){0});
    complete(decoder,111,BYTES("\xc2"),ARGAND_INPUT_PENDING);
    out = read_input(decoder,111,BYTES("z"),ARGAND_INPUT_DISCARDED);
    CHECK(!out.consumed);
    key(complete(decoder,111,BYTES("z"),ARGAND_INPUT_READY),'z',0,ARGAND_KEY_PRESS,BYTES("z"));

    complete(decoder,111,BYTES("\x1b[42949672960;2A"),ARGAND_INPUT_DISCARDED);
    complete(decoder,111,BYTES("\x1b[2:8u"),ARGAND_INPUT_DISCARDED);
    complete(decoder,111,BYTES("\x1b]some terminal response\x1b"),ARGAND_INPUT_PENDING);
    complete(decoder,111,BYTES("\\"),ARGAND_INPUT_DISCARDED);
    complete(decoder,111,BYTES("\x1b[200~abcde\x1b[201~"),ARGAND_INPUT_DISCARDED);
    complete(decoder,111,BYTES("\x1b[200~\xff\x1b[201~"),ARGAND_INPUT_DISCARDED);
    out = complete(decoder,111,BYTES("\x1b[200~1234\x1b[201~"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_PASTE);
    equal_text(out.event.data.text,BYTES("1234"));

    char long_parameter[66];
    memset(long_parameter,'1',sizeof(long_parameter));
    complete(decoder,111,BYTES("\x1b["),ARGAND_INPUT_PENDING);
    complete(decoder,111,(ArgandByteView){long_parameter,sizeof(long_parameter)},ARGAND_INPUT_PENDING);
    complete(decoder,111,BYTES("D"),ARGAND_INPUT_DISCARDED);
    key(complete(decoder,111,BYTES("p"),ARGAND_INPUT_READY),'p',0,ARGAND_KEY_PRESS,BYTES("p"));
    CHECK(argand_input_expect_cursor_report(decoder,true) == ARGAND_RESULT_OK);
    out = complete(decoder,111,BYTES("\x1b[O"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_HOST_CANCEL && out.event.data.reason == ARGAND_CANCEL_FOCUS_LOSS);
    complete(decoder,111,BYTES("\x1b[1;2R"),ARGAND_INPUT_DISCARDED);
    key(complete(decoder,111,BYTES("\x1b[1;2R"),ARGAND_INPUT_READY),
        ARGAND_KEY_F3,ARGAND_MOD_SHIFT,ARGAND_KEY_PRESS,(ArgandByteView){0});
    complete(decoder,111,BYTES("\x1b[1;9:2A"),ARGAND_INPUT_DISCARDED);
    argand_input_destroy(decoder);
}

static void mouse_resize_and_cancel(void)
{
    const ArgandByteView click = BYTES("\x1b[<12;2147483648;1M");
    for (size_t split = 0; split < click.count; ++split) {
        ArgandInputDecoder *decoder;
        CHECK(argand_input_create(NULL,NULL,&decoder) == ARGAND_RESULT_OK);
        ArgandInputRead out;
        fragments(decoder,click,split,&out);
        const ArgandPointerInput p = out.event.data.pointer;
        CHECK(out.event.kind == ARGAND_EVENT_POINTER_DOWN && p.position.x == INT32_MAX && !p.position.y);
        CHECK(p.button == ARGAND_BUTTON_PRIMARY && p.pressed == ARGAND_BUTTON_PRIMARY &&
              p.modifiers == (ARGAND_MOD_SHIFT|ARGAND_MOD_ALT) && p.has_position);
        argand_input_destroy(decoder);
    }

    ArgandInputDecoder *decoder;
    CHECK(argand_input_create(NULL,NULL,&decoder) == ARGAND_RESULT_OK);
    ArgandInputRead out = complete(decoder,12,BYTES("\x1b[<0;2;3M"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_POINTER_DOWN);
    out = complete(decoder,12,BYTES("\x1b[<130;3;3M"),ARGAND_INPUT_READY);
    CHECK(out.event.data.pointer.pressed == (ARGAND_BUTTON_PRIMARY|ARGAND_BUTTON_10));
    out = complete(decoder,12,BYTES("\x1b[<48;3;4M"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_POINTER_MOVE && !out.event.data.pointer.button);
    CHECK(out.event.data.pointer.pressed == (ARGAND_BUTTON_PRIMARY|ARGAND_BUTTON_10));
    CHECK(out.event.data.pointer.modifiers == ARGAND_MOD_CONTROL);
    out = complete(decoder,12,BYTES("\x1b[<70;3;4M"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_WHEEL && out.event.data.wheel.dx == -1 &&
          !out.event.data.wheel.dy && out.event.data.wheel.modifiers == ARGAND_MOD_SHIFT);
    out = complete(decoder,12,BYTES("\x1b[<65;3;4M"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_WHEEL && out.event.data.wheel.dy == 1);
    complete(decoder,12,BYTES("\x1b[<0;0;4m"),ARGAND_INPUT_DISCARDED);
    out = complete(decoder,12,BYTES("\x1b[<0;3;4m"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_POINTER_UP && out.event.data.pointer.pressed == ARGAND_BUTTON_10);
    out = complete(decoder,12,BYTES("\x1b[8;22;81t"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_RESIZE && out.event.data.resize.rows == 22 &&
          out.event.data.resize.columns == 81);
    out = complete(decoder,12,BYTES("\x1b[O"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_HOST_CANCEL && out.event.data.reason == ARGAND_CANCEL_FOCUS_LOSS);
    complete(decoder,12,BYTES("\x1b[<130;3;3m"),ARGAND_INPUT_DISCARDED);
    out = complete(decoder,12,BYTES("\x1b[<35;3;4M"),ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_POINTER_MOVE && !out.event.data.pointer.pressed);

    complete(decoder,12,BYTES("\x1b[200~partial"),ARGAND_INPUT_PENDING);
    ArgandEvent cancel;
    CHECK(argand_input_cancel(decoder,13,ARGAND_CANCEL_HOST,&cancel) == ARGAND_RESULT_OK);
    CHECK(cancel.kind == ARGAND_EVENT_HOST_CANCEL && cancel.at == 13);
    key(complete(decoder,13,BYTES("a"),ARGAND_INPUT_READY),'a',0,ARGAND_KEY_PRESS,BYTES("a"));
    CHECK(argand_event_validate(&(ArgandEvent){.kind=ARGAND_EVENT_POINTER_UP,
          .data.pointer={.button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY}}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_event_validate(&(ArgandEvent){.kind=ARGAND_EVENT_RESIZE,
          .data.resize={UINT32_MAX,1}}) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_input_destroy(decoder);
}

/* What the terminal says it can do is never an event, and one question answers for every feature. */
static void device_attributes(void)
{
    const struct { ArgandByteView reply; bool clipboard, sixel; } cases[] = {
        {BYTES("\x1b[?62;4;22;52c"),true,true}, {BYTES("\x1b[?52c"),true,false}, {BYTES("\x1b[?1;2c"),false,false},
        {BYTES("\x1b[?62;152;520;44c"),false,false}, {BYTES("\x1b[?c"),false,false}, {BYTES("\x1b[?4;;99999999999c"),false,true},
    };
    const ArgandInputOptions options = {.escape_delay=10,.paste_limit=1024,.keyboard=ARGAND_KEYBOARD_XTERM};
    for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        ArgandInputDecoder *decoder = NULL;
        ArgandTimeUs due;
        bool has = true;
        CHECK(argand_input_create(NULL,&options,&decoder) == ARGAND_RESULT_OK);
        /* An answer nobody asked for says nothing. */
        complete(decoder,5,cases[i].reply,ARGAND_INPUT_DISCARDED);
        CHECK(argand_input_attribute(decoder,52,&has) == ARGAND_TERMINAL_UNASKED && !has && !argand_input_deadline(decoder,&due));
        CHECK(argand_input_expect_attributes(decoder,4) == ARGAND_RESULT_OUT_OF_RANGE);
        CHECK(argand_input_expect_attributes(decoder,100) == ARGAND_RESULT_OK);
        CHECK(argand_input_attribute(decoder,52,&has) == ARGAND_TERMINAL_WAITING && !has);
        CHECK(argand_input_deadline(decoder,&due) && due == 100);
        /* A lone Escape on its way is due first, or last. */
        complete(decoder,6,BYTES("\x1b"),ARGAND_INPUT_PENDING);
        CHECK(argand_input_deadline(decoder,&due) && due == 16);
        key(complete(decoder,16,(ArgandByteView){0},ARGAND_INPUT_READY),ARGAND_KEY_ESCAPE,0,ARGAND_KEY_PRESS,(ArgandByteView){0});
        /* In two pieces, with a key behind it. */
        complete(decoder,20,(ArgandByteView){cases[i].reply.data,3},ARGAND_INPUT_PENDING);
        complete(decoder,21,(ArgandByteView){cases[i].reply.data+3,cases[i].reply.count-3},ARGAND_INPUT_DISCARDED);
        key(complete(decoder,22,BYTES("c"),ARGAND_INPUT_READY),'c',0,ARGAND_KEY_PRESS,BYTES("c"));
        CHECK(argand_input_attribute(decoder,52,&has) == ARGAND_TERMINAL_ANSWERED && has == cases[i].clipboard);
        CHECK(argand_input_attribute(decoder,4,&has) == ARGAND_TERMINAL_ANSWERED && has == cases[i].sixel);
        CHECK(!argand_input_deadline(decoder,&due));
        argand_input_destroy(decoder);
    }
    ArgandInputDecoder *decoder = NULL;
    bool has = true;
    CHECK(argand_input_create(NULL,&options,&decoder) == ARGAND_RESULT_OK);
    CHECK(argand_input_expect_attributes(decoder,100) == ARGAND_RESULT_OK);
    complete(decoder,99,(ArgandByteView){0},ARGAND_INPUT_PENDING);
    CHECK(argand_input_attribute(decoder,52,NULL) == ARGAND_TERMINAL_WAITING);
    complete(decoder,100,(ArgandByteView){0},ARGAND_INPUT_PENDING);
    CHECK(argand_input_attribute(decoder,52,&has) == ARGAND_TERMINAL_SILENT && !has);
    complete(decoder,200,cases[0].reply,ARGAND_INPUT_DISCARDED);       /* Late, and still an answer. */
    CHECK(argand_input_attribute(decoder,52,&has) == ARGAND_TERMINAL_ANSWERED && has);
    argand_input_destroy(decoder);
    CHECK(argand_input_expect_attributes(NULL,1) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_input_attribute(NULL,52,&has) == ARGAND_TERMINAL_UNASKED && !has);
}

/* That the terminal is ready is counted, whole or in pieces, and never an event; nothing else counts. */
static void status_reports(void)
{
    ArgandInputDecoder *decoder = NULL;
    const ArgandInputOptions options = {.escape_delay=10,.paste_limit=1024,.keyboard=ARGAND_KEYBOARD_XTERM};
    CHECK(argand_input_status_reports(NULL) == 0);
    CHECK(argand_input_create(NULL,&options,&decoder) == ARGAND_RESULT_OK && argand_input_status_reports(decoder) == 0);
    complete(decoder,1,BYTES("\x1b[0n"),ARGAND_INPUT_DISCARDED);
    complete(decoder,2,BYTES("\x1b["),ARGAND_INPUT_PENDING);
    complete(decoder,3,BYTES("0n"),ARGAND_INPUT_DISCARDED);
    CHECK(argand_input_status_reports(decoder) == 2);
    key(complete(decoder,4,BYTES("n"),ARGAND_INPUT_READY),'n',0,ARGAND_KEY_PRESS,BYTES("n"));
    complete(decoder,5,BYTES("\x1b[3n"),ARGAND_INPUT_DISCARDED);
    complete(decoder,6,BYTES("\x1b[0;1n"),ARGAND_INPUT_DISCARDED);
    complete(decoder,7,BYTES("\x1b[?0n"),ARGAND_INPUT_DISCARDED);
    CHECK(argand_input_status_reports(decoder) == 2);
    argand_input_destroy(decoder);
}

typedef struct Memory { size_t live; bool fail; } Memory;

static void *allocate(void *context, size_t size, size_t alignment)
{
    (void)alignment;
    Memory *memory = context;
    if (memory->fail) return NULL;
    void *block = malloc(size);
    if (block) ++memory->live;
    return block;
}

static void release(void *context, void *block, size_t size, size_t alignment)
{
    (void)size;
    (void)alignment;
    Memory *memory = context;
    CHECK(memory->live);
    --memory->live;
    free(block);
}

static void paste_allocation_retry(void)
{
    Memory memory = {0,true};
    const ArgandAllocator allocator = {.context=&memory,.allocate=allocate,.release=release};
    const ArgandInputOptions options = {.escape_delay=10,.paste_limit=80,.keyboard=ARGAND_KEYBOARD_XTERM};
    ArgandInputDecoder *decoder = NULL;
    CHECK(argand_input_create(&allocator,&options,&decoder) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(!decoder && !memory.live);
    memory.fail = false;
    CHECK(argand_input_create(&allocator,&options,&decoder) == ARGAND_RESULT_OK);
    char payload[64];
    memset(payload,'a',sizeof(payload));
    complete(decoder,1,BYTES("\x1b[200~"),ARGAND_INPUT_PENDING);
    complete(decoder,1,(ArgandByteView){payload,sizeof(payload)},ARGAND_INPUT_PENDING);
    complete(decoder,1,BYTES("\x1b[20"),ARGAND_INPUT_PENDING);

    memory.fail = true;
    ArgandInputRead out;
    const ArgandByteView tail = BYTES("Q\x1b[201~");
    CHECK(argand_input_read(decoder,tail,1,&out) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(out.consumed == 0 && out.status == ARGAND_INPUT_PENDING && memory.live == 2);
    memory.fail = false;
    out = complete(decoder,1,tail,ARGAND_INPUT_READY);
    CHECK(out.event.kind == ARGAND_EVENT_PASTE && out.event.data.text.count == sizeof(payload) + 5);
    CHECK(memcmp(out.event.data.text.data,payload,sizeof(payload)) == 0);
    CHECK(memcmp(out.event.data.text.data+sizeof(payload),"\x1b[20Q",5) == 0);
    argand_input_destroy(decoder);
    CHECK(!memory.live);
}

int main(void)
{
    fragmented_keyboard_and_paste();
    time_and_input_recovery();
    mouse_resize_and_cancel();
    paste_allocation_retry();
    device_attributes();
    status_reports();
    puts("Fragmented input, UTF-8, keyboard, mouse, paste, terminal answers and allocation retry passed.");
    return EXIT_SUCCESS;
}
