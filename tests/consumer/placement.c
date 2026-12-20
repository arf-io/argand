#include <argand/placement.h>

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

static ArgandCellRect rect(int32_t x, int32_t y, uint32_t columns, uint32_t rows)
{
    return (ArgandCellRect){{x, y}, {columns, rows}};
}

static ArgandCellSize size(uint32_t columns, uint32_t rows) { return (ArgandCellSize){columns, rows}; }

static bool same(ArgandCellRect a, ArgandCellRect b)
{
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.size.columns == b.size.columns && a.size.rows == b.size.rows;
}

/* Places and checks where it went, on which side, and whether it moved or shrank. */
static void expect(ArgandCellRect anchor, ArgandCellSize wanted_size, ArgandPlaceSide wanted, ArgandAlign align,
                   ArgandCellRect want, ArgandPlaceSide side, bool moved, bool smaller, int line)
{
    ArgandPlaced p;
    memset(&p, 0xa5, sizeof p);
    const ArgandResult r = argand_place(anchor, wanted_size, rect(0, 0, 40, 12), wanted, align, &p);
    if (r != ARGAND_RESULT_OK || !same(p.rect, want) || p.side != side || p.moved != moved || p.smaller != smaller) {
        fprintf(stderr, "line %d: got %d at %d,%d %ux%u side %d moved %d smaller %d\n", line, (int)r, p.rect.origin.x,
                p.rect.origin.y, p.rect.size.columns, p.rect.size.rows, (int)p.side, (int)p.moved, (int)p.smaller);
        ++failures;
    }
}

int main(void)
{
    const ArgandAlign start = ARGAND_ALIGN_START;
    /* A dropdown under its name, where it fits. */
    expect(rect(2, 1, 6, 1), size(10, 4), ARGAND_PLACE_BELOW, start, rect(2, 2, 10, 4), ARGAND_PLACE_BELOW, false, false, __LINE__);
    /* Near the bottom it opens upwards. */
    expect(rect(2, 10, 6, 1), size(10, 4), ARGAND_PLACE_BELOW, start, rect(2, 6, 10, 4), ARGAND_PLACE_ABOVE, false, false, __LINE__);
    /* Near the right edge it stays below and moves left. */
    expect(rect(35, 1, 4, 1), size(10, 4), ARGAND_PLACE_BELOW, start, rect(30, 2, 10, 4), ARGAND_PLACE_BELOW, true, false, __LINE__);
    /* A menu in a menu goes to the left of its row when the right has no room. */
    expect(rect(20, 3, 12, 1), size(10, 5), ARGAND_PLACE_RIGHT, start, rect(10, 3, 10, 5), ARGAND_PLACE_LEFT, false, false, __LINE__);
    /* Too tall above and below: beside the anchor, moved up to stay inside. */
    expect(rect(0, 5, 4, 2), size(6, 8), ARGAND_PLACE_BELOW, start, rect(4, 4, 6, 8), ARGAND_PLACE_RIGHT, true, false, __LINE__);
    /* No side holds it: the wanted side when the rooms are equal, made smaller. */
    expect(rect(0, 5, 40, 2), size(50, 8), ARGAND_PLACE_BELOW, start, rect(0, 7, 40, 5), ARGAND_PLACE_BELOW, false, true, __LINE__);
    /* The side with more room when neither holds it. */
    expect(rect(0, 3, 40, 1), size(8, 10), ARGAND_PLACE_ABOVE, start, rect(0, 4, 8, 8), ARGAND_PLACE_BELOW, false, true, __LINE__);
    /* At the pointer in the corner: above it, moved left. */
    expect(rect(39, 11, 0, 0), size(8, 3), ARGAND_PLACE_BELOW, start, rect(32, 8, 8, 3), ARGAND_PLACE_ABOVE, true, false, __LINE__);
    /* Lined up by the middle and by the end. */
    expect(rect(10, 0, 10, 1), size(4, 2), ARGAND_PLACE_BELOW, ARGAND_ALIGN_CENTER, rect(13, 1, 4, 2), ARGAND_PLACE_BELOW, false, false, __LINE__);
    expect(rect(10, 0, 10, 1), size(4, 2), ARGAND_PLACE_BELOW, ARGAND_ALIGN_END, rect(16, 1, 4, 2), ARGAND_PLACE_BELOW, false, false, __LINE__);
    expect(rect(4, 2, 1, 6), size(3, 2), ARGAND_PLACE_RIGHT, ARGAND_ALIGN_END, rect(5, 6, 3, 2), ARGAND_PLACE_RIGHT, false, false, __LINE__);
    /* An anchor that covers the area leaves no room: it goes over it, inside. */
    expect(rect(0, 0, 40, 12), size(10, 3), ARGAND_PLACE_BELOW, start, rect(0, 9, 10, 3), ARGAND_PLACE_BELOW, true, false, __LINE__);
    /* An anchor outside the area: the box still lands inside. */
    expect(rect(-20, -5, 4, 1), size(6, 3), ARGAND_PLACE_BELOW, start, rect(0, 0, 6, 3), ARGAND_PLACE_BELOW, true, false, __LINE__);

    /* An anchor above the area and a box taller than it: inside, made smaller. */
    expect(rect(-20, -5, 4, 1), size(6, 14), ARGAND_PLACE_BELOW, start, rect(0, 0, 6, 12), ARGAND_PLACE_BELOW, true, true, __LINE__);
    /* An anchor right of the area: a box going right lands inside it. */
    expect(rect(60, 2, 2, 1), size(5, 3), ARGAND_PLACE_RIGHT, start, rect(35, 2, 5, 3), ARGAND_PLACE_LEFT, true, false, __LINE__);

    /* Refused, and nothing written. */
    ArgandPlaced p, before;
    memset(&p, 0x5a, sizeof p);
    before = p;
    const ArgandCellRect area = rect(0, 0, 40, 12), anchor = rect(1, 1, 2, 1);
    CHECK(argand_place(anchor, size(4, 2), area, ARGAND_PLACE_BELOW, start, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(0, 2), area, ARGAND_PLACE_BELOW, start, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(4, 0), area, ARGAND_PLACE_BELOW, start, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(4, 2), rect(0, 0, 0, 12), ARGAND_PLACE_BELOW, start, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(4, 2), rect(0, 0, 40, 0), ARGAND_PLACE_BELOW, start, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(4, 2), area, (ArgandPlaceSide)4, start, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(4, 2), area, ARGAND_PLACE_BELOW, (ArgandAlign)3, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_place(anchor, size(4, 2), rect(INT32_MAX - 2, 0, 10, 4), ARGAND_PLACE_BELOW, start, &p) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(memcmp(&p, &before, sizeof p) == 0);

    if (failures) {
        fprintf(stderr, "placement: %d failed\n", failures);
        return 1;
    }
    printf("placement: ok\n");
    return 0;
}
