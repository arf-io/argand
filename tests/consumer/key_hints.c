/* What a line of hints says about keys. The lines are those of the Gallery, the exhibits and Argand Stage, and beside each
 * the controls a reader sees in it, written by hand: "the words that are pressed=the key". */
#include <argand/event.h>
#include <argand/focus.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "key hints line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const char *name_of(uint32_t key, char *one)
{
    static const struct { uint32_t key; const char *name; } names[] = {
        {ARGAND_KEY_ESCAPE, "ESC"}, {ARGAND_KEY_ENTER, "ENTER"}, {ARGAND_KEY_TAB, "TAB"}, {ARGAND_KEY_BACKSPACE, "BACKSPACE"}, {ARGAND_KEY_INSERT, "INSERT"},
        {ARGAND_KEY_DELETE, "DELETE"}, {ARGAND_KEY_HOME, "HOME"}, {ARGAND_KEY_END, "END"}, {ARGAND_KEY_PAGE_UP, "PGUP"}, {ARGAND_KEY_PAGE_DOWN, "PGDN"},
        {ARGAND_KEY_UP, "UP"}, {ARGAND_KEY_DOWN, "DOWN"}, {ARGAND_KEY_LEFT, "LEFT"}, {ARGAND_KEY_RIGHT, "RIGHT"}, {' ', "SPACE"}};
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i) if (names[i].key == key) return names[i].name;
    if (key >= ARGAND_KEY_F1 && key <= ARGAND_KEY_F12) { snprintf(one, 8, "F%u", (unsigned)(key - ARGAND_KEY_F1 + 1)); return one; }
    CHECK(key < 128);
    one[0] = (char)key;
    one[1] = 0;
    return one;
}

/* Every hint of the text, "words=KEY" with bars between them. A range is KEY+how many follow. */
static void read_all(const char *text, char *out, size_t room)
{
    ArgandKeyHint hints[24];
    size_t count = 0, at = 0;
    CHECK(argand_key_hints((ArgandByteView){text, strlen(text)}, hints, 24, &count) == ARGAND_RESULT_OK && count <= 24);
    out[0] = 0;
    for (size_t i = 0; i < count; ++i) {
        char one[8], more[16] = "";
        const ArgandKeyHint h = hints[i];
        CHECK(h.begin < h.end && h.end <= strlen(text) && (!i || h.begin >= hints[i - 1].end));
        CHECK(argand_event_validate(&(ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {h.key, h.modifiers, ARGAND_KEY_PRESS}}) == ARGAND_RESULT_OK);
        if (h.more) snprintf(more, sizeof more, "+%u", (unsigned)h.more);
        at += (size_t)snprintf(out + at, room - at, "%s%.*s=%s%s%s%s%s", i ? "|" : "", (int)(h.end - h.begin), text + h.begin, h.modifiers & ARGAND_MOD_CONTROL ? "^" : "",
                               h.modifiers & ARGAND_MOD_ALT ? "alt-" : "", h.modifiers & ARGAND_MOD_SHIFT ? "shift-" : "", name_of(h.key, one), more);
        CHECK(at < room);
    }
}

static const struct { const char *text, *want; } lines[] = {
    /* The Gallery. */
    {"← → walk    enter step in    f4 look    c source    1-9 palette  0 own colours    q leave",
     "←=LEFT|→ walk=RIGHT|enter step in=ENTER|f4 look=F4|c source=c|1-9 palette=1+8|0 own colours=0|q leave=q"},
    {"← → language    ↑ ↓ scroll    c close", "←=LEFT|→ language=RIGHT|↑=UP|↓ scroll=DOWN|c close=c"},
    {" esc hall   f4 look ", "esc hall=ESC|f4 look=F4"},
    {"enter: keep it    esc: as it was", "enter: keep it=ENTER|esc: as it was=ESC"},
    {"up and down: another way to draw it · right: the colours", "up=UP|down: another way to draw it=DOWN|right: the colours=RIGHT"},
    /* The exhibits. */
    {"↑ ↓ Choose  ·  PgUp/PgDn Page  ·  Click Acc. No. or Shelf to sort", "↑=UP|↓ Choose=DOWN|PgUp=PGUP|PgDn Page=PGDN"},
    {"the board turns by itself  ·  esc back", "esc back=ESC"},
    {"space: all of it at once, then the next letter  ·  ← → letters  ·  home end",
     "space: all of it at once, then the next letter=SPACE|←=LEFT|→ letters=RIGHT|home=HOME|end=END"},
    {"↑ ↓ read back   ← → level   delete shows all", "↑=UP|↓ read back=DOWN|←=LEFT|→ level=RIGHT|delete shows all=DELETE"},
    {"↑ ↓ choose   enter opens   ← folder above   esc closes", "↑=UP|↓ choose=DOWN|enter opens=ENTER|← folder above=LEFT|esc closes=ESC"},
    {"↑ ↓ choose   ← → or wheel change   drag the sky to look   space hold the camera   h hide   r reset",
     "↑=UP|↓ choose=DOWN|←=LEFT|→=RIGHT|space hold the camera=SPACE|h hide=h|r reset=r"},
    {"←→↑↓ orbit   n p model   + − zoom   space spin   1 2 3 style   r reset   drag · wheel",
     "←=LEFT|→=RIGHT|↑=UP|↓ orbit=DOWN|n=n|p model=p|+=+|− zoom=-|space spin=SPACE|1=1|2=2|3 style=3|r reset=r"},
    {"n next model   m mirror", "n next model=n|m mirror=m"},
    {"↑ ↓ or click a palette", "↑=UP|↓=DOWN"},
    {"space: the next card  ·  with your terminal's own pixels, if any", "space: the next card=SPACE"},
    {"↑ ↓ choose   pgup pgdn change while typing   tab list / prompt   click a name or the prompt",
     "↑=UP|↓ choose=DOWN|pgup=PGUP|pgdn change while typing=PGDN|tab list / prompt=TAB"},
    {"space play / pause   ← → track   + - or wheel volume   tab and enter the buttons   click a track",
     "space play / pause=SPACE|←=LEFT|→ track=RIGHT|+=+|-=-|tab=TAB|enter the buttons=ENTER"},
    {"↑ ↓ or click a palette   it moves on by itself until you choose one", "↑=UP|↓=DOWN"},
    {"capacity 62%   tab focus   q back", "tab focus=TAB|q back=q"},
    {"pgup pgdn day   tab days   f3 search   ctrl+z undo", "pgup=PGUP|pgdn day=PGDN|tab days=TAB|f3 search=F3|ctrl+z undo=^z"},
    {"Press ctrl+s, F5 or the button to set the draft in type.", ""},
    {"type in the draft   ctrl+s or F5 set it   F6 next transition   tab the buttons", "ctrl+s=^s|F5 set it=F5|F6 next transition=F6|tab the buttons=TAB"},
    /* Argand Stage. */
    {"up down: choose · enter: its details · r: name it · [ ]: back, forward · ctrl+d: copy · delete: remove · esc: close",
     "up=UP|down: choose=DOWN|enter: its details=ENTER|r: name it=r|[=[|]: back, forward=]|ctrl+d: copy=^d|delete: remove=DELETE|esc: close=ESC"},
    {"enter: its details", "enter: its details=ENTER"},
    {"space plays", "space plays=SPACE"},
    {"delete", "delete=DELETE"},
    {"a letter: the first that begins with it · drag or arrows: move it", ""},
    /* Words that only look like keys. */
    {"a palette of its own   i choose   it is   home, sweet home", "home=HOME"},
    {"a: all of them", "a: all of them=a"},
    {"", ""}, {"   ", ""}, {"·", ""}, {" ·  · ", ""}, {"↔ sideways", ""}, {"f13 no such key   f0 nor this", ""}, {"9-1 backwards   1-1 one", ""},
    {"ctrl+ what", ""}, {"ctrl+ctrl+x no", ""}, {"entered   spaces   tabs", ""},
    /* Other ways to write it. */
    {"Shift+Tab back   ALT+Enter: full   ctrl-shift+z redo   shift+r turn", "Shift+Tab back=shift-TAB|ALT+Enter: full=alt-ENTER|ctrl-shift+z redo=^shift-z|shift+r turn=shift-r"},
    {"Q quit   ? help   / find   : command", "Q quit=q|? help=?|/ find=/|: command=:"},
    {"↵ go   return go   escape   del   control+c stop", "↵ go=ENTER|return go=ENTER|escape=ESC|del=DELETE|control+c stop=^c"},
    {"up, down or home: go there", "up=UP|down=DOWN|home: go there=HOME"},
    {"ctrl++ larger   a-z a drawer", "ctrl++ larger=^+|a-z a drawer=a+25"},
    {"enter one\nesc two", "enter one=ENTER|esc two=ESC"},
};

int main(void)
{
    int bad = 0;
    for (size_t i = 0; i < sizeof lines / sizeof *lines; ++i) {
        char got[1024];
        read_all(lines[i].text, got, sizeof got);
        if (!strcmp(got, lines[i].want)) continue;
        fprintf(stderr, "\"%s\"\n  wanted %s\n  got    %s\n", lines[i].text, lines[i].want, got);
        ++bad;
    }
    CHECK(!bad);
    /* As much as there is room for, and how many there are. */
    const ArgandByteView text = {"n next   p before   q leave", 27};
    ArgandKeyHint two[2];
    size_t count = 0;
    CHECK(argand_key_hints(text, NULL, 0, &count) == ARGAND_RESULT_OK && count == 3);
    CHECK(argand_key_hints(text, two, 2, &count) == ARGAND_RESULT_OK && count == 3 && two[0].key == 'n' && two[1].key == 'p');
    /* What is no text is refused, and so is nowhere to write. */
    CHECK(argand_key_hints(text, two, 2, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_key_hints(text, NULL, 2, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_key_hints((ArgandByteView){NULL, 3}, two, 2, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_key_hints((ArgandByteView){"\xff x", 3}, two, 2, &count) != ARGAND_RESULT_OK);
    /* And the stop of one says the key, the ones held with it and how many follow. */
    const ArgandFocusStop stop = argand_key_hint_stop(&(ArgandKeyHint){.key = '1', .modifiers = ARGAND_MOD_ALT, .more = 8}, (ArgandCellRect){{2, 3}, {4, 1}});
    CHECK(stop.kind == ARGAND_STOP_KEY && stop.data == '1' && stop.id == (ARGAND_MOD_ALT | 8 << 16) && stop.bounds.origin.x == 2 && stop.bounds.size.columns == 4);
    printf("key hints: %zu lines read as they are meant\n", sizeof lines / sizeof *lines);
    return 0;
}
