/* Argand Stage: where the work is made.
 *
 *   argand-stage [project.argand.json]
 *   argand-stage --serve [PORT]         also in a browser
 *   argand-stage --starters             try every shelf material and report
 *   argand-stage --check-fields         check every option of the vocabulary has an editor
 *   argand-stage --check-looks          everything that can be placed has an example that shows it, and other looks
 *   argand-stage --check-packs          place, compare and apply every component of every pack
 *   argand-stage --check-examples [DIR] open every Gallery screen as an example (and export each into DIR)
 *   argand-stage --check-gallery CATALOGUE  open every sample the Gallery lists: its screens, then each catalogue entry
 *   argand-stage --check-submission FILE [--preview DIR]
 *                                          check a screen offered to the Gallery (submission.c)
 *   argand-stage --sample NAME          open a sample screen (operations, form, logs, playing, viewer, agent)
 *   argand-stage --library DIR          keep saved screens in DIR (also ARGAND_STUDIO_LIBRARY; the default
 *                                          is ${XDG_DATA_HOME:-$HOME/.local/share}/argand/studio/screens)
 *   argand-stage FILE --export DIR      write the applications and leave
 *   argand-stage --import SOURCE        open a program in C, Rust, Go, Python or TypeScript as a project
 *                                          (with --export DIR: convert it without opening) */
#include "connections.h"
#include "flow.h"
#include "studio.h"

#include <argand/scene_graph.h>
#include <argand/scene_project.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <argand/page_palette.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void frame(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    /* The colours of a screen are kept whole, but a terminal that says it shows fewer is sent fewer: said once. */
    static bool told;
    if (!told && !argand_kit_app_truecolor())
        studio_status(user, false, "This terminal shows fewer colours, so fewer are drawn. If it does show them all: F8, or --color truecolor.");
    told = true;
    studio_frame(user, now, size);
}

/* Cells in a rectangle of the stage frame that show something: a glyph, or a
 * background other than the screen's. */
int drawn_cells(const Studio *studio, int x0, int y0, int w, int h)
{
    if (!studio->frame) return 0;
    unsigned r, g, b;
    sscanf(studio->project.background + 1, "%2x%2x%2x", &r, &g, &b);
    int drawn = 0;
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            ArgandCellView cell;
            ArgandCellBackground background = {0};
            if (argand_frame_cell(studio->frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) continue;
            (void)argand_frame_background(studio->frame, (ArgandCellPoint){x, y}, &background);
            const bool glyph = cell.glyph.count && cell.style.foreground.alpha && !(cell.glyph.count == 1 && cell.glyph.data[0] == ' ');
            const ArgandRgba c = background.color;
            const bool fill = c.alpha && (abs(c.red - (int)r) + abs(c.green - (int)g) + abs(c.blue - (int)b) > 6);
            if (glyph || fill) ++drawn;
        }
    return drawn;
}

/* Everything that can be placed has an example that shows it, and other looks to choose from: the shelf, the packs, the
 * samples and the Gallery's screens. The exit status is whether one has none. */
static int check_looks(Studio *studio)
{
    const struct { BoardKind kind; const char *name; int count, least; } sorts[] = {
        {BOARD_STARTER, "shelf", starter_count(), 2}, {BOARD_PACK, "pack", pack_item_count(), 2},
        {BOARD_SAMPLE, "sample", json_sample_count(), 4}, {BOARD_EXAMPLE, "exhibit", example_count(), 4},
        {BOARD_COMPONENT, "component", catalog_count(), 0}};
    int all = 0, failed = 0;
    for (size_t k = 0; k < sizeof sorts / sizeof sorts[0]; ++k)
        for (int i = 0; i < sorts[k].count; ++i) {
            char title[96];
            const int found = board_check(sorts[k].kind, i, &studio->project, sorts[k].least, title, sizeof title);
            ++all;
            if (found >= sorts[k].least) continue;
            ++failed;
            if (found < 0) printf("%-8s %s shows nothing\n", sorts[k].name, title);
            else printf("%-8s %s has %d other looks\n", sorts[k].name, title, found);
        }
    printf("%d of %d things to place are without examples\n", failed, all);
    return failed != 0;
}

/* Place every starter on a scratch project and check it: the scene accepts
 * it, it draws something where it was put within its first seconds, the
 * document the project compiles to loads in a fresh scene, and the saved
 * project reads back to the same document. One line per starter; the exit
 * status is the number that failed (at most 1). */
static int check_starters(Studio *studio)
{
    int failed = 0;
    for (int i = 0; i < starter_count(); ++i) {
        const Starter *starter = starter_at(i);
        Project project;
        project_init(&project, "check", 96, 28, i % ARGAND_KIT_STORY_COUNT);
        Piece *piece = project_add(&project, starter->op, "{}", 2, 2, starter->w, starter->h);
        char *fields = starter_resolve(starter->fields, project.story, piece->id);
        piece_set_fields(piece, fields);
        free(fields);
        if (starter->commands) {
            char *parts = starter_resolve(starter->commands, project.story, piece->id);
            piece_set_parts(piece, parts);
            free(parts);
        }
        project_clear(&studio->project);
        studio->project = project;
        studio->scene_error[0] = 0;
        studio->playhead = 0.0;
        studio->playing = false;
        stage_rebuild(studio);
        if (studio->scene_error[0]) { ++failed; printf("refused  %-16s %-16s %s\n", starter->label, starter->op, studio->scene_error); continue; }
        int drawn = 0;
        static const double times[] = {0.3, 0.8, 1.5, 2.5, 4.0};
        for (int t = 0; t < 5; ++t) {
            studio->playhead = times[t];
            stage_update(studio, 0);
            const int n = drawn_cells(studio, 2, 2, starter->w, starter->h);
            if (n > drawn) drawn = n;
        }
        /* The document, in a scene of its own. */
        char *document = project_document(&studio->project), *steps = project_steps(&studio->project);
        ArgandScene *fresh = NULL;
        bool loads = steps && argand_scene_create(NULL, NULL, &fresh) == ARGAND_RESULT_OK;
        if (loads) {
            argand_scene_register_stock(fresh);
            argand_scene_register_graph(fresh);
            argand_scene_register_spatial(fresh);
            argand_scene_register_simulation(fresh);
            loads = argand_scene_command(fresh, (ArgandByteView){steps, strlen(steps)}) == ARGAND_RESULT_OK;
        }
        /* The project file, read back. */
        char *saved = project_save(&studio->project), error[120] = "";
        Project again = {0};
        bool round = saved && project_load(&again, saved, error, sizeof error);
        char *steps_again = round ? project_steps(&again) : NULL;
        round = round && steps_again && !strcmp(steps_again, steps);
        const int area = starter->w * starter->h;
        const bool ok = drawn > 0 && loads && round;
        if (!ok) ++failed;
        printf("%-8s %-16s %-16s %3d of %3d cells drawn%s%s\n", ok ? "ok" : "FAILED", starter->label, starter->op, drawn, area,
               loads ? "" : ", the document does not load", round ? "" : ", the saved project reads back differently");
        if (fresh) argand_scene_destroy(fresh);
        project_clear(&again);
        free(document); free(steps); free(saved); free(steps_again);
    }
    printf("%d of %d starters failed\n", failed, starter_count());
    /* Every element kind the scene knows is on the shelf, as a starter or a part of one. */
    int missing = 0;
    for (int i = 0; i < vocab_count(); ++i) {
        const Op *op = vocab_at(i);
        if (!op->element) continue;
        const char *where = NULL;
        char quoted[48];
        snprintf(quoted, sizeof quoted, "\"op\": \"%s\"", op->name);
        for (int k = 0; k < starter_count() && !where; ++k) {
            const Starter *starter = starter_at(k);
            if (!strcmp(starter->op, op->name)) where = starter->label;
            else if (starter->commands && strstr(starter->commands, quoted)) where = starter->label;
        }
        if (!where) { ++missing; printf("MISSING  %-16s is not under BUILD\n", op->name); }
        else if (strcmp(starter_at(0)->op, op->name)) printf("kind     %-16s %s\n", op->name, where);
    }
    printf("%d element kinds are not under BUILD\n", missing);
    if (missing) failed = 1;
    return failed ? 1 : 0;
}

/* ---- the component packs ------------------------------------------- */

static ArgandScene *full_scene(void)
{
    ArgandScene *scene = NULL;
    if (argand_scene_create(NULL, NULL, &scene) != ARGAND_RESULT_OK) return NULL;
    argand_scene_register_stock(scene);
    argand_scene_register_graph(scene);
    argand_scene_register_spatial(scene);
    argand_scene_register_simulation(scene);
    return scene;
}

/* The frame of a scene at a time, as text, to compare cell for cell. */
static char *frame_text(ArgandScene *scene, double seconds, int columns, int rows)
{
    const ArgandFrame *frame;
    if (argand_scene_advance(scene, (ArgandTimeUs)(seconds * 1e6), ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
        argand_kit_scene_render(scene, (ArgandCellSize){(uint32_t)columns, (uint32_t)rows}, &frame) != ARGAND_RESULT_OK) return NULL;
    SjBuffer out = {0};
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) continue;
            sj_put(&out, cell.glyph.data ? cell.glyph.data : "", cell.glyph.count);
            sj_printf(&out, "%02x%02x%02x%02x%02x%02x|", cell.style.foreground.red, cell.style.foreground.green, cell.style.foreground.blue,
                      cell.style.background.red, cell.style.background.green, cell.style.background.blue);
        }
    return sj_take(&out);
}

/* Every component of every pack, through Argand Stage: placed in two palettes
 * (refused is a failure), drawing in its box within four seconds, drawing
 * cell for cell what the scene's own place op draws in the same screen,
 * reading back from the saved project the same, and, for a component that
 * applies to a backdrop, a layer view or a model view, applied to one. */
static int check_packs(Studio *studio)
{
    int failed = 0, placed = 0, applied = 0, components = 0, rules_compared = 0, previews = 0;
    const int count = pack_item_count();
    for (int i = 0; i < count; ++i) {
        const PackItem *item = pack_item(i);
        ++components;
        bool ok = true;
        char problem[400] = "";
        int drawn_most = 0;
        for (int pass = 0; pass < 2 && ok; ++pass) {
            const int story = pass ? (i + 3) % ARGAND_KIT_STORY_COUNT : i % ARGAND_KIT_STORY_COUNT;
            project_clear(&studio->project);
            project_init(&studio->project, "check", 120, 40, story);
            studio->selected = studio->resource = -1;
            studio->view_cols = studio->view_rows = 0;
            studio->pan_x = studio->pan_y = 0;
            studio->playhead = 0.0;
            studio->playing = false;
            studio->status[0] = studio->scene_error[0] = 0;
            stage_rebuild(studio);
            if (!pack_place(studio, i, false)) { ok = false; snprintf(problem, sizeof problem, "refused: %s", studio->status); break; }
            ++placed;
            const Piece *piece = &studio->project.pieces[studio->selected];
            for (double t = 0.3; t <= 4.0; t += 0.9) {
                studio->playhead = t;
                stage_update(studio, 0);
                const int n = drawn_cells(studio, piece->x, piece->y, piece->w, piece->h);
                if (n > drawn_most) drawn_most = n;
            }
            /* The same screen with the piece made by the place op instead. */
            Project bare = {0};
            project_copy(&bare, &studio->project);
            while (bare.count) project_remove(&bare, 0);
            char *with = project_steps(&studio->project), *without = project_steps(&bare), *slot = piece_slot(piece);
            project_clear(&bare);
            ArgandPagePalette palette;
            argand_page_palette_get((size_t)story, &palette);
            SjBuffer other = {0};
            if (without) sj_put(&other, without, strlen(without) - 1);
            sj_printf(&other, ",%s,{\"op\":\"place\",\"pack\":\"%s\",\"component\":\"%s\",\"id\":\"%s\",\"parent\":\"%s__at\",\"palette\":\"%s\"}]",
                      slot ? slot : "{}", item->pack, item->name, piece->id, piece->id, palette.name);
            char *placed_steps = sj_take(&other);
            ArgandScene *a = full_scene(), *b = full_scene();
            const char *document = pack_document(item->pack);
            const bool built = a && b && with && placed_steps && document &&
                               argand_scene_command(a, (ArgandByteView){with, strlen(with)}) == ARGAND_RESULT_OK &&
                               argand_scene_register_pack(b, (ArgandByteView){document, strlen(document)}) == ARGAND_RESULT_OK &&
                               argand_scene_command(b, (ArgandByteView){placed_steps, strlen(placed_steps)}) == ARGAND_RESULT_OK;
            if (!built) { ok = false; snprintf(problem, sizeof problem, "the place op: %s", b ? argand_scene_error(b) : "no scene"); }
            for (double t = 0.5; built && ok && t <= 3.0; t += 1.25) {
                char *x = frame_text(a, t, 120, 40), *y = frame_text(b, t, 120, 40);
                if (!x || !y || strcmp(x, y)) { ok = false; snprintf(problem, sizeof problem, "Argand Stage's frame differs from the place op's at %.2f s", t); }
                free(x); free(y);
            }
            /* Each rule's event, sent to both: the screens must answer it the same way, rule by rule. */
            for (int r = 0; built && ok && piece->data; ++r) {
                char path[24], source[64] = "", when[48] = "";
                snprintf(path, sizeof path, "rules.%d", r);
                char *rule = sj_get(piece->data, path);
                if (!rule) break;
                char *v = sj_get(rule, "source");
                if (!v || !sj_string(v, source, sizeof source)) snprintf(source, sizeof source, "%s", piece->id);
                free(v);
                v = sj_get(rule, "when");
                if (!v || !sj_string(v, when, sizeof when)) snprintf(when, sizeof when, "activated");
                free(v);
                free(rule);
                char event[256];
                snprintf(event, sizeof event, "{\"op\":\"emit-intent\",\"event\":\"/element/%s/%s\",\"value\":1}", source, when);
                const double t = 3.2 + 0.1 * r;
                /* Both take the event, or both refuse it (a rule acting on a part that is gone), and then draw the same. */
                const bool took_a = argand_scene_command(a, (ArgandByteView){event, strlen(event)}) == ARGAND_RESULT_OK;
                const bool took_b = argand_scene_command(b, (ArgandByteView){event, strlen(event)}) == ARGAND_RESULT_OK;
                const bool sent = took_a == took_b;
                char *x = sent ? frame_text(a, t, 120, 40) : NULL, *y = sent ? frame_text(b, t, 120, 40) : NULL;
                if (!x || !y || strcmp(x, y)) {
                    ok = false;
                    snprintf(problem, sizeof problem, "after the event of rule %d (%s %s) the screens differ", r, source, when);
                    if (getenv("ARGAND_PACKS_DEBUG")) printf("ERRORS sent=%d a=[%s] b=[%s]\n", sent, argand_scene_error(a), argand_scene_error(b));
                    if (getenv("ARGAND_PACKS_DEBUG") && x && y) {
                        char *steps_a = project_steps(&studio->project);
                        printf("STUDIO %s\n", steps_a ? steps_a : "");
                        free(steps_a);
                        ArgandJsonWriter *w;
                        if (argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK) {
                            if (argand_scene_info(a, w) == ARGAND_RESULT_OK) printf("INFO A %.*s\n", (int)argand_json_writer_view(w).count, argand_json_writer_view(w).data);
                            if (argand_scene_info(b, w) == ARGAND_RESULT_OK) printf("INFO B %.*s\n", (int)argand_json_writer_view(w).count, argand_json_writer_view(w).data);
                            argand_json_writer_destroy(w);
                        }
                    }
                }
                else ++rules_compared;
                free(x); free(y);
            }
            if (a) argand_scene_destroy(a);
            if (b) argand_scene_destroy(b);
            /* The preview the packs sheet shows: the place op in a scene of its own, at two times. */
            char why[200] = "";
            const ArgandFrame *first = pack_preview(i, story, 1000, why, sizeof why);
            const ArgandFrame *later = first ? pack_preview(i, story, 1000 + (ArgandTimeUs)(item->at * 1e6), why, sizeof why) : NULL;
            if (ok && (!first || !later)) { ok = false; snprintf(problem, sizeof problem, "the preview: %s", why[0] ? why : "no frame"); }
            else if (ok) ++previews;
            free(with); free(without); free(slot); free(placed_steps);
            /* The saved project reads back the same. */
            char *saved = project_save(&studio->project), error[120] = "";
            Project again = {0};
            char *steps = project_steps(&studio->project);
            const bool round = saved && project_load(&again, saved, error, sizeof error);
            char *steps_again = round ? project_steps(&again) : NULL;
            if (ok && (!round || !steps_again || !steps || strcmp(steps, steps_again))) { ok = false; snprintf(problem, sizeof problem, "the saved project reads back differently"); }
            project_clear(&again);
            free(saved); free(steps); free(steps_again);
            /* Applied: onto the piece just placed when it is of a kind the component takes, and onto a host of every other kind. */
            static const char *const hosts[][2] = {{"layer-view", "Layer field"}, {"model-view", "Model"}};
            if (ok && pass == 0 && item->targets[0]) {
                if (pack_applies(item, piece->op)) {
                    if (pack_place(studio, i, true)) ++applied;
                    else { ok = false; snprintf(problem, sizeof problem, "applied to its own %s: %s", piece->op, studio->status); }
                }
                for (size_t h = 0; ok && h < sizeof hosts / sizeof hosts[0]; ++h) {
                    if (!pack_applies(item, hosts[h][0])) continue;
                    int starter = -1;
                    for (int k = 0; k < starter_count(); ++k) if (!strcmp(starter_at(k)->label, hosts[h][1])) starter = k;
                    const Starter *host = starter_at(starter);
                    if (!host) continue;
                    Piece *made = project_add(&studio->project, host->op, "{}", 0, 0, host->w, host->h);
                    char *fields = made ? starter_resolve(host->fields, studio->project.story, made->id) : NULL;
                    if (fields) piece_set_fields(made, fields);
                    free(fields);
                    if (made && host->commands) {
                        char *parts = starter_resolve(host->commands, studio->project.story, made->id);
                        piece_set_parts(made, parts);
                        free(parts);
                    }
                    studio->selected = studio->project.count - 1;
                    stage_rebuild(studio);
                    char *before = sj_dup(studio->project.pieces[studio->selected].fields);
                    if (!pack_place(studio, i, true)) { ok = false; snprintf(problem, sizeof problem, "applied to a %s: %s", hosts[h][0], studio->status); }
                    else if (before && !strcmp(before, studio->project.pieces[studio->selected].fields)) { ok = false; snprintf(problem, sizeof problem, "applied to a %s, nothing changed", hosts[h][0]); }
                    else ++applied;
                    free(before);
                }
            }
        }
        if (ok && drawn_most == 0) { ok = false; snprintf(problem, sizeof problem, "draws nothing in its box"); }
        if (!ok) ++failed;
        printf("%-8s %-12s %-26s %4d cells%s%s\n", ok ? "ok" : "FAILED", item->pack, item->name, drawn_most, ok ? "" : "  ", problem);
    }
    /* How many components with rules one screen holds: each rule is a scene trigger, and a scene made with stock options holds 32. */
    project_clear(&studio->project);
    project_init(&studio->project, "check", 240, 120, 0);
    studio->selected = -1;
    studio->view_cols = studio->view_rows = 0;
    stage_rebuild(studio);
    int together = 0, with_rules = 0, rules_together = 0;
    char refusal[240] = "";
    for (int i = 0; i < count; ++i) {
        const PackItem *item = pack_item(i);
        if (!item->rules) continue;
        ++with_rules;
        studio->pan_x = (together % 6) * 40;
        studio->pan_y = (together / 6) * 12;
        studio->selected = -1;
        if (!refusal[0] && pack_place(studio, i, false)) { ++together; rules_together += item->rules; }
        else if (!refusal[0]) snprintf(refusal, sizeof refusal, "%s", studio->status);
    }
    printf("one screen holds %d of the %d components with rules (%d rules)%s%s\n", together, with_rules, rules_together,
           refusal[0] ? "; the next is refused: " : "", refusal);
    studio->pan_x = studio->pan_y = 0;
    printf("%d components in %d packs: %d placed (two palettes each), %d previews drawn, %d rules answered alike, "
           "%d applied to a backdrop, layer view or model view; %d failed\n",
           components, pack_group_count(), placed, previews, rules_compared, applied, failed);
    project_clear(&studio->project);
    studio->selected = -1;
    return failed || !components ? 1 : 0;
}

/* ---- the Gallery's screens -------------------------------------------- */

/* What was just opened plays: the scene takes it (with a feed's formulas), and at each moment nothing is refused,
 * not by the scene nor by a feed, and there is a frame; it draws at least a row's worth of cells; and its saved
 * project reads back to the same steps with the same feed. False with the problem. */
static bool plays_and_keeps(Studio *studio, const double *moments, int count, const char *feed, int *drawn, char *problem,
                            size_t capacity)
{
    *drawn = 0;
    studio->playhead = 0.0;
    stage_rebuild(studio);
    if (studio->scene_error[0]) { snprintf(problem, capacity, "refused: %s", studio->scene_error); return false; }
    for (int k = 0; k < count; ++k) {
        studio->playhead = moments[k];
        stage_update(studio, 0);
        if (studio->scene_error[0]) { snprintf(problem, capacity, "refused at %.2f s: %s", moments[k], studio->scene_error); return false; }
        if (studio->example && example_feed_error(studio->example)[0]) {
            snprintf(problem, capacity, "its feed was refused at %.2f s: %s", moments[k], example_feed_error(studio->example));
            return false;
        }
        if (!studio->frame) { snprintf(problem, capacity, "no frame at %.2f s", moments[k]); return false; }
    }
    *drawn = drawn_cells(studio, 0, 0, studio->project.columns, studio->project.rows);
    if (*drawn < studio->project.columns) { snprintf(problem, capacity, "draws only %d cells", *drawn); return false; }
    char *saved = project_save(&studio->project), error[160] = "";
    Project again = {0};
    char *steps = project_steps(&studio->project);
    const bool round = saved && project_load(&again, saved, error, sizeof error);
    char *steps_again = round ? project_steps(&again) : NULL;
    const bool same = round && steps_again && steps && !strcmp(steps, steps_again) && !strcmp(again.feed, feed);
    project_clear(&again);
    free(saved); free(steps); free(steps_again);
    if (!round) snprintf(problem, capacity, "the saved project does not read back: %s", saved ? error : "it was not saved");
    else if (!same) snprintf(problem, capacity, "the saved project reads back differently");
    return same;
}

/* Four seconds, a quarter of a second apart: how long a Gallery screen is played. */
static int screen_moments(double *moments)
{
    int n = 0;
    for (int k = 0; k <= 16; ++k) moments[n++] = k * 0.25;
    return n;
}

/* Every Gallery screen opened as an Argand Stage example: the scene takes it with
 * its feed's formulas, its feed's commands are taken while it plays four
 * seconds, it draws, its saved project reads back the same and keeps its
 * feed, and its export writes. One line each; a refused command fails. */
static int check_examples(Studio *studio, const char *export_root)
{
    int failed = 0;
    const int first = sample_count() - example_count();
    double moments[17];
    const int count = screen_moments(moments);
    for (int i = 0; i < example_count(); ++i) {
        char id[48], title[96], line[400], problem[300] = "";
        example_info(i, id, sizeof id, title, sizeof title, line, sizeof line);
        studio->scene_error[0] = studio->status[0] = 0;
        studio->feeds_failed = false;
        int drawn = 0;
        bool ok = studio_open_sample(studio, first + i);
        if (!ok) snprintf(problem, sizeof problem, "%s", studio->status);
        if (ok) ok = plays_and_keeps(studio, moments, count, id, &drawn, problem, sizeof problem);
        const int parts = ok && studio->project.count ? studio->project.pieces[0].part_count : 0;
        if (ok && export_root) {
            char directory[700], message[900];
            snprintf(directory, sizeof directory, "%s/%s", export_root, id);
            if (!codegen_export(&studio->project, directory, message, sizeof message)) { ok = false; snprintf(problem, sizeof problem, "export: %.200s", message); }
        }
        if (!ok) ++failed;
        printf("%-8s %-12s %4d parts, %5d cells drawn%s%s\n", ok ? "ok" : "FAILED", id, parts, drawn, ok ? "" : "  ", problem);
    }
    printf("%d Gallery screens opened as examples, %d failed\n", example_count(), failed);
    return failed || !example_count() ? 1 : 0;
}

/* The whole of a file, or NULL. */
static char *whole_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    SjBuffer text = {0};
    char block[65536];
    size_t n;
    while ((n = fread(block, 1, sizeof block, file)) > 0) sj_put(&text, block, n);
    fclose(file);
    return sj_take(&text);
}

/* A text member of an entry into out ("" when it has none). */
static void entry_text(const char *entry, const char *name, char *out, size_t capacity)
{
    char *value = sj_get(entry, name);
    if (!value || !sj_string(value, out, capacity)) out[0] = 0;
    free(value);
}

/* Every sample the Gallery lists, opened in Argand Stage: the hall's screens as examples, then each entry of the
 * catalogue (gallery/catalogue.json; its documents are read from the folder above it) as a screen of its own,
 * played at the moments its check looks at (or four seconds), with nothing refused, drawn, and saved and read back
 * the same. One line each. */
static int check_gallery(Studio *studio, const char *catalogue_path)
{
    const int hall_failed = check_examples(studio, NULL);
    char *catalogue = whole_file(catalogue_path);
    if (!catalogue) { fprintf(stderr, "argand-stage: cannot read %s\n", catalogue_path); return 1; }
    char root[1024];
    const char *slash = strrchr(catalogue_path, '/');
    if (slash) snprintf(root, sizeof root, "%.*s/..", (int)(slash - catalogue_path), catalogue_path);
    else snprintf(root, sizeof root, "..");
    int opened = 0, failed = 0;
    for (int i = 0;; ++i) {
        char path[48], id[96], title[160], line[400], document[512], problem[300] = "";
        snprintf(path, sizeof path, "entries.%d", i);
        char *entry = sj_get(catalogue, path);
        if (!entry) break;
        entry_text(entry, "id", id, sizeof id);
        entry_text(entry, "title", title, sizeof title);
        entry_text(entry, "description", line, sizeof line);
        entry_text(entry, "document", document, sizeof document);
        /* The moments the Gallery's own check looks at, or four seconds of the screen. */
        double moments[64];
        int count = 0;
        for (int k = 0; k < 64; ++k) {
            char at[32];
            snprintf(at, sizeof at, "check.samplesMs.%d", k);
            char *ms = sj_get(entry, at);
            double v = 0;
            const bool read = ms && sj_number(ms, &v);
            free(ms);
            if (!read) break;
            moments[count++] = v / 1000.0;
        }
        if (!count) count = screen_moments(moments);
        free(entry);
        char full[1600];
        snprintf(full, sizeof full, "%s/%s", root, document);
        char *text = document[0] ? whole_file(full) : NULL;
        studio->scene_error[0] = studio->status[0] = 0;
        studio->feeds_failed = false;
        int drawn = 0;
        bool ok = text != NULL;
        if (!ok) snprintf(problem, sizeof problem, "cannot read %s", document[0] ? document : "its document: none is named");
        if (ok && !studio_open_document(studio, id, title, line, text)) { ok = false; snprintf(problem, sizeof problem, "%s", studio->status); }
        free(text);
        if (ok) ok = plays_and_keeps(studio, moments, count, "", &drawn, problem, sizeof problem);
        const int parts = ok && studio->project.count ? studio->project.pieces[0].part_count : 0;
        ++opened;
        if (!ok) ++failed;
        printf("%-8s %-32s %4d parts, %5d cells drawn%s%s\n", ok ? "ok" : "FAILED", id, parts, drawn, ok ? "" : "  ", problem);
    }
    free(catalogue);
    printf("%d catalogue entries opened as screens, %d failed\n", opened, failed);
    return hall_failed || failed || !opened ? 1 : 0;
}

/* ---- the vocabulary, field by field ----------------------------------- */

static uint32_t member_count(const ArgandJson *json, uint32_t at)
{
    return at == ARGAND_JSON_NONE ? 0 : (uint32_t)argand_json_token(json, at)->count;
}

/* Compare Argand Stage's reading of a field table with the help document
 * itself, and that every field has an editor. */
static int check_table(const ArgandJson *json, uint32_t list, const Field *fields, int count, const char *where)
{
    int problems = 0;
    int n = 0;
    for (uint32_t at = list == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(json, list); at != ARGAND_JSON_NONE; at = argand_json_after(json, list, at), ++n) {
        char name[64] = "", path[300];
        const uint32_t name_at = argand_json_field(json, at, "name");
        if (name_at != ARGAND_JSON_NONE) argand_json_string(json, name_at, name, sizeof name, NULL);
        snprintf(path, sizeof path, "%s.%s", where, name);
        if (!strcmp(where, "common") && (!strcmp(name, "id") || !strcmp(name, "parent"))) { --n; continue; }
        const Field *field = NULL;
        for (int i = 0; i < count; ++i)
            if (!strcmp(fields[i].name, name)) field = &fields[i];
        if (!field) { printf("NO FIELD  %s\n", path); ++problems; continue; }
        char why[300] = "";
        if (!field_editable(field, why, sizeof why)) { printf("NO EDITOR %s (%s)\n", path, why); ++problems; }
        const uint32_t choices = argand_json_field(json, at, "choices");
        if (choices != ARGAND_JSON_NONE && (int)member_count(json, choices) != field->choice_count) {
            printf("CHOICES   %s: %d of %u\n", path, field->choice_count, member_count(json, choices));
            ++problems;
        }
        const uint32_t members = argand_json_field(json, at, field->kind == FIELD_TUPLE ? "items" : "fields");    /* A map is edited whole. */
        if (members != ARGAND_JSON_NONE) problems += check_table(json, members, field->fields, field->field_count, path);
    }
    if (n != count) { printf("COUNT     %s: Argand Stage reads %d fields, the scene has %d\n", where, count, n); ++problems; }
    return problems;
}

/* Every element kind and every resource a part can be: every option has an
 * editor, and the options sheet shows each one in exactly one layer. */
static int check_fields(Studio *studio)
{
    ArgandJsonWriter *writer;
    ArgandJson *json = NULL;
    if (argand_json_writer_create(NULL, 0, &writer) != ARGAND_RESULT_OK) return 1;
    const ArgandJsonLimits limits = {.bytes = 8u << 20, .tokens = 1u << 20, .depth = 24};
    if (argand_scene_help(studio->scene, writer) != ARGAND_RESULT_OK ||
        argand_json_parse(NULL, argand_json_writer_view(writer), &limits, &json, NULL) != ARGAND_RESULT_OK) return 1;
    int problems = 0, checked = 0, options = 0;
    int common_count;
    const Field *common = vocab_common(&common_count);
    problems += check_table(json, argand_json_field(json, 0, "commonElementFields"), common, common_count, "common");
    const uint32_t list = argand_json_field(json, 0, "operations");
    for (uint32_t at = argand_json_first(json, list); at != ARGAND_JSON_NONE; at = argand_json_after(json, list, at)) {
        char name[32] = "", kind[16] = "";
        argand_json_string(json, argand_json_field(json, at, "op"), name, sizeof name, NULL);
        argand_json_string(json, argand_json_field(json, at, "kind"), kind, sizeof kind, NULL);
        if (strcmp(kind, "element") && strcmp(kind, "resource")) continue;
        const Op *op = vocab_op(name);
        if (!op) { printf("NO OP     %s\n", name); ++problems; continue; }
        problems += check_table(json, argand_json_field(json, at, "fields"), op->fields, op->field_count, name);
        ++checked;
        if (strcmp(kind, "element")) continue;
        /* The sheet: a scratch piece of this kind, every layer. */
        project_clear(&studio->project);
        project_init(&studio->project, "check", 96, 28, 0);
        project_add(&studio->project, name, "{}", 0, 0, 10, 4);
        studio->selected = 0;
        studio->part = -1;
        int seen = 0;
        for (int layer = 0; layer < LAYER_COUNT; ++layer) {
            studio->options.all = true;
            studio->options.layer = layer;
            studio->options.open_count = 0;
            form_build(studio, &studio->options);
            for (int r = 0; r < studio->options.count; ++r)
                if (studio->options.rows[r].depth == 0 && studio->options.rows[r].field) ++seen;
        }
        /* Options that need another to be set first (lookOptions needs look) are not offered until then. */
        int waiting = 0;
        for (int i = 0; i < op->field_count; ++i) waiting += !relation_offered(name, "{}", op->fields[i].name);
        for (int i = 0; i < common_count; ++i) waiting += !relation_offered(name, "{}", common[i].name);
        const int wanted = op->field_count + common_count - waiting;
        options += seen;
        if (seen != wanted) { printf("SHEET     %s shows %d of its %d options (%d wait for another)\n", name, seen, wanted, waiting); ++problems; }
    }
    printf("%d element and resource kinds, %d options on their sheets, %d problems\n", checked, options, problems);
    argand_json_destroy(json);
    argand_json_writer_destroy(writer);
    studio->selected = -1;
    return problems ? 1 : 0;
}

/* ---- the layout, field by field ------------------------------------- */

/* A target with every object present and one row in every list, so every
 * field of the op has a row: objects as {}, list rows as a new row is made. */
static char *filled(const char *json, const Field *fields, int count, int depth)
{
    char *out = sj_dup(json);
    for (int i = 0; out && i < count && depth < 6; ++i) {
        const Field *field = &fields[i];
        if (field->kind != FIELD_OBJECT && field->kind != FIELD_TUPLE) continue;
        char *value = sj_get(out, field->name), *next = NULL;
        if (field->list) {
            char *item = value && value[0] == '[' ? sj_get(value, "0") : NULL;
            if (!item) item = sj_dup(field->kind == FIELD_OBJECT ? "{}" : "[]");
            char *inner = field->kind == FIELD_OBJECT ? filled(item, field->fields, field->field_count, depth + 1) : sj_dup(item);
            SjBuffer list = {0};
            sj_printf(&list, "[%s]", inner ? inner : "{}");
            char *array = sj_take(&list);
            next = array ? sj_set(out, field->name, array) : NULL;
            free(array); free(inner); free(item);
        } else if (field->kind == FIELD_OBJECT) {
            char *inner = filled(value && value[0] == '{' ? value : "{}", field->fields, field->field_count, depth + 1);
            next = inner ? sj_set(out, field->name, inner) : NULL;
            free(inner);
        }
        free(value);
        if (next) { free(out); out = next; }
    }
    return out;
}

/* Joined pieces, and the original, with runs of spaces as one: wrapping breaks at spaces. */
static void squeeze(const char *in, char *out, size_t capacity)
{
    size_t n = 0;
    bool space = true;
    for (const char *p = in; *p && n + 1 < capacity; ++p) {
        if (*p == ' ') { if (!space) out[n++] = ' '; space = true; }
        else { out[n++] = *p; space = false; }
    }
    while (n && out[n - 1] == ' ') --n;
    out[n] = 0;
}

static bool joined_is(const Form *form, int row, char part, const char *want, int limit, int *widest)
{
    static char got[4096], a[4096], b[4096];
    size_t used = 0;
    got[0] = 0;
    for (int k = 0; k < form->segment_count; ++k) {
        const Segment *segment = &form->segments[k];
        if (segment->row != row || segment->part != part) continue;
        used += (size_t)snprintf(got + used, sizeof got - used, "%s%s", used && !segment->glued ? " " : "", segment->text);
        const int right = segment->x + argand_kit_measure(segment->text, 0);
        if (right > *widest) *widest = right;
        if (right > limit) return false;
    }
    squeeze(got, a, sizeof a);
    squeeze(want, b, sizeof b);
    if (strcmp(a, b) && getenv("ARGAND_LAYOUT_DEBUG")) printf("  got  [%s]\n  want [%s]\n", a, b);
    return !strcmp(a, b);
}

/* Words for a person, not for a program: no name of a function, a type or a header, no name run together out of words,
 * and no count of microseconds. */
static bool in_plain_words(const char *text)
{
    if (strstr(text, "argand_") || strstr(text, "<argand/") || strstr(text, "icrosecond")) return false;
    for (const char *p = text; *p; ++p) {
        if (!strncmp(p, "Argand", 6) && p[6] >= 'A' && p[6] <= 'Z') return false;
        /* A word that starts small and has a capital in it, but for sRGB. */
        if (p != text && ((p[-1] >= 'a' && p[-1] <= 'z') || (p[-1] >= 'A' && p[-1] <= 'Z') || (p[-1] >= '0' && p[-1] <= '9'))) continue;
        if (!strncmp(p, "sRGB", 4) || *p < 'a' || *p > 'z') continue;
        for (const char *q = p; (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z'); ++q)
            if (*q >= 'A' && *q <= 'Z') return false;
    }
    return true;
}

/* Whether another row under the same option, as deep, is called the same. */
static bool called_twice(const Form *form, int row)
{
    const Row *one = &form->rows[row];
    const char *dot = strrchr(one->path, '.');
    const size_t lead = dot ? (size_t)(dot - one->path) + 1 : 0;
    /* The rows of one option lie together, under a row less deep: the space of a foreground is not that of a background. */
    for (int r = row - 1; r >= 0 && form->rows[r].depth >= one->depth; --r) {
        const Row *other = &form->rows[r];
        if (!other->field || other->kind == ROW_ITEM || one->kind == ROW_ITEM || other->depth != one->depth || strcmp(other->label, one->label)) continue;
        const char *at = strrchr(other->path, '.');
        if ((at ? (size_t)(at - other->path) + 1 : 0) == lead && !strncmp(one->path, other->path, lead) && strcmp(one->path, other->path)) return true;
    }
    return false;
}

/* What Argand Stage says of timed commands the scene drops when they fall due. No design holds such a command, so they are
 * sent to the live scene, after each time it is built, as a drag sends its own. Three turns of a timeline of two
 * seconds, the design changed before the third; what comes to the bottom line, with the turn it came in. */
static int check_dropped(Studio *studio)
{
    static const char timed[] = "[{\"op\":\"label\",\"id\":\"late\",\"parent\":\"__layers\",\"text\":\"late\",\"foreground\":\"#ffffff\"},"
        "{\"op\":\"schedule\",\"id\":1,\"atUs\":500000,\"command\":{\"op\":\"remove\",\"id\":\"late\"}},"
        "{\"op\":\"schedule\",\"id\":2,\"atUs\":1000000,\"command\":{\"op\":\"focus\",\"id\":\"late\"}},"
        "{\"op\":\"schedule\",\"id\":3,\"atUs\":1500000,\"command\":{\"op\":\"label\",\"id\":\"late\",\"text\":\"back\"}}]";
    studio->project.seconds = 2.0;
    const ArgandScene *scene = NULL;
    int turn = 0;
    ArgandTimeUs now = 0;
    for (studio->playing = true; turn <= 3 && now < 60000000; now += 40000) {
        studio->status[0] = 0;
        stage_update(studio, now);
        if (studio->scene != scene) {
            scene = studio->scene;
            if (++turn == 3) {
                snprintf(studio->project.background, sizeof studio->project.background, "#101820");
                studio->rebuild = true;
                stage_update(studio, now);
                scene = studio->scene;
            }
            if (!stage_command(studio, timed)) { printf("the timed commands were refused: %s\n", studio->scene_error); return 1; }
        }
        if (studio->status[0] && turn <= 3) printf("turn %d: %s\n", turn, studio->status);
    }
    return 0;
}

/* Every op's every field, laid out at the width of the bar and of the All
 * options sheet at 80x24, 100x30, 150x44 and 220x60: each label, value and
 * description must be there whole, within its column, and every number must
 * have its track, whole too and long enough to place a value on. */
static int check_layout(Studio *studio)
{
    static const int sizes[4][2] = {{80, 24}, {100, 30}, {150, 44}, {220, 60}};
    int problems = 0, rows_checked = 0, ops = 0, tracks = 0, shortest = 1 << 20;
    for (int o = 0; o < vocab_count(); ++o) {
        const Op *op = vocab_at(o);
        if (!op->element && !op->resource) continue;
        ++ops;
        /* The op as the shelf starts it, when the shelf has it, and filled out. */
        const char *base = "{}";
        char *resolved = NULL;
        for (int k = 0; k < starter_count() && !resolved; ++k)
            if (!strcmp(starter_at(k)->op, op->name) && starter_at(k)->fields) resolved = starter_resolve(starter_at(k)->fields, 0, "piece1");
        if (resolved) base = resolved;
        char *fields = filled(base, op->fields, op->field_count, 0);
        free(resolved);
        project_clear(&studio->project);
        project_init(&studio->project, "check", 96, 28, 0);
        if (op->element) {
            project_add(&studio->project, op->name, fields ? fields : "{}", 0, 0, 10, 4);
            studio->selected = 0;
            studio->resource = -1;
        } else {
            char *command = sj_set(fields ? fields : "{}", "op", NULL), *quoted = sj_quote(op->name);
            char *with_op = command && quoted ? sj_set(command, "op", quoted) : NULL;
            char *with_id = with_op ? sj_set(with_op, "id", "\"resource1\"") : NULL;
            project_command_put(&studio->project, 0, with_id ? with_id : "{}");
            free(command); free(quoted); free(with_op); free(with_id);
            studio->selected = -1;
            studio->resource = 0;
        }
        free(fields);
        studio->part = -1;
        for (int z = 0; z < 4; ++z) {
            const int w = sizes[z][0];
            const int bar = w >= 200 ? 66 : w >= 150 ? 54 : w >= 120 ? 46 : w >= 100 ? 40 : 36;
            const int sheet = (w - 6 < 150 ? w - 6 : 150) - 2;
            const int widths[2] = {bar - 1, sheet - 1};
            for (int layer = 0; layer < LAYER_COUNT; ++layer) {
                studio->options.all = true;
                studio->options.layer = layer;
                studio->options.open_count = 0;
                studio->options.focus = -1;
                if (op->resource && layer) break;
                if (op->resource) {
                    /* A resource is edited on the desk, every field of it. */
                    studio->desk.all = false;
                    studio->desk.open_count = 0;
                    form_build(studio, &studio->desk);
                    /* Every group and list of it open. */
                    for (int pass = 0; pass < 8; ++pass) {
                        bool opened = false;
                        for (int r = 0; r < studio->desk.count; ++r) {
                            const Row *row = &studio->desk.rows[r];
                            const bool folds = row->kind == ROW_GROUP || row->kind == ROW_LIST ||
                                               (row->kind == ROW_ITEM && (row->value_kind == FIELD_OBJECT || row->value_kind == FIELD_TUPLE)) ||
                                               (row->kind == ROW_VALUE && row->value_kind == FIELD_COLOR && !row->special && !row->keyed);
                            if (folds && !row->open && studio->desk.open_count < FORM_OPEN) {
                                snprintf(studio->desk.open[studio->desk.open_count++], sizeof studio->desk.open[0], "%s", row->path);
                                opened = true;
                            }
                        }
                        form_build(studio, &studio->desk);
                        if (!opened) break;
                    }
                }
                Form *form = op->resource ? &studio->desk : &studio->options;
                if (!op->resource) form_build(studio, form);
                if (form->count >= ROWS_MAX) { printf("ROWS      %s: more rows than the form holds\n", op->name); ++problems; }
                for (int k = 0; k < 2; ++k) {
                    form_layout(studio, form, 0, widths[k]);
                    if (form->segment_count >= SEGMENTS_MAX) { printf("SEGMENTS  %s: more text than the layout holds\n", op->name); ++problems; }
                    const int text_end = widths[k] - 2;
                    for (int r = 0; r < form->count; ++r) {
                        const Row *row = &form->rows[r];
                        if (!row->field) continue;
                        ++rows_checked;
                        int widest = 0;
                        char value[600], help[1600];
                        form_value_text(studio, form, row, r, value, sizeof value);
                        field_describe(row->field, help, sizeof help);
                        const bool has_value = row->kind == ROW_VALUE || (row->kind == ROW_ITEM && row->value_kind != FIELD_OBJECT && row->value_kind != FIELD_TUPLE);
                        const char *what = !joined_is(form, r, 'l', row->label, text_end, &widest) ? "label"
                                         : has_value && !joined_is(form, r, 'v', value, text_end - 8, &widest) ? "value"
                                         : row->kind != ROW_ITEM && !joined_is(form, r, 'd', help, text_end, &widest) ? "description"
                                         : row_slides(row) && (form->track_line[r] < form->row_line[r] || form->track_w[r] < 18 ||
                                                               form->track_x[r] + form->track_w[r] > text_end) ? "track" : NULL;
                        /* Once for each: the words do not change with the width. */
                        if (!z && !k && (!in_plain_words(row->label) || !in_plain_words(help) || called_twice(form, r))) {
                            if (problems < 40) printf("WORDS     %s %s is called \"%s\": %s\n", op->name, row->path, row->label, help);
                            ++problems;
                        }
                        if (row_slides(row)) { ++tracks; if (form->track_w[r] < shortest) shortest = form->track_w[r]; }
                        if (what) {
                            if (problems < 40) printf("CLIPPED   %s %s at %dx%d (%s, %d columns): its %s\n", op->name, row->path, w, sizes[z][1], k ? "sheet" : "bar", widths[k], what);
                            ++problems;
                        }
                    }
                }
            }
        }
    }
    printf("%d element and resource kinds, %d rows laid out at four sizes, %d numbers with a track of %d cells or more, %d clipped or not in plain words\n", ops, rows_checked,
           tracks, shortest, problems);
    studio->selected = studio->resource = -1;
    return problems ? 1 : 0;
}

/* ---- every value a form offers ----------------------------------------- */

typedef struct Tally { int bases, values, refused, adds_refused, withheld; } Tally;

/* Every choice and callback the forms offer for the target Argand Stage has
 * selected, each set through the form as a pick sets it, from the same
 * starting point: the scene must accept each. A list with no row gets one
 * first, through its "+ add". */
static void try_offers(Studio *studio, const char *name, Tally *tally)
{
    ++tally->bases;
    Project base = {0};
    const bool resource = studio->resource >= 0;
    for (int layer = 0; layer < (resource ? 1 : LAYER_COUNT); ++layer) {
        /* An element's every option is on the sheet, layer by layer; a resource's on the desk, every group opened. */
        Form *form = resource ? &studio->desk : &studio->options;
        form->all = !resource;
        form->layer = layer;
        form->open_count = 0;
        form->focus = -1;
        int refused_lists[64], refused_count = 0;
        /* Every list holds a row, and on the desk every group is open. */
        for (int pass = 0; pass < 10; ++pass) {
            form_build(studio, form);
            bool added = false;
            for (int r = 0; resource && r < form->count; ++r) {
                const Row *row = &form->rows[r];
                const bool folds = row->kind == ROW_GROUP || row->kind == ROW_LIST ||
                                   (row->kind == ROW_ITEM && (row->value_kind == FIELD_OBJECT || row->value_kind == FIELD_TUPLE)) ||
                                   (row->kind == ROW_VALUE && row->value_kind == FIELD_COLOR && !row->special && !row->keyed);
                if (folds && !row->open && form->open_count < FORM_OPEN) {
                    snprintf(form->open[form->open_count++], sizeof form->open[0], "%s", row->path);
                    added = true;
                }
            }
            if (added) continue;
            for (int r = 0; r < form->count; ++r) {
                const Row row = form->rows[r];
                bool tried = false;
                for (int k = 0; k < refused_count; ++k) tried = tried || !strcmp(form->rows[refused_lists[k]].path, row.path);
                if (row.kind != ROW_LIST || row.items || row.data || tried) continue;
                if (form_list_add(studio, form, &row)) { added = true; break; }
                if (tally->adds_refused++ < 5000) printf("ADD       %s %s: %s\n", name, row.path, studio->status);
                /* Refused once is enough: the next passes leave it. */
                refused_lists[refused_count < 64 ? refused_count++ : 63] = r;
            }
            if (!added) break;
        }
        form_build(studio, form);
        project_copy(&base, &studio->project);
        static Row rows[ROWS_MAX];
        const int count = form->count;
        memcpy(rows, form->rows, (size_t)count * sizeof *rows);
        for (int r = 0; r < count; ++r) {
            const Row *row = &rows[r];
            if (row->kind != ROW_VALUE || row->data || (row->value_kind != FIELD_CHOICE && row->value_kind != FIELD_CALLBACK && row->value_kind != FIELD_NAMED)) continue;
            const int n = picker_count(studio, row);
            for (int k = 0; k < n; ++k) {
                char label[64], json[160];
                if (!picker_option(studio, row, k, label, sizeof label, json, sizeof json) || json[0] == '\001') continue;
                /* As the picker does: a value the component would not take as it stands is not offered. */
                /* The value it holds is tried too: shown on an absent colour, setting it makes one. */
                const bool same = false;
                char why[200];
                if (!same && !form_accepts(studio, row, json, why, sizeof why)) {
                    if (getenv("ARGAND_CHOICES_WITHHELD")) printf("WITHHELD  %s %s = %s: %s\n", name, row->path, label, why);
                    ++tally->withheld;
                    continue;
                }
                ++tally->values;
                studio->status[0] = 0;
                if (!form_set(studio, row, !strcmp(json, "null") ? NULL : json)) {
                    if (tally->refused++ < 5000) printf("REFUSED   %s %s = %s: %s\n", name, row->path, label, studio->status);
                }
                project_copy(&studio->project, &base);
                stage_rebuild(studio);
            }
        }
    }
    project_clear(&base);
}

static int check_choices(Studio *studio, const char *tdf, const char *otf)
{
    Tally tally = {0};
    /* Every element kind, as the shelf starts it, its parts too. */
    for (int i = 0; i < starter_count(); ++i) {
        const Starter *starter = starter_at(i);
        project_clear(&studio->project);
        project_init(&studio->project, "check", 96, 28, 0);
        Piece *piece = project_add(&studio->project, starter->op, "{}", 2, 2, starter->w, starter->h);
        char *fields = starter_resolve(starter->fields, 0, piece->id);
        piece_set_fields(piece, fields);
        free(fields);
        if (starter->commands) {
            char *parts = starter_resolve(starter->commands, 0, piece->id);
            piece_set_parts(piece, parts);
            free(parts);
        }
        studio->scene_error[0] = 0;
        stage_rebuild(studio);
        if (studio->scene_error[0]) { printf("BASE      %s refused: %s\n", starter->label, studio->scene_error); ++tally.refused; continue; }
        studio->selected = 0;
        studio->resource = -1;
        for (int part = -1; part < studio->project.pieces[0].part_count; ++part) {
            studio->part = part;
            char name[120];
            snprintf(name, sizeof name, "%s%s%s", starter->label, part >= 0 ? " part " : "", part >= 0 ? studio->project.pieces[0].parts[part] + 0 : "");
            if (part >= 0) { char op[32], id[64]; command_op_id(studio->project.pieces[0].parts[part], op, sizeof op, id, sizeof id); snprintf(name, sizeof name, "%s/%s", starter->label, id); }
            try_offers(studio, name, &tally);
        }
    }
    /* Every resource kind, as + new makes it (fonts from the given files). */
    for (int o = 0; o < vocab_count(); ++o) {
        const Op *op = vocab_at(o);
        if (!op->resource) continue;
        project_clear(&studio->project);
        project_init(&studio->project, "check", 96, 28, 0);
        char why[300];
        const char *font_op = !strcmp(op->name, "tdf-text") ? "tdf-font" : !strcmp(op->name, "outline-text") ? "outline-font" : NULL;
        const char *file = !strcmp(op->name, "tdf-font") || !strcmp(op->name, "tdf-text") ? tdf : !strcmp(op->name, "outline-font") || !strcmp(op->name, "outline-text") ? otf : NULL;
        char *bytes = file ? file_base64(file, why, sizeof why, NULL) : NULL;
        if (resource_needs_file(op->name) || font_op) {
            if (!bytes) { printf("SKIPPED   %s: no font file given\n", op->name); continue; }
            if (font_op) {
                char *font = resource_seed(&studio->project, font_op, "font1", bytes, why, sizeof why);
                if (font) project_command_put(&studio->project, 0, font);
                free(font);
            }
        }
        char *command = resource_seed(&studio->project, op->name, "resource1", resource_needs_file(op->name) ? bytes : NULL, why, sizeof why);
        free(bytes);
        if (!command) { printf("SEED      %s: %s\n", op->name, why); ++tally.refused; continue; }
        project_command_put(&studio->project, studio->project.command_count, command);
        free(command);
        studio->scene_error[0] = 0;
        stage_rebuild(studio);
        if (studio->scene_error[0]) { printf("BASE      %s refused: %s\n", op->name, studio->scene_error); ++tally.refused; continue; }
        studio->selected = -1;
        studio->part = -1;
        studio->resource = studio->project.command_count - 1;
        /* A resource is edited on the desk: every value of every field, reached as the sheet reaches an element's. */
        try_offers(studio, op->name, &tally);
    }
    printf("%d starting points, %d offered values set, %d refused, %d not offered (the element does not take them as it stands), %d rows the scene would not add\n",
           tally.bases, tally.values, tally.refused, tally.withheld, tally.adds_refused);
    studio->selected = studio->resource = -1;
    /* Rows the scene would not add are reported, not failed: their "+ add" says why when pressed. */
    return tally.refused ? 1 : 0;
}

/* The cells of a frame in a file, or why not. */
static bool cells_to(const Studio *studio, const ArgandFrame *frame, const char *path)
{
    if (frame && argand_kit_dump_frame(frame, (ArgandRgba){0, 0, 0, 255}, path)) return true;
    fprintf(stderr, "%s: cannot write %s\n", studio->project.name, path);
    return false;
}

/* A project by the player that exported programs of several screens have in them, without a terminal: frame k at
 * round(k * 1e6 / fps) microseconds, up to seconds or, when that is negative, to the last line of the file of events
 * (docs/PROJECTS.md). A program exported from it, given the same --events, --seconds, --fps and --dump, writes the
 * same cells. The file says what a webhook or an answer brought; nothing is listened to or asked. */
static int play_project(const Studio *studio, const char *events, double seconds, double fps, const char *path)
{
    const char *name = studio->project.name;
    char why[240] = "", *text = project_screens_document(&studio->project);
    ArgandSceneProject *player = text ? stage_player(text, why, sizeof why) : NULL;
    free(text);
    if (!player) { fprintf(stderr, "%s: refused: %s\n", name, why[0] ? why : "out of memory"); return 1; }
    bool ok = true;
    if (events) {
        size_t count = 0;
        bool there;
        char *lines = argand_kit_file_read(events, (size_t)16 << 20, &count, &there);
        ok = lines != NULL;
        if (!ok) fprintf(stderr, "%s: cannot read %s\n", name, events);
        else if (argand_scene_project_script(player, (ArgandByteView){lines, count}) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: %s: %s\n", name, events, argand_scene_project_error(player));
            ok = false;
        }
        free(lines);
    }
    const ArgandTimeUs end = (ArgandTimeUs)((seconds < 0.0 ? 0.0 : seconds) * 1e6 + 0.5);
    const ArgandFrame *frame = NULL;
    for (unsigned k = 0; ok; ++k) {
        const ArgandTimeUs now = (ArgandTimeUs)((double)k * 1e6 / fps + 0.5);
        if (seconds >= 0.0 && now > end) break;
        if (argand_scene_project_advance(player, now, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
            argand_scene_project_render(player, &frame, NULL) != ARGAND_RESULT_OK) {
            fprintf(stderr, "%s: at %.3f s: %s\n", name, (double)now / 1e6, argand_scene_project_error(player));
            ok = false;
        }
        while (ok) {
            ArgandByteView wanted;
            bool present = false;
            if (argand_scene_project_script_dump(player, &wanted, &present) != ARGAND_RESULT_OK || !present) break;
            char to[4200];
            snprintf(to, sizeof to, "%.*s", (int)wanted.count, (const char *)wanted.data);
            ok = cells_to(studio, frame, to);
        }
        ArgandSceneProjectEvent event;
        for (bool present = true; ok && present;)
            if (argand_scene_project_next_event(player, &event, &present) != ARGAND_RESULT_OK) break;
        if (seconds < 0.0 && !argand_scene_project_script_left(player)) break;
    }
    if (ok && path) ok = cells_to(studio, frame, path);
    argand_scene_project_destroy(player);
    return ok ? 0 : 1;
}

/* The project as the stage plays it, without a terminal: frame k at
 * round(k * 1e6 / fps) microseconds, up to seconds, its live data run
 * before each advance with its clock at midnight, 1 January 1970, plus the
 * scene's time, and the last frame of the scene,
 * at the screen's size, written to path. An exported program given the
 * same --seconds, --fps and --dump writes the same cells.
 * One of several screens, and any with a file of events, is played by the player above.
 *   argand-stage (FILE | --sample NAME) (--scene-dump PATH | --events FILE) [--scene-seconds S] [--scene-fps N] */
static int play_dump(Studio *studio, const char *events, double seconds, double fps, const char *path)
{
    const bool player = events || studio->project.screen_count > 1;
    if (seconds < 0.0 && !events) seconds = 4.0;
    if (fps == 0.0) fps = player ? 60.0 : 30.0;
    if (!(seconds <= 3600.0) || !(fps >= 1.0 && fps <= 1000.0)) {
        fprintf(stderr, "argand-stage: --scene-seconds is 0 to 3600 and --scene-fps 1 to 1000\n");
        return 2;
    }
    if (player) return play_project(studio, events, seconds, fps, path);
    stage_pin_clock(true);
    studio->playhead = 0.0;
    studio->scene_error[0] = 0;
    stage_rebuild(studio);
    if (studio->scene_error[0]) { fprintf(stderr, "%s: refused: %s\n", studio->project.name, studio->scene_error); return 1; }
    const ArgandTimeUs end = (ArgandTimeUs)(seconds * 1e6 + 0.5);
    for (unsigned k = 0;; ++k) {
        const ArgandTimeUs now = (ArgandTimeUs)((double)k * 1e6 / fps + 0.5);
        if (now > end) break;
        studio->playhead = (double)now / 1e6;
        stage_update(studio, 0);
        if (studio->scene_error[0] || studio->feeds_failed || !studio->frame) {
            fprintf(stderr, "%s: at %.3f s: %s\n", studio->project.name, (double)now / 1e6,
                    studio->scene_error[0] ? studio->scene_error : studio->feeds_failed ? studio->status : "no frame");
            return 1;
        }
    }
    if (!argand_kit_dump_frame(studio->frame, (ArgandRgba){0, 0, 0, 255}, path)) { fprintf(stderr, "cannot write %s\n", path); return 1; }
    return 0;
}

/* ---- the command line -------------------------------------------------- */

static const char usage[] =
    "argand-stage [DESIGN.json]\n"
    "\n"
    "Opens Argand Stage: full screens for the terminal, made by hand and exported as programs.\n"
    "DESIGN.json is opened where it is and saved there; without one, screens are kept in your library.\n"
    "Ctrl+Q leaves; ? inside lists every key.\n"
    "\n"
    "  --sample NAME           start on a sample (a wrong name lists them)\n"
    "  --import FILE           start on a design, or on a program in C, Rust, Go, Python or TypeScript\n"
    "  --library FOLDER        keep screens there instead of the usual library\n"
    "  --export FOLDER         write the programs of the screen there and leave; what is there is replaced\n"
    "  --scene-dump FILE       draw the screen without a window and write its cells\n"
    "  --scene-seconds N       at this time, 4 if not given;  --scene-fps N  at this rate, 30 if not given,\n"
    "                          60 for several screens or with --events, as in the programs\n"
    "  --events FILE           with keys, clicks, values and answers at their times, and frames written where it asks\n"
    "  --mock                  make up the data that connections would bring;  --seed N  other values, the same for the\n"
    "                          same number;  --case NAME  an awkward case, such as empty, missing or late\n"
    "\n"
    "  --size CxR              the size without a terminal;  --fps N  frames a second\n"
    "  --color auto|truecolor|256|16|none  the colours for the terminal; without it auto: all of them, unless the\n"
    "                          terminal is known to show fewer;  F8 changes it while the Studio runs;  ARGAND_COLORS too\n"
    "  --tab on|off            off: Tab does in each place what it did before;  --focus-mark calm|strong|fill|none\n"
    "  --finger PIXELS         how large a key named on the screen is for a finger, 44 if not given;  1  as it is drawn\n"
    "  --reduced               less motion;  --help  this\n"
    "  --serve [HOST:PORT]     show it in a browser too;  --web-only [HOST:PORT]  in a browser alone\n"
    "  --tui  --gui            in the terminal, or in a window where the build has one\n"
    "  --script FILE           play input from a file;  --dump FILE  --record FILE  --seconds N  what it drew\n"
    "\n"
    "  --starters  --preview FOLDER  --check-packs  --check-looks  --check-examples  --check-fields  --check-ops\n"
    "  --check-layout  --check-choices  --check-dropped  --check-open FILE  --check-submission FILE\n"
    "  --check-screens  --check-saved FILE  --check-document FILE\n"
    "  --check-gallery CATALOGUE\n"
    "                          for building and testing it\n";

/* The options the kit takes itself (kit_run.c): 1 with a value, -1 where the value may be left out. */
static const struct { const char *name; int value; } kit_options[] = {
    {"--size", 1}, {"--script", 1}, {"--dump", 1}, {"--record", 1}, {"--fps", 1}, {"--seconds", 1}, {"--color", 1}, {"--pictures", 1}, {"--behind", 1},
    {"--serve", -1}, {"--web-only", -1}, {"--tab", 1}, {"--focus-mark", 1}, {"--finger", 1}, {"--reduced", 0}, {"--tui", 0}, {"--gui", 0},
};

/* How many arguments a kit option and its value are; 0 when it is none of them. */
static int kit_option(int argc, char **argv, int i)
{
    for (size_t k = 0; k < sizeof kit_options / sizeof kit_options[0]; ++k)
        if (!strcmp(argv[i], kit_options[k].name)) return kit_options[k].value && i + 1 < argc && argv[i + 1][0] != '-' ? 2 : 1;
    return 0;
}

/* Why an argument was not taken, on stderr. */
static int not_taken(const char *argument)
{
    static const char *const valued[] = {"--check-open", "--check-saved", "--check-document", "--check-gallery", "--check-submission", "--preview", "--export", "--sample", "--import", "--library",
                                         "--scene-dump", "--scene-seconds", "--scene-fps", "--events", "--seed", "--case"};
    for (size_t k = 0; k < sizeof valued / sizeof valued[0]; ++k)
        if (!strcmp(argument, valued[k])) { fprintf(stderr, "argand-stage: %s needs a value; --help lists the options\n", argument); return 2; }
    if (argument[0] == '-') fprintf(stderr, "argand-stage: there is no option %s; --help lists them\n", argument);
    else fprintf(stderr, "argand-stage: %s is not a design (.json); --import reads a program\n", argument);
    return 2;
}

/* A number of seconds, from none, or of frames, from one. */
static bool amount(const char *text, double least, double *out)
{
    char *end = NULL;
    const double value = strtod(text, &end);
    if (end == text || *end || !(value >= least) || value > 1e6) { fprintf(stderr, "argand-stage: %s is not a number from %g up\n", text, least); return false; }
    *out = value;
    return true;
}

static bool seeded(const char *text, unsigned *out)
{
    const size_t digits = strspn(text, "0123456789");
    const unsigned long long seed = digits && !text[digits] && digits <= 10 ? strtoull(text, NULL, 10) : 0;
    if (seed < 1 || seed > UINT32_MAX) { fprintf(stderr, "argand-stage: --seed is 1 to 4294967295, not %s\n", text); return false; }
    *out = (unsigned)seed;
    return true;
}

static bool cased(const char *name)
{
    int count;
    (void)flow_case_at("", &count);
    for (int i = 0; i < count; ++i) if (!strcmp(flow_case_name(i), name)) return true;
    fprintf(stderr, "argand-stage: there is no case %s of mock data; there are", name);
    for (int i = 0; i < count; ++i) fprintf(stderr, "%s %s", i ? "," : "", flow_case_name(i));
    fprintf(stderr, "\n");
    return false;
}

int main(int argc, char **argv)
{
    static Studio studio;
    const char *file = NULL, *export_to = NULL, *sample = NULL, *library = NULL, *import = NULL;
    bool starters = false, fields = false, layout = false, choices = false, packs = false, examples = false, looks = false, ops = false, dropped = false, screens = false;
    const char *examples_export = NULL;
    const char *tdf = NULL, *otf = NULL, *check_open = NULL, *check_saved = NULL, *check_document = NULL, *play_to = NULL, *events = NULL, *gallery = NULL;
#ifndef ARGAND_KIT_WEB_PAGE
    const char *submission = NULL, *preview = NULL;
#endif
    double play_seconds = -1.0, play_fps = 0.0;   /* 0: the usual rate */
    bool mock = false;
    unsigned seed = 0;
    const char *which = NULL;
    for (int i = 1; i < argc; ++i) {
        const int kit = kit_option(argc, argv, i);
        if (!strcmp(argv[i], "--script") || !strcmp(argv[i], "--dump") || !strcmp(argv[i], "--record")) argand_kit_app_no_screen();
        if (kit) { i += kit - 1; continue; }
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { fputs(usage, stdout); return 0; }
        if (!strcmp(argv[i], "--starters")) starters = true;
        else if (!strcmp(argv[i], "--check-looks")) looks = true;
        else if (!strcmp(argv[i], "--check-packs")) packs = true;
        else if (!strcmp(argv[i], "--check-examples")) {
            examples = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') examples_export = argv[++i];
        }
        else if (!strcmp(argv[i], "--check-fields")) fields = true;
        else if (!strcmp(argv[i], "--check-ops")) ops = true;
        else if (!strcmp(argv[i], "--check-layout")) layout = true;
        else if (!strcmp(argv[i], "--check-dropped")) dropped = true;
        else if (!strcmp(argv[i], "--check-screens")) screens = true;
        else if (!strcmp(argv[i], "--check-open") && i + 1 < argc) check_open = argv[++i];
        else if (!strcmp(argv[i], "--check-saved") && i + 1 < argc) check_saved = argv[++i];
        else if (!strcmp(argv[i], "--check-document") && i + 1 < argc) check_document = argv[++i];
        else if (!strcmp(argv[i], "--check-gallery") && i + 1 < argc) gallery = argv[++i];
#ifndef ARGAND_KIT_WEB_PAGE
        else if (!strcmp(argv[i], "--check-submission") && i + 1 < argc) submission = argv[++i];
        else if (!strcmp(argv[i], "--preview") && i + 1 < argc) preview = argv[++i];
#endif
        else if (!strcmp(argv[i], "--check-choices")) {
            choices = true;
            if (i + 2 < argc && argv[i + 1][0] != '-') { tdf = argv[++i]; otf = argv[++i]; }
        }
        else if (!strcmp(argv[i], "--export") && i + 1 < argc) export_to = argv[++i];
        else if (!strcmp(argv[i], "--sample") && i + 1 < argc) sample = argv[++i];
        else if (!strcmp(argv[i], "--import") && i + 1 < argc) import = argv[++i];
        else if (!strcmp(argv[i], "--library") && i + 1 < argc) library = argv[++i];
        else if (!strcmp(argv[i], "--scene-dump") && i + 1 < argc) play_to = argv[++i];
        else if (!strcmp(argv[i], "--events") && i + 1 < argc) events = argv[++i];
        else if (!strcmp(argv[i], "--mock")) mock = true;
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) { if (!seeded(argv[++i], &seed)) return 2; mock = true; }
        else if (!strcmp(argv[i], "--case") && i + 1 < argc) { if (!cased(argv[++i])) return 2; which = argv[i]; mock = true; }
        else if (!strcmp(argv[i], "--scene-seconds") && i + 1 < argc) { if (!amount(argv[++i], 0.0, &play_seconds)) return 2; }
        else if (!strcmp(argv[i], "--scene-fps") && i + 1 < argc) { if (!amount(argv[++i], 1.0, &play_fps)) return 2; }
        else if (argv[i][0] != '-' && !file && strstr(argv[i], ".json")) file = argv[i];
        else return not_taken(argv[i]);
    }
    if (starters || looks || packs || examples || fields || ops || layout || choices || dropped || screens || check_open || check_saved || check_document || gallery || export_to || play_to || events) argand_kit_app_no_screen();
#ifndef ARGAND_KIT_WEB_PAGE
    if (submission) argand_kit_app_no_screen();
#endif

    /* The vocabulary comes from a scene with everything registered. */
    stage_rebuild(&studio);
    project_init(&studio.project, "Untitled", 96, 28, ARGAND_KIT_STORY_DESERT);
    stage_rebuild(&studio);
    if (!studio.scene || !vocab_load(studio.scene)) {
        fprintf(stderr, "argand-stage: the scene registry did not load\n");
        return 1;
    }
    if (screens) return check_screens();
    if (check_saved || check_document) return check_file(check_saved ? check_saved : check_document, !check_saved);
    if (starters) return check_starters(&studio);
    if (looks) return check_looks(&studio);
    if (packs) return check_packs(&studio);
    if (examples) return check_examples(&studio, examples_export);
    if (gallery) return check_gallery(&studio, gallery);
#ifndef ARGAND_KIT_WEB_PAGE
    if (submission) return submission_check(&studio, submission, preview);
#endif
    if (check_open) {
        /* A saved screen opens, and the scene takes and draws it. */
        if (!studio_open(&studio, check_open)) { fprintf(stderr, "%s: %s\n", check_open, studio.status); return 1; }
        studio.scene_error[0] = 0;
        stage_rebuild(&studio);
        for (double t = 0.0; !studio.scene_error[0] && t <= 3.0; t += 1.0) {
            studio.playhead = t;
            stage_update(&studio, 0);
            if (!studio.frame && !studio.scene_error[0]) snprintf(studio.scene_error, sizeof studio.scene_error, "no frame at %.0f s", t);
        }
        if (studio.scene_error[0]) { printf("refused: %s\n", studio.scene_error); return 1; }
        printf("opened %s: %d pieces, drawn at 0 to 3 s\n", check_open, studio.project.count);
        return 0;
    }
    if (dropped) return check_dropped(&studio);
    if (choices) {
        studio.desk.index = 0;
        studio.options.index = 1;
        return check_choices(&studio, tdf, otf);
    }
    if (ops) {
        /* Every op of the scene's vocabulary, its kind and where a project may hold it, one per line. */
        for (int i = 0; i < vocab_count(); ++i) {
            const Op *op = vocab_at(i);
            const char *places = project_op_places(op);
            printf("%s %s %s\n", op->name, op->element ? "element" : op->resource ? "resource" : "command", places[0] ? places : "none");
        }
        return 0;
    }
    if (layout) {
        studio.desk.index = 0;
        studio.options.index = 1;
        return check_layout(&studio);
    }
    if (fields) {
        studio.desk.index = 0;
        studio.options.index = 1;
        return check_fields(&studio);
    }

    library_set(library);
    snprintf(studio.file, sizeof studio.file, "untitled.argand.json");
    studio.file_given = file != NULL;
    if (file && !studio_open(&studio, file)) {
        /* A file that is there and does not load is refused: it is not replaced by a new screen of its name. */
        struct stat there;
        if (stat(file, &there) == 0) {
            fprintf(stderr, "argand-stage: %s\n", studio.status);
            return 1;
        }
        /* A new project under that name, kept to what a name may hold. */
        snprintf(studio.file, sizeof studio.file, "%s", file);
        char name[64];
        const char *slash = strrchr(file, '/');
        snprintf(name, sizeof name, "%s", slash ? slash + 1 : file);
        char *dot = strchr(name, '.');
        if (dot) *dot = 0;
        project_name_from(name, studio.project.name, sizeof studio.project.name);
    }
    if (file) {
        const char *slash = strrchr(file, '/');
        studio_status(&studio, false, "%s is outside your library. Saving writes the file itself; \"save as\" in the menu keeps it in the library.", slash ? slash + 1 : file);
    }
    if (sample) {
        const int index = sample_find(sample);
        if (index < 0 || !studio_open_sample(&studio, index)) {
            fprintf(stderr, "argand-stage: no sample named %s; there are", sample);
            for (int i = 0; i < sample_count(); ++i) {
                char slug[48], name[64], note[8];
                if (sample_info(i, slug, sizeof slug, name, sizeof name, note, sizeof note)) fprintf(stderr, " %s", slug);
            }
            fprintf(stderr, "\n");
            return 1;
        }
    }
    if (import) {
        if (!studio_import(&studio, import)) { fprintf(stderr, "argand-stage: %s\n", studio.status); return 1; }
        /* Converting or playing without a window: what was read goes to the output. */
        if (export_to || play_to || events) fputs(studio.import_report ? studio.import_report : "", stdout);
    }
    if (mock) {
        if (!mock_covers(&studio.project)) {
            fprintf(stderr, "argand-stage: %s has nothing to make up: no shared data of it comes from a connection, and none that its program sets says how it moves\n", studio.project.name);
            return 1;
        }
        if (!mock_say(&studio.project, true, seed, which)) return 1;
        studio.rebuild = true;
    }
    if (export_to) {
        char message[1100];
        /* A program that starts with mock data is asked for in so many words. */
        const bool ok = codegen_export_as(&studio.project, mock, export_to, message, sizeof message);
        fprintf(ok ? stdout : stderr, "%s\n", message);
        return ok ? 0 : 1;
    }
    if (play_to || events) return play_dump(&studio, events, play_seconds, play_fps, play_to);
    history_push(&studio.history, &studio.project);
    argand_kit_story_set(studio.project.story, 0);

    if (argand_tree_create(NULL, &studio.tree) != ARGAND_RESULT_OK) return 1;
    ArgandNodeId shell;
    if (argand_kit_shell_mount(studio.tree, &shell) != ARGAND_RESULT_OK) return 1;
    studio.sky = argand_kit_sky_mount(studio.tree, shell, NULL);
    if (!studio.sky || !studio_mount(&studio, shell)) return 1;
    argand_kit_sky_energy(studio.sky, 0.55, 0);

    const ArgandKitAppOptions options = {.name = "Argand Stage", .tree = studio.tree, .matte = argand_kit_now()->ink,
                                         .frame = frame, .user = &studio, .size = {170, 50}};
    const int status = argand_kit_app_run(&options, &argc, argv);
    if (studio.colors.paints && getenv("ARGAND_KIT_SCRIPT_TRACE")) fprintf(stderr, "colour picker: %u paints\n", studio.colors.paints);
    colors_free(&studio.colors);
    argand_tree_destroy(studio.tree);
    argand_kit_sky_free(studio.sky);
    if (studio.scene) argand_scene_destroy(studio.scene);
    project_clear(&studio.project);
    history_clear(&studio.history);
    several_free(&studio);
    free(studio.drag_state);
    vocab_free();
    free(studio.code);
    return status;
}
