/* A project's connections and mock data in its file (connections.h). */
#include "connections.h"

#include "lists.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { const char *word, *called, *members; } kinds[CONNECTS_KINDS] = {
    {"file", "A file", "id name kind reads header take file follow"},
    {"command", "A command", "id name kind reads header take command everyMs keep password"},
    {"address", "A web address", "id name kind reads header take address everyMs password"},
    {"stream", "A stream", "id name kind reads header take address password"},
    {"machine", "This machine", "id name kind reads take"},
    {"webhook", "A webhook", "id name kind reads take port"},
};

const char *connection_word(ConnectionKind kind) { return kind < CONNECTS_KINDS ? kinds[kind].word : ""; }
const char *connection_called(ConnectionKind kind) { return kind < CONNECTS_KINDS ? kinds[kind].called : "Nothing"; }

static ConnectionKind kind_of(const char *word)
{
    int k = 0;
    while (k < CONNECTS_KINDS && strcmp(kinds[k].word, word)) ++k;
    return (ConnectionKind)k;
}

ConnectionKind connection_kind(const char *entry)
{
    char word[16];
    return sj_text_at(entry, "kind", word, sizeof word) ? kind_of(word) : CONNECTS_KINDS;
}

/* ---- an address ---- */

static bool loopback(const char *host)
{
    return !strcmp(host, "127.0.0.1") || !strcmp(host, "localhost") || !strcmp(host, "::1");
}

static bool private_network(const char *host)
{
    int a, b, c, d, n = 0;
    if (sscanf(host, "%3d.%3d.%3d.%3d%n", &a, &b, &c, &d, &n) == 4 && !host[n]) return a == 10 || a == 127 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31) || (a == 169 && b == 254);
    if (strchr(host, ':')) return !strncmp(host, "fc", 2) || !strncmp(host, "fd", 2) || !strncmp(host, "fe8", 3) || !strcmp(host, "::1");
    const size_t length = strlen(host);
    return !strchr(host, '.') || (length > 6 && !strcmp(host + length - 6, ".local"));
}

bool address_read(const char *address, Address *out, char *why, size_t capacity)
{
    memset(out, 0, sizeof *out);
    const char *at = address;
    if (!strncmp(at, "https://", 8)) { out->tls = true; at += 8; }
    else if (!strncmp(at, "http://", 7)) at += 7;
    else { snprintf(why, capacity, "an address begins with https://"); return false; }
    if (strlen(address) >= ADDRESS_LENGTH) { snprintf(why, capacity, "an address has at most %d bytes", ADDRESS_LENGTH - 1); return false; }
    for (const char *c = address; *c; ++c)
        if (*c <= ' ' || *c > '~' || strchr("\"\\<>^`{|}#", *c)) { snprintf(why, capacity, "an address has only plain characters; write others as %%20"); return false; }
    const size_t authority = strcspn(at, "/?");
    if (memchr(at, '@', authority)) { snprintf(why, capacity, "a name or a password does not belong in an address: name one under Password"); return false; }
    const char *end = at + authority, *host = at, *host_end;
    if (*at == '[') {
        host = at + 1;
        host_end = memchr(at, ']', authority);
        at = host_end ? host_end + 1 : end;
        if (host_end && strspn(host, "0123456789abcdefABCDEF:.") < (size_t)(host_end - host)) host_end = NULL;
    } else {
        host_end = host + strspn(host, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-");
        if (host_end > end) host_end = end;
        at = host_end;
    }
    if (!host_end || host_end == host || host_end - host >= HOST_LENGTH || (at != end && *at != ':')) { snprintf(why, capacity, "there is no host in the address"); return false; }
    for (const char *c = host; c < host_end; ++c) out->host[c - host] = (char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
    out->port = out->tls ? 443 : 80;
    if (at != end) {
        const size_t digits = strspn(at + 1, "0123456789");
        out->port = digits && digits < 6 ? atoi(at + 1) : 0;
        if (at + 1 + digits != end || out->port < 1 || out->port > 65535) { snprintf(why, capacity, "the port of an address is 1 to 65535"); return false; }
    }
    out->here = loopback(out->host);
    out->near = out->here || private_network(out->host);
    if (!out->tls && !out->here) { snprintf(why, capacity, "http:// is only for this machine; another one is called with https://"); return false; }
    return true;
}

/* ---- the lists of the file ---- */

static bool plain(const char *text, bool lines)
{
    for (const unsigned char *c = (const unsigned char *)text; *c; ++c) if ((*c < 32 && !(lines && (*c == '\n' || *c == '\t'))) || *c == 127) return false;
    return true;
}

static bool whole(const ArgandJson *j, uint32_t at, double low, double high)
{
    double number;
    return list_number(j, at, &number) && number >= low && number <= high && number == (double)(long long)number;
}

static bool yes_no(const ArgandJson *j, uint32_t at)
{
    const ArgandJsonType type = argand_json_token(j, at)->type;
    return type == ARGAND_JSON_TRUE || type == ARGAND_JSON_FALSE;
}

static bool command_ok(const ArgandJson *j, uint32_t at)
{
    char word[4096];
    if (at == ARGAND_JSON_NONE || argand_json_token(j, at)->type != ARGAND_JSON_ARRAY || !argand_json_token(j, at)->count || argand_json_token(j, at)->count > COMMAND_WORDS) return false;
    bool first = true;
    for (uint32_t w = argand_json_first(j, at); w != ARGAND_JSON_NONE; w = argand_json_after(j, at, w), first = false) {
        size_t length = 0;
        if (argand_json_token(j, w)->type != ARGAND_JSON_STRING || argand_json_string(j, w, word, sizeof word, &length) != ARGAND_RESULT_OK || strlen(word) != length || !plain(word, true) || (first && !word[0])) return false;
    }
    return true;
}

bool connections_check(const char *list, char *why, size_t capacity)
{
    if (!list) return true;
    ArgandJson *j = list_parsed(list);
    if (!j) { snprintf(why, capacity, "its connections are not a list"); return false; }
    bool ok = true;
    int n = 0, port = 0;
    for (uint32_t c = argand_json_first(j, 0); ok && c != ARGAND_JSON_NONE; c = argand_json_after(j, 0, c)) {
        char where[48], word[ADDRESS_LENGTH], more[200] = "";
        snprintf(where, sizeof where, "connection %d", ++n);
        list_text(j, c, "kind", word, sizeof word);
        const ConnectionKind kind = kind_of(word);
        ok = list_members_ok(j, c, kind < CONNECTS_KINDS ? kinds[kind].members : "", where, why, capacity);
        if (kind == CONNECTS_KINDS) { snprintf(why, capacity, "%s is not a file, command, address, stream, machine or webhook", where); ok = false; }
        if (!ok) break;
        const uint32_t name = argand_json_field(j, c, "name"), every = argand_json_field(j, c, "everyMs"), keep = argand_json_field(j, c, "keep"), follow = argand_json_field(j, c, "follow"),
                       password = argand_json_field(j, c, "password"), at = argand_json_field(j, c, "port");
        if (name != ARGAND_JSON_NONE && (!list_text(j, c, "name", word, sizeof word) || !project_name_valid(word, more, sizeof more))) snprintf(more, sizeof more, "it has no name that can be shown");
        else if (!list_text(j, c, "reads", word, sizeof word) || ((kind == CONNECTS_MACHINE || kind == CONNECTS_WEBHOOK) && strcmp(word, "json"))) snprintf(more, sizeof more, "how it is read is not said; this machine and a webhook are read as json");
        else if (password != ARGAND_JSON_NONE && (!list_text(j, c, "password", word, sizeof word) || strlen(word) > 47 || !project_id_valid(word, sizeof word))) snprintf(more, sizeof more, "a password is named, with letters, digits and -");
        else if (every != ARGAND_JSON_NONE && !whole(j, every, 1000, 86400000)) snprintf(more, sizeof more, "it asks every second at most and once a day at least");
        else if ((kind == CONNECTS_ADDRESS && every == ARGAND_JSON_NONE)) snprintf(more, sizeof more, "how often it asks is not said");
        else if (keep != ARGAND_JSON_NONE && !yes_no(j, keep)) snprintf(more, sizeof more, "whether the command keeps running is yes or no");
        else if (kind == CONNECTS_COMMAND && (every != ARGAND_JSON_NONE) == (keep != ARGAND_JSON_NONE && argand_json_token(j, keep)->type == ARGAND_JSON_TRUE)) snprintf(more, sizeof more, "a command is run every so often, or once and keeps running");
        else if (kind == CONNECTS_COMMAND && !command_ok(j, argand_json_field(j, c, "command"))) snprintf(more, sizeof more, "a command is a list of 1 to %d words, the program first", COMMAND_WORDS);
        else if (follow != ARGAND_JSON_NONE && !yes_no(j, follow)) snprintf(more, sizeof more, "whether the end of the file is followed is yes or no");
        else if (kind == CONNECTS_FILE && (!list_text(j, c, "file", word, sizeof word) || !word[0] || strlen(word) > 1023 || !plain(word, false))) snprintf(more, sizeof more, "which file it reads is not said");
        else if (kind == CONNECTS_ADDRESS || kind == CONNECTS_STREAM) {
            Address address;
            if (!list_text(j, c, "address", word, sizeof word)) snprintf(more, sizeof more, "it has no address");
            else (void)address_read(word, &address, more, sizeof more);
        } else if (at != ARGAND_JSON_NONE) {
            double number = 0;
            if (!whole(j, at, 1024, 65535)) snprintf(more, sizeof more, "its port is not 1024 to 65535");
            else if (list_number(j, at, &number) && port && port != (int)number) snprintf(more, sizeof more, "the webhooks of a project share one port");
            port = (int)number;
        }
        if (more[0]) { snprintf(why, capacity, "%s: %s", where, more); ok = false; }
    }
    argand_json_destroy(j);
    return ok;
}

bool mock_check(const Project *project, char *why, size_t capacity)
{
    if (!project->mock) return true;
    ArgandJson *j = list_parsed_any(project->mock);
    bool ok = j && list_members_ok(j, 0, "on seed case recordings", "its mock data", why, capacity);
    if (!j) snprintf(why, capacity, "its mock data is not an object");
    argand_json_destroy(j);
    return ok;
}

/* ---- what the player takes ---- */

void connections_put(SjBuffer *out, const Project *project)
{
    if (!project->connections) return;
    ArgandJson *j = list_parsed(project->connections);
    bool comma = false;
    sj_puts(out, ",\"connections\":[");
    for (uint32_t c = j ? argand_json_first(j, 0) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(j, 0, c)) {
        SjBuffer one = {0};
        char word[16];
        list_text(j, c, "kind", word, sizeof word);
        list_members_put(&one, j, c, "id reads header everyMs take");
        char *text = sj_take(&one);
        const ConnectionKind kind = kind_of(word);
        if (text) text[strlen(text) - 1] = 0;
        if (comma) sj_puts(out, ",");
        comma = true;
        sj_printf(out, "%s%s}", text ? text : "{", kind == CONNECTS_WEBHOOK ? ",\"webhook\":true" : kind == CONNECTS_MACHINE ? ",\"everyMs\":1000" : "");
        free(text);
    }
    argand_json_destroy(j);
    sj_puts(out, "]");
}

void mock_put(SjBuffer *out, const Project *project)
{
    ArgandJson *shared = project->shared ? list_parsed(project->shared) : NULL, *j = project->mock ? list_parsed_any(project->mock) : NULL;
    SjBuffer fields = {0};
    bool any = false;
    for (uint32_t f = shared ? argand_json_first(shared, 0) : ARGAND_JSON_NONE; f != ARGAND_JSON_NONE; f = argand_json_after(shared, 0, f)) {
        char id[64], by[16];
        const uint32_t how = argand_json_field(shared, f, "mock");
        list_text(shared, f, "id", id, sizeof id);
        list_text(shared, f, "by", by, sizeof by);
        /* What the screens set, or what is worked out, has no mock data; what the field said of it before is kept in the file. */
        if (how == ARGAND_JSON_NONE || !list_word_in(by, "connection program")) continue;
        sj_puts(&fields, any ? "," : ",\"fields\":{");
        sj_put_string(&fields, id);
        sj_puts(&fields, ":");
        list_member_put(&fields, shared, how);
        any = true;
    }
    if (any) sj_puts(&fields, "}");
    char *of = sj_take(&fields);
    if (j || any) {
        SjBuffer whole_of = {0};
        if (j) list_members_put(&whole_of, j, 0, "on case seed recordings");
        else sj_puts(&whole_of, "{}");
        char *text = sj_take(&whole_of);
        if (text) text[strlen(text) - 1] = 0;
        const char *more = of && any ? text && strlen(text) > 1 ? of : of + 1 : "";
        sj_printf(out, ",\"mock\":%s", text ? text : "{");
        sj_puts(out, more);
        sj_puts(out, "}");
        free(text);
    }
    free(of);
    argand_json_destroy(shared);
    argand_json_destroy(j);
}

/* Whether a connection has a value for the field. */
static bool brought(const ArgandJson *connections, const char *id)
{
    for (uint32_t c = connections ? argand_json_first(connections, 0) : ARGAND_JSON_NONE; c != ARGAND_JSON_NONE; c = argand_json_after(connections, 0, c)) {
        const uint32_t takes = argand_json_field(connections, c, "take");
        for (uint32_t t = takes == ARGAND_JSON_NONE ? takes : argand_json_first(connections, takes); t != ARGAND_JSON_NONE; t = argand_json_after(connections, takes, t)) {
            char to[64];
            if (list_text(connections, t, "to", to, sizeof to) && !strcmp(to, id)) return true;
        }
    }
    return false;
}

static int mocked(const Project *project, bool alone, char *names, size_t capacity)
{
    ArgandJson *shared = project->shared ? list_parsed(project->shared) : NULL, *connections = project->connections ? list_parsed(project->connections) : NULL;
    int count = 0, more = 0;
    if (capacity) names[0] = 0;
    for (uint32_t f = shared ? argand_json_first(shared, 0) : ARGAND_JSON_NONE; f != ARGAND_JSON_NONE; f = argand_json_after(shared, 0, f)) {
        char id[64], by[16], name[96];
        list_text(shared, f, "id", id, sizeof id);
        list_text(shared, f, "by", by, sizeof by);
        const bool program = !strcmp(by, "program") && argand_json_field(shared, f, "mock") != ARGAND_JSON_NONE;
        if (!program && strcmp(by, "connection")) continue;
        if (alone && brought(connections, id)) continue;
        ++count;
        if (!list_text(shared, f, "name", name, sizeof name) || !name[0]) snprintf(name, sizeof name, "%s", id);
        const size_t n = strlen(names ? names : "");
        if (!more && capacity > n + strlen(name) + 24) snprintf(names + n, capacity - n, "%s%s", n ? ", " : "", name);
        else ++more;
    }
    const size_t n = strlen(names ? names : "");
    if (more && capacity) snprintf(names + n, capacity - n, "%s%d more", n ? " and " : "", more);
    argand_json_destroy(shared);
    argand_json_destroy(connections);
    return count;
}

int mock_covers(const Project *project) { return project->shared ? mocked(project, false, NULL, 0) : 0; }
int mock_names(const Project *project, char *names, size_t capacity) { return mocked(project, false, names, capacity); }
int mock_alone(const Project *project, char *names, size_t capacity) { return project->shared ? mocked(project, true, names, capacity) : 0; }

bool mock_say(Project *project, bool on, unsigned seed, const char *name)
{
    if (!project->mock && !on && !seed && !name) return true;
    if (!project->mock && !(project->mock = sj_dup("{}"))) return false;
    char number[16];
    snprintf(number, sizeof number, "%u", seed);
    sj_change(&project->mock, "on", on ? "true" : "false");
    if (seed) sj_change(&project->mock, "seed", number);
    if (name) sj_change_text(&project->mock, "case", name);
    return project->mock != NULL;
}
