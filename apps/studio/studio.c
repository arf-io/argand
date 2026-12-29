/* Argand Stage: where the work is made.
 *
 * One component draws the whole desk: a shelf of materials, the stage (the
 * project as a live scene), the material desk, the timeline and the code
 * sheet. Everything on the stage is the SDK's own output; Argand Stage only
 * edits the document it is compiled from. */
#include "connections.h"
#include "flow.h"
#include "studio.h"

#include <argand/clipboard.h>
#include <argand/picture.h>
#include <argand/picture_view.h>

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef ARGAND_KIT_WEB_PAGE
#include <unistd.h>
#endif

enum { HIT_SHELF = 1, HIT_LAYER, HIT_STAGE, HIT_HANDLE, HIT_MOCKING, HIT_MODE, HIT_LANG, HIT_SHEET, HIT_DESK, HIT_SHELF_AREA, HIT_BUTTON,
       HIT_SHELF_GROUP, HIT_SHELF_FILTER, HIT_BAR_TAB, HIT_SHELF_PACK, HIT_NAME, HIT_LOOK, HIT_OTHER_LOOKS, HIT_LOOK_AREA, HIT_SHELF_ITEM, HIT_PLACED, HIT_SHELF_COMPONENT, HIT_PLACED_AREA };
enum { HIT_LAYERS_ALL = 60, HIT_LAYERS_AREA, HIT_PIECE_NAME, HIT_HELP };  /* the pieces under the bar: their heading, the list, the name */
/* The order in which Tab goes: the top bar, the left bar with its rows and the pieces under them, the stage, the code, the
 * examples that lie over the stage, and the timeline. */
enum { SECTION_BAR = 1, SECTION_STAGE = 30000, SECTION_LOOKS = 40000, SECTION_CODE = 50000, SECTION_TIME = 60000 };
enum { AREA_STAGE, AREA_DESK, AREA_TIME, AREA_CODE };

int timeline_hit_time(void);
int timeline_hit_key(void);
int timeline_hit_play(void);
int timeline_hit_loop(void);
void key_move(Studio *studio, int lane, int key, double seconds);
void key_ease(Studio *studio, int lane, int key);

static int area;
void studio_desk_area(void) { area = AREA_DESK; }
bool studio_desk_has_keys(void) { return area == AREA_DESK; }

static void look_step(Studio *studio, int by);
static void look_place(Studio *studio, int tile);
static bool component_place(Studio *studio, int component, int tile);
static void look_follow(Studio *studio, const ArgandKitHit *hit);

/* ---- geometry -------------------------------------------------------- */

void piece_box(const Studio *studio, const Piece *piece, int box[4])
{
    static const char *const names[4] = {"x", "y", "width", "height"};
    box[0] = piece->x; box[1] = piece->y; box[2] = piece->w; box[3] = piece->h;
    if (!piece->motion) return;
    for (int k = 0; k < 4; ++k) {
        char *track = sj_get(piece->motion, names[k]);
        Lane lane;
        if (track && lane_read(track, &lane)) box[k] = (int)floor(lane_sample(&lane, studio->playhead) + 0.5);
        free(track);
    }
    if (box[2] < 1) box[2] = 1;
    if (box[3] < 1) box[3] = 1;
}

static bool box_has(const int box[4], int cx, int cy)
{
    return cx >= box[0] && cx < box[0] + box[2] && cy >= box[1] && cy < box[1] + box[3];
}

/* The topmost piece drawn at a design cell, or the next one beneath `below` (wrapping). */
static int piece_under(const Studio *studio, int cx, int cy, int below)
{
    int first = -1, after = -1;
    bool passed = below < 0;
    for (int i = studio->project.count - 1; i >= 0; --i) {
        int box[4];
        piece_box(studio, &studio->project.pieces[i], box);
        if (!box_has(box, cx, cy)) { if (i == below) passed = true; continue; }
        if (first < 0) first = i;
        if (passed && after < 0 && i != below) after = i;
        if (i == below) passed = true;
    }
    return after >= 0 ? after : first;
}

static int piece_at(const Studio *studio, int cx, int cy) { return piece_under(studio, cx, cy, -1); }

void studio_show_desk(Studio *studio)
{
    if (studio->selected < 0 && studio->resource < 0 && !studio->pending_op[0]) {
        studio->bar_back = studio->bar_shelf;
        studio->screen_scroll = studio->desk.scroll;
    }
    studio->bar_shelf = studio->bar_placed = studio->bar_screens = false;
}

void studio_deeper(Studio *studio)
{
    const int most = (int)(sizeof studio->under / sizeof studio->under[0]);
    if (studio->under_count == most) memmove(&studio->under[0], &studio->under[1], (size_t)--studio->under_count * sizeof studio->under[0]);
    struct Under under = {.part = studio->part, .focus = studio->desk.focus, .scroll = studio->desk.scroll, .rest = studio->desk.rest, .shelf = studio->bar_shelf};
    if (studio->selected >= 0 && studio->selected < studio->project.count)
        snprintf(under.piece, sizeof under.piece, "%s", studio->project.pieces[studio->selected].id);
    if (studio->resource >= 0 && studio->resource < studio->project.command_count)
        command_op_id(studio->project.commands[studio->resource], NULL, 0, under.resource, sizeof under.resource);
    studio->under[studio->under_count++] = under;
}

void studio_back(Studio *studio)
{
    struct Under under = {.part = -1, .focus = -1, .scroll = studio->screen_scroll, .rest = studio->screen_scroll, .shelf = studio->bar_back};
    if (studio->under_count) under = studio->under[--studio->under_count];
    studio->selected = under.piece[0] ? project_find(&studio->project, under.piece) : -1;
    studio->resource = under.resource[0] ? project_command_find(&studio->project, under.resource) : -1;
    studio->part = studio->selected >= 0 ? under.part : -1;
    studio->desk.focus = under.focus;
    if (under.focus >= 0) area = AREA_DESK;
    studio->desk.scroll = under.scroll;
    studio->desk.rest = under.rest;
    studio->bar_shelf = under.shelf;
    studio->pending_op[0] = 0;
    studio->editing = false;
    studio->key_lane = studio->key_index = -1;
}

void studio_show_screen(Studio *studio)
{
    studio->selected = studio->part = studio->resource = studio->hover = -1;
    studio->key_lane = studio->key_index = -1;
    studio->pending_op[0] = 0;
    studio->editing = studio->naming = studio->pieces.naming = studio->shelf_typing = studio->length_focus = studio->length_typing = false;
    studio->desk.focus = -1;
    studio->desk.scroll = 0;
    studio->drag = DRAG_NONE;
    studio->bar_shelf = studio->bar_back = studio->bar_placed = studio->bar_screens = studio->bar_when = false;
    studio->under_count = studio->screen_scroll = 0;
}

static void select_piece(Studio *studio, int index)
{
    const bool had = studio->selected >= 0 || studio->resource >= 0 || studio->pending_op[0];
    if (index >= 0) studio_show_desk(studio);
    else if (had) studio->bar_shelf = studio->bar_back;       /* the tab that was there before */
    if (studio->resource >= 0 || studio->pending_op[0]) {
        studio->resource = -1;
        studio->pending_op[0] = 0;
        studio->desk.focus = -1;
        studio->editing = false;
    }
    studio->under_count = 0;
    if (index < 0 && had) studio->desk.scroll = studio->screen_scroll;        /* the screen's own rows, where they were */
    if (studio->selected != index) {
        studio->part = -1;
        studio->desk.focus = -1;
        if (index >= 0) studio->desk.scroll = 0;
        studio->editing = false;
        studio->key_lane = studio->key_index = -1;
        studio->lane_scroll = 0;
    }
    studio->selected = index;
}

void studio_deselect(Studio *studio) { select_piece(studio, -1); }

void studio_row_leave(Studio *studio)
{
    studio->desk.focus = -1;
    studio->desk.scroll = studio->desk.rest;        /* a row cut off at the edge was brought into view */
    area = AREA_STAGE;         /* the arrows move the piece again */
}

void studio_select(Studio *studio, int index) { select_piece(studio, index); }

void studio_desk_focus(Studio *studio, int row)
{
    studio->bar_when = false;       /* a row of the desk is what gets the keys, so the desk is what shows */
    studio->desk.focus = row;
    area = AREA_DESK;
}

/* Pull a moving edge onto anything it nearly lines up with. */
static bool snap(int *start, int size, const int *lines, int count, int *guide)
{
    for (int i = 0; i < count; ++i) {
        const int line = lines[i];
        const int offsets[3] = {0, size, size / 2};
        for (int k = 0; k < 3; ++k) {
            const int delta = line - (*start + offsets[k]);
            if (delta >= -1 && delta <= 1) { *start += delta; *guide = line; return true; }
        }
    }
    return false;
}

static void snap_piece(Studio *studio, Piece *piece)
{
    int xs[3 + PROJECT_PIECES * 2], ys[3 + PROJECT_PIECES * 2], nx = 0, ny = 0;
    xs[nx++] = 0; xs[nx++] = studio->project.columns / 2; xs[nx++] = studio->project.columns;
    ys[ny++] = 0; ys[ny++] = studio->project.rows / 2; ys[ny++] = studio->project.rows;
    for (int i = 0; i < studio->project.count; ++i) {
        const Piece *other = &studio->project.pieces[i];
        if (other == piece) continue;
        xs[nx++] = other->x; xs[nx++] = other->x + other->w;
        ys[ny++] = other->y; ys[ny++] = other->y + other->h;
    }
    studio->guide_x_on = snap(&piece->x, piece->w, xs, nx, &studio->guide_x);
    studio->guide_y_on = snap(&piece->y, piece->h, ys, ny, &studio->guide_y);
}

/* ---- edits ----------------------------------------------------------- */

/* Whether a piece is a background: a picture that fills its box, made to have others in front of it. */
static bool is_background(const Piece *piece)
{
    static const char *const ops[] = {"backdrop", "layer-view", "particle-view", "particle-effect"};
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; ++i) if (!strcmp(piece->op, ops[i])) return true;
    if (strcmp(piece->op, "shade")) return false;
    char *background = sj_get(piece->fields, "background");
    const bool is = background != NULL;
    free(background);
    return is;
}

bool studio_settle_background(Studio *studio, bool always)
{
    Project *project = &studio->project;
    if (studio->selected < 0 || studio->selected >= project->count) return false;
    if (!always && !is_background(&project->pieces[studio->selected])) return false;
    bool beneath = false;
    while (studio->selected > 0 && !is_background(&project->pieces[studio->selected - 1])) {
        studio->selected = project_reorder(project, studio->selected, -1);
        beneath = true;
    }
    return beneath;
}

bool studio_full(Studio *studio, const char *what)
{
    if (studio->project.count < PROJECT_PIECES) return false;
    studio_status(studio, true, "%s: the screen holds %d pieces, the most it can. Remove one first.", what, PROJECT_PIECES);
    return true;
}

typedef struct Placement { const Starter *starter; int x, y; bool under, beneath; } Placement;

static void apply_place(Studio *studio, void *context)
{
    Placement *placement = context;
    const Starter *starter = placement->starter;
    /* A piece larger than the screen is cut to it. */
    const int w = starter->w < studio->project.columns ? starter->w : studio->project.columns;
    const int h = starter->h < studio->project.rows ? starter->h : studio->project.rows;
    Piece *piece = project_add(&studio->project, starter->op, "{}", placement->x - w / 2, placement->y - h / 2, w, h);
    if (!piece) return;
    if (piece->x + piece->w > studio->project.columns) piece->x = studio->project.columns - piece->w;
    if (piece->y + piece->h > studio->project.rows) piece->y = studio->project.rows - piece->h;
    if (piece->x < 0) piece->x = 0;
    if (piece->y < 0) piece->y = 0;
    piece_call(piece, starter->label);
    char *fields = starter_resolve(starter->fields, studio->project.story, piece->id);
    if (fields) piece_set_fields(piece, fields);
    free(fields);
    if (starter->commands) {
        /* What the piece brings with it: resources it names and elements inside it. */
        char *parts = starter_resolve(starter->commands, studio->project.story, piece->id);
        piece_set_parts(piece, parts);
        free(parts);
    }
    studio->selected = studio->project.count - 1;
    /* A background goes beneath what is already placed, so it never covers the work. */
    placement->beneath = studio_settle_background(studio, placement->under);
}

/* The piece just placed is what the desk shows, in place of a row, a part, a resource or a file asked for; what it showed
 * before is where Escape goes back to. */
void studio_placed(Studio *studio, int before, int scroll, bool shelf)
{
    if (before < 0 && !studio->under_count) { studio->bar_back = shelf; studio->screen_scroll = scroll; }
    studio->under_count = 0;
    studio->part = studio->resource = -1;
    studio->pending_op[0] = 0;
    studio->editing = false;
    studio->desk.focus = -1;
    studio->desk.scroll = 0;
    studio->bar_shelf = studio->bar_placed = studio->bar_screens = false;
}

/* Place a starter at the centre of what the stage shows, selected. */
static void place(Studio *studio, int starter_index)
{
    const Starter *starter = starter_at(starter_index);
    if (!starter) return;
    char refused[96];
    snprintf(refused, sizeof refused, "%s was not placed", starter->label);
    if (studio_full(studio, refused)) return;
    const int view_cols = studio->view_cols > 0 ? studio->view_cols : studio->project.columns;
    const int view_rows = studio->view_rows > 0 ? studio->view_rows : studio->project.rows;
    Placement placement = {starter, studio->pan_x + view_cols / 2, studio->pan_y + view_rows / 2, !strcmp(starter->group, "ATMOSPHERE"), false};
    const int before = studio->selected, scroll = studio->desk.scroll;
    const bool shelf = studio->bar_shelf;
    if (stage_try(studio, apply_place, &placement, starter->label)) {
        studio_placed(studio, before, scroll, shelf);
        studio_status(studio, false, placement.beneath ? "%s placed beneath the other pieces; ] brings it forward. Drag it, pull its handles, or change it on the desk."
                                                       : "%s placed. Drag it, pull its handles, or change it on the desk.", starter->label);
    } else studio->selected = before;
}

/* ---- a model from a file --------------------------------------------- */

/* Whether a line is a path that ends in this, in small or large letters. */
static bool path_ends(const char *text, size_t length, const char *end)
{
    char path[1024], full[1024];
    const char *newline = length ? memchr(text, '\n', length) : NULL;
    if (!length || length >= sizeof path || (newline && newline != text + length - 1)) return false;
    memcpy(path, text, length);
    path[length] = 0;
    file_path_clean(path, full, sizeof full);
    const size_t n = strlen(full), m = strlen(end);
    bool same = n > m;
    for (size_t i = 0; same && i < m; ++i) same = (full[n - m + i] >= 'A' && full[n - m + i] <= 'Z' ? full[n - m + i] + 32 : full[n - m + i]) == end[i];
    return same;
}

bool looks_like_obj_path(const char *text, size_t length) { return path_ends(text, length, ".obj"); }

bool looks_like_picture_path(const char *text, size_t length)
{
    return path_ends(text, length, ".png") || path_ends(text, length, ".jpg") || path_ends(text, length, ".jpeg") || path_ends(text, length, ".gif");
}

/* A resource read from a file takes the place of the one a piece names, wherever that is: one of its parts, or one of the
 * screen's own. A piece that names none yet gets it as a part. */
static void put_resource(Studio *studio, Piece *piece, const char *id, const char *resource)
{
    bool placed = false;
    for (int k = 0; k < piece->part_count && !placed; ++k) {
        char part[64];
        command_op_id(piece->parts[k], NULL, 0, part, sizeof part);
        if (strcmp(part, id)) continue;
        free(piece->parts[k]);
        piece->parts[k] = sj_dup(resource);
        placed = true;
    }
    const int command = placed ? -1 : project_command_find(&studio->project, id);
    if (command >= 0) placed = project_command_put(&studio->project, command, resource);
    if (placed) return;
    char *parts = piece_parts_json(piece);
    SjBuffer list = {0};
    sj_puts(&list, "[");
    if (parts && strcmp(parts, "[]")) { sj_put(&list, parts + 1, strlen(parts) - 2); sj_puts(&list, ","); }
    sj_puts(&list, resource);
    sj_puts(&list, "]");
    char *joined = sj_take(&list);
    if (joined) piece_set_parts(piece, joined);
    free(joined);
    free(parts);
}

/* The first starter of an op, placed. False when it was not. */
static bool place_op(Studio *studio, const char *op)
{
    const int count = studio->project.count;
    for (int k = 0; k < starter_count(); ++k)
        if (!strcmp(starter_at(k)->op, op)) { place(studio, k); break; }
    return studio->project.count > count;
}

typedef struct ModelLoad { int piece; const char *base64; bool colored; } ModelLoad;

/* The Model's mesh becomes the file, wherever the Model names it from: one of
 * its parts, or one of the screen's resources. The camera fits it. */
static void apply_model(Studio *studio, void *context)
{
    const ModelLoad *load = context;
    Piece *piece = &studio->project.pieces[load->piece];
    char id[64] = "";
    char *named = sj_get(piece->fields, "mesh");
    if (!named || !sj_string(named, id, sizeof id) || !id[0]) snprintf(id, sizeof id, "%s-mesh", piece->id);
    free(named);
    SjBuffer out = {0};
    sj_puts(&out, "{\"op\":\"mesh\",\"id\":");
    sj_put_string(&out, id);
    sj_puts(&out, ",\"objBase64\":");
    sj_put_string(&out, load->base64);
    sj_puts(&out, "}");
    char *mesh = sj_take(&out);
    if (!mesh) return;
    put_resource(studio, piece, id, mesh);
    char *quoted = sj_quote(id);
    char *fields = quoted ? sj_set(piece->fields, "mesh", quoted) : NULL;
    char *fitted = fields ? sj_set(fields, "distance", "0") : NULL;
    /* A real model is drawn as its faces (its edges would cover them); its own colours, when it has them, untinted. */
    char *drawn = fitted ? sj_set(fitted, "draw", "\"faces\"") : NULL;
    char *tinted = drawn && load->colored ? sj_set(drawn, "tint", "\"#ffffff\"") : NULL;
    if (tinted) piece_set_fields(piece, tinted);
    else if (drawn) piece_set_fields(piece, drawn);
    free(quoted); free(fields); free(fitted); free(drawn); free(tinted); free(mesh);
}

bool model_load_obj(Studio *studio, const char *path)
{
    char why[600], full[1024];
    size_t count = 0;
    unsigned char *data = file_bytes(path, why, sizeof why, &count, full, sizeof full);
    if (!data) { studio_status(studio, true, "%s", why); return false; }
    const char *name = strrchr(full, '/') ? strrchr(full, '/') + 1 : full;
    if (memchr(data, 0, count)) {
        free(data);
        studio_status(studio, true, "%s holds a NUL byte: it is not an OBJ text file.", name);
        return false;
    }
    /* What it holds, for the status line; a file with no faces would draw nothing. */
    long vertices = 0, faces = 0;
    bool colored = false;
    for (size_t i = 0; i < count;) {
        size_t j = i;
        while (j < count && (data[j] == ' ' || data[j] == '\t')) ++j;
        if (j + 1 < count && (data[j + 1] == ' ' || data[j + 1] == '\t')) {
            vertices += data[j] == 'v';
            faces += data[j] == 'f';
            if (data[j] == 'v' && !colored) {
                /* "v x y z r g b": six numbers. */
                int words = 0;
                for (size_t k = j + 1; k < count && data[k] != '\n' && data[k] != '\r' && data[k] != '#'; ++k)
                    words += data[k] != ' ' && data[k] != '\t' && (data[k - 1] == ' ' || data[k - 1] == '\t');
                colored = words == 6;
            }
        }
        while (i < count && data[i] != '\n' && data[i] != '\r') ++i;
        ++i;
    }
    if (!faces) {
        free(data);
        studio_status(studio, true, "%s has no faces (no f lines): there is nothing to draw.", name);
        return false;
    }
    char *base64 = base64_of(data, count);
    free(data);
    if (!base64) { studio_status(studio, true, "Out of memory."); return false; }
    /* Into the selected Model, or a new one from the shelf, which goes again if the file is refused. */
    const bool selected = studio->selected >= 0 && studio->selected < studio->project.count &&
                          !strcmp(studio->project.pieces[studio->selected].op, "model-view");
    Project before = {0};
    const int was_selected = studio->selected;
    if (!selected) project_copy(&before, &studio->project);
    if (!selected) {
        if (!place_op(studio, "model-view")) { free(base64); project_clear(&before); return false; }
    }
    studio->part = -1;
    ModelLoad load = {studio->selected, base64, colored};
    const bool ok = stage_try(studio, apply_model, &load, name);
    free(base64);
    /* The scene's refusal names the command; the file's own fault reads better alone. */
    const char *fault = ok ? NULL : strstr(studio->status, "OBJ ");
    if (fault) {
        char reason[300];
        snprintf(reason, sizeof reason, "%s", fault);
        studio_status(studio, true, "%s: %s", name, reason);
    }
    if (!ok && !selected) {
        /* The Model placed for it goes too: what is left is the screen as it was. */
        project_clear(&studio->project);
        studio->project = before;
        studio->selected = was_selected;
        stage_rebuild(studio);
        history_push(&studio->history, &studio->project);
    } else if (!selected) project_clear(&before);
    if (ok) studio_status(studio, false, "%s: %ld vertices, %ld faces, %zu KiB, in %s; the camera fits it.", name, vertices, faces,
                          (count + 1023) / 1024, studio->project.pieces[studio->selected].id);
    return ok;
}

/* ---- a picture from a file ------------------------------------------- */

typedef struct PictureLoad { int piece; const char *base64; uint32_t width, height; bool placed; } PictureLoad;

/* The Picture's image becomes the file. One placed for it is as high as the picture's shape asks for, and shows all of it. */
static void apply_picture(Studio *studio, void *context)
{
    const PictureLoad *load = context;
    Piece *piece = &studio->project.pieces[load->piece];
    char id[64] = "";
    char *named = sj_get(piece->fields, "image");
    if (!named || !sj_string(named, id, sizeof id) || !id[0]) snprintf(id, sizeof id, "%.50s-picture", piece->id);
    free(named);
    SjBuffer out = {0};
    sj_puts(&out, "{\"op\":\"image\",\"id\":");
    sj_put_string(&out, id);
    sj_puts(&out, ",\"base64\":");
    sj_put_string(&out, load->base64);
    sj_puts(&out, "}");
    char *image = sj_take(&out);
    if (!image) return;
    put_resource(studio, piece, id, image);
    free(image);
    char *quoted = sj_quote(id), *fields = quoted ? sj_set(piece->fields, "image", quoted) : NULL;
    if (fields && load->placed) {
        static const char *const starters[] = {"fit", "alignX", "alignY", "nearest"};
        for (size_t i = 0; fields && i < sizeof starters / sizeof *starters; ++i) {
            char *plain = sj_set(fields, starters[i], NULL);
            free(fields);
            fields = plain;
        }
        const int middle = piece->y + piece->h / 2;
        const ArgandCellSize whole = argand_picture_cells(load->width, load->height, (ArgandCellSize){0}, (uint32_t)piece->w);
        piece->h = whole.rows < (uint32_t)studio->project.rows ? (int)whole.rows : studio->project.rows;
        piece->y = (int)argand_kit_clamp(middle - piece->h / 2, 0, studio->project.rows - piece->h);
    }
    if (fields) piece_set_fields(piece, fields);
    free(quoted);
    free(fields);
}

bool picture_load(Studio *studio, const char *path)
{
    char why[600], full[1024];
    size_t count = 0;
    unsigned char *data = file_bytes(path, why, sizeof why, &count, full, sizeof full);
    if (!data) { studio_status(studio, true, "%s", why); return false; }
    const char *name = strrchr(full, '/') ? strrchr(full, '/') + 1 : full;
    /* Read here first: the file's own fault says more than the scene's refusal of the command it would be in. */
    ArgandPicture *picture = NULL;
    ArgandPictureReport report;
    if (argand_picture_decode((ArgandByteView){(const char *)data, count}, NULL, NULL, &picture, &report) != ARGAND_RESULT_OK) {
        free(data);
        studio_status(studio, true, "%s: %s", name, report.reason);
        return false;
    }
    const ArgandPictureInfo info = argand_picture_info(picture);
    argand_picture_release(picture);
    char *base64 = base64_of(data, count);
    free(data);
    if (!base64) { studio_status(studio, true, "Out of memory."); return false; }
    char *const held = studio->resource >= 0 && studio->resource < studio->project.command_count ? studio->project.commands[studio->resource] : NULL;
    char op[32] = "", in[64] = "";
    if (held) command_op_id(held, op, sizeof op, in, sizeof in);
    bool ok;
    if (!strcmp(op, "image")) {
        /* The desk shows one of the screen's own images: it is that one's file. */
        Row row = {.kind = ROW_VALUE, .resource = true, .value_kind = FIELD_STRING, .path = "base64", .label = "base64"};
        char *quoted = sj_quote(base64);
        ok = quoted && form_set(studio, &row, quoted);
        free(quoted);
    } else {
        /* Into the selected Picture, or a new one from the shelf, which goes again if the file is refused. */
        const bool selected = studio->selected >= 0 && studio->selected < studio->project.count &&
                              !strcmp(studio->project.pieces[studio->selected].op, "image-view");
        Project before = {0};
        const int was_selected = studio->selected;
        if (!selected) {
            project_copy(&before, &studio->project);
            if (!place_op(studio, "image-view")) { free(base64); project_clear(&before); return false; }
        }
        studio->part = -1;
        PictureLoad load = {studio->selected, base64, info.width, info.height, !selected};
        ok = stage_try(studio, apply_picture, &load, name);
        if (!ok && !selected) {
            project_clear(&studio->project);
            studio->project = before;
            studio->selected = was_selected;
            stage_rebuild(studio);
            history_push(&studio->history, &studio->project);
        } else if (!selected) project_clear(&before);
        if (ok) snprintf(in, sizeof in, "%s", studio->project.pieces[studio->selected].id);
    }
    free(base64);
    if (!ok) return false;
    char frames[40] = "";
    if (info.frames > 1) snprintf(frames, sizeof frames, "%u frames of ", (unsigned)info.frames);
    studio_status(studio, false, "%s: %s%u by %u pixels, %zu KiB, in %s.%s%s", name, frames, (unsigned)info.width, (unsigned)info.height, (count + 1023) / 1024, in,
                  report.reason[0] ? " " : "", report.reason);
    return true;
}

static void apply_remove(Studio *studio, void *context)
{
    int *const uses = context;
    /* Its resources leave with it: commands whose id begins "<id>-". */
    const Piece *piece = &studio->project.pieces[studio->selected];
    char prefix[64];
    snprintf(prefix, sizeof prefix, "%s-", piece->id);
    for (int k = studio->project.command_count - 1; k >= 0; --k) {
        char *name = sj_get(studio->project.commands[k], "id"), id[64] = "";
        if (name) sj_string(name, id, sizeof id);
        free(name);
        if (!strncmp(id, prefix, strlen(prefix))) project_command_put(&studio->project, k, NULL);
    }
    *uses = project_piece_renamed(&studio->project, piece->id, NULL);
    project_remove(&studio->project, studio->selected);
    studio->selected = -1;
}

static void remove_piece(Studio *studio)
{
    char name[sizeof studio->project.pieces[0].id];
    const int was = studio->selected;
    int uses = 0;
    snprintf(name, sizeof name, "%s", studio->project.pieces[was].id);
    if (stage_try(studio, apply_remove, &uses, "remove")) {
        if (uses) studio_status(studio, false, "%s is removed, with the %d way%s it started a move or gave data. Ctrl+Z brings it all back.", name, uses, uses == 1 ? "" : "s");
        else studio_status(studio, false, "%s is removed. Ctrl+Z brings it back.", name);
    }
    else studio->selected = was;
}

static void apply_duplicate(Studio *studio, void *context)
{
    (void)context;
    const Piece source = studio->project.pieces[studio->selected];
    Piece *copy = project_add(&studio->project, source.op, source.fields, source.x + 2, source.y + 1, source.w, source.h);
    if (!copy) return;
    piece_call(copy, source.called);
    if (source.motion) piece_set_motion(copy, source.motion);
    copy->data = source.data ? sj_dup(source.data) : NULL;
    copy->placed = source.placed ? sj_dup(source.placed) : NULL;   /* A copy follows the same component. */
    /* Its parts come too, under the copy's own ids. */
    char id[48];
    snprintf(id, sizeof id, "%s", copy->id);
    snprintf(copy->id, sizeof copy->id, "%s", source.id);
    char *parts = piece_parts_json(&source);
    piece_set_parts(copy, parts);
    free(parts);
    piece_rename_alone(copy, id);
    studio->selected = studio->project.count - 1;
}

static void duplicate(Studio *studio)
{
    if (studio->selected < 0 || studio->selected >= studio->project.count) return;
    char name[sizeof studio->project.pieces[0].id], refused[96];
    snprintf(name, sizeof name, "%s", studio->project.pieces[studio->selected].id);
    snprintf(refused, sizeof refused, "%s was not copied", name);
    const int was = studio->selected;
    if (studio_full(studio, refused)) return;
    if (!stage_try(studio, apply_duplicate, NULL, "duplicate")) { studio->selected = was; return; }
    studio_status(studio, false, "%s is a copy of %s, in front of the others and selected. Drag it to its place.",
                  studio->project.pieces[studio->selected].id, name);
}

static void apply_reorder(Studio *studio, void *context)
{
    studio->selected = project_reorder(&studio->project, studio->selected, *(const int *)context);
}

/* One step towards the front (1) or the back (-1), and where that leaves the piece. */
static void reorder(Studio *studio, int step)
{
    const int count = studio->project.count, was = studio->selected, other = was + step;
    const char *name = studio->project.pieces[was].id;
    if (other < 0 || other >= count) {
        studio_status(studio, false, count < 2 ? "%s is the only piece." : step > 0 ? "%s is the front piece already." : "%s is the back piece already.", name);
        return;
    }
    if (!stage_try(studio, apply_reorder, &step, "reorder")) { studio->selected = was; return; }
    studio_status(studio, false, "%s is %s %s now, %d of %d from the front.", studio->project.pieces[other].id, step > 0 ? "in front of" : "behind",
                  studio->project.pieces[was].id, count - other, count);
}

static void commit(Studio *studio)
{
    timeline_settle(studio);
    edit_record(studio);
}

static void slot_update(Studio *studio, const Piece *piece)
{
    char *json = piece_slot(piece);
    if (json && !stage_command(studio, json)) studio->rebuild = true;
    free(json);
}

void studio_undo(Studio *studio, bool redo)
{
    edits_release(studio);
    /* The answer about the Gallery is not one of the changes: it stays as it is. */
    char share[sizeof studio->project.share], share_date[sizeof studio->project.share_date];
    snprintf(share, sizeof share, "%s", studio->project.share);
    snprintf(share_date, sizeof share_date, "%s", studio->project.share_date);
    /* Undo leaves the state it is at, redo reaches the next: a component changed from the desk goes with it. */
    char *state = redo ? NULL : history_text(&studio->history, 0), viewed[48] = "";
    if (studio->project.screen_count) snprintf(viewed, sizeof viewed, "%s", studio->project.screens[studio->project.screen_at].id);
    const bool ok = redo ? history_redo(&studio->history, &studio->project) : history_undo(&studio->history, &studio->project);
    if (ok && redo) state = history_text(&studio->history, 0);
    if (ok) packs_history(studio, state, redo);
    free(state);
    snprintf(studio->project.share, sizeof studio->project.share, "%s", share);
    snprintf(studio->project.share_date, sizeof studio->project.share_date, "%s", share_date);
    if (!ok) { studio_status(studio, false, redo ? "Nothing to redo." : "Nothing to undo."); return; }
    if (studio->selected >= studio->project.count) studio->selected = -1;
    studio->rebuild = true;
    studio->unsaved = studio->edited = true;
    studio->code_stale = true;
    several_undone(studio, viewed);
    studio_status(studio, false, redo ? "Redone." : "Undone.");
}

bool studio_save(Studio *studio)
{
    if (!studio->file_given) return library_save(studio);
    char *text = project_save(&studio->project);
    char *pretty = text ? sj_pretty(text, 1) : NULL;
    FILE *file = pretty ? fopen(studio->file, "w") : NULL;
    bool ok = file && fputs(pretty, file) >= 0;
    if (file && fclose(file)) ok = false;      /* a full disk is told of here */
    free(text);
    free(pretty);
    studio_saved(studio, ok);
    if (ok) studio_status(studio, false, "Saved %s, a file outside your library.", studio->file);
    else studio_status(studio, true, "Could not write %s", studio->file);
    return ok;
}

bool studio_open(Studio *studio, const char *path)
{
    studio->natural = 0.0;
    /* A library file is told by its name: the folder is the library's own. */
    const char *slash = strrchr(path, '/'), *shown = slash && library_holds(path) ? slash + 1 : path;
    FILE *file = fopen(path, "r");
    if (!file) {
        const bool gone = errno == ENOENT;
        if (slash && !strncmp(path, library_path(), strlen(library_path()))) shown = slash + 1;
        studio_status(studio, true, gone ? "%s is not there any more, so it cannot be opened." : "%s cannot be read.", shown);
        return false;
    }
    SjBuffer text = {0};
    char chunk[4096];
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, file)) > 0) sj_put(&text, chunk, n);
    fclose(file);
    char *json = sj_take(&text), error[120] = "";
    const bool ok = json && project_load(&studio->project, json, error, sizeof error);
    free(json);
    if (!ok) { studio_status(studio, true, "%s: %s", shown, error); return false; }
    /* Whether the public Gallery may show it is the person's answer, kept with their screens in the library: a
     * file from anywhere else does not answer it for them. */
    if (!library_holds(path)) studio->project.share[0] = studio->project.share_date[0] = 0;
    /* Another project: what an import read belonged to the one before. */
    free(studio->import_report);
    studio->import_report = NULL;
    snprintf(studio->file, sizeof studio->file, "%s", path);
    studio_save_forget(studio);
    history_clear(&studio->history);
    history_push(&studio->history, &studio->project);
    several_forget(studio);
    studio_show_screen(studio);
    studio->rebuild = true;
    studio->follow_due = true;
    studio->code_stale = true;
    studio->unsaved = studio->edited = false;
    argand_kit_story_set(studio->project.story, studio->now);
    timeline_settle(studio);
    return true;
}

/* ---- the samples ------------------------------------------------------ */

extern const char embedded_samples_json[];

/* The samples of samples.json, then every Gallery screen (apps/exhibits/ORDER). */
int json_sample_count(void)
{
    static int count = -1;
    if (count < 0) {
        count = 0;
        for (;; ++count) {
            char path[16];
            snprintf(path, sizeof path, "%d.sample", count);
            char *slug = sj_get(embedded_samples_json, path);
            if (!slug) break;
            free(slug);
        }
    }
    return count;
}

int sample_count(void) { return json_sample_count() + example_count(); }

bool sample_info(int index, char *slug, size_t slug_size, char *name, size_t name_size, char *note, size_t note_size)
{
    if (index >= json_sample_count()) {
        char line[400];
        if (!example_info(index - json_sample_count(), slug, slug_size, name, name_size, line, sizeof line)) return false;
        snprintf(note, note_size, "From the Gallery: %s Its feed runs on the stage, as it does in the Gallery.", line);
        return true;
    }
    char path[24];
    snprintf(path, sizeof path, "%d.sample", index);
    char *text = sj_get(embedded_samples_json, path);
    const bool ok = text && sj_string(text, slug, slug_size);
    free(text);
    if (!ok) return false;
    snprintf(path, sizeof path, "%d.name", index);
    text = sj_get(embedded_samples_json, path);
    if (!text || !sj_string(text, name, name_size)) name[0] = 0;
    free(text);
    snprintf(path, sizeof path, "%d.note", index);
    text = sj_get(embedded_samples_json, path);
    if (!text || !sj_string(text, note, note_size)) note[0] = 0;
    free(text);
    return true;
}

int sample_find(const char *slug)
{
    for (int i = 0; i < sample_count(); ++i) {
        char name[48], title[64], note[16];
        if (sample_info(i, name, sizeof name, title, sizeof title, note, sizeof note) && !strcmp(name, slug)) return i;
    }
    return -1;
}

void studio_opened(Studio *studio)
{
    studio->opened_at = studio->now;
    studio->opened_lit = true;
}

void studio_press(Studio *studio, ArgandCellPoint at)
{
    studio->pressed = true;
    studio->press_at = studio->now;
    studio->press_cell = at;
}

bool studio_press_again(const Studio *studio, ArgandCellPoint at)
{
    return studio->pressed && studio->now - studio->press_at < 500000 && abs(at.x - studio->press_cell.x) <= 1 && at.y == studio->press_cell.y;
}

char *studio_sample_json(int index)
{
    char path[16];
    snprintf(path, sizeof path, "%d", index);
    return index >= 0 && index < json_sample_count() ? sj_get(embedded_samples_json, path) : NULL;
}

static void opened_as_new(Studio *studio, const char *slug);

bool studio_open_sample(Studio *studio, int index)
{
    char path[16], slug[48], error[240] = "";
    bool ok;
    if (index >= json_sample_count()) {
        /* A Gallery screen: one piece holding the whole document, with its feed. */
        char title[96], line[400];
        if (!example_info(index - json_sample_count(), slug, sizeof slug, title, sizeof title, line, sizeof line)) return false;
        Project made;
        ok = example_project(index - json_sample_count(), &made, error, sizeof error);
        if (ok) { (void)board_chosen(BOARD_EXAMPLE, index - json_sample_count(), &made); project_clear(&studio->project); studio->project = made; }
        else project_clear(&made);
    } else {
        snprintf(path, sizeof path, "%d", index);
        char *json = sj_get(embedded_samples_json, path);
        char *text = json ? sj_get(json, "sample") : NULL;
        if (!text || !sj_string(text, slug, sizeof slug)) slug[0] = 0;
        free(text);
        ok = json && (board_chosen(BOARD_SAMPLE, index, &studio->project) || project_load(&studio->project, json, error, sizeof error));
        free(json);
    }
    if (!ok) { studio_status(studio, true, "sample %s: %s", slug, error); return false; }
    opened_as_new(studio, slug);
    return true;
}

bool studio_open_document(Studio *studio, const char *id, const char *title, const char *line, const char *document)
{
    char error[240] = "";
    Project made;
    if (!document_project(id, title, line, document, studio->project.story, &made, error, sizeof error)) {
        project_clear(&made);
        studio_status(studio, true, "%s: %s", id, error);
        return false;
    }
    project_clear(&studio->project);
    studio->project = made;
    opened_as_new(studio, id);
    return true;
}

/* A sample or a Gallery document just made the project: a new screen of its own, unsaved, at its start. */
static void opened_as_new(Studio *studio, const char *slug)
{
    free(studio->import_report);
    studio->import_report = NULL;
    snprintf(studio->file, sizeof studio->file, "%s.argand.json", slug);
    studio->file_given = false;
    studio->library_file[0] = 0;
    studio_save_forget(studio);
    history_clear(&studio->history);
    history_push(&studio->history, &studio->project);
    several_forget(studio);
    studio_show_screen(studio);
    studio->rebuild = true;
    studio->follow_due = true;
    studio->code_stale = true;
    studio->unsaved = studio->edited = false;
    studio->pan_x = studio->pan_y = 0;
    studio->playhead = studio->play_from = 0.0;
    studio->play_from_wall = studio->now;
    timeline_settle(studio);
    argand_kit_story_set(studio->project.story, studio->now);
    studio_opened(studio);
    studio_status(studio, false, "%s is open as a new screen; the sample itself stays as it is. F2 uses it; Escape or F2 comes back.", studio->project.name);
}

void studio_export_to(Studio *studio, const char *directory)
{
    char message[1400];
    codegen_export_as(&studio->project, studio->export_mock, directory, message, sizeof message);
#ifdef ARGAND_KIT_WEB_PAGE
    /* The page hands the directory over as one zip of its name (site/src/js/downloads.mjs). */
    char made[720];
    const int n = snprintf(made, sizeof made, "exported to %s", directory);
    if (!strncmp(message, made, (size_t)n)) {
        studio_status(studio, false, "Exported %s.zip to your downloads%s", directory, message[n] ? message + n : ".");
        return;
    }
#endif
    const bool ok = !strncmp(message, "exported", 8);
    if (ok) message[0] = 'E';
    studio_status(studio, !ok, "%s", message);
}

void studio_export_beside(const char *directory, char *out, size_t capacity)
{
    struct stat held;
    int number = 2;
    do snprintf(out, capacity, "%s-%d", directory, number); while (stat(out, &held) == 0 && ++number < 10000);
}

static void export_project(Studio *studio)
{
    /* What no connection brings has only mock data: whether the programs show it is for who exports them. */
    if (flow_mocking(studio) && mock_alone(&studio->project, NULL, 0)) { studio_ask(studio, LEAVE_MOCK, ""); return; }
    studio_export_go(studio, false);
}

void studio_export_go(Studio *studio, bool mock)
{
    studio->export_mock = mock;
    char directory[1000], base[600];
    snprintf(base, sizeof base, "%s", studio->file_given ? studio->file : studio->project.name);
    if (!studio->file_given)
        for (char *p = base; *p; ++p) *p = (char)((*p >= 'A' && *p <= 'Z') ? *p - 'A' + 'a' : strchr(" /\\:*?\"<>|", *p) ? '-' : *p);
    /* A file's own ending goes: design.argand.json and design.json both export to design-export. */
    static const char *const endings[] = {".argand.json", ".json"};
    for (size_t i = 0; i < sizeof endings / sizeof endings[0]; ++i) {
        const size_t n = strlen(base), e = strlen(endings[i]);
        if (n > e && !strcmp(base + n - e, endings[i])) { base[n - e] = 0; break; }
    }
    snprintf(directory, sizeof directory, "%s-export", base);
#ifndef ARGAND_KIT_WEB_PAGE
    /* Where it goes is said whole: the folder Argand Stage was started in is nowhere on the screen. */
    char from[400];
    if (directory[0] != '/' && getcwd(from, sizeof from)) snprintf(directory, sizeof directory, "%s/%.500s-export", strcmp(from, "/") ? from : "", base);
    struct stat held;
    if (stat(directory, &held) == 0) { studio_ask(studio, LEAVE_EXPORT, directory); return; }
#endif
    studio_export_to(studio, directory);
}

/* Try the screen out (keys, Tab and the pointer go to it), or design it again. How to come back is said at once,
 * whatever the line at the bottom was saying. */
void studio_use_screen(Studio *studio, bool use)
{
    studio->interact = use;
    studio->escape_taken = false;
    /* A project of several screens is used with its moves; one screen is what the stage plays already. */
    const bool all = several_use(studio, use);
    if (use && !all && studio->project.screen_count > 1) return;      /* why it cannot is said */
    studio_status(studio, false, all ? "Using the screens: keys, Tab and the pointer go to them. Escape or F2 comes back to the design."
                                 : use ? "Using the screen: keys, Tab and the pointer go to it. Escape or F2 comes back to the design." : "Back to the design. F2 uses the screen again.");
}

static void set_playing(Studio *studio, bool playing)
{
    studio->playing = playing;
    studio->play_from = studio->playhead;
    studio->play_from_wall = studio->now;
}

void studio_hold_still(Studio *studio) { if (studio->playing) set_playing(studio, false); }

static void seek(Studio *studio, double seconds)
{
    studio->playhead = argand_kit_clamp(seconds, 0.0, studio->project.seconds);
    studio->play_from = studio->playhead;
    studio->play_from_wall = studio->now;
}

/* ---- painting -------------------------------------------------------- */

static int button(Studio *studio, const ArgandKitInk *ink, int x, int y, const char *label, int id, int data, bool on)
{
    const ArgandKitStory *s = argand_kit_now();
    const int n = argand_kit_measure(label, 0) + 2;
    argand_kit_fill(ink, x, y, n, 1, on ? argand_kit_alpha(s->c, 0.92) : argand_kit_alpha(s->raised, 0.9));
    argand_kit_text(ink, x + 1, y, label, on ? s->ink : s->text);
    argand_kit_hits_add(&studio->hits, ink, x, y, n, 1, id, data);
    return n + 1;
}

bool studio_text_has(const char *text, const char *wanted)
{
    for (const char *p = text ? text : ""; *p; ++p) {
        size_t k = 0;
        while (wanted[k] && p[k] && (p[k] | 0x20) == (wanted[k] | 0x20)) ++k;
        if (!wanted[k]) return true;
    }
    return false;
}

/* Whether a text holds what the shelf's filter says. */
static bool shelf_names(const Studio *studio, const char *text) { return studio_text_has(text, studio->shelf_filter); }

static bool shelf_says(const Studio *studio, const Starter *starter)
{
    const char *fields[4] = {starter->label, starter->op, starter->group, starter->hint};
    for (int f = 0; f < 4; ++f) if (shelf_names(studio, fields[f])) return true;
    return false;
}

/* Whether a starter answers the shelf's filter: its label, op, group or hint. Where no starter does, the words the
 * list of components has for each are asked: "photo" and "film" are pictures. */
static bool shelf_matches(const Studio *studio, const Starter *starter)
{
    static char asked[sizeof studio->shelf_filter];
    static bool by_words;
    if (!studio->shelf_filter[0]) return true;
    if (strcmp(asked, studio->shelf_filter)) {
        snprintf(asked, sizeof asked, "%s", studio->shelf_filter);
        by_words = true;
        for (int i = 0; by_words && i < starter_count(); ++i) by_words = !shelf_says(studio, starter_at(i));
    }
    return by_words ? catalog_answers(starter->label, studio->shelf_filter) : shelf_says(studio, starter);
}

static bool shelf_shows(const Studio *studio, const Starter *starter, int group_index)
{
    if (!shelf_matches(studio, starter)) return false;
    return studio->shelf_filter[0] || !(studio->shelf_folded >> group_index & 1u);
}

/* The first starter the filter shows, or -1. */
static int shelf_first(const Studio *studio)
{
    for (int i = 0; i < starter_count(); ++i)
        if (shelf_matches(studio, starter_at(i))) return i;
    return -1;
}

/* The shelf, unfiltered: what ships by what things are (catalog.c), a row for each component, whose looks the board
 * shows; then the whole screens, the person's own components that stand under none of them, and any other pack. The
 * last three headings fold by the last three bits. */
enum { FOLD_SCREENS = 29, FOLD_YOURS = 30, FOLD_PACKS = 31 };
typedef enum ShelfLine { LINE_HEADING, LINE_COMPONENT, LINE_PACK, LINE_ITEM } ShelfLine;
typedef struct ShelfRow { ShelfLine kind; int data, count; const char *label; } ShelfRow;

static ShelfRow *shelf_rows;
static int shelf_row_count, shelf_row_capacity;

static void shelf_row(ShelfLine kind, int data, int count, const char *label)
{
    if (shelf_row_count == shelf_row_capacity) {
        const int more = shelf_row_capacity ? shelf_row_capacity * 2 : 256;
        ShelfRow *grown = realloc(shelf_rows, (size_t)more * sizeof *grown);
        if (!grown) return;
        shelf_rows = grown;
        shelf_row_capacity = more;
    }
    shelf_rows[shelf_row_count++] = (ShelfRow){kind, data, count, label};
}

/* A heading, and under it what it holds unless it is folded: false when it is. */
static bool shelf_heading(const Studio *studio, const char *title, int bit, int count)
{
    shelf_row(LINE_HEADING, bit, count, title);
    return !(studio->shelf_folded >> bit & 1u);
}

static void paint_catalog(Studio *studio, const ArgandKitInk *ink, int x, int w, int list_y, int list_h)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    shelf_row_count = 0;
    for (int g = 0; g < catalog_group_count(); ++g) {
        int count = 0;
        for (int c = 0; c < catalog_count(); ++c) count += catalog_group_of(c) == g;
        if (!count || !shelf_heading(studio, catalog_group(g), g, count)) continue;
        for (int c = 0; c < catalog_count(); ++c)
            if (catalog_group_of(c) == g) shelf_row(LINE_COMPONENT, c, catalog_looks(c, NULL, 0), catalog_name(c));
    }
    int screens = 0, yours = 0, others = 0;
    for (int g = 0; g < pack_group_count(); ++g) {
        int components = 0;
        const PackItem *first = pack_group(g, &components);
        if (first && !first->own) { if (catalog_screens(first->pack)) ++screens; else if (!catalog_lists(first->pack)) ++others; }
    }
    for (int i = 0; i < pack_item_count(); ++i) yours += pack_item(i)->own && catalog_of_item(i) < 0;
    for (int part = 0; part < 3; ++part) {
        static const char *const titles[3] = {"SCREENS", "YOUR OWN", "PACKS"};
        static const int bits[3] = {FOLD_SCREENS, FOLD_YOURS, FOLD_PACKS};
        const int count = part == 0 ? screens : part == 1 ? yours : others;
        if (!count || !shelf_heading(studio, titles[part], bits[part], count)) continue;
        if (part == 1) {
            for (int i = 0; i < pack_item_count(); ++i)
                if (pack_item(i)->own && catalog_of_item(i) < 0) shelf_row(LINE_ITEM, i, 0, pack_item(i)->title);
            continue;
        }
        for (int g = 0; g < pack_group_count(); ++g) {
            int components = 0;
            const PackItem *first = pack_group(g, &components);
            if (!first || first->own || (part == 0) != catalog_screens(first->pack) || (part == 2 && catalog_lists(first->pack))) continue;
            shelf_row(LINE_PACK, g, components, first->pack_title);
        }
    }
    /* A heading after the first stands a line below what is above it. */
    int total = 0;
    for (int r = 0; r < shelf_row_count; ++r) total += 1 + (r > 0 && shelf_rows[r].kind == LINE_HEADING);
    if (studio->shelf_scroll > total - list_h) studio->shelf_scroll = total - list_h;
    if (studio->shelf_scroll < 0) studio->shelf_scroll = 0;
    int row = list_y - studio->shelf_scroll;
    for (int r = 0; r < shelf_row_count; ++r, ++row) {
        const ShelfRow *one = &shelf_rows[r];
        if (r > 0 && one->kind == LINE_HEADING) ++row;
        if (!argand_kit_hits_row(&studio->hits, ROWS_SHELF, &studio->shelf_scroll, row, list_y, list_h)) continue;
        if (one->kind == LINE_HEADING) {
            const bool folded = studio->shelf_folded >> one->data & 1u;
            argand_kit_glyph(ink, x + 2, row, folded ? "\xe2\x96\xb8" : "\xe2\x96\xbe", s->faint, none);
            char upper[48];
            size_t k = 0;
            for (; one->label[k] && k + 1 < sizeof upper; ++k) upper[k] = (char)(one->label[k] >= 'a' && one->label[k] <= 'z' ? one->label[k] - 32 : one->label[k]);
            upper[k] = 0;
            argand_kit_spaced(ink, x + 4, row, upper, s->faint);
            if (folded) argand_kit_textf(ink, x + w - 4, row, s->faint, "%d", one->count);
            argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1, HIT_SHELF_GROUP, one->data);
            continue;
        }
        const BoardKind kind = one->kind == LINE_COMPONENT ? BOARD_COMPONENT : one->kind == LINE_ITEM ? BOARD_PACK : BOARD_GROUP;
        int index = one->data;
        if (one->kind == LINE_PACK) {
            int components = 0;
            const PackItem *first = pack_group(one->data, &components);
            index = first ? (int)(first - pack_item(0)) : -1;
        }
        const bool on = studio->look_open && studio->look_kind == kind && studio->look_index == index;
        if (on) argand_kit_fill(ink, x + 1, row, w - 2, 1, argand_kit_alpha(s->c, 0.9));
        /* A component wears the mark of its first look where that is one of the shelf's; a pack, a pack's. */
        const char *mark = "\xe2\x96\xa6";
        if (one->kind == LINE_COMPONENT) {
            CatalogLook first;
            if (catalog_looks(one->data, &first, 1) >= 1 && first.starter >= 0) mark = starter_at(first.starter)->mark;
        } else if (one->kind == LINE_ITEM) mark = "\xe2\x97\x86";
        const ArgandKitType marked = {.fg = on ? s->ink : s->c, .max = 3};
        argand_kit_type(ink, x + 2, row, mark, &marked);
        const ArgandKitType label = {.fg = on ? s->ink : s->text, .max = w - 12};
        argand_kit_type(ink, x + 6, row, one->label, &label);
        if (one->kind != LINE_ITEM && one->count > 1) argand_kit_textf(ink, x + w - 5, row, on ? s->ink : s->faint, "%3d", one->count);
        argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1,
                            one->kind == LINE_COMPONENT ? HIT_SHELF_COMPONENT : one->kind == LINE_ITEM ? HIT_SHELF_ITEM : HIT_SHELF_PACK, one->data);
    }
}

static void paint_shelf(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    argand_kit_hits_area(&studio->hits, ink, x, y + 2, w, h - 2, HIT_SHELF_AREA, 0);  /* below the tabs */
    /* The filter line. */
    const bool filtering = studio->shelf_filter[0] != 0;
    if (studio->shelf_typing || filtering) argand_kit_fill(ink, x + 1, y + 2, w - 2, 1, argand_kit_alpha(studio->shelf_typing ? s->ink : s->raised, 0.9));
    argand_kit_glyph(ink, x + 2, y + 2, "/", studio->shelf_typing ? s->c : s->faint, none);
    if (filtering || studio->shelf_typing) {
        const ArgandKitType typed = {.fg = s->bright, .max = w - 6};
        const int n = argand_kit_type(ink, x + 4, y + 2, studio->shelf_filter, &typed);
        if (studio->shelf_typing && ((int)(ink->t * 2.0)) % 2 == 0) argand_kit_glyph(ink, x + 4 + n, y + 2, "\xe2\x96\x8f", s->c, none);
    } else {
        const ArgandKitType hint = {.fg = s->faint, .max = w - 6};
        argand_kit_type(ink, x + 4, y + 2, "type to filter", &hint);
    }
    argand_kit_hits_add(&studio->hits, ink, x + 1, y + 2, w - 2, 1, HIT_SHELF_FILTER, 0);
    const int list_y = y + 4, list_h = h - 4;
    if (!filtering) { paint_catalog(studio, ink, x, w, list_y, list_h); return; }
    /* Keep the scroll within the list. */
    int total = 0, group_index = -1;
    const char *group = "";
    for (int i = 0; i < starter_count(); ++i) {
        const Starter *starter = starter_at(i);
        if (strcmp(group, starter->group)) { group = starter->group; ++group_index; total += 2; }
        if (shelf_shows(studio, starter, group_index)) ++total;
    }
    /* The packs come last: a heading and a row for each (or, while filtering, one row for the components that match). */
    int pack_matches = 0;
    for (int i = 0; filtering && i < pack_item_count(); ++i) pack_matches += shelf_names(studio, pack_item(i)->title);
    total += filtering ? (pack_matches ? 3 + pack_matches : 0) : 2 + pack_group_count();
    if (studio->shelf_scroll > total - list_h) studio->shelf_scroll = total - list_h;
    if (studio->shelf_scroll < 0) studio->shelf_scroll = 0;
    int row = list_y - studio->shelf_scroll, shown = 0;
    group = "";
    group_index = -1;
    for (int i = 0; i < starter_count(); ++i) {
        const Starter *starter = starter_at(i);
        if (strcmp(group, starter->group)) {
            group = starter->group;
            ++group_index;
            /* A group header, unless the filter leaves it empty. */
            int matches = 0;
            for (int k = i; k < starter_count() && !strcmp(starter_at(k)->group, group); ++k)
                if (shelf_matches(studio, starter_at(k))) ++matches;
            if (!matches) continue;
            if (shown) ++row;
            const bool folded = !filtering && (studio->shelf_folded >> group_index & 1u);
            if (argand_kit_hits_row(&studio->hits, ROWS_SHELF, &studio->shelf_scroll, row, list_y, list_h)) {
                argand_kit_glyph(ink, x + 2, row, folded ? "\xe2\x96\xb8" : "\xe2\x96\xbe", s->faint, none);
                argand_kit_spaced(ink, x + 4, row, group, s->faint);
                if (folded) argand_kit_textf(ink, x + w - 4, row, s->faint, "%d", matches);
                argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1, HIT_SHELF_GROUP, group_index);
            }
            ++row;
            ++shown;
        }
        if (!shelf_shows(studio, starter, group_index)) continue;
        if (argand_kit_hits_row(&studio->hits, ROWS_SHELF, &studio->shelf_scroll, row, list_y, list_h)) {
            const bool on = studio->look_open && studio->look_kind == BOARD_STARTER && studio->look_index == i;
            if (on) argand_kit_fill(ink, x + 1, row, w - 2, 1, argand_kit_alpha(s->c, 0.9));
            const ArgandKitType mark = {.fg = on ? s->ink : s->c, .max = 3};
            argand_kit_type(ink, x + 2, row, starter->mark, &mark);
            const ArgandKitType label = {.fg = on ? s->ink : s->text, .max = w - 8};
            argand_kit_type(ink, x + 6, row, starter->label, &label);
            argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1, HIT_SHELF, i);
        }
        ++row;
    }
    if (!filtering || pack_matches) {
        if (shown) ++row;
        if (row >= list_y && row < list_y + list_h) argand_kit_spaced(ink, x + 4, row, "PACKS", s->faint);
        ++row;
        for (int g = 0; g < (filtering ? 1 : pack_group_count()); ++g) {
            int components = 0;
            const PackItem *first = filtering ? NULL : pack_group(g, &components);
            char label[120];
            if (filtering) snprintf(label, sizeof label, "%d ready component%s", pack_matches, pack_matches == 1 ? "" : "s");
            else if (first) snprintf(label, sizeof label, "%s", first->pack_title);
            else continue;
            if (argand_kit_hits_row(&studio->hits, ROWS_SHELF, &studio->shelf_scroll, row, list_y, list_h)) {
                argand_kit_glyph(ink, x + 2, row, "\xe2\x96\xa6", s->c, none);
                const ArgandKitType name = {.fg = s->text, .max = w - 12};
                argand_kit_type(ink, x + 6, row, label, &name);
                if (!filtering) argand_kit_textf(ink, x + w - 5, row, s->faint, "%3d", components);
                argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1, HIT_SHELF_PACK, filtering ? -1 : g);
            }
            ++row;
            ++shown;
        }
        /* The ones the filter finds, each to be placed from here. */
        for (int i = 0; filtering && i < pack_item_count(); ++i) {
            const PackItem *item = pack_item(i);
            if (!shelf_names(studio, item->title)) continue;
            if (argand_kit_hits_row(&studio->hits, ROWS_SHELF, &studio->shelf_scroll, row, list_y, list_h)) {
                const bool on = studio->look_open && studio->look_kind == BOARD_PACK && studio->look_index == i;
                if (on) argand_kit_fill(ink, x + 1, row, w - 2, 1, argand_kit_alpha(s->c, 0.9));
                const ArgandKitType name = {.fg = on ? s->ink : s->text, .max = w - 10};
                argand_kit_type(ink, x + 8, row, item->title, &name);
                argand_kit_hits_add(&studio->hits, ink, x + 1, row, w - 2, 1, HIT_SHELF_ITEM, i);
            }
            ++row;
        }
    }
    if (filtering && !shown) {
        const ArgandKitType quiet = {.fg = s->faint, .max = w - 4};
        argand_kit_type(ink, x + 2, list_y, "Nothing by that name.", &quiet);
    }
}

/* The bar: tabs (the shelf, and the screen or the selection), then the shelf or the configurator, and under either the
 * pieces of the screen, so that choosing one does not put the others out of sight. */
static void paint_bar(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    argand_kit_glass(ink, x, y, w, h, s->deep, 0.80);
    const bool shelf = studio->bar_shelf || studio->shelf_typing, placed = !shelf && studio->bar_placed, screens = !shelf && !placed && studio->bar_screens, when = !shelf && !placed && !screens && studio->bar_when;
    if (!placed && !screens && !when) { /* the list at the foot is the same one, in short */
        argand_kit_hits_section(&studio->hits, ROWS_PIECES);
        pieces_paint(studio, ink, x, y, w, h, HIT_LAYER, HIT_LAYERS_ALL, HIT_LAYERS_AREA);
        h -= pieces_height(studio, h);
    }
    argand_kit_hits_section(&studio->hits, SECTION_BAR);
    /* What a person does with each: put components on the screen, and change what is chosen. The words never change; what
     * the details are of is the first line inside. */
    char tabs[5][32];
    /* One line of them: without the room round the words, and then without the numbers, where the bar is narrow. */
    int taken = 0, room = 1;
    for (int way = 0; way < 3; ++way) {
        const char *const names[5] = {"BUILD", "DETAILS", "PLACED", "SCREENS", "WHEN"};
        const int numbers[5] = {0, 0, studio->project.count, studio->project.screen_count > 1 ? studio->project.screen_count : 0, 0};
        room = way == 0;
        taken = 4;
        for (int i = 0; i < 5; ++i) {
            if (numbers[i] && way < 2) snprintf(tabs[i], sizeof tabs[i], "%*s%s %d%*s", room, "", names[i], numbers[i], room, "");
            else snprintf(tabs[i], sizeof tabs[i], "%*s%s%*s", room, "", names[i], room, "");
            taken += argand_kit_measure(tabs[i], 0);
        }
        if (taken <= w - 2) break;
    }
    for (int i = 0, tx = x + 2 - room; i < 5; ++i) {
        const bool on = i == (shelf ? 0 : placed ? 2 : screens ? 3 : when ? 4 : 1);
        const int left = x + w - 1 - tx, n = argand_kit_measure(tabs[i], 0) < left ? argand_kit_measure(tabs[i], 0) : left;
        if (n < 3) break;
        argand_kit_fill(ink, tx, y + 1, n, 1, on ? argand_kit_alpha(s->c, 0.92) : argand_kit_alpha(s->raised, 0.9));
        const ArgandKitType words = {.fg = on ? s->ink : s->text, .max = n};
        argand_kit_type(ink, tx, y + 1, tabs[i], &words);
        argand_kit_hits_add(&studio->hits, ink, tx, y + 1, n, 1, HIT_BAR_TAB, i);
        tx += n + 1;
    }
    if (shelf) { paint_shelf(studio, ink, x, y, w, h); return; }
    if (screens) { several_tab_paint(studio, ink, x, y + 3, w, h - 3); return; }
    if (when) { several_when_paint(studio, ink, x, y + 3, w, h - 3); return; }
    if (placed) { pieces_tab_paint(studio, ink, x, y + 3, w, h - 3, HIT_PLACED, HIT_PLACED_AREA); return; }
    argand_kit_hits_area(&studio->hits, ink, x, y + 2, w, h - 2, HIT_DESK, 0);
    desk_paint(studio, ink, x, y + 3, w, h - 3);
    /* The heading of a piece's details is its name, typed over where it stands. */
    if (studio->selected >= 0 && studio->selected < studio->project.count && studio->part < 0) {
        const char *offer = "rename";
        if (studio->pieces.naming) (void)piece_name_paint(studio, ink, x + 2, y + 3, w - 4, s->bright);
        else if (w >= 4 + argand_kit_measure(studio->project.pieces[studio->selected].id, 0) + 2 + argand_kit_measure(studio->project.pieces[studio->selected].op, 0) + 2 + 6)
            argand_kit_text(ink, x + w - 2 - argand_kit_measure(offer, 0), y + 3, offer, s->c);
        argand_kit_hits_section(&studio->hits, SECTION_BAR);          /* above the rows that were drawn before it */
        argand_kit_hits_add(&studio->hits, ink, x + 1, y + 3, w - 2, 1, HIT_PIECE_NAME, 0);
    }
}

static ArgandRgba parse_color(const char *text, ArgandRgba fallback)
{
    unsigned r, g, b;
    if (text[0] == '#' && sscanf(text + 1, "%2x%2x%2x", &r, &g, &b) == 3) return (ArgandRgba){(uint8_t)r, (uint8_t)g, (uint8_t)b, 255};
    return fallback;
}

/* The design is drawn at one cell per cell. When it is larger than the stage
 * the stage shows part of it, from (pan_x, pan_y), with scroll bars on the
 * canvas edges and the visible ranges written under it. */
static void paint_stage(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    const Project *project = &studio->project;
    studio->stage_x = x; studio->stage_y = y; studio->stage_w = w; studio->stage_h = h;
    const ArgandKitInk clip = argand_kit_sub(ink, x, y, w, h);
    argand_kit_hits_area(&studio->hits, &clip, 0, 0, w, h, HIT_STAGE, 0);

    /* Room for the canvas: rulers above and to the left, a line of ranges below. */
    const int room_w = w - 6 > 4 ? w - 6 : 4, room_h = h - 4 > 2 ? h - 4 : 2;
    const int vc = project->columns < room_w ? project->columns : room_w, vr = project->rows < room_h ? project->rows : room_h;
    if (studio->pan_x > project->columns - vc) studio->pan_x = project->columns - vc;
    if (studio->pan_y > project->rows - vr) studio->pan_y = project->rows - vr;
    if (studio->pan_x < 0) studio->pan_x = 0;
    if (studio->pan_y < 0) studio->pan_y = 0;
    const int lx = 4 + (room_w - vc) / 2, ly = 2 + (room_h - vr) / 2;     /* the view, stage-local */
    studio->view_cols = vc; studio->view_rows = vr;
    studio->view_x = x + lx; studio->view_y = y + ly;
    studio->canvas_x = x + lx - studio->pan_x;
    studio->canvas_y = y + ly - studio->pan_y;
    const int ox = lx - studio->pan_x, oy = ly - studio->pan_y;          /* design (0, 0), stage-local */
    const bool wide = project->columns > vc, tall = project->rows > vr;

    /* The mat the canvas rests on, with rulers in design cells. */
    argand_kit_glass(&clip, lx - 4, ly - 2, vc + 7, vr + 4, s->deep, 0.55);
    for (int i = (studio->pan_x / 10 + 1) * 10; i < studio->pan_x + vc; i += 10)
        if (i - studio->pan_x + 1 + argand_kit_measure("0000", 0) <= vc) argand_kit_textf(&clip, ox + i + 1, ly - 2, s->faint, "%d", i);
    for (int j = studio->pan_y; j < studio->pan_y + vr; ++j)
        if (j % 5 == 0) argand_kit_textf(&clip, lx - 4, oy + j, s->faint, "%3d", j);
    const ArgandKitFrame edge = {.line = s->line};
    argand_kit_frame(&clip, lx - 1, ly - 1, vc + 2, vr + 2, &edge);
    for (int i = studio->pan_x + (studio->pan_x & 1); i <= studio->pan_x + vc; i += 2)
        argand_kit_glyph(&clip, ox + i, ly - 1, i % 10 == 0 ? "\xe2\x94\xac" : "\xe2\x94\x80", i % 10 == 0 ? s->dim : s->line, none);

    const ArgandKitInk view = argand_kit_sub(&clip, lx, ly, vc, vr);
    argand_kit_clear(&view, 0, 0, vc, vr, parse_color(project->background, s->ink));
    if (studio->frame) argand_kit_blit(&view, -studio->pan_x, -studio->pan_y, project->columns, project->rows, studio->frame, 1.0);

    /* Scroll bars on the canvas edges, when there is more than the view. */
    if (wide) {
        const int len = vc * vc / project->columns > 1 ? vc * vc / project->columns : 1;
        const int at = (int)((double)studio->pan_x / (double)(project->columns - vc) * (vc - len) + 0.5);
        for (int i = 0; i < vc; ++i)
            argand_kit_glyph(&clip, lx + i, ly + vr, i >= at && i < at + len ? "\xe2\x94\x81" : "\xe2\x94\x80", i >= at && i < at + len ? s->c : s->line, none);
    }
    if (tall) {
        const int len = vr * vr / project->rows > 1 ? vr * vr / project->rows : 1;
        const int at = (int)((double)studio->pan_y / (double)(project->rows - vr) * (vr - len) + 0.5);
        for (int j = 0; j < vr; ++j)
            argand_kit_glyph(&clip, lx + vc, ly + j, j >= at && j < at + len ? "\xe2\x94\x83" : "\xe2\x94\x82", j >= at && j < at + len ? s->c : s->line, none);
    }
    const int named = studio->interact ? 0 : several_names(studio, &clip, lx - 1, ly + vr + 1, w - lx);
    if ((wide || tall) && w - lx - named > 40) {
        char shown[160];
        snprintf(shown, sizeof shown, "showing columns %d\xe2\x80\x93%d of %d, rows %d\xe2\x80\x93%d of %d \xc2\xb7 wheel, shift+wheel or right-drag to pan",
                 studio->pan_x, studio->pan_x + vc - 1, project->columns, studio->pan_y, studio->pan_y + vr - 1, project->rows);
        const ArgandKitType quiet = {.fg = s->dim, .max = w - lx - (named ? named + 2 : 0)};
        argand_kit_type(&clip, lx - 1 + (named ? named + 2 : 0), ly + vr + 1, shown, &quiet);
    }

    if (studio->interact || several_peeks(studio)) {
        const ArgandKitFrame live = {.line = s->c, .line_to = s->b, .sheen = argand_kit_alpha(s->bright, 0.9), .sheen_at = ink->t * 0.12};
        argand_kit_frame(&clip, lx - 1, ly - 1, vc + 2, vr + 2, &live);
        return;
    }

    /* Marks over the design: clipped to the view and the cell round it (frames sit outside a piece). */
    const ArgandKitInk marks = argand_kit_sub(&clip, lx - 1, ly - 2, vc + 2, vr + 3);
    const int mx = ox - (lx - 1), my = oy - (ly - 2);       /* design (0, 0) in marks */

    several_hidden(studio, &marks, mx, my);

    /* Guides appear while an edge is being pulled onto something. */
    if (studio->drag == DRAG_MOVE || studio->drag == DRAG_RESIZE) {
        if (studio->guide_x_on)
            for (int j = 0; j < project->rows; ++j) argand_kit_glyph(&marks, mx + studio->guide_x - (studio->guide_x == project->columns), my + j, "\xe2\x94\x8a", argand_kit_alpha(s->b, 0.9), none);
        if (studio->guide_y_on)
            for (int i = 0; i < project->columns; ++i) argand_kit_glyph(&marks, mx + i, my + studio->guide_y - (studio->guide_y == project->rows), "\xe2\x94\x84", argand_kit_alpha(s->b, 0.9), none);
    }

    if (studio->hover >= 0 && studio->hover != studio->selected && studio->hover < project->count && studio->drag == DRAG_NONE) {
        int box[4];
        piece_box(studio, &project->pieces[studio->hover], box);
        const ArgandKitFrame hover = {.line = argand_kit_alpha(s->dim, 0.9)};
        argand_kit_frame(&marks, mx + box[0] - 1, my + box[1] - 1, box[2] + 2, box[3] + 2, &hover);
    }

    if (studio->selected >= 0 && studio->selected < project->count) {
        const Piece *piece = &project->pieces[studio->selected];
        int at[4];
        piece_box(studio, piece, at);
        const double target[4] = {mx + at[0] - 1, my + at[1] - 1, at[2] + 2, at[3] + 2};
        int box[4];
        for (int k = 0; k < 4; ++k) {
            if (studio->drag == DRAG_MOVE || studio->drag == DRAG_RESIZE || studio->drag == DRAG_PAN) argand_kit_spring_set(&studio->sel[k], target[k], 0.06, ink->now);
            else argand_kit_spring_to(&studio->sel[k], target[k], ink->now);
            box[k] = (int)floor(argand_kit_spring_at(&studio->sel[k], ink->now) + 0.5);
        }
        const ArgandKitFrame chosen = {.line = s->c, .line_to = s->b, .sheen = argand_kit_alpha(s->bright, 0.95), .sheen_at = ink->t * 0.25, .sheen_width = 0.16};
        argand_kit_frame(&marks, box[0], box[1], box[2], box[3], &chosen);
        /* Eight handles: corners and edge midpoints. They are drawn where the
         * frame is gliding, and hit where it is going, so a press never lands
         * on a handle that is still on its way. */
        const int hx[3] = {box[0], box[0] + box[2] / 2, box[0] + box[2] - 1}, hy[3] = {box[1], box[1] + box[3] / 2, box[1] + box[3] - 1};
        const int tb[4] = {(int)target[0], (int)target[1], (int)target[2], (int)target[3]};
        const int tx[3] = {tb[0], tb[0] + tb[2] / 2, tb[0] + tb[2] - 1}, ty[3] = {tb[1], tb[1] + tb[3] / 2, tb[1] + tb[3] - 1};
        /* A handle is taken from the cell beside it too, along the frame or outside it, never over the piece; its own
         * cell is its own where two are close together. */
        for (int j = 0, k = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                if (i == 1 && j == 1) continue;
                const int from = j == 1 && i == 2 ? tx[i] : tx[i] > 0 ? tx[i] - 1 : 0, to = j == 1 && i == 0 ? tx[i] : tx[i] < vc + 1 ? tx[i] + 1 : vc + 1;
                const bool shown = tx[i] >= 0 && tx[i] < vc + 2 && ty[j] >= 0 && ty[j] < vr + 3 && (i != 1 || tb[2] >= 7) && (j != 1 || tb[3] >= 4);
                if (shown) argand_kit_hits_area(&studio->hits, &marks, from, ty[j], to - from + 1, 1, HIT_HANDLE, k);
                ++k;
            }
        int handle = 0;
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                if (i == 1 && j == 1) continue;
                if ((i == 1 && tb[2] < 7) || (j == 1 && tb[3] < 4)) { ++handle; continue; }
                argand_kit_glyph(&marks, hx[i], hy[j], "\xe2\x97\x86", s->bright, none);
                const bool shown = tx[i] >= 0 && tx[i] < vc + 2 && ty[j] >= 0 && ty[j] < vr + 3;
                if (shown) argand_kit_hits_area(&studio->hits, &marks, tx[i], ty[j], 1, 1, HIT_HANDLE, handle);
                ++handle;
            }
        char tag[96];
        snprintf(tag, sizeof tag, " %s  %d\xc3\x97%d  at %d,%d ", piece->id, at[2], at[3], at[0], at[1]);
        const int tag_y = box[1] > 0 ? box[1] - 1 : box[1] + box[3];
        argand_kit_fill(&marks, box[0] + 1, tag_y, argand_kit_measure(tag, 0), 1, argand_kit_alpha(s->c, 0.94));
        argand_kit_text(&marks, box[0] + 1, tag_y, tag, s->ink);
    }
}

/* How many bytes of a line of source fit a width: at least one letter, and no letter cut. */
static size_t code_fit(const char *p, size_t n, int width)
{
    size_t k = 0;
    int used = 0;
    while (k < n) {
        size_t step = 1;
        while (k + step < n && ((unsigned char)p[k + step] & 0xc0) == 0x80) ++step;
        char letter[8] = "";
        if (step < sizeof letter) memcpy(letter, p + k, step);
        const int cells = step == 1 ? 1 : argand_kit_measure(letter, 0);
        if (k && used + cells > width) break;
        used += cells;
        k += step;
    }
    return k;
}

/* The line the view starts on when it shows the end. */
static int code_last_page(const char *code, int width, int room)
{
    int lines = 0, rows = 0, first = 0;
    for (const char *p = code; *p; ++lines) {
        const size_t n = strcspn(p, "\n");
        p += n + (p[n] == '\n');
    }
    /* Back from the end, a line at a time, while the rows fit. */
    const char *p = code + strlen(code);
    for (first = lines; first > 0; --first) {
        const char *start = p > code && p[-1] == '\n' ? p - 1 : p;
        const char *end = start;
        while (start > code && start[-1] != '\n') --start;
        int takes = 0;
        for (size_t at = 0, n = (size_t)(end - start); at < n || !takes; ++takes) at += code_fit(start + at, n - at, width);
        if (rows + takes > room) break;
        rows += takes;
        p = start;
    }
    return first < lines ? first : lines > 0 ? lines - 1 : 0;
}

static void paint_sheet(Studio *studio, const ArgandKitInk *ink, int w, int h, double open)
{
    const ArgandKitStory *s = argand_kit_now();
    const int sw = w * 11 / 20, sx = w - (int)(sw * argand_kit_smooth(open) + 0.5), sy = 3, sh = h - 5;
    if (sx >= w) return;
    argand_kit_glass(ink, sx, sy, sw, sh, s->deep, 0.95);
    argand_kit_hits_area(&studio->hits, ink, sx, sy, sw, sh, HIT_SHEET, 0);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5), .sheen = argand_kit_alpha(s->bright, 0.7), .sheen_at = ink->t * 0.05};
    argand_kit_frame(ink, sx, sy, sw + 1, sh, &frame);
    int x = sx + 3;
    x += argand_kit_spaced(ink, x, sy + 1, "CODE", s->dim) + 3;
    for (int i = 0; i < LANG_COUNT; ++i) x += button(studio, ink, x, sy + 1, language_labels[i], HIT_LANG, i, i == studio->language);
    if (studio->code_stale || !studio->code) {
        free(studio->code);
        studio->code = codegen_shown(&studio->project, studio->language);
        studio->code_stale = false;
        studio->code_width = 0;         /* measured again below */
    }
    if (!studio->code) {
        const ArgandKitType quiet = {.fg = s->dim, .max = sw - 8};
        argand_kit_type(ink, sx + 4, sy + 4, "The program could not be written: the screen does not compile.", &quiet);
        return;
    }
    /* A line longer than the view goes on in the next row, without a number. */
    const int room = sh - 5, width = sw - 10;
    if (studio->code_width != width || studio->code_rows != room) {
        studio->code_width = width;
        studio->code_rows = room;
        studio->code_last = code_last_page(studio->code, width, room);
    }
    if (studio->code_scroll > studio->code_last) studio->code_scroll = studio->code_last;
    if (studio->code_scroll < 0) studio->code_scroll = 0;
    int number = 0, row = sy + 3;
    for (const char *p = studio->code; *p && row < sy + 3 + room;) {
        const char *end = strchr(p, '\n');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        if (number >= studio->code_scroll) {
            argand_kit_textf(ink, sx + 2, row, s->faint, "%4d", number + 1);
            size_t at = 0;
            do {
                const size_t take = code_fit(p + at, n - at, width);
                argand_kit_code(ink, sx + 8, row++, p + at, take, width);
                at += take;
            } while (at < n && row < sy + 3 + room);
        }
        ++number;
        p += n + (end ? 1 : 0);
    }
    static const char keys[] = "esc closes \xc2\xb7 \xe2\x86\x90 \xe2\x86\x92 language \xc2\xb7 \xe2\x86\x91 \xe2\x86\x93 pages move";
    const ArgandKitType hint = {.fg = s->text, .max = sw - 6};
    argand_kit_type(ink, sx + 3, sy + sh - 2, keys, &hint);
    argand_kit_key_hints(&studio->hits, ink, sx + 3, sy + sh - 2, keys);
}

/* What the help says: what a person does, and what it does. The descriptions are plain ASCII: they are wrapped by
 * the byte. */
static const char *const help_lines[][2] = {
    {"click a component", "place it at the centre of the stage, selected; they are under BUILD, by what they are"},
    {"/  then type", "filter the components; enter places the first match"},
    {"drag a piece", "move it; edges snap to their neighbours"},
    {"click a piece again", "select the one beneath it"},
    {"wheel  shift+wheel", "pan a screen larger than the stage; over the desk or a sheet, move its rows; over a number being typed on, step it"},
    {"right-drag  ctrl+drag", "pan; ctrl+arrows and page up/down too"},
    {"point at one", "a component's looks, each drawn live, your own made from them, then more ways to draw it; click one to place it"},
    {"drag a \xe2\x97\x86 handle", "resize it"},
    {"arrows / shift+arrows", "nudge / resize by a cell"},
    {"desk", "click a value to edit it; press or drag on a number's line to slide it"},
    {"left  right", "on a number: step it; shift steps ten times as far, alt a tenth"},
    {"click a colour", "the colour picker: seven spaces, alpha, the colours that go with it, the nine colour stories and the palettes of the SDK; enter opens it too"},
    {"in the picker", "tab and arrows move; o l r i h v c go to a space, s to the stories and palettes, where u gives the screen the story that is shown; m to the colours that go with it, where space or a click takes one and ctrl+c or a right-click copies it; # types a colour; n takes the nearest a screen shows; enter keeps it, escape puts back what there was"},
    {"#  on a colour row", "types a colour: #3366cc, or # and a space with its channels, #oklch 0.7 0.12 250"},
    {"enter  backspace", "on a desk row: edit its value; clear it or put it back to its default (a placed component's)"},
    {"while typing", "a value opens chosen whole: type over it, or arrows, home, end and a click put the caret in it; ctrl+a chooses all, ctrl+u clears, ctrl+z puts the value back; enter or a click elsewhere keeps what is typed, escape does not"},
    {"ctrl+c  ctrl+x", "copy or cut the value of the desk row in focus, what is being typed, or a colour in the picker; on the code sheet copy the program; a paste goes into the row or the field"},
    {"o  or  All options", "every option of the piece, in layers"},
    {"k", "key the focused number at the playhead, or with none in focus where the piece is; again removes the key"},
    {"click a \xe2\x97\x86 key", "another way to move from it; drag it to retime it; delete removes it"},
    {"w", "make the focused number a wave (again: hold it still)"},
    {"click the length", "type the timeline's length; arrows step it, and the line beside it slides it"},
    {"space  , .  home", "play or pause; step the playhead (< and > too, as on a number that takes a point); rewind"},
    {"[  ]", "send the piece back or forward"},
    {"n  b", "select the next piece down the layers, or the one above; alt+down and alt+up too, from inside the details"},
    {"enter", "go into the details of the selected piece; escape comes back"},
    {"r", "name the selected piece"},
    {"l  or  Layers", "all the pieces on a sheet, the front one first"},
    {"ctrl+d  delete", "duplicate; remove the selected piece"},
    {"escape", "leave one thing: what is typed, dragged or open, then what is selected"},
    {"tab  shift+tab", "go through all that can be clicked; enter clicks it (menu: off)"},
    {"f2", "use the screen (keys, tab, pointer go to it); escape or f2 comes back"},
    {"screens", "the screens of the project: a new one, a copy, one from another project; < and > go to the one before and after"},
    {"s", "the map of the moves between the screens: enter opens one, n makes one, p plays it"},
    {"d", "the data the screens share: where it comes from, and mock data, which makes it up"},
    {"when", "when the chosen part shows, how it comes and goes, where using it leads, and the data it shares"},
    {"=  on a row", "take the value from the shared data, or from a part of another screen; delete puts back its own"},
    {"h", "outline the parts that are hidden now, or leave them out"},
    {"c", "the code sheet: the program this screen is"},
    {"ctrl+s  ctrl+e", "save to the library; export applications"},
    {"ctrl+z  ctrl+y", "undo; redo"},
    {"1 to 8", "the colours of Argand Stage, and those that pieces placed from then on start with"},
    {"ctrl+o", "the sample screens: open one to see how it is made"},
    {"i", "open a design (.json), or import a program in C, Rust, Go, Python or TypeScript; a file dropped on Argand Stage is read too"},
    {"p  or  packs", "ready components: preview, place, apply a flight"},
    {"ctrl+l", "the library: saved screens, their history, share"},
    {"m  or  menu", "the menu: every function of the top bar"},
    {"ctrl+q", "leave; asks first when changes are not saved. ctrl+c too, when no row is in focus"},
};
enum { HELP_LINES = (int)(sizeof help_lines / sizeof help_lines[0]) };

/* How many bytes of text go on a line of width cells, broken at a space; *next is where the line after it starts. */
static int help_piece(const char *text, int width, const char **next)
{
    int end = 0, space = 0, cells = 0;
    while (text[end]) {
        /* By whole characters, of the width each one has. */
        char one[8] = "";
        int n = 1;
        while (n < 7 && ((unsigned char)text[end + n] & 0xc0) == 0x80) ++n;
        memcpy(one, text + end, (size_t)n);
        const int wide = argand_kit_measure(one, 0);
        if (text[end] == ' ') space = end;
        if (cells + wide > width && end > 0) break;
        cells += wide;
        end += n;
    }
    if (!text[end]) { *next = text + end; return end; }
    const int cut = space > 0 ? space : end;            /* one word longer than the line: broken where the line ends */
    const char *after = text + cut;
    while (*after == ' ') ++after;
    *next = after;
    return cut;
}

/* The help: every entry whole, its description wrapped inside the box, on a ground nothing shows through. In a
 * window too short for all of it the arrows, the page keys and the wheel move through it, and its last row says how
 * much is left. */
/* The lines that all of the help takes, in so many columns. */
static int help_height(int text_w, bool stacked)
{
    int total = stacked ? HELP_LINES : 0;
    for (int i = 0; i < HELP_LINES; ++i) for (const char *p = help_lines[i][1]; *p; ++total) (void)help_piece(p, text_w, &p);
    return total;
}

static void paint_help(Studio *studio, const ArgandKitInk *ink, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    /* The keys take a column as wide as the longest of them (21 cells). A box too narrow for that column and a
       readable one beside it puts each key on a row of its own, with what it does under it. */
    int bw = w - 4 < 96 ? w - 4 : 96;
    const bool stacked = bw < 48;
    const int second = stacked ? 5 : bw >= 70 ? 28 : 26;
    int text_w = bw - second - 3, total = help_height(text_w, stacked);
    /* Wider, up to twice as wide a line, where that shows all of it at once: its lines are long, and a window often is. */
    for (int wider = bw + 4; bw >= 96 && wider <= w - 4 && wider <= 160 && total + 6 > h; wider += 4)
        if (help_height(wider - second - 3, false) + 6 <= h) { bw = wider; text_w = bw - second - 3; total = help_height(text_w, false); }
    /* The title and a row under it above the lines; a row, the last row's words and the frame below them. */
    const int bh = total + 6 < h ? total + 6 : h, bx = (w - bw) / 2, by = (h - bh) / 2, rows = bh - 6 > 1 ? bh - 6 : 1;
    const int beyond = total > rows ? total - rows : 0;
    if (studio->help_scroll > beyond) studio->help_scroll = beyond;
    if (studio->help_scroll < 0) studio->help_scroll = 0;
    studio->help_beyond = beyond;
    argand_kit_clear(ink, bx, by, bw, bh, s->deep);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->b, 0.6), .sheen = argand_kit_alpha(s->bright, 0.8), .sheen_at = ink->t * 0.06};
    argand_kit_frame(ink, bx, by, bw, bh, &frame);
    /* Spaced, the title is 43 cells: a box that cannot hold that has it plain. */
    if (bw >= 50) argand_kit_spaced(ink, bx + 3, by + 1, "HOW ARGAND STAGE WORKS", s->bright);
    else argand_kit_text(ink, bx + 3, by + 1, "HOW ARGAND STAGE WORKS", s->bright);
    int line = 0;
    for (int i = 0; i < HELP_LINES; ++i) {
        bool first = !stacked;
        if (stacked) {
            const int row = line++ - studio->help_scroll;
            const ArgandKitType key = {.fg = s->c, .max = bw - 6};
            if (row >= 0 && row < rows) argand_kit_type(ink, bx + 3, by + 3 + row, help_lines[i][0], &key);
        }
        for (const char *p = help_lines[i][1]; *p; ++line, first = false) {
            const char *next;
            const int n = help_piece(p, text_w, &next);
            const int row = line - studio->help_scroll;
            if (row >= 0 && row < rows) {
                char piece[400];
                snprintf(piece, sizeof piece, "%.*s", n, p);
                if (first) {
                    const ArgandKitType key = {.fg = s->c, .max = second - 4};
                    argand_kit_type(ink, bx + 3, by + 3 + row, help_lines[i][0], &key);
                }
                argand_kit_text(ink, bx + second, by + 3 + row, piece, s->text);
            }
            p = next;
        }
    }
    char last[120];
    const int left = beyond - studio->help_scroll;
    /* A box too narrow for the whole sentence says the part that matters. */
    const bool narrow = bw - 6 < 58;
    if (!beyond) snprintf(last, sizeof last, "any key or a click closes this");
    else if (left > 0) snprintf(last, sizeof last, narrow ? "%d more below: arrows move" : "%d more below: arrows, page down, wheel \xc2\xb7 other keys close", left);
    else snprintf(last, sizeof last, narrow ? "the end: arrows go back" : "the end: arrows, page up, wheel \xc2\xb7 other keys close");
    const ArgandKitType quiet = {.fg = s->dim, .max = bw - 6};
    argand_kit_type(ink, bx + 3, by + bh - 2, last, &quiet);
    /* It lies over everything, and a click anywhere closes it: its last row is where a key can click. */
    argand_kit_hits_alone(&studio->hits, ink);
    argand_kit_hits_add(&studio->hits, ink, bx + 1, by + bh - 2, bw - 2, 1, HIT_HELP, 0);
}

/* The screen's name from column x of the top bar, and whether it is saved: beside it, or on the row under it where the
 * bar is too narrow. Those words stand on a ground of their own, so that the sky behind the bar never takes their
 * contrast. A press on the name edits it where it stands; one on the words saves, which is what "not saved" asks for. */
static void paint_name(Studio *studio, const ArgandKitInk *ink, const ArgandKitInk *bar, int x)
{
    const ArgandKitStory *s = argand_kit_now();
    const int room = argand_kit_w(bar) - x;
    if (studio->naming) {
        /* Over the words beside it, or on the row under it where the bar is too narrow to type in. */
        const bool here = room >= 24;
        const int most = here ? room + 1 : argand_kit_w(ink) - x - 1, field = most < 46 ? most : 46, y = here ? 1 : 2;
        if (!here) {
            const ArgandKitType old = {.fg = s->bright, .max = room};
            argand_kit_type(bar, x, 1, studio->project.name, &old);
        }
        name_edit_paint(ink, x - 1, y, field, &studio->name, true);
        argand_kit_hits_add(&studio->hits, ink, x - 1, y, field, 1, HIT_NAME, 0);
        return;
    }
    const int dot = studio->unsaved ? 2 : 0;
    /* Just opened, it stands on the accent for a moment: this is the screen that is open now. */
    const ArgandKitType title = {.fg = studio->opened_lit ? s->ink : s->bright, .max = room - dot};
    const int named = argand_kit_measure(studio->project.name, 0);
    if (studio->opened_lit) argand_kit_fill(ink, x - 1, 1, (named < title.max ? named : title.max) + 2, 1, s->c);
    const int n = argand_kit_type(bar, x, 1, studio->project.name, &title);
    argand_kit_hits_add(&studio->hits, bar, x, 1, n > 8 ? n : 8, 1, HIT_NAME, 0);
    if (dot) argand_kit_text(bar, x + n + 1, 1, "\xe2\x97\x8f", s->d);
    char word[40], about[80];
    ArgandRgba tone;
    studio_word(studio, word, sizeof word, &tone);
    const int wide = argand_kit_measure(word, 0) + 2, after = x + n + dot + 1;
    const bool beside = after + wide <= argand_kit_w(bar);
    const int wx = beside ? after : x - 1, wy = beside ? 1 : 2;
    argand_kit_clear(ink, wx, wy, wide, 1, s->raised);
    argand_kit_text(ink, wx + 1, wy, word, tone);
    argand_kit_hits_add(&studio->hits, ink, wx, wy, wide, 1, HIT_BUTTON, BUTTON_SAVE);
    const int ax = (beside ? after + wide : after) + 2;
    snprintf(about, sizeof about, "%d\xc3\x97%d  \xc2\xb7  %s", studio->project.columns, studio->project.rows, s->name);
    if (ax + argand_kit_measure(about, 0) <= argand_kit_w(bar)) argand_kit_text(bar, ax, 1, about, s->dim);
}

/* What can be done next with what is selected or being done, the most useful first. Returns how many. What Escape does
 * is not here: its own list says it (escape.c), and it always has its place at the end. */
static int next_steps(const Studio *studio, const char *out[8])
{
    int n = several_steps(studio, out);
    if (n) return n;
    if (studio->naming || studio->pieces.naming) { out[n++] = "enter keeps the name"; return n; }
    if (studio->editing) { out[n++] = "enter keeps what you typed"; return n; }
    if (studio->length_focus) { out[n++] = "type the length in seconds"; out[n++] = "up and down step it"; out[n++] = "enter keeps it"; return n; }
    if (studio->shelf_typing) { out[n++] = "type a name"; out[n++] = "enter places the first one found"; return n; }
    if (studio->sheet_open && area == AREA_CODE) { out[n++] = "left and right: another language"; out[n++] = "up and down scroll"; return n; }
    const bool chosen = studio->selected >= 0 && studio->selected < studio->project.count;
    if (chosen && area == AREA_TIME && studio->key_lane >= 0) {
        out[n++] = "drag the key to retime it";
        out[n++] = "click it again for another way to move";
        out[n++] = "delete removes it";
        return n;
    }
    const Row *row = area == AREA_DESK && studio->desk.focus >= 0 && studio->desk.focus < studio->desk.count ? &studio->desk.rows[studio->desk.focus] : NULL;
    if (row) {
        const bool value = row->kind == ROW_VALUE, number = value && (row->value_kind == FIELD_NUMBER || row->value_kind == FIELD_INTEGER);
        const bool takes_key = value && chosen && !row->special && !row->data && !row->resource && !row->screen;
        if (number && row->moving) out[n++] = "w holds it still";
        else if (number) {
            out[n++] = "type a number";
            out[n++] = "left and right step it";
            if (takes_key) out[n++] = "k keys it";
            if (takes_key && !row->geometry && !row->keyed) out[n++] = "w makes it a wave";
        } else if (value && row->value_kind == FIELD_COLOR) {
            out[n++] = "type a colour, as #8fd7e5";
            if (takes_key && !row->moving) out[n++] = "k keys it";
        } else if (value && row->value_kind == FIELD_BOOLEAN) out[n++] = "enter turns it on or off";
        else if (value && row->value_kind == FIELD_CHOICE) { out[n++] = "left and right change it"; out[n++] = "enter lists them all"; }
        else if (value) out[n++] = "enter changes it";
        else if (row->kind == ROW_LIST || row->kind == ROW_GROUP || row->kind == ROW_ITEM) {
            out[n++] = "enter opens or closes it";
            if (row->kind == ROW_LIST) out[n++] = "+ adds one";
            if (row->kind == ROW_ITEM) out[n++] = "delete removes it";
        } else out[n++] = "enter opens it";
        out[n++] = "up and down: another row";
        return n;
    }
    if (chosen) {
        out[n++] = "\xe2\x86\x90 \xe2\x86\x91 \xe2\x86\x93 \xe2\x86\x92 move it, or drag";
        out[n++] = "shift+arrows resize";
        out[n++] = "k keys where it is";
        out[n++] = "enter: its details";
        out[n++] = "ctrl+d copies";
        out[n++] = "delete removes";
        out[n++] = "[ ] back or forward";
        return n;
    }
    if (studio->bar_shelf) { out[n++] = "click a component to place it"; out[n++] = "/ finds one"; }
    else out[n++] = "/ finds a component to place";
    if (studio->project.count) { out[n++] = "click a piece to select it"; out[n++] = "l lists them"; }
    if (studio->project.screen_count > 1) { out[n++] = "< > other screen"; out[n++] = "s map"; out[n++] = "d data"; out[n++] = "f2 use them"; }
    out[n++] = "space plays";
    return n;
}

/* The whole time that values are made up it says so, outside the screen; a press opens the data they are of. */
static void paint_mocking(Studio *studio, const ArgandKitInk *ink, int right, int y)
{
    const ArgandKitStory *s = argand_kit_now();
    static const char words[] = " MOCK DATA ";
    const int wide = argand_kit_measure(words, 0), x = right - wide;
    argand_kit_clear(ink, x, y, wide, 1, s->raised);
    argand_kit_text(ink, x, y, words, s->bad);
    argand_kit_hits_add(&studio->hits, ink, x, y, wide, 1, HIT_MOCKING, 0);
}

/* What the scene refused, or what just happened, on the line at the bottom and as many above it as it takes. */
static bool notice_paint(const Studio *studio, const ArgandKitInk *ink)
{
    const ArgandKitStory *s = argand_kit_now();
    if (studio->scene_error[0]) {
        char refused[sizeof studio->scene_error + 24];
        snprintf(refused, sizeof refused, "the scene refused: %s", studio->scene_error);
        status_lines(ink, refused, s->bad);
        return true;
    }
    if (!status_fresh(studio, ink->now)) return false;
    status_lines(ink, studio->status, studio->status_bad ? s->bad : s->text);
    return true;
}

static ArgandResult studio_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Studio *studio = (Studio *)state;
    const ArgandKitStory *s = argand_kit_now();
    ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const int w = argand_kit_w(&ink), h = argand_kit_h(&ink);
    argand_kit_hits_clear(&studio->hits);
    form_build(studio, &studio->desk);
    lanes_build(studio);

    if (studio->pointer_in)
        argand_kit_glow(&ink, argand_kit_spring_at(&studio->light_x, ink.now), argand_kit_spring_at(&studio->light_y, ink.now), 26.0, argand_kit_mix(s->b, s->bright, 0.3), 0.14);

    /* Top bar: the buttons on the right first, so the title gives way to them. */
    int rx = w - 3;
    static const char *const labels[] = {"library", "samples", "save", "export", "code", "?", "packs", "import"};
    /* Import sits at the left end, so the buttons already there keep their places. */
    static const int order[] = {BUTTON_IMPORT, BUTTON_PACKS, BUTTON_LIBRARY, BUTTON_SAMPLES, BUTTON_SAVE, BUTTON_EXPORT, BUTTON_CODE, BUTTON_HELP};
    /* Under 140 columns there is no room for all eight, so a menu button stands at their left end and its
     * menu lists every one. The thresholds leave the screen's name its nine columns beside that button. */
    const bool menu = w < 140;
    for (int k = 7; k >= 0; --k) {
        const int i = order[k];
        if ((i == BUTTON_SAMPLES || i == BUTTON_LIBRARY || i == BUTTON_PACKS) && w < 108) continue;
        if (i == BUTTON_IMPORT && menu) continue;
        rx -= argand_kit_measure(labels[i], 0) + 3;
        button(studio, &ink, rx, 1, labels[i], HIT_BUTTON, i, (i == BUTTON_CODE && studio->sheet_open) || (i == BUTTON_SAVE && studio->save_lit));
    }
    if (menu) {
        rx -= argand_kit_measure("menu", 0) + 3;
        button(studio, &ink, rx, 1, "menu", HIT_BUTTON, BUTTON_MENU, false);
    }
    rx -= w >= 110 ? 12 : 9;
    button(studio, &ink, rx, 1, studio->interact ? "using" : "design", HIT_MODE, 0, studio->interact);
    {
        const ArgandKitInk bar = argand_kit_sub(&ink, 0, 0, rx - 3, 3);
        const ArgandKitType mark = {.fg = s->c, .fg_to = s->b, .gradient = true, .spacing = 1};
        /* A name too long to stand beside the product's takes its place: it is the screen the person is working on. */
        const int mark_w = argand_kit_measure("ARGAND", 1), name_w = argand_kit_measure(studio->project.name, 0) + 2;
        const bool alone = 3 + mark_w + (w >= 128 ? 22 : 3) + name_w > argand_kit_w(&bar);
        int x = alone ? 3 : 3 + argand_kit_type(&bar, 3, 1, "ARGAND", &mark);
        if (alone) (void)0;
        else if (w >= 128) {
            x += argand_kit_text(&bar, x + 2, 1, "/", s->faint) + 4;
            const ArgandKitType sub = {.fg = s->text, .spacing = 1};
            x += argand_kit_type(&bar, x, 1, "STAGE", &sub) + 4;
        } else x += 3;
        paint_name(studio, &ink, &bar, x);
    }
    if (flow_mocking(studio)) paint_mocking(studio, &ink, w - 3, 2);

    /* Panels. The stage takes what the shelf and the desk leave, at any window from 80 by 24. */
    /* One bar on the left: the shelf, or the configurator of what is selected. */
    studio->shelf_w = w >= 200 ? 66 : w >= 150 ? 54 : w >= 120 ? 46 : w >= 100 ? 40 : 36;
    studio->desk_w = studio->shelf_w;
    studio->timeline_h = timeline_height(studio, h);
    const int top = 3, bottom = h - 2, mid_x = 1 + studio->shelf_w + 1, mid_w = w - mid_x - 1;
    paint_bar(studio, &ink, 1, top, studio->shelf_w, bottom - top);
    const int tl_y = bottom - studio->timeline_h;
    argand_kit_hits_section(&studio->hits, SECTION_STAGE);
    const int beside_w = several_beside_width(studio, mid_w);
    paint_stage(studio, &ink, mid_x, top, mid_w - beside_w, tl_y - top - 1);
    if (beside_w) several_beside_paint(studio, &ink, mid_x + mid_w - beside_w, top, beside_w, tl_y - top - 1);
    studio->timeline_x = mid_x; studio->timeline_y = tl_y; studio->timeline_w = mid_w;
    argand_kit_hits_section(&studio->hits, SECTION_TIME);
    timeline_paint(studio, &ink, mid_x, tl_y, mid_w, studio->timeline_h);

    /* The line at the bottom: what just happened, or what can happen. */
    const bool noticed = notice_paint(studio, &ink);
    if (!noticed && studio->interact) status_lines(&ink, "Using the screen: keys, Tab and the pointer go to it. Escape or F2 comes back to the design.", s->text);
    else if (!noticed) {
        /* As many of the next steps as there is room for, whole, and where to find the rest. */
        const char *steps[8], *const leaves = studio_escape_says(studio);
        const bool typing = studio->naming || studio->pieces.naming || studio->editing || studio->length_focus || studio->shelf_typing || several_typing(studio);     /* a ? is typed then */
        const int count = next_steps(studio, steps), end = w - 3 - argand_kit_measure("? help", 0), room = leaves ? end - argand_kit_measure(leaves, 0) - 3 : end;
        int x = 3;
        argand_kit_hits_section(&studio->hits, SECTION_KEYS);
        for (int i = 0; i < count && x + (i ? 3 : 0) + argand_kit_measure(steps[i], 0) + 3 <= room; ++i) {
            if (i) x += argand_kit_text(&ink, x, h - 1, " \xc2\xb7 ", s->dim);
            argand_kit_key_hints(&studio->hits, &ink, x, h - 1, steps[i]);
            x += argand_kit_text(&ink, x, h - 1, steps[i], s->dim);
        }
        if (leaves) {
            if (x > 3) x += argand_kit_text(&ink, x, h - 1, " \xc2\xb7 ", s->dim);
            argand_kit_key_hints(&studio->hits, &ink, x, h - 1, leaves);
            x += argand_kit_text(&ink, x, h - 1, leaves, s->dim);
        }
        if (!typing) {
            argand_kit_text(&ink, x, h - 1, " \xc2\xb7 ? help", s->dim);
            argand_kit_key_hints(&studio->hits, &ink, x + 3, h - 1, "? help");
        }
    }

    /* The examples of what the pointer is on in the shelf, over the stage and the timeline. */
    if (studio->look_open && board_on()) {
        const int lx = mid_x, ly = top, lw = mid_w, lh = bottom - top;
        argand_kit_clear(&ink, lx, ly, lw, lh, s->deep);
        const ArgandKitFrame edge = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.6)};
        argand_kit_frame(&ink, lx, ly, lw, lh, &edge);
        argand_kit_hits_section(&studio->hits, SECTION_LOOKS);
        argand_kit_hits_area(&studio->hits, &ink, lx, ly, lw, lh, HIT_LOOK_AREA, 0);
        board_paint(&ink, lx + 2, ly + 1, lw - 4, lh - 2, &studio->hits, HIT_LOOK, HIT_OTHER_LOOKS);
    }

    /* The map and a move: over the stage where there is room, else over everything but the line at the bottom. */
    if (several_over(studio)) {
        if (w >= 160) several_over_paint(studio, &ink, mid_x, top, mid_w, bottom - top);
        else {
            /* The lists behind it are out of reach: else Tab scrolls them to rows that nobody sees. */
            studio->hits.unseen_count = 0;
            several_over_paint(studio, &ink, 0, 0, w, h - 1);
            if (flow_mocking(studio) && !several_data_view(studio)) paint_mocking(studio, &ink, w - 3, 0);
        }
        /* A notice of several lines reaches up into what was just laid over it. */
        notice_paint(studio, &ink);
    }

    several_list_hits(studio, &ink);

    const double sheet = argand_kit_spring_at(&studio->sheet, ink.now);
    argand_kit_hits_section(&studio->hits, SECTION_CODE);
    if (sheet > 0.01) paint_sheet(studio, &ink, w, h, sheet);
    if (studio->help_open) paint_help(studio, &ink, w, h);
    return ARGAND_RESULT_OK;
}

/* ---- input ----------------------------------------------------------- */

/* True when the screen consumed the event. */
static bool forward(Studio *studio, const ArgandEvent *event, const ArgandCellPoint *at)
{
    const bool all = several_using(studio);
    ArgandScene *const scene = all ? several_scene(studio) : studio->scene;
    if (!scene) return false;
    ArgandEvent copy = *event;
    if (at) {
        const ArgandCellPoint local = {at->x - studio->canvas_x, at->y - studio->canvas_y};
        if (event->kind == ARGAND_EVENT_WHEEL) copy.data.wheel.position = local;
        else if (event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_MOVE || event->kind == ARGAND_EVENT_POINTER_UP)
            copy.data.pointer.position = local;
    }
    ArgandDispatchResult result = {0};
    if (all) several_finger(studio, argand_kit_app_finger());
    else (void)argand_tree_set_finger_size(argand_scene_tree(scene), argand_kit_app_finger());
    /* Tab moves between the screen's fields while it is being used. */
    const ArgandDispatchPolicy policy = {.traverse_focus = argand_kit_key_tabs(event) || !argand_kit_keyboard().tab_off, .clipboard = true};
    const ArgandResult took = all ? several_dispatch(studio, &copy, (ArgandByteView){0}, &policy, &result) : argand_scene_dispatch(scene, &copy, (ArgandByteView){0}, &policy, &result);
    const bool used = took == ARGAND_RESULT_OK && result.consumed;
    if (took == ARGAND_RESULT_OK && result.copied) {
        const ArgandByteView copied = argand_tree_copied(argand_scene_tree(scene));
        const bool put = argand_kit_app_copy(copied.data, copied.count);
        studio_status(studio, !put, put ? "Copied what is selected in the screen." : "Copying is not possible in this window.");
    }
    /* A rule it set off may ask what the screen cannot do: nothing of it happened, and the press would have no answer. */
    if (took != ARGAND_RESULT_OK && argand_scene_error(scene)[0]) stage_tell(studio, argand_scene_error(scene), studio->scene_seconds, studio->scene_seconds, false);
    /* A press focuses what it lands on, when that takes focus (a prompt, an editor). */
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && at) {
        ArgandNodeId hit;
        if (argand_tree_hit(argand_scene_tree(scene), copy.data.pointer.position, &hit) == ARGAND_RESULT_OK && hit.tree)
            (void)argand_tree_set_focus(argand_scene_tree(scene), hit);
    }
    /* The key of a hint that was pressed is the screen's, as the press was. */
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY, .at = event->at};
    ArgandByteView text;
    while (all ? several_pressed_key(studio, &key.data.key, &text) : argand_tree_take_pressed_key(argand_scene_tree(scene), &key.data.key, &text))
        (void)(all ? several_dispatch(studio, &key, text, &policy, &result) : argand_scene_dispatch(scene, &key, text, &policy, &result));
    return used;
}

static void pan(Studio *studio, int dx, int dy)
{
    /* Clamped when the stage is painted, against the view it then has. */
    studio->pan_x += dx;
    studio->pan_y += dy;
    if (studio->pan_x < 0) studio->pan_x = 0;
    if (studio->pan_y < 0) studio->pan_y = 0;
    if (studio->pan_x > studio->project.columns - studio->view_cols) studio->pan_x = studio->project.columns - studio->view_cols;
    if (studio->pan_y > studio->project.rows - studio->view_rows) studio->pan_y = studio->project.rows - studio->view_rows;
}

static const Row *geometry_row(const Studio *studio, const char *name)
{
    for (int i = 0; i < studio->desk.count; ++i)
        if (studio->desk.rows[i].geometry && !strcmp(studio->desk.rows[i].path, name)) return &studio->desk.rows[i];
    return NULL;
}

/* Put the selected piece's cells at box: a keyed number gets a key at the
 * playhead, a fixed one is set. Returns true when anything was keyed (the
 * edit has then been recorded already). */
static bool settle_box(Studio *studio, const int box[4])
{
    static const char *const names[4] = {"x", "y", "width", "height"};
    Piece *piece = &studio->project.pieces[studio->selected];
    int was[4];
    piece_box(studio, piece, was);
    bool keyed = false;
    for (int k = 0; k < 4; ++k) {
        if (box[k] == was[k]) continue;
        const Row *row = geometry_row(studio, names[k]);
        if (row && row->keyed) {
            const Row copy = *row;
            key_set(studio, &copy, box[k]);
            keyed = true;
            piece = &studio->project.pieces[studio->selected];
        } else *(k == 0 ? &piece->x : k == 1 ? &piece->y : k == 2 ? &piece->w : &piece->h) = box[k];
    }
    return keyed;
}

/* A piece stays on the canvas: at least one cell of it. */
static void keep_on_screen(const Studio *studio, int box[2])
{
    if (box[0] > studio->project.columns - 1) box[0] = studio->project.columns - 1;
    if (box[1] > studio->project.rows - 1) box[1] = studio->project.rows - 1;
    if (box[0] < 0) box[0] = 0;
    if (box[1] < 0) box[1] = 0;
}

/* Say where the piece is, or its size, after a move to box from was. keyed: the move was recorded as keys at the
 * playhead; when one of those was refused, why is already said. */
static void place_says(Studio *studio, const int was[4], const int box[4], bool keyed)
{
    const Piece *piece = &studio->project.pieces[studio->selected];
    const bool size = box[2] != was[2] || box[3] != was[3];
    if (!size && box[0] == was[0] && box[1] == was[1]) return;
    char at[24], when[72] = "";
    if (keyed) {
        int is[4];
        piece_box(studio, piece, is);
        if (memcmp(is, box, sizeof is)) return;
        sj_number_text(floor(studio->playhead * 100.0 + 0.5) / 100.0, at, sizeof at);
        snprintf(when, sizeof when, " at %s s: what of it moves has a key there", at);
    }
    if (size) studio_status(studio, false, "%s is %d\xc3\x97%d now%s.", piece->id, box[2], box[3], when);
    else studio_status(studio, false, "%s is at %d,%d now%s.", piece->id, box[0], box[1], when);
}

/* The colours of one of the eight stories: Argand Stage's own, and those that pieces placed from now on start with. It
 * is kept with the screen, so it is a change like any other. The colours on show follow the project (studio_frame). */
void studio_take_story(Studio *studio, int story)
{
    const char *name = argand_kit_story(story)->name;
    if (story == studio->project.story) { studio_status(studio, false, "The colours are those of %s already.", name); return; }
    studio->project.story = story;
    commit(studio);
    studio_status(studio, false, "Argand Stage, and the pieces you place next, have the colours of %s.%s Ctrl+Z goes back.", name,
                  studio->project.count ? " The ones already here keep theirs." : "");
}

static void nudge(Studio *studio, int dx, int dy, bool resize)
{
    int box[4], was[4];
    piece_box(studio, &studio->project.pieces[studio->selected], box);
    memcpy(was, box, sizeof was);
    if (resize) {
        if (box[2] + dx >= 1) box[2] += dx;
        if (box[3] + dy >= 1) box[3] += dy;
    } else {
        box[0] += dx;
        box[1] += dy;
        keep_on_screen(studio, box);
    }
    if (!memcmp(box, was, sizeof was)) {
        studio_status(studio, false, resize ? "%s cannot be smaller than one cell." : "%s is at the edge: a piece stays in sight.",
                      studio->project.pieces[studio->selected].id);
        return;
    }
    if (settle_box(studio, box)) { studio->rebuild = true; place_says(studio, was, box, true); return; }
    slot_update(studio, &studio->project.pieces[studio->selected]);
    commit(studio);
    place_says(studio, was, box, false);
}

/* While a piece is dragged its slot is placed at box, keyed or not; the
 * edit itself is made when the drag ends. */
static void drag_slot(Studio *studio, const int box[4])
{
    Piece shown = studio->project.pieces[studio->selected];
    shown.motion = NULL;
    shown.x = box[0]; shown.y = box[1]; shown.w = box[2]; shown.h = box[3];
    slot_update(studio, &shown);
}

/* Whether the keys go to the screen being used: not while the help lies over it or something of Argand Stage's is typed. */
static bool screen_has_keys(const Studio *studio)
{
    return studio->interact && !studio->help_open && !studio->naming && !studio->pieces.naming && !studio->editing && !studio->shelf_typing && !studio->length_focus;
}

/* The keys of the code view: which language, and which lines show. What opens a window or a mode of its own still does;
 * nothing else goes past it. */
static bool code_key(Studio *studio, uint32_t code)
{
    const int page = studio->code_rows > 2 ? studio->code_rows - 1 : 1;
    if (code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT) {
        studio->language = (studio->language + (code == ARGAND_KEY_LEFT ? LANG_COUNT - 1 : 1)) % LANG_COUNT;
        studio->code_stale = true;
        studio->code_scroll = 0;
    } else if (code == ARGAND_KEY_DOWN || code == ARGAND_KEY_UP) studio->code_scroll += code == ARGAND_KEY_DOWN ? 3 : -3;
    else if (code == ARGAND_KEY_PAGE_DOWN || code == ARGAND_KEY_PAGE_UP) studio->code_scroll += code == ARGAND_KEY_PAGE_DOWN ? page : -page;
    else if (code == ARGAND_KEY_HOME) studio->code_scroll = 0;
    else if (code == ARGAND_KEY_END) studio->code_scroll = studio->code_last;
    else if (code < 0x110000 && strchr("c?mipol/", (int)(code < 128 ? code : 1))) return false;
    else if (code == ARGAND_KEY_F2) return false;
    else studio_status(studio, false, "The code view has the keys. Escape closes it.");
    return true;
}

/* Ctrl+C or Ctrl+X on the desk: the filter or the length being typed, the program of the code sheet, or the value of the
 * row in focus. False when none of them is there. */
static bool copy_chosen(Studio *studio, const ArgandEvent *event)
{
    if (studio->shelf_typing && studio->shelf_filter[0]) return field_key(studio, event, studio->shelf_filter);
    if (studio->length_typing && studio->length_text[0]) return field_key(studio, event, studio->length_text);
    if (studio->sheet_open && studio->code) { (void)studio_copy(studio, studio->code, "the program"); return true; }
    return area == AREA_DESK && (event->data.key.key == 'c' ? form_copy(studio, &studio->desk) : form_cut(studio, &studio->desk));
}

static void step_screen(Studio *studio, int step)
{
    const int count = studio->project.screen_count, to = studio->project.screen_at + step;
    if (to < 0 || to >= count) studio_status(studio, false, step < 0 ? "This is the first screen." : "This is the last screen.");
    else (void)studio_go_screen(studio, to);
}

static void on_key(Studio *studio, const ArgandEvent *event)
{
    const ArgandKeyInput in = event->data.key;
    uint32_t code = in.key;
    const bool control = (in.modifiers & ARGAND_MOD_CONTROL) != 0, shift = (in.modifiers & ARGAND_MOD_SHIFT) != 0;
    /* A key that is waited for is taken, whichever it is: Escape goes back from more screens than any other. */
    if (several_waits(studio)) { (void)several_key(studio, event); return; }
    if (code == ARGAND_KEY_ESCAPE) { studio_escape(studio, event); return; }
    /* The name being typed at the top has every key but the chords, which keep it first. */
    if (studio->naming) {
        if (code == ARGAND_KEY_ENTER || code == ARGAND_KEY_TAB) { (void)naming_keep(studio); return; }
        if (name_edit_key(&studio->name, event) || !control) return;
        if (!naming_keep(studio)) return;
    }
    if (control && (code == 'c' || code == 'x') && !studio->editing && !screen_has_keys(studio)) {
        /* What there is to copy or cut, else in a terminal Ctrl+C leaves, as everywhere. */
        if (copy_chosen(studio, event)) return;
#ifdef ARGAND_KIT_WEB_PAGE
        code = 'x';     /* A page is not left with a key. */
#endif
        if (code == 'x') { studio_status(studio, false, "Choose a value on the desk first: the key takes that one."); return; }
    }
    /* What is selected in the screen being used is copied; with nothing selected the key leaves. */
    if (control && code == 'c' && screen_has_keys(studio)) {
        const ArgandEvent copy = {.kind = ARGAND_EVENT_COPY, .at = event->at};
        if ((studio->key_used = forward(studio, &copy, NULL))) return;
    }
    if (control && (code == 'q' || (code == 'c' && !studio->editing))) {
        (void)form_commit(studio, false);
        (void)studio_leave(studio, LEAVE_QUIT, 0, NULL, NULL, false);
        return;
    }
    /* Ctrl+S saves whatever is being done: what is being typed is kept first. The screen being used has it first. */
    if (control && code == 's') {
        if (screen_has_keys(studio)) studio->key_used = forward(studio, event, NULL);
        if (!studio->key_used) studio_save_asked(studio);
        return;
    }
    if (screen_has_keys(studio)) {
        if (code == ARGAND_KEY_F2) { studio_use_screen(studio, false); return; }
        studio->escape_taken = false;
        studio->key_used = forward(studio, event, NULL);
        return;
    }
    if (studio->editing) {
        /* A command is not typed: what was typed is taken first, as Enter takes it, and then the command is done. One undo
         * while a value is being typed takes back the typing. */
        if (control && code == 'z') { studio->editing = false; studio_status(studio, false, "What was typed is gone; the value is as it was."); return; }
        if (!control || code >= 128 || !strchr("oelyd", (int)code)) { form_key(studio, studio->edit_form ? studio->edit_form : &studio->desk, event); return; }
        if (!form_commit(studio, true)) return;
    }
    if (piece_naming_key(studio, event)) return;
    if (studio->help_open) {
        /* The keys that move through it; any other closes it. */
        const int page = studio->help_beyond > 6 ? 6 : studio->help_beyond;
        if (studio->help_beyond && (code == ARGAND_KEY_DOWN || code == ARGAND_KEY_UP)) studio->help_scroll += code == ARGAND_KEY_DOWN ? 1 : -1;
        else if (studio->help_beyond && (code == ARGAND_KEY_PAGE_DOWN || code == ARGAND_KEY_PAGE_UP)) studio->help_scroll += code == ARGAND_KEY_PAGE_DOWN ? page : -page;
        else if (studio->help_beyond && code == ARGAND_KEY_HOME) studio->help_scroll = 0;
        else if (studio->help_beyond && code == ARGAND_KEY_END) studio->help_scroll = studio->help_beyond;
        else studio->help_open = false;
        if (studio->help_scroll < 0) studio->help_scroll = 0;
        if (studio->help_scroll > studio->help_beyond) studio->help_scroll = studio->help_beyond;
        return;
    }
    /* The code view has the keys from when it opens until a press beside it: none of them may change what it covers. */
    if (studio->sheet_open && area == AREA_CODE && !control && !studio->shelf_typing && code_key(studio, code)) return;
    if (!studio->shelf_typing && !studio->length_focus && (several_key(studio, event) || several_awaits_text(studio, event))) return;
    if (timeline_key(studio, event)) return;
    if (studio->shelf_typing) {
        /* Typed characters arrive as text; these keys steer the filter. */
        if (field_key(studio, event, studio->shelf_filter)) return;
        if (code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN) look_step(studio, code == ARGAND_KEY_DOWN ? 1 : -1);
        else if (studio->look_open && (code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT)) (void)board_key(code);
        else if (code == ARGAND_KEY_BACKSPACE) {
            line_back(studio->shelf_filter);
        } else if (code == ARGAND_KEY_ENTER && studio->look_open) {
            look_place(studio, board_focused());
            studio->shelf_typing = false;
            studio->shelf_filter[0] = 0;
        } else if (code == ARGAND_KEY_ENTER) {
            const int first = shelf_first(studio);
            studio->shelf_typing = false;
            studio->shelf_filter[0] = 0;
            if (first >= 0) place(studio, first);
        }
        return;
    }
    if (code == '/' && !control) { studio->shelf_typing = true; studio->shelf_filter[0] = 0; studio->shelf_scroll = 0; return; }
    if (control && (code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT || code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN)) {
        pan(studio, code == ARGAND_KEY_LEFT ? -4 : code == ARGAND_KEY_RIGHT ? 4 : 0, code == ARGAND_KEY_UP ? -2 : code == ARGAND_KEY_DOWN ? 2 : 0);
        return;
    }
    if (control) {
        if (code == 'o') samples_open(studio);
        else if (code == 'l') library_sheet_open(studio);
        else if (code == 'e') export_project(studio);
        else if (code == 'z') studio_undo(studio, shift);
        else if (code == 'y') studio_undo(studio, true);
        else if (code == 'd') duplicate(studio);
        return;
    }
    if ((in.modifiers & ARGAND_MOD_ALT) && (code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN)) { pieces_step(studio, code == ARGAND_KEY_DOWN ? 1 : -1); return; }
    if (area == AREA_DESK && studio->desk.count > 0 && !control && form_key(studio, &studio->desk, event)) return;
    const bool chosen = studio->selected >= 0 && studio->selected < studio->project.count;
    /* Arrows pan when nothing is chosen, or with Ctrl; Page Up and Down pan by a view. */
    const int pan_dx = code == ARGAND_KEY_LEFT ? -4 : code == ARGAND_KEY_RIGHT ? 4 : 0, pan_dy = code == ARGAND_KEY_UP ? -2 : code == ARGAND_KEY_DOWN ? 2 : 0;
    if ((pan_dx || pan_dy) && (!chosen || control)) { pan(studio, pan_dx, pan_dy); return; }
    if (code == ARGAND_KEY_PAGE_UP || code == ARGAND_KEY_PAGE_DOWN) {
        pan(studio, 0, (code == ARGAND_KEY_PAGE_UP ? -1 : 1) * (studio->view_rows > 2 ? studio->view_rows - 2 : 1));
        return;
    }
    switch (code) {
    case ARGAND_KEY_TAB: case ARGAND_KEY_F2: studio_use_screen(studio, true); break;
    case ' ': set_playing(studio, !studio->playing); break;
    case ',': set_playing(studio, false); seek(studio, studio->playhead - 0.05); break;
    case '.': set_playing(studio, false); seek(studio, studio->playhead + 0.05); break;
    /* The same two steps while a number is in focus, where a point begins a number. */
    /* Of several screens they show the one before and the one after. */
    case '<': case '>':
        if (studio->project.screen_count > 1) { step_screen(studio, code == '<' ? -1 : 1); break; }
        set_playing(studio, false);
        seek(studio, studio->playhead + (code == '<' ? -0.05 : 0.05));
        break;
    case 's': several_map_open(studio); break;
    case 'd': several_data_open(studio); break;
    case 'h':
        studio->hidden_out = !studio->hidden_out;
        studio_status(studio, false, studio->hidden_out ? "Hidden parts are left out." : "Hidden parts are outlined where they will be.");
        break;
    case ARGAND_KEY_HOME: seek(studio, 0.0); studio->rebuild = true; break;
    case 'c': studio_function(studio, BUTTON_CODE); break;
    case '?': studio->help_open = true; studio->help_scroll = 0; break;
    case 'o': options_open(studio); break;
    case 'p': packs_open(studio); break;
    case 'i': import_sheet_open(studio); break;
    case 'm': menu_open(studio); break;
    case 'l': pieces_sheet_open(studio); break;
    case 'n': pieces_step(studio, 1); break;
    case 'b': pieces_step(studio, -1); break;
    case 'r': piece_naming_begin(studio); break;
    case ARGAND_KEY_ENTER: pieces_details(studio); break;
    case 'w': form_wave(studio, &studio->desk); break;
    case 'k': key_here(studio); break;
    case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8':
        studio_take_story(studio, (int)code - '1');
        break;
    case ARGAND_KEY_LEFT: if (chosen) nudge(studio, -1, 0, shift); break;
    case ARGAND_KEY_RIGHT: if (chosen) nudge(studio, 1, 0, shift); break;
    case ARGAND_KEY_UP: if (chosen) nudge(studio, 0, -1, shift); break;
    case ARGAND_KEY_DOWN: if (chosen) nudge(studio, 0, 1, shift); break;
    case ARGAND_KEY_DELETE: case ARGAND_KEY_BACKSPACE:
        /* After a press on a key of the timeline, that key; else the piece. */
        if (chosen && area == AREA_TIME && studio->key_lane >= 0) { key_remove(studio, studio->key_lane, studio->key_index); break; }
        if (chosen) remove_piece(studio);
        break;
    case '[': case ']': if (chosen) reorder(studio, code == ']' ? 1 : -1); break;
    default: break;
    }
}

void studio_stage_key(Studio *studio, const ArgandEvent *event)
{
    area = AREA_STAGE;
    studio->desk.focus = -1;
    on_key(studio, event);
}

/* What a button of the top bar does, and its row of the menu. */
void studio_function(Studio *studio, int function)
{
    if (function == BUTTON_LIBRARY) library_sheet_open(studio);
    else if (function == BUTTON_SAMPLES) samples_open(studio);
    else if (function == BUTTON_PACKS) packs_open(studio);
    else if (function == BUTTON_IMPORT) import_sheet_open(studio);
    else if (function == BUTTON_SAVE) studio_save_asked(studio);
    else if (function == BUTTON_SAVE_AS) studio_save_as(studio);
    else if (function == BUTTON_EXPORT) export_project(studio);
    else if (function == BUTTON_HELP) { studio->help_open = true; studio->help_scroll = 0; }
    else if (function == BUTTON_MENU) menu_open(studio);
    else if (function == BUTTON_CODE) {
        studio->sheet_open = !studio->sheet_open;
        studio->code_stale = true;
        area = studio->sheet_open ? AREA_CODE : AREA_STAGE;
        argand_kit_spring_to(&studio->sheet, studio->sheet_open ? 1.0 : 0.0, studio->now);
    }
}

void studio_drag_start(Studio *studio, int drag)
{
    studio->drag = (Drag)drag;
    studio->drag_playhead = studio->playhead;
    studio->drag_playing = studio->playing;
    studio->drag_unsaved = studio->unsaved;
    studio->drag_edited = studio->edited;
    free(studio->drag_state);
    studio->drag_state = NULL;
    /* These change the screen at every step. */
    if ((drag == DRAG_SCRUB || drag == DRAG_SLIDE || drag == DRAG_LENGTH || drag == DRAG_KEY) && studio->history.at > 0) studio->drag_state = history_text(&studio->history, 0);
}

void studio_drag_cancel(Studio *studio)
{
    const Drag drag = studio->drag;
    studio->drag = DRAG_NONE;
    edits_release(studio);
    studio->guide_x_on = studio->guide_y_on = false;
    Piece *piece = studio->selected >= 0 && studio->selected < studio->project.count ? &studio->project.pieces[studio->selected] : NULL;
    if (drag == DRAG_PAN) {
        studio->pan_x = studio->pan_from_x;
        studio->pan_y = studio->pan_from_y;
    } else if ((drag == DRAG_MOVE || drag == DRAG_RESIZE) && piece) {
        /* A piece that moves with time was only drawn elsewhere; any other was given the place it was dragged to. */
        if (!piece->motion) {
            piece->x = studio->drag_box[0];
            piece->y = studio->drag_box[1];
            piece->w = studio->drag_box[2];
            piece->h = studio->drag_box[3];
        }
        studio->rebuild = true;
    } else if (drag == DRAG_TIME || drag == DRAG_KEY) {
        seek(studio, studio->drag_playhead);
        set_playing(studio, studio->drag_playing);
    }
    if (studio->drag_state) {
        char error[64];
        History *history = &studio->history;
        (void)history_drop_to(history, studio->drag_state);
        (void)project_load(&studio->project, studio->drag_state, error, sizeof error);
        history_push(history, &studio->project);
        free(studio->drag_state);
        studio->drag_state = NULL;
        studio->unsaved = studio->drag_unsaved;
        studio->edited = studio->drag_edited;
        studio->rebuild = true;
        studio->code_stale = true;
        timeline_settle(studio);
    }
    studio_status(studio, false, "Put back as it was.");
}

bool studio_forward_key(Studio *studio, const ArgandEvent *event) { return studio->key_used = forward(studio, event, NULL); }

static void begin_pan(Studio *studio, ArgandCellPoint at)
{
    studio_drag_start(studio, DRAG_PAN);
    studio->pan_grab_x = at.x;
    studio->pan_grab_y = at.y;
    studio->pan_from_x = studio->pan_x;
    studio->pan_from_y = studio->pan_y;
}

/* The place the piece about to be dragged has in the document. */
static void drag_box(Studio *studio)
{
    const int box[4] = {studio->before.x, studio->before.y, studio->before.w, studio->before.h};
    memcpy(studio->drag_box, box, sizeof box);
}

static void on_down(Studio *studio, ArgandCellPoint at, uint32_t button, uint32_t modifiers)
{
    const bool secondary = (button & ARGAND_BUTTON_SECONDARY) != 0;
    const ArgandKitHit *hit = argand_kit_hits_at(&studio->hits, at.x, at.y);
    if (studio->help_open) { studio->help_open = false; return; }
    /* A press anywhere else keeps the name being typed. One that cannot be a name is let go of, and the bottom line says why. */
    if (studio->naming && !(hit && hit->id == HIT_NAME) && !naming_keep(studio)) studio->naming = false;
    if (!hit) return;
    if (several_press(studio, hit, at.x)) return;
    several_elsewhere(studio);
    if (studio->editing && hit->id != form_hit()) (void)form_commit(studio, false);
    if (hit->id != HIT_PIECE_NAME) piece_naming_end(studio, true);
    if (hit->id != timeline_hit_loop() && hit->id != timeline_hit_length()) studio->length_focus = studio->length_typing = false;
    if (hit->id != HIT_SHELF_FILTER && hit->id != HIT_SHELF && hit->id != HIT_SHELF_ITEM && hit->id != HIT_SHELF_COMPONENT && hit->id != HIT_LOOK && hit->id != HIT_LOOK_AREA && hit->id != HIT_OTHER_LOOKS) studio->shelf_typing = false;
    if (hit->id == HIT_OTHER_LOOKS) { board_shuffle(studio->now); return; }
    if (hit->id == HIT_LOOK) { look_place(studio, hit->data); studio->shelf_typing = false; return; }
    if (hit->id == HIT_LOOK_AREA) return;
    studio_look_close(studio);
    if (hit->id == HIT_SHELF) { place(studio, hit->data); area = AREA_STAGE; studio->shelf_typing = false; }
    else if (hit->id == HIT_SHELF_COMPONENT) { if (component_place(studio, hit->data, -1)) { area = AREA_STAGE; studio->shelf_typing = false; } }
    else if (hit->id == HIT_SHELF_ITEM) { if (pack_place(studio, hit->data, false)) { area = AREA_STAGE; studio->shelf_typing = false; studio->shelf_filter[0] = 0; } }
    else if (hit->id == HIT_SHELF_FILTER) { studio->shelf_typing = true; studio->shelf_scroll = 0; }
    else if (hit->id == HIT_SHELF_GROUP) studio->shelf_folded ^= 1u << (hit->data & 31);
    else if (hit->id == HIT_SHELF_PACK) {
        /* A pack's components, or the ones the shelf's filter names, in the packs sheet. */
        int components = 0;
        const PackItem *first = hit->data >= 0 ? pack_group(hit->data, &components) : NULL;
        packs_open_filtered(studio, first ? first->pack_title : studio->shelf_filter);
        studio->shelf_typing = false;
    }
    else if (hit->id == HIT_BAR_TAB) {
        studio->bar_shelf = hit->data == 0;
        studio->bar_placed = hit->data == 2;
        studio->bar_screens = hit->data == 3;
        studio->bar_when = hit->data == 4;
        if (studio->bar_shelf) studio->bar_back = true;       /* it is where the person went, so it is where they come back to */
        studio->shelf_typing = false;
    } else if (hit->id == HIT_NAME) naming_start(studio);
    else if (hit->id == HIT_PLACED) {
        /* The first press shows which one it is, on the stage; the next one turns to its details. */
        const bool again = studio->selected == hit->data;
        select_piece(studio, hit->data);
        studio->bar_placed = !again;
        area = AREA_STAGE;
    }
    else if (hit->id == HIT_LAYER) { select_piece(studio, hit->data); area = AREA_STAGE; }
    else if (hit->id == HIT_LAYERS_ALL) pieces_sheet_open(studio);
    else if (hit->id == HIT_PIECE_NAME) piece_naming_begin(studio);
    else if (hit->id == HIT_MOCKING) several_data_open(studio);
    else if (hit->id == HIT_MODE) studio_use_screen(studio, !studio->interact);
    else if (hit->id == HIT_LANG) { studio->language = hit->data; studio->code_stale = true; studio->code_scroll = 0; area = AREA_CODE; }
    else if (hit->id == HIT_SHEET) area = AREA_CODE;
    else if (hit->id == HIT_BUTTON) studio_function(studio, hit->data);
    else if ((hit->id == HIT_HANDLE || hit->id == HIT_STAGE) &&
               (secondary || (button & ARGAND_BUTTON_MIDDLE) || (modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT)))) {
        area = AREA_STAGE;
        begin_pan(studio, at);
    } else if (hit->id == HIT_HANDLE && studio->selected >= 0) {
        studio_drag_start(studio, DRAG_RESIZE);
        studio->handle = hit->data;
        studio->before = studio->project.pieces[studio->selected];
        drag_box(studio);
        piece_box(studio, &studio->before, studio->before_box);
        studio->grab_x = at.x;
        studio->grab_y = at.y;
        area = AREA_STAGE;
    } else if (hit->id == HIT_STAGE) {
        area = AREA_STAGE;
        studio->desk.focus = -1;
        const int cx = at.x - studio->canvas_x, cy = at.y - studio->canvas_y;
        const bool on_view = at.x >= studio->view_x && at.x < studio->view_x + studio->view_cols &&
                             at.y >= studio->view_y && at.y < studio->view_y + studio->view_rows;
        /* A press on the selected piece keeps it, so it can be dragged even
         * where something lies over it; a click without a drag then reaches
         * the piece beneath (see on_up). Otherwise the topmost piece. */
        int index = -1;
        studio->down_selected = studio->selected;
        studio->down_moved = false;
        if (on_view) {
            int box[4];
            if (studio->selected >= 0 && studio->selected < studio->project.count &&
                (piece_box(studio, &studio->project.pieces[studio->selected], box), box_has(box, cx, cy)))
                index = studio->selected;
            else index = piece_at(studio, cx, cy);
        }
        select_piece(studio, index);
        if (index >= 0) {
            studio_drag_start(studio, DRAG_MOVE);
            studio->before = studio->project.pieces[index];
            drag_box(studio);
            piece_box(studio, &studio->before, studio->before_box);
            studio->grab_x = at.x;
            studio->grab_y = at.y;
        }
    } else if (hit->id == form_hit()) { area = AREA_DESK; form_press(studio, &studio->desk, hit->data, at.x, at.y, secondary); }
    else if (hit->id == timeline_hit_play()) set_playing(studio, !studio->playing);
    else if (hit->id == timeline_hit_loop()) {
        /* A click focuses the length; a second click types it. Its track is beside it. */
        if (studio->length_focus) { studio->length_typing = true; studio->length_text[0] = 0; }
        studio->length_focus = true;
        area = AREA_TIME;
    } else if (hit->id == timeline_hit_length()) { area = AREA_TIME; timeline_length_press(studio, at.x); }
    else if (hit->id == timeline_hit_natural()) timeline_length(studio, studio->natural);
    else if (hit->id == timeline_hit_key()) {
        area = AREA_TIME;
        studio->key_lane = hit->data / 100;
        studio->key_index = hit->data % 100;
        studio_drag_start(studio, DRAG_KEY);
        studio->grab_x = at.x;
        edits_hold(studio);
        set_playing(studio, false);
        if (studio->key_lane < studio->lane_count) seek(studio, (double)studio->lanes[studio->key_lane].keys[studio->key_index].at_us / 1e6);
    } else if (hit->id == timeline_hit_time()) {
        area = AREA_TIME;
        studio_drag_start(studio, DRAG_TIME);
        studio->key_lane = studio->key_index = -1;
        set_playing(studio, false);
        seek(studio, timeline_time_at(studio, at.x));
    } else if (hit->id == timeline_hit_lane()) timeline_lane_press(studio, hit->data);
}

static void on_move(Studio *studio, ArgandCellPoint at)
{
    if (several_drag(studio, at.x)) return;
    if (studio->drag == DRAG_PAN) {
        studio->pan_x = studio->pan_from_x - (at.x - studio->pan_grab_x);
        studio->pan_y = studio->pan_from_y - (at.y - studio->pan_grab_y);
        pan(studio, 0, 0);
    } else if (studio->drag == DRAG_MOVE && studio->selected >= 0) {
        if (at.x != studio->grab_x || at.y != studio->grab_y) studio->down_moved = true;
        Piece *piece = &studio->project.pieces[studio->selected];
        Piece moved = *piece;
        moved.x = studio->before_box[0] + at.x - studio->grab_x;
        moved.y = studio->before_box[1] + at.y - studio->grab_y;
        moved.w = studio->before_box[2];
        moved.h = studio->before_box[3];
        snap_piece(studio, &moved);
        int box[4] = {moved.x, moved.y, moved.w, moved.h};
        keep_on_screen(studio, box);
        moved.x = box[0];
        moved.y = box[1];
        if (piece->motion) drag_slot(studio, box);
        else if (piece->x != moved.x || piece->y != moved.y) { piece->x = moved.x; piece->y = moved.y; slot_update(studio, piece); }
        studio->before.x = moved.x;     /* where the drag stands, for the end of it */
        studio->before.y = moved.y;
    } else if (studio->drag == DRAG_RESIZE && studio->selected >= 0) {
        Piece *piece = &studio->project.pieces[studio->selected];
        const int dx = at.x - studio->grab_x, dy = at.y - studio->grab_y;
        /* Handles run row by row: 0 1 2 / 3 . 4 / 5 6 7. */
        const int col = studio->handle < 3 ? studio->handle : studio->handle < 5 ? (studio->handle == 3 ? 0 : 2) : studio->handle - 5;
        const int row = studio->handle < 3 ? 0 : studio->handle < 5 ? 1 : 2;
        int x0 = studio->before_box[0], y0 = studio->before_box[1], x1 = x0 + studio->before_box[2], y1 = y0 + studio->before_box[3];
        if (col == 0) x0 += dx;
        if (col == 2) x1 += dx;
        if (row == 0) y0 += dy;
        if (row == 2) y1 += dy;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 - x0 < 1) { if (col == 0) x0 = x1 - 1; else x1 = x0 + 1; }
        if (y1 - y0 < 1) { if (row == 0) y0 = y1 - 1; else y1 = y0 + 1; }
        const int box[4] = {x0, y0, x1 - x0, y1 - y0};
        if (piece->motion) drag_slot(studio, box);
        else if (piece->x != x0 || piece->y != y0 || piece->w != x1 - x0 || piece->h != y1 - y0) {
            piece->x = x0; piece->y = y0; piece->w = x1 - x0; piece->h = y1 - y0;
            slot_update(studio, piece);
        }
        studio->before.x = box[0]; studio->before.y = box[1]; studio->before.w = box[2]; studio->before.h = box[3];
    } else if (studio->drag == DRAG_SCRUB) form_scrub(studio, at.x);
    else if (studio->drag == DRAG_SLIDE) form_slide(studio, at.x);
    else if (studio->drag == DRAG_LENGTH) timeline_length_slide(studio, at.x);
    else if (studio->drag == DRAG_TIME) seek(studio, timeline_time_at(studio, at.x));
    else if (studio->drag == DRAG_KEY) {
        const double seconds = timeline_time_at(studio, at.x);
        key_move(studio, studio->key_lane, studio->key_index, seconds);
        seek(studio, floor(seconds * 20.0 + 0.5) / 20.0);
    } else {
        const int cx = at.x - studio->canvas_x, cy = at.y - studio->canvas_y;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->hits, at.x, at.y);
        const bool on_view = at.x >= studio->view_x && at.x < studio->view_x + studio->view_cols &&
                             at.y >= studio->view_y && at.y < studio->view_y + studio->view_rows;
        look_follow(studio, hit);
        studio->hover = on_view && hit && (hit->id == HIT_STAGE || hit->id == HIT_HANDLE) ? piece_at(studio, cx, cy) : hit && hit->id == HIT_PLACED ? hit->data : -1;
    }
}

/* The examples of a row of the shelf, after a moment; or none. */
static void look_at(Studio *studio, BoardKind kind, int index)
{
    if (studio->look_kind == kind && studio->look_index == index) return;
    studio->look_kind = kind;
    studio->look_index = index;
    studio->look_since = studio->now;
    if (kind == BOARD_NOTHING) studio->look_open = false;
}

void studio_look_close(Studio *studio) { look_at(studio, BOARD_NOTHING, -1); }

/* The pointer, over the shelf or the examples it opened. */
static void look_follow(Studio *studio, const ArgandKitHit *hit)
{
    if (hit && hit->id == HIT_SHELF) look_at(studio, BOARD_STARTER, hit->data);
    else if (hit && hit->id == HIT_SHELF_COMPONENT) look_at(studio, BOARD_COMPONENT, hit->data);
    else if (hit && hit->id == HIT_SHELF_ITEM) look_at(studio, BOARD_PACK, hit->data);
    else if (hit && hit->id == HIT_SHELF_PACK && hit->data >= 0) {
        int components = 0;
        const PackItem *first = pack_group(hit->data, &components);
        if (first) look_at(studio, BOARD_GROUP, (int)(first - pack_item(0)));
    } else if (hit && hit->id == HIT_LOOK) board_focus(hit->data);
    else if (!hit || (hit->id != HIT_LOOK_AREA && hit->id != HIT_OTHER_LOOKS && hit->id != HIT_SHELF_AREA && hit->id != HIT_SHELF_GROUP && hit->id != HIT_SHELF_FILTER))
        look_at(studio, BOARD_NOTHING, -1);
}

/* While the filter is typed, up and down go through what it finds. */
static void look_step(Studio *studio, int by)
{
    /* The shelf's own first, then the packs', as the list has them. */
    const int own = starter_count(), all = own + pack_item_count();
    int at = studio->look_kind == BOARD_STARTER ? studio->look_index : studio->look_kind == BOARD_PACK ? own + studio->look_index : by > 0 ? -1 : all;
    for (at += by; at >= 0 && at < all && !(at < own ? shelf_matches(studio, starter_at(at)) : shelf_names(studio, pack_item(at - own)->title)); at += by) {}
    if (at < 0 || at >= all) return;
    look_at(studio, at < own ? BOARD_STARTER : BOARD_PACK, at < own ? at : at - own);
    studio->look_since = studio->now - 1000000;      /* asked for outright: at once */
}

/* A look of one of the shelf's components, as it is: a starter, or a pack's component, which the piece then follows.
 * tile -1 is the component's first look. */
static bool component_place(Studio *studio, int component, int tile)
{
    int starter = board_tile_starter(tile), pack = board_tile_pack(tile);
    if (tile < 0) {
        CatalogLook first;
        if (catalog_looks(component, &first, 1) < 1) return false;
        starter = first.starter;
        pack = first.pack;
    }
    if (starter >= 0) { place(studio, starter); return true; }
    if (pack >= 0) return pack_place(studio, pack, false);
    return board_place(studio, tile);
}

/* A tile pressed, or Enter on it: what it shows goes on the screen. */
static void look_place(Studio *studio, int tile)
{
    if (studio->look_kind == BOARD_COMPONENT) { if (!component_place(studio, studio->look_index, tile)) return; }
    else if (studio->look_kind == BOARD_STARTER && tile < 0) place(studio, studio->look_index);
    else if ((studio->look_kind == BOARD_GROUP || studio->look_kind == BOARD_PACK) && tile < 0) (void)pack_place(studio, studio->look_index, false);
    else if (!board_place(studio, tile)) return;
    studio_look_close(studio);
    area = AREA_STAGE;
}

static void on_up(Studio *studio, ArgandCellPoint at)
{
    if (several_release(studio, at.x)) return;
    const Drag drag = studio->drag;
    studio->drag = DRAG_NONE;
    edits_release(studio);
    studio->guide_x_on = studio->guide_y_on = false;
    if ((drag == DRAG_MOVE || drag == DRAG_RESIZE) && studio->selected >= 0) {
        if (drag == DRAG_MOVE && !studio->down_moved) {
            /* A click without a drag on the piece that was already selected reaches the one beneath. */
            if (studio->down_selected == studio->selected) {
                const int beneath = piece_under(studio, at.x - studio->canvas_x, at.y - studio->canvas_y, studio->selected);
                if (beneath >= 0 && beneath != studio->selected) {
                    select_piece(studio, beneath);
                    studio_status(studio, false, "%s, beneath. Click again to go deeper.", studio->project.pieces[beneath].id);
                }
            }
            return;
        }
        const int box[4] = {studio->before.x, studio->before.y, drag == DRAG_RESIZE ? studio->before.w : studio->before_box[2],
                            drag == DRAG_RESIZE ? studio->before.h : studio->before_box[3]};
        const Piece *piece = &studio->project.pieces[studio->selected];
        if (piece->motion) {
            const bool keyed = settle_box(studio, box);
            studio->rebuild = true;
            if (!keyed) commit(studio);
            place_says(studio, studio->before_box, box, keyed);
            return;
        }
        if (box[0] != studio->before_box[0] || box[1] != studio->before_box[1] || box[2] != studio->before_box[2] || box[3] != studio->before_box[3]) {
            commit(studio);
            place_says(studio, studio->before_box, box, false);
        }
    } else if (drag == DRAG_SCRUB) form_release(studio, at.x);
    else if (drag == DRAG_KEY && at.x == studio->grab_x) key_ease(studio, studio->key_lane, studio->key_index);
}

/* Pasted text. A file dragged onto the terminal, or dropped on the page, arrives as its path. A row of the desk that asks
 * for a file and is in use has it first; then what opens by itself does: a model, a picture, a font, a program, a design. Any other
 * file goes to a row that asks for one, and is never taken without a word. The rest is text for what is being typed. */
static void paste(Studio *studio, const char *data, size_t count)
{
    char line[1024], full[1024];
    while (count && (data[count - 1] == '\n' || data[count - 1] == '\r')) --count;
    line[0] = full[0] = 0;
    if (count < sizeof line && !memchr(data, '\n', count)) { memcpy(line, data, count); line[count] = 0; file_path_clean(line, full, sizeof full); }
    struct stat held;
    const bool typing = studio->editing || studio->shelf_typing, file = full[0] && strchr(full, '/') && stat(full, &held) == 0 && S_ISREG(held.st_mode);
    if (file && form_take_file(studio, full, true)) return;
    const bool model = looks_like_obj_path(data, count), picture = looks_like_picture_path(data, count), font = line[0] && looks_like_tdf_path(data, count);
    const bool source = looks_like_source_path(data, count) && !(typing && studio_design_path(full));
    if (model || picture || font || source) studio->editing = studio->shelf_typing = false;
    if (model) model_load_obj(studio, line);
    else if (picture) picture_load(studio, line);
    else if (font) {
        /* A TheDraw font, dragged or pasted back by the page's fetch: into the selected font, or a new one. */
        char op[32] = "";
        if (studio->resource >= 0 && studio->resource < studio->project.command_count)
            command_op_id(studio->project.commands[studio->resource], op, sizeof op, NULL, 0);
        tdf_load(studio, line, !strcmp(op, "tdf-font"), NULL);
    } else if (source) (void)studio_leave(studio, LEAVE_IMPORT, 0, full, NULL, false);
    else if (file && form_take_file(studio, full, false)) return;
    else if (studio->shelf_typing) field_take(studio->shelf_filter, sizeof studio->shelf_filter, data, count);
    else if (studio->length_focus) {
        if (!studio->length_typing) studio->length_text[0] = 0;
        studio->length_typing = true;
        field_take(studio->length_text, sizeof studio->length_text, data, count);
    } else if ((typing || !file) && form_paste(studio, studio->editing && studio->edit_form ? studio->edit_form : &studio->desk, data, count)) return;
    else if (!file) studio_status(studio, false, "Choose a value on the desk first, or press / to filter the shelf: a paste goes into it.");
    else {
        const char *slash = strrchr(full, '/');
        studio_status(studio, true, "%.100s was not used. Programs, designs (.json), models (.obj), pictures (.png, .jpg, .gif) and fonts (.tdf) open by themselves; for another file, choose a row that asks for one first.", slash + 1);
    }
}

/* Tab where something is typed, or the screen is used: that is ended or asked first, and true when the focus goes on from
 * there. What is typed is kept, as with Enter; what cannot be kept stays, with why at the bottom. */
static bool tab_goes_on(Studio *studio, const ArgandEvent *event)
{
    if (studio->help_open) return true;
    if (studio->naming) return naming_keep(studio);
    if (studio->pieces.naming) piece_naming_end(studio, true);
    else if (studio->editing) return form_commit(studio, true);
    else if (studio->length_focus) { timeline_keep(studio); studio->length_focus = false; }
    else if (studio->shelf_typing) {
        studio->shelf_typing = false;
        studio->bar_shelf = studio->bar_back = true;        /* what the filter found stays in view, to go on to */
    } else if (screen_has_keys(studio)) return !forward(studio, event, NULL);
    else return several_tab(studio, event);
    return true;
}

/* A row of the desk that Tab goes to stays where it is brought, whatever row is in focus. */
static bool studio_reveal(void *state, const ArgandFocusReveal *reveal, int32_t *section)
{
    Studio *studio = state;
    if (!argand_kit_hits_reveal(&studio->hits, reveal, section)) return false;
    if (!reveal->asking) form_loosen(&studio->desk);
    return true;
}

static ArgandResult studio_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (!screen_has_keys(studio) && argand_kit_key_pastes(event)) return ARGAND_RESULT_OK;      /* left to the host, which pastes */
    if (argand_kit_event_asks(event)) {
        reply->consume = studio->naming || studio->pieces.naming || (screen_has_keys(studio) ? forward(studio, event, NULL)
                         : studio->editing || studio->shelf_typing || studio->length_typing || several_writes(studio));
        return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    if (positioned && (event->kind == ARGAND_EVENT_POINTER_MOVE || event->kind == ARGAND_EVENT_POINTER_DOWN)) {
        if (!studio->pointer_in) {
            argand_kit_spring_set(&studio->light_x, at.x + 0.5, 0.09, studio->now);
            argand_kit_spring_set(&studio->light_y, at.y + 0.5, 0.09, studio->now);
        }
        studio->pointer_in = true;
        studio->pointer_x = at.x;
        studio->pointer_y = at.y;
        argand_kit_spring_to(&studio->light_x, at.x + 0.5, studio->now);
        argand_kit_spring_to(&studio->light_y, at.y + 0.5, studio->now);
        const double w = studio->size.columns ? (double)studio->size.columns : 1.0, h = studio->size.rows ? (double)studio->size.rows : 1.0;
        argand_kit_sky_turn(studio->sky, (at.x / w - 0.5) * 6.0, (at.y / h - 0.5) * -3.0, studio->now);
    }
    const bool on_canvas = positioned && at.x >= studio->view_x && at.x < studio->view_x + studio->view_cols &&
                           at.y >= studio->view_y && at.y < studio->view_y + studio->view_rows;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
    {
        /* The "/" that opens the filter is not typed into it. */
        if (argand_kit_key_tabs(event) && !argand_kit_keyboard().tab_off && event->data.key.state != ARGAND_KEY_RELEASE) {
            reply->consume = !tab_goes_on(studio, event);
            break;
        }
        const bool was_typing = studio->shelf_typing, was_naming = studio->naming, was_piece = studio->pieces.naming;
        if (event->data.key.state != ARGAND_KEY_RELEASE && !studio->editing && !studio->shelf_typing) several_follow(studio, true);
        const bool awaited = several_awaits_text(studio, event);
        studio->key_used = false;
        if (event->data.key.state != ARGAND_KEY_RELEASE) on_key(studio, event);
        /* The character arrives as text, and only for a key left unconsumed:
         * the screen being tried out may have used the key itself. */
        if (was_naming) { if (studio->naming && argand_kit_key_types(event)) reply->consume = false; }
        else if (was_piece) { if (studio->pieces.naming && argand_kit_key_types(event)) reply->consume = false; }
        else if (((screen_has_keys(studio) && !studio->key_used) || studio->editing || (studio->shelf_typing && was_typing)) && argand_kit_key_types(event)) reply->consume = false;
        else if (awaited && several_awaits_text(studio, event)) reply->consume = false;
        if (screen_has_keys(studio) && !studio->key_used && argand_kit_key_pastes(event)) reply->consume = false;
    }
        break;
    case ARGAND_EVENT_COPY: case ARGAND_EVENT_CUT: case ARGAND_EVENT_SELECT_ALL: {
        const ArgandEvent chord = copying_key(event);
        if (studio->naming) reply->consume = name_edit_key(&studio->name, &chord);
        else if (studio->pieces.naming) reply->consume = false;
        else reply->consume = screen_has_keys(studio) ? forward(studio, event, NULL)
                              : studio->editing ? form_key(studio, studio->edit_form ? studio->edit_form : &studio->desk, &chord)
                              : event->kind != ARGAND_EVENT_SELECT_ALL && copy_chosen(studio, &chord);
        break;
    }
    case ARGAND_EVENT_TEXT:
        if (studio->naming) name_edit_text(&studio->name, event->data.text.data, event->data.text.count);
        else if (studio->pieces.naming) piece_naming_text(studio, event->data.text.data, event->data.text.count);
        else if (screen_has_keys(studio)) forward(studio, event, NULL);
        else if (studio->shelf_typing) {
            field_take(studio->shelf_filter, sizeof studio->shelf_filter, event->data.text.data, event->data.text.count);
        } else if (several_text(studio, event->data.text.data, event->data.text.count)) break;
        else if (studio->editing) {
            form_text(studio, event->data.text.data, event->data.text.count);
        }
        break;
    case ARGAND_EVENT_PASTE:
        if (studio->naming) name_edit_text(&studio->name, event->data.text.data, event->data.text.count);
        else if (studio->pieces.naming) piece_naming_text(studio, event->data.text.data, event->data.text.count);
        else if (studio->interact) forward(studio, event, NULL);
        else paste(studio, event->data.text.data, event->data.text.count);
        break;
    case ARGAND_EVENT_POINTER_DOWN:
        if (!positioned || studio_press_again(studio, at)) break;
        reply->capture = ARGAND_CAPTURE_TAKE;
        if (studio->interact && on_canvas) {
            /* A press in the screen gives it the keys again. */
            if (studio->naming && !naming_keep(studio)) studio->naming = false;
            piece_naming_end(studio, true);
            studio->escape_taken = false;       /* it may have opened something: the next Escape is the screen's again */
            studio->editing = studio->shelf_typing = studio->length_focus = studio->length_typing = false;
            forward(studio, event, &at);
        }
        else on_down(studio, at, event->data.pointer.button, event->data.pointer.modifiers);
        break;
    case ARGAND_EVENT_POINTER_MOVE:
        if (!positioned) break;
        if (studio->interact && studio->drag == DRAG_NONE) { if (on_canvas) forward(studio, event, &at); }
        else on_move(studio, at);
        break;
    case ARGAND_EVENT_POINTER_UP:
        reply->capture = ARGAND_CAPTURE_RELEASE;
        /* A number ends where the button came up, whether or not the pointer was seen there before. */
        if (positioned && (studio->drag == DRAG_SLIDE || studio->drag == DRAG_LENGTH)) on_move(studio, at);
        if (studio->interact && studio->drag == DRAG_NONE) forward(studio, event, positioned ? &at : NULL);
        else on_up(studio, at);
        break;
    case ARGAND_EVENT_WHEEL: {
        if (!positioned) break;
        const ArgandKitHit *hit = argand_kit_hits_at(&studio->hits, at.x, at.y);
        const int dy = event->data.wheel.dy;
        if (studio->help_open) {
            studio->help_scroll += dy * 2;
            if (studio->help_scroll < 0) studio->help_scroll = 0;
            if (studio->help_scroll > studio->help_beyond) studio->help_scroll = studio->help_beyond;
            break;
        }
        if (hit && (hit->id == HIT_LOOK || hit->id == HIT_LOOK_AREA)) board_scroll(dy);
        else if (hit && several_wheel(studio, hit, dy)) break;
        else if (studio->interact && on_canvas) forward(studio, event, &at);
        else if (hit && hit->id == HIT_SHEET) { studio->code_scroll += dy * 3; area = AREA_CODE; }
        else if (hit && hit->id == form_hit()) form_wheel(studio, &studio->desk, (hit->data >> 8) & 0xffff, dy);
        else if (hit && hit->id == HIT_DESK) form_wheel(studio, &studio->desk, -1, dy);
        else if (hit && (hit->id == HIT_SHELF || hit->id == HIT_SHELF_AREA || hit->id == HIT_SHELF_GROUP || hit->id == HIT_SHELF_FILTER || hit->id == HIT_SHELF_PACK || hit->id == HIT_SHELF_ITEM ||
                        hit->id == HIT_SHELF_COMPONENT)) {
            studio->shelf_scroll += dy * 2;
            if (studio->shelf_scroll < 0) studio->shelf_scroll = 0;
        }
        else if (hit && (hit->id == HIT_LAYER || hit->id == HIT_LAYERS_AREA || hit->id == HIT_LAYERS_ALL)) studio->pieces.scroll += dy * 2;
        else if (hit && (hit->id == HIT_PLACED || hit->id == HIT_PLACED_AREA)) studio->pieces.tab_scroll += dy;
        else if (hit && (hit->id == timeline_hit_time() || hit->id == timeline_hit_key())) { set_playing(studio, false); seek(studio, studio->playhead + dy * 0.05); }
        else if (hit && hit->id == timeline_hit_lane()) studio->lane_scroll += dy;
        else if (hit && (hit->id == timeline_hit_loop() || hit->id == timeline_hit_length())) timeline_length(studio, studio->project.seconds - dy);
        else if (hit && (hit->id == HIT_STAGE || hit->id == HIT_HANDLE)) {
            /* The wheel pans: down the rows, or across with Shift (or a sideways wheel). */
            const bool across = (event->data.wheel.modifiers & ARGAND_MOD_SHIFT) != 0;
            if (event->data.wheel.dx) pan(studio, event->data.wheel.dx * 4, 0);
            if (dy) pan(studio, across ? dy * 6 : 0, across ? 0 : dy * 3);
        }
        break;
    }
    case ARGAND_EVENT_POINTER_CANCEL: case ARGAND_EVENT_HOST_CANCEL:
        /* A drag of a number that the host cut short ends where it stands. */
        if (studio->drag == DRAG_SCRUB || studio->drag == DRAG_SLIDE || studio->drag == DRAG_LENGTH || studio->drag == DRAG_KEY) studio->drag = DRAG_NONE;
        edits_release(studio);
        break;
    default: break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult studio_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 160,
                                  constraints.rows.bounded ? constraints.rows.max : 48};
    return ARGAND_RESULT_OK;
}

static ArgandResult studio_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps studio_ops = {.measure = studio_measure, .layout = studio_layout, .paint = studio_paint, .event = studio_event};

bool studio_mount(Studio *studio, ArgandNodeId parent)
{
    studio->selected = studio->hover = studio->part = studio->resource = -1;
    studio->key_lane = studio->key_index = -1;
    studio->playing = true;
    studio->language = LANG_C;
    for (int k = 0; k < 4; ++k) argand_kit_spring_set(&studio->sel[k], 0.0, 0.06, 0);
    argand_kit_spring_set(&studio->sheet, 0.0, 0.10, 0);
    /* Argand Stage is the base of a modal stack; the options sheet and the pickers go on top. */
    ArgandNodeId base;
    if (!several_new(studio) || !layers_mount(studio, parent, &base)) return false;
    return argand_tree_mount(studio->tree, base, &studio_ops, studio, (ArgandMountOptions){true, true, true}, &studio->node) == ARGAND_RESULT_OK &&
           argand_tree_set_focus_reveal(studio->tree, studio->node, studio_reveal, studio) == ARGAND_RESULT_OK;
}

void studio_frame(Studio *studio, ArgandTimeUs now, ArgandCellSize size)
{
    studio->now = now;
    studio->size = size;
    if (studio->save_lit && now - studio->saved_at > 1500000) studio->save_lit = false;
    if (studio->opened_lit && now - studio->opened_at > 2500000) studio->opened_lit = false;
    argand_kit_story_set(studio->project.story, now);  /* the open screen's, however it changed: a key, undo, another screen */
    argand_kit_story_tick(now);
    argand_kit_sky_update(studio->sky, now);
    stage_update(studio, now);
    several_frame(studio);
    /* The examples of a row come when the pointer has rested on it, and go with the shelf. */
    if (studio->look_kind != BOARD_NOTHING && !(studio->bar_shelf || studio->shelf_typing)) studio_look_close(studio);
    if (studio->look_kind != BOARD_NOTHING && now - studio->look_since >= 220000) {
        studio->look_open = true;
        board_show(studio->look_kind, studio->look_index, &studio->project, now);
    }
    if (!studio->look_open && !studio->want_packs && !studio->want_samples && !studio->packs_node.tree && !studio->samples_node.tree) board_close();
    layers_frame(studio);
    /* The screen being used has Tab first, and what it has no field for goes on to Argand Stage. */
    (void)argand_tree_set_tab(studio->tree, studio->node, screen_has_keys(studio) ? ARGAND_TAB_INNER : ARGAND_TAB_AUTOMATIC);
    studio_states_trace(studio);
    if (!argand_tree_focus(studio->tree).tree) (void)argand_tree_set_focus(studio->tree, studio->node);
    (void)argand_tree_invalidate(studio->tree, studio->node, ARGAND_INVALIDATE_PAINT);
    if (studio->options_node.tree) (void)argand_tree_invalidate(studio->tree, studio->options_node, ARGAND_INVALIDATE_PAINT);
    if (studio->picker_node.tree) (void)argand_tree_invalidate(studio->tree, studio->picker_node, ARGAND_INVALIDATE_PAINT);
    if (studio->samples_node.tree) (void)argand_tree_invalidate(studio->tree, studio->samples_node, ARGAND_INVALIDATE_PAINT);
    if (studio->library_node.tree) (void)argand_tree_invalidate(studio->tree, studio->library_node, ARGAND_INVALIDATE_PAINT);
    if (studio->save_node.tree) (void)argand_tree_invalidate(studio->tree, studio->save_node, ARGAND_INVALIDATE_PAINT);
}
