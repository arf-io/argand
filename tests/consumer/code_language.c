/* The colors of code: what the scanner says each piece of a line is, over lines, for half a program and for no program
 * at all. A language is lists of words, so one that is made up here shows every rule. */
#include <argand/code.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }

/* One letter for each byte: . plain, c comment, k keyword, t type, n constant, s string, 0 number, a name, f function. */
static void kinds_of(const ArgandCodeLanguage *language, const char *line, ArgandCodeState *state, char *out)
{
    ArgandCodeRun run;
    size_t at = 0, expected = 0;
    while (argand_code_next(language, view(line), &at, state, &run)) {
        CHECK(run.source.begin == expected && run.source.end > run.source.begin && run.source.end == at && run.kind < ARGAND_CODE_KINDS);
        for (size_t i = run.source.begin; i < run.source.end; ++i) out[i] = ".ckTns0af"[run.kind];
        expected = at;
    }
    CHECK(expected == strlen(line));
    out[expected] = 0;
}

static void lines(const char *name, const char *const *pairs, size_t count)
{
    ArgandCodeLanguage language;
    CHECK(argand_code_language_find(NULL, 0, view(name), &language) == ARGAND_RESULT_OK);
    ArgandCodeState state = {0};
    for (size_t i = 0; i < count; i += 2) {
        char kinds[256];
        kinds_of(&language, pairs[i], &state, kinds);
        if (strcmp(kinds, pairs[i + 1])) {
            fprintf(stderr, "%s, line %zu\n  %s\n  %s\n  %s wanted\n", name, i / 2 + 1, pairs[i], kinds, pairs[i + 1]);
            exit(1);
        }
    }
    CHECK(!state.open && !state.depth);
}
#define LINES(name, ...) do { static const char *const pairs[] = {__VA_ARGS__}; lines(name, pairs, sizeof pairs / sizeof *pairs); } while (0)

static void the_languages(void)
{
    LINES("c",
        "#include <stdio.h>",
        "aaaaaaaa..........",
        "static size_t n = 0x1Fu; /* a",
        "kkkkkk.TTTTTT.....00000..cccc",
        "   \"b\" */ return f('\\n', \"x\\\"y\");",
        "ccccccccc.kkkkkk.f.ssss..ssssss..",
        "ArgandTree *t = NULL; // 1 and if",
        "TTTTTTTTTT......nnnn..ccccccccccc",
        "double x = 1.5e-3 + .5, MAX;",
        "TTTTTT.....000000....0......");
    LINES("Go",
        "func (s *S) Do(r rune) string { return `raw \\",
        "kkkk........ff...TTTT..TTTTTT...kkkkkk.ssssss",
        "still` + \"no`w\" }",
        "ssssss...ssssss..");
    LINES("py",
        "@cache",
        "aaaaaa",
        "def f(self, x: int) -> None:  # why",
        "kkk.f.nnnn.....TTT.....nnnn...ccccc",
        "    \"\"\"One's \"two\"",
        "....ssssssssssssss",
        "    end.\"\"\"; return 'it\\'s' or Thing()",
        "sssssssssss..kkkkkk.sssssss.kk.fffff..");
    LINES("rust",
        "fn f<'a>(x: &'a str) -> char { 'x' }",
        "kk...aa......aa.TTT.....TTTT...sss..",
        "let s = r#\"a \"b\" \\\"#; /* /* in */ out */ '\\u{1F600}'",
        "kkk.....ssssssssssss..cccccccccccccccccc.sssssssssss");
    LINES("tsx",
        "const a = `one ${two}",
        "kkkkk.....sssssssssss",
        "three`; let b: Thing = null; f(1_000)",
        "ssssss..kkk....TTTTT...nnnn..f.00000.");
    LINES("json",
        "{\"key\" : [\"value\", -1.5e+3, true, null]}",
        ".aaaaa....sssssss...000000..nnnn..nnnn..");
    LINES("sh",
        "for f in \"$HOME\"/*.c; do echo $f --all a-b # x",
        "kkk...kk.sssssss......kk......aa.aaaaa.....ccc",
        "echo 'it",
        ".....sss",
        "is' done",
        "sss.kkkk");
    LINES("yaml",
        "a: \"b\" # c",
        "...sss.ccc",
        "\"k\": yes",
        "aaa..nnn");
    LINES("toml", "[a]", "...", "b = '''x", "....ssss", "\\''' ; c", "ssss.ccc");
    LINES("SQL", "Select count(*) FROM t WHERE a = 'it''s' -- x", "kkkkkk.fffff....kkkk...kkkkk.....sssssss.cccc");
}

static void lists_of_ones_own(void)
{
    const ArgandCodeLanguage own[] = {
        {.names = view("pond C"), .keywords = view("float"), .types = view("Duck"), .constants = view("wet"), .comments = view("% !!"),
         .comment_pairs = view("(* *) <- ->"), .strings = view("<< >>"), .long_strings = view("[[ ]]"), .raw_strings = view("{ }"),
         .characters = view("|"), .marks = view("~ ::"), .nested_comments = true},
        {.names = view("pond"), .keywords = view("sink")},
    };
    ArgandCodeLanguage language;
    CHECK(argand_code_language_find(own, 2, view("POND"), &language) == ARGAND_RESULT_OK && language.keywords.data == own[0].keywords.data);
    /* Yours come first, and the SDK's stay behind them. */
    CHECK(argand_code_language_find(own, 2, view("c"), &language) == ARGAND_RESULT_OK && language.names.data == own[0].names.data);
    CHECK(argand_code_language_find(own, 2, view("go"), &language) == ARGAND_RESULT_OK);
    char kinds[256];
    ArgandCodeState state = {0};
    kinds_of(&own[0], "float Duck wet << a\\>> >>b |x| |xy ~q ::r x~y (* 1 (* 2 *)", &state, kinds);
    CHECK(!strcmp(kinds, "kkkkk.TTTT.nnn.ssssssssss..sss.....aa.aaa.....cccccccccccc"));
    kinds_of(&own[0], "3 *) <- (* -> [[ \\]]", &state, kinds);
    CHECK(!strcmp(kinds, "cccc.cccccccc.ssssss"));
    CHECK(state.open && state.depth == 1);
    kinds_of(&own[0], "]] { \\", &state, kinds);
    CHECK(!strcmp(kinds, "ss.sss"));
    kinds_of(&own[0], "} !! % float", &state, kinds);
    CHECK(!strcmp(kinds, "s.cccccccccc") && !state.open);
}

static void what_is_refused(void)
{
    ArgandCodeLanguage language = {.keywords = view("mine")};
    CHECK(argand_code_language_find(NULL, 0, view("klingon"), &language) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_code_language_find(NULL, 0, view(""), &language) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_code_language_find(NULL, 0, view("c h"), &language) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_code_language_find(NULL, 1, view("c"), &language) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_code_language_find(NULL, 0, (ArgandByteView){NULL, 1}, &language) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_code_language_find(NULL, 0, view("c"), NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_code_language_at(argand_code_language_count(), &language) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_code_language_at(0, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!strcmp(language.keywords.data, "mine"));
    CHECK(argand_code_language_count() == 10);
    /* Every name leads to one language only. */
    for (size_t i = 0; i < argand_code_language_count(); ++i) {
        CHECK(argand_code_language_at(i, &language) == ARGAND_RESULT_OK);
        for (size_t at = 0; at < language.names.count;) {
            size_t end = at;
            while (end < language.names.count && language.names.data[end] != ' ') ++end;
            ArgandCodeLanguage found;
            CHECK(argand_code_language_find(NULL, 0, (ArgandByteView){language.names.data + at, end - at}, &found) == ARGAND_RESULT_OK);
            CHECK(found.names.data == language.names.data);
            at = end + 1;
        }
    }
    size_t at = 0;
    ArgandCodeState state = {0};
    ArgandCodeRun run;
    CHECK(argand_code_next(NULL, view("if x"), &at, &state, &run) && run.kind == ARGAND_CODE_PLAIN && run.source.end == 4);
    CHECK(!argand_code_next(NULL, view("if x"), &at, &state, &run));
    at = 0;
    CHECK(!argand_code_next(NULL, (ArgandByteView){NULL, 3}, &at, &state, &run) && !argand_code_next(NULL, view("x"), NULL, &state, &run));
    CHECK(!argand_code_next(NULL, view("x"), &at, NULL, &run) && !argand_code_next(NULL, view("x"), &at, &state, NULL));
    /* A state that no line left behind, and lists with half a pair. */
    const ArgandCodeLanguage odd = {.comment_pairs = view("<"), .long_strings = view("[ ] {"), .raw_strings = view("  ")};
    for (uint32_t open = 0; open < 40; ++open) {
        char kinds[64];
        state = (ArgandCodeState){open, open % 3};
        kinds_of(&odd, "a < [ b ] { c", &state, kinds);
    }
}

/* Any bytes: every piece ends, and they cover the line. The same bytes in one go and again give the same. */
static void any_bytes(void)
{
    static const char some[] = "\"'`#/*\\-$@{}[]()<>:;.e+0x1aZ_ \t\xc3\xa9\xf0\x9f\x98\x80\xff";
    uint32_t seed = 7;
    for (int round = 0; round < 20000; ++round) {
        ArgandCodeLanguage language;
        CHECK(argand_code_language_at((size_t)round % argand_code_language_count(), &language) == ARGAND_RESULT_OK);
        ArgandCodeState state = {0}, again = {0};
        for (int row = 0; row < 3; ++row) {
            char line[41], kinds[41], twice[41];
            for (int i = 0; i < 40; ++i) {
                seed = seed * 1664525u + 1013904223u;
                line[i] = some[(seed >> 16) % (sizeof some - 1)];
            }
            line[40] = 0;
            kinds_of(&language, line, &state, kinds);
            kinds_of(&language, line, &again, twice);
            CHECK(!strcmp(kinds, twice) && state.open == again.open && state.depth == again.depth);
        }
    }
}

int main(void)
{
    the_languages();
    lists_of_ones_own();
    what_is_refused();
    any_bytes();
    puts("code languages: every kind, over lines, lists of one's own, and any bytes");
    return 0;
}
