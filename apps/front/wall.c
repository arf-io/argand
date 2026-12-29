/* The front's wall in a terminal or a window: two of the Gallery's Featured
 * exhibits (ExhibitSpec), running in this program's own cells at the size of a
 * real terminal. Which two is drawn by lot when it opens, and every so often
 * one of them gives its place to another. */
#include "front.h"

#include "exhibit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { HIT_PANE = HIT_VIEW };
/* A pane holds a whole screen: an exhibit is made for 72 x 22 and more, and the frame takes one cell on each side. */
enum { MAX_PANES = 2, PANE_W = 74, PANE_H = 24, PANE_MAX_W = 110, PANE_MAX_H = 36, MAX_FEATURED = 64 };
static const ArgandTimeUs PANE_STAYS_US = 24000000, PANE_FADES_US = 700000;

static struct {
    ArgandKitSpring lift[MAX_PANES];
    Exhibit exhibits[MAX_PANES];
    ArgandTimeUs pane_since[MAX_PANES], pane_until[MAX_PANES];  /* when it came, and when it goes (0: it stays) */
    size_t featured[MAX_FEATURED];                              /* every Featured exhibit, in the order they are shown */
    int featured_count, featured_next, turn;
    int exhibit_total, panes;
} wall;

/* ---- layout ---------------------------------------------------------- */

typedef struct Layout {
    int w, h;
    int mark_x, mark_y, mark_w, mark_h;     /* the wordmark, in cells */
    int line_y;
    int panes, per_row, pane_w, pane_h, pane_y, pane_gap;
} Layout;

static Layout layout(int w, int h, int available)
{
    Layout l = {.w = w, .h = h};
    l.mark_w = w - 16;
    if (l.mark_w > 208) l.mark_w = 208;
    if (l.mark_w < 24) l.mark_w = w - 4;
    l.mark_h = l.mark_w / 13;
    if (l.mark_h < 4) l.mark_h = 4;
    if (l.mark_h > 15) l.mark_h = 15;
    if (l.mark_h > h / 5 && h >= 20) l.mark_h = h / 5;
    l.mark_x = (w - l.mark_w) / 2;
    l.pane_gap = 4;
    l.per_row = (w - 6 + l.pane_gap) / (PANE_W + l.pane_gap);
    if (l.per_row > MAX_PANES) l.per_row = MAX_PANES;
    if (l.per_row < 1 && w >= 44) l.per_row = 1;
    l.pane_w = l.per_row ? (w - 6 - (l.per_row - 1) * l.pane_gap) / l.per_row : PANE_W;
    if (l.pane_w > PANE_MAX_W) l.pane_w = PANE_MAX_W;
    l.pane_h = PANE_H;
    /* The wordmark, three rows of type, then rows of panes with their
     * captions, stacked and centred. A wide window puts the panes side by
     * side; a tall narrow one stacks them; a short one gives them up. */
    const int above = l.mark_h + 2 + 3 + 3, room = h - 6 - above;
    int rows = l.per_row > 0 ? room / (l.pane_h + 3) : 0;
    if (rows < 1 && l.per_row > 0 && room >= 12 + 3) { rows = 1; l.pane_h = room - 3; }
    if (rows == 1) l.pane_h = room - 3 > PANE_MAX_H ? PANE_MAX_H : room - 3;
    l.panes = l.per_row * rows;
    if (l.panes > MAX_PANES) l.panes = MAX_PANES;
    if (l.panes > available) l.panes = available;
    rows = l.panes ? (l.panes + l.per_row - 1) / l.per_row : 0;
    const int stack = rows ? above + rows * (l.pane_h + 3) : l.mark_h + 2 + 3;
    l.mark_y = 3 + (h - 6 - stack) * 2 / 5;
    if (l.mark_y < 3) l.mark_y = 3;
    l.line_y = l.mark_y + l.mark_h + 2;
    l.pane_y = l.line_y + 3 + 3;
    return l;
}

/* Where pane i hangs: rows are centred, the last one too when it is short. */
static void pane_at(const Layout *l, int i, int *x, int *y)
{
    const int row = i / l->per_row, in_row = l->panes - row * l->per_row < l->per_row ? l->panes - row * l->per_row : l->per_row;
    *x = (l->w - (in_row * l->pane_w + (in_row - 1) * l->pane_gap)) / 2 + (i % l->per_row) * (l->pane_w + l->pane_gap);
    *y = l->pane_y + row * (l->pane_h + 3);
}

/* ---- painting -------------------------------------------------------- */

ArgandResult view_layout(Front *front, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)front; (void)context; (void)size;
    return ARGAND_RESULT_OK;
}

ArgandResult view_paint(Front *front, ArgandKitInk *ink)
{
    const ArgandKitStory *s = argand_kit_now();
    const int w = argand_kit_w(ink), h = argand_kit_h(ink);
    const Layout l = layout(w, h, wall.exhibit_total);
    const double t = ink->t, pen = t - FRONT_PEN_DOWN;

    if (front->pointer_in)
        argand_kit_glow(ink, argand_kit_spring_at(&front->light_x, ink->now), argand_kit_spring_at(&front->light_y, ink->now), 34.0,
                        argand_kit_mix(s->b, s->bright, 0.3), 0.18);
    if (l.mark_w > 0 && l.mark_h > 0 && !front_word(front, ink, l.mark_x, l.mark_y, l.mark_w, l.mark_h, pen)) return ARGAND_RESULT_ALLOCATION_FAILED;
    const double after = front_claim(ink, w, l.line_y, pen);
    if (after >= 1.0 && l.panes) front_notice(front, ink, w, h, l.line_y + 3);
    front_top(front, ink, w, 1);

    /* The running exhibits. */
    for (int i = 0; i < l.panes; ++i) {
        Exhibit *exhibit = &wall.exhibits[i];
        if (!exhibit->spec) continue;
        const double first = argand_kit_smooth(argand_kit_clamp((pen - 2.9 - i * 0.18) / 0.9, 0.0, 1.0));
        const double came = argand_kit_smooth(argand_kit_clamp((double)(ink->now - wall.pane_since[i]) / (double)PANE_FADES_US, 0.0, 1.0));
        const double left = wall.pane_until[i] ? argand_kit_smooth(argand_kit_clamp((double)(wall.pane_until[i] - ink->now) / (double)PANE_FADES_US, 0.0, 1.0)) : 1.0;
        /* The frame stays on the wall; what is in it fades out and the next one in. */
        const double rise = ink->still ? 1.0 : first, seen = ink->still ? 1.0 : rise * (wall.pane_since[i] ? came : 1.0) * left;
        if (rise <= 0.0) continue;
        const double lift = argand_kit_spring_at(&wall.lift[i], ink->now);
        int px, py;
        pane_at(&l, i, &px, &py);
        py += (int)floor((1.0 - rise) * 3.0 - lift + 0.5);
        argand_kit_glass(ink, px + 1, py + l.pane_h, l.pane_w, 1, argand_kit_shift(s->ink, -0.03), 0.45 * rise);
        if (exhibit->failed || !exhibit->frame) {
            argand_kit_glass(ink, px, py, l.pane_w, l.pane_h, s->deep, 0.8 * rise);
            const ArgandKitType type = {.fg = s->bad, .max = l.pane_w - 4, .align = ARGAND_KIT_CENTER};
            argand_kit_type(ink, px + 2, py + l.pane_h / 2, exhibit->failed ? exhibit->error : "opening", &type);
        } else {
            argand_kit_clear(ink, px + 1, py + 1, l.pane_w - 2, l.pane_h - 2, s->ink);
            argand_kit_blit(ink, px + 1, py + 1, l.pane_w - 2, l.pane_h - 2, exhibit->frame, seen);
        }
        const ArgandKitFrame frame = {.line = argand_kit_mix(s->ink, s->line, rise), .line_to = argand_kit_mix(s->ink, argand_kit_mix(s->line, s->b, 0.35 + 0.4 * lift), rise),
                                      .sheen = argand_kit_alpha(s->bright, (0.45 + 0.5 * lift) * rise), .sheen_at = t * 0.06 + i * 0.31, .sheen_width = 0.09};
        argand_kit_frame(ink, px, py, l.pane_w, l.pane_h, &frame);
        const ArgandKitType title = {.fg = argand_kit_alpha(argand_kit_mix(s->text, s->bright, lift), seen), .spacing = 1, .max = l.pane_w - 12};
        argand_kit_type(ink, px + 1, py + l.pane_h + 1, exhibit->spec->title, &title);
        const char *open = "open \xe2\x86\x97";
        argand_kit_text(ink, px + l.pane_w - 1 - argand_kit_measure(open, 0), py + l.pane_h + 1, open, argand_kit_alpha(argand_kit_mix(s->dim, s->c, lift), rise));
        argand_kit_hits_add(&front->hits, ink, px, py, l.pane_w, l.pane_h + 2, HIT_PANE, i);
    }

    const char *hint = w >= 110 && l.panes > 1 ? "You are looking at a terminal program. Both screens in it are running; click one to open it."
                       : w >= 96 && l.panes    ? "You are looking at a terminal program. Click the screen in it to open it."
                                               : "A terminal program, running here.";
    if (after > 0.0) argand_kit_text(ink, (w - argand_kit_measure(hint, 0)) / 2, h - 2, hint, argand_kit_alpha(s->dim, after));
    return ARGAND_RESULT_OK;
}

/* ---- input ----------------------------------------------------------- */

void view_hover(Front *front, int id, int data, ArgandTimeUs now)
{
    (void)front;
    for (int i = 0; i < MAX_PANES; ++i) argand_kit_spring_to(&wall.lift[i], id == HIT_PANE && data == i ? 1.0 : 0.0, now);
}

void view_press(Front *front, const ArgandKitHit *hit, ArgandTimeUs now)
{
    (void)front; (void)now;
    if (hit->id != HIT_PANE) return;
    char url[96];
    snprintf(url, sizeof url, "gallery/#%s", wall.exhibits[hit->data].spec->id);
    argand_kit_app_open(url);
}

bool view_key(Front *front, uint32_t key, ArgandTimeUs now)
{
    (void)front; (void)key; (void)now;
    return false;
}

/* ---- what hangs ------------------------------------------------------ */

/* The next Featured exhibit that is not on the wall, in pane i. */
static bool hang(int i, ArgandTimeUs now)
{
    for (int tried = 0; tried < wall.featured_count; ++tried) {
        const ExhibitSpec *spec = exhibit_spec(wall.featured[wall.featured_next++ % wall.featured_count]);
        bool shown = false;
        for (int k = 0; k < MAX_PANES; ++k) shown = shown || wall.exhibits[k].spec == spec;
        if (shown) continue;
        if (wall.exhibits[i].spec) exhibit_close(&wall.exhibits[i]);
        wall.exhibits[i] = (Exhibit){0};
        if (!exhibit_open(&wall.exhibits[i], spec)) continue;
        /* Nobody steps inside a pane: a room that keeps private words shows its cover. */
        wall.exhibits[i].card = true;
        wall.pane_since[i] = now;
        wall.pane_until[i] = 0;
        if (getenv("ARGAND_KIT_TRACE")) fprintf(stderr, "front: pane %d shows %s at %.1f s\n", i + 1, spec->id, (double)now / 1e6);
        return true;
    }
    return false;
}

/* One pane at a time gives its place to another exhibit, never the one under the pointer, and none
 * while somebody goes through them with Tab. */
static void turn_panes(Front *front, ArgandTimeUs now)
{
    if (argand_kit_app_reduced() || wall.featured_count <= wall.panes) return;
    for (int i = 0; i < wall.panes; ++i)
        if (wall.pane_until[i] && now >= wall.pane_until[i]) (void)hang(i, now);
    if (!wall.panes || now < NOTICE_FIRST_US) return;
    const int i = wall.turn % wall.panes;
    const ArgandTimeUs stays = PANE_STAYS_US / (ArgandTimeUs)wall.panes;
    ArgandTimeUs newest = 0;
    for (int k = 0; k < wall.panes; ++k) {
        if (wall.pane_until[k]) return;
        if (wall.pane_since[k] > newest) newest = wall.pane_since[k];
    }
    if (now - newest < stays + (newest ? 0 : NOTICE_FIRST_US) || (front->hover_id == HIT_PANE && front->pointer_in) || argand_tree_focus_by_key(front->tree)) return;
    wall.pane_until[i] = now + PANE_FADES_US;
    ++wall.turn;
}

void view_frame(Front *front, ArgandTimeUs now, ArgandCellSize size)
{
    const Layout l = layout((int)size.columns, (int)size.rows, wall.exhibit_total);
    wall.panes = l.panes;
    turn_panes(front, now);
    for (int i = 0; i < l.panes; ++i)
        exhibit_advance(&wall.exhibits[i], now, (ArgandCellSize){(uint32_t)(l.pane_w - 2), (uint32_t)(l.pane_h - 2)});
    /* The light crosses the word and the sky moves behind all of it in every picture. */
    (void)argand_tree_invalidate(front->tree, front->node, ARGAND_INVALIDATE_PAINT);
}

bool view_mount(Front *front) { (void)front; return true; }

void view_close(Front *front)
{
    (void)front;
    for (int i = 0; i < wall.exhibit_total; ++i) exhibit_close(&wall.exhibits[i]);
}

bool view_ground(Front *front) { (void)front; return false; }

bool view_open(Front *front, int *argc, char **argv)
{
    (void)front;
    /* The Featured exhibits in an order drawn by lot, or the ones asked for. */
    const char *asked = NULL;
    for (int i = 1; i + 1 < *argc; ++i)
        if (!strcmp(argv[i], "--show")) {
            asked = argv[i + 1];
            for (int k = i; k + 2 <= *argc; ++k) argv[k] = argv[k + 2];
            *argc -= 2;
            break;
        }
    for (const char *p = asked; p && *p; p += strcspn(p, ","), p += *p == ',')
        for (size_t i = 0; i < exhibit_count(); ++i)
            if (strlen(exhibit_spec(i)->id) == strcspn(p, ",") && !strncmp(exhibit_spec(i)->id, p, strcspn(p, ",")) && wall.featured_count < MAX_FEATURED)
                wall.featured[wall.featured_count++] = i;
    if (!wall.featured_count) {
        for (size_t i = 0; i < exhibit_count() && wall.featured_count < MAX_FEATURED; ++i)
            if (!exhibit_spec(i)->not_featured) wall.featured[wall.featured_count++] = i;
        struct timespec at = {0};
        (void)clock_gettime(CLOCK_REALTIME, &at);
        uint64_t lot = (uint64_t)at.tv_sec * 1000003u ^ (uint64_t)at.tv_nsec;
        for (int i = wall.featured_count - 1; i > 0; --i) {
            /* splitmix64 */
            lot += 0x9e3779b97f4a7c15u;
            uint64_t z = (lot ^ lot >> 30) * 0xbf58476d1ce4e5b9u;
            z = (z ^ z >> 27) * 0x94d049bb133111ebu;
            const int k = (int)((z ^ z >> 31) % (uint64_t)(i + 1));
            const size_t kept = wall.featured[i];
            wall.featured[i] = wall.featured[k];
            wall.featured[k] = kept;
        }
    }
    if (getenv("ARGAND_KIT_TRACE")) fprintf(stderr, "front: %d exhibits to show\n", wall.featured_count);
    for (int i = 0; i < MAX_PANES && i < wall.featured_count; ++i) {
        if (!hang(i, 0)) break;
        ++wall.exhibit_total;
    }
    for (int i = 0; i < MAX_PANES; ++i) argand_kit_spring_set(&wall.lift[i], 0.0, 0.10, 0);
    return true;
}
