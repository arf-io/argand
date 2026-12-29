/* The sheet that changes how a piece is shown: what its pictures are drawn with, the colours it is in, and the sixteen
 * colours of a palette, each of which can be made another one with the SDK's colour picker.
 *
 * It lies over the foot of the window and the piece goes on above it, so that a choice is seen as soon as the mark is on
 * it. Escape puts everything back as it was when the sheet was opened. */
#include "look.h"

#include <argand/color_picker.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "look_own.h"

/* All the ways to draw stand below each other where the sheet leaves at least half of the window to the piece. */
enum { STYLES = ARGAND_GLYPHS_SHAPES_SEXTANTS + 1, SHEET_ROWS = STYLES + 5, SHEET_LEAST = 15, ENTRY = 25 };
enum { PART_STYLE, PART_COLORS, PART_ROLES, PARTS };
enum { HIT_SHEET = 1, HIT_STYLE, HIT_COLORS, HIT_ROLE, HIT_PAGE };

/* What the marks do to a picture, in their own characters: a person sees here whether their font has them. */
static const struct { const char *name, *marks; } styles[STYLES] = {
    [ARGAND_GLYPHS_AS_DRAWN] = {"as made", ""},
    [ARGAND_GLYPHS_CELL] = {"whole cells", "\xe2\x96\x88 \xe2\x96\x88\xe2\x96\x88"},
    [ARGAND_GLYPHS_HALF_BLOCK] = {"half blocks", "\xe2\x96\x84\xe2\x96\x80\xe2\x96\x84\xe2\x96\x88"},
    [ARGAND_GLYPHS_QUADRANT] = {"quadrants", "\xe2\x96\x97\xe2\x96\x9f\xe2\x96\x99\xe2\x96\x96"},
    [ARGAND_GLYPHS_SEXTANT] = {"sextants", "\xf0\x9f\xac\x9e\xf0\x9f\xac\xbb\xf0\x9f\xac\xba\xf0\x9f\xac\x8f"},
    [ARGAND_GLYPHS_OCTANT] = {"octants", "\xf0\x9c\xb6\x98\xf0\x9c\xb7\x95\xf0\x9c\xb7\x83\xf0\x9c\xb4\x8a"},
    [ARGAND_GLYPHS_WEDGE] = {"wedges", "\xf0\x9f\xad\x87\xf0\x9f\xad\x8a\xf0\x9f\xad\x80\xf0\x9f\xac\xbc"},
    [ARGAND_GLYPHS_BRAILLE] = {"braille", "\xe2\xa3\x80\xe2\xa3\xb4\xe2\xa3\xa6\xe2\xa3\x80"},
    [ARGAND_GLYPHS_FINEST] = {"the finest", "\xf0\x9f\xad\x87\xe2\x96\x83\xe2\x96\x9f\xf0\x9f\xac\xbb"},
    [ARGAND_GLYPHS_SHAPES] = {"shapes", "\xe2\xa0\x94\xe2\x97\xa2\xf0\x9c\xb7\x95\xf0\x9f\xad\x80"},
    [ARGAND_GLYPHS_GLOW] = {"lit braille", "\xe2\xa1\xa2\xe2\xa3\xaa\xe2\xa3\xbe\xe2\xa3\xbf"},
    [ARGAND_GLYPHS_SHADES] = {"alpha", "\xe2\x96\x91\xe2\x96\x92\xe2\x97\xa2\xe2\x96\x93"},
    [ARGAND_GLYPHS_SHAPES_SEXTANTS] = {"sextant mix", "\xe2\xa0\x94\xe2\x97\xa2\xf0\x9f\xac\xbb\xf0\x9f\xac\x8f"},
};

/* The roles of a page by what they are there for. */
static const char *const role_names[ARGAND_PAGE_ROLES] = {
    "ground", "panel", "raised", "line", "faint", "dim", "text", "bright", "first", "second", "third", "fourth", "fifth", "good", "warn", "bad"};

typedef struct LookState { Look look; LookOwn own; } LookState;

struct LookSheet {
    ArgandTree *tree;
    ArgandNodeId node;
    LookHost host;
    const ExhibitSpec *spec;
    bool open, dressed;             /* dressed: the node takes input, as it does while the sheet is open */
    bool dirty, few_colors;
    ArgandKitSpring rise;
    ArgandTimeUs now;
    ArgandCellSize size;
    ArgandKitHits hits;
    int part, role;
    int style_top;                  /* the first way to draw in sight, where they do not all have room */
    int style_seen;                 /* the one it was last put in sight for */
    Look look;
    size_t colors;                  /* the index of look.colors */
    LookState before, untouched;    /* when the sheet was opened; when the picker was */
    ArgandColorPicker *picker;
    ArgandCellRect picker_at;
    char said[120];                 /* a line in place of the keys, until the next event */
    bool refused;
};

/* ---- what is chosen --------------------------------------------------- */

static ArgandPagePalette page_of(const LookSheet *sheet)
{
    LookColors colors;
    ArgandPagePalette page = {0};
    if (!look_colors(sheet->colors, &colors) || colors.as_made) (void)argand_page_palette_get((size_t)sheet->spec->story, &page);
    else page = colors.page;
    return page;
}

static void show(LookSheet *sheet)
{
    sheet->dirty = true;
    sheet->host.show(sheet->host.user, &sheet->look);
}

static void choose_style(LookSheet *sheet, int style)
{
    style = style < 0 ? 0 : style >= STYLES ? STYLES - 1 : style;
    if ((int)sheet->look.style == style) return;
    sheet->look.style = (ArgandGlyphStyle)style;
    show(sheet);
}

static void choose_colors(LookSheet *sheet, long index)
{
    LookColors colors;
    const long last = (long)look_count() - 1;
    index = index < 0 ? 0 : index > last ? last : index;
    if ((size_t)index == sheet->colors || !look_colors((size_t)index, &colors)) return;
    sheet->colors = (size_t)index;
    (void)snprintf(sheet->look.colors, sizeof sheet->look.colors, "%s", colors.key);
    show(sheet);
}

static LookState state_of(const LookSheet *sheet) { return (LookState){sheet->look, *looks_own()}; }

static void go_back(LookSheet *sheet, const LookState *to)
{
    LookColors colors;
    *looks_own() = to->own;
    sheet->look = to->look;
    (void)look_find(sheet->look.colors, &colors, &sheet->colors);
    show(sheet);
}

static void close_sheet(LookSheet *sheet, bool keep)
{
    if (!keep) go_back(sheet, &sheet->before);
    argand_color_picker_destroy(sheet->picker);
    sheet->picker = NULL;
    sheet->open = false;
    sheet->dirty = true;
    argand_kit_spring_to(&sheet->rise, 0.0, sheet->now);
    if (keep && (memcmp(&sheet->before.own, looks_own(), sizeof sheet->before.own) || sheet->before.look.style != sheet->look.style ||
                 strcmp(sheet->before.look.colors, sheet->look.colors)))
        looks_keep(sheet->spec->id, &sheet->look);
    sheet->host.closed(sheet->host.user);
}

static void say(LookSheet *sheet, bool refused, const char *words)
{
    (void)snprintf(sheet->said, sizeof sheet->said, "%s", words);
    sheet->refused = refused;
}

/* ---- a colour of one's own -------------------------------------------- */

/* The story of one's own that is shown; a new one with the colours that are, where another palette is. */
static LookStory *own_story(LookSheet *sheet)
{
    LookOwn *own = looks_own();
    LookColors colors;
    (void)look_colors(sheet->colors, &colors);
    for (int i = 0; i < own->count; ++i) if (colors.own && own->stories[i].number == colors.own) return &own->stories[i];
    if (own->count == LOOK_OWN) return NULL;
    LookStory *story = &own->stories[own->count];
    const ArgandPagePalette page = page_of(sheet);
    memcpy(story->roles, page.roles, sizeof story->roles);
    story->number = 1;
    for (int i = 0; i < own->count; ++i) if (own->stories[i].number >= story->number) story->number = own->stories[i].number + 1;
    ++own->count;
    (void)snprintf(sheet->look.colors, sizeof sheet->look.colors, "own:%d", story->number);
    (void)look_find(sheet->look.colors, &colors, &sheet->colors);
    return story;
}

/* One column of it at the side of a small window, all of it in a large one: what is to the right shows the piece. */
static bool wide(const LookSheet *sheet) { return sheet->size.columns >= 116; }

static bool dress_picker(LookSheet *sheet, const ArgandColor *color)
{
    const ArgandPagePalette page = argand_kit_story_page();
    char title[64];
    (void)snprintf(title, sizeof title, "%s", role_names[sheet->role]);
    const char *words[ARGAND_COLOR_WORDS] = {[ARGAND_COLOR_WORD_TITLE] = "COLOUR", [ARGAND_COLOR_WORD_FEWER] = "this terminal shows fewer colours\nfewer colours here",
                                             [ARGAND_COLOR_WORD_NEIGHBORS] = "neighbours\nnear", [ARGAND_COLOR_WORD_COLORS_OF] = "The colours of"};
    const ArgandColorPickerOptions options = {
        .form = wide(sheet) ? ARGAND_COLOR_PICKER_SHEET : ARGAND_COLOR_PICKER_COLUMN, .page = &page, .dialog = true, .opaque = true,
        .palette_sets = ARGAND_COLOR_PICKER_PAGES | ARGAND_COLOR_PICKER_SHIPPED, .few_colors = !argand_kit_app_truecolor(), .title = title, .words = words};
    sheet->few_colors = options.few_colors;
    return (sheet->picker ? argand_color_picker_configure(sheet->picker, &options) : argand_color_picker_create(NULL, &options, *color, &sheet->picker)) == ARGAND_RESULT_OK;
}

static void open_picker(LookSheet *sheet)
{
    const LookOwn *own = looks_own();
    LookColors colors;
    (void)look_colors(sheet->colors, &colors);
    if (!colors.own && own->count == LOOK_OWN) { say(sheet, true, "There are sixteen of yours, which is all there is room for. Delete takes one away."); return; }
    ArgandColor color;
    const ArgandPagePalette page = page_of(sheet);
    if (argand_color_convert(argand_color_from_rgba(page.roles[sheet->role]), ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &color) != ARGAND_RESULT_OK) return;
    sheet->untouched = state_of(sheet);
    if (!dress_picker(sheet, &color)) say(sheet, true, "There is no room in memory for the colour picker.");
}

static void picked(LookSheet *sheet, const ArgandColorPickerReply *answer)
{
    const uint32_t changes = answer->changes;
    if (changes & ARGAND_COLOR_PICKER_LEFT) go_back(sheet, &sheet->untouched);
    else if (changes & ARGAND_COLOR_PICKER_CHANGED) {
        ArgandRgba color;
        LookStory *story = own_story(sheet);
        if (story && argand_color_to_rgba(argand_color_picker_color(sheet->picker), ARGAND_GAMUT_CLIP, &color) == ARGAND_RESULT_OK) {
            color.alpha = 255;
            story->roles[sheet->role] = color;
            show(sheet);
        }
    }
    if (changes & ARGAND_COLOR_PICKER_COPIED) (void)argand_kit_app_copy(answer->text.data, answer->text.count);
    if (changes & (ARGAND_COLOR_PICKER_LEFT | ARGAND_COLOR_PICKER_KEPT)) {
        argand_color_picker_destroy(sheet->picker);
        sheet->picker = NULL;
    }
}

static void take_away(LookSheet *sheet)
{
    LookOwn *own = looks_own();
    LookColors colors;
    (void)look_colors(sheet->colors, &colors);
    if (!colors.own) { say(sheet, true, "Delete takes away one of yours, and this one is not."); return; }
    for (int i = 0; i < own->count; ++i)
        if (own->stories[i].number == colors.own) {
            memmove(&own->stories[i], &own->stories[i + 1], (size_t)(own->count - i - 1) * sizeof *own->stories);
            --own->count;
            break;
        }
    sheet->colors = 0;
    sheet->look.colors[0] = 0;
    show(sheet);
    say(sheet, false, "Yours is gone. Escape brings it back.");
}

/* ---- where everything stands ------------------------------------------ */

/* across and down: how many colours stand beside each other and how many below each other; entry: the columns of one. */
typedef struct Places { int y, w, h, styles, colors, roles, across, down, entry, role_w; } Places;

static Places places_of(const LookSheet *sheet)
{
    const int w = (int)sheet->size.columns, h = (int)sheet->size.rows;
    const int tall = h / 2 < SHEET_LEAST ? SHEET_LEAST : h / 2 > SHEET_ROWS ? SHEET_ROWS : h / 2;
    Places p = {.w = w < 8 ? 8 : w, .h = tall > h ? h : tall};
    p.y = h - p.h;
    p.styles = 2;
    p.role_w = w >= 112 ? 19 : 11;
    p.roles = p.w - 3 - 2 * p.role_w;
    p.colors = p.styles + 21;
    p.across = (p.roles - 2 - p.colors) / ENTRY;
    if (p.across < 1) p.across = 1;
    p.entry = (p.roles - 2 - p.colors) / p.across;
    if (p.entry > ENTRY + 7) p.entry = ENTRY + 7;
    p.down = p.h - 5 < 1 ? 1 : p.h - 5;
    return p;
}

/* ---- input ------------------------------------------------------------ */

/* To the next one whose name begins with what is typed. */
static void find_letter(LookSheet *sheet, uint32_t letter)
{
    const size_t count = look_count();
    LookColors colors;
    if (letter >= 'A' && letter <= 'Z') letter += 'a' - 'A';
    for (size_t i = 1; i < count; ++i) {
        const size_t index = (sheet->colors + i) % count;
        if (!look_colors(index, &colors)) continue;
        uint32_t first = (uint8_t)colors.name[0];
        if (first >= 'A' && first <= 'Z') first += 'a' - 'A';
        if (first == letter) { choose_colors(sheet, (long)index); return; }
    }
}

static void move(LookSheet *sheet, int dx, int dy)
{
    const Places p = places_of(sheet);
    if (sheet->part == PART_STYLE) {
        if (dx > 0) sheet->part = PART_COLORS;
        else if (dy) choose_style(sheet, (int)sheet->look.style + dy);
    } else if (sheet->part == PART_COLORS) {
        const int column = (int)sheet->colors / p.down % p.across;
        if (dy) choose_colors(sheet, (long)sheet->colors + dy);
        else if (dx < 0 && !column) sheet->part = PART_STYLE;
        else if (dx > 0 && (column == p.across - 1 || sheet->colors / (size_t)p.down == (look_count() - 1) / (size_t)p.down)) sheet->part = PART_ROLES;
        else choose_colors(sheet, (long)sheet->colors + dx * p.down);
    } else {
        const int half = ARGAND_PAGE_ROLES / 2;
        if (dx < 0 && sheet->role < half) sheet->part = PART_COLORS;
        else if (dx > 0 && sheet->role >= half) return;
        else if (dx) sheet->role += dx * half;
        else if (sheet->role + dy >= 0 && sheet->role + dy < ARGAND_PAGE_ROLES) sheet->role += dy;
    }
}

static bool key_down(LookSheet *sheet, const ArgandKeyInput *key)
{
    const uint32_t code = key->key, chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    const Places p = places_of(sheet);
    if ((key->modifiers & ARGAND_MOD_CONTROL) && (code == 'q' || code == 'c')) { close_sheet(sheet, true); argand_kit_app_quit(); return true; }
    if (key->modifiers & chord) return true;
    switch (code) {
    case ARGAND_KEY_ESCAPE: close_sheet(sheet, false); break;
    case ARGAND_KEY_F4: close_sheet(sheet, true); break;
    case ARGAND_KEY_ENTER: case ' ':
        if (sheet->part == PART_ROLES) open_picker(sheet);
        else if (code == ARGAND_KEY_ENTER) close_sheet(sheet, true);
        break;
    case ARGAND_KEY_LEFT: move(sheet, -1, 0); break;
    case ARGAND_KEY_RIGHT: move(sheet, 1, 0); break;
    case ARGAND_KEY_UP: move(sheet, 0, -1); break;
    case ARGAND_KEY_DOWN: move(sheet, 0, 1); break;
    case ARGAND_KEY_TAB: sheet->part = (sheet->part + (key->modifiers & ARGAND_MOD_SHIFT ? PARTS - 1 : 1)) % PARTS; break;
    case ARGAND_KEY_PAGE_UP: if (sheet->part == PART_COLORS) choose_colors(sheet, (long)sheet->colors - p.across * p.down); break;
    case ARGAND_KEY_PAGE_DOWN: if (sheet->part == PART_COLORS) choose_colors(sheet, (long)sheet->colors + p.across * p.down); break;
    case ARGAND_KEY_HOME: if (sheet->part == PART_STYLE) choose_style(sheet, 0); else if (sheet->part == PART_COLORS) choose_colors(sheet, 0); else sheet->role = 0; break;
    case ARGAND_KEY_END: if (sheet->part == PART_STYLE) choose_style(sheet, STYLES); else if (sheet->part == PART_COLORS) choose_colors(sheet, (long)look_count()); else sheet->role = ARGAND_PAGE_ROLES - 1; break;
    case ARGAND_KEY_DELETE: case ARGAND_KEY_BACKSPACE: take_away(sheet); break;
    default: if (code > ' ' && code < 0x7f) { sheet->part = PART_COLORS; find_letter(sheet, code); } break;
    }
    return true;
}

static void pointer_down(LookSheet *sheet, ArgandCellPoint at)
{
    const ArgandKitHit *hit = argand_kit_hits_at(&sheet->hits, at.x, at.y);
    /* Beside the sheet: done with it. */
    if (!hit) { close_sheet(sheet, true); return; }
    const Places p = places_of(sheet);
    if (hit->id == HIT_STYLE) { sheet->part = PART_STYLE; choose_style(sheet, hit->data); }
    else if (hit->id == HIT_COLORS) { sheet->part = PART_COLORS; choose_colors(sheet, hit->data); }
    else if (hit->id == HIT_PAGE) { sheet->part = PART_COLORS; choose_colors(sheet, (long)sheet->colors + hit->data * p.across * p.down); }
    else if (hit->id == HIT_ROLE) { sheet->part = PART_ROLES; sheet->role = hit->data; open_picker(sheet); }
}

void look_sheet_event(LookSheet *sheet, const ArgandEvent *event, const ArgandCellPoint *at, ArgandEventReply *reply)
{
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    /* An empty paste is the question whether words are typed here: only into the picker. */
    reply->consume = sheet->picker || event->kind != ARGAND_EVENT_PASTE || event->data.text.count;
    if (sheet->picker) {
        ArgandColorPickerReply answer;
        if (look_key(event)) {      /* both at once */
            argand_color_picker_destroy(sheet->picker);
            sheet->picker = NULL;
            close_sheet(sheet, true);
            return;
        }
        if (argand_kit_key_pastes(event) || argand_kit_event_asks(event)) {     /* left to the host, which pastes */
            reply->consume = !argand_kit_key_pastes(event) && argand_color_picker_typing(sheet->picker, NULL);
            return;
        }
        if (argand_color_picker_event(sheet->picker, event, at, &answer) != ARGAND_RESULT_OK) return;
        if (answer.changes & ARGAND_COLOR_PICKER_COPIED) (void)argand_kit_app_copy(answer.text.data, answer.text.count);
        /* A key whose character is wanted comes again as text; the rest ends here. */
        if (event->kind == ARGAND_EVENT_KEY) reply->consume = answer.consume;
        reply->capture = answer.capture;
        if (answer.paint) sheet->dirty = true;
        picked(sheet, &answer);
        return;
    }
    if (event->kind == ARGAND_EVENT_KEY ? event->data.key.state != ARGAND_KEY_RELEASE : event->kind == ARGAND_EVENT_POINTER_DOWN || event->kind == ARGAND_EVENT_WHEEL) {
        sheet->said[0] = 0;
        sheet->dirty = true;
    }
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE) (void)key_down(sheet, &event->data.key);
    else if (event->kind == ARGAND_EVENT_POINTER_DOWN && at) pointer_down(sheet, *at);
    else if (event->kind == ARGAND_EVENT_WHEEL && at) {
        const Places p = places_of(sheet);
        const int by = event->data.wheel.dy > 0 ? 1 : event->data.wheel.dy < 0 ? -1 : 0;
        if (at->x >= p.colors && at->x < p.roles) choose_colors(sheet, (long)sheet->colors + by);
        else if (at->x < p.colors) choose_style(sheet, (int)sheet->look.style + by);
    }
}

bool look_key(const ArgandEvent *event)
{
    const uint32_t chord = ARGAND_MOD_ALT | ARGAND_MOD_CONTROL | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META;
    return event->kind == ARGAND_EVENT_KEY && event->data.key.key == ARGAND_KEY_F4 && event->data.key.state == ARGAND_KEY_PRESS && !(event->data.key.modifiers & chord);
}

/* ---- painting --------------------------------------------------------- */

static void swatch(const ArgandKitInk *ink, int x, int y, int w, ArgandRgba color) { argand_kit_fill(ink, x, y, w, 1, color); }

/* A row that can be chosen: the mark, its words, and the ground under the one that is. */
static void row(const ArgandKitInk *ink, int x, int y, int w, bool chosen, bool here, const char *words, ArgandRgba color, int max)
{
    const ArgandKitStory *s = argand_kit_now();
    if (chosen) argand_kit_fill(ink, x, y, w, 1, here ? argand_kit_mix(s->raised, s->b, 0.22) : s->raised);
    if (chosen) argand_kit_text(ink, x, y, here ? "\xe2\x9d\xaf" : "\xc2\xb7", here ? s->bright : s->dim);
    const ArgandKitType type = {.fg = chosen ? s->bright : color, .max = max};
    argand_kit_type(ink, x + 2, y, words, &type);
}

static void paint_styles(LookSheet *sheet, const ArgandKitInk *ink, const Places *p, int y)
{
    const ArgandKitStory *s = argand_kit_now();
    const int chosen = (int)sheet->look.style, shown = p->down < STYLES ? p->down : STYLES;
    if (sheet->style_seen != chosen + 1) {
        if (sheet->style_top > chosen) sheet->style_top = chosen;
        if (sheet->style_top < chosen - shown + 1) sheet->style_top = chosen - shown + 1;
        sheet->style_seen = chosen + 1;
    }
    if (sheet->style_top > STYLES - shown) sheet->style_top = STYLES - shown;
    argand_kit_text(ink, p->styles, y, "DRAWN WITH", sheet->part == PART_STYLE ? s->bright : s->dim);
    if (shown < STYLES) argand_kit_textf(ink, p->styles + 11, y, s->dim, "%d of %d", chosen + 1, STYLES);
    for (int i = 0; i < STYLES; ++i) {
        const int at = i - sheet->style_top;
        if (!argand_kit_hits_row(&sheet->hits, 0, &sheet->style_top, y + 1 + at, y + 1, shown)) continue;
        row(ink, p->styles, y + 1 + at, 19, i == chosen, sheet->part == PART_STYLE, styles[i].name, s->text, 11);
        argand_kit_text(ink, p->styles + 14, y + 1 + at, styles[i].marks, i == chosen ? s->bright : s->b);
        argand_kit_hits_add(&sheet->hits, ink, p->styles, y + 1 + at, 19, 1, HIT_STYLE, i);
    }
}

static void paint_colors(LookSheet *sheet, const ArgandKitInk *ink, const Places *p, int y)
{
    static const ArgandPageRole sample[] = {ARGAND_PAGE_A, ARGAND_PAGE_B, ARGAND_PAGE_C, ARGAND_PAGE_D, ARGAND_PAGE_E};
    const ArgandKitStory *s = argand_kit_now();
    const bool here = sheet->part == PART_COLORS;
    const size_t page = (size_t)(p->across * p->down), first = sheet->colors / page * page, count = look_count();
    argand_kit_hits_section(&sheet->hits, STYLES);
    argand_kit_text(ink, p->colors, y, "COLOURS", here ? s->bright : s->dim);
    if (count > page) {
        char where[40];
        (void)snprintf(where, sizeof where, "\xe2\x80\xb9 %zu of %zu \xe2\x80\xba", first / page + 1, (count + page - 1) / page);
        const int x = p->colors + p->across * p->entry - 2 - argand_kit_measure(where, 0), n = argand_kit_measure(where, 0);
        if (x > p->colors + 14) {
            argand_kit_text(ink, x, y, where, s->dim);
            argand_kit_hits_add(&sheet->hits, ink, x, y, n / 2, 1, HIT_PAGE, -1);
            argand_kit_hits_add(&sheet->hits, ink, x + n / 2, y, n - n / 2, 1, HIT_PAGE, 1);
        }
    }
    for (size_t i = first; i < first + page && i < count; ++i) {
        LookColors colors;
        if (!look_colors(i, &colors)) continue;
        if (colors.as_made) (void)argand_page_palette_get((size_t)sheet->spec->story, &colors.page);
        const int x = p->colors + (int)(i - first) / p->down * p->entry, at = y + 1 + (int)(i - first) % p->down;
        const int room = p->entry - 2;
        row(ink, x, at, room, i == sheet->colors, here, colors.name, colors.own ? s->c : i && i <= argand_page_palette_count() ? s->text : s->dim, room - 10);
        swatch(ink, x + room - 7, at, 7, colors.page.roles[ARGAND_PAGE_INK]);
        for (int k = 0; k < 5; ++k) swatch(ink, x + room - 6 + k, at, 1, colors.page.roles[sample[k]]);
        argand_kit_hits_add(&sheet->hits, ink, x, at, room, 1, HIT_COLORS, (int)i);
    }
}

static void paint_roles(LookSheet *sheet, const ArgandKitInk *ink, const Places *p, int y)
{
    const ArgandKitStory *s = argand_kit_now();
    const bool here = sheet->part == PART_ROLES;
    const ArgandPagePalette page = page_of(sheet);
    LookColors colors;
    (void)look_colors(sheet->colors, &colors);
    argand_kit_hits_section(&sheet->hits, STYLES + 1);
    argand_kit_text(ink, p->roles + 1, y, colors.own ? "YOURS" : "MAKE IT YOURS", here ? s->bright : s->dim);
    for (int i = 0; i < ARGAND_PAGE_ROLES; ++i) {
        const int half = ARGAND_PAGE_ROLES / 2, x = p->roles + i / half * (p->role_w + 1), at = y + 1 + i % half;
        const bool chosen = here && sheet->role == i;
        if (i % half >= p->down) continue;
        if (chosen) argand_kit_fill(ink, x, at, p->role_w, 1, argand_kit_mix(s->raised, s->b, 0.22));
        swatch(ink, x + 1, at, 2, page.roles[i]);
        argand_kit_text(ink, x + 4, at, role_names[i], chosen ? s->bright : s->text);
        if (p->role_w >= 19) argand_kit_textf(ink, x + 11, at, chosen ? s->text : s->dim, "#%02x%02x%02x", page.roles[i].red, page.roles[i].green, page.roles[i].blue);
        argand_kit_hits_add(&sheet->hits, ink, x, at, p->role_w, 1, HIT_ROLE, i);
    }
}

static const char *fitting(const char *const *hints, int count, int room)
{
    for (int i = 0; i < count; ++i) if (argand_kit_measure(hints[i], 0) <= room) return hints[i];
    return "";
}

static void paint_sheet(LookSheet *sheet, const ArgandKitInk *ink, double rise)
{
    const ArgandKitStory *s = argand_kit_now();
    Places p = places_of(sheet);
    p.y += (int)(p.h * (1.0 - argand_kit_smooth(rise)) + 0.5);
    argand_kit_clear(ink, 0, p.y, p.w, p.h, s->deep);
    const ArgandKitFrame frame = {.line = s->line, .line_to = argand_kit_mix(s->line, s->c, 0.5)};
    argand_kit_frame(ink, 0, p.y, p.w, p.h + 1, &frame);
    argand_kit_hits_alone(&sheet->hits, ink);
    argand_kit_hits_area(&sheet->hits, ink, 0, p.y, p.w, p.h, HIT_SHEET, 0);
    int x = 2 + argand_kit_spaced(ink, 2, p.y + 1, "LOOK", s->c) + 3;
    /* Enter on one of the sixteen opens it, so there it is the key the sheet was opened with. */
    static const char *const ways[2][3] = {{"enter: keep it    esc: as it was", "enter: keep    esc: undo", "esc: undo"},
                                           {"f4: keep it    esc: as it was", "f4: keep    esc: undo", "esc: undo"}};
    const char *const way = fitting(ways[sheet->part == PART_ROLES], 3, p.w - x - 22);
    argand_kit_text(ink, p.w - 2 - argand_kit_measure(way, 0), p.y + 1, way, s->dim);
    const ArgandKitType title = {.fg = s->dim, .max = p.w - x - 4 - argand_kit_measure(way, 0)};
    argand_kit_type(ink, x, p.y + 1, sheet->spec->title, &title);
    paint_styles(sheet, ink, &p, p.y + 3);
    paint_colors(sheet, ink, &p, p.y + 3);
    paint_roles(sheet, ink, &p, p.y + 3);
    LookColors colors;
    (void)look_colors(sheet->colors, &colors);
    static const char *const style_keys[] = {"up and down: another way to draw it \xc2\xb7 right: the colours", "up and down: another way to draw it", "up and down"};
    static const char *const color_keys[] = {"\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93: other colours \xc2\xb7 a letter: the next name that begins with it \xc2\xb7 tab: the next part",
                                             "\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93: other colours \xc2\xb7 a letter: the next name with it", "\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93: other colours"};
    static const char *const own_keys[] = {"\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93: other colours \xc2\xb7 delete: take these of yours away \xc2\xb7 tab: change one of them",
                                           "\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93: other colours \xc2\xb7 delete: take these away", "delete: take these away"};
    static const char *const role_keys[] = {"\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93 choose \xc2\xb7 enter: another colour for it, kept as one of yours",
                                            "\xe2\x86\x90 \xe2\x86\x92 \xe2\x86\x91 \xe2\x86\x93 choose \xc2\xb7 enter: another colour", "enter: another colour"};
    const char *const *keys = sheet->part == PART_STYLE ? style_keys : sheet->part == PART_ROLES ? role_keys : colors.own ? own_keys : color_keys;
    const ArgandKitType type = {.fg = sheet->said[0] ? sheet->refused ? s->bad : s->text : s->dim, .max = p.w - 4};
    const char *const line = sheet->said[0] ? sheet->said : fitting(keys, 3, p.w - 4);
    argand_kit_type(ink, 2, p.y + p.h - 1, line, &type);
    argand_kit_hits_section(&sheet->hits, STYLES + 2);
    argand_kit_key_hints(&sheet->hits, ink, p.w - 2 - argand_kit_measure(way, 0), p.y + 1, way);
    if (!sheet->said[0]) argand_kit_key_hints(&sheet->hits, ink, 2, p.y + p.h - 1, line);
}

static ArgandResult sheet_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    LookSheet *sheet = (LookSheet *)state;
    const ArgandKitInk ink = argand_kit_ink(paint, assigned);
    const double rise = argand_kit_clamp(argand_kit_spring_at(&sheet->rise, sheet->now), 0.0, 1.0);
    sheet->size = assigned;
    argand_kit_hits_clear(&sheet->hits);
    if (!sheet->spec || (!sheet->open && rise < 0.01)) return ARGAND_RESULT_OK;
    if (!sheet->picker) { paint_sheet(sheet, &ink, rise); return ARGAND_RESULT_OK; }
    const ArgandPagePalette page = argand_kit_story_page();
    ArgandResult result = argand_color_picker_set_page(sheet->picker, &page);
    const ArgandCellSize want = argand_color_picker_preferred(sheet->picker);
    const uint32_t w = want.columns < assigned.columns ? want.columns : assigned.columns, h = want.rows < assigned.rows ? want.rows : assigned.rows;
    sheet->picker_at = (ArgandCellRect){{wide(sheet) ? 1 : 0, (int32_t)(assigned.rows - h)}, {w, h}};
    if (result == ARGAND_RESULT_OK) result = argand_color_picker_paint(sheet->picker, paint, sheet->picker_at, true);
    return result;
}

/* ---- the component ---------------------------------------------------- */

static ArgandResult sheet_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 120, constraints.rows.bounded ? constraints.rows.max : 36};
    return ARGAND_RESULT_OK;
}
static ArgandResult sheet_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}
static ArgandResult sheet_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    LookSheet *sheet = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET || !sheet->open) return ARGAND_RESULT_OK;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at);
    look_sheet_event(sheet, event, positioned ? &at : NULL, reply);
    return ARGAND_RESULT_OK;
}
static const ArgandComponentOps sheet_ops = {.measure = sheet_measure, .layout = sheet_layout, .paint = sheet_paint, .event = sheet_event};

LookSheet *look_sheet_mount(ArgandTree *tree, ArgandNodeId shell, const LookHost *host)
{
    LookSheet *sheet = calloc(1, sizeof *sheet);
    if (!sheet) return NULL;
    sheet->tree = tree;
    sheet->host = *host;
    argand_kit_spring_set(&sheet->rise, 0.0, 0.09, 0);
    if (argand_tree_mount(tree, shell, &sheet_ops, sheet, (ArgandMountOptions){false, false, false}, &sheet->node) == ARGAND_RESULT_OK &&
        argand_tree_set_focus_reveal(tree, sheet->node, argand_kit_hits_reveal, &sheet->hits) == ARGAND_RESULT_OK) return sheet;
    free(sheet);
    return NULL;
}

void look_sheet_free(LookSheet *sheet)
{
    if (sheet) argand_color_picker_destroy(sheet->picker);
    free(sheet);
}

void look_sheet_open(LookSheet *sheet, const ExhibitSpec *spec, const Look *look, ArgandTimeUs now)
{
    LookColors colors;
    sheet->spec = spec;
    sheet->look = *look;
    if (!look_find(look->colors, &colors, &sheet->colors)) sheet->look.colors[0] = 0;
    sheet->before = state_of(sheet);
    sheet->part = PART_COLORS;
    sheet->role = ARGAND_PAGE_A;
    sheet->said[0] = 0;
    if (looks_unread()) say(sheet, true, "looks.json cannot be read, so what you choose is not kept. The file stays as it is.");
    sheet->open = sheet->dirty = true;
    sheet->now = now;
    argand_kit_spring_to(&sheet->rise, 1.0, now);
}

bool look_sheet_is_open(const LookSheet *sheet) { return sheet && sheet->open; }

void look_sheet_update(LookSheet *sheet, ArgandTimeUs now, ArgandCellSize size)
{
    sheet->now = now;
    if (sheet->open != sheet->dressed) {
        (void)argand_tree_set_mount_options(sheet->tree, sheet->node, (ArgandMountOptions){sheet->open, sheet->open, sheet->open});
        sheet->dressed = sheet->open;
        sheet->dirty = true;
    }
    const bool resized = size.columns != sheet->size.columns || size.rows != sheet->size.rows;
    if (sheet->open) {
        const ArgandNodeId focus = argand_tree_focus(sheet->tree);
        if (focus.slot != sheet->node.slot || focus.generation != sheet->node.generation) (void)argand_tree_set_focus(sheet->tree, sheet->node);
        if (sheet->picker && (resized || sheet->few_colors != !argand_kit_app_truecolor())) { sheet->size = size; (void)dress_picker(sheet, NULL); sheet->dirty = true; }
    }
    if (sheet->dirty || resized || argand_kit_spring_moving(&sheet->rise, now) || (sheet->open && argand_kit_story_fading()))
        (void)argand_tree_invalidate(sheet->tree, sheet->node, ARGAND_INVALIDATE_PAINT);
    sheet->dirty = false;
}
