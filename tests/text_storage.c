#include <argand/frame.h>
#include <argand/text.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
#define BYTES(literal) ((ArgandByteView){ (literal), sizeof(literal) - 1 })
#define RANGE(first, last) ((ArgandByteSpan){ first, last })
#define CELL(column, row) ((ArgandCellPoint){ column, row })
#define SIZE(columns, rows) ((ArgandCellSize){ columns, rows })
#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expression); \
        return false; \
    } \
} while (0)

static bool equal_bytes(ArgandByteView a, ArgandByteView b)
{
    return a.count == b.count && (!a.count || memcmp(a.data, b.data, a.count) == 0);
}

static ArgandClusterId cluster_id(const ArgandText *text, size_t index, size_t start, size_t end)
{
    ArgandTextCluster cluster;
    if (argand_text_cluster(text, index, &cluster) != ARGAND_RESULT_OK ||
        cluster.source.begin != start || cluster.source.end != end)
        return 0;
    return cluster.id;
}

static bool owned_text(void)
{
    char source[] = "aa\0e\xcc\x81!";
    ArgandText *text = NULL;
    CHECK(argand_text_create(NULL, BYTES(source), &text) == ARGAND_RESULT_OK);
    source[1] = 'X';
    CHECK(equal_bytes(argand_text_bytes(text), BYTES("aa\0e\xcc\x81!")));
    CHECK(argand_text_cluster_count(text) == 5);
    const ArgandClusterId a = cluster_id(text, 0, 0, 1);
    const ArgandClusterId duplicate = cluster_id(text, 1, 1, 2);
    const ArgandClusterId nul = cluster_id(text, 2, 2, 3);
    const ArgandClusterId accent = cluster_id(text, 3, 3, 6);
    const ArgandClusterId suffix = cluster_id(text, 4, 6, 7);
    CHECK(a && duplicate && a != duplicate && nul && accent && suffix);
    const ArgandByteView before = argand_text_bytes(text);
    CHECK(argand_text_replace(text, RANGE(0, 1), BYTES("a")) == ARGAND_RESULT_OK);
    CHECK(argand_text_bytes(text).data == before.data);
    CHECK(argand_text_replace(text, RANGE(5, 6), BYTES("")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_replace(text, RANGE(7, 8), BYTES("")) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_text_replace(text, RANGE(2, 1), BYTES("")) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_text_replace(text, RANGE(0, 1), BYTES("\xed\xa0\x80")) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_replace(text, RANGE(0, 0), (ArgandByteView){ before.data, SIZE_MAX }) ==
          ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_text_bytes(text).data == before.data && cluster_id(text, 3, 3, 6) == accent);
    ArgandTextCluster untouched = { .id = 42, .source = { 500, 600 } };
    CHECK(argand_text_cluster(text, 5, &untouched) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(untouched.id == 42 && untouched.source.begin == 500);
    CHECK(argand_text_replace(text, RANGE(0, 1), BYTES("")) == ARGAND_RESULT_OK);
    CHECK(cluster_id(text, 0, 0, 1) == duplicate);
    CHECK(cluster_id(text, 1, 1, 2) == nul);
    CHECK(argand_text_replace(text, RANGE(3, 5), BYTES("")) == ARGAND_RESULT_OK);
    const ArgandClusterId unaccented = cluster_id(text, 2, 2, 3);
    CHECK(unaccented > accent && cluster_id(text, 3, 3, 4) == suffix);

    const ArgandByteView alias = argand_text_bytes(text);
    CHECK(argand_text_replace(text, RANGE(4, 4), alias) == ARGAND_RESULT_OK);
    CHECK(equal_bytes(argand_text_bytes(text), BYTES("a\0e!a\0e!")));
    const ArgandClusterId copied = cluster_id(text, 4, 4, 5);
    CHECK(copied > unaccented && cluster_id(text, 0, 0, 1) == duplicate);
    CHECK(argand_text_replace(text, RANGE(0, 8), BYTES("")) == ARGAND_RESULT_OK);
    CHECK(argand_text_bytes(text).data == NULL && argand_text_cluster_count(text) == 0);
    CHECK(argand_text_replace(text, RANGE(0, 0), BYTES("a")) == ARGAND_RESULT_OK);
    CHECK(cluster_id(text, 0, 0, 1) > copied);
    argand_text_destroy(text);
    argand_text_destroy(NULL);
    return true;
}

#define RI_A "\xf0\x9f\x87\xa6"
#define RI_B "\xf0\x9f\x87\xa7"
#define RI_C "\xf0\x9f\x87\xa8"
#define RI_D "\xf0\x9f\x87\xa9"
#define RI_E "\xf0\x9f\x87\xaa"
#define ZWJ "\xe2\x80\x8d"
#define VS15 "\xef\xb8\x8e"
#define VS16 "\xef\xb8\x8f"

static bool resegmentation(void)
{
    ArgandText *text = NULL;
    CHECK(argand_text_create(NULL, BYTES(RI_A RI_B RI_C RI_D "!"), &text) == ARGAND_RESULT_OK);
    const ArgandClusterId first = cluster_id(text, 0, 0, 8);
    const ArgandClusterId second = cluster_id(text, 1, 8, 16);
    const ArgandClusterId suffix = cluster_id(text, 2, 16, 17);
    CHECK(first && second && suffix);
    CHECK(argand_text_replace(text, RANGE(0, 0), BYTES(RI_E)) == ARGAND_RESULT_OK);
    CHECK(argand_text_cluster_count(text) == 4);
    CHECK(cluster_id(text, 0, 0, 8) > suffix && cluster_id(text, 1, 8, 16) > suffix);
    CHECK(cluster_id(text, 2, 16, 20) > suffix && cluster_id(text, 3, 20, 21) == suffix);
    CHECK(argand_text_replace(text, RANGE(0, 4), BYTES("")) == ARGAND_RESULT_OK);
    CHECK(cluster_id(text, 0, 0, 8) > suffix && cluster_id(text, 1, 8, 16) > suffix);
    CHECK(cluster_id(text, 2, 16, 17) == suffix);
    argand_text_destroy(text);

    CHECK(argand_text_create(NULL, BYTES("a\nx"), &text) == ARGAND_RESULT_OK);
    const ArgandClusterId a = cluster_id(text, 0, 0, 1);
    const ArgandClusterId lf = cluster_id(text, 1, 1, 2);
    const ArgandClusterId x = cluster_id(text, 2, 2, 3);
    CHECK(a && lf && x);
    CHECK(argand_text_replace(text, RANGE(1, 1), BYTES("\r")) == ARGAND_RESULT_OK);
    CHECK(cluster_id(text, 0, 0, 1) == a && cluster_id(text, 1, 1, 3) > x);
    CHECK(cluster_id(text, 2, 3, 4) == x);
    argand_text_destroy(text);
    return true;
}

#define ACCENT "\xcc\x81"
#define HEART "\xe2\x99\xa5"
#define TWO_HEARTS "\xf0\x9f\x92\x95"
#define KEYCAP "\xe2\x83\xa3"
#define THUMB "\xf0\x9f\x91\x8d"
#define TONE "\xf0\x9f\x8f\xbb"
#define POINT_UP "\xe2\x98\x9d"
#define CJK "\xe7\x95\x8c"
/* A wide glyph too long to be held in its cell: 9 bytes, so the frame copies it to the heap. */
#define WIDE CJK "\xcc\x81\xcc\x81\xcc\x81"

static bool width_policy(void)
{
    const struct {
        ArgandByteView glyph;
        ArgandGlyphPresentation kind;
        uint8_t columns[4]; /* narrow/narrow, narrow/wide, wide/narrow, wide/wide */
    } cases[] = {
        { BYTES("a" ACCENT), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 1, 1} },
        { BYTES(CJK ACCENT), ARGAND_GLYPH_PRESENTATION_TEXT, {2, 2, 2, 2} },
        { BYTES("\xef\xbc\xa1"), ARGAND_GLYPH_PRESENTATION_TEXT, {2, 2, 2, 2} }, /* Fullwidth A */
        { BYTES("\xc2\xb7"), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 2, 2} }, /* Middle dot */
        { BYTES("\xd8\x80\xd9\xa1"), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 1, 1} }, /* Visible prepend */
        { BYTES("\xe1\x80\xab"), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 1, 1} }, /* UAX #29 spacing exception */
        { BYTES("\xe0\xb8\xb3"), ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK, {1, 1, 1, 1} }, /* Thai SARA AM */
        { BYTES(ACCENT ACCENT), ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK, {1, 1, 1, 1} },
        { BYTES("\xe0\xa4\xbe"), ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK, {1, 1, 1, 1} }, /* Mc */
        { BYTES("\xef\xbe\x9e"), ARGAND_GLYPH_PRESENTATION_ISOLATED_MARK, {1, 1, 1, 1} }, /* Extend Lm */
        { BYTES(HEART VS15), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 2, 2} },
        { BYTES(HEART VS16), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES("A" VS16), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 1, 1} },
        { BYTES("\xe2\x8c\x9a" VS15), ARGAND_GLYPH_PRESENTATION_TEXT, {2, 2, 2, 2} }, /* Watch */
        { BYTES(TWO_HEARTS VS15), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} }, /* No registered VS15 */
        { BYTES(HEART ZWJ HEART), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES(HEART VS15 ZWJ HEART), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 2, 2} },
        { BYTES("1" KEYCAP), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES("\xdb\x9d" "1" KEYCAP), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES("\xdb\x9d" "1" VS16 KEYCAP), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES("#" VS16 KEYCAP), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES("#" VS15 KEYCAP), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 1, 1} },
        { BYTES(RI_A RI_B), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES(POINT_UP TONE), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES(THUMB TONE ZWJ THUMB), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES(TONE), ARGAND_GLYPH_PRESENTATION_EMOJI, {1, 2, 1, 2} },
        { BYTES("A" TONE), ARGAND_GLYPH_PRESENTATION_TEXT, {1, 1, 1, 1} },
        { BYTES("\xe2\x81\xa7"), ARGAND_GLYPH_INVISIBLE, {0, 0, 0, 0} }, /* RLI */
        { BYTES("\xe2\x80\x8b"), ARGAND_GLYPH_INVISIBLE, {0, 0, 0, 0} }, /* ZWSP */
        { BYTES(VS16), ARGAND_GLYPH_INVISIBLE, {0, 0, 0, 0} },
        { BYTES("\0"), ARGAND_GLYPH_PRESENTATION_REPLACEMENT, {1, 1, 1, 1} },
        { BYTES("\x1b"), ARGAND_GLYPH_PRESENTATION_REPLACEMENT, {1, 1, 1, 1} },
        { BYTES("\xc2\x9b"), ARGAND_GLYPH_PRESENTATION_REPLACEMENT, {1, 1, 1, 1} },
        { BYTES("\xef\xbf\xb9"), ARGAND_GLYPH_PRESENTATION_REPLACEMENT, {1, 1, 1, 1} }, /* Annotation */
        { BYTES("\t"), ARGAND_GLYPH_TAB, {0, 0, 0, 0} },
        { BYTES("\r\n"), ARGAND_GLYPH_LINE_BREAK, {0, 0, 0, 0} },
        { BYTES("\r"), ARGAND_GLYPH_LINE_BREAK, {0, 0, 0, 0} },
        { BYTES("\n"), ARGAND_GLYPH_LINE_BREAK, {0, 0, 0, 0} },
        { BYTES("\xc2\x85"), ARGAND_GLYPH_LINE_BREAK, {0, 0, 0, 0} },
        { BYTES("\xe2\x80\xa8"), ARGAND_GLYPH_LINE_BREAK, {0, 0, 0, 0} },
    };
    const ArgandWidthPolicy policies[] = {
        {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_ONE}, {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
        {.ambiguous = ARGAND_WIDTH_TWO, .emoji = ARGAND_WIDTH_ONE}, {.ambiguous = ARGAND_WIDTH_TWO, .emoji = ARGAND_WIDTH_TWO},
    };
    for (size_t i = 0; i < COUNT(cases); ++i) {
        for (size_t p = 0; p < COUNT(policies); ++p) {
            ArgandGlyphMetrics metrics;
            CHECK(argand_glyph_measure(cases[i].glyph, policies[p], &metrics) == ARGAND_RESULT_OK);
            CHECK(metrics.presentation == cases[i].kind && metrics.columns == cases[i].columns[p]);
        }
    }
    const ArgandByteView bad[] = { {NULL, 0}, {NULL, 5}, BYTES("ab"), BYTES("\r\n\n"), BYTES("\xff") };
    ArgandGlyphMetrics untouched = { .presentation = ARGAND_GLYPH_PRESENTATION_EMOJI, .columns = 42 };
    for (size_t i = 0; i < COUNT(bad); ++i) {
        CHECK(argand_glyph_measure(bad[i], policies[0], &untouched) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(untouched.presentation == ARGAND_GLYPH_PRESENTATION_EMOJI && untouched.columns == 42);
    }
    CHECK(argand_glyph_measure(BYTES("a"), (ArgandWidthPolicy){0}, &untouched) == ARGAND_RESULT_INVALID_ARGUMENT);
    return true;
}

typedef struct Allocation {
    void *pointer;
    size_t bytes, alignment;
} Allocation;

typedef struct Heap {
    Allocation live[20];
    size_t count, calls, fail_at;
    bool valid;
} Heap;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    if (++heap->calls == heap->fail_at) return NULL;
    void *pointer = malloc(bytes);
    if (!pointer) return NULL;
    if (heap->count == COUNT(heap->live) || !bytes || !alignment ||
        (uintptr_t)pointer % alignment) {
        heap->valid = false;
        free(pointer);
        return NULL;
    }
    heap->live[heap->count++] = (Allocation){ pointer, bytes, alignment };
    return pointer;
}

static void release(void *context, void *pointer, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    for (size_t i = 0; i < heap->count; ++i) {
        if (heap->live[i].pointer != pointer) continue;
        if (heap->live[i].bytes != bytes || heap->live[i].alignment != alignment)
            heap->valid = false;
        heap->live[i] = heap->live[--heap->count];
        free(pointer);
        return;
    }
    heap->valid = false;
}

static bool text_allocation(void)
{
    Heap heap = { .valid = true };
    ArgandAllocator allocator = { .context = &heap, .allocate = allocate, .release = release };
    ArgandText *text = NULL;
    for (size_t i = 1; i <= 3; ++i) {
        heap.fail_at = heap.calls + i;
        CHECK(argand_text_create(&allocator, BYTES("kept"), &text) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!text && heap.count == 0 && heap.valid);
    }
    heap.fail_at = 0;
    CHECK(argand_text_create(&allocator, BYTES("kept"), &text) == ARGAND_RESULT_OK);
    /* Descriptor is copied. The context itself remains live. */
    allocator.release = NULL;
    const ArgandByteView original = argand_text_bytes(text);
    const ArgandClusterId first = cluster_id(text, 0, 0, 1);
    const ArgandClusterId last = cluster_id(text, 3, 3, 4);
    CHECK(first && last && heap.count == 3);
    for (size_t i = 1; i <= 2; ++i) {
        heap.fail_at = heap.calls + i;
        CHECK(argand_text_replace(text, RANGE(1, 3), BYTES(CJK)) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(heap.count == 3 && heap.valid && argand_text_bytes(text).data == original.data);
        CHECK(equal_bytes(original, BYTES("kept")) && cluster_id(text, 3, 3, 4) == last);
    }
    heap.fail_at = 0;
    CHECK(argand_text_replace(text, RANGE(1, 3), BYTES(CJK)) == ARGAND_RESULT_OK);
    CHECK(cluster_id(text, 0, 0, 1) == first && cluster_id(text, 1, 1, 4) == last + 1);
    CHECK(cluster_id(text, 2, 4, 5) == last && argand_text_cluster_count(text) == 3);
    argand_text_destroy(text);
    CHECK(heap.count == 0 && heap.valid);
    CHECK(argand_text_create(&allocator, BYTES(""), &text) == ARGAND_RESULT_INVALID_ARGUMENT);
    return true;
}

static const ArgandCellStyle style = { .foreground = {1, 2, 3, 4}, .background = {5, 6, 7, 8} };

static bool verify_cell(const ArgandFrame *frame, ArgandCellPoint cell, int32_t lead_x,
                        uint8_t columns, ArgandByteView glyph, ArgandOwnerToken owner)
{
    ArgandCellView view;
    CHECK(argand_frame_cell(frame, cell, &view) == ARGAND_RESULT_OK);
    CHECK(view.lead.x == lead_x && view.lead.y == cell.y && view.glyph_columns == columns);
    CHECK(view.owner == owner && equal_bytes(view.glyph, glyph));
    if (columns) {
        CHECK(view.style.foreground.red == 1 && view.style.foreground.alpha == 4);
        CHECK(view.style.background.red == 5 && view.style.background.alpha == 8);
    } else {
        CHECK(!view.glyph.data && view.style.foreground.alpha == 0 &&
              view.style.background.alpha == 0);
    }
    return true;
}

static bool cell_storage(void)
{
    Heap heap = { .valid = true };
    const ArgandAllocator allocator = { .context = &heap, .allocate = allocate, .release = release };
    ArgandFrame *frame = NULL;
    for (size_t i = 1; i <= 2; ++i) {
        heap.fail_at = heap.calls + i;
        CHECK(argand_frame_create(&allocator, SIZE(5, 2), &frame) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!frame && heap.count == 0 && heap.valid);
    }
    heap.fail_at = 0;
    CHECK(argand_frame_create(&allocator, SIZE(5, 2), &frame) == ARGAND_RESULT_OK);
    const ArgandByteView empty = {0};
    CHECK(verify_cell(frame, CELL(1, 0), 1, 0, empty, 0));
    char glyph[] = WIDE;
    CHECK(argand_frame_set_glyph(frame, CELL(1, 0), BYTES(glyph), 2, style, 12) == ARGAND_RESULT_OK);
    glyph[0] = 'X';
    CHECK(verify_cell(frame, CELL(2, 0), 1, 2, BYTES(WIDE), 12));
    ArgandCellView original;
    CHECK(argand_frame_cell(frame, CELL(2, 0), &original) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, CELL(2, 0), BYTES("X"), 1, style, 7) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_set_glyph(frame, CELL(4, 0), BYTES(WIDE), 2, style, 6) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_frame_set_glyph(frame, CELL(-1, 0), BYTES("X"), 1, style, 6) == ARGAND_RESULT_OUT_OF_RANGE);
    const ArgandByteView bad[] = { BYTES(""), BYTES("\xff"), BYTES("ab"), BYTES("\x1b"),
                               BYTES("\t"), BYTES("\r\n"), BYTES(VS16) };
    for (size_t i = 0; i < COUNT(bad); ++i) {
        CHECK(argand_frame_set_glyph(frame, CELL(1, 0), bad[i], 1, style, 8) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    /* A lone combining mark is a cell's glyph as given; the presenter adds
     * its dotted circle. The cell under it is restored for the checks below. */
    CHECK(argand_frame_set_glyph(frame, CELL(0, 1), BYTES(ACCENT), 1, style, 8) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(0, 1), 0, 1, BYTES(ACCENT), 8));
    CHECK(argand_frame_clear_glyph(frame, CELL(0, 1)) == ARGAND_RESULT_OK);
    heap.fail_at = heap.calls + 1;
    CHECK(argand_frame_set_glyph(frame, CELL(0, 0), BYTES(WIDE), 2, style, 8) ==
          ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(heap.count == 3 && verify_cell(frame, CELL(2, 0), 1, 2, BYTES(WIDE), 12));
    heap.fail_at = heap.calls + 1;
    CHECK(argand_frame_resize(frame, SIZE(2, 1)) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_frame_size(frame).columns == 5 && argand_frame_size(frame).rows == 2);
    ArgandCellView still_live;
    CHECK(argand_frame_cell(frame, CELL(2, 0), &still_live) == ARGAND_RESULT_OK);
    CHECK(still_live.glyph.data == original.glyph.data && equal_bytes(original.glyph, BYTES(WIDE)));
    heap.fail_at = 0;
    /* Installing from an overlapping borrowed glyph copies before eviction. */
    CHECK(argand_frame_set_glyph(frame, CELL(0, 0), original.glyph, 2, style, 8) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(1, 0), 0, 2, BYTES(WIDE), 8));
    CHECK(verify_cell(frame, CELL(2, 0), 2, 0, empty, 0));
    /* The same from a glyph held in its cell: the borrow points into the cell that is overwritten. */
    CHECK(argand_frame_set_glyph(frame, CELL(2, 1), BYTES(CJK), 2, style, 5) == ARGAND_RESULT_OK);
    ArgandCellView held;
    CHECK(argand_frame_cell(frame, CELL(2, 1), &held) == ARGAND_RESULT_OK);
    const size_t before_held = heap.calls;
    CHECK(argand_frame_set_glyph(frame, CELL(1, 1), held.glyph, 2, style, 6) == ARGAND_RESULT_OK);
    CHECK(heap.calls == before_held && verify_cell(frame, CELL(2, 1), 1, 2, BYTES(CJK), 6));
    CHECK(verify_cell(frame, CELL(3, 1), 3, 0, empty, 0));
    CHECK(argand_frame_clear_glyph(frame, CELL(1, 1)) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, CELL(0, 0), BYTES("X"), 1, style, 9) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(1, 0), 1, 0, empty, 0));
    CHECK(argand_frame_set_glyph(frame, CELL(1, 0), BYTES(CJK), 2, style, 4) == ARGAND_RESULT_OK);
    CHECK(argand_frame_clear_glyph(frame, CELL(2, 0)) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(1, 0), 1, 0, empty, 0));
    CHECK(verify_cell(frame, CELL(2, 0), 2, 0, empty, 0));
    CHECK(argand_frame_set_glyph(frame, CELL(1, 0), BYTES(CJK), 2, style, 4) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame, CELL(0, 1), BYTES(CJK), 2, style, 1) == ARGAND_RESULT_OK);
    CHECK(argand_frame_resize(frame, SIZE(UINT32_MAX, 0)) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_frame_resize(frame, SIZE((uint32_t)INT32_MAX + 1, (uint32_t)INT32_MAX + 1)) ==
          ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_frame_resize(frame, SIZE(2, 2)) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(0, 0), 0, 1, BYTES("X"), 9));
    CHECK(verify_cell(frame, CELL(1, 0), 1, 0, empty, 0));
    CHECK(verify_cell(frame, CELL(1, 1), 0, 2, BYTES(CJK), 1));
    CHECK(argand_frame_resize(frame, SIZE(4, 1)) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(0, 0), 0, 1, BYTES("X"), 9));
    CHECK(verify_cell(frame, CELL(2, 0), 2, 0, empty, 0));
    CHECK(argand_frame_cell(frame, CELL(1, 1), &still_live) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(still_live.owner == 12 && still_live.lead.x == 1);
    CHECK(argand_frame_resize(frame, SIZE(0, (uint32_t)INT32_MAX + 1)) == ARGAND_RESULT_OK);
    CHECK(argand_frame_size(frame).rows == (uint32_t)INT32_MAX + 1 && heap.count == 1);
    CHECK(argand_frame_cell(frame, CELL(0, 0), &still_live) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_frame_resize(frame, SIZE(1, 1)) == ARGAND_RESULT_OK);
    CHECK(verify_cell(frame, CELL(0, 0), 0, 0, empty, 0));
    CHECK(argand_frame_clear_glyph(frame, CELL(0, 0)) == ARGAND_RESULT_OK);
    argand_frame_destroy(frame);
    CHECK(heap.count == 0 && heap.valid);
    return true;
}

int main(void)
{
    if (!owned_text() || !resegmentation() || !width_policy() ||
        !text_allocation() || !cell_storage())
        return 1;
    puts("PASS: owned text, edits and resegmentation, all four width policies, "
         "frame footprints, and transactional allocator failures.");
    return 0;
}
