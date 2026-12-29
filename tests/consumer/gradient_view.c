/* gradient-fill and gradient-text as components: what they draw, what they copy, what they refuse, and that a failed
 * allocation or a refused set leaves the picture that was there. */
#include <argand/gradient_fill.h>
#include <argand/layout.h>
#include <argand/property.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t round_of;
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "gradient view line %d, round %zu: %s\n", __LINE__, round_of, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {20, 4};
static const ArgandNodeId none = {0};
static const ArgandMountOptions plain = {.enabled = true};
static const ArgandRgba red = {255, 0, 0, 255}, blue = {0, 0, 255, 255}, white = {255, 255, 255, 255}, black = {0, 0, 0, 255}, clear = {0, 0, 0, 0};

typedef struct Memory { size_t live, asked, fail_at; } Memory;

static void *take(void *context, size_t bytes, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    if (++m->asked == m->fail_at) return NULL;
    void *p = malloc(bytes);
    if (p) ++m->live;
    return p;
}

static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    if (address) --((Memory *)context)->live;
    free(address);
}

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static void paint(ArgandTree *tree) { CHECK(!argand_tree_tick(tree, 0, ARGAND_MOTION_FULL) && !argand_tree_publish(tree, size)); }

static ArgandCellView cell(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView out;
    CHECK(!argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &out));
    return out;
}

static ArgandRgba ground(const ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellBackground out;
    CHECK(!argand_frame_background(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &out));
    return out.color;
}

static ArgandRgba ink(const ArgandTree *tree, int32_t x, int32_t y) { return cell(tree, x, y).style.foreground; }

static void same_pictures(const ArgandTree *a, const ArgandTree *b)
{
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            const ArgandCellView p = cell(a, x, y), q = cell(b, x, y);
            CHECK(p.glyph.count == q.glyph.count && (!p.glyph.count || (!memcmp(p.glyph.data, q.glyph.data, p.glyph.count) && same(p.style.foreground, q.style.foreground))));
            CHECK(same(ground(a, x, y), ground(b, x, y)));
        }
}

typedef struct Stops { ArgandGradientStop at[2]; } Stops;

static Stops ends(ArgandRgba a, ArgandRgba b)
{
    return (Stops){{{.position = 0, .color = argand_color_from_rgba(a)}, {.position = 1, .color = argand_color_from_rgba(b)}}};
}

static ArgandGradientFill over(const Stops *stops, ArgandGradientTarget target)
{
    return (ArgandGradientFill){.gradient = {.stops = stops->at, .count = 2}, .target = target};
}

static ArgandLabelOptions words(const char *text)
{
    return (ArgandLabelOptions){.text = {text, strlen(text)}, .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .tab_stop = 4}};
}

static ArgandTree *tree_of(Memory *memory)
{
    ArgandTree *tree;
    const ArgandAllocator allocator = {memory, take, give};
    CHECK(!argand_tree_create(memory ? &allocator : NULL, &tree));
    return tree;
}

/* The component is the call: the same picture as argand_surface_fill_gradient on a frame, stops copied, owner its own. */
static void fill_is_the_call(void)
{
    Stops stops = ends(red, blue), other = ends(white, black);
    ArgandGradient ground_stops = {.stops = other.at, .count = 2};
    ArgandGradientFill fill = over(&stops, ARGAND_GRADIENT_CELL);
    fill.shape = ARGAND_GRADIENT_RADIAL;
    fill.owner = 99;
    ArgandTree *tree = tree_of(NULL);
    ArgandNodeId node;
    CHECK(!argand_gradient_fill_mount(tree, none, plain, &fill, &node));
    ArgandFrame *frame;
    ArgandSurfaceView view;
    CHECK(!argand_frame_create(NULL, size, &frame) && !argand_surface_root(frame, &view));
    CHECK(!argand_surface_fill_gradient(&view, (ArgandCellRect){{0, 0}, size}, &fill));
    stops = ends(clear, clear);
    paint(tree);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellBackground want;
            CHECK(!argand_frame_background(frame, (ArgandCellPoint){x, y}, &want) && same(want.color, ground(tree, x, y)) && want.color.alpha);
        }
    argand_frame_destroy(frame);

    /* Both, with a ground of its own, which is copied too. */
    stops = ends(red, red);
    fill = over(&stops, ARGAND_GRADIENT_BOTH);
    fill.background = &ground_stops;
    CHECK(!argand_gradient_fill_set(tree, node, &fill));
    other = ends(red, red);
    ground_stops.count = 0;
    paint(tree);
    CHECK(ground(tree, 0, 0).red > 200 && ground(tree, 0, 0).green > 200 && ground(tree, 19, 0).red < 60);
    argand_tree_destroy(tree);
}

/* The letters run from the first to the last, wherever the text is laid out; the space around them is no part of the line. */
static void text_box(void)
{
    const Stops stops = ends(red, blue);
    ArgandTree *start = tree_of(NULL), *centered = tree_of(NULL), *full = tree_of(NULL);
    ArgandNodeId node;
    ArgandGradientTextOptions o = {.label = words("abcdef"), .ink = over(&stops, 0)};
    CHECK(!argand_gradient_text_mount(start, none, plain, &o, &node));
    o.label.style.align = ARGAND_ALIGN_CENTER;
    o.ink.target = ARGAND_GRADIENT_FOREGROUND;
    CHECK(!argand_gradient_text_mount(centered, none, plain, &o, &node));
    o.label = words("abcdefghijklmnopqrst");
    CHECK(!argand_gradient_text_mount(full, none, plain, &o, &node));
    paint(start);
    paint(centered);
    paint(full);
    for (int32_t x = 0; x < 6; ++x) {
        CHECK(cell(start, x, 0).glyph.data[0] == 'a' + x && cell(centered, x + 7, 0).glyph.data[0] == 'a' + x);
        CHECK(same(ink(start, x, 0), ink(centered, x + 7, 0)));
        CHECK(!x || (ink(start, x, 0).red < ink(start, x - 1, 0).red && ink(start, x, 0).blue > ink(start, x - 1, 0).blue));
    }
    CHECK(ink(start, 0, 0).red > 200 && ink(start, 5, 0).blue > 200 && ink(full, 5, 0).blue < ink(start, 5, 0).blue);
    CHECK(!ground(start, 0, 0).alpha);
    argand_tree_destroy(start);
    argand_tree_destroy(centered);
    argand_tree_destroy(full);
}

/* The one beneath covers the component; the text lies on it, wide characters and link and letters as a label has them. */
static void text_under(void)
{
    const Stops stops = ends(red, blue), dark = ends(black, white), thin = ends((ArgandRgba){255, 0, 0, 0}, (ArgandRgba){255, 0, 0, 0});
    const ArgandGradientFill under = over(&dark, ARGAND_GRADIENT_BACKGROUND);
    ArgandGradientTextOptions o = {.label = words("a\xe6\xbc\xa2z"), .ink = over(&stops, 0), .under = &under};
    char link[] = "https://example.org/";
    o.label.link = (ArgandByteView){link, strlen(link)};
    o.label.letters = ARGAND_LETTERS_BOLD;
    ArgandTree *tree = tree_of(NULL);
    ArgandNodeId node;
    CHECK(!argand_gradient_text_mount(tree, none, plain, &o, &node));
    memset(link, 'x', sizeof link - 1);
    paint(tree);
    CHECK(ink(tree, 0, 0).red > ink(tree, 1, 0).red && ink(tree, 1, 0).red > ink(tree, 3, 0).red);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 1; x < (int32_t)size.columns; ++x) CHECK(ground(tree, x, y).red > ground(tree, x - 1, y).red);
    const ArgandByteView kept = cell(tree, 0, 0).link;
    CHECK(kept.count == 20 && !memcmp(kept.data, "https://example.org/", 20) && cell(tree, 1, 0).glyph.count == 3 && cell(tree, 3, 0).glyph.data[0] == 'z');
    /* A gradient without alpha leaves the label's color, and white where it has none. */
    o.label = words("abc");
    o.ink = over(&thin, 0);
    CHECK(!argand_gradient_text_set(tree, node, &o));
    paint(tree);
    CHECK(same(ink(tree, 0, 0), white));
    o.label.style.color.foreground = blue;
    o.under = NULL;
    CHECK(!argand_gradient_text_set(tree, node, &o));
    paint(tree);
    CHECK(same(ink(tree, 0, 0), blue) && !ground(tree, 0, 0).alpha);
    /* Empty text is no error, and nothing is written. */
    o.label = words("");
    CHECK(!argand_gradient_text_set(tree, node, &o));
    paint(tree);
    CHECK(!cell(tree, 0, 0).glyph.count);
    argand_tree_destroy(tree);
}

/* The text is a property; a new one is laid out and takes the gradient over its own length. */
static void text_property(void)
{
    const Stops stops = ends(red, blue);
    const ArgandGradientTextOptions o = {.label = words("abc"), .ink = over(&stops, 0)};
    ArgandTree *tree = tree_of(NULL);
    ArgandNodeId node;
    CHECK(!argand_gradient_text_mount(tree, none, plain, &o, &node));
    const ArgandPropertyRef text = {node, ARGAND_PROPERTY_TEXT};
    ArgandValue value;
    CHECK(!argand_tree_property_get(tree, text, &value) && value.kind == ARGAND_VALUE_TEXT && value.as.text.count == 3);
    paint(tree);
    const ArgandRgba before = ink(tree, 2, 0);
    CHECK(!argand_tree_property_set(tree, text, (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = {"abcdef", 6}}));
    CHECK(argand_tree_property_set(tree, text, (ArgandValue){.kind = ARGAND_VALUE_TEXT, .as.text = {"\xff", 1}}) != ARGAND_RESULT_OK);
    paint(tree);
    CHECK(cell(tree, 5, 0).glyph.data[0] == 'f' && ink(tree, 2, 0).red > before.red);
    argand_tree_destroy(tree);
}

static void refusals(void)
{
    const Stops stops = ends(red, blue);
    const ArgandGradientFill fill = over(&stops, ARGAND_GRADIENT_BACKGROUND), cells = over(&stops, ARGAND_GRADIENT_CELL), letters = over(&stops, ARGAND_GRADIENT_FOREGROUND);
    const ArgandGradientTextOptions text = {.label = words("abc"), .ink = letters, .under = &cells};
    ArgandTree *tree = tree_of(NULL), *other = tree_of(NULL);
    ArgandNodeId root, a, b, out = none;
    CHECK(!argand_box_layout_mount(tree, none, plain, &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_STACK}, &root));
    CHECK(!argand_gradient_fill_mount(tree, root, plain, &fill, &a) && !argand_gradient_text_mount(tree, root, plain, &text, &b));
    paint(tree);

    CHECK(argand_gradient_fill_mount(NULL, none, plain, &fill, &out) == ARGAND_RESULT_INVALID_ARGUMENT && argand_gradient_fill_mount(tree, root, plain, &fill, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gradient_fill_mount(tree, root, plain, NULL, &out) == ARGAND_RESULT_INVALID_ARGUMENT && argand_gradient_text_mount(tree, root, plain, NULL, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gradient_text_mount(NULL, none, plain, &text, &out) == ARGAND_RESULT_INVALID_ARGUMENT && argand_gradient_text_set(NULL, b, &text) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* One is not the other, and no node of another tree. */
    CHECK(argand_gradient_fill_set(tree, b, &fill) == ARGAND_RESULT_INVALID_ARGUMENT && argand_gradient_text_set(tree, a, &text) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gradient_fill_set(other, a, &fill) != ARGAND_RESULT_OK && argand_gradient_text_set(other, b, &text) != ARGAND_RESULT_OK);
    CHECK(argand_gradient_fill_mount(other, a, plain, &fill, &out) != ARGAND_RESULT_OK);

    ArgandGradientFill bad = fill;
    bad.gradient.count = 0;
    CHECK(argand_gradient_fill_mount(tree, root, plain, &bad, &out) == ARGAND_RESULT_INVALID_ARGUMENT && argand_gradient_fill_set(tree, a, &bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandGradientTextOptions wrong = text;
    wrong.ink = cells;
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong = text;
    wrong.under = &letters;
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong.under = &bad;
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong = text;
    wrong.ink = bad;
    wrong.ink.target = ARGAND_GRADIENT_FOREGROUND;
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong = text;
    wrong.label.letters = 1u << 30;
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong = text;
    wrong.label.style.tab_stop = 0;
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong = text;
    wrong.label.link = (ArgandByteView){"a b", 3};
    CHECK(argand_gradient_text_set(tree, b, &wrong) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong = text;
    wrong.label.text = (ArgandByteView){NULL, 3};
    CHECK(argand_gradient_text_mount(tree, root, plain, &wrong, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
    wrong.label.text = (ArgandByteView){"\xff", 1};
    CHECK(argand_gradient_text_mount(tree, root, plain, &wrong, &out) != ARGAND_RESULT_OK);

    /* Gone is gone. */
    CHECK(!argand_tree_remove(tree, a) && !argand_tree_remove(tree, b));
    CHECK(argand_gradient_fill_set(tree, a, &fill) != ARGAND_RESULT_OK && argand_gradient_text_set(tree, b, &text) != ARGAND_RESULT_OK);
    argand_tree_destroy(tree);
    argand_tree_destroy(other);
}

/* Every allocation of a mount and of a set fails once: nothing is lost, and the picture stays. */
static void failures(bool text)
{
    const Stops stops = ends(red, blue), dark = ends(black, white), other = ends(white, red);
    const ArgandGradient second = {.stops = dark.at, .count = 2};
    ArgandGradientFill both = over(&stops, ARGAND_GRADIENT_BOTH), again = over(&other, ARGAND_GRADIENT_BOTH), under = over(&dark, ARGAND_GRADIENT_BACKGROUND);
    both.background = again.background = &second;
    ArgandGradientTextOptions first = {.label = words("abcdef"), .ink = over(&stops, 0), .under = &under}, next = first;
    first.label.link = next.label.link = (ArgandByteView){"https://example.org/", 20};
    next.ink = over(&other, 0);
    next.label.text = (ArgandByteView){"ghijkl", 6};
    bool mounted = false, was_set = false;
    size_t failed = 0;
    for (round_of = 1; !mounted || !was_set; ++round_of) {
        CHECK(round_of < 200);
        Memory memory = {0};
        ArgandTree *tree = tree_of(&memory);
        const size_t before = memory.live;
        ArgandNodeId node = none;
        memory.asked = 0;
        memory.fail_at = round_of;
        ArgandResult result = text ? argand_gradient_text_mount(tree, none, plain, &first, &node) : argand_gradient_fill_mount(tree, none, plain, &both, &node);
        mounted = memory.asked < round_of;
        CHECK(mounted ? !result : result == ARGAND_RESULT_ALLOCATION_FAILED && !node.tree && memory.live == before);
        memory.fail_at = 0;
        if (!mounted) { ++failed; CHECK(!(text ? argand_gradient_text_mount(tree, none, plain, &first, &node) : argand_gradient_fill_mount(tree, none, plain, &both, &node))); }
        paint(tree);
        const ArgandRgba was = text ? ink(tree, 0, 0) : ground(tree, 0, 0), first_ink = text ? ink(tree, 5, 0) : ground(tree, 19, 0);
        const size_t held = memory.live;
        memory.asked = 0;
        memory.fail_at = round_of;
        result = text ? argand_gradient_text_set(tree, node, &next) : argand_gradient_fill_set(tree, node, &again);
        was_set = memory.asked < round_of;
        CHECK(was_set ? !result : result == ARGAND_RESULT_ALLOCATION_FAILED && memory.live == held);
        memory.fail_at = 0;
        paint(tree);
        if (!was_set) CHECK(same(was, text ? ink(tree, 0, 0) : ground(tree, 0, 0)) && same(first_ink, text ? ink(tree, 5, 0) : ground(tree, 19, 0)));
        if (!was_set && text) CHECK(cell(tree, 0, 0).glyph.data[0] == 'a');
        argand_tree_destroy(tree);
        CHECK(!memory.live);
    }
    CHECK(failed >= (text ? 5u : 3u));
    round_of = 0;
}

/* Over a label that changes: what is painted again in part is what a new tree paints. */
static void repainted(ArgandGradientTarget target)
{
    const Stops stops = ends((ArgandRgba){255, 0, 0, 128}, (ArgandRgba){0, 0, 255, 128});
    const ArgandGradientFill fill = over(&stops, target);
    ArgandLabelOptions first = words("first words"), then = words("then others");
    first.style.color = then.style.color = (ArgandCellStyle){.foreground = white, .background = {20, 40, 60, 255}};
    then.style.color.background = (ArgandRgba){90, 20, 30, 255};
    ArgandTree *trees[2];
    ArgandNodeId root, label, node;
    for (int i = 0; i < 2; ++i) {
        trees[i] = tree_of(NULL);
        CHECK(!argand_box_layout_mount(trees[i], none, plain, &(ArgandBoxLayout){.kind = ARGAND_BOX_LAYOUT_STACK}, &root));
        CHECK(!argand_label_mount(trees[i], root, plain, i ? &then : &first, &label) && !argand_gradient_fill_mount(trees[i], root, plain, &fill, &node));
        paint(trees[i]);
        if (!i) {
            CHECK(!argand_label_set(trees[0], label, &then));
            paint(trees[0]);
        }
    }
    same_pictures(trees[0], trees[1]);
    argand_tree_destroy(trees[0]);
    argand_tree_destroy(trees[1]);
}

/* No room is no picture and no error. */
static void no_room(void)
{
    const Stops stops = ends(red, blue);
    const ArgandGradientFill fill = over(&stops, ARGAND_GRADIENT_CELL);
    const ArgandGradientTextOptions o = {.label = words("abc"), .ink = over(&stops, 0), .under = &fill};
    ArgandTree *tree = tree_of(NULL);
    ArgandNodeId root, node;
    const ArgandBoxLayout away = {.kind = ARGAND_BOX_LAYOUT_STACK, .padding = {.left = 20}};
    CHECK(!argand_box_layout_mount(tree, none, plain, &away, &root) && !argand_gradient_fill_mount(tree, root, plain, &fill, &node) && !argand_gradient_text_mount(tree, root, plain, &o, &node));
    paint(tree);
    CHECK(!ground(tree, 0, 0).alpha && !ground(tree, 19, 3).alpha);
    argand_tree_destroy(tree);
}

int main(void)
{
    fill_is_the_call();
    text_box();
    text_under();
    text_property();
    refusals();
    failures(false);
    failures(true);
    for (ArgandGradientTarget target = ARGAND_GRADIENT_BACKGROUND; target <= ARGAND_GRADIENT_CELL; ++target) repainted(target);
    no_room();
    puts("gradient view: a fill and a text, copied, refused, short of memory and painted again");
    return 0;
}
