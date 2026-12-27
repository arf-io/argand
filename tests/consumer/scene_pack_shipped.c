/* The packs that ship in packs/ (docs/PACKS.md): every pack registers in a
 * scene made with stock options, every component places in each of the
 * eight page palettes at its preview size and draws something, a component
 * draws differently in every palette from velvet (it re-themes), every
 * component that applies to a backdrop, a layer view or a model view merges
 * into one, and the counts are printed. The exhibit packs (exhibit_*.json,
 * one for each exhibit in apps/exhibits/ORDER) are also checked for their
 * shape: one whole screen, sections and pieces by name, and every entry that
 * is not the whole names, in its description, a chain of entries of its own
 * pack that begins at the whole. */
#include <argand/json.h>
#include <argand/page_palette.h>
#include <argand/scene.h>
#include <argand/scene_spatial.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ARGAND_PACKS_DIR
#error ARGAND_PACKS_DIR names the packs directory
#endif

static int failures;
#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)

/* The file stems of the packs in packs/; a pack's own name is read from it. */
static const char *const pack_files[] = {"operations", "writing", "sky", "windows", "motion", "interaction", "color_picker", "flights", "gradients",
                                         "exhibit_signal", "exhibit_orrery", "exhibit_departures", "exhibit_starwrite", "exhibit_prompts",
                                         "exhibit_oblique", "exhibit_palettes", "exhibit_radio", "exhibit_writing", "exhibit_tidewatch",
                                         "exhibit_ramps", "exhibit_logbook"};
#define PACK_COUNT ((int)(sizeof pack_files / sizeof *pack_files))
/* Argand Stage lists at most this many components (apps/studio/packs.c, ITEMS_MAX). */
enum { STUDIO_ITEMS_MAX = 512 };

static char *slurp(const char *path, size_t *length)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)n + 1);
    if (text && fread(text, 1, (size_t)n, f) != (size_t)n) { free(text); text = NULL; }
    fclose(f);
    if (text) { text[n] = 0; *length = (size_t)n; }
    return text;
}

/* A scene with the stock vocabulary and one pack registered. */
static ArgandScene *new_scene(const char *text, size_t length, const char *file)
{
    ArgandScene *scene = NULL;
    if (argand_scene_create(NULL, NULL, &scene) || argand_scene_register_stock(scene) || argand_scene_register_spatial(scene)) return NULL;
    if (argand_scene_register_pack(scene, (ArgandByteView){text, length})) {
        fprintf(stderr, "%s: %s\n", file, argand_scene_error(scene));
        ++failures;
    }
    return scene;
}

typedef struct Frame { size_t count; uint32_t *cells; int glyphs, grounds; } Frame;

static uint32_t rgb(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

/* Place one component in a palette over a screen of its ink; keep the frame's cells; count the drawn ones. */
static int place(const char *text, size_t length, const char *file, const char *pack, const char *component, const char *palette,
                 int w, int h, double at_us, Frame *out)
{
    ArgandScene *scene = new_scene(text, length, file);
    if (!scene) return -1;
    size_t index = 0;
    ArgandPagePalette p = {0};
    argand_page_palette_find(palette, &index);
    argand_page_palette_get(index, &p);
    const ArgandRgba ink = p.roles[ARGAND_PAGE_INK];
    char command[512];
    snprintf(command, sizeof command,
             "[{\"op\": \"panel\", \"id\": \"screen\", \"fill\": \"#%06x\"},"
             " {\"op\": \"place\", \"pack\": \"%s\", \"component\": \"%s\", \"id\": \"c\", \"parent\": \"screen\", \"palette\": \"%s\"}]",
             (unsigned)rgb(ink), pack, component, palette);
    int drawn = -1;
    uint32_t seen[8];
    const ArgandFrame *frame;
    if (argand_scene_command(scene, (ArgandByteView){command, strlen(command)}) ||
        argand_scene_advance(scene, (ArgandTimeUs)at_us, ARGAND_MOTION_FULL) ||
        argand_scene_render(scene, (ArgandCellSize){(uint32_t)w, (uint32_t)h}, &frame)) {
        fprintf(stderr, "%s/%s in %s: %s\n", pack, component, palette, argand_scene_error(scene));
    } else {
        drawn = 0;
        out->count = (size_t)w * (size_t)h * 3;
        out->cells = calloc(out->count, sizeof *out->cells);
        size_t k = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                ArgandCellView cell;
                if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) continue;
                const uint32_t glyph = cell.glyph.count ? (uint32_t)(unsigned char)cell.glyph.data[0] | (uint32_t)cell.glyph.count << 8 : 32;
                out->cells[k++] = glyph;
                out->cells[k++] = rgb(cell.style.foreground);
                out->cells[k++] = rgb(cell.style.background);
                if (glyph != 32) ++out->glyphs;
                {
                    size_t g = 0;
                    const uint32_t bg = rgb(cell.style.background);
                    for (; g < 8 && g < (size_t)out->grounds && seen[g] != bg; g++) {}
                    if (g == (size_t)out->grounds && out->grounds < 8) seen[out->grounds++] = bg;
                }
                const bool blank = (glyph == 32 || (cell.glyph.count == 1 && cell.glyph.data[0] == ' ')) && rgb(cell.style.background) == rgb(ink);
                drawn += !blank;
            }
    }
    argand_scene_destroy(scene);
    return drawn;
}

/* The cells of a frame as text, or NULL. */
static char *cells_of(const ArgandFrame *frame, int w, int h)
{
    char *out = calloc((size_t)w * (size_t)h, 24);
    size_t n = 0;
    for (int y = 0; out && y < h; y++)
        for (int x = 0; x < w; x++) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) continue;
            n += (size_t)snprintf(out + n, 24, "%.*s%06x%06x|", (int)(cell.glyph.count < 4 ? cell.glyph.count : 4), cell.glyph.data,
                                  (unsigned)rgb(cell.style.foreground), (unsigned)rgb(cell.style.background));
        }
    return out;
}

/* Apply a component to a host element of each kind it names: the host's frame must change. */
static int apply_targets(const char *text, size_t length, const char *file, const ArgandJson *j, uint32_t c, const char *pack, const char *component)
{
    static const struct { const char *op, *host; } hosts[] = {
        {"backdrop", "{\"op\": \"backdrop\", \"id\": \"host\", \"frameUs\": 33000, \"layers\": [{\"kind\": \"stars\", \"stars\": {\"sky\": \"source\"}}],"
                     " \"view\": {\"background\": \"#0c0d16\", \"fovDegrees\": 70, \"nearDepth\": 0.1, \"farDepth\": 1000}}"},
        {"layer-view", "{\"op\": \"layer-view\", \"id\": \"host\", \"background\": \"#0c0d16\", \"frameUs\": 33000,"
                       " \"backdrop\": [{\"kind\": \"stars\", \"stars\": {\"source\": \"lattice\", \"cellSize\": 14, \"radius\": 70, \"perCell\": 2, \"output\": \"dots\"}}],"
                       " \"view\": {\"background\": \"#0c0d16\", \"fovDegrees\": 80, \"nearDepth\": 0.2, \"farDepth\": 200}}"},
        {"model-view", "[{\"op\": \"mesh\", \"id\": \"m\", \"obj\": \"v 0 1 0\\nv 1 0 1\\nv 1 0 -1\\nv -1 0 0\\nf 1 2 3\\nf 1 3 4\\nf 1 4 2\\nf 2 4 3\\n\"},"
                       " {\"op\": \"model-view\", \"id\": \"host\", \"mesh\": \"m\", \"distance\": 4.4, \"tint\": \"#69a9a5\", \"frameUs\": 33000,"
                       "  \"azimuth\": {\"expression\": {\"multiply\": [{\"time\": \"s\"}, 0.4]}}}]"},
    };
    int applied = 0;
    const uint32_t targets = argand_json_field(j, c, "targets");
    for (size_t i = 0; i < sizeof hosts / sizeof *hosts; i++) {
        if (argand_json_field(j, targets, hosts[i].op) == ARGAND_JSON_NONE) continue;
        ArgandScene *plain = new_scene(text, length, file);
        const ArgandFrame *before;
        char *still = NULL;
        if (plain && !argand_scene_command(plain, (ArgandByteView){hosts[i].host, strlen(hosts[i].host)}) && !argand_scene_advance(plain, 2000000, ARGAND_MOTION_FULL) &&
            !argand_scene_render(plain, (ArgandCellSize){60, 16}, &before))
            still = cells_of(before, 60, 16);
        argand_scene_destroy(plain);
        ArgandScene *scene = new_scene(text, length, file);
        char command[256];
        snprintf(command, sizeof command, "{\"op\": \"place\", \"pack\": \"%s\", \"component\": \"%s\", \"target\": \"host\", \"palette\": \"ember\"}", pack, component);
        const ArgandFrame *frame;
        const bool ok = scene && !argand_scene_command(scene, (ArgandByteView){hosts[i].host, strlen(hosts[i].host)}) &&
                        !argand_scene_command(scene, (ArgandByteView){command, strlen(command)}) && !argand_scene_advance(scene, 2000000, ARGAND_MOTION_FULL) &&
                        !argand_scene_render(scene, (ArgandCellSize){60, 16}, &frame);
        if (!ok) { ++failures; fprintf(stderr, "%s/%s on a %s: %s\n", pack, component, hosts[i].op, scene ? argand_scene_error(scene) : "no scene"); }
        else {
            char *moved = cells_of(frame, 60, 16);
            if (!still || !moved || !strcmp(still, moved)) { ++failures; fprintf(stderr, "%s/%s does not change a %s\n", pack, component, hosts[i].op); }
            else ++applied;
            free(moved);
        }
        free(still);
        argand_scene_destroy(scene);
    }
    return applied;
}

/* What a component is made of: itself, or, for one made from another in the same pack (format 2), the first of its
 * chain that has commands of its own. */
static uint32_t body_of(const ArgandJson *j, uint32_t list, uint32_t c)
{
    for (int step = 0; step < 64 && argand_json_field(j, c, "commands") == ARGAND_JSON_NONE; step++) {
        const uint32_t base = argand_json_field(j, c, "base");
        if (base == ARGAND_JSON_NONE || argand_json_field(j, base, "pack") != ARGAND_JSON_NONE) break;
        uint32_t next = ARGAND_JSON_NONE;
        for (uint32_t k = argand_json_first(j, list); k != ARGAND_JSON_NONE && next == ARGAND_JSON_NONE; k = argand_json_after(j, list, k))
            if (argand_json_equal(j, argand_json_field(j, k, "name"), j, argand_json_field(j, base, "component"))) next = k;
        if (next == ARGAND_JSON_NONE) break;
        c = next;
    }
    return c;
}

/* Does the component's own text say it moves: an expression, a transition, an effect, a reveal, an emitter, a frame interval. */
static bool says_it_moves(const ArgandJson *j, uint32_t c)
{
    static const char *const words[] = {"\"expression\"", "\"transition\"", "\"effect\"", "\"reveal\"", "\"emitter\"", "\"frameUs\"",
                                        "\"repaintUs\"", "\"paintHook\"", "\"flight\""};
    if (argand_json_field(j, c, "hidden") != ARGAND_JSON_NONE) return false; /* waits for a rule's event */
    const ArgandByteView span = argand_json_span(j, argand_json_field(j, c, "commands"));
    for (size_t k = 0; k < sizeof words / sizeof *words; k++) {
        const size_t n = strlen(words[k]);
        for (size_t at = 0; at + n <= span.count; at++)
            if (!memcmp((const char *)span.data + at, words[k], n)) return true;
    }
    return false;
}

/* The exhibit-pack checks: see the head of this file. */
static void check_exhibit_pack(const ArgandJson *j, uint32_t list, const char *file, const char *pack_title)
{
    enum { NAMES_MAX = 128 };
    static char names[NAMES_MAX][64];
    int count = 0, wholes = 0, sections = 0, pieces = 0;
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c)) {
        if (count == NAMES_MAX) { ++failures; fprintf(stderr, "%s: more than %d entries\n", file, NAMES_MAX); return; }
        argand_json_string(j, argand_json_field(j, c, "name"), names[count++], sizeof names[0], NULL);
    }
    /* "Exhibit: Signal desk" -> "Signal desk exhibit" must be in every description. */
    char exhibit[100];
    snprintf(exhibit, sizeof exhibit, "%s exhibit", strncmp(pack_title, "Exhibit: ", 9) ? pack_title : pack_title + 9);
    int at = 0;
    for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c), ++at) {
        const char *name = names[at];
        char description[512];
        argand_json_string(j, argand_json_field(j, c, "description"), description, sizeof description, NULL);
        const bool is_whole = !strncmp(name, "whole-", 6), is_section = !strncmp(name, "section-", 8), is_piece = !strncmp(name, "piece-", 6);
        wholes += is_whole;
        sections += is_section;
        pieces += is_piece;
        if (!is_whole && !is_section && !is_piece) { ++failures; fprintf(stderr, "%s/%s: not named whole-, section- or piece-\n", file, name); }
        if (!strstr(description, exhibit)) { ++failures; fprintf(stderr, "%s/%s: its description does not name the exhibit (%s)\n", file, name, exhibit); }
        if (!strstr(description, "Element: ")) { ++failures; fprintf(stderr, "%s/%s: its description names no element\n", file, name); }
        const char *chain = strstr(description, "Part of: ");
        if (is_whole) {
            if (chain) { ++failures; fprintf(stderr, "%s/%s: the whole is part of something\n", file, name); }
            continue;
        }
        if (!chain) { ++failures; fprintf(stderr, "%s/%s: it names no entry it is part of\n", file, name); continue; }
        /* "Part of: whole-screen > section-board." : every name is an entry of this pack, the first is the whole. */
        chain += 9;
        int link = 0;
        while (*chain && *chain != '.') {
            char part[64];
            size_t n = 0;
            while (chain[n] && chain[n] != ' ' && chain[n] != '.' && n + 1 < sizeof part) { part[n] = chain[n]; ++n; }
            part[n] = 0;
            bool found = false;
            for (int k = 0; k < count; k++) found |= !strcmp(names[k], part) && strcmp(part, name);
            if (!found) { ++failures; fprintf(stderr, "%s/%s: part of %s, which is no other entry of the pack\n", file, name, part); }
            if (!link++ && strcmp(part, "whole-screen")) { ++failures; fprintf(stderr, "%s/%s: its chain begins at %s, not the whole\n", file, name, part); }
            chain += n;
            if (!strncmp(chain, " > ", 3)) chain += 3;
        }
    }
    if (wholes != 1 || sections < 2 || pieces < 3) {
        ++failures;
        fprintf(stderr, "%s: %d wholes, %d sections, %d pieces (needs 1, 2 or more, 3 or more)\n", file, wholes, sections, pieces);
    }
    printf("             %d whole, %d sections, %d pieces\n", wholes, sections, pieces);
}

int main(void)
{
    char *texts[PACK_COUNT];
    size_t lengths[PACK_COUNT];
    for (int i = 0; i < PACK_COUNT; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s.json", ARGAND_PACKS_DIR, pack_files[i]);
        texts[i] = slurp(path, &lengths[i]);
        if (!texts[i]) { fprintf(stderr, "cannot read %s\n", path); return 1; }
    }
    int components = 0, placements = 0, applied = 0, inked = 0;
    for (int i = 0; i < PACK_COUNT; i++) {
        ArgandJson *j;
        const ArgandJsonLimits limits = {.bytes = 16u << 20, .tokens = 1u << 21, .depth = 40};
        if (argand_json_parse(NULL, (ArgandByteView){texts[i], lengths[i]}, &limits, &j, NULL)) { ++failures; continue; }
        char pack[64], title[96];
        argand_json_string(j, argand_json_field(j, 0, "name"), pack, sizeof pack, NULL);
        argand_json_string(j, argand_json_field(j, 0, "title"), title, sizeof title, NULL);
        const uint32_t list = argand_json_field(j, 0, "components");
        int here = 0;
        for (uint32_t c = argand_json_first(j, list); c != ARGAND_JSON_NONE; c = argand_json_after(j, list, c)) {
            char name[64];
            argand_json_string(j, argand_json_field(j, c, "name"), name, sizeof name, NULL);
            ++components;
            ++here;
            /* A component made from another takes what it does not say from the one it is made from. */
            const uint32_t body = body_of(j, list, c);
            uint32_t preview = argand_json_field(j, c, "preview");
            if (preview == ARGAND_JSON_NONE && argand_json_field(j, c, "size") == ARGAND_JSON_NONE) preview = argand_json_field(j, body, "preview");
            uint32_t size = argand_json_field(j, preview, "size");
            if (size == ARGAND_JSON_NONE) size = argand_json_field(j, c, "size");
            if (size == ARGAND_JSON_NONE) size = argand_json_field(j, body, "size");
            const int w = (int)argand_json_token(j, size + 1)->number, h = (int)argand_json_token(j, size + 2)->number;
            const uint32_t at = argand_json_field(j, preview, "atUs");
            const double at_us = at == ARGAND_JSON_NONE ? 1500000.0 : argand_json_token(j, at)->number;
            if (argand_json_field(j, body_of(j, list, c), "commands") != ARGAND_JSON_NONE) {
                Frame frames[8] = {{0, NULL, 0, 0}};
                bool inks_differ = false;
                for (size_t p = 0; p < argand_page_palette_count() && p < 8; p++) {
                    ArgandPagePalette palette;
                    argand_page_palette_get(p, &palette);
                    const int drawn = place(texts[i], lengths[i], pack_files[i], pack, name, palette.name, w, h, at_us, &frames[p]);
                    if (drawn <= 0) { ++failures; fprintf(stderr, "%s/%s in %s draws %d cells\n", pack, name, palette.name, drawn); }
                    else ++placements;
                    /* Re-themed beyond its ground: some glyph's ink differs from velvet's. */
                    if (p && frames[0].cells && frames[p].cells && !inks_differ)
                        for (size_t k = 0; k + 2 < frames[0].count && !inks_differ; k += 3)
                            inks_differ = frames[0].cells[k] != 32 && frames[0].cells[k] == frames[p].cells[k] && frames[0].cells[k + 1] != frames[p].cells[k + 1];
                    if (p && frames[0].cells && frames[p].cells && !memcmp(frames[0].cells, frames[p].cells, frames[0].count * sizeof *frames[0].cells)) {
                        ++failures;
                        fprintf(stderr, "%s/%s draws the same in velvet and %s\n", pack, name, palette.name);
                    }
                }
                /* The preview moment shows more than a background: glyphs, or a field of several grounds. */
                if (frames[0].cells && frames[0].glyphs < 1 && frames[0].grounds < 4) {
                    ++failures;
                    fprintf(stderr, "%s/%s: its preview moment shows only a background\n", pack, name);
                }
                /* A second and a third moment place without error, and an entry that says it moves differs between the early moment and the preview moment. */
                {
                    Frame early = {0, NULL, 0, 0}, late = {0, NULL, 0, 0};
                    const int d1 = place(texts[i], lengths[i], pack_files[i], pack, name, "velvet", w, h, at_us > 600000 ? 400000 : at_us / 2, &early);
                    const int d2 = place(texts[i], lengths[i], pack_files[i], pack, name, "velvet", w, h, at_us + 1234567.0, &late);
                    /* An arrival may begin empty (0 cells); neither moment may be refused. */
                    if (d1 < 0 || d2 <= 0) { ++failures; fprintf(stderr, "%s/%s: draws %d cells at an early moment and %d at a later one\n", pack, name, d1, d2); }
                    else if (frames[0].cells && early.cells && late.cells && says_it_moves(j, body_of(j, list, c)) &&
                             !memcmp(frames[0].cells, early.cells, frames[0].count * sizeof *early.cells) &&
                             !memcmp(frames[0].cells, late.cells, frames[0].count * sizeof *late.cells)) {
                        ++failures;
                        fprintf(stderr, "%s/%s moves by its own text but its frame is the same at three moments\n", pack, name);
                    }
                    free(early.cells);
                    free(late.cells);
                }
                for (int p = 0; p < 8; p++) free(frames[p].cells);
                if (inks_differ) ++inked;
                else printf("  ground only: %s/%s\n", pack, name);
            }
            applied += apply_targets(texts[i], lengths[i], pack_files[i], j, c, pack, name);
        }
        printf("%-12s %3d components\n", pack, here);
        if (!strncmp(pack_files[i], "exhibit_", 8)) check_exhibit_pack(j, list, pack_files[i], title);
        argand_json_destroy(j);
    }
    printf("%d components, %d placements in 8 palettes, %d whose glyphs take the palette's inks (the rest only its ground), %d applied to a host, %d failures\n",
           components, placements, inked, applied, failures);
    CHECK(components >= 100);
    CHECK(components <= STUDIO_ITEMS_MAX);
    for (int i = 0; i < PACK_COUNT; i++) free(texts[i]);
    return failures ? 1 : 0;
}
