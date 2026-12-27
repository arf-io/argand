/* Differences: of two texts and of patches, what becomes of the text when they are applied, and what is refused. */
#include <argand/diff.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "diff consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(array) (sizeof(array) / sizeof *(array))
#define LINES(diff, wanted) lines_are(diff, wanted, __LINE__)
#define SECTIONS(diff, wanted) sections_are(diff, wanted, __LINE__)

static ArgandByteView text(const char *value) { return (ArgandByteView){value,strlen(value)}; }
static ArgandByteView full(const char *bytes, size_t count) { return (ArgandByteView){bytes,count}; }

/* Each line with its sign, what is marked in it between brackets, and ~ for one without an end. */
static void lines_are(const ArgandDiff *diff, const char *wanted, int at)
{
    char out[4096];
    size_t count = 0;
    ArgandDiffInfo info;
    OK(argand_diff_info(diff, &info));
    for (uint32_t i = 0; i < info.lines; ++i) {
        ArgandDiffLine line;
        OK(argand_diff_line(diff, i, &line));
        out[count++] = " -+"[line.kind];
        uint32_t mark = 0;
        ArgandByteSpan span = {SIZE_MAX,SIZE_MAX};
        if (line.marks) OK(argand_diff_mark(diff, i, mark, &span));
        for (size_t b = 0; b <= line.text.count; ++b) {
            CHECK(count < sizeof out - 8);
            if (b == span.end) {
                out[count++] = ']';
                span = (ArgandByteSpan){SIZE_MAX,SIZE_MAX};
                if (++mark < line.marks) OK(argand_diff_mark(diff, i, mark, &span));
            }
            if (b == span.begin) out[count++] = '[';
            if (b < line.text.count) out[count++] = line.text.data[b];
        }
        CHECK(mark == line.marks);
        if (line.unended) out[count++] = '~';
        out[count++] = '\n';
    }
    if (count == strlen(wanted) && !memcmp(out, wanted, count)) return;
    fprintf(stderr, "diff consumer line %d: wanted\n%sgot\n%.*s", at, wanted, (int)count, out);
    exit(EXIT_FAILURE);
}

/* "changed 1,1 5 -1 +2" and so on, one section each. */
static void sections_are(const ArgandDiff *diff, const char *wanted, int at)
{
    static const char *const kinds[] = {"changed","same","file"};
    char out[4096];
    size_t count = 0;
    ArgandDiffInfo info;
    OK(argand_diff_info(diff, &info));
    for (uint32_t i = 0; i < info.sections; ++i) {
        ArgandDiffSection s;
        OK(argand_diff_section(diff, i, &s));
        count += (size_t)snprintf(out + count, sizeof out - count, "%s %u,%u %u -%u +%u", kinds[s.kind], s.before, s.after, s.count, s.removed, s.added);
        if (s.title.count) count += (size_t)snprintf(out + count, sizeof out - count, " %.*s", (int)s.title.count, s.title.data);
        if (s.old_title.count) count += (size_t)snprintf(out + count, sizeof out - count, " was %.*s", (int)s.old_title.count, s.old_title.data);
        out[count++] = '\n';
        CHECK(count < sizeof out - 200);
    }
    if (count == strlen(wanted) && !memcmp(out, wanted, count)) return;
    fprintf(stderr, "diff consumer line %d: wanted\n%sgot\n%.*s", at, wanted, (int)count, out);
    exit(EXIT_FAILURE);
}

static ArgandDiff *of(const char *before, const char *after, const ArgandDiffOptions *options)
{
    ArgandDiff *diff = NULL;
    OK(argand_diff_create(NULL, text(before), text(after), options, &diff));
    return diff;
}

static ArgandDiff *patch_of(const char *patch)
{
    ArgandDiff *diff = NULL;
    OK(argand_diff_create_patch(NULL, text(patch), NULL, &diff));
    return diff;
}

static void gives(const ArgandDiff *diff, uint32_t file, ArgandByteView before, ArgandByteView after)
{
    char *out = (char *)malloc(after.count + 1);
    size_t count = 0;
    CHECK(out);
    out[after.count] = '#';
    if (after.count) CHECK(argand_diff_apply(diff, file, before, out, after.count - 1, &count) == ARGAND_RESULT_INSUFFICIENT_BUFFER && count == after.count);
    OK(argand_diff_apply(diff, file, before, out, after.count, &count));
    CHECK(count == after.count && (!count || !memcmp(out, after.data, count)) && out[after.count] == '#');
    free(out);
}

/* Every line is there once and in order, the sections hold them all, and a pair is a pair from both sides. */
static void holds_together(const ArgandDiff *diff)
{
    ArgandDiffInfo info;
    OK(argand_diff_info(diff, &info));
    uint32_t before = 0, after = 0, removed = 0, added = 0, at = 0, last = 0;
    for (uint32_t i = 0; i < info.lines; ++i) {
        ArgandDiffLine line, other;
        OK(argand_diff_line(diff, i, &line));
        CHECK(line.before == (line.kind == ARGAND_DIFF_ADDED ? 0 : ++before));
        CHECK(line.after == (line.kind == ARGAND_DIFF_REMOVED ? 0 : ++after));
        removed += line.kind == ARGAND_DIFF_REMOVED;
        added += line.kind == ARGAND_DIFF_ADDED;
        if (line.other != ARGAND_DIFF_NONE) {
            OK(argand_diff_line(diff, line.other, &other));
            CHECK(other.other == i && other.kind != line.kind && other.kind != ARGAND_DIFF_SAME && line.kind != ARGAND_DIFF_SAME);
            if (line.kind == ARGAND_DIFF_REMOVED) { CHECK(line.other >= last); last = line.other; }
        } else CHECK(!line.marks);
        size_t end = 0;
        for (uint32_t m = 0; m < line.marks; ++m) {
            ArgandByteSpan span;
            OK(argand_diff_mark(diff, i, m, &span));
            CHECK(span.begin < span.end && span.end <= line.text.count && (!m || span.begin > end));
            end = span.end;
        }
    }
    CHECK(removed == info.removed && added == info.added);
    for (uint32_t i = 0; i < info.sections; ++i) {
        ArgandDiffSection s;
        OK(argand_diff_section(diff, i, &s));
        CHECK(s.first == at && s.count);
        at += s.count;
        CHECK((s.kind == ARGAND_DIFF_UNCHANGED) <= !(s.removed + s.added));
    }
    CHECK(at == info.lines);
}

static uint64_t seed = 7;
static uint32_t dice(uint32_t sides)
{
    seed = seed * 6364136223846793005u + 1442695040888963407u;
    return (uint32_t)(seed >> 33) % sides;
}

static size_t some_text(char *out, size_t room, uint32_t rows, uint32_t kinds)
{
    size_t count = 0;
    for (uint32_t i = 0; i < rows; ++i) {
        const uint32_t kind = dice(kinds);
        if (kind) count += (size_t)snprintf(out + count, room - count, "%c %c", 'a' + kind % 26, 'a' + kind / 26 % 26);
        if (i + 1 < rows || !kind || dice(3)) out[count++] = '\n';
    }
    return count;
}

/* How many lines both have at most, the slow and certain way. */
static uint32_t common(const char *a, size_t a_count, const char *b, size_t b_count)
{
    static uint32_t table[64][64];
    const char *rows[2][64];
    size_t sizes[2][64];
    uint32_t counts[2] = {0};
    for (int side = 0; side < 2; ++side) {
        const char *at = side ? b : a, *end = at + (side ? b_count : a_count);
        while (at < end) {
            const char *stop = memchr(at, '\n', (size_t)(end - at)), *next = stop ? stop + 1 : end;
            rows[side][counts[side]] = at;
            sizes[side][counts[side]++] = (size_t)(next - at);
            at = next;
        }
    }
    memset(table, 0, sizeof table);
    for (uint32_t i = counts[0]; i-- > 0; )
        for (uint32_t j = counts[1]; j-- > 0; ) {
            if (sizes[0][i] == sizes[1][j] && !memcmp(rows[0][i], rows[1][j], sizes[0][i])) table[i][j] = table[i + 1][j + 1] + 1;
            else table[i][j] = table[i + 1][j] > table[i][j + 1] ? table[i + 1][j] : table[i][j + 1];
        }
    return table[0][0];
}

/* The diff as a patch. */
static size_t written(const ArgandDiff *diff, char *out, size_t room)
{
    ArgandDiffInfo info;
    size_t count = 0;
    OK(argand_diff_info(diff, &info));
    if (info.removed + info.added) count = (size_t)snprintf(out, room, "--- a/one\n+++ b/one\n");
    for (uint32_t s = 0; s < info.sections; ++s) {
        ArgandDiffSection section;
        OK(argand_diff_section(diff, s, &section));
        if (section.kind != ARGAND_DIFF_CHANGED) continue;
        const uint32_t before = section.count - section.added, after = section.count - section.removed;
        count += (size_t)snprintf(out + count, room - count, "@@ -%u,%u +%u,%u @@\n", section.before - !before, before, section.after - !after, after);
        for (uint32_t i = section.first; i < section.first + section.count; ++i) {
            ArgandDiffLine line;
            OK(argand_diff_line(diff, i, &line));
            out[count++] = " -+"[line.kind];
            memcpy(out + count, line.text.data, line.text.count);
            count += line.text.count;
            count += (size_t)snprintf(out + count, room - count, line.unended ? "\n\\ No newline at end of file\n" : "\n");
        }
    }
    return count;
}

static void any_texts(void)
{
    static char a[8192], b[8192], patch[65536];
    for (uint32_t turn = 0; turn < 4000; ++turn) {
        const uint32_t kinds = 2 + dice(turn % 2 ? 6 : 80);
        const size_t a_count = some_text(a, sizeof a, dice(60), kinds), b_count = some_text(b, sizeof b, dice(60), kinds);
        const ArgandByteView before = full(a, a_count), after = full(b, b_count);
        const ArgandDiffOptions options = {.context=dice(5),.whole=!dice(4)};
        ArgandDiff *diff = NULL;
        ArgandDiffInfo info;
        OK(argand_diff_create(NULL, before, after, &options, &diff));
        holds_together(diff);
        gives(diff, 0, before, after);
        OK(argand_diff_info(diff, &info));
        CHECK(info.lines - info.removed - info.added == common(a, a_count, b, b_count));
        /* The same as a patch, written out and read again. */
        ArgandDiff *again = NULL;
        ArgandDiffInfo read;
        OK(argand_diff_create_patch(NULL, full(patch, written(diff, patch, sizeof patch)), NULL, &again));
        OK(argand_diff_info(again, &read));
        CHECK(read.removed == info.removed && read.added == info.added && read.files == (info.removed + info.added ? 1u : 0u));
        gives(again, 0, before, after);
        argand_diff_destroy(again);
        argand_diff_destroy(diff);
    }
}

/* Too different to look for the best way, and it is still right. */
static void long_texts(void)
{
    enum { ROWS = 40000 };
    char *a = (char *)malloc(ROWS * 8), *b = (char *)malloc(ROWS * 8);
    CHECK(a && b);
    const size_t a_count = some_text(a, ROWS * 8, ROWS, 500), b_count = some_text(b, ROWS * 8, ROWS, 500);
    ArgandDiff *diff = NULL;
    OK(argand_diff_create(NULL, full(a, a_count), full(b, b_count), NULL, &diff));
    holds_together(diff);
    gives(diff, 0, full(a, a_count), full(b, b_count));
    argand_diff_destroy(diff);
    free(a);
    free(b);
}

static void two_texts(void)
{
    ArgandDiff *diff = of("one\ntwo\nthree\n", "one\n2\nthree\n", NULL);
    LINES(diff, " one\n-two\n+2\n three\n");
    SECTIONS(diff, "changed 1,1 4 -1 +1\n");
    argand_diff_destroy(diff);

    /* The same, and nothing. */
    diff = of("one\ntwo\nthree\n", "one\ntwo\nthree\n", NULL);
    SECTIONS(diff, "same 1,1 3 -0 +0\n");
    argand_diff_destroy(diff);
    diff = of("one\ntwo\nthree\n", "one\ntwo\nthree\n", &(ArgandDiffOptions){.whole=true});
    SECTIONS(diff, "changed 1,1 3 -0 +0\n");
    argand_diff_destroy(diff);
    diff = of("", "", NULL);
    LINES(diff, "");
    SECTIONS(diff, "");
    gives(diff, 0, text(""), text(""));
    argand_diff_destroy(diff);
    diff = of("", "new\n", NULL);
    LINES(diff, "+new\n");
    SECTIONS(diff, "changed 1,1 1 -0 +1\n");
    argand_diff_destroy(diff);

    /* The end of the last line is a part of it, and so is a carriage return. */
    diff = of("a\nb", "a\nb\n", NULL);
    LINES(diff, " a\n-b~\n+b\n");
    gives(diff, 0, text("a\nb"), text("a\nb\n"));
    argand_diff_destroy(diff);
    diff = of("key = 1\r\n", "key = 1\n", NULL);
    LINES(diff, "-key = 1[\r]\n+key = 1\n");
    argand_diff_destroy(diff);

    /* Long quiet parts by themselves, with three lines left on both sides, or as many as wanted. */
    const char *quiet = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n", *loud = "one\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\ntwelve\n";
    diff = of(quiet, loud, NULL);
    SECTIONS(diff, "changed 1,1 5 -1 +1\nsame 5,5 4 -0 +0\nchanged 9,9 5 -1 +1\n");
    argand_diff_destroy(diff);
    diff = of(quiet, loud, &(ArgandDiffOptions){.context=1});
    SECTIONS(diff, "changed 1,1 3 -1 +1\nsame 3,3 8 -0 +0\nchanged 11,11 3 -1 +1\n");
    argand_diff_destroy(diff);
    /* One hidden line would save nothing. */
    diff = of(quiet, "1\n2\n3\nfour\n5\n6\n7\n8\n9\n10\n11\n12\n", &(ArgandDiffOptions){.context=2});
    SECTIONS(diff, "changed 1,1 7 -1 +1\nsame 7,7 6 -0 +0\n");
    argand_diff_destroy(diff);

    /* A function is new as a whole. */
    diff = of("void a() {\n  go();\n}\n\nvoid c() {\n  go();\n}\n",
              "void a() {\n  go();\n}\n\nvoid b() {\n  go();\n}\n\nvoid c() {\n  go();\n}\n", NULL);
    LINES(diff, " void a() {\n   go();\n }\n \n+void b() {\n+  go();\n+}\n+\n void c() {\n   go();\n }\n");
    argand_diff_destroy(diff);
}

static void within_lines(void)
{
    ArgandDiff *diff = of("  return width + 1;\n", "  return height + 1;\n", NULL);
    LINES(diff, "-  return [width] + 1;\n+  return [height] + 1;\n");
    argand_diff_destroy(diff);
    /* A line goes with the one it is most like, and what is new stands alone. */
    diff = of("alpha = first(1)\nomega = last(2)\n", "beta = middle\nalpha = first(3)\nomega = last(4)\n", NULL);
    LINES(diff, "-alpha = first([1])\n-omega = last([2])\n+beta = middle\n+alpha = first([3])\n+omega = last([4])\n");
    argand_diff_destroy(diff);
    /* Nothing in common, no marks. */
    diff = of("the quick brown fox\n", "jumps(over, 13);\n", NULL);
    LINES(diff, "-the quick brown fox\n+jumps(over, 13);\n");
    argand_diff_destroy(diff);
    /* Two words with a space between are one change, and a character is never cut. */
    diff = of("we saw one small dog run\n", "we saw two big dog run\n", NULL);
    LINES(diff, "-we saw [one small] dog run\n+we saw [two big] dog run\n");
    argand_diff_destroy(diff);
    diff = of("für: ä\n", "für: ö\n", NULL);
    LINES(diff, "-für: [ä]\n+für: [ö]\n");
    argand_diff_destroy(diff);

    /* A very long line has one mark, on whole characters. */
    enum { LONG = 70000 };
    char *a = (char *)malloc(LONG), *b = (char *)malloc(LONG);
    CHECK(a && b);
    memset(a, 'x', LONG);
    memcpy(b, a, LONG);
    memcpy(a + 500, "\xc3\xa4", 2);
    memcpy(b + 500, "\xc3\xb6", 2);
    OK(argand_diff_create(NULL, full(a, LONG), full(b, LONG), NULL, &diff));
    ArgandByteSpan span;
    ArgandDiffLine line;
    OK(argand_diff_line(diff, 1, &line));
    CHECK(line.marks == 1 && line.other == 0);
    OK(argand_diff_mark(diff, 1, 0, &span));
    CHECK(span.begin == 500 && span.end == 502);
    argand_diff_destroy(diff);
    free(a);
    free(b);
}

static void patches(void)
{
    const char *git =
        "From 1234 Mon Sep 17 00:00:00 2001\nSubject: [PATCH] Two files\n\n---\n one.c | 2 +-\n\n"
        "diff --git a/src/one.c b/src/one.c\nindex 1..2 100644\n--- a/src/one.c\n+++ b/src/one.c\n"
        "@@ -2,3 +2,3 @@ int main(void)\n {\n-  return 1;\n+  return 0;\n }\n"
        "@@ -9 +9,2 @@\n end\n+more\n"
        "diff --git a/old name b/new name\nsimilarity index 100%\nrename from old name\nrename to new name\n"
        "diff --git a/gone b/gone\ndeleted file mode 100644\n--- a/gone\n+++ /dev/null\n@@ -1 +0,0 @@\n-bye\n\\ No newline at end of file\n"
        "diff --git a/pic.png b/pic.png\nindex 3..4 100644\nBinary files a/pic.png and b/pic.png differ\n"
        "diff --git \"a/\\303\\244\" \"b/\\303\\244\"\nnew file mode 100644\n--- /dev/null\n+++ \"b/\\303\\244\"\n@@ -0,0 +1 @@\n+hi\n"
        "-- \n2.40.0\n\n";
    ArgandDiff *diff = patch_of(git);
    SECTIONS(diff, "file 1,1 0 -1 +2 src/one.c\nchanged 2,2 4 -1 +1 int main(void)\nchanged 9,9 2 -0 +1\n"
                   "file 1,1 0 -0 +0 new name was old name\n"
                   "file 1,1 0 -1 +0 gone\nchanged 1,1 1 -1 +0\nfile 1,1 0 -0 +0 pic.png\n"
                   "file 1,1 0 -0 +1 ä\nchanged 1,1 1 -0 +1\n");
    LINES(diff, " {\n-  return [1];\n+  return [0];\n }\n end\n+more\n-bye~\n+hi\n");
    ArgandDiffInfo info;
    OK(argand_diff_info(diff, &info));
    CHECK(info.files == 5 && info.removed == 2 && info.added == 3);
    gives(diff, 0, text("a\n{\n  return 1;\n}\nb\nc\nd\ne\nend\nz"), text("a\n{\n  return 0;\n}\nb\nc\nd\ne\nend\nmore\nz"));
    gives(diff, 1, text("as it was\n"), text("as it was\n"));
    gives(diff, 2, text("bye"), text(""));
    gives(diff, 4, text(""), text("hi\n"));
    /* What it says is not there. */
    size_t count = 99;
    char out[64];
    CHECK(argand_diff_apply(diff, 0, text("a\n{\n  return 2;\n}\n"), out, sizeof out, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_apply(diff, 2, text("bye\n"), out, sizeof out, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_apply(diff, 2, text(""), out, sizeof out, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_apply(diff, 5, text(""), out, sizeof out, &count) == ARGAND_RESULT_OUT_OF_RANGE && count == 99);
    argand_diff_destroy(diff);

    /* As diff -u writes it, with the time after a tab, and one that names no file. Lines may end as a mail does. */
    diff = patch_of("--- one.txt\t2020-01-01 00:00:00\r\n+++ two.txt\t2020-01-02 00:00:00\r\n@@ -1,2 +1,2 @@\r\n-a\r\n+b\r\n\r\n");
    SECTIONS(diff, "file 1,1 0 -1 +1 two.txt was one.txt\nchanged 1,1 3 -1 +1\n");
    LINES(diff, "-a\r\n+b\r\n \r\n");
    argand_diff_destroy(diff);
    diff = patch_of("@@ -1,2 +1 @@\n a\n-b\n");
    SECTIONS(diff, "changed 1,1 2 -1 +0\n");
    gives(diff, 0, text("a\nb\nc\n"), text("a\nc\n"));
    argand_diff_destroy(diff);
    /* Nothing can follow a line without an end. */
    diff = patch_of("@@ -1,0 +2 @@\n+b\n");
    gives(diff, 0, text("a\n"), text("a\nb\n"));
    CHECK(argand_diff_apply(diff, 0, text("a"), out, sizeof out, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_diff_destroy(diff);
    diff = patch_of("");
    SECTIONS(diff, "");
    gives(diff, 0, text("a"), text("a"));
    argand_diff_destroy(diff);

    static const char *const refused[] = {
        "no patch at all\n",
        "@@ -1,2 +1,2 @@\n a\n-b\n",                            /* Fewer lines than it says, */
        "@@ -1 +1 @@\n-a\n+b\n+c\n",                            /* and more. */
        "@@ -1 +1 @@\n-a\n*b\n",
        "@@ -1 +1 @@\n\\ No newline at end of file\n-a\n+b\n",
        "@@ -1,2 +1 @@\n-a\n\\ No newline at end of file\n-b\n+b\n",
        "@@ -x +1 @@\n-a\n+b\n", "@@ -1 +1\n-a\n+b\n", "@@ -0 +1 @@\n-a\n+b\n", "@@ -1,0 +1,0 @@\n",
        "@@ -99999999999 +1 @@\n-a\n+b\n",
        "@@ -5 +5 @@\n-a\n+b\n@@ -2 +2 @@\n-a\n+b\n",           /* Back again. */
        "@@@ -1,2 -1,2 +1,3 @@@\n  a\n++b\n",
        "diff --cc one.c\nindex 1,2..3\n",
        "--- a/x\n+++ b/x\n@@ nonsense\n",
        "--- \"a/x\\q\"\n+++ b/x\n", "--- /dev/null\n+++ /dev/null\n",
        "@@ -1 +1 @@\n-a\n+b\n--- a/x\n+++ b/x\n@@ -1 +1 @@\n-a\n+b\n",
    };
    for (size_t i = 0; i < COUNT(refused); ++i) {
        ArgandDiff *none = NULL;
        if (argand_diff_create_patch(NULL, text(refused[i]), NULL, &none) == ARGAND_RESULT_INVALID_ARGUMENT && !none) continue;
        fprintf(stderr, "diff consumer: refused %zu was taken\n", i);
        exit(EXIT_FAILURE);
    }
}

static void cut_patches(void)
{
    /* Cut anywhere or with a byte changed it is read or refused, and what was read holds together. */
    const char *whole = "diff --git a/x b/y\nrename from x\nrename to y\n--- a/x\n+++ b/y\n@@ -1,3 +1,3 @@ here\n a\n-b\n+c\n d\n\\ No newline at end of file\n"
                        "diff --git \"a/\\303\" \"b/\\303\"\n--- \"a/\\303\"\n+++ \"b/\\303\"\n@@ -1 +1,2 @@\n-b c\n+c d\n+e\n";
    const size_t count = strlen(whole);
    char bytes[512];
    CHECK(count < sizeof bytes);
    for (uint32_t turn = 0; turn < 20000; ++turn) {
        memcpy(bytes, whole, count);
        size_t left = turn < count ? turn : count;
        if (turn >= count) for (uint32_t n = 1 + dice(3); n; --n) bytes[dice((uint32_t)count)] = "\n\\\"-+ @,0a1\377"[dice(12)];
        char *exact = (char *)malloc(left ? left : 1);      /* So that a tool sees a read past its end. */
        CHECK(exact);
        memcpy(exact, bytes, left);
        ArgandDiff *diff = NULL;
        const ArgandResult result = argand_diff_create_patch(NULL, full(exact, left), NULL, &diff);
        CHECK(result == ARGAND_RESULT_INVALID_ARGUMENT ? !diff : result == ARGAND_RESULT_OK && diff);
        ArgandDiffInfo info = {0};
        if (diff) OK(argand_diff_info(diff, &info));
        for (uint32_t i = 0, at = 0; i < info.sections; ++i) {
            ArgandDiffSection s;
            OK(argand_diff_section(diff, i, &s));
            CHECK(s.first == at);
            at += s.count;
        }
        for (uint32_t f = 0; f < info.files; ++f) {
            size_t out;
            (void)argand_diff_apply(diff, f, text("a\nb\nd"), NULL, 0, &out);
        }
        argand_diff_destroy(diff);
        free(exact);
    }
}

typedef struct Purse { uint32_t left, held; } Purse;
static void *take(void *context, size_t size, size_t alignment)
{
    Purse *purse = (Purse *)context;
    (void)alignment;
    if (!purse->left) return NULL;
    --purse->left;
    ++purse->held;
    return malloc(size);
}
static void give(void *context, void *address, size_t size, size_t alignment)
{
    (void)size; (void)alignment;
    if (address) --((Purse *)context)->held;
    free(address);
}

static void refused(void)
{
    ArgandDiff *diff = NULL;
    const ArgandDiffOptions small = {.max_bytes=3};
    CHECK(argand_diff_create(NULL, text("a"), text("b"), NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_create(NULL, (ArgandByteView){NULL,1}, text("b"), NULL, &diff) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_create(NULL, text("a"), text("four"), &small, &diff) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_diff_create_patch(NULL, text("@@ -1 +1 @@\n-a\n+b\n"), &small, &diff) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!diff);
    /* More lines than it takes. */
    const size_t many = 1024 * 1024 + 1;
    char *lines = (char *)malloc(many);
    CHECK(lines);
    memset(lines, '\n', many);
    CHECK(argand_diff_create(NULL, full(lines, many), text(""), NULL, &diff) == ARGAND_RESULT_OUT_OF_RANGE && !diff);
    free(lines);

    ArgandDiffInfo info;
    ArgandDiffLine line;
    ArgandDiffSection section;
    ArgandByteSpan mark;
    size_t count;
    OK(argand_diff_create(NULL, text("a b\n"), text("a c\n"), NULL, &diff));
    CHECK(argand_diff_info(NULL, &info) == ARGAND_RESULT_INVALID_ARGUMENT && argand_diff_info(diff, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_line(diff, 2, &line) == ARGAND_RESULT_OUT_OF_RANGE && argand_diff_line(diff, 0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_section(diff, 1, &section) == ARGAND_RESULT_OUT_OF_RANGE && argand_diff_section(NULL, 0, &section) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_mark(diff, 0, 1, &mark) == ARGAND_RESULT_OUT_OF_RANGE && argand_diff_mark(diff, 2, 0, &mark) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_diff_mark(NULL, 0, 0, &mark) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_apply(diff, 0, text("a b\n"), NULL, 1, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_apply(diff, 0, text("a b\nand on\n"), NULL, 0, &count) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_diff_apply(diff, 1, text("a b\n"), NULL, 0, &count) == ARGAND_RESULT_OUT_OF_RANGE);
    argand_diff_destroy(diff);
    argand_diff_destroy(NULL);

    /* Without memory at any point it gives back what it took. */
    for (int patch = 0; patch < 2; ++patch)
        for (uint32_t left = 0; ; ++left) {
            Purse purse = {.left=left};
            const ArgandAllocator allocator = {.context=&purse,.allocate=take,.release=give};
            diff = NULL;
            const ArgandResult result = patch ?
                argand_diff_create_patch(&allocator, text("--- a/x\n+++ b/x\n@@ -1,2 +1,2 @@\n x\n-a b\n+a c\n"), NULL, &diff) :
                argand_diff_create(&allocator, text("x\na b\n"), text("x\na c\n"), NULL, &diff);
            if (result == ARGAND_RESULT_OK) { CHECK(left > 4); argand_diff_destroy(diff); CHECK(!purse.held); break; }
            CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED && !diff && !purse.held);
        }
}

int main(void)
{
    two_texts();
    within_lines();
    patches();
    refused();
    any_texts();
    long_texts();
    cut_patches();
    return 0;
}
