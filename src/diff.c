#include <argand/diff.h>

#include "heap_internal.h"

enum {
    CONTEXT = 3,
    MAX_BYTES = 16 * 1024 * 1024,
    MAX_LINES = 1024 * 1024,
    DEEP = 1024,                /* How far a comparison looks from both ends before it takes the best there is. */
    DEEP_LONG = 256, LONG = 65536,
    DEEP_WORDS = 64, DEEP_MANY_WORDS = 12, MANY_WORDS = 4096,
    PAIRS = 10000,              /* Lines taken out times lines put in, for which the best pairs are looked for. */
    WORDS = 65536,              /* A longer line has one mark at most. */
    ALIKE = 500                 /* Of a thousand. */
};

typedef struct Line {
    uint32_t begin, count, before, after, other, mark, marks;
    uint8_t kind;
    bool unended;
} Line;

typedef struct Part { uint32_t begin, end; } Part;

typedef struct Section {
    uint32_t first, count, before, after, removed, added;
    Part title, old_title;
    uint8_t kind;
} Section;

struct ArgandDiff {
    ArgandAllocator allocator;
    char *text;
    Line *lines;
    Section *sections;
    Part *marks;
    uint32_t line_room, section_room, mark_count, mark_room;
    ArgandDiffInfo info;
    bool patch;
};

/* What comparing needs and gives back at its end. */
typedef struct Work {
    ArgandDiff *diff;
    int32_t *reach;             /* Two times 2 * DEEP + 5: how far each diagonal was followed, from the front and from the back. */
    uint32_t *best;             /* For the pairs. */
    void *words;                /* For the parts of two lines, room for word_room of them. */
    uint32_t word_room;
} Work;

/* The smallest set of changes between two rows of numbers */

typedef struct Box { uint32_t a0, a1, b0, b1; } Box;

/* A point on a shortest way through the box: both ways, from its first corner and from its last, one step further each time
 * until they meet. Neither side is empty, and their first and last numbers differ, so it is never a corner. */
static void middle(int32_t *front, int32_t *back, const uint32_t *a, const uint32_t *b, Box box, int32_t deep, uint32_t *at_a, uint32_t *at_b)
{
    const int32_t n = (int32_t)(box.a1 - box.a0), m = (int32_t)(box.b1 - box.b0), delta = n - m;
    a += box.a0;
    b += box.b0;
    for (int32_t d = 0; ; ++d) {
        for (int32_t side = 0; side < 2; ++side) {
            int32_t *mine = side ? back : front;
            const int32_t *other = side ? front : back;
            mine[-d - 1] = mine[d + 1] = -1;
            for (int32_t k = -d; k <= d; k += 2) {
                int32_t x = d ? -1 : 0;
                if (k < -m || k > n) { mine[k] = -1; continue; }
                if (d) {
                    if (k > -d && mine[k - 1] >= 0 && mine[k - 1] < n) x = mine[k - 1] + 1;
                    if (k < d && mine[k + 1] > x && mine[k + 1] - k <= m) x = mine[k + 1];
                }
                if (x >= 0) {
                    int32_t y = x - k;
                    if (side) while (x < n && y < m && a[n - 1 - x] == b[m - 1 - y]) { ++x; ++y; }
                    else while (x < n && y < m && a[x] == b[y]) { ++x; ++y; }
                }
                mine[k] = x;
                /* The front meets a way of one step less from the back, or the back one of as many from the front. */
                const int32_t z = delta - k, near = side ? d : d - 1;
                if (x < 0 || (delta & 1) == side || z < -near || z > near || other[z] < 0 || x + other[z] < n) continue;
                *at_a = box.a0 + (uint32_t)(side ? n - x : x);
                *at_b = box.b0 + (uint32_t)(side ? m - (x - k) : x - k);
                return;
            }
        }
        if (d < deep) continue;
        int32_t far = -1;
        for (int32_t side = 0; side < 2; ++side)
            for (int32_t k = -d; k <= d; k += 2) {
                const int32_t x = (side ? back : front)[k], y = x - k;
                if (x < 0 || x + y <= far) continue;
                far = x + y;
                *at_a = box.a0 + (uint32_t)(side ? n - x : x);
                *at_b = box.b0 + (uint32_t)(side ? m - y : y);
            }
        return;
    }
}

static void compare(Work *work, const uint32_t *a, uint32_t n, const uint32_t *b, uint32_t m, int32_t deep, bool *gone, bool *fresh)
{
    int32_t *front = work->reach + DEEP + 2, *back = front + 2 * DEEP + 5;
    Box waiting[40], box = {0, n, 0, m};
    uint32_t count = 0;
    for (;;) {
        while (box.a0 < box.a1 && box.b0 < box.b1 && a[box.a0] == b[box.b0]) { ++box.a0; ++box.b0; }
        while (box.a0 < box.a1 && box.b0 < box.b1 && a[box.a1 - 1] == b[box.b1 - 1]) { --box.a1; --box.b1; }
        if (box.a0 == box.a1 || box.b0 == box.b1) {
            while (box.a0 < box.a1) gone[box.a0++] = true;
            while (box.b0 < box.b1) fresh[box.b0++] = true;
            if (!count) return;
            box = waiting[--count];
            continue;
        }
        uint32_t x = 0, y = 0;
        middle(front, back, a, b, box, deep, &x, &y);
        const Box first = {box.a0, x, box.b0, y}, rest = {x, box.a1, y, box.b1};
        /* The smaller one now: each that waits is then at most half of the one before, and forty are enough for any size. */
        const bool small = (x - box.a0) + (y - box.b0) <= (box.a1 - x) + (box.b1 - y);
        waiting[count++] = small ? rest : first;
        box = small ? first : rest;
    }
}

/* Rows that grow */

static bool room(const ArgandAllocator *allocator, void **rows, uint32_t *capacity, uint32_t count, size_t size)
{
    if (count < *capacity) return true;
    const uint32_t next = *capacity ? *capacity * 2 : 32;
    void *grown = argand_heap_resize(allocator, *rows, (size_t)next * size);
    if (!grown) return false;
    *rows = grown;
    *capacity = next;
    return true;
}

static Line *add_line(ArgandDiff *diff, uint8_t kind, uint32_t before, uint32_t after, uint32_t begin, uint32_t count, bool unended)
{
    void *rows = diff->lines;
    if (!room(&diff->allocator, &rows, &diff->line_room, diff->info.lines, sizeof(Line))) return NULL;
    diff->lines = (Line *)rows;
    Line *line = &diff->lines[diff->info.lines++];
    *line = (Line){.begin=begin,.count=count,.before=before,.after=after,.other=ARGAND_DIFF_NONE,.kind=kind,.unended=unended};
    diff->info.removed += kind == ARGAND_DIFF_REMOVED;
    diff->info.added += kind == ARGAND_DIFF_ADDED;
    return line;
}

static Section *add_section(ArgandDiff *diff, uint8_t kind, uint32_t before, uint32_t after)
{
    void *rows = diff->sections;
    if (!room(&diff->allocator, &rows, &diff->section_room, diff->info.sections, sizeof(Section))) return NULL;
    diff->sections = (Section *)rows;
    Section *section = &diff->sections[diff->info.sections++];
    *section = (Section){.first=diff->info.lines,.before=before,.after=after,.kind=kind};
    return section;
}

static bool add_mark(ArgandDiff *diff, Line *line, uint32_t begin, uint32_t end)
{
    if (begin == end) return true;
    void *rows = diff->marks;
    if (!room(&diff->allocator, &rows, &diff->mark_room, diff->mark_count, sizeof(Part))) return false;
    diff->marks = (Part *)rows;
    if (!line->marks) line->mark = diff->mark_count;
    diff->marks[diff->mark_count++] = (Part){begin,end};
    ++line->marks;
    return true;
}

/* What changed within a line */

static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
static bool is_word(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (unsigned char)c >= 0x80;
}

/* Words, spaces, and every other character by itself. What is beyond ASCII is never cut. */
static uint32_t split_words(const char *text, uint32_t count, Part *out)
{
    uint32_t parts = 0;
    for (uint32_t i = 0; i < count; ) {
        const uint32_t begin = i++;
        if (is_word(text[begin])) while (i < count && is_word(text[i])) ++i;
        else if (is_space(text[begin])) while (i < count && is_space(text[i])) ++i;
        out[parts++] = (Part){begin,i};
    }
    return parts;
}

static uint32_t hash_bytes(const char *text, size_t count)
{
    uint64_t hash = 0xcbf29ce484222325u;
    for (size_t i = 0; i < count; ++i) hash = (hash ^ (unsigned char)text[i]) * 0x100000001b3u;
    return (uint32_t)(hash ^ hash >> 32);
}

/* One mark for all between the ends that are the same. */
static bool mark_middle(ArgandDiff *diff, Line *old, Line *new, bool *ok)
{
    const char *a = diff->text + old->begin, *b = diff->text + new->begin;
    const uint32_t least = old->count < new->count ? old->count : new->count, most = old->count + new->count - least;
    uint32_t head = 0, tail = 0;
    while (head < least && a[head] == b[head]) ++head;
    while (tail < least - head && a[old->count - 1 - tail] == b[new->count - 1 - tail]) ++tail;
    /* Not within a character. */
    while (head && ((head < old->count && ((unsigned char)a[head] & 0xc0) == 0x80) ||
                    (head < new->count && ((unsigned char)b[head] & 0xc0) == 0x80))) --head;
    while (tail && ((unsigned char)a[old->count - tail] & 0xc0) == 0x80) --tail;
    if (((uint64_t)head + tail) * 5 < (uint64_t)most * 2) return false;
    *ok = add_mark(diff, old, head, old->count - tail) && add_mark(diff, new, head, new->count - tail);
    return true;
}

static bool mark_words(ArgandDiff *diff, Line *line, const Part *parts, uint32_t count, const bool *changed)
{
    const char *text = diff->text + line->begin;
    for (uint32_t i = 0; i < count; ) {
        if (!changed[i]) { ++i; continue; }
        const uint32_t begin = i;
        uint32_t end = ++i;
        /* Two changed words with only a space between them are one change. */
        for (; i < count && (changed[i] || is_space(text[parts[i].begin])); ++i) if (changed[i]) end = i + 1;
        if (!add_mark(diff, line, parts[begin].begin, parts[end - 1].end)) return false;
        i = end;
    }
    return true;
}

/* Makes two lines a pair and marks what differs. Not if they have too little in common, unless they are known to be alike. */
static bool join(Work *work, uint32_t removed, uint32_t added, bool alike)
{
    ArgandDiff *diff = work->diff;
    Line *old = &diff->lines[removed], *new = &diff->lines[added];
    const uint32_t total = old->count + new->count;
    bool ok = true;
    if (old->count > WORDS || new->count > WORDS) {
        if (!mark_middle(diff, old, new, &ok) && !alike) return true;
    } else {
        uint32_t slots = 4;
        while (slots < total * 2) slots *= 2;
        if (total > work->word_room || !work->words) {
            const uint32_t next = total < 512 ? 512 : total;
            uint32_t most = 4;
            while (most < next * 2) most *= 2;
            void *words = argand_heap_alloc(&diff->allocator, (size_t)next * (sizeof(Part) + sizeof(uint32_t) + sizeof(bool)) + (size_t)most * sizeof(uint32_t));
            if (!words) return false;
            argand_heap_free(&diff->allocator, work->words);
            work->words = words;
            work->word_room = next;
        }
        Part *parts = (Part *)work->words;
        uint32_t *ids = (uint32_t *)(void *)(parts + work->word_room), *table = ids + work->word_room;
        uint32_t top = 4;
        while (top < work->word_room * 2) top *= 2;
        bool *changed = (bool *)(table + top);
        const char *a = diff->text + old->begin, *b = diff->text + new->begin;
        const uint32_t n = split_words(a, old->count, parts), m = split_words(b, new->count, parts + n);
        memset(table, 0xff, (size_t)slots * sizeof *table);
        memset(changed, 0, n + m);
        for (uint32_t i = 0; i < n + m; ++i) {
            const char *at = (i < n ? a : b) + parts[i].begin;
            const uint32_t length = parts[i].end - parts[i].begin;
            uint32_t slot = hash_bytes(at, length) & (slots - 1);
            for (; table[slot] != UINT32_MAX; slot = (slot + 1) & (slots - 1)) {
                const Part held = parts[table[slot]];
                if (held.end - held.begin == length && !memcmp((table[slot] < n ? a : b) + held.begin, at, length)) break;
            }
            if (table[slot] == UINT32_MAX) table[slot] = i;
            ids[i] = table[slot];
        }
        compare(work, ids, n, ids + n, m, n + m > MANY_WORDS ? DEEP_MANY_WORDS : DEEP_WORDS, changed, changed + n);
        uint32_t common = 0, longer = 0, other = 0;
        for (uint32_t i = 0; i < n + m; ++i) {
            const uint32_t length = is_space((i < n ? a : b)[parts[i].begin]) ? 0 : parts[i].end - parts[i].begin;
            if (i < n) { longer += length; common += changed[i] ? 0 : length; }
            else other += length;
        }
        if (other > longer) longer = other;
        if (!alike && common * 5 < longer * 2) return true;
        ok = mark_words(diff, old, parts, n, changed) && mark_words(diff, new, parts + n, m, changed + n);
    }
    old->other = added;
    new->other = removed;
    return ok;
}

/* How much of the longer line the shorter one has at its beginning and end, of a thousand. The spaces around do not count. */
static uint32_t likeness(const ArgandDiff *diff, const Line *old, const Line *new)
{
    enum { FAR = 4096 };
    const char *a = diff->text + old->begin, *b = diff->text + new->begin;
    uint32_t n = old->count, m = new->count, head = 0, tail = 0;
    while (n && is_space(*a)) { ++a; --n; }
    while (m && is_space(*b)) { ++b; --m; }
    while (n && is_space(a[n - 1])) --n;
    while (m && is_space(b[m - 1])) --m;
    if (!n || !m) return n == m ? 1000 : 0;
    const uint32_t least = n < m ? n : m;
    while (head < least && head < FAR && a[head] == b[head]) ++head;
    while (tail < least - head && tail < FAR && a[n - 1 - tail] == b[m - 1 - tail]) ++tail;
    return (uint32_t)((uint64_t)(head + tail) * 1000 / (n > m ? n : m));
}

static bool join_in_turn(Work *work, uint32_t removed, uint32_t r, uint32_t added, uint32_t a)
{
    for (uint32_t i = 0; i < r && i < a; ++i) if (!join(work, removed + i, added + i, false)) return false;
    return true;
}

/* Which line became which, for lines taken out and the ones put in at that place. Pairs never cross. */
static bool pair(Work *work, uint32_t removed, uint32_t r, uint32_t added, uint32_t a)
{
    ArgandDiff *diff = work->diff;
    if (!r || !a) return true;
    if ((uint64_t)r * a > PAIRS) return join_in_turn(work, removed, r, added, a);
    if (!work->best) {
        work->best = (uint32_t *)argand_heap_alloc(&diff->allocator, (2 * PAIRS + 2) * sizeof *work->best);
        if (!work->best) return false;
    }
    uint32_t *best = work->best;
    const uint32_t wide = a + 1;
    memset(best + r * wide, 0, wide * sizeof *best);
    for (uint32_t i = r; i-- > 0; ) {
        best[i * wide + a] = 0;
        for (uint32_t j = a; j-- > 0; ) {
            const uint32_t like = likeness(diff, &diff->lines[removed + i], &diff->lines[added + j]);
            uint32_t most = best[(i + 1) * wide + j];
            if (best[i * wide + j + 1] > most) most = best[i * wide + j + 1];
            if (like >= ALIKE && best[(i + 1) * wide + j + 1] + like > most) most = best[(i + 1) * wide + j + 1] + like;
            best[i * wide + j] = most;
        }
    }
    uint32_t i = 0, j = 0, from_i = 0, from_j = 0;
    while (i < r && j < a) {
        const uint32_t like = likeness(diff, &diff->lines[removed + i], &diff->lines[added + j]);
        if (like >= ALIKE && best[i * wide + j] == best[(i + 1) * wide + j + 1] + like) {
            if (!join_in_turn(work, removed + from_i, i - from_i, added + from_j, j - from_j) ||
                !join(work, removed + i, added + j, true)) return false;
            from_i = ++i;
            from_j = ++j;
        } else if (best[i * wide + j] == best[(i + 1) * wide + j]) ++i;
        else ++j;
    }
    return join_in_turn(work, removed + from_i, r - from_i, added + from_j, a - from_j);
}

/* Two texts */

typedef struct Row { uint32_t begin, count, id; } Row;      /* The count with its line end. */

static size_t count_rows(ArgandByteView text)
{
    size_t rows = text.count && text.data[text.count - 1] != '\n';
    for (size_t i = 0; i < text.count; ++i) rows += text.data[i] == '\n';
    return rows;
}

static void split_rows(const char *text, uint32_t begin, uint32_t end, Row *rows)
{
    while (begin < end) {
        const char *stop = (const char *)memchr(text + begin, '\n', end - begin);
        const uint32_t next = stop ? (uint32_t)(stop - text) + 1 : end;
        *rows++ = (Row){.begin=begin,.count=next - begin};
        begin = next;
    }
}

typedef struct Hunk { uint32_t a0, a1, b0, b1; } Hunk;

/* A run of lines that are only new, or only gone, can often stand a little higher or lower and mean the same. It goes as low as
 * it can, or as low as it ends in an empty line: then a function is new as a whole, and not from the end of the one before. */
static void slide(const char *text, const Row *rows, uint32_t *begin, uint32_t *end, uint32_t up, uint32_t down)
{
    while (up && rows[*begin - 1].id == rows[*end - 1].id) { --*begin; --*end; --up; ++down; }
    uint32_t lowest = 0, empty = UINT32_MAX;
    for (uint32_t step = 0; ; ++step) {
        const Row last = rows[*end + step - 1];
        uint32_t i = 0;
        while (i < last.count && (is_space(text[last.begin + i]) || text[last.begin + i] == '\n')) ++i;
        if (i == last.count) empty = step;
        lowest = step;
        if (step == down || rows[*begin + step].id != rows[*end + step].id) break;
    }
    if (empty != UINT32_MAX) lowest = empty;
    *begin += lowest;
    *end += lowest;
}

static bool put_same(ArgandDiff *diff, const Row *a, uint32_t first_a, uint32_t first_b, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        const Row row = a[first_a + i];
        const bool ended = diff->text[row.begin + row.count - 1] == '\n';
        if (!add_line(diff, ARGAND_DIFF_SAME, first_a + i + 1, first_b + i + 1, row.begin, row.count - ended, !ended)) return false;
    }
    return true;
}

static bool put_changed(ArgandDiff *diff, const Row *rows, uint32_t begin, uint32_t end, uint8_t kind)
{
    for (uint32_t i = begin; i < end; ++i) {
        const bool ended = diff->text[rows[i].begin + rows[i].count - 1] == '\n';
        if (!add_line(diff, kind, kind == ARGAND_DIFF_REMOVED ? i + 1 : 0, kind == ARGAND_DIFF_ADDED ? i + 1 : 0,
                      rows[i].begin, rows[i].count - ended, !ended)) return false;
    }
    return true;
}

/* The lines and sections, out of what changed. */
static bool put_all(Work *work, const Row *a, uint32_t n, const Row *b, uint32_t m, const Hunk *hunks, uint32_t count,
                    uint32_t context, bool whole)
{
    ArgandDiff *diff = work->diff;
    uint32_t i = 0, j = 0;
    bool open = false;
    if (!n && !m) return true;
    for (uint32_t h = 0; h <= count; ++h) {
        const Hunk none = {n, n, m, m}, hunk = h < count ? hunks[h] : none;
        const uint32_t gap = hunk.a0 - i;
        const uint32_t before = h ? context : 0, after = h < count ? context : 0;
        /* A row that says a single line is hidden takes as much room as that line. */
        const bool fold = !whole && gap > 1 && (uint64_t)before + after + 1 < gap;
        const uint32_t kept = fold ? before : gap;
        if (!open && (kept || (!fold && h < count))) {
            if (!add_section(diff, ARGAND_DIFF_CHANGED, i + 1, j + 1)) return false;
            open = true;
        }
        if (!put_same(diff, a, i, j, kept)) return false;
        i += kept;
        j += kept;
        if (fold) {
            const uint32_t hidden = gap - before - after;
            if (!add_section(diff, ARGAND_DIFF_UNCHANGED, i + 1, j + 1) || !put_same(diff, a, i, j, hidden)) return false;
            i += hidden;
            j += hidden;
            open = false;
            if (h < count) {
                if (!add_section(diff, ARGAND_DIFF_CHANGED, i + 1, j + 1) || !put_same(diff, a, i, j, after)) return false;
                open = true;
                i += after;
                j += after;
            }
        }
        const uint32_t removed = diff->info.lines;
        if (!put_changed(diff, a, hunk.a0, hunk.a1, ARGAND_DIFF_REMOVED) || !put_changed(diff, b, hunk.b0, hunk.b1, ARGAND_DIFF_ADDED) ||
            !pair(work, removed, hunk.a1 - hunk.a0, removed + hunk.a1 - hunk.a0, hunk.b1 - hunk.b0)) return false;
        i = hunk.a1;
        j = hunk.b1;
    }
    return true;
}

static ArgandResult compare_texts(Work *work, ArgandByteView before, ArgandByteView after, const ArgandDiffOptions *options)
{
    ArgandDiff *diff = work->diff;
    const ArgandAllocator *allocator = &diff->allocator;
    const size_t rows_a = count_rows(before), rows_b = count_rows(after);
    if (rows_a > MAX_LINES || rows_b > MAX_LINES) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t n = (uint32_t)rows_a, m = (uint32_t)rows_b, all = n + m;
    uint32_t slots = 4;
    while (slots < all * 2) slots *= 2;
    Row *a = (Row *)argand_heap_alloc(allocator, ((size_t)all + 1) * sizeof *a);
    /* The table, then the numbers of the lines that are in both texts, and which lines they are. */
    uint32_t *numbers = (uint32_t *)argand_heap_alloc(allocator, ((size_t)slots + 2 * (size_t)all) * sizeof *numbers);
    bool *flags = (bool *)argand_heap_zalloc(allocator, 4 * (size_t)all + 2);
    Hunk *hunks = NULL;
    uint32_t hunk_count = 0, hunk_room = 0;
    ArgandResult result = ARGAND_RESULT_ALLOCATION_FAILED;
    if (!a || !numbers || !flags) goto done;
    Row *b = a + n;
    split_rows(diff->text, 0, (uint32_t)before.count, a);
    split_rows(diff->text, (uint32_t)before.count, (uint32_t)(before.count + after.count), b);
    /* Lines that are the same get the same number: that of the first of them. */
    memset(numbers, 0xff, (size_t)slots * sizeof *numbers);
    bool *in_a = flags, *in_b = flags + all;
    for (uint32_t i = 0; i < all; ++i) {
        uint32_t slot = hash_bytes(diff->text + a[i].begin, a[i].count) & (slots - 1);
        for (; numbers[slot] != UINT32_MAX; slot = (slot + 1) & (slots - 1)) {
            const Row held = a[numbers[slot]];
            if (held.count == a[i].count && !memcmp(diff->text + held.begin, diff->text + a[i].begin, held.count)) break;
        }
        if (numbers[slot] == UINT32_MAX) numbers[slot] = i;
        a[i].id = numbers[slot];
        (i < n ? in_a : in_b)[a[i].id] = true;
    }
    /* One that the other text does not have changed, whatever else did. The rest is compared. */
    uint32_t *ids = numbers + slots, *lines = ids + all, shared_a = 0, shared = 0;
    bool *changed = flags + 2 * (size_t)all, *found = changed + all;
    for (uint32_t i = 0; i < all; ++i) {
        if (i == n) shared_a = shared;
        if ((i < n ? in_b : in_a)[a[i].id]) { ids[shared] = a[i].id; lines[shared++] = i; }
        else changed[i] = true;
    }
    if (n == all) shared_a = shared;
    compare(work, ids, shared_a, ids + shared_a, shared - shared_a, all > LONG ? DEEP_LONG : DEEP, found, found + shared_a);
    for (uint32_t i = 0; i < shared; ++i) if (found[i]) changed[lines[i]] = true;
    for (uint32_t i = 0, j = 0; i < n || j < m; ) {
        if (i < n && j < m && !changed[i] && !changed[n + j]) { ++i; ++j; continue; }
        void *rows = hunks;
        if (!room(allocator, &rows, &hunk_room, hunk_count, sizeof *hunks)) { hunks = (Hunk *)rows; goto done; }
        hunks = (Hunk *)rows;
        Hunk hunk = {i, i, j, j};
        while (hunk.a1 < n && changed[hunk.a1]) ++hunk.a1;
        while (hunk.b1 < m && changed[n + hunk.b1]) ++hunk.b1;
        i = hunk.a1;
        j = hunk.b1;
        hunks[hunk_count++] = hunk;
    }
    for (uint32_t h = 0; h < hunk_count; ++h) {
        Hunk *hunk = &hunks[h];
        if (hunk->a0 != hunk->a1 && hunk->b0 != hunk->b1) continue;
        /* It never touches the one before or after it: they would be one. */
        const uint32_t up = h ? hunk->a0 - hunks[h - 1].a1 - 1 : hunk->a0;
        const uint32_t down = h + 1 < hunk_count ? hunks[h + 1].a0 - hunk->a1 - 1 : n - hunk->a1;
        if (hunk->a0 == hunk->a1) {
            const uint32_t was = hunk->b0;
            slide(diff->text, b, &hunk->b0, &hunk->b1, up, down);
            hunk->a0 = hunk->a1 = hunk->a0 + hunk->b0 - was;
        } else {
            const uint32_t was = hunk->a0;
            slide(diff->text, a, &hunk->a0, &hunk->a1, up, down);
            hunk->b0 = hunk->b1 = hunk->b0 + hunk->a0 - was;
        }
    }
    if (put_all(work, a, n, b, m, hunks, hunk_count, options->context ? options->context : CONTEXT, options->whole)) result = ARGAND_RESULT_OK;
done:
    argand_heap_free(allocator, hunks);
    argand_heap_free(allocator, flags);
    argand_heap_free(allocator, numbers);
    argand_heap_free(allocator, a);
    return result;
}

/* A patch */

typedef struct Reader {
    Work *work;
    uint32_t at, end;           /* The next line begins at `at`. */
    Part line;                  /* This one, without its end. */
    bool git, named, renamed;   /* Of the file that is open: how its names are written, and whether they are known. */
    bool open;
    uint32_t next_before, next_after;
    bool over_before, over_after;       /* The last line of that text was there. */
} Reader;

static bool next_line(Reader *r)
{
    if (r->at >= r->end) return false;
    const char *text = r->work->diff->text, *stop = (const char *)memchr(text + r->at, '\n', r->end - r->at);
    r->line = (Part){r->at, stop ? (uint32_t)(stop - text) : r->end};
    r->at = stop ? r->line.end + 1 : r->end;
    return true;
}

static bool begins(const Reader *r, Part part, const char *with)
{
    const size_t count = strlen(with);
    return part.end - part.begin >= count && !memcmp(r->work->diff->text + part.begin, with, count);
}

/* A header line may end in a carriage return that came with the mail. */
static Part header(const Reader *r, Part part, uint32_t skip)
{
    part.begin += skip;
    if (part.end > part.begin && r->work->diff->text[part.end - 1] == '\r') --part.end;
    return part;
}

/* git writes a name with other characters than the plain ones in quotes. It gets shorter where it stands. */
static bool unquote(char *text, Part *name)
{
    if (name->begin == name->end || text[name->begin] != '"') return true;
    uint32_t out = ++name->begin, i = out;
    for (; i < name->end && text[i] != '"'; ++i) {
        char c = text[i];
        if (c == '\\') {
            static const char named[] = "abfnrtv\"\\", means[] = "\a\b\f\n\r\t\v\"\\";
            if (++i == name->end) return false;
            const char *found = (const char *)memchr(named, text[i], sizeof named - 1);
            if (found) c = means[found - named];
            else {
                unsigned value = 0, digits = 0;
                for (; digits < 3 && i < name->end && text[i] >= '0' && text[i] <= '7'; ++digits, ++i) value = value * 8 + (unsigned)(text[i] - '0');
                if (digits != 3 || value > 255) return false;
                --i;
                c = (char)value;
            }
        }
        text[out++] = c;
    }
    if (i + 1 != name->end) return false;
    name->end = out;
    return true;
}

static Section *open_file(Reader *r, bool git)
{
    ArgandDiff *diff = r->work->diff;
    r->open = true;
    r->git = git;
    r->named = r->renamed = r->over_before = r->over_after = false;
    r->next_before = r->next_after = 1;
    ++diff->info.files;
    return add_section(diff, ARGAND_DIFF_FILE, 1, 1);
}

static Section *file_of(const Reader *r)
{
    Section *section = &r->work->diff->sections[r->work->diff->info.sections - 1];
    while (section->kind != ARGAND_DIFF_FILE) --section;
    return section;
}

/* "a/NAME b/NAME", the one place that names a file without any lines. Two different names stand in lines of their own. */
static void name_twice(Reader *r, Section *file, Part line)
{
    char *text = r->work->diff->text;
    const uint32_t count = line.end - line.begin;
    if (count < 5 || !(count & 1)) return;
    const uint32_t half = count / 2;
    const Part first = {line.begin, line.begin + half}, second = {line.begin + half + 1, line.end};
    const uint32_t skip = text[first.begin] == '"' ? 3 : 2;
    if (text[first.end] != ' ' || half <= skip || memcmp(text + first.begin + skip, text + second.begin + skip, half - skip)) return;
    Part name = second;
    if (!unquote(text, &name) || name.end - name.begin < 3) return;
    file->title = (Part){name.begin + 2, name.end};
}

/* The name in a line that begins with --- or +++. Nothing for a file that is not there. */
static bool read_name(const Reader *r, Part line, Part *out)
{
    char *text = r->work->diff->text;
    Part name = header(r, line, 4);
    if (name.begin < name.end && text[name.begin] == '"') {
        if (!unquote(text, &name)) return false;
    } else {
        const char *tab = name.end > name.begin ? (const char *)memchr(text + name.begin, '\t', name.end - name.begin) : NULL;
        if (tab) name.end = (uint32_t)(tab - text);
    }
    if (name.begin == name.end) return false;
    if (name.end - name.begin == 9 && !memcmp(text + name.begin, "/dev/null", 9)) name = (Part){0};
    *out = name;
    return true;
}

static bool lettered(const char *text, Part name, char letter)
{
    return name.begin == name.end || (name.end - name.begin > 2 && text[name.begin] == letter && text[name.begin + 1] == '/');
}

static bool same_part(const char *text, Part a, Part b)
{
    return a.end - a.begin == b.end - b.begin && !memcmp(text + a.begin, text + b.begin, a.end - a.begin);
}

static ArgandResult read_names(Reader *r, Part first, Part second)
{
    ArgandDiff *diff = r->work->diff;
    if (!r->open || !r->git || r->named) {
        if (!r->open && diff->info.sections) return ARGAND_RESULT_INVALID_ARGUMENT;       /* Parts of no file came before it. */
        if (!open_file(r, false)) return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    Part old, new;
    if (!read_name(r, first, &old) || !read_name(r, second, &new)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (old.begin == old.end && new.begin == new.end) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (lettered(diff->text, old, 'a') && lettered(diff->text, new, 'b')) {
        if (old.begin != old.end) old.begin += 2;
        if (new.begin != new.end) new.begin += 2;
    }
    r->named = true;
    Section *file = file_of(r);
    if (r->renamed) return ARGAND_RESULT_OK;
    file->title = new.begin != new.end ? new : old;
    file->old_title = (Part){0};
    if (new.begin != new.end && old.begin != old.end && !same_part(diff->text, old, new)) file->old_title = old;
    return ARGAND_RESULT_OK;
}

static bool read_number(const char *text, Part *at, uint32_t *out)
{
    uint64_t value = 0;
    const uint32_t begin = at->begin;
    for (; at->begin < at->end && text[at->begin] >= '0' && text[at->begin] <= '9'; ++at->begin) {
        value = value * 10 + (uint64_t)(text[at->begin] - '0');
        if (value > INT32_MAX) return false;
    }
    *out = (uint32_t)value;
    return at->begin != begin;
}

static bool read_range(const char *text, Part *at, const char *sign, uint32_t *first, uint32_t *count)
{
    if (at->end - at->begin < 2 || memcmp(text + at->begin, sign, 2)) return false;
    at->begin += 2;
    *count = 1;
    if (!read_number(text, at, first)) return false;
    if (at->begin < at->end && text[at->begin] == ',') {
        ++at->begin;
        if (!read_number(text, at, count)) return false;
    }
    /* Of nothing it names the line before it. */
    if (*count ? !*first : *first == INT32_MAX) return false;
    if (!*count) ++*first;
    return true;
}

static ArgandResult read_hunk(Reader *r)
{
    ArgandDiff *diff = r->work->diff;
    const char *text = diff->text;
    Part at = header(r, r->line, 2);
    uint32_t before, before_count, after, after_count;
    if (!read_range(text, &at, " -", &before, &before_count) || !read_range(text, &at, " +", &after, &after_count) ||
        at.end - at.begin < 3 || memcmp(text + at.begin, " @@", 3) || (!before_count && !after_count) ||
        before < r->next_before || after < r->next_after) return ARGAND_RESULT_INVALID_ARGUMENT;
    at.begin += 3;
    if (at.begin < at.end && text[at.begin] == ' ') ++at.begin;
    Section *section = add_section(diff, ARGAND_DIFF_CHANGED, before, after);
    if (!section) return ARGAND_RESULT_ALLOCATION_FAILED;
    section->title = at;
    const uint32_t first = diff->info.lines;
    while (before_count || after_count) {
        if (!next_line(r)) return ARGAND_RESULT_INVALID_ARGUMENT;
        Part line = r->line;
        /* Mail and editors take the space of an empty line away. */
        const bool empty = line.begin == line.end || (line.end - line.begin == 1 && text[line.begin] == '\r');
        const char sign = empty ? ' ' : text[line.begin];
        if (sign == '\\') {
            if (diff->info.lines == first) return ARGAND_RESULT_INVALID_ARGUMENT;
            Line *last = &diff->lines[diff->info.lines - 1];
            last->unended = true;
            r->over_before |= last->kind != ARGAND_DIFF_ADDED;
            r->over_after |= last->kind != ARGAND_DIFF_REMOVED;
            continue;
        }
        const uint8_t kind = sign == '-' ? ARGAND_DIFF_REMOVED : sign == '+' ? ARGAND_DIFF_ADDED : ARGAND_DIFF_SAME;
        const bool old = kind != ARGAND_DIFF_ADDED, new = kind != ARGAND_DIFF_REMOVED;
        if ((kind == ARGAND_DIFF_SAME && sign != ' ') || (old && (!before_count || r->over_before)) || (new && (!after_count || r->over_after)) ||
            diff->info.lines == 2 * MAX_LINES) return ARGAND_RESULT_INVALID_ARGUMENT;
        if (!empty) ++line.begin;
        if (!add_line(diff, kind, old ? before : 0, new ? after : 0, line.begin, line.end - line.begin, false))
            return ARGAND_RESULT_ALLOCATION_FAILED;
        if (old) { ++before; --before_count; }
        if (new) { ++after; --after_count; }
    }
    if (r->at < r->end && text[r->at] == '\\') {
        next_line(r);
        Line *last = &diff->lines[diff->info.lines - 1];
        last->unended = true;
        r->over_before |= last->kind != ARGAND_DIFF_ADDED;
        r->over_after |= last->kind != ARGAND_DIFF_REMOVED;
    }
    r->next_before = before;
    r->next_after = after;
    for (uint32_t i = first; i < diff->info.lines; ) {
        const uint32_t removed = i;
        while (i < diff->info.lines && diff->lines[i].kind == ARGAND_DIFF_REMOVED) ++i;
        const uint32_t added = i;
        while (i < diff->info.lines && diff->lines[i].kind == ARGAND_DIFF_ADDED) ++i;
        if (!pair(r->work, removed, added - removed, added, i - added)) return ARGAND_RESULT_ALLOCATION_FAILED;
        while (i < diff->info.lines && diff->lines[i].kind == ARGAND_DIFF_SAME) ++i;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult read_patch(Work *work, uint32_t count)
{
    ArgandDiff *diff = work->diff;
    Reader r = {.work=work,.end=count,.next_before=1,.next_after=1};
    bool after_hunk = false, anything = false;
    while (next_line(&r)) {
        const Part line = r.line;
        anything |= header(&r, line, 0).begin != header(&r, line, 0).end;
        if (begins(&r, line, "diff --git ")) {
            if (!r.open && diff->info.sections) return ARGAND_RESULT_INVALID_ARGUMENT;
            Section *file = open_file(&r, true);
            if (!file) return ARGAND_RESULT_ALLOCATION_FAILED;
            name_twice(&r, file, header(&r, line, 11));
            after_hunk = false;
        } else if (begins(&r, line, "diff --cc ") || begins(&r, line, "diff --combined ") || begins(&r, line, "@@@ ")) {
            return ARGAND_RESULT_INVALID_ARGUMENT;
        } else if (begins(&r, line, "--- ") && r.end - r.at >= 4 && !memcmp(diff->text + r.at, "+++ ", 4)) {
            next_line(&r);
            const ArgandResult result = read_names(&r, line, r.line);
            if (result != ARGAND_RESULT_OK) return result;
            after_hunk = false;
        } else if (begins(&r, line, "@@ -") || (r.open && begins(&r, line, "@@"))) {
            const ArgandResult result = read_hunk(&r);
            if (result != ARGAND_RESULT_OK) return result;
            after_hunk = true;
        } else if (after_hunk) {
            /* More lines than the part said it has. A mail ends in "-- " and the version of git. */
            if (line.begin != line.end && strchr(" +-\\", diff->text[line.begin]) && diff->text[line.begin] &&
                !(line.end - line.begin <= 4 && begins(&r, line, "-- "))) return ARGAND_RESULT_INVALID_ARGUMENT;
            after_hunk = false;
        } else if (r.open && r.git && !r.named) {
            static const char *const says[] = {"rename from ", "rename to ", "copy from ", "copy to "};
            for (uint32_t i = 0; i < 4; ++i) {
                if (!begins(&r, line, says[i])) continue;
                Part name = header(&r, line, (uint32_t)strlen(says[i]));
                if (!unquote(diff->text, &name) || name.begin == name.end) return ARGAND_RESULT_INVALID_ARGUMENT;
                Section *file = file_of(&r);
                *(i & 1 ? &file->title : &file->old_title) = name;
                r.renamed = true;
            }
        }
    }
    return anything && !diff->info.sections ? ARGAND_RESULT_INVALID_ARGUMENT : ARGAND_RESULT_OK;
}

/* Both */

static void count_sections(ArgandDiff *diff)
{
    Section *file = NULL;
    for (uint32_t s = 0; s < diff->info.sections; ++s) {
        Section *section = &diff->sections[s];
        if (section->kind == ARGAND_DIFF_FILE) { file = section; continue; }
        const uint32_t end = s + 1 < diff->info.sections ? diff->sections[s + 1].first : diff->info.lines;
        section->count = end - section->first;
        for (uint32_t i = section->first; i < end; ++i) {
            section->removed += diff->lines[i].kind == ARGAND_DIFF_REMOVED;
            section->added += diff->lines[i].kind == ARGAND_DIFF_ADDED;
        }
        if (file) { file->removed += section->removed; file->added += section->added; }
    }
}

static ArgandResult create(const ArgandAllocator *allocator, ArgandByteView before, ArgandByteView after, bool patch,
                           const ArgandDiffOptions *options, ArgandDiff **out)
{
    static const ArgandDiffOptions usual = {0};
    ArgandAllocator owned = {0};
    if (!out || (before.count && !before.data) || (after.count && !after.data) || !argand_allocator_get(allocator, &owned))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!options) options = &usual;
    const size_t most = options->max_bytes ? options->max_bytes : MAX_BYTES;
    if (before.count > most || after.count > most || before.count > INT32_MAX || after.count > INT32_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandDiff *diff = (ArgandDiff *)argand_heap_zalloc(&owned, sizeof *diff);
    if (!diff) return ARGAND_RESULT_ALLOCATION_FAILED;
    diff->allocator = owned;
    diff->patch = patch;
    Work work = {.diff=diff};
    diff->text = (char *)argand_heap_alloc(&owned, before.count + after.count + 1);
    work.reach = (int32_t *)argand_heap_alloc(&owned, 2 * (2 * DEEP + 5) * sizeof *work.reach);
    ArgandResult result = ARGAND_RESULT_ALLOCATION_FAILED;
    if (diff->text && work.reach) {
        if (before.count) memcpy(diff->text, before.data, before.count);
        if (after.count) memcpy(diff->text + before.count, after.data, after.count);
        result = patch ? read_patch(&work, (uint32_t)before.count) : compare_texts(&work, before, after, options);
    }
    argand_heap_free(&owned, work.words);
    argand_heap_free(&owned, work.best);
    argand_heap_free(&owned, work.reach);
    if (result != ARGAND_RESULT_OK) {
        argand_diff_destroy(diff);
        return result;
    }
    count_sections(diff);
    *out = diff;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_diff_create(const ArgandAllocator *allocator, ArgandByteView before, ArgandByteView after,
                                const ArgandDiffOptions *options, ArgandDiff **out)
{
    return create(allocator, before, after, false, options, out);
}

ArgandResult argand_diff_create_patch(const ArgandAllocator *allocator, ArgandByteView patch, const ArgandDiffOptions *options,
                                      ArgandDiff **out)
{
    return create(allocator, patch, (ArgandByteView){0}, true, options, out);
}

void argand_diff_destroy(ArgandDiff *diff)
{
    if (!diff) return;
    const ArgandAllocator allocator = diff->allocator;
    argand_heap_free(&allocator, diff->marks);
    argand_heap_free(&allocator, diff->sections);
    argand_heap_free(&allocator, diff->lines);
    argand_heap_free(&allocator, diff->text);
    argand_heap_free(&allocator, diff);
}

ArgandResult argand_diff_info(const ArgandDiff *diff, ArgandDiffInfo *out)
{
    if (!diff || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = diff->info;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_diff_line(const ArgandDiff *diff, uint32_t index, ArgandDiffLine *out)
{
    if (!diff || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= diff->info.lines) return ARGAND_RESULT_OUT_OF_RANGE;
    const Line *line = &diff->lines[index];
    *out = (ArgandDiffLine){.kind=(ArgandDiffKind)line->kind,.before=line->before,.after=line->after,
        .text={diff->text + line->begin,line->count},.unended=line->unended,.other=line->other,.marks=line->marks};
    return ARGAND_RESULT_OK;
}

static ArgandByteView part_text(const ArgandDiff *diff, Part part)
{
    return part.begin == part.end ? (ArgandByteView){0} : (ArgandByteView){diff->text + part.begin,part.end - part.begin};
}

ArgandResult argand_diff_section(const ArgandDiff *diff, uint32_t index, ArgandDiffSection *out)
{
    if (!diff || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= diff->info.sections) return ARGAND_RESULT_OUT_OF_RANGE;
    const Section *section = &diff->sections[index];
    *out = (ArgandDiffSection){.kind=(ArgandDiffSectionKind)section->kind,.first=section->first,.count=section->count,
        .before=section->before,.after=section->after,.removed=section->removed,.added=section->added,
        .title=part_text(diff, section->title),.old_title=part_text(diff, section->old_title)};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_diff_mark(const ArgandDiff *diff, uint32_t line, uint32_t index, ArgandByteSpan *out)
{
    if (!diff || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (line >= diff->info.lines || index >= diff->lines[line].marks) return ARGAND_RESULT_OUT_OF_RANGE;
    const Part mark = diff->marks[diff->lines[line].mark + index];
    *out = (ArgandByteSpan){mark.begin,mark.end};
    return ARGAND_RESULT_OK;
}

/* Applying */

typedef struct Writer {
    ArgandByteView from;
    size_t at;                  /* The next line of `from`. */
    char *out;                  /* NULL counts only. */
    size_t count;
    bool unended;               /* The last line written had no end, so nothing can follow. */
} Writer;

static bool write_line(Writer *w, const char *text, size_t count, bool ended)
{
    if (w->unended) return false;
    if (w->out) {
        if (count) memcpy(w->out + w->count, text, count);
        if (ended) w->out[w->count + count] = '\n';
    }
    w->count += count + ended;
    w->unended = !ended;
    return true;
}

static bool take_line(Writer *w, ArgandByteView *line, bool *ended)
{
    if (w->at >= w->from.count) return false;
    const char *text = w->from.data + w->at, *stop = (const char *)memchr(text, '\n', w->from.count - w->at);
    *ended = stop;
    *line = (ArgandByteView){text, stop ? (size_t)(stop - text) : w->from.count - w->at};
    w->at += line->count + *ended;
    return true;
}

static bool apply(const ArgandDiff *diff, uint32_t s, Writer *w)
{
    uint32_t number = 1;
    ArgandByteView line;
    bool ended;
    for (; s < diff->info.sections && diff->sections[s].kind != ARGAND_DIFF_FILE; ++s) {
        const Section *section = &diff->sections[s];
        for (; number < section->before; ++number)
            if (!take_line(w, &line, &ended) || !write_line(w, line.data, line.count, ended)) return false;
        for (uint32_t i = section->first; i < section->first + section->count; ++i) {
            const Line *mine = &diff->lines[i];
            const char *text = diff->text + mine->begin;
            if (mine->kind != ARGAND_DIFF_ADDED) {
                if (!take_line(w, &line, &ended) || ended == mine->unended || line.count != mine->count ||
                    (line.count && memcmp(line.data, text, line.count))) return false;
                ++number;
            }
            if (mine->kind != ARGAND_DIFF_REMOVED && !write_line(w, text, mine->count, !mine->unended)) return false;
        }
    }
    if (!diff->patch) return w->at == w->from.count;
    while (take_line(w, &line, &ended)) if (!write_line(w, line.data, line.count, ended)) return false;
    return true;
}

ArgandResult argand_diff_apply(const ArgandDiff *diff, uint32_t file, ArgandByteView before, char *out, size_t capacity, size_t *count)
{
    if (!diff || !count || (before.count && !before.data) || (capacity && !out)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (file >= (diff->info.files ? diff->info.files : 1)) return ARGAND_RESULT_OUT_OF_RANGE;
    uint32_t section = 0;
    if (diff->info.files)
        for (uint32_t seen = 0; ; ++section) if (diff->sections[section].kind == ARGAND_DIFF_FILE && seen++ == file) { ++section; break; }
    Writer writer = {.from=before};
    if (!apply(diff, section, &writer)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *count = writer.count;
    if (writer.count > capacity) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    writer = (Writer){.from=before,.out=out};
    apply(diff, section, &writer);
    return ARGAND_RESULT_OK;
}
