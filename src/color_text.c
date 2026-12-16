/* Colors as words: the names of the spaces and their channels, and a color written and read as text. Numbers are
 * written and read without the C library, whose decimal point is the locale's. */
#include "color_internal.h"

#include <argand/json.h>

#include <math.h>
#include <string.h>

static const char *const space_names[7] = {"srgb", "linear-srgb", "hsl", "hsv", "oklab", "oklch", "cmyk"};

#define UNIT(n) {n, 0, 1, 0, 1, false}
#define HUE {"hue", 0, 360, 0, 360, true}
static const ArgandColorChannel channels[7][4] = {
    {UNIT("red"), UNIT("green"), UNIT("blue"), {0}},
    {UNIT("red"), UNIT("green"), UNIT("blue"), {0}},
    {HUE, UNIT("saturation"), UNIT("lightness"), {0}},
    {HUE, UNIT("saturation"), UNIT("value"), {0}},
    {UNIT("lightness"), {"a", -0.5, 0.5, -0.34, 0.34, false}, {"b", -0.5, 0.5, -0.34, 0.34, false}, {0}},
    {UNIT("lightness"), {"chroma", 0, 0.5, 0, 0.34, false}, HUE, {0}},
    {UNIT("cyan"), UNIT("magenta"), UNIT("yellow"), UNIT("black")},
};

const char *argand_color_space_name(ArgandColorSpace space) { return argand_color_space_valid(space) ? space_names[space] : NULL; }

ArgandResult argand_color_space_parse(const char *name, ArgandColorSpace *out)
{
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (int i = 0; i < 7; ++i)
        if (!strcmp(name, space_names[i])) { *out = (ArgandColorSpace)i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

uint32_t argand_color_channel_count(ArgandColorSpace space) { return !argand_color_space_valid(space) ? 0 : space == ARGAND_COLOR_CMYK ? 4 : 3; }

ArgandResult argand_color_channel(ArgandColorSpace space, uint32_t index, ArgandColorChannel *out)
{
    if (!out || index >= argand_color_channel_count(space)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = channels[space][index];
    return ARGAND_RESULT_OK;
}

/* At most `places` digits after the point, none of them a zero at the end. */
size_t argand_color_number_(double value, int places, char out[24])
{
    const double scale = places == 2 ? 100.0 : 10000.0;
    const bool below = value < 0;
    uint64_t whole = (uint64_t)floor(fabs(value) * scale + 0.5);
    char digits[24];
    size_t n = 0, at = 0;
    for (int k = 0; k < places || whole || k == places; ++k) {
        const char digit = (char)('0' + whole % 10);
        whole /= 10;
        if (k == places && n) digits[n++] = '.';
        if (k >= places || n || digit != '0') digits[n++] = digit;
    }
    if (below && !(n == 1 && digits[0] == '0')) out[at++] = '-';
    while (n) out[at++] = digits[--n];
    out[at] = 0;
    return at;
}

ArgandResult argand_color_format(ArgandColor color, char *out, size_t size, size_t *written)
{
    if (!out || !argand_color_space_valid(color.space) || !isfinite(color.alpha)) return ARGAND_RESULT_INVALID_ARGUMENT;
    char text[ARGAND_COLOR_TEXT_BYTES];
    size_t at = strlen(space_names[color.space]);
    memcpy(text, space_names[color.space], at);
    const uint32_t count = argand_color_channel_count(color.space);
    for (uint32_t k = 0; k <= count; ++k) {
        if (k == count && color.alpha >= 1.0) break;
        const double value = k == count ? color.alpha : color.channel[k];
        if (!isfinite(value) || fabs(value) > 1e9) return ARGAND_RESULT_OUT_OF_RANGE;
        text[at++] = ' ';
        at += argand_color_number_(value, k < count && channels[color.space][k].turns ? 2 : 4, text + at);
    }
    text[at] = 0;
    if (at >= size) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    memcpy(out, text, at + 1);
    if (written) *written = at;
    return ARGAND_RESULT_OK;
}

static int digit_of(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : -1;
}

static bool hexadecimal(const char *text, size_t count, bool marked, ArgandRgba *out)
{
    if (count != 6 && count != 8 && !(marked && count == 3)) return false;
    uint8_t value[4] = {0, 0, 0, 255};
    for (size_t k = 0; k < count; ++k) {
        const int digit = digit_of(text[k]);
        if (digit < 0) return false;
        if (count == 3) value[k] = (uint8_t)(digit * 17);
        else value[k / 2] = (uint8_t)(k % 2 ? value[k / 2] * 16 + digit : digit);
    }
    *out = (ArgandRgba){value[0], value[1], value[2], value[3]};
    return true;
}

static bool parting(char c) { return c == ' ' || c == '\t' || c == ',' || c == '(' || c == ')' || c == '/'; }

/* A number as a person types it: JSON's, and .5, 5. and +5. */
bool argand_color_number_typed_(const char *text, size_t count, double *out)
{
    char number[48];
    size_t at = 0, from = 0;
    if (count && (text[0] == '+' || text[0] == '-')) {
        if (text[0] == '-') number[at++] = '-';
        from = 1;
    }
    while (from + 1 < count && text[from] == '0' && text[from + 1] >= '0' && text[from + 1] <= '9') ++from;
    if (from == count || count - from > sizeof number - 4) return false;
    if (text[from] == '.') {
        if (from + 1 == count) return false;
        number[at++] = '0';
    }
    memcpy(number + at, text + from, count - from);
    at += count - from;
    if (number[at - 1] == '.') number[at++] = '0';
    return argand_json_decimal((ArgandByteView){number, at}, out) == ARGAND_RESULT_OK;
}

ArgandResult argand_color_parse(ArgandByteView text, ArgandColor *out)
{
    if (!out || (!text.data && text.count)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const char *at = text.data, *end = at + text.count;
    while (at < end && parting(*at)) ++at;
    while (end > at && parting(end[-1])) --end;
    const bool marked = at < end && *at == '#';
    if (marked) ++at;
    ArgandRgba rgba;
    if (hexadecimal(at, (size_t)(end - at), marked, &rgba)) {
        *out = argand_color_from_rgba(rgba);
        return ARGAND_RESULT_OK;
    }
    ArgandColor color = {.alpha = 1};
    uint32_t words = 0, count = 0;
    while (at < end) {
        const char *from = at;
        while (at < end && !parting(*at)) ++at;
        const size_t length = (size_t)(at - from);
        if (!words) {
            int space = 0;
            while (space < 7 && (strlen(space_names[space]) != length || memcmp(space_names[space], from, length))) ++space;
            if (space == 7) return ARGAND_RESULT_INVALID_ARGUMENT;
            color.space = (ArgandColorSpace)space;
            count = argand_color_channel_count(color.space);
        } else {
            double value;
            if (words > count + 1 || !argand_color_number_typed_(from, length, &value)) return ARGAND_RESULT_INVALID_ARGUMENT;
            const bool alpha = words == count + 1;
            const ArgandColorChannel *channel = &channels[color.space][alpha ? 0 : words - 1];
            if (alpha ? value < 0 || value > 1 : !channel->turns && (value < channel->minimum || value > channel->maximum)) return ARGAND_RESULT_OUT_OF_RANGE;
            if (alpha) color.alpha = value;
            else color.channel[words - 1] = value;
        }
        ++words;
        while (at < end && parting(*at)) ++at;
    }
    if (words != count + 1 && words != count + 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = color;
    return ARGAND_RESULT_OK;
}
