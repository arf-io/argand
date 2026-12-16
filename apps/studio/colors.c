/* Colours as the scene takes them: "#rrggbb", "#rrggbbaa", 0xRRGGBB as a
 * number, or {"space", "channels", "alpha", "gamut"} in any of the seven
 * spaces. The forms show each as a swatch with its own words, convert
 * between spaces, and take what a person types in any of them. */
#include "studio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const space_names[7] = {"srgb", "linear-srgb", "hsl", "hsv", "oklab", "oklch", "cmyk"};
static const char *const gamut_names[3] = {"clip", "reduce-chroma", "reject"};

const char *color_space_name(int space) { return space >= 0 && space < 7 ? space_names[space] : "hex"; }

int color_space_index(const char *name)
{
    for (int i = 0; i < 7; ++i)
        if (!strcmp(name, space_names[i])) return i;
    return -1;
}

int color_channel_count(int space) { return space == ARGAND_COLOR_CMYK ? 4 : 3; }

/* The channels of each space: their names and the range a person edits them in. */
static const struct { const char *name; double low, high; const char *help; } channels[7][4] = {
    {{"red", 0, 1, "Red, 0 to 1."}, {"green", 0, 1, "Green, 0 to 1."}, {"blue", 0, 1, "Blue, 0 to 1."}},
    {{"red", 0, 1, "Red in linear light, 0 to 1."}, {"green", 0, 1, "Green in linear light, 0 to 1."}, {"blue", 0, 1, "Blue in linear light, 0 to 1."}},
    {{"hue", 0, 360, "Hue in degrees."}, {"saturation", 0, 1, "Saturation, 0 to 1."}, {"lightness", 0, 1, "Lightness, 0 to 1."}},
    {{"hue", 0, 360, "Hue in degrees."}, {"saturation", 0, 1, "Saturation, 0 to 1."}, {"value", 0, 1, "Value, 0 to 1."}},
    {{"lightness", 0, 1, "OK lightness, 0 to 1."}, {"a", -0.5, 0.5, "Green (negative) to red (positive)."}, {"b", -0.5, 0.5, "Blue (negative) to yellow (positive)."}},
    {{"lightness", 0, 1, "OK lightness, 0 to 1."}, {"chroma", 0, 0.4, "Chroma: 0 is grey; most screens show up to about 0.3."}, {"hue", 0, 360, "Hue in degrees."}},
    {{"cyan", 0, 1, "Cyan, 0 to 1."}, {"magenta", 0, 1, "Magenta, 0 to 1."}, {"yellow", 0, 1, "Yellow, 0 to 1."}, {"black", 0, 1, "Black, 0 to 1."}},
};

static char *space_choices[8] = {"oklch", "oklab", "srgb", "linear-srgb", "hsl", "hsv", "cmyk", "hex"};
static char *hex_choices[1] = {"hex"};
static char *gamut_choices[3] = {"clip", "reduce-chroma", "reject"};
static Field space_field = {.name = "space", .help = "The colour space: one of the seven the scene takes, or hex (#rrggbb). Changing it converts the colour.",
                            .kind = FIELD_CHOICE, .choices = space_choices, .choice_count = 8};
static Field hex_space_field = {.name = "space", .help = "This format takes colours as #rrggbb only.", .kind = FIELD_CHOICE, .choices = hex_choices, .choice_count = 1};
static Field alpha_field = {.name = "alpha", .help = "Opacity, 0 (clear) to 1.", .kind = FIELD_NUMBER, .bounded = true, .minimum = 0, .maximum = 1, .fallback = "1"};
static Field gamut_field = {.name = "gamut", .help = "Outside what sRGB shows: clip it, reduce its chroma until it fits, or reject the colour.",
                           .kind = FIELD_CHOICE, .choices = gamut_choices, .choice_count = 3, .fallback = "\"clip\""};
static Field channel_fields[7][4];

/* Without hex, the last of the choices. */
static Field parts_space_field = {.name = "space", .help = "The colour space: one of the seven the scene takes. Changing it converts the colour.",
                                  .kind = FIELD_CHOICE, .choices = space_choices, .choice_count = 7};

const Field *color_space_field(const Field *of) { return of->hex_only ? &hex_space_field : of->parts_only ? &parts_space_field : &space_field; }
const Field *color_alpha_field(void) { return &alpha_field; }
const Field *color_gamut_field(void) { return &gamut_field; }

const Field *color_channel_field(int space, int channel)
{
    if (space < 0 || space >= 7 || channel < 0 || channel >= color_channel_count(space)) return NULL;
    Field *field = &channel_fields[space][channel];
    if (!field->name[0]) {
        snprintf(field->name, sizeof field->name, "%s", channels[space][channel].name);
        snprintf(field->help, sizeof field->help, "%s", channels[space][channel].help);
        field->kind = FIELD_NUMBER;
        field->bounded = true;
        field->minimum = channels[space][channel].low;
        field->maximum = channels[space][channel].high;
    }
    return field;
}

static int hexval(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : -1;
}

static bool hex_rgba(const char *text, ArgandRgba *out)
{
    const size_t n = strlen(text);
    if (text[0] != '#' || (n != 7 && n != 9)) return false;
    uint8_t c[4] = {0, 0, 0, 255};
    for (size_t k = 0; k < (n - 1) / 2; ++k) {
        const int hi = hexval(text[1 + 2 * k]), lo = hexval(text[2 + 2 * k]);
        if (hi < 0 || lo < 0) return false;
        c[k] = (uint8_t)(hi * 16 + lo);
    }
    *out = (ArgandRgba){c[0], c[1], c[2], c[3]};
    return true;
}

bool color_read(const char *json, ArgandColor *out, int *gamut, bool *hex)
{
    if (gamut) *gamut = -1;
    if (hex) *hex = false;
    if (!json) return false;
    char text[32];
    double number;
    if (json[0] == '"') {
        ArgandRgba rgba;
        if (!sj_string(json, text, sizeof text) || !hex_rgba(text, &rgba)) return false;
        *out = argand_color_from_rgba(rgba);
        if (hex) *hex = true;
        return true;
    }
    if (sj_number(json, &number)) {
        if (!(number >= 0 && number <= 0xffffff) || number != floor(number)) return false;
        const uint32_t v = (uint32_t)number;
        *out = argand_color_from_rgba((ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255});
        if (hex) *hex = true;
        return true;
    }
    if (json[0] != '{') return false;
    char *space = sj_get(json, "space");
    const int which = space && sj_string(space, text, sizeof text) ? color_space_index(text) : -1;
    free(space);
    if (which < 0) return false;
    ArgandColor color = {.space = (ArgandColorSpace)which, .channel = {0, 0, 0, 0}, .alpha = 1.0};
    for (int k = 0; k < color_channel_count(which); ++k) {
        char path[24];
        snprintf(path, sizeof path, "channels.%d", k);
        char *value = sj_get(json, path);
        const bool ok = value && sj_number(value, &color.channel[k]);
        free(value);
        if (!ok) return false;
    }
    char *alpha = sj_get(json, "alpha");
    if (alpha && !sj_number(alpha, &color.alpha)) { free(alpha); return false; }
    free(alpha);
    char *policy = sj_get(json, "gamut");
    if (policy && gamut && sj_string(policy, text, sizeof text))
        for (int i = 0; i < 3; ++i) if (!strcmp(text, gamut_names[i])) *gamut = i;
    free(policy);
    *out = color;
    return true;
}

/* A channel to four decimals (hues and other large ranges to two). */
static void channel_text(double value, double range, char *out, size_t capacity)
{
    const double scale = range > 10 ? 100.0 : 10000.0;
    double rounded = round(value * scale) / scale;
    if (rounded == 0) rounded = 0;      /* no "-0" */
    sj_number_text(rounded, out, capacity);
}

char *color_write(ArgandColor color, int space, int gamut)
{
    if (space < 0) {
        ArgandRgba rgba;
        if (argand_color_to_rgba(color, ARGAND_GAMUT_CLIP, &rgba) != ARGAND_RESULT_OK) return NULL;
        char text[16];
        if (rgba.alpha == 255) snprintf(text, sizeof text, "#%02x%02x%02x", rgba.red, rgba.green, rgba.blue);
        else snprintf(text, sizeof text, "#%02x%02x%02x%02x", rgba.red, rgba.green, rgba.blue, rgba.alpha);
        return sj_quote(text);
    }
    ArgandColor converted = color;
    if ((int)color.space != space && argand_color_convert(color, (ArgandColorSpace)space, ARGAND_GAMUT_CLIP, &converted) != ARGAND_RESULT_OK) return NULL;
    SjBuffer out = {0};
    sj_printf(&out, "{\"space\":\"%s\",\"channels\":[", space_names[space]);
    for (int k = 0; k < color_channel_count(space); ++k) {
        char number[40];
        channel_text(converted.channel[k], channels[space][k].high - channels[space][k].low, number, sizeof number);
        sj_printf(&out, "%s%s", k ? "," : "", number);
    }
    char alpha[40];
    channel_text(converted.alpha, 1, alpha, sizeof alpha);
    sj_printf(&out, "],\"alpha\":%s", alpha);
    if (gamut >= 0 && gamut < 3) sj_printf(&out, ",\"gamut\":\"%s\"", gamut_names[gamut]);
    sj_puts(&out, "}");
    return sj_take(&out);
}

bool color_rgba(const char *json, ArgandRgba *out)
{
    ArgandColor color;
    int gamut;
    if (!color_read(json, &color, &gamut, NULL)) return false;
    return argand_color_to_rgba(color, gamut == 1 ? ARGAND_GAMUT_REDUCE_CHROMA : ARGAND_GAMUT_CLIP, out) == ARGAND_RESULT_OK;
}

char *color_typed(const char *typed, bool hex_only)
{
    while (*typed == ' ') ++typed;
    /* #rrggbb, rrggbb, #rrggbbaa */
    char hex[16];
    snprintf(hex, sizeof hex, "%s%s", typed[0] == '#' ? "" : "#", typed);
    for (char *p = hex + strlen(hex); p > hex && p[-1] == ' '; --p) p[-1] = 0;
    ArgandRgba rgba;
    if (hex_rgba(hex, &rgba)) {
        if (hex_only && rgba.alpha != 255) return NULL;
        return sj_quote(hex);
    }
    /* space a b c [d] [alpha], with commas, a slash or parentheses as you like. The # that starts typing may be there. */
    if (*typed == '#') ++typed;
    char words[200];
    snprintf(words, sizeof words, "%s", typed);
    for (char *p = words; *p; ++p) if (*p == ',' || *p == '(' || *p == ')' || *p == '/') *p = ' ';
    char *save = NULL, *word = strtok_r(words, " ", &save);
    if (!word) return NULL;
    const int space = color_space_index(word);
    if (space < 0) return NULL;
    double values[6];
    int n = 0;
    for (word = strtok_r(NULL, " ", &save); word && n < 6; word = strtok_r(NULL, " ", &save)) {
        char *end;
        values[n] = strtod(word, &end);
        if (end == word || *end) return NULL;
        ++n;
    }
    const int need = color_channel_count(space);
    if (n != need && n != need + 1) return NULL;
    ArgandColor color = {.space = (ArgandColorSpace)space, .channel = {0, 0, 0, 0}, .alpha = n > need ? values[need] : 1.0};
    for (int k = 0; k < need; ++k) color.channel[k] = values[k];
    if (color.alpha < 0 || color.alpha > 1) return NULL;
    return color_write(color, hex_only ? -1 : space, -1);
}

void color_words(const char *json, char *out, size_t capacity)
{
    ArgandColor color;
    bool hex;
    out[0] = 0;
    if (!json || !color_read(json, &color, NULL, &hex)) return;
    if (hex) { if (json[0] == '"') sj_string(json, out, capacity); return; }
    size_t used = (size_t)snprintf(out, capacity, "%s", space_names[color.space]);
    for (int k = 0; k <= color_channel_count(color.space) && used < capacity; ++k) {
        const bool alpha = k == color_channel_count(color.space);
        char number[40];
        if (alpha && color.alpha >= 1.0) break;
        channel_text(alpha ? color.alpha : color.channel[k], alpha ? 1 : channels[color.space][k].high - channels[color.space][k].low, number, sizeof number);
        used += (size_t)snprintf(out + used, capacity - used, " %s", number);
    }
}

void color_label(const char *json, char *out, size_t capacity)
{
    ArgandColor color;
    bool hex;
    out[0] = 0;
    if (!color_read(json, &color, NULL, &hex)) { snprintf(out, capacity, "not a colour"); return; }
    if (hex) {
        if (json[0] == '"') sj_string(json, out, capacity);
        else snprintf(out, capacity, "%s", json);
        return;
    }
    size_t used = (size_t)snprintf(out, capacity, "%s", space_names[color.space]);
    for (int k = 0; k < color_channel_count(color.space) && used < capacity; ++k) {
        char number[40];
        channel_text(color.channel[k], channels[color.space][k].high - channels[color.space][k].low, number, sizeof number);
        used += (size_t)snprintf(out + used, capacity - used, " %s", number);
    }
    if (color.alpha < 1.0 && used < capacity) snprintf(out + used, capacity - used, " \xc2\xb7 %.0f%%", color.alpha * 100.0);
}
