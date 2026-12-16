/* CFF (Compact Font Format 1) tables and Type 2 charstrings, after the
 * Adobe CFF specification (TN 5176) and Type 2 charstring format (TN 5177). */
#include "outline_cff.h"

#include <string.h>

enum { stack_limit = 48, call_limit = 10, max_hints = 96 };
ARGAND_DECLARE_ALIGNMENT(CffIndex);

static bool inside(size_t n, size_t offset, size_t length) { return offset <= n && length <= n - offset; }

static uint32_t read_offset(const unsigned char *p, unsigned size)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < size; ++i) v = v << 8 | p[i];
    return v;
}

/* Parse an INDEX at *at and advance past it. */
static ArgandResult read_index(const unsigned char *t, size_t n, size_t *at, CffIndex *out)
{
    if (!inside(n, *at, 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t count = (uint32_t)(t[*at] << 8 | t[*at + 1]);
    if (!count) {
        *out = (CffIndex){0, 0, 0, 0};
        *at += 2;
        return ARGAND_RESULT_OK;
    }
    if (!inside(n, *at + 2, 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned size = t[*at + 2];
    if (size < 1 || size > 4) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t offsets = *at + 3;
    if (!inside(n, offsets, ((size_t)count + 1) * size)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t data = offsets + ((size_t)count + 1) * size - 1;
    uint32_t previous = read_offset(t + offsets, size);
    if (previous != 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (uint32_t i = 1; i <= count; ++i) {
        const uint32_t v = read_offset(t + offsets + (size_t)i * size, size);
        if (v < previous) return ARGAND_RESULT_INVALID_ARGUMENT;
        previous = v;
    }
    if (!inside(n, data, previous)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (CffIndex){offsets, data, count, size};
    *at = data + previous;
    return ARGAND_RESULT_OK;
}

static bool index_item(const unsigned char *t, const CffIndex *x, uint32_t i, size_t *start, size_t *end)
{
    if (i >= x->count) return false;
    *start = x->data + read_offset(t + x->offsets + (size_t)i * x->off_size, x->off_size);
    *end = x->data + read_offset(t + x->offsets + ((size_t)i + 1) * x->off_size, x->off_size);
    return true;
}

/* A DICT: operands then an operator. Up to 48 operands are kept. */
typedef struct DictEntry { int op; double operand[48]; int count; } DictEntry;

static ArgandResult dict_next(const unsigned char *t, size_t end, size_t *at, DictEntry *e)
{
    e->count = 0;
    while (*at < end) {
        const unsigned b = t[(*at)++];
        double v;
        if (b <= 21) {
            if (b == 12) {
                if (*at >= end) return ARGAND_RESULT_INVALID_ARGUMENT;
                e->op = 1200 + t[(*at)++];
            } else {
                e->op = (int)b;
            }
            return ARGAND_RESULT_OK;
        }
        if (b >= 32 && b <= 246) v = (int)b - 139;
        else if (b >= 247 && b <= 250) {
            if (*at >= end) return ARGAND_RESULT_INVALID_ARGUMENT;
            v = ((int)b - 247) * 256 + t[(*at)++] + 108;
        } else if (b >= 251 && b <= 254) {
            if (*at >= end) return ARGAND_RESULT_INVALID_ARGUMENT;
            v = -((int)b - 251) * 256 - t[(*at)++] - 108;
        } else if (b == 28) {
            if (end - *at < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
            v = (int16_t)(t[*at] << 8 | t[*at + 1]);
            *at += 2;
        } else if (b == 29) {
            if (end - *at < 4) return ARGAND_RESULT_INVALID_ARGUMENT;
            v = (int32_t)read_offset(t + *at, 4);
            *at += 4;
        } else if (b == 30) {
            /* A real: nibbles until 0xf. Only its extent matters here. */
            bool done = false;
            while (!done) {
                if (*at >= end) return ARGAND_RESULT_INVALID_ARGUMENT;
                const unsigned byte = t[(*at)++];
                done = (byte & 15) == 15 || (byte >> 4) == 15;
            }
            v = 0;
        } else {
            return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        if (e->count >= 48) return ARGAND_RESULT_INVALID_ARGUMENT;
        e->operand[e->count++] = v;
    }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static bool whole(double v, double limit) { return v >= 0 && v <= limit && v == (double)(int64_t)v; }

/* The Subrs of a Private DICT at [offset, offset + size). */
static ArgandResult private_subrs(const unsigned char *t, size_t n, double size, double offset, CffIndex *out)
{
    *out = (CffIndex){0, 0, 0, 0};
    if (!whole(size, (double)n) || !whole(offset, (double)n) || !inside(n, (size_t)offset, (size_t)size))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t start = (size_t)offset, end = start + (size_t)size;
    for (size_t at = start; at < end;) {
        DictEntry e;
        const ArgandResult r = dict_next(t, end, &at, &e);
        if (r != ARGAND_RESULT_OK) return r;
        if (e.op == 19 && e.count == 1) {
            if (!whole(e.operand[0], (double)n) || e.operand[0] + (double)start > (double)n)
                return ARGAND_RESULT_INVALID_ARGUMENT;
            size_t where = start + (size_t)e.operand[0];
            return read_index(t, n, &where, out);
        }
    }
    return ARGAND_RESULT_OK;
}

void argand_cff_release(Cff *cff, const ArgandAllocator *allocator)
{
    if (cff->local_subrs) argand_release(allocator, cff->local_subrs, cff->local_count * sizeof(CffIndex),
                                         ARGAND_ALIGNMENT(CffIndex));
    cff->local_subrs = NULL;
}

ArgandResult argand_cff_parse(const unsigned char *t, size_t n, uint32_t glyphs, const ArgandAllocator *allocator, Cff *out)
{
    if (n < 4 || t[0] != 1 || t[2] < 4 || t[2] > n) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t at = t[2];
    CffIndex names, tops, strings, global;
    ArgandResult r = read_index(t, n, &at, &names);
    if (r == ARGAND_RESULT_OK) r = read_index(t, n, &at, &tops);
    if (r == ARGAND_RESULT_OK) r = read_index(t, n, &at, &strings);
    if (r == ARGAND_RESULT_OK) r = read_index(t, n, &at, &global);
    if (r != ARGAND_RESULT_OK) return r;
    if (tops.count != 1) return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t start, end;
    index_item(t, &tops, 0, &start, &end);
    double charstrings = -1, private_size = -1, private_offset = -1, fd_array = -1, fd_select = -1;
    bool cid = false;
    for (size_t p = start; p < end;) {
        DictEntry e;
        r = dict_next(t, end, &p, &e);
        if (r != ARGAND_RESULT_OK) return r;
        if (e.op == 17 && e.count == 1) charstrings = e.operand[0];
        else if (e.op == 18 && e.count == 2) { private_size = e.operand[0]; private_offset = e.operand[1]; }
        else if (e.op == 1206 && (e.count != 1 || e.operand[0] != 2)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        else if (e.op == 1230) cid = true;
        else if (e.op == 1236 && e.count == 1) fd_array = e.operand[0];
        else if (e.op == 1237 && e.count == 1) fd_select = e.operand[0];
    }
    if (!whole(charstrings, (double)n)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Cff cff = {t, n, {0, 0, 0, 0}, global, NULL, 0, 0, glyphs};
    at = (size_t)charstrings;
    r = read_index(t, n, &at, &cff.charstrings);
    if (r != ARGAND_RESULT_OK) return r;
    if (cff.charstrings.count != glyphs) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (cid) {
        if (!whole(fd_array, (double)n) || !whole(fd_select, (double)n)) return ARGAND_RESULT_INVALID_ARGUMENT;
        CffIndex dicts;
        at = (size_t)fd_array;
        r = read_index(t, n, &at, &dicts);
        if (r != ARGAND_RESULT_OK) return r;
        if (!dicts.count || dicts.count > 256) return ARGAND_RESULT_INVALID_ARGUMENT;
        /* FDSelect: every glyph must name an existing dict. */
        const size_t s = (size_t)fd_select;
        if (!inside(n, s, 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (t[s] == 0) {
            if (!inside(n, s + 1, glyphs)) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (uint32_t g = 0; g < glyphs; ++g) if (t[s + 1 + g] >= dicts.count) return ARGAND_RESULT_INVALID_ARGUMENT;
        } else if (t[s] == 3) {
            if (!inside(n, s + 1, 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
            const size_t ranges = (size_t)(t[s + 1] << 8 | t[s + 2]);
            if (!ranges || !inside(n, s + 3, ranges * 3 + 2)) return ARGAND_RESULT_INVALID_ARGUMENT;
            const unsigned char *rg = t + s + 3;
            if (rg[0] || rg[1]) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (size_t i = 0; i < ranges; ++i) {
                const unsigned first = (unsigned)(rg[3 * i] << 8 | rg[3 * i + 1]);
                const unsigned next = (unsigned)(rg[3 * i + 3] << 8 | rg[3 * i + 4]);
                if (next <= first || rg[3 * i + 2] >= dicts.count) return ARGAND_RESULT_INVALID_ARGUMENT;
            }
            if ((unsigned)(rg[3 * ranges] << 8 | rg[3 * ranges + 1]) < glyphs) return ARGAND_RESULT_INVALID_ARGUMENT;
        } else {
            return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        }
        cff.fd_select = s;
        cff.local_count = dicts.count;
    } else {
        cff.local_count = 1;
    }
    cff.local_subrs = argand_allocate(allocator, cff.local_count * sizeof(CffIndex), ARGAND_ALIGNMENT(CffIndex));
    if (!cff.local_subrs) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t i = 0; i < cff.local_count; ++i) cff.local_subrs[i] = (CffIndex){0, 0, 0, 0};
    if (cid) {
        CffIndex dicts;
        at = (size_t)fd_array;
        read_index(t, n, &at, &dicts);
        for (uint32_t i = 0; i < dicts.count && r == ARGAND_RESULT_OK; ++i) {
            index_item(t, &dicts, i, &start, &end);
            for (size_t p = start; p < end && r == ARGAND_RESULT_OK;) {
                DictEntry e;
                r = dict_next(t, end, &p, &e);
                if (r == ARGAND_RESULT_OK && e.op == 18 && e.count == 2)
                    r = private_subrs(t, n, e.operand[0], e.operand[1], &cff.local_subrs[i]);
            }
        }
    } else if (private_size >= 0) {
        r = private_subrs(t, n, private_size, private_offset, &cff.local_subrs[0]);
    }
    if (r != ARGAND_RESULT_OK) {
        argand_cff_release(&cff, allocator);
        return r;
    }
    *out = cff;
    return ARGAND_RESULT_OK;
}

static int32_t bias(uint32_t count) { return count < 1240 ? 107 : count < 33900 ? 1131 : 32768; }

typedef struct Machine {
    const Cff *cff;
    const CffPath *path;
    const CffIndex *local;
    double stack[stack_limit];
    int top;
    double x, y;
    int stems;
    bool width_done, open, ended;
} Machine;

static ArgandResult move_to(Machine *m, double dx, double dy)
{
    ArgandResult r = ARGAND_RESULT_OK;
    if (m->open) r = m->path->close(m->path->user);
    m->x += dx;
    m->y += dy;
    m->open = true;
    return r == ARGAND_RESULT_OK ? m->path->move(m->path->user, m->x, m->y) : r;
}

static ArgandResult line_to(Machine *m, double dx, double dy)
{
    if (!m->open) return ARGAND_RESULT_INVALID_ARGUMENT;
    m->x += dx;
    m->y += dy;
    return m->path->line(m->path->user, m->x, m->y);
}

static ArgandResult curve_to(Machine *m, double dx1, double dy1, double dx2, double dy2, double dx3, double dy3)
{
    if (!m->open) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double x1 = m->x + dx1, y1 = m->y + dy1, x2 = x1 + dx2, y2 = y1 + dy2;
    m->x = x2 + dx3;
    m->y = y2 + dy3;
    return m->path->cubic(m->path->user, x1, y1, x2, y2, m->x, m->y);
}

/* The first stack-clearing operator may carry the advance width first. */
static void width(Machine *m, bool extra)
{
    if (m->width_done) return;
    m->width_done = true;
    if (extra) {
        memmove(m->stack, m->stack + 1, (size_t)(m->top - 1) * sizeof *m->stack);
        m->top -= 1;
    }
}

static ArgandResult run(Machine *m, const unsigned char *code, size_t length, int depth)
{
    if (depth > call_limit) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double *s = m->stack;
    for (size_t at = 0; at < length && !m->ended;) {
        const unsigned b = code[at++];
        if (b >= 32 || b == 28) {
            double v;
            if (b == 28) {
                if (length - at < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
                v = (int16_t)(code[at] << 8 | code[at + 1]);
                at += 2;
            } else if (b <= 246) {
                v = (int)b - 139;
            } else if (b <= 250) {
                if (at >= length) return ARGAND_RESULT_INVALID_ARGUMENT;
                v = ((int)b - 247) * 256 + code[at++] + 108;
            } else if (b <= 254) {
                if (at >= length) return ARGAND_RESULT_INVALID_ARGUMENT;
                v = -((int)b - 251) * 256 - code[at++] - 108;
            } else {
                if (length - at < 4) return ARGAND_RESULT_INVALID_ARGUMENT;
                v = (int32_t)read_offset(code + at, 4) / 65536.0;
                at += 4;
            }
            if (m->top >= stack_limit) return ARGAND_RESULT_INVALID_ARGUMENT;
            m->stack[m->top++] = v;
            continue;
        }
        ArgandResult r = ARGAND_RESULT_OK;
        int n = m->top, i = 0;
        switch (b) {
        case 1: case 3: case 18: case 23:   /* stems */
            width(m, n % 2);
            m->stems += m->top / 2;
            break;
        case 19: case 20:                  /* hintmask, cntrmask */
            width(m, n % 2);
            m->stems += m->top / 2;
            if (m->stems > max_hints) return ARGAND_RESULT_INVALID_ARGUMENT;
            {
                const size_t bytes = ((size_t)m->stems + 7) / 8;
                if (length - at < bytes) return ARGAND_RESULT_INVALID_ARGUMENT;
                at += bytes;
            }
            break;
        case 21:                           /* rmoveto */
            width(m, n > 2);
            if (m->top < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
            r = move_to(m, s[0], s[1]);
            break;
        case 22: case 4:                   /* hmoveto, vmoveto */
            width(m, n > 1);
            if (m->top < 1) return ARGAND_RESULT_INVALID_ARGUMENT;
            r = b == 22 ? move_to(m, s[0], 0) : move_to(m, 0, s[0]);
            break;
        case 5:                            /* rlineto */
            if (n < 2 || n % 2) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (; i + 1 < n && r == ARGAND_RESULT_OK; i += 2) r = line_to(m, s[i], s[i + 1]);
            break;
        case 6: case 7: {                  /* hlineto, vlineto */
            if (n < 1) return ARGAND_RESULT_INVALID_ARGUMENT;
            bool horizontal = b == 6;
            for (; i < n && r == ARGAND_RESULT_OK; ++i, horizontal = !horizontal)
                r = horizontal ? line_to(m, s[i], 0) : line_to(m, 0, s[i]);
            break;
        }
        case 8:                            /* rrcurveto */
            if (n < 6 || n % 6) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (; i + 5 < n && r == ARGAND_RESULT_OK; i += 6) r = curve_to(m, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4], s[i + 5]);
            break;
        case 24:                           /* rcurveline */
            if (n < 8 || (n - 2) % 6) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (; i + 7 < n && r == ARGAND_RESULT_OK; i += 6) r = curve_to(m, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4], s[i + 5]);
            if (r == ARGAND_RESULT_OK) r = line_to(m, s[i], s[i + 1]);
            break;
        case 25:                           /* rlinecurve */
            if (n < 8 || (n - 6) % 2) return ARGAND_RESULT_INVALID_ARGUMENT;
            for (; i + 6 < n && r == ARGAND_RESULT_OK; i += 2) r = line_to(m, s[i], s[i + 1]);
            if (r == ARGAND_RESULT_OK) r = curve_to(m, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4], s[i + 5]);
            break;
        case 26: {                         /* vvcurveto */
            if (n < 4 || (n % 4 && n % 4 != 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
            double dx1 = 0;
            if (n % 4) dx1 = s[i++];
            for (; i + 3 < n && r == ARGAND_RESULT_OK; i += 4, dx1 = 0) r = curve_to(m, dx1, s[i], s[i + 1], s[i + 2], 0, s[i + 3]);
            break;
        }
        case 27: {                         /* hhcurveto */
            if (n < 4 || (n % 4 && n % 4 != 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
            double dy1 = 0;
            if (n % 4) dy1 = s[i++];
            for (; i + 3 < n && r == ARGAND_RESULT_OK; i += 4, dy1 = 0) r = curve_to(m, s[i], dy1, s[i + 1], s[i + 2], s[i + 3], 0);
            break;
        }
        case 30: case 31: {                /* vhcurveto, hvcurveto */
            if (n < 4 || (n % 4 && n % 4 != 1)) return ARGAND_RESULT_INVALID_ARGUMENT;
            bool horizontal = b == 31;
            for (; i + 3 < n && r == ARGAND_RESULT_OK; i += 4, horizontal = !horizontal) {
                const double last = i + 5 == n ? s[i + 4] : 0;
                r = horizontal ? curve_to(m, s[i], 0, s[i + 1], s[i + 2], last, s[i + 3]) :
                                 curve_to(m, 0, s[i], s[i + 1], s[i + 2], s[i + 3], last);
            }
            break;
        }
        case 10: case 29: {                /* callsubr, callgsubr */
            if (n < 1) return ARGAND_RESULT_INVALID_ARGUMENT;
            const CffIndex *subrs = b == 10 ? m->local : &m->cff->global_subrs;
            const double index = s[--m->top] + bias(subrs->count);
            size_t start, end;
            if (!(index >= 0 && index < subrs->count) || !index_item(m->cff->table, subrs, (uint32_t)index, &start, &end))
                return ARGAND_RESULT_INVALID_ARGUMENT;
            r = run(m, m->cff->table + start, end - start, depth + 1);
            if (r != ARGAND_RESULT_OK) return r;
            continue;                      /* The stack carries on through a call. */
        }
        case 11:                           /* return */
            return ARGAND_RESULT_OK;
        case 14:                           /* endchar */
            width(m, n == 1 || n == 5);
            if (m->top >= 4) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;  /* seac accents */
            if (m->open) r = m->path->close(m->path->user);
            m->open = false;
            m->ended = true;
            break;
        case 12: {
            if (at >= length) return ARGAND_RESULT_INVALID_ARGUMENT;
            const unsigned op = code[at++];
            if (op == 35) {                /* flex */
                if (n != 13) return ARGAND_RESULT_INVALID_ARGUMENT;
                r = curve_to(m, s[0], s[1], s[2], s[3], s[4], s[5]);
                if (r == ARGAND_RESULT_OK) r = curve_to(m, s[6], s[7], s[8], s[9], s[10], s[11]);
            } else if (op == 34) {         /* hflex */
                if (n != 7) return ARGAND_RESULT_INVALID_ARGUMENT;
                const double y0 = m->y;
                r = curve_to(m, s[0], 0, s[1], s[2], s[3], 0);
                if (r == ARGAND_RESULT_OK) r = curve_to(m, s[4], 0, s[5], y0 - m->y, s[6], 0);
            } else if (op == 36) {         /* hflex1 */
                if (n != 9) return ARGAND_RESULT_INVALID_ARGUMENT;
                const double y0 = m->y;
                r = curve_to(m, s[0], s[1], s[2], s[3], s[4], 0);
                if (r == ARGAND_RESULT_OK) r = curve_to(m, s[5], 0, s[6], s[7], s[8], y0 - (m->y + s[7]));
            } else if (op == 37) {         /* flex1 */
                if (n != 11) return ARGAND_RESULT_INVALID_ARGUMENT;
                const double x0 = m->x, y0 = m->y;
                double dx = 0, dy = 0;
                for (int k = 0; k < 10; k += 2) { dx += s[k]; dy += s[k + 1]; }
                const bool horizontal = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy);
                r = curve_to(m, s[0], s[1], s[2], s[3], s[4], s[5]);
                if (r == ARGAND_RESULT_OK) {
                    const double ex = horizontal ? s[10] : x0 - (m->x + s[6] + s[8]);
                    const double ey = horizontal ? y0 - (m->y + s[7] + s[9]) : s[10];
                    r = curve_to(m, s[6], s[7], s[8], s[9], ex, ey);
                }
            } else {
                return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            }
            break;
        }
        default:
            return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        if (r != ARGAND_RESULT_OK) return r;
        m->top = 0;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cff_glyph(const Cff *cff, uint32_t glyph, const CffPath *path)
{
    size_t start, end;
    if (!index_item(cff->table, &cff->charstrings, glyph, &start, &end)) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t dict = 0;
    if (cff->fd_select) {
        const unsigned char *s = cff->table + cff->fd_select;
        if (s[0] == 0) {
            dict = s[1 + glyph];
        } else {
            const size_t ranges = (size_t)(s[1] << 8 | s[2]);
            for (size_t i = 0; i < ranges; ++i) {
                const unsigned first = (unsigned)(s[3 + 3 * i] << 8 | s[4 + 3 * i]);
                const unsigned next = (unsigned)(s[6 + 3 * i] << 8 | s[7 + 3 * i]);
                if (glyph >= first && glyph < next) { dict = s[5 + 3 * i]; break; }
            }
        }
    }
    Machine m = {cff, path, &cff->local_subrs[dict], {0}, 0, 0, 0, 0, false, false, false};
    ArgandResult r = run(&m, cff->table + start, end - start, 0);
    if (r == ARGAND_RESULT_OK && m.open) r = path->close(path->user);
    return r;
}
