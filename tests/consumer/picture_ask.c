/* What is asked of a terminal, what it answers, and what follows from that. The answers are those of real terminals, as
 * their documents give them or as they were heard, and a few that nobody should give. */
#include <argand/picture_ask.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "picture ask line %d: %s (%s)\n", __LINE__, #condition, who); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const char *who = "";
typedef struct Asked { char text[512]; size_t count; bool fail; } Asked;
static ArgandResult ask(void *context, ArgandByteView bytes)
{
    Asked *asked = context;
    if (asked->fail) return ARGAND_RESULT_TRANSPORT_FAILED;
    CHECK(asked->count + bytes.count < sizeof asked->text);
    memcpy(asked->text + asked->count, bytes.data, bytes.count);
    asked->count += bytes.count;
    return ARGAND_RESULT_OK;
}

/* Nothing of an answer becomes an event, except a letter typed in between. */
static unsigned feed(ArgandInputDecoder *decoder, const char *text, size_t piece, ArgandTimeUs now)
{
    unsigned events = 0;
    const size_t count = strlen(text);
    for (size_t at = 0; at < count;) {
        ArgandInputRead read;
        const size_t left = count - at;
        OK(argand_input_read(decoder, (ArgandByteView){text + at, piece && piece < left ? piece : left}, now, &read));
        at += read.consumed;
        events += read.status == ARGAND_INPUT_READY;
    }
    return events;
}

#define ST "\x1b\\"
#define KITTY "\x1b_Gi=31;OK" ST
#define LONG "0123456789012345678901234567890123456789012345678901234567890123456789"

typedef struct Case {
    const char *who, *first, *second;      /* second NULL: it is not asked again. */
    ArgandPictureWay way;
    ArgandCellSize cell;
    uint32_t colors;                       /* The limits of its sixels. */
    ArgandCellSize image;
} Case;

static const Case cases[] = {
    {"kitty now", "\x1bP>|kitty(0.52.1)" ST "\x1b[6;40;18t\x1b[?62;52c", KITTY "\x1b_Gi=32,e=T,U=1;OK" ST "\x1b[?62;52c", ARGAND_PICTURES_KITTY, {18, 40}, 0, {0, 0}},
    {"kitty before it could be asked", "\x1bP>|kitty(0.28.0)" ST "\x1b[6;40;18t\x1b[?62;c", KITTY KITTY "\x1b[?62;c", ARGAND_PICTURES_KITTY, {18, 40}, 0, {0, 0}},
    {"kitty before placeholders", "\x1bP>|kitty(0.27.9)" ST "\x1b[6;40;18t\x1b[?62;c", KITTY "\x1b[?62;c", ARGAND_PICTURES_CHARACTERS, {18, 40}, 0, {0, 0}},
    {"ghostty", "\x1bP>|ghostty 1.4.0" ST "\x1b[6;34;16t\x1b[?62;22;52c", KITTY "\x1b_Gi=32;EINVAL: dimensions required" ST "\x1b[?62;22;52c", ARGAND_PICTURES_KITTY, {16, 34}, 0, {0, 0}},
    {"ghostty with its clipboard shut", "\x1bP>|ghostty 1.4.0" ST "\x1b[6;34;16t\x1b[?62;22c", KITTY "\x1b_Gi=32;EINVAL: dimensions required" ST "\x1b[?62;22c", ARGAND_PICTURES_KITTY, {16, 34}, 0, {0, 0}},
    {"ghostty with its pictures switched off", "\x1bP>|ghostty 1.4.0" ST "\x1b[6;34;16t\x1b[?62;22;52c", "\x1b[?62;22;52c", ARGAND_PICTURES_CHARACTERS, {16, 34}, 0, {0, 0}},
    {"the protocol without placeholders, and sixels", "\x1bP>|WezTerm 20240203" ST "\x1b[6;30;14t\x1b[?65;4;6;18;22c", KITTY "\x1b_Gi=32;OK" ST "\x1b[?65;4;6;18;22c",
     ARGAND_PICTURES_SIXEL, {14, 30}, 0, {0, 0}},
    {"a key it does not name is a key it does not know", "\x1bP>|other 1" ST "\x1b[?62;c", KITTY "\x1b_Gi=32,e=T;OK" ST "\x1b[?62;c", ARGAND_PICTURES_CHARACTERS, {0, 0}, 0, {0, 0}},
    {"an error", "\x1bP>|other 1" ST "\x1b[?62;c", "\x1b_Gi=31;EINVAL:no" ST "\x1b_Gi=32,e=T,U=1;ENOTSUP" ST "\x1b[?62;c", ARGAND_PICTURES_CHARACTERS, {0, 0}, 0, {0, 0}},
    {"iTerm2", "\x1bP>|iTerm2 3.5.10" ST "\x1b[6;17;8t\x1b[?62;4c", "\x1b]1337;Capabilities=T3CwLrMSc7UUw9Ts3BFGsGoSyHNoSxF" ST "\x1b[?62;4c", ARGAND_PICTURES_ITERM, {8, 17}, 0, {0, 0}},
    {"iTerm2 on a sharp screen", "\x1bP>|iTerm2 3.5.10" ST "\x1b[6;17;8t\x1b[?62;4c", "\x1b]1337;Capabilities=T3BFF" ST "\x1b]1337;ReportCellSize=17.50;8.00;2.0" ST "\x1b[?62;4c",
     ARGAND_PICTURES_ITERM, {16, 35}, 0, {0, 0}},
    {"a size without the scale", "\x1bP>|iTerm2 3.2" ST "\x1b[6;17;8t\x1b[?62;4c", "\x1b]1337;Capabilities=T3BFF" ST "\x1b]1337;ReportCellSize=17.50;8.00" ST "\x1b[?62;4c", ARGAND_PICTURES_ITERM, {8, 17}, 0, {0, 0}},
    {"sizes that are none", "\x1bP>|x 1" ST "\x1b[6;17;8t\x1b[?62;4c", "\x1b]1337;ReportCellSize=17.5;8;0" ST "\x1b]1337;ReportCellSize=9999999999;8;1" ST "\x1b]1337;ReportCellSize=;;" ST
     "\x1b]1337;ReportCellSize=17,5;8;2" ST "\x1b]1337;ReportCellSize=4000;8;2" ST "\x1b]1337;ReportCellSize=17.5;8;2;9" ST "\x1b[?62;4c", ARGAND_PICTURES_SIXEL, {8, 17}, 0, {0, 0}},
    {"more digits than anybody needs", "\x1bP>|x 1" ST "\x1b[?62;4c", "\x1b]1337;Capabilities=T3BFF" ST "\x1b]1337;ReportCellSize=17.4999999;8.;1" ST "\x1b[?62;4c", ARGAND_PICTURES_ITERM, {8, 17}, 0, {0, 0}},
    {"iTerm2, the string ended by a bell", "\x1bP>|iTerm2 3.5.10" ST "\x1b[?62;4c", "\x1b]1337;Capabilities=T3BFHF\x07\x1b[?62;4c", ARGAND_PICTURES_ITERM, {0, 0}, 0, {0, 0}},
    {"files, and no word on the focus", "\x1bP>|x 1" ST "\x1b[?1;2c", "\x1b]1337;Capabilities=T3SyF" ST "\x1b[?1;2c", ARGAND_PICTURES_ITERM, {0, 0}, 0, {0, 0}},
    {"the focus, and no files", "\x1bP>|x 1" ST "\x1b[?1;2c", "\x1b]1337;Capabilities=T3BFGsHNo-F" ST "\x1b[?1;2c", ARGAND_PICTURES_CHARACTERS, {0, 0}, 0, {0, 0}},
    {"foot", "\x1bP>|foot(1.16.2)" ST "\x1b[6;22;11t\x1b[?62;4;22;28;29c", "\x1b[?1;0;1024S\x1b[?2;0;10000;10000S\x1b[?62;4;22;28;29c", ARGAND_PICTURES_SIXEL, {11, 22}, 1024, {10000, 10000}},
    {"one that keeps its name to itself", "\x1b[?63;1;2;4;6;9;15;22c", "\x1b[?1;0;16S\x1b[?2;0;800;480S\x1b[?63;1;2;4;6;9;15;22c", ARGAND_PICTURES_SIXEL, {0, 0}, 16, {800, 480}},
    {"sixels, and it says no more", "\x1b[?63;4c", "\x1b[?63;4c", ARGAND_PICTURES_SIXEL, {0, 0}, 0, {0, 0}},
    {"limits that are none", "\x1bP>|x 1" ST "\x1b[6;17;8t\x1b[?62;4c", "\x1b[?1;3;256S\x1b[?1;0;1S\x1b[?1;0;S\x1b[?1;0;16;16S\x1b[?2;0;0;800S\x1b[?2;0;800S\x1b[?2;1;800;800S\x1b[?2;0;99999999999;8S\x1b[?S\x1b[?3;0;5;5S\x1b[?2;0;1;2;3S\x1b[?62;4c",
     ARGAND_PICTURES_SIXEL, {8, 17}, 0, {0, 0}},
    {"sixels by the cell of sixels", "\x1bP>|x 1" ST "\x1b[6;17;8t\x1b[?62;4c", "\x1b]1337;ReportCellSize=17.5;8;2" ST "\x1b[?62;4c", ARGAND_PICTURES_SIXEL, {8, 17}, 0, {0, 0}},
    {"one that knows nothing", "\x1b[?1;2c", NULL, ARGAND_PICTURES_CHARACTERS, {0, 0}, 0, {0, 0}},
    {"tmux", "\x1bP>|tmux 3.8a" ST "\x1b[6;16;8t\x1b[?1;2;4c", NULL, ARGAND_PICTURES_CHARACTERS, {8, 16}, 0, {0, 0}},
    {"screen", "\x1bP>|screen 5.0" ST "\x1b[?1;4c", NULL, ARGAND_PICTURES_CHARACTERS, {0, 0}, 0, {0, 0}},
    {"cells of no size", "\x1b[6;0;9t\x1b[6;5000;9t\x1b[?1;4c", "\x1b[?1;4c", ARGAND_PICTURES_SIXEL, {0, 0}, 0, {0, 0}},
    {"a name without end", "\x1bP>|" LONG LONG LONG LONG LONG ST "\x1b[?1;4c", "\x1b[?1;4c", ARGAND_PICTURES_SIXEL, {0, 0}, 0, {0, 0}},
    {"a long name", "\x1bP>|" LONG ST "\x1b[?1;4c", "\x1b[?1;4c", ARGAND_PICTURES_SIXEL, {0, 0}, 0, {0, 0}},
    {"strings of other kinds", "\x1b]11;rgb:00/00/00\x07\x1bP1$r0m" ST "\x1b_x" ST "\x1b_" ST "\x1b[?1;2c", NULL, ARGAND_PICTURES_CHARACTERS, {0, 0}, 0, {0, 0}},
};

static void check_case(const Case *c, size_t piece)
{
    who = c->who;
    ArgandInputDecoder *decoder;
    Asked asked = {.count = 0};
    ArgandTerminalAnswer answer;
    ArgandTerminalPictures how = {.way = ARGAND_PICTURES_ASK, .step_pixels = 77}, before = how;
    OK(argand_input_create(NULL, NULL, &decoder));
    OK(argand_pictures_answered(decoder, 5, ask, &asked, &answer, &how));
    CHECK(answer == ARGAND_TERMINAL_UNASKED && !asked.count);
    /* What comes before the question is no answer to it. */
    CHECK(!feed(decoder, "\x1bP>|kitty(0.52.1)" ST "\x1b_Gi=31;OK" ST "\x1b[6;1;1t\x1b[?1;0;16S", piece, 5));
    OK(argand_pictures_ask_terminal(decoder, 10, ask, &asked));
    const size_t first = asked.count;
    CHECK(first && !memchr(asked.text, '_', first) && !memchr(asked.text, ']', first) && !memcmp(asked.text + first - 3, "\x1b[c", 3));
    ArgandTimeUs due;
    CHECK(argand_input_deadline(decoder, &due) && due == 1000010);
    OK(argand_pictures_answered(decoder, 10, ask, &asked, &answer, &how));
    CHECK(answer == ARGAND_TERMINAL_WAITING && asked.count == first && !memcmp(&how, &before, sizeof how));
    CHECK(feed(decoder, "q", piece, 11) == 1 && !feed(decoder, c->first, piece, 20));
    OK(argand_pictures_answered(decoder, 20, ask, &asked, &answer, &how));
    if (c->second) {
        CHECK(answer == ARGAND_TERMINAL_WAITING && asked.count > first && !memcmp(asked.text + asked.count - 3, "\x1b[c", 3) && !memcmp(&how, &before, sizeof how));
        CHECK(argand_input_deadline(decoder, &due) && due == 1000020 && !feed(decoder, c->second, piece, 30));
        OK(argand_pictures_answered(decoder, 30, ask, &asked, &answer, &how));
    } else CHECK(asked.count == first);
    CHECK(answer == ARGAND_TERMINAL_ANSWERED && how.way == c->way && how.cell.columns == c->cell.columns && how.cell.rows == c->cell.rows && how.step_pixels == 77);
    CHECK(how.colors == c->colors && how.image_pixels.columns == c->image.columns && how.image_pixels.rows == c->image.rows);
    CHECK(!argand_input_deadline(decoder, &due));
    /* Asked again, it says it again and asks nothing. */
    const size_t count = asked.count;
    how = before;
    OK(argand_pictures_answered(decoder, 40, ask, &asked, &answer, &how));
    CHECK(answer == ARGAND_TERMINAL_ANSWERED && how.way == c->way && asked.count == count);
    argand_input_destroy(decoder);
}

/* No answer, to the first question or to the second. */
static void check_silence(void)
{
    who = "silence";
    for (int second = 0; second < 2; ++second) {
        ArgandInputDecoder *decoder;
        Asked asked = {.count = 0};
        ArgandTerminalAnswer answer;
        ArgandTerminalPictures how = {.way = ARGAND_PICTURES_ASK};
        OK(argand_input_create(NULL, NULL, &decoder));
        OK(argand_pictures_ask_terminal(decoder, 0, ask, &asked));
        if (second) CHECK(!feed(decoder, "\x1bP>|x 1" ST "\x1b[?62;4c", 0, 1));
        OK(argand_pictures_answered(decoder, 1, ask, &asked, &answer, &how));
        CHECK(answer == ARGAND_TERMINAL_WAITING);
        ArgandInputRead read;
        OK(argand_input_read(decoder, (ArgandByteView){0}, 1000001, &read));
        OK(argand_pictures_answered(decoder, 1000001, ask, &asked, &answer, &how));
        CHECK(answer == ARGAND_TERMINAL_SILENT && how.way == (second ? ARGAND_PICTURES_SIXEL : ARGAND_PICTURES_CHARACTERS));
        argand_input_destroy(decoder);
    }
}

/* An answer that comes after its time, as over a slow connection: to the first question, to the second, or to both. */
static void check_late(size_t piece)
{
    who = "late";
    for (int late = 1; late < 4; ++late) {
        ArgandInputDecoder *decoder;
        Asked asked = {.count = 0};
        ArgandTerminalAnswer answer;
        ArgandTerminalPictures how = {.way = ARGAND_PICTURES_ASK};
        ArgandInputRead read;
        ArgandTimeUs now = 0, due;
        OK(argand_input_create(NULL, NULL, &decoder));
        OK(argand_pictures_ask_terminal(decoder, now, ask, &asked));
        for (int round = 0; round < 2; ++round) {
            if (late >> round & 1) {
                now += 1000000;
                OK(argand_input_read(decoder, (ArgandByteView){0}, now, &read));
                for (int again = 0; again < 2; ++again) {
                    OK(argand_pictures_answered(decoder, now, ask, &asked, &answer, &how));
                    CHECK(answer == ARGAND_TERMINAL_SILENT && how.way == ARGAND_PICTURES_CHARACTERS && !argand_input_deadline(decoder, &due));
                }
                CHECK(feed(decoder, "q", piece, ++now) == 1);
            }
            const size_t count = asked.count;
            CHECK(!feed(decoder, round ? KITTY "\x1b_Gi=32,e=T,U=1;OK" ST "\x1b[?62;52c" : "\x1bP>|kitty(0.52.1)" ST "\x1b[6;40;18t\x1b[?62;52c", piece, ++now));
            OK(argand_pictures_answered(decoder, now, ask, &asked, &answer, &how));
            CHECK(answer == (round ? ARGAND_TERMINAL_ANSWERED : ARGAND_TERMINAL_WAITING) && (asked.count == count) == (round == 1));
        }
        CHECK(how.way == ARGAND_PICTURES_KITTY && how.cell.columns == 18 && how.cell.rows == 40);
        argand_input_destroy(decoder);
    }
}

static void check_refusals(void)
{
    who = "refusals";
    ArgandInputDecoder *decoder;
    Asked asked = {.fail = true};
    ArgandTerminalAnswer answer;
    ArgandTerminalPictures how = {.way = ARGAND_PICTURES_ASK};
    OK(argand_input_create(NULL, NULL, &decoder));
    CHECK(argand_pictures_ask_terminal(NULL, 0, ask, &asked) == ARGAND_RESULT_INVALID_ARGUMENT && argand_pictures_ask_terminal(decoder, 0, NULL, &asked) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pictures_answered(NULL, 0, ask, &asked, &answer, &how) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pictures_answered(decoder, 0, NULL, &asked, &answer, &how) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pictures_answered(decoder, 0, ask, &asked, NULL, &how) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pictures_answered(decoder, 0, ask, &asked, &answer, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_pictures_ask_terminal(decoder, 0, ask, &asked) == ARGAND_RESULT_TRANSPORT_FAILED);
    OK(argand_pictures_answered(decoder, 0, ask, &asked, &answer, &how));
    CHECK(answer == ARGAND_TERMINAL_UNASKED && how.way == ARGAND_PICTURES_ASK);
    argand_input_destroy(decoder);
}

int main(void)
{
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i)
        for (size_t piece = 0; piece < 4; ++piece) check_case(&cases[i], piece);
    check_silence();
    for (size_t piece = 0; piece < 4; ++piece) check_late(piece);
    check_refusals();
    return 0;
}
