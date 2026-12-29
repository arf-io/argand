/* The library: every screen saved, with its history.
 *
 * Screens are saved as <library>/<name>.argand.json, listed in
 * <library>/index.json. In a terminal the library is a Git repository: the
 * Argand Stage initialises it on the first save and commits every save, running
 * the git program directly (no shell), always with -C <library> and only
 * once <library>/.git exists, so it never commits into a repository the
 * library happens to sit inside. It never adds a remote and never pushes by
 * itself; Push is offered when the person has added one. Without git the
 * files are still saved, and the status line says there is no history.
 *
 * A screen's file follows its name: the next save after a rename moves the
 * file, as a commit of its own with nothing else in it, so that its history
 * goes back through the old name. It never takes another screen's file.
 *
 * In a page there is no Git: the library is /library in the page's files,
 * which the page keeps in the browser's storage.
 *
 * Whether the public Gallery may show a screen is asked in the Save sheet
 * (save.c) and kept in the screen. With a yes, Share writes a submission
 * under <library>/shared/<name>/ (terminal) or opens a new-issue page to
 * attach the downloaded files to (page). Nothing is sent by Argand Stage. */
#include "studio.h"

#ifndef ARGAND_KIT_WEB_PAGE
#include <dirent.h>
#endif
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifndef ARGAND_KIT_WEB_PAGE
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

static char library[600];

void library_set(const char *directory)
{
    if (directory && directory[0]) { snprintf(library, sizeof library, "%s", directory); return; }
#ifdef ARGAND_KIT_WEB_PAGE
    snprintf(library, sizeof library, "/library");
#else
    const char *env = argand_kit_setting("STUDIO_LIBRARY");
    if (env) snprintf(library, sizeof library, "%s", env);
    else if (!argand_kit_data_folder("studio/screens", library, sizeof library)) snprintf(library, sizeof library, "./.local/share/argand/studio/screens");
#endif
}

const char *library_path(void)
{
    if (!library[0]) library_set(NULL);
    return library;
}

bool library_holds(const char *path)
{
#ifdef ARGAND_KIT_WEB_PAGE
    /* The page's files have no links: a path is in the library when it starts with it and has no . or .. part. */
    const char *where = library_path();
    const size_t n = strlen(where);
    if (strncmp(path, where, n) || path[n] != '/') return false;
    for (const char *p = path + n; *p; ++p)
        if (p[0] == '/' && p[1] == '.' && (p[2] == '/' || !p[2] || (p[2] == '.' && (p[3] == '/' || !p[3])))) return false;
    return true;
#else
    char where[PATH_MAX], file[PATH_MAX];
    if (!realpath(library_path(), where) || !realpath(path, file)) return false;
    const size_t n = strlen(where);
    return !strncmp(file, where, n) && file[n] == '/';
#endif
}

static bool make_directories(const char *path)
{
    char partial[700];
    snprintf(partial, sizeof partial, "%s", path);
    for (char *p = partial + 1; *p; ++p)
        if (*p == '/') {
            *p = 0;
            if (mkdir(partial, 0777) && errno != EEXIST) return false;
            *p = '/';
        }
    return !mkdir(partial, 0777) || errno == EEXIST;
}

#ifndef ARGAND_KIT_WEB_PAGE
static bool exists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}
#endif

/* Write a file whole: beside it first, then renamed over it, so a reader
 * (or a crash) never sees half of it. The page's files have no rename, and
 * are written whole anyway. */
static bool write_whole(const char *path, const char *text)
{
#ifdef ARGAND_KIT_WEB_PAGE
    FILE *file = fopen(path, "w");
    if (!file) return false;
    const bool ok = fputs(text, file) >= 0;
    return fclose(file) == 0 && ok;
#else
    char temporary[760];
    snprintf(temporary, sizeof temporary, "%s.saving", path);
    FILE *file = fopen(temporary, "w");
    if (!file) return false;
    bool ok = fputs(text, file) >= 0;
    ok = fflush(file) == 0 && ok;
    ok = fsync(fileno(file)) == 0 && ok;
    ok = fclose(file) == 0 && ok;
    if (ok) ok = rename(temporary, path) == 0;
    if (!ok) remove(temporary);
    return ok;
#endif
}

static char *read_whole(const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file) return NULL;
    SjBuffer text = {0};
    char chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, file)) > 0) sj_put(&text, chunk, n);
    fclose(file);
    return sj_take(&text);
}

static void slug_of(const char *name, char *out, size_t capacity)
{
    size_t n = 0;
    for (const char *p = name; *p && n + 1 < capacity; ++p) {
        const char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[n++] = c;
        else if (c >= 'A' && c <= 'Z') out[n++] = (char)(c - 'A' + 'a');
        else if (n && out[n - 1] != '-') out[n++] = '-';
    }
    while (n && out[n - 1] == '-') --n;
    if (!n) snprintf(out, capacity, "screen");
    else out[n] = 0;
}

static void now_text(char *out, size_t capacity, const char *format)
{
    const time_t t = time(NULL);
    const struct tm *local = localtime(&t);
    if (!local || !strftime(out, capacity, format, local)) snprintf(out, capacity, "?");
}

/* ---- git ------------------------------------------------------------- */

#ifndef ARGAND_KIT_WEB_PAGE
/* Run git with these arguments in the library. The exit status, or -1 when
 * git could not be started; what it printed goes to out. */
static int git(char *out, size_t capacity, const char *const *args)
{
    const char *argv[32];
    int n = 0;
    argv[n++] = "git";
    argv[n++] = "-C";
    argv[n++] = library_path();
    for (int i = 0; args[i] && n < 31; ++i) argv[n++] = args[i];
    argv[n] = NULL;
    int pipe_fds[2];
    if (out && capacity) out[0] = 0;
    if (pipe(pipe_fds)) return -1;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], 1);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], 2);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    pid_t pid;
    const int spawned = posix_spawnp(&pid, "git", &actions, NULL, (char *const *)argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipe_fds[1]);
    size_t used = 0;
    char chunk[1024];
    ssize_t got;
    while ((got = read(pipe_fds[0], chunk, sizeof chunk)) > 0)
        if (out && used + 1 < capacity) {
            const size_t take = (size_t)got < capacity - 1 - used ? (size_t)got : capacity - 1 - used;
            memcpy(out + used, chunk, take);
            used += take;
            out[used] = 0;
        }
    close(pipe_fds[0]);
    if (spawned) return -1;
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (!WIFEXITED(status)) return -1;
    return WEXITSTATUS(status) == 127 ? -1 : WEXITSTATUS(status);
}

static bool repository(void)
{
    char path[700];
    snprintf(path, sizeof path, "%s/.git", library_path());
    return exists(path);
}

/* Commit the named files. The person's own name and address from their Git
 * configuration; a fallback when they have none. Not signed: a library
 * commit happens on every save. */
static int commit(const char *message, const char *const *files, char *out, size_t capacity)
{
    char name[200] = "";
    const char *ask_name[] = {"config", "user.name", NULL};
    git(name, sizeof name, ask_name);
    const char *add[16] = {"add", "--"};
    int n = 2;
    for (int i = 0; files[i] && n < 15; ++i) add[n++] = files[i];
    add[n] = NULL;
    int status = git(out, capacity, add);
    if (status) return status;
    const char *with_name[] = {"-c", "commit.gpgsign=false", "commit", "-q", "-m", message, NULL};
    const char *without_name[] = {"-c", "commit.gpgsign=false", "-c", "user.name=Argand Stage", "-c", "user.email=studio@localhost",
                                  "commit", "-q", "-m", message, NULL};
    status = git(out, capacity, name[0] ? with_name : without_name);
    /* Nothing changed since the last save: not a failure. */
    if (status == 1 && (strstr(out, "nothing to commit") || strstr(out, "nothing added"))) return 0;
    return status;
}
#endif

/* ---- the index ------------------------------------------------------- */

/* The name a library file holds, or "". */
static void name_in(const char *path, char *name, size_t capacity)
{
    char *text = read_whole(path), *held = text ? sj_get(text, "name") : NULL;
    if (!held || !sj_string(held, name, capacity)) name[0] = 0;
    free(held);
    free(text);
}

static void entry_word(const char *entry, const char *member, char *out, size_t capacity)
{
    char *text = sj_get(entry, member);
    if (!text || !sj_string(text, out, capacity)) out[0] = 0;
    free(text);
}

static bool list_add(LibraryEntry **entries, int *count, const LibraryEntry *entry)
{
    if (*count % 64 == 0) {
        LibraryEntry *more = realloc(*entries, (size_t)(*count + 64) * sizeof *more);
        if (!more) return false;
        *entries = more;
    }
    (*entries)[(*count)++] = *entry;
    return true;
}

static int newest_first(const void *a, const void *b)
{
    const LibraryEntry *x = a, *y = b;
    const int by_time = strcmp(y->saved, x->saved);
    return by_time ? by_time : strcmp(x->file, y->file);
}

/* The design files of the folder that the list does not have go after it, so that a list which was lost or damaged hides
 * no screen. A page cannot read a folder. */
static void list_found(LibraryEntry **entries, int *count)
{
#ifdef ARGAND_KIT_WEB_PAGE
    (void)entries; (void)count; (void)newest_first;
#else
    static const char *const endings[] = {".argand.json"};
    DIR *folder = opendir(library_path());
    if (!folder) return;
    const int listed = *count;
    for (const struct dirent *found; (found = readdir(folder));) {
        LibraryEntry entry = {0};
        const size_t n = strlen(found->d_name);
        size_t name = 0;
        for (size_t i = 0; i < sizeof endings / sizeof endings[0] && !name; ++i) if (n > strlen(endings[i]) && !strcmp(found->d_name + n - strlen(endings[i]), endings[i])) name = n - strlen(endings[i]);
        if (found->d_name[0] == '.' || !name || n >= sizeof entry.file) continue;
        bool known = false;
        for (int i = 0; i < listed && !known; ++i) known = !strcmp((*entries)[i].file, found->d_name);
        if (known) continue;
        char path[800];
        struct stat held;
        snprintf(entry.file, sizeof entry.file, "%s", found->d_name);
        snprintf(path, sizeof path, "%s/%s", library_path(), entry.file);
        if (stat(path, &held) || !S_ISREG(held.st_mode)) continue;
        name_in(path, entry.name, sizeof entry.name);
        if (!entry.name[0]) snprintf(entry.name, sizeof entry.name, "%.*s", (int)name, entry.file);
        const struct tm *local = localtime(&held.st_mtime);
        if (!local || !strftime(entry.saved, sizeof entry.saved, "%Y-%m-%d %H:%M", local)) entry.saved[0] = 0;
        if (!list_add(entries, count, &entry)) break;
    }
    closedir(folder);
    if (*count > listed) qsort(*entries + listed, (size_t)(*count - listed), sizeof **entries, newest_first);
#endif
}

/* Whether index.json names `file`. */
static bool index_holds(const char *file)
{
    char path[700];
    snprintf(path, sizeof path, "%s/index.json", library_path());
    char *index = read_whole(path);
    bool held = false;
    for (int i = 0; index && !held; ++i) {
        char at[16], named[sizeof ((LibraryEntry *)0)->file];
        snprintf(at, sizeof at, "%d", i);
        char *text = sj_get(index, at);
        if (!text) break;
        entry_word(text, "file", named, sizeof named);
        free(text);
        held = !strcmp(named, file);
    }
    free(index);
    return held;
}

LibraryEntry *library_list(int *count)
{
    LibraryEntry *entries = NULL;
    char path[700];
    snprintf(path, sizeof path, "%s/index.json", library_path());
    char *index = read_whole(path);
    *count = 0;
    for (int i = 0; index; ++i) {
        char at[16];
        snprintf(at, sizeof at, "%d", i);
        char *text = sj_get(index, at);
        if (!text) break;
        LibraryEntry entry = {0};
        entry_word(text, "file", entry.file, sizeof entry.file);
        entry_word(text, "name", entry.name, sizeof entry.name);
        entry_word(text, "saved", entry.saved, sizeof entry.saved);
        free(text);
        if (entry.file[0] && !strchr(entry.file, '/') && !list_add(&entries, count, &entry)) break;
    }
    free(index);
    list_found(&entries, count);
    return entries;
}

void library_detail(LibraryEntry *entry)
{
    if (entry->known) return;
    entry->known = true;
    char path[800];
    struct stat held;
    snprintf(path, sizeof path, "%s/%s", library_path(), entry->file);
    if (stat(path, &held)) { entry->gone = true; snprintf(entry->message, sizeof entry->message, "%s is not in the folder any more", entry->file); return; }
#ifndef ARGAND_KIT_WEB_PAGE
    /* The last commit that touched it: its date and message. */
    char line[300];
    const char *log[] = {"log", "-1", "--format=%cd %s", "--date=format:%Y-%m-%d %H:%M", "--", entry->file, NULL};
    if (repository() && !git(line, sizeof line, log) && line[0]) {
        line[strcspn(line, "\n")] = 0;
        snprintf(entry->saved, sizeof entry->saved, "%.16s", line);
        snprintf(entry->message, sizeof entry->message, "%s", strlen(line) > 17 ? line + 17 : "");
    }
#endif
}

static void index_entry(SjBuffer *out, const char *file, const char *name, const char *saved)
{
    sj_puts(out, out->count > 2 ? ",\n {\"file\":" : " {\"file\":");
    sj_put_string(out, file);
    sj_puts(out, ",\"name\":");
    sj_put_string(out, name);
    sj_puts(out, ",\"saved\":");
    sj_put_string(out, saved);
    sj_puts(out, "}");
}

/* index.json: [{"file", "name", "saved"}], newest first: this file, when it has a name, then every other screen there is.
 * The entry of the file it was before a rename goes. */
static void index_update(const char *file, const char *before, const char *name, const char *saved)
{
    char path[700];
    snprintf(path, sizeof path, "%s/index.json", library_path());
#ifdef ARGAND_KIT_WEB_PAGE
    /* A list that cannot be read is kept beside the new one: what it named cannot be found again without it. */
    char *index = read_whole(path);
    if (index && !sj_valid(index)) {
        char aside[720];
        snprintf(aside, sizeof aside, "%s/index-unreadable.json", library_path());
        (void)rename(path, aside);
    }
    free(index);
#endif
    int count = 0;
    LibraryEntry *entries = library_list(&count);
    SjBuffer out = {0};
    sj_puts(&out, "[\n");
    if (name) index_entry(&out, file, name, saved);
    for (int i = 0; i < count; ++i)
        if (strcmp(entries[i].file, file) && strcmp(entries[i].file, before)) index_entry(&out, entries[i].file, entries[i].name, entries[i].saved);
    sj_puts(&out, "\n]\n");
    free(entries);
    char *text = sj_take(&out);
    if (text) write_whole(path, text);
    free(text);
}

int library_history(const char *file, LibraryVersion *versions, int capacity)
{
#ifdef ARGAND_KIT_WEB_PAGE
    (void)file; (void)versions; (void)capacity;
    return -1;
#else
    if (!repository()) return 0;
    static char text[131072];
    /* --follow goes back through the names the file had. Under each commit comes what it did to the file: M, A, or
     * R with the name before and the one after. */
    const char *log[] = {"log", "--follow", "--name-status", "-200", "--format=:%h|%cd|%s", "--date=format:%Y-%m-%d %H:%M", "--", file, NULL};
    if (git(text, sizeof text, log)) return 0;
    int n = 0;
    bool made = false;
    for (char *line = strtok(text, "\n"); line && !made; line = strtok(NULL, "\n")) {
        if (line[0] == ':') {
            char *a = strchr(line, '|'), *b = a ? strchr(a + 1, '|') : NULL;
            if (!a || !b) continue;
            if (n == capacity) break;
            *a = *b = 0;
            LibraryVersion *version = &versions[n++];
            snprintf(version->hash, sizeof version->hash, "%s", line + 1);
            snprintf(version->date, sizeof version->date, "%s", a + 1);
            snprintf(version->message, sizeof version->message, "%s", b + 1);
            version->file[0] = 0;
        } else if (n && strchr(line, '\t')) {
            /* The last name on the line is the one the file has in that commit. */
            snprintf(versions[n - 1].file, sizeof versions[n - 1].file, "%s", strrchr(line, '\t') + 1);
            /* The commit that made it ends its history. Git would go on into the screen it was copied from. */
            made = line[0] == 'A' || line[0] == 'C';
        }
    }
    return n;
#endif
}

bool library_has_remote(void)
{
#ifdef ARGAND_KIT_WEB_PAGE
    return false;
#else
    if (!repository()) return false;
    char out[200];
    const char *remote[] = {"remote", NULL};
    return !git(out, sizeof out, remote) && out[0];
#endif
}

/* ---- saving and opening ---------------------------------------------- */

bool library_has(const Studio *studio, const char *name)
{
    char slug[64], file[100], path[800];
    slug_of(name, slug, sizeof slug);
    snprintf(file, sizeof file, "%s.argand.json", slug);
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    struct stat taken;
    return strcmp(file, studio->library_file) && stat(path, &taken) == 0;
}

/* Move the screen's file to the one its new name takes, and commit that alone: the content is as it was, so that Git
 * sees a file renamed and the history follows. False when the file could not be moved. */
static bool library_move(const char *from, const char *to, const char *old_name, const char *name)
{
    char before[800], after[800], saved[32];
    snprintf(before, sizeof before, "%s/%s", library_path(), from);
    snprintf(after, sizeof after, "%s/%s", library_path(), to);
    struct stat held;
    if (stat(before, &held)) return true;        /* gone from the folder: the save writes the new one */
    if (rename(before, after)) return false;
    now_text(saved, sizeof saved, "%Y-%m-%d %H:%M");
    index_update(to, from, name, saved);
#ifdef ARGAND_KIT_WEB_PAGE
    (void)old_name;
#else
    if (repository()) {
        char out[1024], message[200];
        const char *forget[] = {"rm", "-q", "--cached", "--ignore-unmatch", "--", from, NULL};
        const char *files[] = {to, "index.json", NULL};
        snprintf(message, sizeof message, "Rename %s to %s", old_name, name);
        if (!git(out, sizeof out, forget)) commit(message, files, out, sizeof out);      /* the save's own commit tells of a Git that fails */
    }
#endif
    return true;
}

bool library_save(Studio *studio)
{
    char slug[64], old_slug[64], file[100], path[800], saved[32];
    slug_of(studio->project.name, slug, sizeof slug);
    slug_of(studio->library_name, old_slug, sizeof old_slug);
    /* Its own file, while its name is the one it was saved under (a number its name does not have included). */
    const bool own = studio->library_file[0] && !strcmp(slug, old_slug);
    if (own) snprintf(file, sizeof file, "%s", studio->library_file);
    else snprintf(file, sizeof file, "%s.argand.json", slug);
    if (!make_directories(library_path())) {
        studio_saved(studio, false);
        studio_status(studio, true, "Could not create the library at %s", library_path());
        return false;
    }
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    /* A file of that name that is not this screen's own is another screen: this one goes beside it, numbered. */
    struct stat taken;
    for (int number = 2; !own && strcmp(file, studio->library_file) && stat(path, &taken) == 0 && number < 10000; ++number) {
        snprintf(file, sizeof file, "%s-%d.argand.json", slug, number);
        snprintf(path, sizeof path, "%s/%s", library_path(), file);
    }
    char old_name[sizeof studio->library_name];
    snprintf(old_name, sizeof old_name, "%s", studio->library_name);
    const bool moves = studio->library_file[0] && strcmp(file, studio->library_file);
    if (moves) {
        if (!library_move(studio->library_file, file, old_name, studio->project.name)) {
            studio_saved(studio, false);
            studio_status(studio, true, "Could not rename %s to %s", studio->library_file, file);
            return false;
        }
        snprintf(studio->library_file, sizeof studio->library_file, "%s", file);
        snprintf(studio->library_name, sizeof studio->library_name, "%s", studio->project.name);
    }
    char *text = project_save(&studio->project);
    char *pretty = text ? sj_pretty(text, 1) : NULL;
    /* A save that changes nothing changes nothing in the library: neither the file nor the time the index gives it,
     * so it makes no commit, whatever the clock says. */
    char *before = moves || !pretty ? NULL : read_whole(path);
    const bool same = before && !strcmp(before, pretty) && index_holds(file);
    free(before);
    const bool ok = pretty && (same || write_whole(path, pretty));
    free(text);
    free(pretty);
    if (!ok) { studio_saved(studio, false); studio_status(studio, true, "Could not write %s", path); return false; }
    if (!same) {
        now_text(saved, sizeof saved, "%Y-%m-%d %H:%M");
        index_update(file, file, studio->project.name, saved);
    }
    snprintf(studio->library_file, sizeof studio->library_file, "%s", file);
    snprintf(studio->library_name, sizeof studio->library_name, "%s", studio->project.name);
    studio_saved(studio, true);
#ifdef ARGAND_KIT_WEB_PAGE
    if (moves) studio_status(studio, false, "Saved %s in this browser. It was called %s.", studio->project.name, old_name);
    else studio_status(studio, false, "Saved %s to the library in this browser. A copy to download is at the bottom right.", studio->project.name);
#else
    char out[2048], message[200];
    const bool first = !repository();
    if (first) {
        const char *init[] = {"init", "-q", NULL};
        const int status = git(out, sizeof out, init);
        if (status < 0) {
            studio_status(studio, true, "Git is not installed, so the library keeps no history. Saved %s", path);
            return true;
        }
        if (status) { studio_status(studio, true, "Saved %s; git init failed: %.120s", path, out); return true; }
    }
    snprintf(message, sizeof message, "%s %s", studio->library_message[0] ? studio->library_message : "Save", studio->project.name);
    studio->library_message[0] = 0;
    const char *files[] = {file, "index.json", NULL};
    const int status = commit(message, files, out, sizeof out);
    if (status < 0) studio_status(studio, true, "Git is not installed, so the library keeps no history. Saved %s", path);
    else if (status) studio_status(studio, true, "Saved %s; the commit failed: %.120s", path, out);
    else if (moves) studio_status(studio, false, "Saved %s. It was called %s, and its history goes on.", studio->project.name, old_name);
    else studio_status(studio, false, "Saved %s to the library%s (%s).", studio->project.name, first ? ", a new Git repository" : "", library_path());
#endif
    return true;
}

bool library_delete(Studio *studio, const char *file)
{
    char path[800], name[64];
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    name_in(path, name, sizeof name);
    if (!name[0]) snprintf(name, sizeof name, "%.*s", (int)strcspn(file, "."), file);
    struct stat held;
    if (!stat(path, &held) && remove(path)) {
        studio_status(studio, true, "Could not delete %s: %s", file, strerror(errno));
        return false;
    }
    index_update(file, file, NULL, NULL);
    /* The screen on the stage stays there, and has no file now: leaving it asks first. */
    const bool open = !studio->file_given && !strcmp(file, studio->library_file);
    if (open) {
        studio->library_file[0] = studio->library_name[0] = 0;
        studio_save_forget(studio);
        studio->unsaved = studio->edited = true;
    }
    const char *stays = open ? " It is still open here, not saved." : "";
#ifdef ARGAND_KIT_WEB_PAGE
    studio_status(studio, false, "Deleted %s from this browser.%s", name, stays);
#else
    char out[1024], message[200];
    bool kept = false;
    if (repository()) {
        const char *gone[] = {"rm", "-q", "--cached", "--ignore-unmatch", "--", file, NULL};
        const char *files[] = {"index.json", NULL};
        snprintf(message, sizeof message, "Delete %s", name);
        kept = !git(out, sizeof out, gone) && !commit(message, files, out, sizeof out);
    }
    studio_status(studio, false, kept ? "Deleted %s. The library's Git history still has it.%s" : "Deleted %s.%s", name, stays);
#endif
    return true;
}

bool library_open(Studio *studio, const char *file)
{
    char path[800];
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    if (!studio_open(studio, path)) return false;
    snprintf(studio->library_file, sizeof studio->library_file, "%s", file);
    snprintf(studio->library_name, sizeof studio->library_name, "%s", studio->project.name);
    studio->file_given = false;
    studio_opened(studio);
    studio_status(studio, false, "Opened %s from the library.", studio->project.name);
    return true;
}

bool library_bring(Studio *studio, const char *file)
{
    char path[800], why[240] = "";
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    char *text = read_whole(path);
    Project *other = calloc(1, sizeof *other);
    const bool ok = text && other && project_load(other, text, why, sizeof why);
    if (ok) several_bring(studio, other, other->name);
    else studio_status(studio, true, "%s was not brought in: %s", file, text ? why : "it cannot be read");
    if (other) project_clear(other);
    free(other);
    free(text);
    return ok;
}

#ifndef ARGAND_KIT_WEB_PAGE  /* restoring an earlier version, which a page does not have, is all that asks */
/* The Gallery answer a library file holds, and its date; neither when the file has none or it is not one of the three. */
static void answer_in(const char *path, char *share, size_t share_size, char *date, size_t date_size)
{
    share[0] = date[0] = 0;
    char *text = read_whole(path);
    char *answer = text ? sj_get(text, "gallery.share") : NULL, *answered = text ? sj_get(text, "gallery.answered") : NULL;
    if (!answer || !sj_string(answer, share, share_size) || (strcmp(share, "yes") && strcmp(share, "no") && strcmp(share, "later"))) share[0] = 0;
    if (!share[0] || !answered || !sj_string(answered, date, date_size)) date[0] = 0;
    for (const char *c = date; *c; ++c)
        if (!((*c >= '0' && *c <= '9') || *c == '-')) { share[0] = date[0] = 0; break; }
    free(answered);
    free(answer);
    free(text);
}
#endif

bool library_restore(Studio *studio, const char *file, const char *hash)
{
#ifdef ARGAND_KIT_WEB_PAGE
    (void)file; (void)hash;
    studio_status(studio, true, "Earlier versions need Git, which a page does not have.");
    return false;
#else
    /* Under the name the file had then. */
    char spec[160];
    static LibraryVersion versions[40];
    const int count = library_history(file, versions, 40);
    snprintf(spec, sizeof spec, "%s:%s", hash, file);
    for (int i = 0; i < count; ++i)
        if (!strcmp(versions[i].hash, hash) && versions[i].file[0]) snprintf(spec, sizeof spec, "%s:%s", hash, versions[i].file);
    static char text[1 << 20];
    const char *show[] = {"show", spec, NULL};
    if (git(text, sizeof text, show)) { studio_status(studio, true, "Could not read %s at %s", file, hash); return false; }
    char path[800];
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    /* The Gallery answer is about the screen, not a version of it: it stays. The screen is the one restored. When
     * that is the open screen the answer is the one it has now; for another screen of the library it is the one in
     * its file, read before the earlier version replaces it. The open screen's answer is never another screen's. */
    char share[8], share_date[16], name[sizeof studio->project.name];
    name_in(path, name, sizeof name);
    if (!strcmp(file, studio->library_file)) {
        snprintf(share, sizeof share, "%s", studio->project.share);
        snprintf(share_date, sizeof share_date, "%s", studio->project.share_date);
    } else answer_in(path, share, sizeof share, share_date, sizeof share_date);
    if (!write_whole(path, text)) { studio_status(studio, true, "Could not write %s", path); return false; }
    if (!library_open(studio, file)) return false;
    if (share[0]) {
        snprintf(studio->project.share, sizeof studio->project.share, "%s", share);
        snprintf(studio->project.share_date, sizeof studio->project.share_date, "%s", share_date);
    }
    /* So is its name: an earlier version does not call it what it was called then. */
    if (name[0]) {
        snprintf(studio->project.name, sizeof studio->project.name, "%s", name);
        snprintf(studio->library_name, sizeof studio->library_name, "%s", name);
    }
    history_clear(&studio->history);
    history_push(&studio->history, &studio->project);
    /* The restore is itself a save, so the history keeps both. */
    snprintf(studio->library_message, sizeof studio->library_message, "Restore %s to", hash);
    library_save(studio);
    studio_status(studio, false, "%s is back as it was at %s; the restore is in the history.", studio->project.name, hash);
    return true;
#endif
}

void library_push(Studio *studio)
{
#ifdef ARGAND_KIT_WEB_PAGE
    studio_status(studio, true, "A page has no Git to push.");
#else
    if (!library_has_remote()) { studio_status(studio, true, "The library has no remote. Add one with git remote add, then push from here."); return; }
    /* The current branch to the first remote the person added, with it as the upstream. */
    char out[1024], remote[200] = "";
    const char *remotes[] = {"remote", NULL};
    git(remote, sizeof remote, remotes);
    remote[strcspn(remote, "\n")] = 0;
    const char *push[] = {"push", "-q", "--set-upstream", remote, "HEAD", NULL};
    const int status = git(out, sizeof out, push);
    if (status) studio_status(studio, true, "Push failed: %.140s", out);
    else studio_status(studio, false, "Pushed the library to %s.", remote);
#endif
}

void library_mark(Studio *studio, const char *answer)
{
    snprintf(studio->project.share, sizeof studio->project.share, "%s", answer);
    now_text(studio->project.share_date, sizeof studio->project.share_date, "%Y-%m-%d");
}

void library_answer(Studio *studio, const char *answer)
{
    library_mark(studio, answer);
    snprintf(studio->library_message, sizeof studio->library_message, "%s", !strcmp(answer, "yes") ? "Allow the Gallery to show" : "Keep out of the Gallery");
    if (!library_save(studio)) return;
#ifdef ARGAND_KIT_WEB_PAGE
    /* A page has nowhere to keep a submission: a yes opens the issue to attach it to. */
    if (!strcmp(answer, "yes")) { library_share(studio); return; }
#endif
    if (!strcmp(answer, "yes")) studio_status(studio, false, "Saved %s. The Gallery may show it: share it from the library (Ctrl+L, then S).", studio->project.name);
    else studio_status(studio, false, "Saved %s. It stays out of the public Gallery.", studio->project.name);
}

void library_share(Studio *studio)
{
    if (strcmp(studio->project.share, "yes")) {
        studio_status(studio, true, "%s is not marked for the Gallery. Set gallery to yes in DETAILS and save it, to share it.", studio->project.name);
        return;
    }
    char slug[64];
    slug_of(studio->project.name, slug, sizeof slug);
#ifdef ARGAND_KIT_WEB_PAGE
    /* The page sends nothing: it opens a new issue to attach the saved file to. Written again as it is, the file is
     * offered as a download again: the page shows one for a short while. */
    char url[700], path[800], file[100];
    if (studio->library_file[0]) snprintf(file, sizeof file, "%s", studio->library_file);
    else snprintf(file, sizeof file, "%s.argand.json", slug);
    snprintf(path, sizeof path, "%s/%s", library_path(), file);
    char *held = read_whole(path);
    if (held) write_whole(path, held);
    free(held);
    snprintf(url, sizeof url, "https://github.com/arf-io/argand/issues/new?title=Gallery%%20submission%%3A%%20%s&body="
                              "Attach%%20%s%%2C%%20which%%20the%%20Argand Stage%%20offers%%20at%%20its%%20bottom%%20right.%%20"
                              "I%%20agree%%20that%%20this%%20screen%%20may%%20be%%20shown%%20in%%20the%%20public%%20Gallery%%20(answered%%20%s).",
             slug, file, studio->project.share_date);
    argand_kit_app_open(url);
    studio_status(studio, false, "A new issue opens in another tab. Attach %s, from the bottom right.", file);
#else
    char directory[800], path[900], author[200] = "", when[32];
    snprintf(directory, sizeof directory, "%s/shared/%s", library_path(), slug);
    if (!make_directories(directory)) { studio_status(studio, true, "Could not create %s", directory); return; }
    const char *ask_name[] = {"config", "user.name", NULL};
    if (git(author, sizeof author, ask_name) || !author[0]) snprintf(author, sizeof author, "unnamed");
    author[strcspn(author, "\n")] = 0;
    now_text(when, sizeof when, "%Y-%m-%d");
    char *document = project_document(&studio->project), *saved = project_save(&studio->project);
    char *pretty_document = document ? sj_pretty(document, 2) : NULL, *pretty_saved = saved ? sj_pretty(saved, 1) : NULL;
    /* The name and the author are text: written as Markdown text, one line each, and as code when Markdown would make
     * a link of them. */
    SjBuffer note = {0};
    sj_puts(&note, "# ");
    md_safe(&note, studio->project.name);
    sj_puts(&note, "\n\nA screen made in Argand Stage, offered for the public Gallery.\n\n- Author: ");
    md_safe(&note, author);
    sj_printf(&note, "\n- Consent to show it: %s (answered in Argand Stage)\n- Prepared: %s\n\n"
                     "| File | What |\n|---|---|\n| `scene.json` | The scene document. |\n| `project.json` | Argand Stage project. |\n"
                     "| `preview.cells` | A frame of it (render with tools/render/cells2png.py). |\n\n"
                     "To send it, open a new issue at https://github.com/arf-io/argand/issues/new and attach this directory as a zip.\n",
              studio->project.share_date, when);
    char *readme = sj_take(&note);
    bool ok = pretty_document && pretty_saved && readme;
    snprintf(path, sizeof path, "%s/scene.json", directory);
    ok = ok && write_whole(path, pretty_document);
    snprintf(path, sizeof path, "%s/project.json", directory);
    ok = ok && write_whole(path, pretty_saved);
    snprintf(path, sizeof path, "%s/README.md", directory);
    ok = ok && write_whole(path, readme);
    snprintf(path, sizeof path, "%s/preview.cells", directory);
    if (ok && studio->frame) ok = argand_kit_dump_frame(studio->frame, argand_kit_now()->ink, path);
    free(document); free(saved); free(pretty_document); free(pretty_saved); free(readme);
    if (!ok) { studio_status(studio, true, "Could not write the submission in %s", directory); return; }
    if (repository()) {
        char out[1024], message[200], shared[200];
        snprintf(message, sizeof message, "Prepare %s for the Gallery", studio->project.name);
        snprintf(shared, sizeof shared, "shared/%s", slug);
        const char *files[] = {shared, NULL};
        commit(message, files, out, sizeof out);
    }
    studio_status(studio, false, "The submission is in %s. Send it by opening an issue at github.com/arf-io/argand and attaching it.", directory);
#endif
}
