#include <argand/placement.h>

#include <stdint.h>

/* Edges as 64-bit numbers, so that an origin and a size never overflow. */
typedef struct Edges { int64_t x0, y0, x1, y1; } Edges;

static Edges edges(ArgandCellRect r)
{
    return (Edges){r.origin.x, r.origin.y, (int64_t)r.origin.x + r.size.columns, (int64_t)r.origin.y + r.size.rows};
}

static bool vertical(ArgandPlaceSide side) { return side == ARGAND_PLACE_BELOW || side == ARGAND_PLACE_ABOVE; }

/* Below and above, right and left, are pairs one apart. */
static ArgandPlaceSide opposite(ArgandPlaceSide side) { return (ArgandPlaceSide)((unsigned)side ^ 1u); }

static int64_t area_along(Edges area, ArgandPlaceSide side);

/* The columns or rows between the anchor and the area's edge on a side, never
 * more than the area has: an anchor outside the area has the whole area. */
static int64_t room(Edges anchor, Edges area, ArgandPlaceSide side)
{
    const int64_t r = side == ARGAND_PLACE_BELOW ? area.y1 - anchor.y1
                    : side == ARGAND_PLACE_ABOVE ? anchor.y0 - area.y0
                    : side == ARGAND_PLACE_RIGHT ? area.x1 - anchor.x1
                                                 : anchor.x0 - area.x0;
    const int64_t most = area_along(area, side);
    return r <= 0 ? 0 : r > most ? most : r;
}

/* What a side needs along itself and across it, and what the area has across it. */
static int64_t along(ArgandCellSize size, ArgandPlaceSide side) { return vertical(side) ? size.rows : size.columns; }
static int64_t across(ArgandCellSize size, ArgandPlaceSide side) { return vertical(side) ? size.columns : size.rows; }
static int64_t area_across(Edges area, ArgandPlaceSide side) { return vertical(side) ? area.x1 - area.x0 : area.y1 - area.y0; }
static int64_t area_along(Edges area, ArgandPlaceSide side) { return vertical(side) ? area.y1 - area.y0 : area.x1 - area.x0; }

/* Whole on a side: room for all of it there, and an area wide enough to move it into. */
static bool fits(Edges anchor, Edges area, ArgandCellSize size, ArgandPlaceSide side)
{
    return room(anchor, area, side) >= along(size, side) && area_across(area, side) >= across(size, side);
}

/* Keep [start, start + length) inside [low, high); says whether it moved. */
static bool keep_inside(int64_t *start, int64_t length, int64_t low, int64_t high)
{
    const int64_t was = *start;
    if (*start + length > high) *start = high - length;
    if (*start < low) *start = low;
    return *start != was;
}

ArgandResult argand_place(ArgandCellRect anchor, ArgandCellSize size, ArgandCellRect area, ArgandPlaceSide wanted,
                          ArgandAlign align, ArgandPlaced *out)
{
    if (!out || !size.columns || !size.rows || !area.size.columns || !area.size.rows ||
        (unsigned)wanted > ARGAND_PLACE_LEFT || (unsigned)align > ARGAND_ALIGN_END)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const Edges a = edges(anchor), z = edges(area);
    if (z.x1 > INT32_MAX || z.y1 > INT32_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;

    const bool v = vertical(wanted);
    const ArgandPlaceSide order[4] = {wanted, opposite(wanted), v ? ARGAND_PLACE_RIGHT : ARGAND_PLACE_BELOW,
                                      v ? ARGAND_PLACE_LEFT : ARGAND_PLACE_ABOVE};
    ArgandPlaceSide side = wanted;
    bool whole = false;
    for (int i = 0; i < 4 && !whole; ++i)
        if (fits(a, z, size, order[i])) side = order[i], whole = true;
    if (!whole && room(a, z, opposite(wanted)) > room(a, z, wanted)) side = opposite(wanted);

    ArgandPlaced p = {.side = side};
    const int64_t r = room(a, z, side);
    int64_t length = along(size, side), width = across(size, side);
    /* Smaller only after the sides and the moves have had their turn: to the
     * room on the side, or, with none there, to the area. */
    const int64_t most = r > 0 ? r : area_along(z, side);
    if (length > most) length = most, p.smaller = true;
    if (width > area_across(z, side)) width = area_across(z, side), p.smaller = true;

    const bool vs = vertical(side);
    int64_t start = side == ARGAND_PLACE_BELOW ? a.y1 : side == ARGAND_PLACE_ABOVE ? a.y0 - length
                  : side == ARGAND_PLACE_RIGHT ? a.x1 : a.x0 - length;
    const int64_t first = vs ? a.x0 : a.y0, last = vs ? a.x1 : a.y1;
    int64_t line = align == ARGAND_ALIGN_START ? first : align == ARGAND_ALIGN_END ? last - width
                 : first + (last - first - width) / 2;
    p.moved = keep_inside(&start, length, vs ? z.y0 : z.x0, vs ? z.y1 : z.x1);
    p.moved = keep_inside(&line, width, vs ? z.x0 : z.y0, vs ? z.x1 : z.y1) || p.moved;

    p.rect = vs ? (ArgandCellRect){{(int32_t)line, (int32_t)start}, {(uint32_t)width, (uint32_t)length}}
                : (ArgandCellRect){{(int32_t)start, (int32_t)line}, {(uint32_t)length, (uint32_t)width}};
    *out = p;
    return ARGAND_RESULT_OK;
}
