/* The scene is one component in a small tree of its own: it stands above the last row, which belongs to the runner.
 * Nothing is ever written over the scene. */
#include "watch.h"
#include "carry.h"
#include "check.h"
#include "screen.h"

#include <argand/clipboard.h>
#include <argand/damage.h>
#include <argand/focus.h>
#include <argand/posix_host.h>
#include <argand/text.h>

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

enum {
    LOOK_US = 200000,           /* between two looks at the files */
    BEAT_US = 16667,            /* between two pictures of what moves */
    REST_US = 50000             /* between two of what does not */
};
static const ArgandRgba SCREEN = {14, 17, 22, 255}, ROW = {30, 36, 46, 255}, TEXT = {150, 162, 180, 255}, GOOD = {134, 214, 174, 255}, HINT = {240, 196, 110, 255}, BAD = {255, 138, 128, 255};

/* One file that is followed. */
typedef struct Seen {
    const char *path;
    uint64_t last, taken;       /* what it held at the last look, and when it was last taken */
    bool gone;                  /* it could not be read twice in a row */
    int missed;
} Seen;

typedef struct Watch {
    const SceneWatch *options;
    ArgandTree *tree;
    ArgandNodeId view;
    Seen *seen;                 /* the document, then the packs, then the tests */
    int seen_count;
    char *text;                 /* of the document that is shown, and its packs */
    size_t length;
    ScenePack *packs;
    SceneDocument document;
    ArgandScene *scene;         /* NULL until a document could be taken */
    ScenePlay play;
    ArgandCellSize size;        /* of the scene */
    uint64_t generation;        /* of its last picture that was shown */
    double now;                 /* its time, in microseconds */
    ArgandTimeUs last;          /* the clock at that time */
    ArgandTimeUs due;           /* when the next picture is */
    int saves;
    char wrong[SCENE_WHY_BYTES];        /* with the file as it is: it was not taken */
    char later[SCENE_WHY_BYTES];        /* with what came after it was taken */
    char tests[SCENE_WHY_BYTES];
    char blank[SCENE_WHY_BYTES];        /* the first part that is there and not seen */
    uint64_t looked;                    /* the picture that was looked at for it */
    bool failed;                /* one of the tests */
    bool again, quit, stale;
} Watch;

static ArgandTimeUs clock_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000 + (ArgandTimeUs)t.tv_nsec / 1000;
}

static const char *base(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* ---- the document ---- */

/* What went wrong, with its place in the file: out for what was refused, note for a scheduled command that the scene
 * dropped on the way, which stops nothing. */
typedef struct Problem { const char *path, *text; size_t length; const SceneDocument *document; char *out, *note; size_t capacity; } Problem;

static void place(const Problem *p, char *out, size_t offset, const char *why)
{
    uint32_t line, column;
    screen_place(p->text, p->length, offset, &line, &column);
    if (snprintf(out, p->capacity, "%s:%u:%u: %s", base(p->path), line, column, why) < 0) out[0] = 0;
}

/* The first thing that goes wrong is the one to tell: the rest often follows from it. */
static void step_done(void *user, uint32_t step, ArgandResult result, const char *why)
{
    const Problem *p = user;
    char *const out = result ? p->out : p->note;
    if (why[0] && !out[0]) place(p, out, argand_json_token(p->document->json, step)->start, why);
}

static Problem problem(const Watch *w, char *out)
{
    return (Problem){w->options->file, w->text, w->length, &w->document, out, out, SCENE_WHY_BYTES};
}

static void packs_free(ScenePack *packs, int count)
{
    for (int i = 0; packs && i < count; i++) free((char *)packs[i].data);
    free(packs);
}

static ScenePack *packs_read(const SceneSetup *setup, char *why, size_t capacity)
{
    ScenePack *packs = calloc((size_t)setup->pack_count + 1, sizeof *packs);
    for (int i = 0; packs && i < setup->pack_count; i++) {
        packs[i].path = base(setup->packs[i].path);     /* only for what is said */
        if ((packs[i].data = scene_file_read(setup->packs[i].path, &packs[i].length))) continue;
        snprintf(why, capacity, "%s: cannot read it", packs[i].path);
        packs_free(packs, setup->pack_count);
        return NULL;
    }
    if (!packs) snprintf(why, capacity, "out of memory");
    return packs;
}

/* A scene with a document played to this moment. NULL with the reason in p->out. A document that was shown already may
 * have had a step refused since: it is played without it, as it was. */
static ArgandScene *played(const Watch *w, const SceneDocument *document, const ScenePack *packs, bool shown, Problem *p, ScenePlay *play)
{
    ArgandScene *scene;
    SceneSetup setup = w->options->setup;
    char why[SCENE_WHY_BYTES];
    setup.packs = packs;
    p->document = document;
    if (!scene_open(&setup, &scene, p->out, p->capacity)) return NULL;
    scene_play_begin(play, document, scene, w->size);
    const ArgandResult r = scene_play_to(play, w->now, step_done, p, why, sizeof why);
    const ArgandFrame *frame;
    if (shown) p->out[0] = 0;
    else {
        char *const out = r ? p->out : p->note;
        if (why[0] && !out[0]) snprintf(out, p->capacity, "%s: %.400s", base(p->path), why);
    }
    if (!p->out[0] && w->size.columns && argand_scene_render(scene, w->size, &frame))
        snprintf(p->out, p->capacity, "%s: it cannot be drawn: %.400s", base(p->path), argand_scene_error(scene));
    if (!p->out[0]) return scene;
    argand_scene_destroy(scene);
    return NULL;
}

static void run_tests(Watch *w)
{
    const SceneCheck check = {.setup = w->options->setup};
    int held = 0;
    SceneCheck own = check;
    own.setup.packs = w->packs;
    w->tests[0] = 0;
    w->failed = false;
    for (int i = 0; i < w->options->test_count && !w->failed; i++) {
        SceneChecked checked;
        w->failed = scene_check(&own, w->options->tests[i], &checked) != 0;
        held += checked.held;
        if (w->failed) snprintf(w->tests, sizeof w->tests, "%s", !strncmp(checked.why, w->options->tests[i], strlen(w->options->tests[i])) ? checked.why + (base(w->options->tests[i]) - w->options->tests[i]) : checked.why);
    }
    if (w->options->test_count && !w->failed) snprintf(w->tests, sizeof w->tests, "%d %s", held, held == 1 ? "expectation holds" : "expectations hold");
}

static bool other_packs(const ScenePack *a, const ScenePack *b, int count)
{
    for (int i = 0; i < count; i++) if (a[i].length != b[i].length || memcmp(a[i].data, b[i].data, a[i].length)) return true;
    return false;
}

/* Take the file as it is now. What cannot be taken changes nothing but the last row; it is false then. */
static bool take(Watch *w, bool afresh)
{
    size_t length = 0;
    char *text = scene_file_read(w->options->file, &length), wrong[SCENE_WHY_BYTES] = "", later[SCENE_WHY_BYTES] = "";
    Problem p = {w->options->file, text, length, NULL, wrong, later, sizeof wrong};
    SceneDocument document = {.time_us = -1};
    SceneFault fault;
    ScenePlay play, before;
    ScenePack *packs = NULL;
    ArgandScene *scene = NULL, *plain = NULL;
    if (!text) snprintf(wrong, sizeof wrong, "%s: cannot read it", base(w->options->file));
    else if (!scene_document_parse((ArgandByteView){text, length}, &document, &fault)) place(&p, wrong, fault.offset, fault.text);
    else if ((packs = packs_read(&w->options->setup, wrong, sizeof wrong))) {
        if (afresh && w->options->hold_us < 0) w->now = 0;
        scene = played(w, &document, packs, false, &p, &play);
    }
    w->stale = true;
    memcpy(w->wrong, wrong, sizeof wrong);
    if (!scene) {
        free(text);
        packs_free(packs, w->options->setup.pack_count);
        scene_document_free(&document);
        return false;
    }
    memcpy(w->later, later, sizeof later);
    if (w->scene && !afresh) {
        char ignored[SCENE_WHY_BYTES] = "", why[SCENE_WHY_BYTES] = "";
        Problem old = problem(w, ignored);
        SceneCarried carried = SCENE_CARRIED_REFUSED;
        if ((plain = played(w, &w->document, w->packs, true, &old, &before))) carried = scene_carry(w->scene, plain, scene, w->size, other_packs(w->packs, packs, w->options->setup.pack_count), why, sizeof why);
        else snprintf(why, sizeof why, "what was done by hand is lost: the file of before cannot be played again");
        if (carried == SCENE_CARRIED_REFUSED) snprintf(w->later, sizeof w->later, "%s", why);
        if (carried == SCENE_CARRIED_SAME) {
            play.scene = w->scene;      /* and the new document's later steps go into it */
            play.held = w->play.held;
            argand_scene_destroy(scene);
            scene = w->scene;
            w->scene = NULL;
        }
        argand_scene_destroy(plain);
    }
    argand_scene_destroy(w->scene);
    scene_document_free(&w->document);
    packs_free(w->packs, w->options->setup.pack_count);
    free(w->text);
    w->text = text;
    w->length = length;
    w->packs = packs;
    w->document = document;
    w->scene = scene;
    w->play = play;
    w->play.document = &w->document;
    w->generation = w->looked = 0;
    if ((double)argand_scene_time(scene) > w->now) w->now = (double)argand_scene_time(scene);
    return true;
}

static void blank_told(void *user, const char *id, const char *line)
{
    char *first = user;
    (void)id;
    if (!first[0]) snprintf(first, SCENE_WHY_BYTES, "%s", line);
}

/* A document can be taken and still come out half empty: the last row names the first part of which nothing is seen. */
static void look_for_blank(Watch *w)
{
    ArgandDamageView damage;
    char found[SCENE_WHY_BYTES] = "", line[SCENE_WHY_BYTES] = "";
    if (!w->scene || argand_tree_damage(argand_scene_tree(w->scene), &damage) || damage.generation == w->looked) return;
    w->looked = damage.generation;
    (void)scene_blank(w->scene, blank_told, found);
    if (found[0] && snprintf(line, sizeof line, "%s: %.400s", base(w->options->file), found) < 0) line[0] = 0;
    if (strcmp(line, w->blank)) { memcpy(w->blank, line, sizeof line); w->stale = true; }
}

/* ---- the files ---- */

/* What a file holds, as a number; 0 when it cannot be read. */
static uint64_t content(const char *path)
{
    size_t length;
    char *data = scene_file_read(path, &length);
    uint64_t hash = 14695981039346656037u ^ length;
    if (!data) return 0;
    for (size_t i = 0; i < length; i++) hash = (hash ^ (unsigned char)data[i]) * 1099511628211u;
    free(data);
    return hash ? hash : 1;
}

/* A save is what two looks in a row see alike: an editor may write a file in two goes, or put another in its place. */
static void look_at_files(Watch *w)
{
    bool changed = false, tests = false;
    for (int i = 0; i < w->seen_count; i++) {
        Seen *s = &w->seen[i];
        const uint64_t now = content(s->path);
        const bool settled = now && now == s->last && now != s->taken;
        const bool gone = !now && ++s->missed > 1;
        if (now) s->missed = 0;
        if (gone != s->gone) { s->gone = gone; w->stale = true; }
        s->last = now;
        if (!settled) continue;
        s->taken = now;
        if (i <= w->options->setup.pack_count) changed = true;
        else tests = true;
    }
    if (changed && take(w, false)) w->saves++;
    if ((changed || tests) && !w->wrong[0]) { run_tests(w); w->stale = true; }
}

/* ---- the screen ---- */

/* One row of text from a column on. What has no room before `columns` ends in an ellipsis. */
static ArgandResult write_row(ArgandPaintContext *paint, int32_t row, uint32_t columns, uint32_t *at, const char *text, ArgandRgba color)
{
    size_t offset = 0;
    const ArgandByteView all = {text, strlen(text)};
    while (offset < all.count) {
        const size_t from = offset;
        uint32_t scalar;
        ArgandGlyphMetrics glyph;
        if (argand_utf8_decode(all, &offset, &scalar)) { offset = from + 1; continue; }
        const ArgandByteView one = {text + from, offset - from};
        if (scalar < 32 || argand_glyph_measure(one, (ArgandWidthPolicy){.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, &glyph) || !glyph.columns) continue;
        if (*at + glyph.columns + (offset < all.count) > columns) {
            if (*at >= columns) return ARGAND_RESULT_OK;
            ++*at;
            return argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)*at - 1, row}, (ArgandByteView){"\xe2\x80\xa6", 3}, 1, (ArgandCellStyle){.foreground = color, .background = ROW});
        }
        const ArgandResult r = argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)*at, row}, one, glyph.columns, (ArgandCellStyle){.foreground = color, .background = ROW});
        if (r) return r;
        *at += glyph.columns;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult write_status(const Watch *w, ArgandPaintContext *paint, int32_t row, uint32_t columns)
{
    char text[SCENE_WHY_BYTES + 64];
    const Seen *gone = NULL;
    uint32_t at = 1;
    ArgandResult r = argand_paint_fill(paint, (ArgandCellRect){{0, row}, {columns, 1}}, ROW);
    for (int i = 0; i < w->seen_count && !gone; i++) if (w->seen[i].gone) gone = &w->seen[i];
    if (gone) snprintf(text, sizeof text, "%s is gone. The screen stays as it is until it is back.", base(gone->path));
    const char *const bad = gone ? text : w->wrong[0] ? w->wrong : w->later[0] ? w->later : w->failed ? w->tests : NULL;
    const char *const hint = bad ? NULL : w->blank[0] ? w->blank : NULL, *const name = base(w->options->file);
    if (!bad && w->saves) snprintf(text, sizeof text, "   taken again %d %s", w->saves, w->saves == 1 ? "time" : "times");
    else if (!bad) snprintf(text, sizeof text, "   waits for a save");
    /* The way out is always there, both keys where there is room for them. */
    static const char both[] = "Ctrl+R afresh   Ctrl+Q leave", leave[] = "Ctrl+Q leave";
    const size_t left = bad || hint ? strlen(bad ? bad : hint) : strlen(name) + strlen(text) + (w->tests[0] ? strlen(w->tests) + 3 : 0);
    const char *const keys = left + sizeof both + 4 <= columns ? both : columns >= 40 ? leave : "";
    uint32_t end = columns - (keys[0] ? (uint32_t)strlen(keys) + 1 : 0);
    if (!r && keys[0]) { at = end; r = write_row(paint, row, columns, &at, keys, TEXT); at = 1; end -= 2; }
    if (r) return r;
    if (bad || hint) return write_row(paint, row, end, &at, bad ? bad : hint, bad ? BAD : HINT);
    r = write_row(paint, row, end, &at, name, GOOD);
    if (!r) r = write_row(paint, row, end, &at, text, TEXT);
    if (!r && w->tests[0]) { at += 3; r = write_row(paint, row, end, &at, w->tests, GOOD); }
    return r;
}

static ArgandResult view_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state;
    (void)context;
    *preferred = (ArgandCellSize){constraints.columns.max, constraints.rows.max};
    return ARGAND_RESULT_OK;
}

static ArgandResult view_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandCellSize scene_size(const Watch *w, ArgandCellSize all)
{
    if (w->options->size.columns) return w->options->size;
    return (ArgandCellSize){all.columns, all.rows > 1 ? all.rows - 1 : 0};
}

static const ArgandFrame *scene_frame(Watch *w)
{
    const ArgandFrame *frame = NULL;
    if (!w->scene || !w->size.columns || !w->size.rows) return NULL;
    const ArgandResult r = argand_scene_render(w->scene, w->size, &frame);
    if (!r) return frame;
    if (!w->later[0]) snprintf(w->later, sizeof w->later, "%s: it cannot be drawn: %.400s", base(w->options->file), argand_scene_error(w->scene));
    return NULL;
}

static ArgandResult view_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    Watch *w = (Watch *)state;
    const uint32_t shown = assigned.rows ? assigned.rows - 1 : 0;
    ArgandResult r = argand_paint_fill(paint, (ArgandCellRect){{0, 0}, assigned}, SCREEN);
    w->size = scene_size(w, assigned);
    w->play.size = w->size;
    const ArgandFrame *frame = r ? NULL : scene_frame(w);
    const uint32_t columns = w->size.columns < assigned.columns ? w->size.columns : assigned.columns, rows = w->size.rows < shown ? w->size.rows : shown;
    ArgandByteView link = {0};
    for (uint32_t y = 0; frame && !r && y < rows; y++)
        for (uint32_t x = 0; !r && x < columns; x++) {
            ArgandCellView cell;
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            if ((r = argand_frame_cell(frame, at, &cell))) break;
            if (!cell.glyph.count || cell.lead.x != at.x || cell.lead.y != at.y || x + cell.glyph_columns > columns) continue;
            if (cell.link.data != link.data || cell.link.count != link.count) { link = cell.link; r = argand_paint_link(paint, link); }
            if (!r) r = argand_paint_glyph(paint, at, cell.glyph, cell.glyph_columns, cell.style);
            if (!r && cell.glyph_columns == 2) r = argand_paint_fill(paint, (ArgandCellRect){{at.x + 1, at.y}, {1, 1}}, SCREEN);
        }
    if (!r && link.count) r = argand_paint_link(paint, (ArgandByteView){0});
    return r || !assigned.rows ? r : write_status(w, paint, (int32_t)assigned.rows - 1, assigned.columns);
}

/* Every cell above the last row keeps what the scene's own picture has there, colors that let through included. */
static ArgandResult view_blend(void *user, ArgandPaintBlend *cell)
{
    const Watch *w = user;
    const ArgandFrame *frame = w->scene ? argand_tree_frame(argand_scene_tree(w->scene)) : NULL;
    ArgandCellView source;
    if (!frame || cell->lead.y + 1 >= (int32_t)cell->assigned.rows || argand_frame_cell(frame, cell->lead, &source)) return ARGAND_RESULT_OK;
    cell->glyph = source.glyph;
    cell->style = source.style;
    /* A fill clears a cell, except for the second column of a wide glyph, which takes its own background. */
    if (cell->fill) cell->glyph = (ArgandByteView){0};
    return ARGAND_RESULT_OK;
}

static ArgandResult view_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Watch *w = state;
    ArgandEvent local = *event;
    ArgandCellPoint at = {0};
    if (!w->scene || !w->size.columns) return ARGAND_RESULT_OK;
    const bool pointer = event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_POINTER_MOVE || event->kind == ARGAND_EVENT_POINTER_UP;
    if ((pointer || event->kind == ARGAND_EVENT_WHEEL) && !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const bool inside = at.x >= 0 && at.y >= 0 && (uint32_t)at.x < w->size.columns && (uint32_t)at.y < w->size.rows;
    if (pointer) local.data.pointer.position = at;
    if (event->kind == ARGAND_EVENT_WHEEL) local.data.wheel.position = at;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) {
        if (!inside) return ARGAND_RESULT_OK;
        reply->focus = true;
        reply->capture = ARGAND_CAPTURE_TAKE;
    }
    if (event->kind == ARGAND_EVENT_POINTER_UP && !event->data.pointer.pressed) reply->capture = ARGAND_CAPTURE_RELEASE;
    if (event->kind == ARGAND_EVENT_RESIZE || !scene_frame(w)) return ARGAND_RESULT_OK;
    const ArgandDispatchPolicy policy = {.traverse_focus = true, .clipboard = true};
    ArgandDispatchResult result = {0};
    local.at = argand_scene_time(w->scene);
    if (argand_scene_dispatch(w->scene, &local, (ArgandByteView){0}, &policy, &result)) snprintf(w->later, sizeof w->later, "%.500s", argand_scene_error(w->scene));
    if (result.copied) (void)argand_event_copy(context, argand_tree_copied(argand_scene_tree(w->scene)));
    ArgandKeyInput key;
    if (argand_tree_take_pressed_key(argand_scene_tree(w->scene), &key, NULL)) (void)argand_event_press_key(context, &key);
    reply->consume = result.consumed;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static ArgandResult reserved(void *context, const ArgandEvent *key, ArgandByteView text)
{
    Watch *w = context;
    (void)text;
    if (key->data.key.key == 'q') w->quit = true;
    else w->again = true;
    return ARGAND_RESULT_OK;
}

/* ---- the loop ---- */

/* The scene up to this moment, and whether there is something new to show. */
static bool move(Watch *w, ArgandTimeUs now)
{
    if (w->options->hold_us < 0) w->now += (double)(now - w->last);
    w->last = now;
    if (w->scene && w->options->hold_us < 0) {
        char why[SCENE_WHY_BYTES], found[SCENE_WHY_BYTES] = "";
        Problem p = problem(w, found);
        const ArgandResult r = scene_play_to(&w->play, w->now, step_done, &p, why, sizeof why);
        if (!found[0] && (r || why[0])) snprintf(found, sizeof found, "%s: %.400s", base(w->options->file), why);
        if (found[0] && strcmp(found, w->later)) { memcpy(w->later, found, sizeof found); w->stale = true; }
        if ((double)argand_scene_time(w->scene) > w->now) w->now = (double)argand_scene_time(w->scene);
    }
    ArgandDamageView damage;
    bool changed = w->stale;
    if (scene_frame(w) && !argand_tree_damage(argand_scene_tree(w->scene), &damage) && damage.generation != w->generation) {
        w->generation = damage.generation;
        changed = true;
    }
    w->stale = false;
    return changed;
}

/* Pictures of what moves come on an even beat, counted from the one before and not from when that was done. */
static int wait_ms(Watch *w, const ArgandPosixHost *host, bool moves)
{
    const ArgandTimeUs now = clock_us();
    const bool soon = moves || (w->scene && argand_tree_next_update(argand_scene_tree(w->scene)).scheduled);
    if (!soon) w->due = now + REST_US;
    else {
        if (w->due <= now + 1000) w->due += BEAT_US;            /* that picture is out; a key may have come before it was due */
        if (w->due > now + BEAT_US) w->due = now + BEAT_US;     /* it was at rest */
        if (w->due < now) w->due = now;                         /* it is late: at once */
    }
    ArgandTimeUs until = w->due, deadline;
    if (argand_posix_host_input_deadline(host, &deadline) && deadline < until) until = deadline;
    return until > now ? (int)((until - now + 999) / 1000) : 0;
}

static int run(Watch *w, ArgandPosixTerminalReport terminal)
{
    ArgandRgba indexed[ARGAND_XTERM256_COLORS];
    ArgandTerminalCapabilities capabilities = terminal.capabilities;
    const bool tmux = getenv("TMUX") != NULL;
    capabilities.interactive = capabilities.pointer = capabilities.bracketed_paste = true;
    capabilities.clipboard = capabilities.links = terminal.extensions;
    if (argand_xterm256_palette(indexed, ARGAND_XTERM256_COLORS)) return 1;
    const ArgandPosixHostOptions options = {.input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO, .capabilities = capabilities,
                                            .color_reason = terminal.color_reason, .ask_color = terminal.ask_color, .matte = SCREEN,
        .palette = {indexed, ARGAND_XTERM256_COLORS}, .motion = ARGAND_MOTION_FULL, .output_timeout_ms = 5000, .alternate_screen = true, .hide_cursor = true,
        .catch_signals = true, .reserved_key = reserved, .reserved_context = w};
    const ArgandKeyChord keys[] = {{'q', ARGAND_MOD_CONTROL}, {'r', ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy policy = {.reserved = keys, .reserved_count = 2};
    ArgandPosixHost *host;
    int code = 0;
    ArgandTimeUs looked = w->last = w->due = clock_us();
    if (argand_posix_host_open(w->tree, w->last, NULL, &options, &host)) { fputs("scene_json: cannot open the terminal\n", stderr); return 1; }
    (void)argand_posix_host_tune(host, &(ArgandPosixHostTuning){.hover = true, .unsynchronized = tmux});
    for (bool first = true; !w->quit; first = false) {
        const ArgandTimeUs began = clock_us();
        if (began - looked >= LOOK_US) { looked = began; look_at_files(w); look_for_blank(w); }
        if (w->again) {
            w->again = false;
            take(w, true);
            if (!w->wrong[0]) run_tests(w);
        }
        const bool moves = move(w, began);
        if (moves) (void)argand_tree_invalidate(w->tree, w->view, ARGAND_INVALIDATE_PAINT);
        ArgandPosixStep step;
        if (argand_posix_host_step(host, began, &policy, &step)) { code = 1; break; }
        if (step.signal_number) { code = 128 + step.signal_number; break; }
        if (first) (void)argand_tree_set_focus(w->tree, w->view);
        struct pollfd in = {.fd = STDIN_FILENO, .events = POLLIN};
        if (poll(&in, 1, wait_ms(w, host, moves || w->again)) < 0 && errno != EINTR) { code = 1; break; }
    }
    argand_posix_host_close(host);
    argand_posix_host_destroy(host);
    return code;
}

static int write_screen(const Watch *w)
{
    size_t length;
    const ArgandFrame *frame = argand_tree_frame(w->tree);
    char *cells = frame ? screen_cells(frame, false, &length) : NULL;
    FILE *f = cells ? fopen(w->options->dump, "wb") : NULL;
    const bool ok = f && fwrite(cells, 1, length, f) == length;
    free(cells);
    if ((!f || !fclose(f)) && ok) return 0;
    fprintf(stderr, "scene_json: cannot write %s\n", w->options->dump);
    return 1;
}

int scene_watch(const SceneWatch *options)
{
    static const ArgandComponentOps ops = {.measure = view_measure, .layout = view_layout, .paint = view_paint, .event = view_event};
    ArgandPosixTerminalReport terminal;
    Watch w = {.options = options, .document = {.time_us = -1}, .now = options->hold_us < 0 ? 0 : options->hold_us, .stale = true, .size = options->size};
    int code = 2;
    if (argand_posix_terminal_probe(STDIN_FILENO, STDOUT_FILENO, NULL, &terminal) || !terminal.host_available) {
        fputs("scene_json: --watch draws on a terminal, and stdin and stdout are none\n", stderr);
        return 2;
    }
    w.seen_count = 1 + options->setup.pack_count + options->test_count;
    if (!(w.seen = calloc((size_t)w.seen_count, sizeof *w.seen))) return 1;
    for (int i = 0; i < w.seen_count; i++) {
        w.seen[i].path = i == 0 ? options->file : i <= options->setup.pack_count ? options->setup.packs[i - 1].path : options->tests[i - 1 - options->setup.pack_count];
        w.seen[i].last = w.seen[i].taken = content(w.seen[i].path);
        if (w.seen[i].last) continue;
        fprintf(stderr, "scene_json: cannot read %s\n", w.seen[i].path);
        free(w.seen);
        return 2;
    }
    const ArgandPaintHook hook = {.user = &w, .blend = view_blend};
    if (argand_tree_create(NULL, &w.tree) || argand_tree_mount(w.tree, (ArgandNodeId){0}, &ops, &w, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &w.view) ||
        argand_tree_set_paint_hook(w.tree, w.view, &hook)) fputs("scene_json: the terminal's own tree cannot be made\n", stderr);
    else {
        /* The steps of a document can press where something stands, so the size counts before the first picture. */
        struct winsize screen;
        if (!ioctl(STDOUT_FILENO, TIOCGWINSZ, &screen)) w.size = scene_size(&w, (ArgandCellSize){screen.ws_col, screen.ws_row});
        take(&w, false);
        if (!w.wrong[0]) run_tests(&w);
        code = run(&w, terminal);
        if (options->dump && write_screen(&w) && !code) code = 1;
    }
    argand_tree_destroy(w.tree);
    argand_scene_destroy(w.scene);
    scene_document_free(&w.document);
    packs_free(w.packs, options->setup.pack_count);
    free(w.text);
    free(w.seen);
    return code;
}
