/* No identifier is declared by two public headers, and no two headers
 * declare names that differ only in case and underscores (ARGAND_X_Y, argand_x_y and
 * ArgandXY read as one name). Declared means a macro, a function, a typedef, a
 * struct or enum tag, or an enum constant.
 * usage: public_names [--list] DIRECTORY HEADER...
 * The build passes every installed header, globbed at configure time, so a
 * new header is checked without editing this file. --list prints each
 * declared name with its header. */
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Name { char text[96]; char fold[96]; unsigned header; } Name;
static Name names[8192];
static size_t name_count;
static char header_names[128][64];

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)n + 1);
    if (text && fread(text, 1, (size_t)n, f) != (size_t)n) { free(text); text = NULL; }
    if (text) text[n] = 0;
    fclose(f);
    return text;
}

/* Comments become spaces; newlines are kept so directives stay on their lines. */
static void strip_comments(char *s)
{
    for (char *p = s; *p; ++p) {
        if (p[0] == '/' && p[1] == '*') {
            char *end = strstr(p + 2, "*/");
            char *stop = end ? end + 2 : p + strlen(p);
            for (char *q = p; q < stop; ++q) if (*q != '\n') *q = ' ';
            p = stop - 1;
        } else if (p[0] == '/' && p[1] == '/') {
            while (*p && *p != '\n') *p++ = ' ';
            if (!*p) break;
        } else if (*p == '"' || *p == '\'') {
            const char quote = *p;
            for (++p; *p && *p != quote; ++p) if (*p == '\\' && p[1]) ++p;
            if (!*p) break;
        }
    }
}

static bool ident_char(char c) { return isalnum((unsigned char)c) || c == '_'; }

static bool public_name(const char *p, size_t n)
{
    return (n > 7 && (!strncmp(p, "argand_", 7) || !strncmp(p, "ARGAND_", 7))) ||
           (n > 6 && !strncmp(p, "Argand", 6) && isupper((unsigned char)p[6]));
}

static void add(const char *p, size_t n, unsigned header)
{
    if (!public_name(p, n) || n >= sizeof names[0].text) return;
    for (size_t i = 0; i < name_count; ++i)
        if (names[i].header == header && strlen(names[i].text) == n && !strncmp(names[i].text, p, n)) return;
    if (name_count == sizeof names / sizeof names[0]) { fprintf(stderr, "public_names: too many names\n"); exit(1); }
    Name *name = &names[name_count++];
    memcpy(name->text, p, n);
    name->text[n] = 0;
    size_t f = 0;
    for (size_t i = 0; i < n; ++i) if (p[i] != '_') name->fold[f++] = (char)tolower((unsigned char)p[i]);
    name->fold[f] = 0;
    name->header = header;
}

static const char *skip_space(const char *p) { while (isspace((unsigned char)*p)) ++p; return p; }

static bool keyword_at(const char *text, const char *p, const char *word)
{
    const size_t n = strlen(word);
    return !strncmp(p, word, n) && !ident_char(p[n]) && (p == text || !ident_char(p[-1]));
}

/* The constants of an enum body that starts at the character after '{'. */
static const char *enum_body(const char *p, unsigned header)
{
    bool expect = true;
    int depth = 0;
    for (; *p && !(*p == '}' && depth == 0); ++p) {
        if (*p == '(' || *p == '{') ++depth;
        else if (*p == ')' || *p == '}') --depth;
        else if (*p == ',' && depth == 0) expect = true;
        else if (expect && ident_char(*p) && !isdigit((unsigned char)*p)) {
            const char *start = p;
            while (ident_char(*p)) ++p;
            add(start, (size_t)(p - start), header);
            expect = false;
            --p;
        }
    }
    return p;
}

static void scan(char *text, unsigned header)
{
    strip_comments(text);
    int paren = 0, brace = 0;
    bool in_typedef = false;
    const char *typedef_name = NULL, *typedef_end = NULL;
    for (const char *p = text; *p; ++p) {
        if (*p == '#' ) {
            const char *q = skip_space(p + 1);
            if (keyword_at(text, q, "ifdef") && keyword_at(text, skip_space(q + 5), "__cplusplus")) {
                /* The extern "C" braces are not a scope. */
                const char *end = strstr(q, "#endif");
                if (!end) break;
                p = end + 5;
                continue;
            }
            if (keyword_at(text, q, "define")) {
                q = skip_space(q + 6);
                const char *start = q;
                while (ident_char(*q)) ++q;
                add(start, (size_t)(q - start), header);
            }
            while (*p && !(*p == '\n' && p[-1] != '\\')) ++p;
            if (!*p) break;
            continue;
        }
        if (*p == '(') { ++paren; continue; }
        if (*p == ')') { --paren; continue; }
        if (*p == '{') { ++brace; continue; }
        if (*p == '}') { --brace; continue; }
        if (*p == ';' && paren == 0 && (brace == 0 || (in_typedef && brace == 0))) {
            if (in_typedef && typedef_name) add(typedef_name, (size_t)(typedef_end - typedef_name), header);
            in_typedef = false;
            typedef_name = NULL;
            continue;
        }
        if (!ident_char(*p) || (p > text && ident_char(p[-1]))) continue;
        const char *start = p;
        while (ident_char(*p)) ++p;
        const size_t n = (size_t)(p - start);
        const char *next = skip_space(p);
        --p;
        if (keyword_at(text, start, "typedef") && brace == 0) { in_typedef = true; continue; }
        if ((keyword_at(text, start, "struct") || keyword_at(text, start, "union") ||
             keyword_at(text, start, "enum"))) {
            const bool is_enum = keyword_at(text, start, "enum");
            const char *q = next, *tag = NULL;
            if (ident_char(*q)) { tag = q; while (ident_char(*q)) ++q; }
            const char *after = skip_space(q);
            if (tag && *after == '{') add(tag, (size_t)(q - tag), header);
            if (is_enum && *after == '{') {
                const char *close = enum_body(after + 1, header);
                if (!*close) return;
                p = close;   /* The closing brace balances the skipped opening one. */
                if (in_typedef) { typedef_name = NULL; }
                continue;
            }
            if (tag) p = q - 1;
            continue;
        }
        if (in_typedef && brace == 0) {
            /* The declared name is the last identifier at paren depth 0, or
             * the first one after "(*" for a function pointer type. */
            if (paren == 0) { typedef_name = start; typedef_end = start + n; }
            else if (paren == 1 && start > text) {
                const char *b = start - 1;
                while (b > text && isspace((unsigned char)*b)) --b;
                if (*b == '*') {
                    const char *c = b - 1;
                    while (c > text && isspace((unsigned char)*c)) --c;
                    if (*c == '(' && (!typedef_name || typedef_name < c)) {
                        typedef_name = start; typedef_end = start + n;
                        in_typedef = true;
                    }
                }
            }
            continue;
        }
        if (!in_typedef && brace == 0 && paren == 0 && *next == '(') add(start, n, header);
    }
}

int main(int argc, char **argv)
{
    int arg = 1;
    const bool list = argc > arg && !strcmp(argv[arg], "--list");
    if (list) ++arg;
    if (argc - arg < 3 || argc - arg - 1 > (int)(sizeof header_names / sizeof header_names[0])) {
        fprintf(stderr, "usage: public_names [--list] DIRECTORY HEADER...\n");
        return 2;
    }
    const char *directory = argv[arg++];
    unsigned header_count = 0;
    for (; arg < argc; ++arg) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", directory, argv[arg]);
        char *text = slurp(path);
        if (!text) { fprintf(stderr, "public_names: cannot read %s\n", path); return 1; }
        snprintf(header_names[header_count], sizeof header_names[0], "%s", argv[arg]);
        scan(text, header_count++);
        free(text);
    }
    if (list) {
        for (size_t i = 0; i < name_count; ++i) printf("%s %s\n", names[i].text, header_names[names[i].header]);
        return 0;
    }
    int failures = 0;
    for (size_t i = 0; i < name_count; ++i)
        for (size_t j = i + 1; j < name_count; ++j) {
            if (names[i].header == names[j].header) continue;
            if (!strcmp(names[i].text, names[j].text))
                fprintf(stderr, "public_names: %s is declared by %s and %s\n", names[i].text,
                        header_names[names[i].header], header_names[names[j].header]), ++failures;
            else if (!strcmp(names[i].fold, names[j].fold))
                fprintf(stderr, "public_names: %s (%s) and %s (%s) differ only in case and underscores\n",
                        names[i].text, header_names[names[i].header], names[j].text,
                        header_names[names[j].header]), ++failures;
        }
    if (header_count < 2 || name_count < 100) { fprintf(stderr, "public_names: read too little\n"); return 1; }
    printf("public_names: %zu names in %u headers, %d conflicts\n", name_count, header_count, failures);
    return failures ? 1 : 0;
}
