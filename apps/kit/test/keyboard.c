/* The keyboard's settings: the person's file, over it the environment, over that the command line; every word there is,
 * and what is refused. The one argument is a directory of the test's own. */
#include "kit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char path[600];
static int wrong;

static void check(const char *what, bool right)
{
    printf("%s %s: tab %s, mark %s\n", right ? "ok  " : "FAIL", what, argand_kit_keyboard_value("tab"), argand_kit_keyboard_value("focus-mark"));
    wrong += !right;
}

static bool is(const char *tab, const char *mark)
{
    return !strcmp(argand_kit_keyboard_value("tab"), tab) && !strcmp(argand_kit_keyboard_value("focus-mark"), mark);
}

static void file(const char *text)
{
    if (!argand_kit_file_write(path, text, strlen(text))) exit(2);
    argand_kit_keyboard_open(true);
}

int main(int count, char **words)
{
    if (count != 2 || words[1][0] != '/') return 2;
    char data[512];
    snprintf(data, sizeof data, "%s/keyboard", words[1]);
    snprintf(path, sizeof path, "%s/argand/keyboard", data);
    setenv("HOME", data, 1);
    setenv("XDG_DATA_HOME", data, 1);
    unsetenv("ARGAND_TAB");
    unsetenv("ARGAND_FOCUS_MARK");
    remove(path);

    argand_kit_keyboard_open(true);
    check("without a word of the person's, Tab goes from thing to thing", is("on", "calm") && !argand_kit_keyboard().tab_off);
    file("# mine\n\n  tab = off\r\nfocus-mark=edge");
    check("the file is read", is("off", "strong") && argand_kit_keyboard().tab_off && argand_kit_keyboard().mark == ARGAND_FOCUS_MARK_EDGE);
    file("tab = off\nfocus-mark = strong\n");
    check("strong is the word for it", is("off", "strong"));
    argand_kit_keyboard_open(false);
    check("a run for a script does not read it", is("on", "calm"));
    setenv("ARGAND_TAB", "on", 1);
    argand_kit_keyboard_open(true);
    check("the environment counts for more, each for itself", is("on", "strong"));
    check("and the command line for more than that", argand_kit_keyboard_take("tab", "off") && is("off", "strong"));
    setenv("ARGAND_TAB", "sideways", 1);
    setenv("ARGAND_FOCUS_MARK", "sparkles", 1);
    argand_kit_keyboard_open(true);
    check("an unknown word there changes nothing", is("off", "strong"));
    unsetenv("ARGAND_TAB");
    unsetenv("ARGAND_FOCUS_MARK");
    file("tab = maybe\ntab = off off\nTab = off\nmark = edge\nfocus-mark = fill\nfocus-mark =\n");
    check("nor in the file, and the lines beside it hold", is("on", "fill"));

    static const char *const marks[] = {"calm", "fill", "strong", "none"};
    for (int i = 0; i < 8; ++i) {
        const char *tab = i & 1 ? "off" : "on", *mark = marks[i / 2];
        bool right = argand_kit_keyboard_take("tab", tab) && argand_kit_keyboard_take("focus-mark", mark) && argand_kit_keyboard_keep();
        argand_kit_keyboard_take("tab", i & 1 ? "on" : "off");
        argand_kit_keyboard_take("focus-mark", marks[(i / 2 + 1) % 4]);
        argand_kit_keyboard_open(true);
        check("what is kept is there in the next run", right && is(tab, mark));
    }
    unsetenv("ARGAND_FINGER");
    check("a finger is 44 pixels until one says otherwise", !strcmp(argand_kit_keyboard_value("finger"), "44"));
    static const char *const fingers[] = {"1", "44", "60", "400"};
    for (int i = 0; i < 4; ++i) {
        bool right = argand_kit_keyboard_take("finger", fingers[i]) && argand_kit_keyboard_keep() && argand_kit_keyboard_take("finger", fingers[(i + 1) % 4]);
        argand_kit_keyboard_open(true);
        check("so many pixels are kept", right && !strcmp(argand_kit_keyboard_value("finger"), fingers[i]) && is("off", "none"));
    }
    setenv("ARGAND_FINGER", "72", 1);
    argand_kit_keyboard_open(true);
    check("the environment says it too", argand_kit_keyboard().finger == 72);
    static const char *const no_fingers[] = {"0", "401", "off", "4a", "044", "-1", "", "4000"};
    for (int i = 0; i < 8; ++i) {
        setenv("ARGAND_FINGER", no_fingers[i], 1);
        argand_kit_keyboard_open(true);
        check("what is no finger is refused", !argand_kit_keyboard_take("finger", no_fingers[i]) && argand_kit_keyboard().finger == 400);
    }
    unsetenv("ARGAND_FINGER");
    file("tab = off\nfocus-mark = none\nfinger = 50\nfinger = 0\nfinger = 5 0\n");
    check("and in the file the line beside it holds", argand_kit_keyboard().finger == 50 && is("off", "none"));
    file("tab = off\nfocus-mark = none\n");
    struct stat info;
    check("in a file for this person alone", !stat(path, &info) && (info.st_mode & 0777) == 0600);
    check("what there is not is refused", !argand_kit_keyboard_take("tab", "ON") && !argand_kit_keyboard_take("tab", "") &&
          !argand_kit_keyboard_take("focus-mark", "on") && !argand_kit_keyboard_take("colour", "on") && !argand_kit_keyboard_take(NULL, "on") &&
          !argand_kit_keyboard_take("tab", NULL) && !*argand_kit_keyboard_value("colour") && !*argand_kit_keyboard_value(NULL) && is("off", "none"));
    unsetenv("XDG_DATA_HOME");
    unsetenv("HOME");
    argand_kit_keyboard_open(true);
    check("without a home there is no file, and nothing to keep it in", is("on", "calm") && !argand_kit_keyboard_keep());

    /* Changed while a tree is shown: the tree follows at the next frame, and its own colour stays. */
    ArgandTree *tree = NULL;
    if (argand_tree_create(NULL, &tree)) return 2;
    (void)argand_tree_set_focus_options(tree, &(ArgandFocusOptions){.color = {9, 8, 7, 255}});
    argand_kit_keyboard_take("focus-mark", "fill");
    argand_kit_keyboard_tree(tree, true);
    ArgandFocusOptions options = argand_tree_focus_options(tree);
    bool follows = options.mark == ARGAND_FOCUS_MARK_FILL && options.leaves && options.color.red == 9;
    /* Calm is in the colours of what is shown, and goes with them; strong keeps the library's own. */
    follows &= !options.accent.alpha && argand_kit_keyboard_take("focus-mark", "automatic");
    for (int story = 0; story < ARGAND_KIT_STORY_COUNT; ++story) {
        argand_kit_story_set(story, 0);
        argand_kit_story_tick(2000000);
        argand_kit_keyboard_tree(tree, true);
        const ArgandRgba accent = argand_tree_focus_options(tree).accent;
        follows &= accent.alpha == 255 && argand_kit_contrast(accent, argand_kit_now()->ink) >= 4.5 && !memcmp(&accent, &argand_kit_now()->lead, sizeof accent);
    }
    argand_kit_keyboard_take("focus-mark", "strong");
    argand_kit_keyboard_tree(tree, true);
    follows &= argand_tree_focus_options(tree).mark == ARGAND_FOCUS_MARK_EDGE && !argand_tree_focus_options(tree).accent.alpha;
    argand_kit_keyboard_take("focus-mark", "none");
    argand_kit_keyboard_tree(tree, false);
    options = argand_tree_focus_options(tree);
    follows &= options.mark == ARGAND_FOCUS_MARK_NONE && !options.leaves && options.color.red == 9;
    argand_tree_destroy(tree);
    check("a tree that is shown follows a change", follows);
    return wrong != 0;
}
