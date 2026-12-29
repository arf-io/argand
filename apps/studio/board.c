/* The example board: a thing that can be put on a screen, running, and round it the same thing in other looks.
 *
 * Everything Argand Stage places is one piece: an element with its fields, the parts it brings and what it does. So one
 * board shows them all: a component of the shelf, a component of a pack, a sky, weather, a stage. The other looks are
 * found, not listed by hand: each choice the SDK's own description of the element has, in other colours, the shelf's and
 * the packs' other components of the same kind, and some mixed by lot. One the scene refuses, one that draws nothing and
 * one that looks like another shown already are left out, so every tile is a real choice. Each tile is a scene of its own,
 * and a press on it places exactly what it shows. */
#include "studio.h"

#include <argand/page_palette.h>
#include <argand/scene_feed.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The id a made piece has on the board, replaced by its own when it is placed. */
static const char BOARD_ID[] = "boardpiece";
static int least(int a, int b) { return a < b ? a : b; }
static int most(int a, int b) { return a > b ? a : b; }

enum { TILES = 48, TRIED = 160, MODS = 220, SETTLED_US = 2600000, TILE_STEP_US = ARGAND_FRAME_US };

typedef struct Tile {
    char label[80];
    int pack;                   /* a component of a pack, expanded when its turn comes; -1: made already */
    int starter;                /* the shelf's starter it was made from, as it is; -1: none, or changed */
    Made made;
    char *saved;                /* a whole screen of many pieces, as a project's file, in place of a made piece */
    ArgandScene *scene;
    ExampleFeed *feed;
    struct ArgandSceneFeeds *live;
    const ArgandFrame *frame;
    int w, h;                   /* the size its scene is drawn at */
    ArgandTimeUs from, stepped, changed;
    bool moved, failed;
} Tile;

static struct {
    BoardKind kind;
    int index, story, focus, scroll, columns, rows_shown;
    uint32_t seed;
    char title[96], about[400], background[12];
    Tile base, tile[TILES];
    int count;
    Tile *waiting;              /* what is still to be tried, in order */
    int waiting_count, waiting_at;
    Followed followed;
    uint64_t look[TILES + 1];
    int looks, tw, th;
    bool composite;             /* made of several elements: it keeps its size */
} board = {.kind = BOARD_NOTHING, .focus = -1};

/* ---- a piece that can be made anywhere ------------------------------- */

void made_free(Made *made)
{
    free(made->fields); free(made->parts); free(made->data);
    memset(made, 0, sizeof *made);
}

static bool made_copy(Made *to, const Made *from)
{
    *to = *from;
    to->fields = sj_dup(from->fields ? from->fields : "{}");
    to->parts = from->parts ? sj_dup(from->parts) : NULL;
    to->data = from->data ? sj_dup(from->data) : NULL;
    return to->fields && (!from->parts || to->parts) && (!from->data || to->data);
}

/* text with every `what` replaced by `with`. */
static char *replaced(const char *text, const char *what, const char *with)
{
    if (!text) return NULL;
    SjBuffer out = {0};
    const size_t n = strlen(what);
    for (const char *p = text;;) {
        const char *at = strstr(p, what);
        if (!at) { sj_puts(&out, p); break; }
        sj_put(&out, p, (size_t)(at - p));
        sj_puts(&out, with);
        p = at + n;
    }
    return sj_take(&out);
}

bool made_fill(const Made *made, Piece *piece)
{
    if (made->id[0]) snprintf(piece->id, sizeof piece->id, "%s", made->id);
    char *fields = replaced(made->fields, BOARD_ID, piece->id), *parts = replaced(made->parts, BOARD_ID, piece->id), *data = replaced(made->data, BOARD_ID, piece->id);
    const bool ok = fields && piece_set_fields(piece, fields) && (!parts || piece_set_parts(piece, parts));
    if (ok && data) { free(piece->data); piece->data = data; data = NULL; }
    free(fields); free(parts); free(data);
    /* How it comes in: its place or its size on a track, from where it starts to where it stays. */
    if (ok && made->motion != MOVE_NONE) {
        const bool across = made->motion == MOVE_UNROLL || made->motion == MOVE_SLIDE, size = made->motion == MOVE_UNROLL || made->motion == MOVE_OPEN;
        const int stays = size ? (across ? piece->w : piece->h) : across ? piece->x : piece->y;
        const int starts = size ? 1 : stays + (across ? (piece->w + 1) / 2 : piece->h);
        char motion[320];
        snprintf(motion, sizeof motion, "{\"%s\":{\"track\":{\"keys\":[{\"atUs\":0,\"value\":%d,\"easing\":\"ease-out\"},{\"atUs\":900000,\"value\":%d}]}}}",
                 size ? (across ? "width" : "height") : across ? "x" : "y", starts, stays);
        (void)piece_set_motion(piece, motion);
    }
    return ok;
}

static bool made_of_starter(const Starter *starter, int story, Made *out)
{
    memset(out, 0, sizeof *out);
    snprintf(out->op, sizeof out->op, "%s", starter->op);
    out->w = starter->w;
    out->h = starter->h;
    out->under = !strcmp(starter->group, "ATMOSPHERE");
    out->fields = starter_resolve(starter->fields ? starter->fields : "{}", story, BOARD_ID);
    out->parts = starter->commands ? starter_resolve(starter->commands, story, BOARD_ID) : NULL;
    return out->fields != NULL;
}

/* A screen of the Gallery is one piece as well, with its own ids, which its feed writes to. */
static bool made_of_example(int index, Made *out, int *story, char *background, size_t size, char *why, size_t capacity)
{
    memset(out, 0, sizeof *out);
    static Project project;
    const bool ok = example_project(index, &project, why, capacity) && project.count == 1;
    if (ok) {
        Piece *piece = &project.pieces[0];
        snprintf(out->op, sizeof out->op, "%s", piece->op);
        snprintf(out->id, sizeof out->id, "%s", piece->id);
        snprintf(out->feed, sizeof out->feed, "%s", project.feed);
        snprintf(background, size, "%s", project.background);
        *story = project.story;
        out->w = project.columns;
        out->h = project.rows;
        out->fields = piece->fields; piece->fields = NULL;
        out->parts = piece->part_count ? piece_parts_json(piece) : NULL;
        out->data = piece->data; piece->data = NULL;
    }
    project_clear(&project);
    return ok && out->fields;
}

static bool made_of_pack(const PackItem *item, int story, Made *out, char *why, size_t capacity)
{
    memset(out, 0, sizeof *out);
    char *expanded = pack_expand(item, BOARD_ID, pack_palette(story), NULL, why, capacity);
    if (!expanded) return false;
    Piece piece = {0};
    const bool ok = pack_fill_piece(&piece, expanded) && pack_root_op(expanded, BOARD_ID, out->op, sizeof out->op);
    free(expanded);
    if (ok) {
        out->w = item->w;
        out->h = item->h;
        out->fields = piece.fields; piece.fields = NULL;
        out->parts = piece.part_count ? piece_parts_json(&piece) : NULL;
        out->data = piece.data; piece.data = NULL;
    }
    for (int k = 0; k < piece.part_count; ++k) free(piece.parts[k]);
    free(piece.parts); free(piece.fields); free(piece.data); free(piece.motion);
    return ok;
}

/* ---- other looks ----------------------------------------------------- */

/* One change: an option of the element, or (part) of an element inside it, whose path begins with its number. */
typedef struct Mod { char path[96], value[64], words[72]; bool part; } Mod;

static uint32_t lot(uint32_t *state)
{
    uint32_t z = *state += 0x9e3779b9u;
    z = (z ^ z >> 16) * 0x85ebca6bu;
    z = (z ^ z >> 13) * 0xc2b2ae35u;
    return z ^ z >> 16;
}

/* "backgroundStyle" and "half-block" as a person reads them. */
static void words_for(const char *name, char *out, size_t capacity)
{
    size_t n = 0;
    for (const char *p = name; *p && n + 2 < capacity; ++p) {
        if (*p >= 'A' && *p <= 'Z') { if (n) out[n++] = ' '; out[n++] = (char)(*p | 32); }
        else out[n++] = *p == '-' || *p == '_' ? ' ' : *p;
    }
    out[n] = 0;
}

/* Options that change what is seen the most, tried before the rest. */

/* The kind of cells a picture is drawn with: "sampling", or the "mode" of its "sample". */
static bool is_drawing(const char *at, const char *name)
{
    const size_t n = strlen(at);
    return !strcmp(name, "sampling") || (!strcmp(name, "mode") && n >= 6 && !strcmp(at + n - 6, "sample"));
}

static bool telling(const char *name)
{
    static const char *const words[] = {"sampling", "glyph", "style", "kind", "face", "effect", "shape", "pattern", "curve", "marker", "preset", "mode", "order", "layout"};
    for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i) if (strstr(name, words[i]) || (strlen(name) > 4 && strstr(name + 1, "Style"))) return true;
    return false;
}

/* Every choice and switch of an element, as one change each: of its own fields, and of the objects it has. */
static void mods_of(const Field *fields, int count, const char *at, const char *json, int depth, bool first, bool part, int limit, Mod *mods, int *n)
{
    static const char *const not_looks[] = {"enabled", "focusable", "hitTestable", "role", "traversal", "paintHook", "state", "submit", "event", "wrap", "phase", "overflow",
                                            "growColumns", "growRows", "item", "selectable", "multiple", "space", "gamut"};
    for (int i = 0; i < count && *n < limit; ++i) {
        const Field *f = &fields[i];
        bool skip = f->list;
        for (size_t k = 0; k < sizeof not_looks / sizeof not_looks[0]; ++k) skip = skip || !strcmp(f->name, not_looks[k]);
        if (skip || (f->kind != FIELD_OBJECT && telling(f->name) != first)) continue;
        char path[96], words[48];
        if (snprintf(path, sizeof path, "%s%s%s", at, *at ? "." : "", f->name) >= (int)sizeof path) continue;
        words_for(f->name, words, sizeof words);
        char *now = sj_get(json, path);
        bool reading = false;   /* which way text is read is no look */
        for (int k = 0; k < f->choice_count; ++k) reading = reading || !strcmp(f->choices[k], "rtl");
        if (reading) { free(now); continue; }
        if (f->kind == FIELD_CHOICE && !f->flags) {
            int taken = 0;
            for (int k = 0; k < f->choice_count && taken < (part ? 4 : 13) && *n < limit; ++k) {
                Mod *m = &mods[*n];
                if (snprintf(m->value, sizeof m->value, "\"%s\"", f->choices[k]) >= (int)sizeof m->value) continue;
                if (now ? !strcmp(now, m->value) : !strcmp(f->fallback, m->value)) continue;
                char choice[48];
                words_for(f->choices[k], choice, sizeof choice);
                snprintf(m->path, sizeof m->path, "%s", path);
                snprintf(m->words, sizeof m->words, "%s %s", is_drawing(at, f->name) ? "drawn in" : words, choice);
                m->part = part;
                ++taken;
                ++*n;
            }
        } else if (f->kind == FIELD_BOOLEAN) {
            const bool on = now ? !strcmp(now, "true") : !strcmp(f->fallback, "true");
            Mod *m = &mods[(*n)++];
            snprintf(m->path, sizeof m->path, "%s", path);
            snprintf(m->value, sizeof m->value, "%s", on ? "false" : "true");
            snprintf(m->words, sizeof m->words, "%s%s", on ? "not " : "", words);
            m->part = part;
        } else if (f->kind == FIELD_OBJECT && depth < 2 && (now || !depth))
            mods_of(f->fields, f->field_count, path, json, depth + 1, first, part, limit, mods, n);
        free(now);
    }
}

static const char *hue_word(ArgandRgba c)
{
    const int high = c.red > c.green ? (c.red > c.blue ? c.red : c.blue) : c.green > c.blue ? c.green : c.blue;
    const int low = c.red < c.green ? (c.red < c.blue ? c.red : c.blue) : c.green < c.blue ? c.green : c.blue;
    if (high - low < 24) return high > 170 ? "white" : high > 80 ? "grey" : "black";
    const double d = high - low, hue = 60.0 * (high == c.red ? fmod((c.green - c.blue) / d + 6.0, 6.0) : high == c.green ? (c.blue - c.red) / d + 2.0 : (c.red - c.green) / d + 4.0);
    return hue < 14 ? "red" : hue < 42 ? "orange" : hue < 68 ? "yellow" : hue < 160 ? "green" : hue < 200 ? "cyan" : hue < 255 ? "blue" : hue < 290 ? "violet" : hue < 345 ? "pink" : "red";
}

static bool recolor(Tile *tile, const ArgandPagePalette *from, const ArgandPagePalette *to)
{
    char **texts[] = {&tile->made.fields, &tile->made.parts, &tile->made.data, &tile->saved};
    const int count = (int)(sizeof texts / sizeof texts[0]);
    for (int i = 0; i < count; ++i) {
        if (!*texts[i]) continue;
        const ArgandByteView view = {*texts[i], strlen(*texts[i])};
        size_t need = 0;
        (void)argand_page_palette_recolor(from, to, view, NULL, 0, &need);
        char *out = malloc(need + 1);
        if (!out || argand_page_palette_recolor(from, to, view, out, need + 1, &need) != ARGAND_RESULT_OK) { free(out); return false; }
        free(*texts[i]);
        *texts[i] = out;
    }
    return true;
}

/* The word for the colour a person sees first on it: the first of the accents its text names. */
static const char *seen_first(const Made *base, const ArgandPagePalette *from, const ArgandPagePalette *to)
{
    const char *texts[] = {base->fields, base->parts}, *best = NULL;
    const char *word = "other colours";
    for (int i = 0; i < 2 && !best; ++i)
        for (int k = ARGAND_PAGE_A; texts[i] && k <= ARGAND_PAGE_E; ++k) {
            char hex[8];
            snprintf(hex, sizeof hex, "#%02x%02x%02x", from->roles[k].red, from->roles[k].green, from->roles[k].blue);
            const char *at = strstr(texts[i], hex);
            if (at && (!best || at < best)) { best = at; word = hue_word(to->roles[k]); }
        }
    return word;
}

static bool modify(Made *made, const Mod *mod)
{
    char **of = mod->part ? &made->parts : &made->fields;
    char *next = *of ? sj_set(*of, mod->path, mod->value) : NULL;
    if (!next) return false;
    free(*of);
    *of = next;
    return true;
}

typedef struct Pile { Tile *item; int count, room; } Pile;

static Tile *pile_add(Pile *pile, const Made *from, const char *format, const char *a, const char *b)
{
    char label[sizeof ((Tile *)0)->label];
    snprintf(label, sizeof label, format, a, b);
    for (int k = 0; k < pile->count; ++k) if (!strcmp(pile->item[k].label, label)) return NULL;
    if (pile->count == pile->room) {
        const int room = pile->room ? pile->room * 2 : 32;
        Tile *grown = realloc(pile->item, (size_t)room * sizeof *grown);
        if (!grown) return NULL;
        pile->item = grown;
        pile->room = room;
    }
    Tile *tile = &pile->item[pile->count];
    memset(tile, 0, sizeof *tile);
    tile->pack = tile->starter = -1;
    memcpy(tile->label, label, sizeof label);
    if (from && from->fields && !made_copy(&tile->made, from)) { made_free(&tile->made); return NULL; }
    if (from && board.base.saved && !(tile->saved = sj_dup(board.base.saved))) return NULL;
    ++pile->count;
    return tile;
}

static void tile_stop(Tile *tile)
{
    example_feed_close(tile->feed);
    argand_scene_feeds_destroy(tile->live);
    tile->live = NULL;
    if (tile->scene) argand_scene_destroy(tile->scene);
    tile->feed = NULL;
    tile->scene = NULL;
    tile->frame = NULL;
}

static void tile_free(Tile *tile)
{
    tile_stop(tile);
    made_free(&tile->made);
    free(tile->saved);
    memset(tile, 0, sizeof *tile);
}

/* Whether what it draws is a picture, which fills what it is given. */
static bool fills(const char *op)
{
    static const char *const ops[] = {"backdrop", "layer-view", "particle-view", "particle-effect", "shade", "simulation-view", "model-view", "graph-scene", "plot",
                                      "panel", "glass-panel", "mix-frame", "rule", "graph", "panel-mesh", "color-reduction"};
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; ++i) if (!strcmp(ops[i], op)) return true;
    return false;
}

/* The kinds of elements inside it, as bits; none where it is one element. */
static uint64_t shape_of(const Made *made)
{
    uint64_t bits = 0;
    for (int k = 0; made->parts; ++k) {
        char at[16], kind[32];
        snprintf(at, sizeof at, "%d", k);
        char *part = sj_get(made->parts, at), *parent = part ? sj_get(part, "parent") : NULL;
        if (part && parent) {
            command_op_id(part, kind, sizeof kind, NULL, 0);
            uint32_t n = 2166136261u;
            for (const char *p = kind; *p; ++p) n = (n ^ (unsigned char)*p) * 16777619u;
            bits |= UINT64_C(1) << ((n ^ n >> 16) & 63);
        }
        free(parent);
        if (!part) break;
        free(part);
    }
    return bits;
}

typedef struct Shape { char op[32]; uint64_t bits; bool known; } Shape;

/* What a component of a pack is made of: looked at once. */
static const Shape *pack_shape(int index)
{
    static Shape *shapes;
    static int count;
    static const Shape none = {"", 0, true};
    if (count != pack_item_count()) {
        free(shapes);
        count = pack_item_count();
        shapes = calloc((size_t)(count > 0 ? count : 1), sizeof *shapes);
        if (!shapes) count = 0;
    }
    if (index < 0 || index >= count) return &none;
    Shape *shape = &shapes[index];
    if (!shape->known) {
        Made made;
        char why[160];
        shape->known = true;
        if (made_of_pack(pack_item(index), 0, &made, why, sizeof why)) { snprintf(shape->op, sizeof shape->op, "%s", made.op); shape->bits = shape_of(&made); }
        made_free(&made);
    }
    return shape;
}

/* The same words as the thing itself, where both show some: then only the look differs. */
static void speak_alike(Made *made, const Made *base)
{
    char *words = sj_get(base->fields, "text"), *own = sj_get(made->fields, "text");
    if (words && own && words[0] == '"' && own[0] == '"') {
        char *next = sj_set(made->fields, "text", words);
        if (next) { free(made->fields); made->fields = next; }
        /* As they break over lines in the thing itself, they do here. */
        char *wrap = sj_get(base->fields, "wrap"), *same = wrap && !strcmp(made->op, base->op) ? sj_set(made->fields, "wrap", wrap) : NULL;
        if (same) { free(made->fields); made->fields = same; }
        free(wrap);
        if (made->w < base->w) made->w = base->w;
        if (made->h < base->h) made->h = base->h;
    }
    free(words);
    free(own);
}

/* What is to be tried: the looks of each sort in turn, so that the first tiles are of every sort. */
static void find_looks(void)
{
    enum { CHOICES, COLORS, SAME, MIXED, MOVES, SORTS };
    Pile piles[SORTS] = {{0}};
    const Made *base = &board.base.made;
    const Op *op = strcmp(base->op, "box") ? vocab_op(base->op) : NULL;
    static Mod mods[MODS];
    int mod_count = 0;
    const bool group = board.kind == BOARD_GROUP, example = board.kind == BOARD_EXAMPLE || board.kind == BOARD_SAMPLE;
    if (op && !group && !example) mods_of(op->fields, op->field_count, "", base->fields, 0, true, false, MODS / 2, mods, &mod_count);
    /* Then the elements inside it, where the thing is made of several: what tells the most first. */
    for (int k = 0; base->parts && !group && !example && mod_count < MODS * 3 / 4; ++k) {
        char at[16], kind[32];
        snprintf(at, sizeof at, "%d", k);
        char *part = sj_get(base->parts, at), *parent = part ? sj_get(part, "parent") : NULL;
        if (!part) break;
        command_op_id(part, kind, sizeof kind, NULL, 0);
        const Op *inner = parent && strcmp(kind, "box") ? vocab_op(kind) : NULL;       /* how a box lays its children out is no look */
        if (inner) mods_of(inner->fields, inner->field_count, at, base->parts, 0, true, true, MODS * 3 / 4, mods, &mod_count);
        free(part); free(parent);
    }
    if (op && !group && !example) mods_of(op->fields, op->field_count, "", base->fields, 0, false, false, MODS, mods, &mod_count);
    uint32_t state = board.seed * 7919u + 17u;
    /* Everything a whole screen shows as a picture, drawn another way. */
    static const ArgandGlyphStyle styles[] = {ARGAND_GLYPHS_GLOW, ARGAND_GLYPHS_BRAILLE, ARGAND_GLYPHS_SHADES, ARGAND_GLYPHS_CELL, ARGAND_GLYPHS_WEDGE, ARGAND_GLYPHS_HALF_BLOCK,
                                              ARGAND_GLYPHS_SEXTANT, ARGAND_GLYPHS_SHAPES, ARGAND_GLYPHS_OCTANT, ARGAND_GLYPHS_QUADRANT, ARGAND_GLYPHS_FINEST, ARGAND_GLYPHS_SHAPES_SEXTANTS};
    for (size_t k = 0; example && k < sizeof styles / sizeof styles[0]; ++k) {
        const char *name = argand_glyph_style_name(styles[k]);
        Tile *tile = pile_add(&piles[CHOICES], base, "drawn with %s", name, "");
        if (tile) snprintf(tile->made.glyphs, sizeof tile->made.glyphs, "%s", name);
    }
    /* One choice of each field before the second of any. */
    static bool used[MODS];
    memset(used, 0, sizeof used);
    for (int left = mod_count; left > 0;) {
        char last[96] = "";
        for (int i = 0; i < mod_count; ++i) {
            if (used[i] || !strcmp(last, mods[i].path)) continue;
            snprintf(last, sizeof last, "%s", mods[i].path);
            used[i] = true;
            --left;
            Tile *tile = pile_add(&piles[CHOICES], base, "%s", mods[i].words, "");
            if (tile && !modify(&tile->made, &mods[i])) { made_free(&tile->made); --piles[CHOICES].count; }
        }
    }
    /* In the accents of the same palette the other way round, its words in an accent, and in the accents of the others. */
    ArgandPagePalette from;
    if (!group && argand_page_palette_get((size_t)board.story, &from) == ARGAND_RESULT_OK) {
        static const int accents[5] = {ARGAND_PAGE_A, ARGAND_PAGE_B, ARGAND_PAGE_C, ARGAND_PAGE_D, ARGAND_PAGE_E};
        for (int turn = 1; turn < 5 && !example; ++turn) {
            ArgandPagePalette to = from;
            for (int k = 0; k < 5; ++k) to.roles[accents[k]] = from.roles[accents[(k + turn) % 5]];
            Tile *tile = pile_add(&piles[COLORS], base, "%s", seen_first(base, &from, &to), "");
            if (tile) (void)recolor(tile, &from, &to);
            to = from;
            to.roles[ARGAND_PAGE_TEXT] = to.roles[ARGAND_PAGE_BRIGHT] = to.roles[ARGAND_PAGE_DIM] = to.roles[ARGAND_PAGE_LINE] = from.roles[accents[turn - 1]];
            tile = pile_add(&piles[COLORS], base, "words in %s", hue_word(from.roles[accents[turn - 1]]), "");
            if (tile) (void)recolor(tile, &from, &to);
        }
        const int dark = from.roles[ARGAND_PAGE_INK].red + from.roles[ARGAND_PAGE_INK].green + from.roles[ARGAND_PAGE_INK].blue < 384;
        for (size_t k = 0; k < argand_page_palette_count(); ++k) {
            ArgandPagePalette other, to = from;
            if ((int)k == board.story || argand_page_palette_get(k, &other) != ARGAND_RESULT_OK) continue;
            if (!example && (other.roles[ARGAND_PAGE_INK].red + other.roles[ARGAND_PAGE_INK].green + other.roles[ARGAND_PAGE_INK].blue < 384) != dark) continue;
            for (int i = 0; i < 5; ++i) to.roles[accents[i]] = other.roles[accents[i]];
            Tile *tile = pile_add(&piles[COLORS], base, "%s", other.title, "");
            /* A whole screen is shown in it, ground, live data and all. */
            if (tile && example) snprintf(tile->made.colors, sizeof tile->made.colors, "%s", other.name);
            else if (tile) (void)recolor(tile, &from, &to);
        }
        ArgandNamedPalette named;
        for (size_t k = 0; example && argand_shipped_palette_get((k * 7 + board.seed * 5) % argand_shipped_palette_count(), &named) == ARGAND_RESULT_OK && k < argand_shipped_palette_count(); ++k) {
            char id[sizeof base->colors], title[64];
            size_t page;
            if (named.id.count >= sizeof id) continue;
            snprintf(id, sizeof id, "%.*s", (int)named.id.count, named.id.data);
            if (argand_page_palette_find(id, &page) == ARGAND_RESULT_OK) continue;
            const char *rest = memchr(named.name.data, '/', named.name.count);
            snprintf(title, sizeof title, "%.*s", (int)(rest ? (size_t)(rest - named.name.data) : named.name.count), named.name.data);
            Tile *tile = pile_add(&piles[COLORS], base, "%s", title, "");
            if (tile) snprintf(tile->made.colors, sizeof tile->made.colors, "%s", id);
        }
    }
    /* The other components that are this one in another look: the shelf's, then the packs', of the same pack first. One made
     * of several elements is the same as another of its pack made of the same kinds. A component of the shelf has its looks
     * for these, as they are, in the list's order, and the person's own made from them after them. */
    const uint64_t shape = shape_of(base);
    board.composite = shape != 0;
    const bool component = board.kind == BOARD_COMPONENT;
    if (component) {
        enum { LOOKS_MOST = TRIED };
        static CatalogLook looks[LOOKS_MOST];
        const int n = catalog_looks(board.index, looks, LOOKS_MOST);
        for (int k = 1; k < n && k < LOOKS_MOST; ++k) {
            Made made = {0};
            if (looks[k].starter >= 0 && !made_of_starter(starter_at(looks[k].starter), board.story, &made)) continue;
            Tile *tile = pile_add(&piles[SAME], looks[k].starter >= 0 ? &made : NULL, looks[k].own ? "%s, of your own" : "%s", looks[k].name, "");
            made_free(&made);
            if (!tile) continue;
            tile->pack = looks[k].starter >= 0 ? -1 : looks[k].pack;
            tile->starter = looks[k].starter;
        }
    }
    for (int i = 0; i < starter_count() && !group && !example && !component; ++i) {
        const Starter *starter = starter_at(i);
        if (strcmp(starter->op, base->op) || (board.kind == BOARD_STARTER && i == board.index)) continue;
        Made made;
        if (!made_of_starter(starter, board.story, &made)) continue;
        if (shape_of(&made) == shape) { speak_alike(&made, base); (void)pile_add(&piles[SAME], &made, "%s", starter->label, ""); }
        made_free(&made);
    }
    const PackItem *of = board.kind == BOARD_PACK || group ? pack_item(board.index) : NULL;
    for (int pass = 0; pass < 2 && !example && !component; ++pass)
        for (int i = 0; i < pack_item_count(); ++i) {
            const PackItem *item = pack_item(i);
            const bool near = of && !strcmp(item->pack, of->pack);
            if ((of && i == board.index) || near != !pass || (!near && (group || shape))) continue;
            if (!group && (strcmp(pack_shape(i)->op, base->op) || pack_shape(i)->bits != shape)) continue;
            Tile *tile = pile_add(&piles[SAME], NULL, "%s", item->title, "");
            if (tile) tile->pack = i;
        }
    /* And the ways it can come in. */
    static const struct { int motion; const char *says; } moves[] = {{MOVE_UNROLL, "unrolls"}, {MOVE_SLIDE, "slides in"}, {MOVE_RISE, "rises"}, {MOVE_OPEN, "opens"}};
    for (size_t k = 0; k < sizeof moves / sizeof moves[0] && !group && !example && !fills(base->op); ++k) {
        if ((moves[k].motion == MOVE_UNROLL && base->w < 4) || (moves[k].motion >= MOVE_RISE && base->h < 3)) continue;
        Tile *tile = pile_add(&piles[MOVES], base, "%s", moves[k].says, "");
        if (tile) tile->made.motion = moves[k].motion;
    }
    /* Two or three changes at once, drawn by lot. */
    for (int k = 0; k < 24 && mod_count > 2 && !group; ++k) {
        const Mod *one = &mods[lot(&state) % (unsigned)mod_count], *two = &mods[lot(&state) % (unsigned)mod_count];
        if (!strcmp(one->path, two->path)) continue;
        Tile *tile = pile_add(&piles[MIXED], base, "%s, %s", one->words, two->words);
        if (!tile) break;
        (void)modify(&tile->made, one);
        (void)modify(&tile->made, two);
        if (piles[COLORS].count) {
            ArgandPagePalette to;
            size_t k2 = lot(&state) % argand_page_palette_count();
            if (argand_page_palette_get(k2, &to) == ARGAND_RESULT_OK) {
                ArgandPagePalette mixed = from;
                for (int r = ARGAND_PAGE_A; r <= ARGAND_PAGE_E; ++r) mixed.roles[r] = to.roles[r];
                (void)recolor(tile, &from, &mixed);
            }
        }
    }
    static const int round[] = {CHOICES, SAME, COLORS, MOVES, CHOICES, SAME, MIXED, COLORS};
    int at[SORTS] = {0}, total = 0;
    for (int k = 0; k < SORTS; ++k) total += piles[k].count;
    board.waiting = total ? calloc((size_t)(total < TRIED ? total : TRIED), sizeof *board.waiting) : NULL;
    board.waiting_count = board.waiting_at = 0;
    for (; component && board.waiting && at[SAME] < piles[SAME].count && board.waiting_count < TRIED; ++at[SAME])
        board.waiting[board.waiting_count++] = piles[SAME].item[at[SAME]];
    for (size_t r = board.seed % 3; board.waiting && board.waiting_count < TRIED && board.waiting_count < total; ++r) {
        /* Its turn, or where that sort has no more, the next that has. */
        int sort = example ? (r % 2 ? COLORS : CHOICES) : round[r % (sizeof round / sizeof round[0])];
        for (int k = 0; k < SORTS && at[sort] >= piles[sort].count; ++k) sort = (sort + 1) % SORTS;
        board.waiting[board.waiting_count++] = piles[sort].item[at[sort]++];
    }
    for (int k = 0; k < SORTS; ++k) {
        for (; at[k] < piles[k].count; ++at[k]) tile_free(&piles[k].item[at[k]]);
        free(piles[k].item);
    }
}

/* ---- scenes ---------------------------------------------------------- */

/* Whether it changes or shows what lies beneath it: alone on a plain ground there would be little of it to see. */
static bool over_others(const Made *made)
{
    static const char *const ops[] = {"mix-text", "mix-frame", "shade", "color-reduction"};
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; ++i) if (!strcmp(ops[i], made->op)) return true;
    return !strcmp(made->op, "panel") && made->fields && strstr(made->fields, "\"material\"");
}

static const Starter *beneath(const Made *made)
{
    const char *want = strcmp(made->op, "color-reduction") ? "Plasma sky" : "Colour field";
    for (int i = 0; i < starter_count(); ++i) if (!strcmp(starter_at(i)->label, want)) return starter_at(i);
    return NULL;
}

static bool tile_start(Tile *tile, int w, int h, ArgandTimeUs now)
{
    tile_stop(tile);
    tile->w = w;
    tile->h = h;
    static Project project;
    if (tile->saved) {
        char why[200];
        if (!project_load(&project, tile->saved, why, sizeof why)) { tile->failed = true; return false; }
        tile->w = project.columns;
        tile->h = project.rows;
    } else project_init(&project, "board", w, h, board.story);
    Piece *piece = NULL;
    if (!tile->saved) {
        snprintf(project.background, sizeof project.background, "%s", board.background);
        snprintf(project.feed, sizeof project.feed, "%s", tile->made.feed);
        Made sky;
        if (over_others(&tile->made) && beneath(&tile->made) && made_of_starter(beneath(&tile->made), board.story, &sky)) {
            Piece *under = project_add(&project, sky.op, "{}", 0, 0, w, h);
            if (under) { snprintf(under->id, sizeof under->id, "beneath"); (void)made_fill(&sky, under); }
            made_free(&sky);
        }
        piece = project_add(&project, tile->made.op, "{}", 0, 0, w, h);
    }
    snprintf(project.glyphs, sizeof project.glyphs, "%s", tile->made.glyphs);
    snprintf(project.colors, sizeof project.colors, "%s", tile->made.colors);
    char *steps = tile->saved || (piece && made_fill(&tile->made, piece)) ? project_steps(&project) : NULL;
    bool ok = steps && (tile->scene = stage_scene(&project, &tile->feed)) != NULL;
    ok = ok && argand_scene_command(tile->scene, (ArgandByteView){steps, strlen(steps)}) == ARGAND_RESULT_OK;
    free(steps);
    char *feeds = ok && tile->saved ? project_feeds(&project) : NULL;
    const ArgandSceneFeedOptions clock = {0};
    if (feeds && argand_scene_feeds_create(NULL, (ArgandByteView){feeds, strlen(feeds)}, &clock, &tile->live) != ARGAND_RESULT_OK) tile->live = NULL;
    free(feeds);
    project_clear(&project);
    if (!ok) tile_stop(tile);
    tile->from = tile->stepped = tile->changed = now;
    tile->moved = false;
    tile->failed = !ok;
    return ok;
}

static bool tile_at(Tile *tile, ArgandTimeUs at)
{
    if (argand_scene_advance(tile->scene, at, argand_kit_app_reduced() ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) != ARGAND_RESULT_OK) return false;
    example_feed_run(tile->feed, at);
    if (tile->live) (void)argand_scene_feeds_run(tile->live, tile->scene, at);
    ArgandTree *tree = argand_scene_tree(tile->scene);
    const bool pending = !tile->frame || (tree && argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE);
    const ArgandFrame *frame = NULL;
    if (argand_kit_scene_render(tile->scene, (ArgandCellSize){(uint32_t)tile->w, (uint32_t)tile->h}, &frame) != ARGAND_RESULT_OK) return false;
    if (pending && tile->frame) { tile->moved = true; tile->changed = tile->from + at; }
    tile->frame = frame;
    return true;
}

static ArgandRgba ground(void)
{
    unsigned r, g, b;
    return sscanf(board.background, "#%2x%2x%2x", &r, &g, &b) == 3 ? (ArgandRgba){(uint8_t)r, (uint8_t)g, (uint8_t)b, 255} : argand_kit_now()->ink;
}

/* A number for what a frame shows; zero where it shows nothing but its ground. */
static uint64_t look_of(const ArgandFrame *frame, int w, int h, uint64_t n)
{
    bool any = false;
    const ArgandRgba plain = ground();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            ArgandCellView c;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c) != ARGAND_RESULT_OK) continue;
            const bool blank = !c.glyph.count || (c.glyph.count == 1 && c.glyph.data[0] == ' ');
            /* Words too near their ground to be read are nothing to choose. */
            const ArgandRgba f = c.style.foreground, b = c.style.background;
            any = any || (!blank && abs(f.red - b.red) + abs(f.green - b.green) + abs(f.blue - b.blue) > (c.glyph.count == 3 && !memcmp(c.glyph.data, "\xe2\x96\x88", 3) ? 9 : 48)) || b.red != plain.red || b.green != plain.green || b.blue != plain.blue;
            for (size_t i = 0; !blank && i < c.glyph.count; ++i) n = (n ^ (unsigned char)c.glyph.data[i]) * 1099511628211u;
            const ArgandRgba colors[2] = {c.style.background, blank ? c.style.background : c.style.foreground};
            for (int k = 0; k < 2; ++k) n = (n ^ ((uint32_t)colors[k].red << 16 | (uint32_t)colors[k].green << 8 | colors[k].blue)) * 1099511628211u;
        }
    return any ? (n ? n : 1) : 0;
}

static uint64_t tile_look(Tile *tile)
{
    uint64_t n = 14695981039346656037u;
    bool any = false;
    static const ArgandTimeUs times[] = {350000, 1200000};
    for (int k = 0; k < 2; ++k) {
        if (!tile_at(tile, times[k])) return 0;
        const uint64_t seen = look_of(tile->frame, tile->w, tile->h, n);
        if (seen) { any = true; n = seen; }
    }
    return any ? n : 0;
}

static void tile_run(Tile *tile, ArgandTimeUs now, bool still)
{
    if (tile->failed || !tile->scene) return;
    /* What has come to rest begins again, so that an entrance can be seen. */
    if (tile->moved && !still && !tile->feed && !tile->saved && now - tile->changed > SETTLED_US && !tile_start(tile, tile->w, tile->h, now)) return;
    if (tile->frame && now - tile->stepped < TILE_STEP_US) return;
    tile->stepped = now;
    if (!tile_at(tile, now - tile->from)) { tile_stop(tile); tile->failed = true; }
}

/* Try what waits: two in a picture, and one of what takes longer to draw. */
static void try_more(ArgandTimeUs now)
{
    for (int tries = fills(board.base.made.op) || board.base.made.feed[0] ? 1 : 2; tries > 0 && board.waiting_at < board.waiting_count && board.count < TILES; --tries) {
        Tile *tile = &board.waiting[board.waiting_at++];
        char why[200] = "";
        if (tile->pack >= 0 && !made_of_pack(pack_item(tile->pack), board.story, &tile->made, why, sizeof why)) { tile_free(tile); continue; }
        /* A component's looks are each a thing to place as it is, even where two look alike at this moment. */
        const bool listed = board.kind == BOARD_COMPONENT && (tile->pack >= 0 || tile->starter >= 0);
        if (tile->pack >= 0 && board.kind != BOARD_GROUP && !listed) speak_alike(&tile->made, &board.base.made);
        /* A pack's components, and a component's looks, are each their own size. */
        if (board.kind == BOARD_GROUP || board.kind == BOARD_COMPONENT) { board.tw = most(tile->made.w, 1); board.th = most(tile->made.h, 1); }
        const uint64_t look = tile_start(tile, board.tw, board.th, now) ? tile_look(tile) : 0;
        bool seen = !look;
        for (int k = 0; k < board.looks && !seen && !listed; ++k) seen = board.look[k] == look;
        if (seen) { tile_free(tile); continue; }
        board.look[board.looks++] = look;
        tile->from = now - 1200000;
        tile->stepped = tile->changed = now;
        board.tile[board.count++] = *tile;
        memset(tile, 0, sizeof *tile);
    }
}

/* ---- opening and closing --------------------------------------------- */

static void drop(void)
{
    tile_free(&board.base);
    for (int k = 0; k < board.count; ++k) tile_free(&board.tile[k]);
    for (int k = board.waiting_at; k < board.waiting_count; ++k) tile_free(&board.waiting[k]);
    free(board.waiting);
    board.waiting = NULL;
    board.count = board.waiting_count = board.waiting_at = board.looks = board.tw = board.th = 0;
    board.focus = -1;
    board.scroll = 0;
}

void board_close(void) { if (board.kind != BOARD_NOTHING) drop(); board.kind = BOARD_NOTHING; }
bool board_on(void) { return board.kind != BOARD_NOTHING; }
bool board_shows(BoardKind kind, int index) { return board.kind == kind && board.index == index; }

static void open_it(ArgandTimeUs now)
{
    (void)now;
    drop();
    char why[200] = "";
    bool ok = false;
    board.title[0] = board.about[0] = 0;
    if (board.kind == BOARD_STARTER) {
        const Starter *starter = starter_at(board.index);
        ok = starter && made_of_starter(starter, board.story, &board.base.made);
        if (starter) { snprintf(board.title, sizeof board.title, "%s", starter->label); snprintf(board.about, sizeof board.about, "%s", starter->hint ? starter->hint : ""); }
    } else if (board.kind == BOARD_SAMPLE) {
        char slug[48], note[1024];
        static Project project;
        board.base.saved = studio_sample_json(board.index);
        ok = board.base.saved && sample_info(board.index, slug, sizeof slug, board.title, sizeof board.title, note, sizeof note) &&
             project_load(&project, board.base.saved, why, sizeof why);
        if (ok) {
            snprintf(board.about, sizeof board.about, "%s", note);
            board.story = project.story;
            snprintf(board.background, sizeof board.background, "%s", project.background);
            board.base.made.w = project.columns;
            board.base.made.h = project.rows;
            project_clear(&project);
        }
    } else if (board.kind == BOARD_EXAMPLE) {
        char id[48];
        ok = made_of_example(board.index, &board.base.made, &board.story, board.background, sizeof board.background, why, sizeof why);
        (void)example_info(board.index, id, sizeof id, board.title, sizeof board.title, board.about, sizeof board.about);
    } else if (board.kind == BOARD_COMPONENT) {
        CatalogLook first;
        if (catalog_looks(board.index, &first, 1) >= 1)
            ok = first.starter >= 0 ? made_of_starter(starter_at(first.starter), board.story, &board.base.made)
                                    : made_of_pack(pack_item(first.pack), board.story, &board.base.made, why, sizeof why);
        snprintf(board.title, sizeof board.title, "%s", catalog_name(board.index));
        snprintf(board.about, sizeof board.about, "%s", catalog_what(board.index));
    } else if (board.kind == BOARD_PACK || board.kind == BOARD_GROUP) {
        const PackItem *item = pack_item(board.index);
        ok = item && made_of_pack(item, board.story, &board.base.made, why, sizeof why);
        if (item && board.kind == BOARD_GROUP) { snprintf(board.title, sizeof board.title, "%s", item->pack_title); snprintf(board.about, sizeof board.about, "every component of the pack; click one to place it"); }
        else if (item) { snprintf(board.title, sizeof board.title, "%s", item->title); snprintf(board.about, sizeof board.about, "%s", item->description); }
    }
    board.base.pack = board.base.starter = -1;
    if (!ok) { board.base.failed = true; if (why[0]) snprintf(board.about, sizeof board.about, "%s", why); return; }
    find_looks();
}

void board_show(BoardKind kind, int index, const Project *project, ArgandTimeUs now)
{
    if (board_shows(kind, index) && (kind == BOARD_EXAMPLE || kind == BOARD_SAMPLE || (board.story == project->story && !strcmp(board.background, project->background)))) return;
    board.kind = kind;
    board.index = index;
    board.story = project->story;
    board.seed = 0;
    snprintf(board.background, sizeof board.background, "%s", project->background);
    open_it(now);
}

void board_shuffle(ArgandTimeUs now)
{
    if (!board_on()) return;
    ++board.seed;
    open_it(now);
}

/* ---- the picture ----------------------------------------------------- */


/* Show a tile's frame in w by h cells: as it is, in the middle, or where it is larger, small, or (crop) its middle. */
static void show(const ArgandKitInk *ink, const Tile *tile, int x, int y, int w, int h, bool crop)
{
    if (!tile->frame) return;
    if (crop && (tile->w > w || tile->h > h)) {
        const ArgandKitInk room = argand_kit_sub(ink, x, y, w, h);
        argand_kit_blit(&room, (w - tile->w) / 2, (h - tile->h) / 2, tile->w, tile->h, tile->frame, 1.0);
        return;
    }
    if (tile->w > w || tile->h > h) { argand_kit_thumb(ink, x, y, w, h, tile->frame, argand_kit_now()->ink, 0.0); return; }
    argand_kit_blit(ink, x + (w - tile->w) / 2, y + (h - tile->h) / 2, tile->w, tile->h, tile->frame, 1.0);
}

void board_paint(const ArgandKitInk *ink, int x, int y, int w, int h, ArgandKitHits *hits, int hit_tile, int hit_shuffle)
{
    if (!board_on() || w < 20 || h < 6) return;
    const int section = hits->section;      /* what is above the looks, and then a section for each row of them */
    const ArgandKitStory *s = argand_kit_now();
    const ArgandKitInk area = argand_kit_sub(ink, x, y, w, h);
    const Made *made = &board.base.made;
    /* A change of every colour takes no room of its own: it is shown on a picture. */
    const bool every = !strcmp(made->op, "color-reduction");
    const int nw = every ? 60 : most(made->w, 1), nh = every ? 12 : most(made->h, 1);
    const bool screen = board.kind == BOARD_EXAMPLE || board.kind == BOARD_SAMPLE;
    const bool picture = screen || (fills(made->op) && !board.composite);
    /* What it is, and what it is for. */
    const ArgandKitType head = {.fg = s->bright, .max = w - 22};
    const int title = argand_kit_type(&area, 0, 0, board.title, &head);
    static char said[4][240];
    const int told = h >= 18 ? words_in_lines(board.about, least(w, 238), said, h >= 30 ? 3 : 2) : 0, at = 1 + told + (h >= 18);
    for (int k = 0; k < told; ++k) argand_kit_text(&area, 0, 1 + k, said[k], s->dim);
    const ArgandKitType about = {.fg = s->dim, .max = w - title - 24};
    if (!told && w - title > 40) argand_kit_type(&area, title + 2, 0, board.about, &about);
    const char *again = "other looks \xe2\x86\xbb";
    argand_kit_text(&area, w - argand_kit_measure(again, 0), 0, again, s->c);
    argand_kit_hits_add(hits, &area, w - argand_kit_measure(again, 0) - 1, 0, argand_kit_measure(again, 0) + 1, 1, hit_shuffle, 0);
    if (board.base.failed && !board.base.scene) { argand_kit_text(&area, 0, at, board.about[0] ? board.about : "It could not be drawn.", s->bad); return; }

    /* The thing itself: as wide as there is room for where it is a picture, and no taller than leaves half for its looks. */
    const int room = most(3, least((h - at) * 9 / 20, h - at - 7));
    int bw = least(nw, w), bh = least(nh, room);
    if (board.kind == BOARD_EXAMPLE && w >= 76 && room >= 22) { bw = w; bh = room; }
    else if (picture && nh > 1) { const double k = fmin(fmin((double)w / nw, (double)room / nh), 2.4); bw = least(w, most(1, (int)(nw * k))); bh = least(room, most(1, (int)(nh * k))); if (bh >= room - 1) bw = w; }
    else if (picture) bw = least(w, nw * 2);
    const bool small = (!picture && (nw > w * 5 / 4 || nh > room * 5 / 4)) || (screen && bw < w) || board.kind == BOARD_SAMPLE;
    const int sw = small ? nw : bw, sh = small ? nh : bh, stage = least(room, bh + 2);
    Tile *base = &board.base;
    if (!base->scene && !base->failed) { if (tile_start(base, sw, sh, ink->now)) {} }
    else if (base->scene && (base->w != sw || base->h != sh)) (void)tile_start(base, sw, sh, ink->now);
    tile_run(base, ink->now, ink->still);
    const bool base_on = board.focus < 0;
    argand_kit_clear(&area, 0, at, w, stage, ground());
    show(&area, base, (w - bw) / 2, at + (stage - least(bh, stage)) / 2, bw, least(bh, stage), false);
    argand_kit_text(&area, 0, at + stage, "as it is", base_on ? s->bright : s->dim);
    if (base_on) argand_kit_text(&area, argand_kit_measure("as it is", 0) + 2, at + stage, screen ? "\xe2\x80\xb9 click to open it" : "\xe2\x80\xb9 click to place it", s->c);
    argand_kit_hits_add(hits, &area, 0, at, w, stage + 1, hit_tile, -1);

    /* The other looks: as many side by side as keep their width, and as tall as the thing is, within reason. */
    const int top = at + stage + 2, left = h - top;
    if (left < 3) return;
    const int want = picture && nh > 1 ? 34 : least(most(nw, 14), 44), columns = most(1, (w + 2) / (want + 2)), tw = (w - (columns - 1) * 2) / columns;
    const int th = least(left - 2, nh <= 3 ? nh : picture && nh > 1 ? most(4, least(tw * nh / nw, left / 2 > 8 ? left / 2 - 2 : left)) : least(nh, most(5, left / 2 - 2)));
    /* A thing larger than its tile is drawn whole and shown small; a picture is drawn at the tile's size. */
    const bool shrink = screen || (!picture && (nw > tw || nh > th * 3 / 2));
    const int dw = shrink ? nw : picture ? (nh > 1 ? most(tw, least(nw, 60)) : tw) : least(nw, tw), dh = shrink ? nh : picture ? most(th, least(nh, 18)) : least(nh, th);
    if (board.kind == BOARD_GROUP || board.kind == BOARD_COMPONENT) board.tw = board.th = 0;
    else if (board.tw != dw || board.th != dh) {
        board.tw = dw; board.th = dh;
        for (int k = 0; k < board.count; ++k) (void)tile_start(&board.tile[k], dw, dh, ink->now);
    }
    if (!board.looks && base->scene && board.kind != BOARD_GROUP) {
        /* A tile that looks like the thing itself is none. */
        Tile same = {.pack = -1, .saved = base->saved ? sj_dup(base->saved) : NULL};
        if ((base->saved || made_copy(&same.made, made)) && tile_start(&same, dw, dh, ink->now)) board.look[board.looks++] = tile_look(&same);
        tile_free(&same);
    }
    try_more(ink->now);
    const int step = th + 2, rows = most(1, (left + 1) / step), lines = (board.count + columns - 1) / columns;
    board.columns = columns;
    board.rows_shown = rows;
    if (board.focus >= board.count) board.focus = board.count - 1;
    if (follows(&board.followed, board.focus, 0, rows * 100 + columns) && board.focus >= 0) {
        if (board.focus / columns < board.scroll) board.scroll = board.focus / columns;
        if (board.focus / columns >= board.scroll + rows) board.scroll = board.focus / columns - rows + 1;
    }
    board.scroll = most(0, least(board.scroll, lines - rows));
    argand_kit_hits_apart(hits, 1);
    for (int k = 0; k < board.count; ++k) {
        Tile *tile = &board.tile[k];
        const int line = k / columns - board.scroll, tx = k % columns * (tw + 2), ty = top + line * step;
        if (!argand_kit_hits_row(hits, section + 1, &board.scroll, line, 0, rows)) continue;
        tile_run(tile, ink->now, ink->still);
        const bool on = k == board.focus;
        argand_kit_clear(&area, tx, ty, tw, th, ground());
        /* What a picture is drawn with shows in its own size only. */
        show(&area, tile, tx, ty, tw, th, (picture && !screen) || tile->made.glyphs[0]);
        if (on) argand_kit_fill(&area, tx, ty + th, tw, 1, argand_kit_alpha(s->c, 0.9));
        const ArgandKitType caption = {.fg = on ? s->ink : s->dim, .max = tw};
        argand_kit_type(&area, tx, ty + th, tile->label, &caption);
        argand_kit_hits_add(hits, &area, tx, ty, tw, th + 1, hit_tile, k);
    }
    if (lines > rows) argand_kit_textf(&area, w - 12, top - 1, s->dim, "%d\xe2\x80\x93%d of %d", board.scroll * columns + 1, least(board.count, (board.scroll + rows) * columns), board.count);
    else if (board.waiting_at >= board.waiting_count && !board.count) argand_kit_text(&area, 0, top, "It has no other look.", s->dim);
}

/* ---- choosing -------------------------------------------------------- */

void board_focus(int tile) { board.focus = tile < board.count ? tile : board.count - 1; }
int board_focused(void) { return board.focus; }
int board_count(void) { return board.count; }
bool board_busy(void) { return board_on() && board.waiting_at < board.waiting_count && board.count < TILES; }
void board_scroll(int lines) { board.scroll += lines; board.focus = -1; }

bool board_key(uint32_t key)
{
    const int columns = most(board.columns, 1);
    int to = board.focus;
    if (key == ARGAND_KEY_RIGHT) to += 1;
    else if (key == ARGAND_KEY_LEFT) to -= 1;
    else if (key == ARGAND_KEY_DOWN) to = to < 0 ? 0 : to + columns;
    else if (key == ARGAND_KEY_UP) to = to < columns ? -1 : to - columns;
    else return false;
    board.focus = to < -1 ? -1 : to >= board.count ? board.count - 1 : to;
    return true;
}

int board_tile_pack(int tile) { return board_on() && tile >= 0 && tile < board.count ? board.tile[tile].pack : -1; }
int board_tile_starter(int tile) { return board_on() && tile >= 0 && tile < board.count ? board.tile[tile].starter : -1; }

const Made *board_made(int tile, char *label, size_t capacity)
{
    if (!board_on() || tile >= board.count || (tile < 0 ? !board.base.made.fields : !board.tile[tile].made.fields)) return NULL;
    if (tile < 0) snprintf(label, capacity, "%s", board.title);
    else snprintf(label, capacity, "%s, %s", board.title, board.tile[tile].label);
    return tile < 0 ? &board.base.made : &board.tile[tile].made;
}

/* ---- placing --------------------------------------------------------- */

typedef struct Putting { const Made *made; const char *label; int x, y; bool beneath; } Putting;

static void apply_made(Studio *studio, void *context)
{
    Putting *putting = context;
    const Made *made = putting->made;
    Project *project = &studio->project;
    /* A piece larger than the screen is cut to it. */
    const int w = least(made->w, project->columns), h = least(made->h, project->rows);
    Piece *piece = project_add(project, made->op, "{}", putting->x - w / 2, putting->y - h / 2, w, h);
    if (!piece) return;
    piece->x = most(0, least(piece->x, project->columns - w));
    piece->y = most(0, least(piece->y, project->rows - h));
    if (made->feed[0]) snprintf(project->feed, sizeof project->feed, "%s", made->feed);
    /* A Gallery screen alone on this one brings its look; beside others it is shown as they are. */
    if (project->count == 1 && made->glyphs[0]) snprintf(project->glyphs, sizeof project->glyphs, "%s", made->glyphs);
    if (project->count == 1 && made->colors[0]) snprintf(project->colors, sizeof project->colors, "%s", made->colors);
    piece_call(piece, putting->label);
    (void)made_fill(made, piece);
    studio->selected = project->count - 1;
    putting->beneath = studio_settle_background(studio, made->under);
}

bool board_place(Studio *studio, int tile)
{
    char label[200], refused[240];
    const Made *made = board_made(tile, label, sizeof label);
    if (!made) return false;
    snprintf(refused, sizeof refused, "%s was not placed", label);
    if (studio_full(studio, refused)) return false;
    if (made->feed[0] && studio->project.feed[0]) {
        studio_status(studio, true, "%s: the screen already runs the live data of a Gallery screen, and it can run one. Open this one by itself.", label);
        return false;
    }
    if (made->id[0] && project_find(&studio->project, made->id) >= 0) {
        studio_status(studio, true, "%s: the screen already has a piece named %s. Rename that one first.", label, made->id);
        return false;
    }
    const int columns = studio->view_cols > 0 ? studio->view_cols : studio->project.columns, rows = studio->view_rows > 0 ? studio->view_rows : studio->project.rows;
    Putting putting = {made, label, studio->pan_x + columns / 2, studio->pan_y + rows / 2, false};
    const int before = studio->selected, scroll = studio->desk.scroll;
    const bool shelf = studio->bar_shelf;
    if (!stage_try(studio, apply_made, &putting, label)) { studio->selected = before; return false; }
    studio_placed(studio, before, scroll, shelf);
    studio_status(studio, false, putting.beneath ? "%s placed beneath the other pieces; ] brings it forward. Drag it, pull its handles, or change it on the desk."
                                                 : "%s placed. Drag it, pull its handles, or change it on the desk.", label);
    return true;
}

/* The look a screen was chosen in: the piece of a Gallery screen, or the whole of a sample. */
static struct { Made made; char *saved; BoardKind kind; int index; } chosen;

static void unchoose(void)
{
    made_free(&chosen.made);
    free(chosen.saved);
    chosen.saved = NULL;
    chosen.kind = BOARD_NOTHING;
}

void board_choose(int tile)
{
    unchoose();
    if (tile < 0 || tile >= board.count) return;
    const Tile *from = &board.tile[tile];
    if (board.kind == BOARD_SAMPLE) chosen.saved = from->saved ? sj_dup(from->saved) : NULL;
    if (board.kind == BOARD_SAMPLE) { memcpy(chosen.made.glyphs, from->made.glyphs, sizeof chosen.made.glyphs); memcpy(chosen.made.colors, from->made.colors, sizeof chosen.made.colors); }
    if (board.kind == BOARD_EXAMPLE ? made_copy(&chosen.made, &from->made) : chosen.saved != NULL) { chosen.kind = board.kind; chosen.index = board.index; }
}

bool board_chosen(BoardKind kind, int index, Project *project)
{
    bool ok = chosen.kind == kind && chosen.index == index;
    char why[200];
    if (ok && kind == BOARD_SAMPLE) ok = project_load(project, chosen.saved, why, sizeof why);
    else if (ok) ok = project->count == 1 && made_fill(&chosen.made, &project->pieces[0]);
    if (ok) { memcpy(project->glyphs, chosen.made.glyphs, sizeof project->glyphs); memcpy(project->colors, chosen.made.colors, sizeof project->colors); }
    unchoose();
    return ok;
}

/* ---- the check ------------------------------------------------------- */

int board_check(BoardKind kind, int index, const Project *project, int enough, char *title, size_t capacity)
{
    board_close();
    board_show(kind, index, project, 0);
    snprintf(title, capacity, "%s", board.title);
    Tile *base = &board.base;
    const bool every = !strcmp(base->made.op, "color-reduction");
    const int w = every ? 60 : most(base->made.w, 1), h = every ? 12 : most(base->made.h, 1);
    uint64_t look = 0;
    if (tile_start(base, w, h, 0))
        /* Some come in slowly. */
        for (ArgandTimeUs at = 350000; at <= 6350000 && !look; at += 500000) look = tile_at(base, at) ? look_of(base->frame, base->w, base->h, 1) : 0;
    if (!look) { board_close(); return -1; }
    board.tw = w;
    board.th = h;
    while (board.count < enough && board_busy()) try_more(0);
    const int found = board.count;
    board_close();
    return found;
}
