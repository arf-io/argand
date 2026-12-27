#include "color_ask.h"

static bool take_decimal(ArgandByteView text, size_t *at, uint32_t *out)
{
    const size_t start = *at;
    uint32_t value = 0;
    for (; *at < text.count && text.data[*at] >= '0' && text.data[*at] <= '9'; ++*at) {
        if (value > 9999999) return false;
        value = value * 10 + (uint32_t)(text.data[*at] - '0');
    }
    *out = value;
    return *at > start;
}

/* The answer is 1$r, the numbers of the letters as they are now, and m. */
void argand_color_answer(ArgandColorAnswers *answers, ArgandByteView text)
{
    if (!answers->asked || text.count < 4 || text.data[0] != '1' || text.data[1] != '$' || text.data[2] != 'r' || text.data[text.count - 1] != 'm') return;
    text.count -= 1;
    for (size_t at = 3; at < text.count; ++at) {
        uint32_t number, kind;
        if (!take_decimal(text, &at, &number)) return;
        if (number == 38) {
            /* All that follows says which color: 2 for a color in full, 5 for the number of one. */
            if (at < text.count && (text.data[at] == ';' || text.data[at] == ':') && (++at, take_decimal(text, &at, &kind))) answers->fewer = kind == 5;
            return;
        }
        if ((number >= 30 && number <= 37) || (number >= 90 && number <= 97)) {
            answers->fewer = true;
            return;
        }
        if (at < text.count && text.data[at] != ';' && text.data[at] != ':') return;
    }
}

void argand_color_version(ArgandColorAnswers *answers, ArgandByteView numbers)
{
    enum { SCREEN = 83, SCREEN_FIVE = 50000 };
    uint32_t program, version;
    size_t at = 0;
    if (!answers->asked) return;
    answers->ended = true;
    if (take_decimal(numbers, &at, &program) && program == SCREEN && at < numbers.count && numbers.data[at] == ';' &&
        (++at, take_decimal(numbers, &at, &version)) && version < SCREEN_FIVE) answers->fewer = true;
}
