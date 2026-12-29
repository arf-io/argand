/* How a terminal shows pictures, found by asking it. The first questions are ones that every terminal answers or passes
 * over: its name, the pixels of a cell, its attributes. Only a terminal that gave its name is asked about the two
 * protocols, whose questions some old ones would print. */
#include <argand/picture_ask.h>

#include "input_internal.h"

#include <string.h>

#define LITERAL(text) ((ArgandByteView){text, sizeof(text) - 1})
#define FIRST "\x1b[>q\x1b[16t\x1b[c"
/* How many colors sixels have, and how large they may be. */
#define LIMITS "\x1b[?1;1;0S\x1b[?2;4;0S"
/* A picture of one pixel, whether it knows placeholders, what iTerm2 calls its capabilities, and its cell in points. */
#define SECOND "\x1b_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA\x1b\\\x1b_Ga=q,i=32,e=T,U=1\x1b\\\x1b]1337;Capabilities\x1b\\\x1b]1337;ReportCellSize\x1b\\" LIMITS "\x1b[c"

enum { ANSWER_US = 1000000, SIXELS = 4 };

static bool begins(ArgandByteView text, const char *with)
{
    const size_t count = strlen(with);
    return text.count >= count && !memcmp(text.data, with, count);
}

/* Whether a list of keys and values, between commas and up to a semicolon, holds this one. */
static bool has_key(ArgandByteView text, const char *key)
{
    const size_t count = strlen(key);
    for (size_t at = 0; at < text.count;) {
        size_t end = at;
        while (end < text.count && text.data[end] != ',' && text.data[end] != ';') ++end;
        if (end - at == count && !memcmp(text.data + at, key, count)) return true;
        if (end == text.count || text.data[end] == ';') return false;
        at = end + 1;
    }
    return false;
}

/* The features of iTerm2 are names run together, in a fixed order, and F stands for two of them: reports of the focus,
 * and files, which come after strikethrough and what follows it. */
static bool takes_files(ArgandByteView list)
{
    static const char *const between[] = {"Gs", "Go", "Sy", "H", "No", "Sx"};
    bool late = false;
    unsigned found = 0;
    for (size_t at = 0; at < list.count && list.data[at] >= 'A' && list.data[at] <= 'Z';) {
        size_t end = at + 1;
        while (end < list.count && list.data[end] >= 'a' && list.data[end] <= 'z') ++end;
        const size_t count = end - at;
        if (count == 1 && list.data[at] == 'F') {
            if (late || ++found == 2) return true;
        }
        for (size_t i = 0; i < sizeof between / sizeof *between; ++i) late = late || (strlen(between[i]) == count && !memcmp(between[i], list.data + at, count));
        while (end < list.count && list.data[end] >= '0' && list.data[end] <= '9') ++end;
        at = end;
    }
    return false;
}

/* A number with a point in it, in thousandths, up to a semicolon or the end. */
static bool take_number(ArgandByteView text, size_t *at, uint32_t *out)
{
    uint32_t value = 0, unit = 1000;
    const size_t start = *at;
    for (; *at < text.count && text.data[*at] >= '0' && text.data[*at] <= '9'; ++*at) {
        value = value * 10 + (uint32_t)(text.data[*at] - '0');
        if (value > 4096) return false;
    }
    if (*at == start) return false;
    value *= 1000;
    if (*at < text.count && text.data[*at] == '.')
        for (++*at; *at < text.count && text.data[*at] >= '0' && text.data[*at] <= '9'; ++*at) value += (uint32_t)(text.data[*at] - '0') * (unit /= 10);
    if (*at < text.count && text.data[(*at)++] != ';') return false;
    *out = value;
    return true;
}

/* Height, width and, from newer versions, the pixels to a point. */
static ArgandCellSize sharp_cell(ArgandByteView text)
{
    uint32_t height, width, scale;
    size_t at = 0;
    if (!take_number(text, &at, &height) || !take_number(text, &at, &width) || !take_number(text, &at, &scale) || at != text.count) return (ArgandCellSize){0};
    const uint64_t columns = ((uint64_t)width * scale + 500000) / 1000000, rows = ((uint64_t)height * scale + 500000) / 1000000;
    return columns && rows && columns <= 4096 && rows <= 4096 ? (ArgandCellSize){(uint32_t)columns, (uint32_t)rows} : (ArgandCellSize){0};
}

void argand_picture_answer(ArgandPictureAnswers *a, unsigned char kind, ArgandByteView text)
{
    if (kind == 'P' && begins(text, ">|")) {
        text.data += 2;
        text.count -= 2;
        if (text.count >= sizeof a->name) text.count = sizeof a->name - 1;
        memcpy(a->name, text.data, text.count);
        a->name[text.count] = 0;
    } else if (kind == '_' && begins(text, "G")) {
        const ArgandByteView keys = {text.data + 1, text.count - 1};
        const bool well = keys.count >= 3 && !memcmp(keys.data + keys.count - 3, ";OK", 3);
        a->kitty = a->kitty || (well && has_key(keys, "i=31"));
        a->placeholders = a->placeholders || (well && has_key(keys, "i=32") && has_key(keys, "e=T") && has_key(keys, "U=1"));
    } else if (kind == ']' && begins(text, "1337;Capabilities=")) {
        const size_t head = sizeof "1337;Capabilities=" - 1;
        a->files = takes_files((ArgandByteView){text.data + head, text.count - head});
    } else if (kind == ']' && begins(text, "1337;ReportCellSize=")) {
        const size_t head = sizeof "1337;ReportCellSize=" - 1;
        a->sharp = sharp_cell((ArgandByteView){text.data + head, text.count - head});
    }
}

/* Whether the name is this program's in at least this version. */
static bool named(const char *name, const char *program, unsigned major, unsigned minor)
{
    const size_t count = strlen(program);
    if (strncmp(name, program, count)) return false;
    name += count;
    unsigned given[2] = {0, 0};
    while (*name && (*name < '0' || *name > '9')) ++name;
    for (int i = 0; i < 2; ++i) {
        for (; *name >= '0' && *name <= '9'; ++name) given[i] = given[i] < 100000 ? given[i] * 10 + (unsigned)(*name - '0') : given[i];
        if (*name == '.') ++name;
    }
    return given[0] > major || (given[0] == major && given[1] >= minor);
}

/* A program between this one and the terminal: what it says of itself is not what the terminal shows. */
static bool between(const char *name)
{
    return !strncmp(name, "tmux", 4) || !strncmp(name, "screen", 6);
}

ArgandResult argand_pictures_ask_terminal(ArgandInputDecoder *decoder, ArgandTimeUs now, ArgandOutputWrite write, void *context)
{
    if (!decoder || !write) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandTimeUs until = now > UINT64_MAX - ANSWER_US ? UINT64_MAX : now + ANSWER_US;
    ArgandResult result = argand_input_expect_attributes(decoder, until);
    if (result != ARGAND_RESULT_OK) return result;
    decoder->answers = (ArgandPictureAnswers){.round = ASK_NAME};
    result = write(context, LITERAL(FIRST));
    if (result != ARGAND_RESULT_OK) decoder->answers.round = ASK_NOTHING;
    return result;
}

ArgandResult argand_pictures_answered(ArgandInputDecoder *decoder, ArgandTimeUs now, ArgandOutputWrite write, void *context,
                                      ArgandTerminalAnswer *answer, ArgandTerminalPictures *out)
{
    if (!decoder || !write || !answer || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandPictureAnswers *a = &decoder->answers;
    bool sixels;
    const ArgandTerminalAnswer said = argand_input_attribute(decoder, SIXELS, &sixels);
    if (a->round == ASK_NOTHING || said == ARGAND_TERMINAL_WAITING) {
        *answer = a->round == ASK_NOTHING ? ARGAND_TERMINAL_UNASKED : ARGAND_TERMINAL_WAITING;
        return ARGAND_RESULT_OK;
    }
    a->sixels = a->sixels || sixels;
    /* One that keeps its name to itself is only asked about what it says it has. */
    if (a->round == ASK_NAME && said == ARGAND_TERMINAL_ANSWERED && (a->name[0] ? !between(a->name) : a->sixels)) {
        a->round = ASK_WAYS;
        const ArgandResult result = argand_input_expect_attributes(decoder, now > UINT64_MAX - ANSWER_US ? UINT64_MAX : now + ANSWER_US);
        *answer = ARGAND_TERMINAL_WAITING;
        return result == ARGAND_RESULT_OK ? write(context, a->name[0] ? LITERAL(SECOND) : LITERAL(LIMITS "\x1b[c")) : result;
    }
    /* One that was silent may only be slow: the question stays open, and an answer goes on from here. */
    if (said == ARGAND_TERMINAL_ANSWERED) a->round = ASK_DONE;
    /* Before it could be asked about placeholders, a terminal that has them is known by its name. */
    const bool placeholders = a->placeholders || named(a->name, "kitty", 0, 28) || named(a->name, "ghostty", 1, 0);
    ArgandPictureWay way = ARGAND_PICTURES_CHARACTERS;
    if (a->kitty && placeholders) way = ARGAND_PICTURES_KITTY;
    else if (a->files) way = ARGAND_PICTURES_ITERM;
    else if (a->sixels && !between(a->name)) way = ARGAND_PICTURES_SIXEL;
    out->way = way;
    out->cell = a->sharp.columns && way != ARGAND_PICTURES_SIXEL ? a->sharp : a->cell;
    out->colors = a->colors;
    out->image_pixels = a->image_pixels;
    *answer = said;
    return ARGAND_RESULT_OK;
}
