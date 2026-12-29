/* What an option is called on the desk, and what is said of it.
 *
 * The scene's vocabulary is written for programs: an option is dataLimit, a
 * time is counted in microseconds and its name ends in Us (but for the time a
 * notification lasts), and the help names the C function behind it. A person
 * reads "data limit", types seconds, and has no use for the function. The
 * names in the project's file and in the exported programs stay as they are. */
#include "studio.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Options whose own words say little when they stand alone. */
static const struct { const char *name, *label; } called[] = {
    {"focusable", "takes the keys"},
    {"hitTestable", "takes the pointer"},
    {"ownColors", "keeps its colours"},
    {"fontIndex", "which font of the file"},
    {"transparentBlanks", "blanks are clear"},
    {"spaceColumns", "width of a space"},
    {"autoX", "fit across"},
    {"autoY", "fit up"},
    {"equalUnits", "same scale both ways"},
    {"cellAspect", "height of a cell to its width"},
    {"objBase64", "the file itself"},
    {"ansiBase64", "the file itself"},
    {"base64", "the file itself"},
};

static bool in_us(const char *name)
{
    const size_t n = strlen(name);
    return n > 2 && !strcmp(name + n - 2, "Us");
}

/* One name in words; a time loses the Us that says how it is counted. */
static void words_of(const char *name, size_t length, char *out, size_t capacity)
{
    size_t used = 0;
    for (size_t i = 0; i < length && used + 2 < capacity; ++i) {
        const bool high = isupper((unsigned char)name[i]) != 0;
        /* A capital starts a word; several in a row are one. */
        if (high && i && !isupper((unsigned char)name[i - 1])) out[used++] = ' ';
        out[used++] = high ? (char)tolower((unsigned char)name[i]) : name[i];
    }
    out[used] = 0;
    if (used > 3 && !strcmp(out + used - 3, " ms")) snprintf(out + used - 2, capacity - used + 2, "(ms)");
}

void field_label(const Field *field, char *out, size_t capacity)
{
    if (field->label) { snprintf(out, capacity, "%s", field->label); return; }
    for (size_t i = 0; i < sizeof called / sizeof called[0]; ++i)
        if (!strcmp(called[i].name, field->name)) { snprintf(out, capacity, "%s", called[i].label); return; }
    words_of(field->name, strlen(field->name) - (in_us(field->name) ? 2 : 0), out, capacity);
}

void path_words(const char *path, char *out, size_t capacity)
{
    size_t used = 0;
    out[0] = 0;
    while (*path && used + 2 < capacity) {
        const size_t n = strcspn(path, ".");
        char name[64], word[80];
        snprintf(name, sizeof name, "%.*s", (int)n, path);
        /* A place in a list is counted from one, as the desk counts it. */
        if (name[0] >= '0' && name[0] <= '9') snprintf(word, sizeof word, "%d", atoi(name) + 1);
        else words_of(name, strlen(name) - (in_us(name) ? 2 : 0), word, sizeof word);
        used += (size_t)snprintf(out + used, capacity - used, "%s%s", used ? " " : "", word);
        path += n + (path[n] == '.');
    }
}

bool field_seconds(const Field *field)
{
    return field && !field->list && (field->kind == FIELD_NUMBER || field->kind == FIELD_INTEGER) &&
           (in_us(field->name) || !strcmp(field->name, "lasts"));
}

void seconds_text(double us, char *out, size_t capacity)
{
    /* To the microsecond: what is shown can be typed back. */
    char text[64];
    snprintf(text, sizeof text, "%.6f", us / 1e6);
    char *end = text + strlen(text);
    while (end > text && end[-1] == '0') *--end = 0;
    if (end > text && end[-1] == '.') *--end = 0;
    snprintf(out, capacity, "%s", text);
}

bool seconds_read(const char *text, double *us)
{
    char *end;
    const double value = strtod(text, &end);
    if (end == text || !isfinite(value)) return false;
    while (*end == ' ') ++end;
    const double scale = !*end || !strcmp(end, "s") ? 1e6 : !strcmp(end, "ms") ? 1e3 : !strcmp(end, "us") ? 1 : 0;
    *us = floor(value * scale + 0.5);
    return scale > 0;
}

/* Takes n bytes out of text at p, and the space before them. */
static void take_out(char *text, char *p, size_t n)
{
    if (p > text && p[-1] == ' ') { --p; ++n; }
    memmove(p, p + n, strlen(p + n) + 1);
}

/* A name a program would use: argand_ease, ArgandTextEffect. */
static bool in_program(const char *text) { return !strncmp(text, "argand_", 7) || (!strncmp(text, "Argand", 6) && isupper((unsigned char)text[6])); }

static size_t name_length(const char *text)
{
    size_t n = 0;
    while (isalnum((unsigned char)text[n]) || text[n] == '_') ++n;
    return n;
}

/* The names in a help as words, those of other options and what is left of a program's: "not with paintHook" as "not with
 * paint hook", "every ArgandTextEffect option" as "every text effect option". sRGB is a word of its own. */
static void names_in_words(char *help, size_t capacity)
{
    for (char *p = help; *p;) {
        const size_t n = name_length(p);
        if (!n) { ++p; continue; }
        const bool program = in_program(p);
        bool inner = false;
        for (size_t i = 1; i < n; ++i) inner = inner || isupper((unsigned char)p[i]);
        size_t next = n;
        if ((program || (inner && islower((unsigned char)p[0]) && strncmp(p, "sRGB", 4))) && n < 60) {
            char name[64], words[80];
            snprintf(name, sizeof name, "%.*s", (int)(n - (program ? p[0] == 'n' ? 3 : 2 : 0)), p + (program ? p[0] == 'n' ? 3 : 2 : 0));
            for (char *q = name; *q; ++q) if (*q == '_') *q = ' ';
            words_of(name, strlen(name) - (in_us(name) ? 2 : 0), words, sizeof words);
            const size_t wide = strlen(words);
            if (strlen(help) - n + wide < capacity) {
                memmove(p + wide, p + n, strlen(p + n) + 1);
                memcpy(p, words, wide);
                next = wide;
            }
        }
        p += next;
    }
}

void help_plain(char *help, size_t capacity, bool seconds)
{
    /* "ArgandWindowProjection: the field of view" starts with the name of what it describes. */
    const size_t first = in_program(help) ? name_length(help) : 0;
    if (first && help[first] == ':' && help[first + 1] == ' ' && help[first + 2]) {
        memmove(help, help + first + 2, strlen(help + first + 2) + 1);
        help[0] = (char)toupper((unsigned char)help[0]);
    }
    /* A note in parentheses that names a header or a function: cut short at the end of a long help, too. */
    for (char *open = strchr(help, '('); open; open = strchr(open, '(')) {
        const char *close = strchr(open, ')');
        const size_t n = close ? (size_t)(close - open) + 1 : strlen(open);
        char inside[240];
        snprintf(inside, sizeof inside, "%.*s", (int)n, open);
        const bool program = strstr(inside, "argand_") || strstr(inside, "(Argand") || strstr(inside, "<argand/");
        const bool counted = seconds && strstr(inside, "is a second");
        if (!program && !counted) { ++open; continue; }
        const size_t at = (size_t)(open - help);
        take_out(help, open, n);
        open = help + (at ? at - 1 : 0);
        if (!*open) break;
    }
    /* The type of the function a program would give, to the end of its sentence. */
    char *type = strstr(help, ": Argand");
    if (type) {
        const char *rest = strstr(type, ". ");
        if (!rest) rest = ".";
        memmove(type, rest, strlen(rest) + 1);
    }
    names_in_words(help, capacity);
    if (!seconds) return;
    for (char *p = strstr(help, "icroseconds"); p && p > help; p = strstr(p, "icroseconds")) {
        const bool starts = p[-1] == 'M';
        memmove(p - 1 + 7, p + 11, strlen(p + 11) + 1);
        memcpy(p - 1, starts ? "Seconds" : "seconds", 7);
    }
}
