/* What Tab does in a program of the kit, how what has the focus is marked, and how large a key's hint is for a finger: the
 * person's choice, from the command line,
 * the environment, or a file of theirs, in this order. */
#include "kit.h"
#include "kit_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ArgandKitKeyboard keyboard;

static const char *const mark_names[] = {"calm", "fill", "strong", "none"};

ArgandKitKeyboard argand_kit_keyboard(void) { return keyboard; }

static bool take_finger(const char *value)
{
    unsigned pixels = 0;
    char more;
    if (value[0] < '1' || value[0] > '9' || sscanf(value, "%3u%c", &pixels, &more) != 1 || pixels > 400) return false;
    keyboard.finger = pixels;
    return true;
}

bool argand_kit_keyboard_take(const char *name, const char *value)
{
    if (!name || !value) return false;
    if (!strcmp(name, "tab")) {
        if (strcmp(value, "on") && strcmp(value, "off")) return false;
        keyboard.tab_off = !strcmp(value, "off");
        return true;
    }
    if (!strcmp(name, "finger")) return take_finger(value);
    return !strcmp(name, "focus-mark") && argand_focus_mark_parse(value, &keyboard.mark) == ARGAND_RESULT_OK;
}

const char *argand_kit_keyboard_value(const char *name)
{
    static char finger[4];
    if (name && !strcmp(name, "finger")) {
        snprintf(finger, sizeof finger, "%u", (unsigned)(keyboard.finger ? keyboard.finger : ARGAND_FINGER_PIXELS) % 1000);
        return finger;
    }
    if (name && !strcmp(name, "tab")) return keyboard.tab_off ? "off" : "on";
    return name && !strcmp(name, "focus-mark") ? mark_names[keyboard.mark] : "";
}

/* Lines such as "tab = off". Blank ones and those that begin with # are passed over. */
static void read_line(const char *line, size_t bytes, const char *path, int number)
{
    char text[128], name[32], value[32], more[2];
    if (bytes >= sizeof text) bytes = sizeof text - 1;
    memcpy(text, line, bytes);
    text[bytes] = 0;
    const char *first = text + strspn(text, " \t\r");
    if (!*first || *first == '#') return;
    if (sscanf(first, "%31[a-z-] = %31[a-z0-9] %1s", name, value, more) == 2 && argand_kit_keyboard_take(name, value)) return;
    fprintf(stderr, "%s: line %d is not known; there are tab = on or off, focus-mark = calm, strong, fill or none, and finger = 1 to 400\n", path, number);
}

static bool own_file(char *path, size_t capacity) { return argand_kit_data_folder("keyboard", path, capacity); }

void argand_kit_keyboard_open(bool own)
{
    char path[1024];
    size_t bytes = 0;
    bool there = false;
    keyboard = (ArgandKitKeyboard){0};
    char *text = own && own_file(path, sizeof path) ? argand_kit_file_read(path, 4096, &bytes, &there) : NULL;
    int number = 1;
    for (const char *line = text; line && *line; ++number) {
        const size_t length = strcspn(line, "\n");
        read_line(line, length, path, number);
        line += length + (line[length] == '\n');
    }
    free(text);
    static const char *const set[][2] = {{"TAB", "tab"}, {"FOCUS_MARK", "focus-mark"}, {"FINGER", "finger"}};
    for (size_t i = 0; i < sizeof set / sizeof *set; ++i) {
        const char *value = argand_kit_setting(set[i][0]);
        if (value && !argand_kit_keyboard_take(set[i][1], value))
            fprintf(stderr, "ARGAND_%s is on or off for TAB, calm, strong, fill or none for FOCUS_MARK, and 1 to 400 for FINGER; %s is none of them\n", set[i][0], value);
    }
}

bool argand_kit_keyboard_keep(void)
{
    char path[1024], text[160];
    if (!own_file(path, sizeof path)) return false;
    const int bytes = snprintf(text, sizeof text, "# How the keyboard moves in Argand's programs, and a finger's pixels.\n"
                               "tab = %s\nfocus-mark = %s\nfinger = %s\n", argand_kit_keyboard_value("tab"),
                               argand_kit_keyboard_value("focus-mark"), argand_kit_keyboard_value("finger"));
    return bytes > 0 && (size_t)bytes < sizeof text && argand_kit_file_write(path, text, (size_t)bytes);
}

static const ArgandTree *inner;

void argand_kit_keyboard_begin(void) { inner = NULL; }
const ArgandTree *argand_kit_keyboard_inner(void) { return inner; }

void argand_kit_keyboard_tree(ArgandTree *tree, bool leaves)
{
    inner = tree;
    argand_kit_keyboard_dress(tree, leaves);
}

void argand_kit_keyboard_dress(ArgandTree *tree, bool leaves)
{
    ArgandFocusOptions options = argand_tree_focus_options(tree);
    /* The calm mark is in the colours of what is shown. The others are to be seen from afar, and keep the library's amber. */
    const ArgandRgba lead = keyboard.mark == ARGAND_FOCUS_MARK_AUTOMATIC ? argand_kit_now()->lead : (ArgandRgba){0};
    if (options.mark == keyboard.mark && options.leaves == leaves && !memcmp(&options.accent, &lead, sizeof lead)) return;
    options.accent = lead;
    options.mark = keyboard.mark;
    options.leaves = leaves;
    (void)argand_tree_set_focus_options(tree, &options);
}
