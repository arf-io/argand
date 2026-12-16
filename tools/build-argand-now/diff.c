/* The lines that differ between two texts: the shortest way from one to the other (Myers, "An O(ND) Difference Algorithm
 * and Its Variations", 1986), shown with three lines around each change. */
#include "source.h"

#include <stdlib.h>
#include <string.h>

enum { AROUND = 3, WAY_MOST = 2400 };       /* more edits than that, and what is left counts as one change */

static Piece *cut(const char *bytes, size_t count, int *lines)
{
    size_t n = 0;
    for (size_t i = 0; i < count; ++i) n += bytes[i] == '\n';
    if (count && bytes[count - 1] != '\n') ++n;
    Piece *piece = malloc((n + 1) * sizeof *piece);
    if (!piece) return NULL;
    for (size_t i = 0, at = 0; i < n; ++i) {
        const char *end = memchr(bytes + at, '\n', count - at);
        const size_t long_ = end ? (size_t)(end - bytes) - at : count - at;
        piece[i] = (Piece){bytes + at, long_ && bytes[at + long_ - 1] == '\r' ? long_ - 1 : long_};
        at += long_ + 1;
    }
    *lines = (int)n;
    return piece;
}

static bool same(Piece a, Piece b) { return a.count == b.count && !memcmp(a.bytes, b.bytes, a.count); }

/* Marks the lines that go and those that come. */
static bool mark(const Piece *a, int n, const Piece *b, int m, char *gone, char *come)
{
    int head = 0;
    while (head < n && head < m && same(a[head], b[head])) ++head;
    while (n > head && m > head && same(a[n - 1], b[m - 1])) --n, --m;
    a += head, b += head, gone += head, come += head;
    n -= head, m -= head;
    const int most = n + m < WAY_MOST ? n + m : WAY_MOST;
    if (!most) return true;
    /* v[k] is how far down a the best way on diagonal k has come; a copy is kept for each number of edits. */
    int *all = calloc((size_t)most * 2 + 3, sizeof *all), **kept = calloc((size_t)most + 1, sizeof *kept);
    bool good = all && kept, found = false;
    int edits = 0, *const v = good ? all + most + 1 : NULL;
    for (int d = 0; good && !found && d <= most; ++d) {
        edits = d;
        kept[d] = malloc(((size_t)d * 2 + 3) * sizeof **kept);
        if (!kept[d]) { good = false; break; }
        memcpy(kept[d], v - d - 1, ((size_t)d * 2 + 3) * sizeof **kept);
        for (int k = -d; k <= d; k += 2) {
            int x = k == -d || (k != d && v[k - 1] < v[k + 1]) ? v[k + 1] : v[k - 1] + 1, y = x - k;
            while (x < n && y >= 0 && y < m && same(a[x], b[y])) ++x, ++y;
            v[k] = x;
            if (k == n - m && x >= n) { found = true; break; }
        }
    }
    if (good && !found) { memset(gone, 1, (size_t)n); memset(come, 1, (size_t)m); }
    for (int d = edits, x = n, y = m; good && found && d > 0; --d) {
        const int *was = kept[d] + d + 1, k = x - y;
        const bool down = k == -d || (k != d && was[k - 1] < was[k + 1]);
        const int from = down ? k + 1 : k - 1, before = was[from];
        if (down) come[before - from] = 1;
        else gone[before] = 1;
        x = before;
        y = before - from;
    }
    for (int d = 0; kept && d <= most; ++d) free(kept[d]);
    free(kept);
    free(all);
    return good;
}

static bool add_row(DiffRow **rows, int *count, int *room, DiffRow row)
{
    if (*count == *room) {
        const int more = *room ? *room * 2 : 64;
        DiffRow *to = realloc(*rows, (size_t)more * sizeof *to);
        if (!to) return false;
        *rows = to;
        *room = more;
    }
    (*rows)[(*count)++] = row;
    return true;
}

bool diff_make(Diff *diff, const char *old_bytes, size_t old_count, const char *new_bytes, size_t new_count)
{
    *diff = (Diff){0};
    if ((old_count && memchr(old_bytes, 0, old_count)) || (new_count && memchr(new_bytes, 0, new_count))) { diff->binary = true; return true; }
    diff->old_line = cut(old_count ? old_bytes : "", old_count, &diff->old_lines);
    diff->new_line = cut(new_count ? new_bytes : "", new_count, &diff->new_lines);
    char *gone = calloc((size_t)diff->old_lines + 1, 1), *come = calloc((size_t)diff->new_lines + 1, 1);
    bool good = diff->old_line && diff->new_line && gone && come && mark(diff->old_line, diff->old_lines, diff->new_line, diff->new_lines, gone, come);
    int inline_room = 0, beside_room = 0;
    for (int a = 0, b = 0; good && (a < diff->old_lines || b < diff->new_lines);) {
        int same_lines = 0;
        while (a + same_lines < diff->old_lines && !gone[a + same_lines] && !come[b + same_lines]) ++same_lines;
        if (same_lines) {
            const bool first = !a && !b, last = a + same_lines == diff->old_lines && b + same_lines == diff->new_lines;
            const int before = first ? 0 : AROUND, after = last ? 0 : AROUND;       /* lines after the change above, and before the one below */
            const bool leave = same_lines > before + after;
            for (int i = 0; good && i < same_lines; ++i) {
                DiffRow row = {.kind = ROW_SAME, .from = a + i + 1, .to = b + i + 1};
                if (leave && i == before) { row = (DiffRow){.kind = ROW_GAP, .from = same_lines - before - after, .to = same_lines - before - after}; }
                good = add_row(&diff->inline_row, &diff->inline_rows, &inline_room, row) && add_row(&diff->beside_row, &diff->beside_rows, &beside_room, row);
                if (row.kind == ROW_GAP) i += same_lines - before - after - 1;
            }
            a += same_lines;
            b += same_lines;
            continue;
        }
        int out = 0, in = 0;
        while (a + out < diff->old_lines && gone[a + out]) ++out;
        while (b + in < diff->new_lines && come[b + in]) ++in;
        if (!out && !in) { good = false; break; }
        for (int i = 0; good && i < out; ++i) good = add_row(&diff->inline_row, &diff->inline_rows, &inline_room, (DiffRow){.kind = ROW_REMOVED, .from = a + i + 1});
        for (int i = 0; good && i < in; ++i) good = add_row(&diff->inline_row, &diff->inline_rows, &inline_room, (DiffRow){.kind = ROW_ADDED, .to = b + i + 1});
        for (int i = 0; good && (i < out || i < in); ++i)
            good = add_row(&diff->beside_row, &diff->beside_rows, &beside_room, (DiffRow){.kind = ROW_BOTH, .from = i < out ? a + i + 1 : 0, .to = i < in ? b + i + 1 : 0});
        a += out;
        b += in;
        diff->removed += out;
        diff->added += in;
    }
    free(gone);
    free(come);
    if (!good) diff_free(diff);
    return good;
}

void diff_free(Diff *diff)
{
    free(diff->old_line);
    free(diff->new_line);
    free(diff->inline_row);
    free(diff->beside_row);
    *diff = (Diff){0};
}

static bool goes_on(char byte) { return ((unsigned char)byte & 0xc0) == 0x80; }

void diff_common(Piece a, Piece b, size_t *start, size_t *end)
{
    const size_t most = a.count < b.count ? a.count : b.count;
    size_t s = 0, e = 0;
    while (s < most && a.bytes[s] == b.bytes[s]) ++s;
    while (s && ((s < a.count && goes_on(a.bytes[s])) || (s < b.count && goes_on(b.bytes[s])))) --s;
    while (e < most - s && a.bytes[a.count - 1 - e] == b.bytes[b.count - 1 - e]) ++e;
    while (e && goes_on(a.bytes[a.count - e])) --e;
    *start = s;
    *end = e;
}
