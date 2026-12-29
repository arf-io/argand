/* What the stage shows of a project with several screens beside the one being made: the names of all of them under it, a
 * second one held next to it, and where the parts are that are hidden now (several.h). */
#include "flow.h"
#include "several.h"
#include "studio.h"

#include <argand/scene_project.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Beside {
    char id[48];                        /* the screen that is held, or "" */
    ArgandSceneProject *player;
    const ArgandFrame *frame;
    ArgandTimeUs at;
    Kept *body;                         /* what it was drawn from, and the data (data_of) then */
    char *data, why[240];
};

enum { WIDE = 160 };

Beside *beside_new(void) { return calloc(1, sizeof(Beside)); }

static void drop(Beside *b)
{
    argand_scene_project_destroy(b->player);
    b->player = NULL;
    b->frame = NULL;
    kept_drop(b->body);
    b->body = NULL;
    free(b->data);
    b->data = NULL;
    b->why[0] = 0;
}

void beside_forget(Beside *b) { if (b) { drop(b); b->id[0] = 0; } }
void beside_free(Beside *b) { beside_forget(b); free(b); }

static int held_at(const Studio *studio, const Beside *b)
{
    const Project *project = &studio->project;
    const int at = b->id[0] && project->screen_count > 1 ? project_screen_find(project, b->id) : -1;
    return at == project->screen_at ? -1 : at;
}

void beside_hold(Studio *studio, Beside *b, int index)
{
    const Project *project = &studio->project;
    if (index < 0 || index >= project->screen_count || index == project->screen_at) return;
    const bool off = !strcmp(b->id, project->screens[index].id);
    beside_forget(b);
    if (off) { studio_status(studio, false, "%s is put away.", project->screens[index].name); return; }
    snprintf(b->id, sizeof b->id, "%s", project->screens[index].id);
    if (studio->size.columns < WIDE) studio_status(studio, false, "%s stands beside this screen where the window has 160 columns or more.", project->screens[index].name);
    else studio_status(studio, false, "%s stands beside this screen. Again puts it away.", project->screens[index].name);
}

/* The screen that comes into view gives its place to the one that leaves it. */
void beside_turn(Beside *b, const char *left, const char *came)
{
    if (strcmp(b->id, came)) return;
    drop(b);
    snprintf(b->id, sizeof b->id, "%s", left);
}

int beside_width(const Studio *studio, const Beside *b, int w)
{
    if (studio->size.columns < WIDE || studio->interact || held_at(studio, b) < 0) return 0;
    const int most = w / 2, want = studio->project.columns + 4;
    return want < most ? want : most;
}

/* What the values on it come from; malloc'd. */
static char *data_of(const Studio *studio)
{
    const Project *project = &studio->project;
    const char *const lists[] = {project->shared, project->connections, project->mock};
    SjBuffer out = {0};
    sj_puts(&out, flow_mocking(studio) ? "made up" : "");
    for (int i = 0; i < 3; ++i) { sj_puts(&out, "\n"); if (lists[i]) sj_puts(&out, lists[i]); }
    return sj_take(&out);
}

static void make(Studio *studio, Beside *b, int at)
{
    const Project *project = &studio->project;
    drop(b);
    b->body = kept_hold(project->screens[at].body);
    b->data = data_of(studio);
    Project *one = calloc(1, sizeof *one);
    char *text = NULL;
    if (one && project_copy(one, project)) {
        one->opens = at;
        free(one->moves);
        one->moves = NULL;
        text = project_screens_document(one);
    }
    if (one) project_clear(one);
    free(one);
    b->player = text ? flow_dress(studio, stage_player(text, b->why, sizeof b->why)) : NULL;
    b->at = 0;
    free(text);
}

void beside_frame(Studio *studio, Beside *b)
{
    const int at = held_at(studio, b);
    if (!beside_width(studio, b, studio->size.columns)) return;
    const Project *project = &studio->project;
    const ArgandTimeUs want = (ArgandTimeUs)(studio->playhead * 1e6);
    char *data = data_of(studio);
    const bool other = b->body != project->screens[at].body || !b->data || !data || strcmp(b->data, data);
    free(data);
    if (other || (b->player && want < b->at)) make(studio, b, at);
    if (!b->player) return;
    b->at = want;
    if (argand_scene_project_advance(b->player, want, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
        argand_scene_project_render(b->player, &b->frame, NULL) != ARGAND_RESULT_OK) b->frame = NULL;
}

void beside_paint(Studio *studio, const Beside *b, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const int at = held_at(studio, b);
    if (at < 0) return;
    const ArgandKitStory *s = argand_kit_now();
    const Project *project = &studio->project;
    const int cw = project->columns < w - 2 ? project->columns : w - 2, ch = project->rows < h - 3 ? project->rows : h - 3;
    if (cw < 4 || ch < 2) return;
    const int left = x + (w - cw) / 2, top = y + 1 + (h - 3 - ch) / 2;
    const ArgandKitFrame edge = {.line = s->line};
    argand_kit_frame(ink, left - 1, top - 1, cw + 2, ch + 2, &edge);
    argand_kit_clear(ink, left, top, cw, ch, s->ink);
    if (b->frame) argand_kit_blit(ink, left, top, cw, ch, b->frame, 1.0);
    else if (b->why[0]) { const ArgandKitType why = {.fg = s->bad, .max = cw}; argand_kit_type(ink, left, top, b->why, &why); }
    argand_kit_hits_add(&studio->hits, ink, left - 1, top - 1, cw + 2, ch + 2, HIT_MAP_SCREEN, at);
    const ArgandKitType name = {.fg = s->dim, .max = w - 12};
    argand_kit_type(ink, left, top + ch + 1, project->screens[at].name, &name);
    const int n = argand_kit_measure("put away", 0);
    if (cw > n + 8) {
        argand_kit_text(ink, left + cw - n, top + ch + 1, "put away", s->c);
        argand_kit_hits_add(&studio->hits, ink, left + cw - n, top + ch + 1, n, 1, HIT_MAP_BESIDE, at);
    }
}

/* The row under the stage: which screen it is, or from 160 columns all of them, each with a mark that holds it beside.
 * Returns the columns it took. */
int beside_names(Studio *studio, const Beside *b, const ArgandKitInk *ink, int x, int y, int room)
{
    const ArgandKitStory *s = argand_kit_now();
    const Project *project = &studio->project;
    if (project->screen_count < 2) return 0;
    char text[120];
    if (studio->size.columns < WIDE) {
        snprintf(text, sizeof text, "%s \xc2\xb7 screen %d of %d", project->screens[project->screen_at].name, project->screen_at + 1, project->screen_count);
        const ArgandKitType words = {.fg = s->text, .max = room};
        argand_kit_type(ink, x, y, text, &words);
        const int n = argand_kit_measure(text, 0);
        return n < room ? n : room;
    }
    int at = x;
    for (int i = 0; i < project->screen_count; ++i) {
        const bool on = i == project->screen_at, held = !strcmp(b->id, project->screens[i].id);
        snprintf(text, sizeof text, " %d %s ", i + 1, project->screens[i].name);
        const int n = argand_kit_measure(text, 0);
        if (at + n + 3 > x + room) { argand_kit_text(ink, at, y, "\xe2\x80\xa6", s->dim); at += 1; break; }
        argand_kit_fill(ink, at, y, n, 1, on ? argand_kit_alpha(s->c, 0.92) : argand_kit_alpha(s->raised, 0.9));
        argand_kit_text(ink, at, y, text, on ? s->ink : s->text);
        argand_kit_hits_add(&studio->hits, ink, at, y, n, 1, HIT_MAP_SCREEN, i);
        at += n;
        if (!on) {
            argand_kit_text(ink, at, y, held ? "-" : "+", held ? s->b : s->dim);
            argand_kit_hits_add(&studio->hits, ink, at, y, 1, 1, HIT_MAP_BESIDE, i);
        }
        at += 2;
    }
    return at - x;
}

/* A broken line round each piece that is hidden now, with its name and what shows it. */
void beside_hidden(Studio *studio, PartView *view, const ArgandKitInk *ink, int mx, int my)
{
    if (studio->hidden_out || part_runs(view)) return;
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0}, line = argand_kit_alpha(s->dim, 0.9);
    const Project *project = &studio->project;
    for (int i = 0; i < project->count; ++i) {
        const Piece *piece = &project->pieces[i];
        if (!part_hidden(studio, view, piece->id)) continue;
        int box[4];
        piece_box(studio, piece, box);
        const int x = mx + box[0], y = my + box[1], w = box[2], h = box[3];
        if (w < 1 || h < 1) continue;
        for (int k = 0; k < w; k += 2) {
            argand_kit_glyph(ink, x + k, y, "\xe2\x94\x84", line, none);
            if (h > 1) argand_kit_glyph(ink, x + k, y + h - 1, "\xe2\x94\x84", line, none);
        }
        for (int k = 1; k + 1 < h; ++k) {
            argand_kit_glyph(ink, x, y + k, "\xe2\x94\x8a", line, none);
            if (w > 1) argand_kit_glyph(ink, x + w - 1, y + k, "\xe2\x94\x8a", line, none);
        }
        char name[96], text[420], words[260];
        piece_title(piece, name, sizeof name);
        int n = snprintf(text, sizeof text, " %s (hidden now) ", name);
        char *is = sj_get(piece->fields, "shownWhen.expression");
        if (is && w > 60) { shown_words(project, is, words, sizeof words); (void)snprintf(text + n, sizeof text - (size_t)n, " shown when %s ", words); }
        free(is);
        const ArgandKitType quiet = {.fg = s->dim, .max = w > 4 ? w - 3 : w};
        argand_kit_type(ink, w > 4 ? x + 2 : x, h > 2 ? y + 1 : y, text, &quiet);
    }
}
