/* Where a program keeps a person's files: under the SDK's name, except that a folder made under its earlier name stays
 * in use. The one argument is a directory of the test's own. */
#include "ak.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char root[512], got[1024], wanted[1024];

static void make(const char *path)
{
    snprintf(wanted, sizeof wanted, "%s/%s", root, path);
    for (char *p = wanted + strlen(root) + 1; (p = strchr(p, '/')); ++p) { *p = 0; mkdir(wanted, 0700); *p = '/'; }
    mkdir(wanted, 0700);
}

static int check(const char *what, const char *path)
{
    snprintf(wanted, sizeof wanted, "%s/%s", root, path ? path : "");
    const bool found = ak_data_folder("studio/screens", got, sizeof got), right = path ? found && !strcmp(got, wanted) : !found;
    printf("%s %s: %s\n", right ? "ok  " : "FAIL", what, found ? got : "none");
    return !right;
}

int main(int count, char **words)
{
    if (count != 2 || words[1][0] != '/') return 2;
    snprintf(root, sizeof root, "%s/files-%ld", words[1], (long)rand());
    char command[600];
    snprintf(command, sizeof command, "rm -rf '%s'", root);
    if (system(command)) return 2;
    mkdir(root, 0700);
    int wrong = 0;
    char data[600];
    snprintf(data, sizeof data, "%s/data", root);
    setenv("HOME", root, 1);
    unsetenv("XDG_DATA_HOME");
    wrong += check("a first run keeps files under the SDK's name", ".local/share/argand/studio/screens");
    make(".local/share/nocturne/studio/screens");  /* earlier */
    wrong += check("a folder made under the earlier name stays in use", ".local/share/nocturne/studio/screens");  /* earlier */
    make(".local/share/argand/studio/screens");
    wrong += check("with both, the one under the name now", ".local/share/argand/studio/screens");
    setenv("XDG_DATA_HOME", data, 1);
    wrong += check("XDG_DATA_HOME says where", "data/argand/studio/screens");
    setenv("XDG_DATA_HOME", "not/absolute", 1);
    wrong += check("but only as a whole path", ".local/share/argand/studio/screens");
    unsetenv("ARGAND_LOG");
    unsetenv("NOCTURNE_LOG");  /* earlier */
    const bool none = !ak_setting("LOG") && !ak_setting("") && !ak_setting(NULL);
    setenv("NOCTURNE_LOG", "earlier", 1);  /* earlier */
    const bool earlier = ak_setting("LOG") && !strcmp(ak_setting("LOG"), "earlier");
    setenv("ARGAND_LOG", "", 1);
    const bool empty = ak_setting("LOG") && !strcmp(ak_setting("LOG"), "earlier");
    setenv("ARGAND_LOG", "now", 1);
    const bool now = ak_setting("LOG") && !strcmp(ak_setting("LOG"), "now");
    printf("%s a setting: none %d, under the earlier name %d, an empty one is none %d, the name now comes first %d\n",
           none && earlier && empty && now ? "ok  " : "FAIL", none, earlier, empty, now);
    wrong += !(none && earlier && empty && now);
    unsetenv("HOME");
    wrong += check("nowhere without a home", NULL);
    setenv("HOME", root, 1);
    char little[8];
    const bool refused = !ak_data_folder("studio/screens", little, sizeof little) && !ak_data_folder("", got, sizeof got) &&
                         !ak_data_folder(NULL, got, sizeof got) && !ak_data_folder("studio", NULL, 0);
    printf("%s a path that does not fit, and no name, are refused\n", refused ? "ok  " : "FAIL");
    /* A file is written whole, in folders made for it, for this person alone; and read whole or not at all. */
    snprintf(wanted, sizeof wanted, "%s/one/two/looks.json", root);
    size_t bytes = 9;
    bool there = true;
    bool kept = !ak_file_read(wanted, 64, &bytes, &there) && !there && !bytes;
    kept &= ak_file_write(wanted, "first words", 11) && ak_file_write(wanted, "other\0ones", 10);
    struct stat info;
    kept &= !stat(wanted, &info) && (info.st_mode & 0777) == 0600 && info.st_size == 10;
    char *text = ak_file_read(wanted, 10, &bytes, &there);
    kept &= text && there && bytes == 10 && !memcmp(text, "other\0ones", 11);
    free(text);
    kept &= !ak_file_read(wanted, 9, &bytes, &there) && there;
    snprintf(wanted, sizeof wanted, "%s/one/two", root);
    kept &= !ak_file_read(wanted, 64, &bytes, &there) && there && !ak_file_write(wanted, "x", 1);
    snprintf(wanted, sizeof wanted, "%s/one/two/looks.json/under", root);
    kept &= !ak_file_write(wanted, "x", 1);
    snprintf(wanted, sizeof wanted, "%s/one/two/*.saving-*", root);
    char left[1100];
    snprintf(left, sizeof left, "ls %s 2>/dev/null | grep -q .", wanted);
    kept &= system(left) != 0;
    printf("%s a file written whole and read whole, and what cannot be is refused\n", kept ? "ok  " : "FAIL");
    return system(command) || wrong || !refused || !kept;
}
