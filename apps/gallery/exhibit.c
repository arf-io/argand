#include "exhibit.h"

#include <argand/content.h>
#include <argand/page_palette.h>
#include <argand/scene_graph.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double spent[3];
static unsigned long calls;
static double clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
void exhibit_profile(void)
{
    if (calls) fprintf(stderr, "exhibits: %lu advances; feed %.3f ms, advance %.3f ms, render %.3f ms each\n", calls,
                       spent[0] / calls, spent[1] / calls, spent[2] / calls);
}

const char *const language_names[LANG_COUNT] = {"C", "Rust", "Go", "Python", "TypeScript", "WASM"};

/* The array a document keeps under "steps", as a view into its text. */
static ArgandByteView document_steps(const char *document)
{
    const char *at = strstr(document, "\"steps\"");
    if (!at) return (ArgandByteView){0};
    at = strchr(at, '[');
    if (!at) return (ArgandByteView){0};
    int depth = 0;
    bool string = false;
    for (const char *p = at; *p; ++p) {
        if (string) {
            if (*p == '\\' && p[1]) ++p;
            else if (*p == '"') string = false;
        } else if (*p == '"') string = true;
        else if (*p == '[' || *p == '{') ++depth;
        else if ((*p == ']' || *p == '}') && --depth == 0) return (ArgandByteView){at, (size_t)(p - at) + 1};
    }
    return (ArgandByteView){0};
}

static void fail(Exhibit *exhibit, const char *what)
{
    exhibit->failed = true;
    snprintf(exhibit->error, sizeof exhibit->error, "%s: %s", what, exhibit->scene ? argand_scene_error(exhibit->scene) : "no scene");
    if (getenv("ARGAND_KIT_TRACE")) fprintf(stderr, "exhibit %s: %s\n", exhibit->spec->id, exhibit->error);
}

bool exhibit_open(Exhibit *exhibit, const ExhibitSpec *spec)
{
    memset(exhibit, 0, sizeof *exhibit);
    exhibit->spec = spec;
    if (argand_scene_create(NULL, NULL, &exhibit->scene) != ARGAND_RESULT_OK) { fail(exhibit, "create"); return false; }
    argand_scene_register_stock(exhibit->scene);
    argand_scene_register_graph(exhibit->scene);
    argand_scene_register_spatial(exhibit->scene);
    argand_scene_register_simulation(exhibit->scene);
    (void)argand_scene_set_shader_painter(exhibit->scene, argand_kit_app_painter());
    if (spec->open) spec->open(exhibit);
    const ArgandByteView steps = document_steps(spec->document);
    if (!steps.count || argand_scene_command(exhibit->scene, steps) != ARGAND_RESULT_OK) { fail(exhibit, "document"); return false; }
    return true;
}

void exhibit_close(Exhibit *exhibit)
{
    if (exhibit->spec && exhibit->spec->close) exhibit->spec->close(exhibit);
    if (exhibit->scene) argand_scene_destroy(exhibit->scene);
    argand_color_map_destroy(exhibit->colors);
    argand_frame_destroy(exhibit->still);
    free(exhibit->words);
    for (int i = 0; i < 3; ++i) spent[i] += exhibit->spent[i];
    calls += exhibit->advances;
    memset(exhibit, 0, sizeof *exhibit);
}

bool exhibit_command(Exhibit *exhibit, const char *format, ...)
{
    enum { ROOM = 65536 };
    if (!exhibit->words) exhibit->words = malloc(ROOM);
    if (!exhibit->words) return false;
    char *const buffer = exhibit->words;
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(buffer, ROOM, format, args);
    va_end(args);
    if (count < 0 || count >= ROOM || !exhibit->scene) return false;
    const ArgandByteView command = {buffer, (size_t)count};
    if (argand_scene_command(exhibit->scene, command) == ARGAND_RESULT_OK) return true;
    snprintf(exhibit->error, sizeof exhibit->error, "%s", argand_scene_error(exhibit->scene));
    if (getenv("ARGAND_KIT_TRACE")) fprintf(stderr, "exhibit %s: %s\n  %.200s\n", exhibit->spec->id, exhibit->error, buffer);
    return false;
}

bool exhibit_show(Exhibit *exhibit, const ArgandPagePalette *palette, ArgandGlyphStyle style)
{
    ArgandPagePalette made;
    ArgandColorMap *colors = NULL;
    if (!exhibit->scene || argand_page_palette_get((size_t)exhibit->spec->story, &made) != ARGAND_RESULT_OK) return false;
    if (palette && memcmp(made.roles, palette->roles, sizeof made.roles) && argand_color_map_story(NULL, &made, palette, &colors) != ARGAND_RESULT_OK) return false;
    ArgandTree *tree = argand_scene_tree(exhibit->scene);
    (void)argand_tree_set_glyph_style(tree, style);
    (void)argand_tree_set_color_map(tree, colors);
    argand_color_map_destroy(exhibit->colors);
    exhibit->colors = colors;
    return true;
}

const ArgandFrame *exhibit_shown(const Exhibit *exhibit) { return exhibit->away ? exhibit->still : exhibit->frame; }

ArgandFrame *exhibit_picture(const Exhibit *exhibit)
{
    if (!exhibit->frame || exhibit->failed) return NULL;
    const ArgandCellSize size = argand_frame_size(exhibit->frame);
    ArgandPlacedGlyph *cells = malloc(((size_t)size.columns * size.rows + 1) * sizeof *cells);
    ArgandFrame *picture = NULL;
    size_t count = 0;
    bool ok = cells != NULL;
    for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(exhibit->frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            if (!ok || (cell.glyph_columns && (cell.lead.x != x || cell.lead.y != y))) continue;
            cells[count++] = (ArgandPlacedGlyph){.position = {x, y}, .glyph = cell.glyph, .columns = cell.glyph_columns,
                                                 .style = cell.style, .owner = cell.owner};
        }
    if (ok && argand_frame_from_cells(NULL, size, cells, count, &picture) != ARGAND_RESULT_OK) picture = NULL;
    free(cells);
    return picture;
}

void exhibit_advance(Exhibit *exhibit, ArgandTimeUs now, ArgandCellSize size)
{
    if (!exhibit->scene || exhibit->failed) return;
    exhibit->still_fresh = false;
    if (!exhibit->started) { exhibit->born = now; exhibit->started = true; }
    const ArgandTimeUs local = now - exhibit->born;
    const double t0 = clock_ms();
    if (exhibit->spec->feed) exhibit->spec->feed(exhibit, local);
    const double t1 = clock_ms();
    if (argand_scene_advance(exhibit->scene, local, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) != ARGAND_RESULT_OK) {
        fail(exhibit, "advance");
        return;
    }
    const double t2 = clock_ms();
    if (size.columns < 8) size.columns = 8;
    if (size.rows < 4) size.rows = 4;
    if (argand_kit_scene_render(exhibit->scene, size, &exhibit->frame) != ARGAND_RESULT_OK) { fail(exhibit, "render"); return; }
    exhibit->spent[0] += t1 - t0; exhibit->spent[1] += t2 - t1; exhibit->spent[2] += clock_ms() - t2;
    ++exhibit->advances;
    exhibit->size = size;
}

bool exhibit_dispatch(Exhibit *exhibit, const ArgandEvent *event)
{
    if (!exhibit->scene || exhibit->failed) return false;
    if (exhibit->spec->input && exhibit->spec->input(exhibit, event)) return true;
    ArgandDispatchResult result = {0};
    const ArgandDispatchPolicy policy = {.traverse_focus = true};
    if (argand_scene_dispatch(exhibit->scene, event, (ArgandByteView){0}, &policy, &result) != ARGAND_RESULT_OK) return false;
    return result.consumed;
}
