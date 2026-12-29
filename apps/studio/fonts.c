/* TheDraw fonts by their path in the tdfiglet collection
 * (https://github.com/arf-io/tdfiglet): "fonts/fraktur.tdf" or
 * "unused-fonts/...". The fonts are not part of this repository; only their
 * names are (tdfiglet-fonts.txt), for the searchable list. A path is read
 *
 *   from a clone of the repository, when ARGAND_TDFIGLET names one;
 *   from Argand Stage's cache, ${XDG_DATA_HOME:-~/.local/share}/argand/tdfiglet;
 *   or fetched once with the system's curl from GitHub's raw file host
 *   (ARGAND_TDFIGLET_URL replaces the address, for a mirror or a test),
 *   then kept in the cache.
 *
 * In the web page Argand Stage cannot fetch: it asks the page, on its output,
 * with a line "argand:fetch-tdf PATH"; the page fetches the file, writes it
 * to /tdfiglet/PATH and pastes that path back, which loads it. */
#include "studio.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef ARGAND_KIT_WEB_PAGE
#include <sys/wait.h>
#include <unistd.h>
#endif

extern const char embedded_tdfiglet_fonts[];

#define TDFIGLET_RAW "https://raw.githubusercontent.com/arf-io/tdfiglet/master/"

static char **names;
static int name_count;

static void load_names(void)
{
    if (names) return;
    int capacity = 0;
    for (const char *p = embedded_tdfiglet_fonts; *p;) {
        const char *end = strchr(p, '\n');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        if (n && p[0] != '#') {
            if (name_count == capacity) {
                capacity = capacity ? capacity * 2 : 1024;
                char **grown = realloc(names, (size_t)capacity * sizeof *grown);
                if (!grown) return;
                names = grown;
            }
            names[name_count] = malloc(n + 1);
            if (!names[name_count]) return;
            memcpy(names[name_count], p, n);
            names[name_count++][n] = 0;
        }
        p += n + (end ? 1 : 0);
    }
}

int tdf_collection_count(void) { load_names(); return name_count; }
const char *tdf_collection_at(int index) { load_names(); return index >= 0 && index < name_count ? names[index] : ""; }

bool tdf_collection_path(const char *path)
{
    const char *name = !strncmp(path, "fonts/", 6) ? path + 6 : !strncmp(path, "unused-fonts/", 13) ? path + 13 : NULL;
    if (!name || !name[0] || name[0] == '.') return false;
    const size_t n = strlen(name);
    if (n < 5 || n > 80 || strcmp(name + n - 4, ".tdf")) return false;
    for (const char *p = name; *p; ++p)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || strchr("._!#-", *p))) return false;
    return !strstr(name, "..");
}

static bool exists(const char *path)
{
    struct stat info;
    return !stat(path, &info) && S_ISREG(info.st_mode);
}

#ifndef ARGAND_KIT_WEB_PAGE
static bool make_directories(const char *path)
{
    char partial[1024];
    snprintf(partial, sizeof partial, "%s", path);
    for (char *p = partial + 1; *p; ++p)
        if (*p == '/') {
            *p = 0;
            if (mkdir(partial, 0777) && errno != EEXIST) return false;
            *p = '/';
        }
    return !mkdir(partial, 0777) || errno == EEXIST;
}

static void cache_directory(char *out, size_t capacity)
{
    if (!argand_kit_data_folder("tdfiglet", out, capacity)) snprintf(out, capacity, "./.local/share/argand/tdfiglet");
}

/* curl, run directly (no shell), into a temporary name; its exit status, or 127 when there is no curl. */
static int fetch(const char *url, const char *to, bool plain_http)
{
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (!pid) {
        FILE *quiet = freopen("/dev/null", "w", stderr);
        (void)quiet;
        char *const argv[] = {"curl", "--fail", "--silent", "--location", "--max-time", "30", "--max-filesize", "6291456",
                              "--proto", plain_http ? "=http,https" : "=https", "--output", (char *)to, (char *)url, NULL};
        execvp("curl", argv);
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#endif

bool tdf_resolve(Studio *studio, const char *path, char *full, size_t capacity, char *why, size_t why_capacity)
{
    why[0] = 0;
    if (!tdf_collection_path(path)) {
        snprintf(why, why_capacity, "%s is not a font of the tdfiglet collection (fonts/NAME.tdf or unused-fonts/NAME.tdf).", path);
        return false;
    }
#ifdef ARGAND_KIT_WEB_PAGE
    /* The page fetches it and pastes /tdfiglet/PATH back. */
    snprintf(full, capacity, "/tdfiglet/%s", path);
    if (exists(full)) return true;
    printf("argand:fetch-tdf %s\n", path);
    fflush(stdout);
    studio_status(studio, false, "Fetching %s from the tdfiglet collection on GitHub...", path);
    return false;
#else
    (void)studio;
    const char *clone = argand_kit_setting("TDFIGLET");
    if (clone && clone[0]) {
        snprintf(full, capacity, "%s/%s", clone, path);
        if (exists(full)) return true;
        snprintf(why, why_capacity, "The clone in ARGAND_TDFIGLET has no %s (it looked in %s).", path, clone);
        return false;
    }
    char cache[700];
    cache_directory(cache, sizeof cache);
    snprintf(full, capacity, "%s/%s", cache, path);
    if (exists(full)) return true;
    /* Fetched once, then kept. */
    char folder[800], part[1100], url[1100];
    snprintf(folder, sizeof folder, "%s/%.*s", cache, (int)(strchr(path, '/') - path), path);
    if (!make_directories(folder)) { snprintf(why, why_capacity, "Cannot make %s: %s.", folder, strerror(errno)); return false; }
    const char *base = argand_kit_setting("TDFIGLET_URL");
    if (!base || !base[0]) base = TDFIGLET_RAW;
    size_t n = (size_t)snprintf(url, sizeof url, "%s%s", base, base[strlen(base) - 1] == '/' ? "" : "/");
    for (const char *p = path; *p && n + 4 < sizeof url; ++p) {
        if (*p == '#') { memcpy(url + n, "%23", 3); n += 3; }
        else url[n++] = *p;
    }
    url[n] = 0;
    snprintf(part, sizeof part, "%s.part.%ld", full, (long)getpid());
    const int status = fetch(url, part, !strncmp(base, "http://", 7));
    if (status) remove(part);
    const char *host = strstr(base, "://") ? strstr(base, "://") + 3 : base;
    const int host_length = (int)strcspn(host, "/");
    if (status == 127) snprintf(why, why_capacity, "There is no curl on this machine to fetch %s: install curl, or set ARGAND_TDFIGLET to a clone of the tdfiglet repository.", path);
    else if (status == 6 || status == 7 || status == 28 || status == 35)
        snprintf(why, why_capacity, "Could not reach %.*s to fetch %s: no network? A clone of the tdfiglet repository in ARGAND_TDFIGLET works without one.", host_length, host, path);
    else if (status == 22) snprintf(why, why_capacity, "The tdfiglet collection has no %s.", path);
    else if (status == 63) snprintf(why, why_capacity, "%s is larger than 6 MiB.", path);
    else if (status) snprintf(why, why_capacity, "curl could not fetch %s (exit %d).", path, status);
    if (status) return false;
    if (rename(part, full)) { snprintf(why, why_capacity, "Cannot keep %s: %s.", full, strerror(errno)); remove(part); return false; }
    return true;
#endif
}

/* The font named by a path, into the selected font resource (when one is
 * selected and given) or a new one; the project remembers where it came from. */
bool tdf_load(Studio *studio, const char *path, bool into_selected, const Row *assign)
{
    char full[1024], why[600], clean[1024];
    file_path_clean(path, clean, sizeof clean);
    const char *read = clean, *source = NULL;
    /* A collection path, unless a file of that name is right here. */
    struct stat info;
    if (tdf_collection_path(clean) && stat(clean, &info)) {
        if (!tdf_resolve(studio, clean, full, sizeof full, why, sizeof why)) {
            if (why[0]) studio_status(studio, true, "%s", why);
            return false;
        }
        read = full;
        source = clean;
    } else if (!strncmp(clean, "/tdfiglet/", 10) && tdf_collection_path(clean + 10)) {
        /* The page's fetch, pasted back: the file is there, or the fetch failed. */
        source = clean + 10;
        if (stat(clean, &info)) {
            studio_status(studio, true, "Could not fetch %s from GitHub: no network, or the collection has no such file.", source);
            return false;
        }
    }
    bool ok;
    char id[64] = "";
    if (into_selected && studio->resource >= 0 && studio->resource < studio->project.command_count) {
        command_op_id(studio->project.commands[studio->resource], NULL, 0, id, sizeof id);
        resource_load_file(studio, read);
        ok = !studio->status_bad;
    } else {
        ok = resource_create(studio, "tdf-font", read, assign);
        if (ok) {
            /* The newest font resource is the one just made. */
            for (int k = studio->project.command_count - 1; k >= 0 && !id[0]; --k) {
                char op[32];
                command_op_id(studio->project.commands[k], op, sizeof op, id, sizeof id);
                if (strcmp(op, "tdf-font")) id[0] = 0;
            }
        }
    }
    if (ok && id[0]) {
        char text[300];
        if (source) snprintf(text, sizeof text, "%s from the tdfiglet collection, https://github.com/arf-io/tdfiglet/blob/master/%s", source, source);
        else snprintf(text, sizeof text, "a file named %s", strrchr(read, '/') ? strrchr(read, '/') + 1 : read);
        project_source_set(&studio->project, id, text);
        if (source) studio_status(studio, false, "%s read into %s, from the tdfiglet collection.", source, id);
    }
    return ok;
}

bool looks_like_tdf_path(const char *text, size_t length)
{
    char path[1024], full[1024];
    if (!length || length >= sizeof path) return false;
    memcpy(path, text, length);
    path[length] = 0;
    file_path_clean(path, full, sizeof full);
    const size_t n = strlen(full);
    return n > 4 && full[n - 4] == '.' && (full[n - 3] | 0x20) == 't' && (full[n - 2] | 0x20) == 'd' && (full[n - 1] | 0x20) == 'f';
}
