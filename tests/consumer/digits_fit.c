/* Large digits keep their shape. Every pair of digits, in every field from
 * four by three cells to sixty by thirty, can be told apart and read back from the frame. */
#include <argand/content.h>
#include <argand/plot.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"digits_fit line %d: %s\n",__LINE__,#e); exit(EXIT_FAILURE); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)

enum { WIDE = 60, HIGH = 30, DOTS_WIDE = 2 * WIDE, DOTS_HIGH = 4 * HIGH };
static const ArgandRgba ink = {255,200,100,255};
static const ArgandMountOptions enabled = {.enabled=true};

/* The seven strokes of each digit, in the order of ArgandDigitsSegment. */
static const uint8_t lit[10] = {0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};

typedef struct Field { ArgandTree *tree; ArgandNodeId node; } Field;
typedef struct Dots { uint32_t columns, rows; bool plain; bool on[DOTS_HIGH][DOTS_WIDE]; char letters[HIGH][WIDE + 1]; } Dots;
typedef struct Box { int left, top, right, bottom; } Box;

static Field field(ArgandDigitsOptions options)
{
    Field out;
    OK(argand_tree_create(NULL,&out.tree));
    options.foreground = ink;
    OK(argand_digits_mount(out.tree,(ArgandNodeId){0},enabled,&options,&out.node));
    return out;
}

static ArgandCellView cell_at(const ArgandTree *tree, uint32_t x, uint32_t y)
{
    ArgandCellView view;
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){(int32_t)x,(int32_t)y},&view));
    return view;
}

static bool is(ArgandCellView view, const char *text)
{
    return view.glyph.count == strlen(text) && !memcmp(view.glyph.data,text,view.glyph.count);
}

/* What is seen on a black screen: at least half of the ink. */
static bool seen_ink(ArgandRgba color) { return color.red * color.alpha > 255 * 127; }

/* What a person sees, as the dots of a grid of two by four in each cell. */
static void dots_of(ArgandCellView view, bool on[8], char *letter)
{
    static const struct { const char *text; uint8_t dots; } blocks[] = {
        {"█",0xff}, {"▀",0x0f}, {"▄",0xf0}, {"▌",0x55}, {"▐",0xaa}, {"▘",0x05}, {"▝",0x0a}, {"▖",0x50}, {"▗",0xa0},
        {"▚",0xa5}, {"▞",0x5a}, {"▛",0x5f}, {"▜",0xaf}, {"▙",0xf5}, {"▟",0xfa}};
    static const uint8_t braille[8] = {0,3,1,4,2,5,6,7};
    memset(on,0,8);
    *letter = 0;
    if (!view.glyph.count || is(view," ")) {
        if (seen_ink(view.style.background)) memset(on,1,8);
        return;
    }
    for (size_t i = 0; i < sizeof blocks/sizeof *blocks; ++i) if (is(view,blocks[i].text)) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            on[bit] = seen_ink(blocks[i].dots & (1u << bit) ? view.style.foreground : view.style.background);
        }
        return;
    }
    const uint8_t *utf8 = (const uint8_t *)view.glyph.data;
    if (view.glyph.count == 3 && utf8[0] == 0xe2 && utf8[1] >= 0xa0 && utf8[1] <= 0xa3) {
        const unsigned mask = (unsigned)(utf8[1] & 3) << 6 | (utf8[2] & 63);
        for (unsigned bit = 0; bit < 8; ++bit) on[bit] = mask & (1u << braille[bit]);
        return;
    }
    CHECK(view.glyph.count == 1);
    *letter = (char)utf8[0];
}

static void look(ArgandTree *tree, uint32_t columns, uint32_t rows, Dots *out)
{
    OK(argand_tree_publish(tree,(ArgandCellSize){columns,rows}));
    memset(out,0,sizeof *out);
    out->columns = 2 * columns;
    out->rows = 4 * rows;
    for (uint32_t y = 0; y < rows; ++y) for (uint32_t x = 0; x < columns; ++x) {
        bool on[8];
        dots_of(cell_at(tree,x,y),on,&out->letters[y][x]);
        if (out->letters[y][x]) out->plain = true;
        else out->letters[y][x] = ' ';
        for (unsigned bit = 0; bit < 8; ++bit) out->on[4 * y + bit / 2][2 * x + bit % 2] = on[bit];
    }
}

static Box box_of(const Dots *dots, int from, int to)
{
    Box box = {to,(int)dots->rows,from - 1,-1};
    for (int y = 0; y < (int)dots->rows; ++y) for (int x = from; x < to; ++x) if (dots->on[y][x]) {
        if (x < box.left) box.left = x;
        if (x > box.right) box.right = x;
        if (y < box.top) box.top = y;
        if (y > box.bottom) box.bottom = y;
    }
    return box;
}

/* One dot of the frame, without a look at the others. */
static bool dot(const ArgandTree *tree, int x, int y)
{
    bool on[8];
    char letter;
    dots_of(cell_at(tree,(uint32_t)x / 2,(uint32_t)y / 4),on,&letter);
    CHECK(!letter);
    return on[2 * (y % 4) + x % 2];
}

/* The strokes that are lit between the edges of an eight: how a person reads it. */
static uint8_t strokes_in(const ArgandTree *tree, Box box)
{
    const int width = box.right - box.left + 1, height = box.bottom - box.top + 1;
    const int across = box.left + width / 2, upper = box.top + height * 3 / 10, lower = box.top + height * 7 / 10;
    uint8_t out = 0;
    if (dot(tree,across,box.top)) out |= 0x01;
    if (dot(tree,box.right,upper)) out |= 0x02;
    if (dot(tree,box.right,lower)) out |= 0x04;
    if (dot(tree,across,box.bottom)) out |= 0x08;
    if (dot(tree,box.left,lower)) out |= 0x10;
    if (dot(tree,box.left,upper)) out |= 0x20;
    for (int y = upper; y <= lower; ++y) if (dot(tree,across,y)) out |= 0x40;
    return out;
}

/* A face of the program's own: an eight of three by five full cells, less what is not lit. */
static ArgandResult own_cell(void *user, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out)
{
    static const int8_t strokes[5][3] = {{0,0,0}, {5,-1,1}, {6,6,6}, {4,-1,2}, {3,3,3}};
    const int segment = strokes[y][x];
    (void)user;
    *out = (ArgandDigitsCell){0};
    if (segment < 0 || !(lit[character - '0'] & (1u << segment))) return ARGAND_RESULT_OK;
    *out = (ArgandDigitsCell){.glyph=argand_glyph_text("█"),.segment=(uint32_t)segment};
    return ARGAND_RESULT_OK;
}

typedef struct Way { const char *name; ArgandDigitsOptions options; } Way;

/* One field: the eights give the edges, then each pair is read between them. */
static unsigned read_every_pair(const Way *way, Field at, uint32_t columns, uint32_t rows)
{
    static Dots eights, dots;
    char text[2] = {'8','8'};
    ArgandDigitsOptions options = way->options;
    options.foreground = ink;
    options.text = (ArgandByteView){text,2};
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,columns,rows,&eights);
    Box left = {0}, right = {0};
    if (!eights.plain) {
        /* Two shapes with a clear column between them, both inside the field. */
        const Box whole = box_of(&eights,0,(int)eights.columns);
        CHECK(whole.right > whole.left);
        int gap = -1, runs = 1;
        for (int x = whole.left; x <= whole.right; ++x) {
            const Box column = box_of(&eights,x,x + 1);
            const bool clear = column.bottom < 0;
            if (clear && gap < 0) gap = x;
            if (!clear && x > whole.left && box_of(&eights,x - 1,x).bottom < 0) ++runs;
        }
        CHECK(runs == 2 && gap > 0);
        left = box_of(&eights,0,gap);
        right = box_of(&eights,gap,(int)eights.columns);
        CHECK(right.left - left.right > 1);
        CHECK(right.right - right.left == left.right - left.left && left.top == right.top && left.bottom == right.bottom);
        /* The shape: never as wide as high, nor longer than the slim three by five cells it starts with. */
        const int width = left.right - left.left + 1, height = left.bottom - left.top + 1;
        if (height * 5 < width * 6 - 5 || height * 3 > width * 10) {
            fprintf(stderr,"%s in %u x %u: a digit of %d by %d\n",way->name,columns,rows,width,height);
            exit(EXIT_FAILURE);
        }
        if (width > 8 && way->options.face == ARGAND_DIGITS_SEGMENTS) CHECK(height * 4 <= width * 9 + 4);
    }
    for (int pair = 0; pair < 100; ++pair) {
        text[0] = (char)('0' + pair / 10);
        text[1] = (char)('0' + pair % 10);
        options.text = (ArgandByteView){text,2};
        OK(argand_digits_set(at.tree,at.node,&options));
        if (eights.plain) {
            look(at.tree,columns,rows,&dots);
            const char word[3] = {text[0],text[1],0};
            unsigned found = 0;
            for (uint32_t y = 0; y < rows; ++y) if (strstr(dots.letters[y],word)) ++found;
            CHECK(found == 1);
            continue;
        }
        OK(argand_tree_publish(at.tree,(ArgandCellSize){columns,rows}));
        const uint8_t first = strokes_in(at.tree,left), second = strokes_in(at.tree,right);
        if (first != lit[pair / 10] || second != lit[pair % 10]) {
            fprintf(stderr,"%s in %u x %u: %02d is read as %02x %02x\n",way->name,columns,rows,pair,first,second);
            exit(EXIT_FAILURE);
        }
    }
    return eights.plain;
}

/* Which of the fields are read here: they are dealt out to so many runs side by side, and each is read in one of them. */
static unsigned share, shares = 1;

static void every_pair_in_every_field(void)
{
    unsigned dealt = 0;
    const ArgandDigitsOptions segments = {.face=ARGAND_DIGITS_SEGMENTS};
    Way ways[14];
    size_t count = 0;
    static const struct { const char *name; ArgandGlyphStyle style; } styles[] = {
        {"braille",ARGAND_GLYPHS_BRAILLE}, {"half blocks",ARGAND_GLYPHS_HALF_BLOCK}, {"quadrants",ARGAND_GLYPHS_QUADRANT}};
    for (size_t i = 0; i < sizeof styles/sizeof *styles; ++i) for (uint32_t stroke = 0; stroke < 3; ++stroke) {
        ways[count] = (Way){styles[i].name,segments};
        ways[count].options.sampling = styles[i].style;
        ways[count++].options.stroke = stroke == 2 ? 4 : stroke;
    }
    ways[count++] = (Way){"strokes",{.face=ARGAND_DIGITS_STROKES}};
    ways[count++] = (Way){"strokes that grow",{.face=ARGAND_DIGITS_STROKES,.fit=ARGAND_DIGITS_FIT_GROW}};
    ways[count++] = (Way){"blocks",{.face=ARGAND_DIGITS_BLOCKS}};
    ways[count++] = (Way){"blocks that grow",{.face=ARGAND_DIGITS_BLOCKS,.fit=ARGAND_DIGITS_FIT_GROW}};
    ways[count++] = (Way){"a program's own face that grows",{.face=ARGAND_DIGITS_CELLS,.fit=ARGAND_DIGITS_FIT_GROW,
                                                            .cells={.columns=3,.rows=5,.gap=1,.cell=own_cell}}};
    for (size_t i = 0; i < count; ++i) {
        Field at = field(ways[i].options);
        unsigned plain = 0, fields = 0;
        /* The first way in all 1596 fields; the others in each small one and in steps above it. */
        for (uint32_t rows = 3; rows <= HIGH; rows += !i || rows < 7 ? 1 : 4)
            for (uint32_t columns = 4; columns <= WIDE; columns += !i || columns < 14 ? 1 : 7) {
                if (dealt++ % shares != share) continue;
                plain += read_every_pair(&ways[i],at,columns,rows);
                ++fields;
            }
        plain += read_every_pair(&ways[i],at,WIDE,HIGH);
        argand_tree_destroy(at.tree);
        printf("%s, stroke %u: every pair read in %u fields, %u of them as plain text\n",ways[i].name,ways[i].options.stroke,fields + 1,plain);
    }
}

/* The ways that draw with glyphs of many shapes: no two pairs look the same, and a digit looks the same beside every other. */
static void every_pair_differs(void)
{
    static const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_OCTANT,ARGAND_GLYPHS_SEXTANT,ARGAND_GLYPHS_CELL,ARGAND_GLYPHS_GLOW,
                                              ARGAND_GLYPHS_HYBRID,ARGAND_GLYPHS_SHAPES,ARGAND_GLYPHS_FINEST,ARGAND_GLYPHS_WEDGE};
    static char seen[100][WIDE * HIGH * 12];
    static const uint32_t widths[] = {4,5,6,7,8,9,11,14,18,23,31,45,60}, heights[] = {3,4,5,6,7,9,12,17,24,30};
    for (size_t s = 0; s < sizeof styles/sizeof *styles; ++s) {
        ArgandDigitsOptions options = {.face=ARGAND_DIGITS_SEGMENTS,.sampling=styles[s],.foreground=ink};
        Field at = field(options);
        for (size_t w = 0; w < sizeof widths/sizeof *widths; ++w) for (size_t h = 0; h < sizeof heights/sizeof *heights; ++h) {
            size_t used = 0;
            for (int pair = 0; pair < 100; ++pair) {
                const char text[2] = {(char)('0' + pair / 10),(char)('0' + pair % 10)};
                options.text = (ArgandByteView){text,2};
                OK(argand_digits_set(at.tree,at.node,&options));
                OK(argand_tree_publish(at.tree,(ArgandCellSize){widths[w],heights[h]}));
                used = 0;
                for (uint32_t y = 0; y < heights[h]; ++y) for (uint32_t x = 0; x < widths[w]; ++x) {
                    const ArgandCellView view = cell_at(at.tree,x,y);
                    char *out = &seen[pair][used];
                    memset(out,0,12);
                    memcpy(out,view.glyph.data,view.glyph.count < 8 ? view.glyph.count : 8);
                    /* A difference of shade counts only when an eye sees it. */
                    out[8] = (char)(view.style.foreground.red * view.style.foreground.alpha / 255 / 64);
                    out[9] = (char)(view.style.background.red * view.style.background.alpha / 255 / 64);
                    used += 12;
                }
                for (int other = 0; other < pair; ++other) if (!memcmp(seen[pair],seen[other],used)) {
                    fprintf(stderr,"style %d in %u x %u: %02d looks like %02d\n",(int)styles[s],widths[w],heights[h],pair,other);
                    exit(EXIT_FAILURE);
                }
            }
            /* The left digit does not reach into the right one: with the right one changed, no cell left of the gap changes. */
            uint32_t reach = 0, start = widths[w];
            for (uint32_t y = 0; y < heights[h]; ++y) for (uint32_t x = 0; x < widths[w]; ++x) {
                const size_t place = 12 * ((size_t)y * widths[w] + x);
                for (int pair = 1; pair < 10; ++pair) {
                    if (memcmp(&seen[80 + pair][place],&seen[80][place],12) && x < start) start = x;
                    if (memcmp(&seen[10 * pair + 8][place],&seen[8][place],12) && x + 1 > reach) reach = x + 1;
                }
            }
            CHECK(reach <= start);
        }
        argand_tree_destroy(at.tree);
    }
    puts("eight more ways of drawing: no two pairs look alike, none reaches into its neighbour");
}

/* The field in which it was seen: two digits in eighteen by twenty-four cells. */
static void the_bay(void)
{
    static Dots dots;
    ArgandDigitsOptions options = {.value=62,.face=ARGAND_DIGITS_SEGMENTS,.sampling=ARGAND_GLYPHS_BRAILLE,.stroke=4,.foreground=ink};
    Field at = field(options);
    look(at.tree,18,24,&dots);
    const Box box = box_of(&dots,0,36);
    CHECK((box.bottom - box.top + 1) * 4 <= (box.right - box.left + 1) / 2 * 9);
    const int above = box.top, below = 95 - box.bottom, before = box.left, after = 35 - box.right;
    CHECK(above - below <= 4 && below - above <= 4 && before - after <= 2 && after - before <= 2 && above > 8);
    /* Where they stand is the program's to say, in both directions. */
    options.across = ARGAND_DIGITS_PLACE_START; options.down = ARGAND_DIGITS_PLACE_END;
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,40,24,&dots);
    Box moved = box_of(&dots,0,80);
    CHECK(moved.left == 0 && moved.bottom == 95);
    options.across = ARGAND_DIGITS_PLACE_END; options.down = ARGAND_DIGITS_PLACE_START;
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,40,24,&dots);
    moved = box_of(&dots,0,80);
    CHECK(moved.right == 79 && moved.top == 0);
    /* And the old look, for who wants the field filled whatever the shape. */
    options = (ArgandDigitsOptions){.value=88,.face=ARGAND_DIGITS_SEGMENTS,.sampling=ARGAND_GLYPHS_BRAILLE,.stroke=4,.foreground=ink,.fit=ARGAND_DIGITS_FIT_FILL};
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,18,24,&dots);
    moved = box_of(&dots,0,36);
    CHECK(moved.left == 0 && moved.top == 0 && moved.bottom == 95 && moved.right >= 33);
    /* What is no choice is refused, and what was there stays. */
    options.fit = (ArgandDigitsFit)3;
    CHECK(argand_digits_set(at.tree,at.node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.fit = ARGAND_DIGITS_FIT_KEEP; options.across = (ArgandDigitsPlace)4;
    CHECK(argand_digits_set(at.tree,at.node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.across = ARGAND_DIGITS_PLACE_AUTO; options.down = (ArgandDigitsPlace)4;
    CHECK(argand_digits_set(at.tree,at.node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(at.tree);
    puts("the field of the bay: in the middle, in shape; every place, the filled look and what is refused");
}

/* Faces of a fixed size: four rows for five, scales, plain text and its end. */
static void faces_of_a_fixed_size(void)
{
    static Dots dots;
    /* As it was where there is room: at the start of the field, at its scale. */
    ArgandDigitsOptions options = {.value=62,.foreground=ink};
    Field at = field(options);
    look(at.tree,20,9,&dots);
    Box box = box_of(&dots,0,40);
    CHECK(box.left == 0 && box.top == 0 && box.right == 13 && box.bottom == 19);
    /* A scale of three in a field for two becomes two, in the middle, never a piece of three. */
    options.scale = 3;
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,20,12,&dots);
    box = box_of(&dots,0,40);
    CHECK(box.left == 6 && box.right == 33 && box.top == 4 && box.bottom == 43);
    /* Four rows for a face of five: the same digits in half blocks. */
    look(at.tree,20,4,&dots);
    CHECK(!dots.plain);
    box = box_of(&dots,0,40);
    CHECK(box.bottom <= 15);
    /* Letters of the program's own, or plain ones: no half blocks, so text. */
    options.ascii = true;
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,20,4,&dots);
    CHECK(dots.plain && !strncmp(&dots.letters[1][9],"62",2));                  /* It became smaller, so it is in the middle. */
    options.across = ARGAND_DIGITS_PLACE_END; options.down = ARGAND_DIGITS_PLACE_MIDDLE;
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,20,3,&dots);
    CHECK(!strncmp(&dots.letters[1][18],"62",2));
    /* A number that is longer than its field says so: 1234 is never read as 123. */
    options = (ArgandDigitsOptions){.value=1234,.foreground=ink,.ascii=true};
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,3,1,&dots);
    CHECK(!strncmp(dots.letters[0],"12~",3));
    options.ascii = false;
    OK(argand_digits_set(at.tree,at.node,&options));
    OK(argand_tree_publish(at.tree,(ArgandCellSize){3,1}));
    CHECK(is(cell_at(at.tree,1,0),"2") && is(cell_at(at.tree,2,0),"…"));
    /* The filled look cuts it off, as before. */
    options.fit = ARGAND_DIGITS_FIT_FILL;
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,3,2,&dots);
    CHECK(!dots.plain);
    /* Blocks and a face of the program's own do the same, and grow when asked. */
    options = (ArgandDigitsOptions){.value=62,.foreground=ink,.face=ARGAND_DIGITS_BLOCKS,.fit=ARGAND_DIGITS_FIT_GROW};
    OK(argand_digits_set(at.tree,at.node,&options));
    look(at.tree,40,20,&dots);
    box = box_of(&dots,0,80);
    CHECK(box.right - box.left > 60 && box.left >= 0 && box.top < 8);
    look(at.tree,9,4,&dots);
    CHECK(!dots.plain);
    look(at.tree,4,2,&dots);
    CHECK(dots.plain);
    argand_tree_destroy(at.tree);
    puts("faces of a fixed size: a smaller scale, half blocks, text, and a mark where a number is cut");
}

/* A scene says the same three things in words. */
static void words_of_a_scene(void)
{
    static const struct { const char *words; ArgandDigitsFit fit; ArgandDigitsPlace across, down; bool taken; } said[] = {
        {"",ARGAND_DIGITS_FIT_KEEP,ARGAND_DIGITS_PLACE_AUTO,ARGAND_DIGITS_PLACE_AUTO,true},
        {",\"fit\":\"keep\",\"across\":\"start\",\"down\":\"end\"",ARGAND_DIGITS_FIT_KEEP,ARGAND_DIGITS_PLACE_START,ARGAND_DIGITS_PLACE_END,true},
        {",\"fit\":\"grow\",\"across\":\"end\",\"down\":\"middle\"",ARGAND_DIGITS_FIT_GROW,ARGAND_DIGITS_PLACE_END,ARGAND_DIGITS_PLACE_MIDDLE,true},
        {",\"fit\":\"fill\"",ARGAND_DIGITS_FIT_FILL,ARGAND_DIGITS_PLACE_AUTO,ARGAND_DIGITS_PLACE_AUTO,true},
        {",\"fit\":\"stretch\"",0,0,0,false}, {",\"across\":\"left\"",0,0,0,false}, {",\"down\":3",0,0,0,false}};
    static const char *const faces[] = {"strokes","segments"};
    for (size_t i = 0; i < sizeof said/sizeof *said; ++i) for (unsigned face = 0; face < 2; ++face) {
        char json[256];
        snprintf(json,sizeof json,"{\"op\":\"digits\",\"id\":\"a\",\"value\":62,\"foreground\":\"#ffc864\",\"face\":\"%s\"%s}",faces[face],said[i].words);
        ArgandScene *scene;
        OK(argand_scene_create(NULL,NULL,&scene));
        OK(argand_scene_register_stock(scene));
        const bool taken = argand_scene_command(scene,(ArgandByteView){json,strlen(json)}) == ARGAND_RESULT_OK;
        CHECK(taken == said[i].taken);
        if (taken) {
            Field at = field((ArgandDigitsOptions){.value=62,.face=face ? ARGAND_DIGITS_SEGMENTS : ARGAND_DIGITS_STROKES,
                                                   .fit=said[i].fit,.across=said[i].across,.down=said[i].down});
            const ArgandCellSize size = {30,17};
            const ArgandFrame *frame;
            OK(argand_scene_render(scene,size,&frame));
            OK(argand_tree_publish(at.tree,size));
            for (int y = 0; y < 17; ++y) for (int x = 0; x < 30; ++x) {
                ArgandCellView one;
                OK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&one));
                const ArgandCellView other = cell_at(at.tree,(uint32_t)x,(uint32_t)y);
                CHECK(one.glyph.count == other.glyph.count && !memcmp(one.glyph.data,other.glyph.data,one.glyph.count));
            }
            argand_tree_destroy(at.tree);
        }
        argand_scene_destroy(scene);
    }
    puts("a scene's fit, across and down: as in C, and unknown words refused");
}

/* digits_fit [PART...] [K/N]: these parts, or all; and of the fields of "pairs" the K-th share of N. */
int main(int count, char **arguments)
{
    size_t ran = 0;
    if (count > 1 && sscanf(arguments[count - 1],"%u/%u",&share,&shares) == 2) {
        CHECK(shares && share < shares);
        --count;
    }
    static const struct { const char *name; void (*run)(void); } parts[] = {
        {"bay",the_bay}, {"scene",words_of_a_scene}, {"fixed",faces_of_a_fixed_size}, {"pairs",every_pair_in_every_field}, {"differs",every_pair_differs}};
    for (size_t i = 0; i < sizeof parts/sizeof *parts; ++i)
        for (int one = 1; one < count || (one == 1 && count < 2); ++one)
            if (count < 2 || !strcmp(arguments[one],parts[i].name)) { parts[i].run(); ++ran; }
    CHECK(ran == (count < 2 ? sizeof parts/sizeof *parts : (size_t)count - 1));     /* A name that is no part is no green. */
    return EXIT_SUCCESS;
}
