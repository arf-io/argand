/* Transitions over text that is more than one code point or one column a
 * character: accents as combining marks, a line of Chinese, an emoji family
 * joined by joiners, a flag. During every window and text transition, each
 * glyph on the screen is a whole cluster of the source or the destination,
 * at its width, or one of the transition's own marks. */
#include <argand/content.h>
#include <argand/surface.h>
#include <argand/text.h>
#include <argand/text_layout.h>
#include <argand/text_transition.h>
#include <argand/window_transition.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)

#define FAMILY "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7"
#define FLAG "\xf0\x9f\x87\xaf\xf0\x9f\x87\xb5"
#define THUMB "\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbd"

enum { COLUMNS = 24, ROWS = 8, SW = 80, SH = 30, KINDS = 128 };

/* At most 24 columns each; blanks fill a shorter row. */
static const char *const source_text[ROWS] = {
    "plain letters, 24 wide..",
    "Cafe\xcc\x81 re\xcc\x81sume\xcc\x81 n\xcc\x83o e\xcc\x82\xcc\x81 ok.",
    "\xe6\xbc\xa2\xe5\xad\x97\xe3\x81\x8b\xe3\x81\xaa\xe6\xbc\xa2\xe5\xad\x97\xe3\x81\x8b\xe3\x81\xaa\xe6\xbc\xa2\xe5\xad\x97\xe3\x81\x8b\xe3\x81\xaa",
    "a" FAMILY "b" FAMILY FLAG "cd" THUMB FLAG " " FAMILY " end",
    "\xeb\xac\xb8\xec\x9e\x90 a\xcc\x8a \xeb\xac\xb8\xec\x9e\x90 a\xcc\x8a \xeb\xac\xb8\xec\x9e\x90 a\xcc\x8a \xeb\xac\xb8",
    "\xe6\xbc\xa2 \xe5\xad\x97 \xe6\xbc\xa2 \xe5\xad\x97 \xe6\xbc\xa2 \xe5\xad\x97 \xe6\xbc\xa2 \xe5\xad\x97",
    "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81" "e\xcc\x81"
        FAMILY FAMILY FAMILY FAMILY FAMILY FAMILY,
    "the last line is plain. "};
/* Repeated along every row of the screen beneath, each row starting further in. */
static const char *const under_text = "o\xcc\x88" "ver \xe4\xbb\xae\xe5\x90\x8d " "\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x9a\x80" " u\xcc\x88" "ber\xe5\xb1\xb1\xe5\xb7\x9d  ";

static const ArgandWidthPolicy widths = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO};
static const ArgandRgba ink = {220, 220, 230, 255}, paper = {30, 34, 60, 255}, backdrop = {0x10, 0x13, 0x19, 255};

typedef struct Cluster { ArgandByteView glyph; uint8_t columns; } Cluster;
typedef struct Set { Cluster item[KINDS]; size_t count; } Set;

static uint8_t columns_of(ArgandByteView glyph)
{
    ArgandGlyphMetrics metrics;
    return argand_glyph_measure(glyph, widths, &metrics) ? 0 : metrics.columns;
}

static const Cluster *find(const Set *set, ArgandByteView glyph)
{
    for (size_t i = 0; i < set->count; ++i)
        if (set->item[i].glyph.count == glyph.count && !memcmp(set->item[i].glyph.data, glyph.data, glyph.count)) return &set->item[i];
    return NULL;
}

static void add(Set *set, ArgandByteView glyph)
{
    if (find(set, glyph)) return;
    if (set->count == KINDS) exit(EXIT_FAILURE);
    set->item[set->count++] = (Cluster){glyph, columns_of(glyph)};
}

static void add_text(Set *set, const char *text)
{
    ArgandGraphemeIterator it;
    ArgandByteSpan span;
    if (argand_grapheme_iterator_init(&it, (ArgandByteView){text, strlen(text)})) exit(EXIT_FAILURE);
    bool found = true;
    while (!argand_grapheme_iterator_next(&it, &span, &found) && found) add(set, (ArgandByteView){text + span.begin, span.end - span.begin});
}

/* Write text over a row from column x, whole clusters up to end. Returns the next column. */
static int write_text(ArgandFrame *frame, const char *text, int x, int y, int end, ArgandRgba foreground, ArgandRgba background)
{
    ArgandGraphemeIterator it;
    ArgandByteSpan span;
    if (argand_grapheme_iterator_init(&it, (ArgandByteView){text, strlen(text)})) exit(EXIT_FAILURE);
    bool found = true;
    while (!argand_grapheme_iterator_next(&it, &span, &found) && found) {
        const ArgandByteView glyph = {text + span.begin, span.end - span.begin};
        const uint8_t columns = columns_of(glyph);
        if (x + columns > end) return end;
        if (x >= 0 && argand_frame_set_glyph(frame, (ArgandCellPoint){x, y}, glyph, columns, (ArgandCellStyle){.foreground = foreground, .background = background}, 0))
            exit(EXIT_FAILURE);
        x += columns;
    }
    return x;
}

static ArgandFrame *frame_of(uint32_t columns, uint32_t rows)
{
    ArgandFrame *frame = NULL;
    ArgandSurfaceView root;
    const ArgandCellSize size = {columns, rows};
    if (argand_frame_create(NULL, size, &frame) || argand_surface_root(frame, &root) ||
        argand_surface_fill(&root, (ArgandCellRect){{0, 0}, size}, backdrop, 0)) exit(EXIT_FAILURE);
    return frame;
}

static ArgandFrame *texture(void)
{
    ArgandFrame *frame = frame_of(COLUMNS, ROWS);
    for (int y = 0; y < ROWS; ++y)
        for (int x = write_text(frame, source_text[y], 0, y, COLUMNS, ink, paper); x < COLUMNS; ++x) write_text(frame, " ", x, y, COLUMNS, ink, paper);
    return frame;
}

static ArgandFrame *beneath(void)
{
    ArgandFrame *frame = frame_of(SW, SH);
    for (int y = 0; y < SH; ++y) for (int x = y % 5; x < SW;) x = write_text(frame, under_text, x, y, SW, (ArgandRgba){150, 120, 90, 255}, backdrop);
    return frame;
}

typedef struct Seen { size_t accents, wide, sequences; } Seen;

/* Every glyph is in the set, at its measured width; source counts those of the source. */
static size_t strange(const ArgandFrame *frame, const Set *allowed, const Set *source, Seen *seen, const char *what)
{
    const ArgandCellSize size = argand_frame_size(frame);
    size_t bad = 0;
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return SIZE_MAX;
            if (cell.lead.x != x || !cell.glyph.count || (cell.glyph.count == 1 && cell.glyph.data[0] == ' ')) continue;
            const Cluster *known = find(allowed, cell.glyph);
            if (!known || known->columns != cell.glyph_columns) {
                if (!bad++ && failures < 12)
                    fprintf(stderr, "%s: %d,%d holds '%.*s' (%d bytes) in %d columns\n", what, (int)x, (int)y, (int)cell.glyph.count,
                            cell.glyph.data, (int)cell.glyph.count, (int)cell.glyph_columns);
                continue;
            }
            if (!find(source, cell.glyph)) continue;
            seen->wide += cell.glyph_columns == 2;
            seen->accents += cell.glyph_columns == 1 && cell.glyph.count > 2;
            seen->sequences += cell.glyph_columns == 2 && cell.glyph.count > 4;
        }
    return bad;
}

/* ---- windows ---- */

static ArgandFrame *window_at(const char *name, ArgandWindowTransitionOptions o, double visibility)
{
    ArgandFrame *frame = beneath(), *source = texture();
    ArgandWindowTransition *t = NULL;
    ArgandSurfaceView root;
    const ArgandCellRect region = {{0, 0}, {COLUMNS, ROWS}}, viewport = {{0, 0}, {SW, SH}};
    ArgandResult r = argand_window_transition_create(NULL, name, 2030, &o, &t);
    if (!r) r = argand_surface_root(frame, &root);
    if (!r && o.geometry == ARGAND_WINDOW_GEOMETRY_TEXEL) {
        ArgandPanelSplat splat;
        r = argand_window_transition_splat(t, visibility, source, region, viewport, &splat);
        if (!r) r = argand_surface_splat_panels(&root, &splat, 1, NULL);
    } else if (!r) {
        ArgandPanelMesh mesh;
        r = argand_window_transition_mesh(t, visibility, source, region, viewport, &mesh);
        if (!r) r = argand_surface_project_meshes(&root, &mesh, 1, NULL);
    }
    argand_window_transition_destroy(t);
    argand_frame_destroy(source);
    if (r) { fprintf(stderr, "%s at %g: result %d\n", name, visibility, (int)r); ++failures; argand_frame_destroy(frame); return NULL; }
    return frame;
}

static void windows(const Set *source, const Set *allowed)
{
    static const ArgandWindowGeometry geometries[3] = {ARGAND_WINDOW_GEOMETRY_NATIVE, ARGAND_WINDOW_GEOMETRY_SOURCE, ARGAND_WINDOW_GEOMETRY_TEXEL};
    static const char *const names[3] = {"native", "source", "texel"};
    size_t frames = 0, bad = 0, with_wide = 0, with_accents = 0;
    for (int g = 0; g < 3; ++g) {
        ArgandWindowTransitionOptions o = {.geometry = geometries[g]};
        if (g == 2)
            o = (ArgandWindowTransitionOptions){.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, .position = {(SW - COLUMNS) / 2, (SH - ROWS) / 2, 0},
                                                .camera = {.position = {0, 0, 62}, .fov_degrees = 67, .far_plane = 100000,
                                                           .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL}};
        else { o.width = COLUMNS; o.height = 2 * ROWS; }
        for (size_t i = 0; i < argand_window_transition_count(); ++i) {
            ArgandWindowTransitionInfo info;
            CHECK(!argand_window_transition_info(i, &info));
            Seen during = {0};
            for (int step = 1; step <= 20; ++step) {
                char what[96];
                snprintf(what, sizeof what, "%s %s at %.2f", info.name, names[g], step / 20.0);
                ArgandFrame *frame = window_at(info.name, o, step / 20.0);
                if (!frame) continue;
                Seen seen = {0};
                bad += strange(frame, allowed, source, &seen, what) != 0;
                ++frames;
                if (step < 20) { during.wide += seen.wide; during.accents += seen.accents; during.sequences += seen.sequences; }
                argand_frame_destroy(frame);
            }
            with_wide += during.wide && during.sequences;
            with_accents += during.accents > 0;
        }
    }
    CHECK(!bad);
    CHECK(with_wide == 129 && with_accents == 129);
    printf("window transitions: %zu of %zu frames hold a broken cluster; %zu of 129 runs show wide clusters on their way, %zu accented ones\n",
           bad, frames, with_wide, with_accents);
}

/* A window held still and opaque shows its source cell for cell. */
static void window_in_place(const Set *source, const Set *allowed)
{
    Seen whole = {0};
    ArgandFrame *tex = texture();
    CHECK(!strange(tex, allowed, source, &whole, "the source"));
    argand_frame_destroy(tex);
    ArgandWindowTransitionOptions o = {.geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, .position = {(SW - COLUMNS) / 2, (SH - ROWS) / 2, 0},
                                       .camera = {.position = {0, 0, 62}, .fov_degrees = 67, .far_plane = 100000,
                                                  .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL}};
    ArgandFrame *frame = window_at("glass-dissolve", o, 1);
    Seen seen = {0};
    CHECK(frame && !strange(frame, allowed, source, &seen, "in place"));
    CHECK(seen.wide == whole.wide && seen.accents == whole.accents && seen.sequences == whole.sequences && whole.wide == 39 && whole.accents == 20 && whole.sequences == 12);
    argand_frame_destroy(frame);
}

/* ---- text ---- */

#define WORDS "Cafe\xcc\x81 \xe6\xbc\xa2\xe5\xad\x97 n\xcc\x83 " FAMILY " " FLAG " end 42"

static ArgandFrame *text_at(const char *name, ArgandTextTransitionOptions options, ArgandTimeUs time, ArgandResult *result)
{
    ArgandFrame *frame = beneath();
    ArgandSurfaceView root;
    ArgandTextLayout *layout = NULL;
    ArgandTextTransition *transition = NULL;
    ArgandTextEffect effect;
    options.position = (ArgandCellPoint){20, 12};
    options.width = 40;
    options.screen = (ArgandCellSize){SW, SH};
    const ArgandByteView text = {WORDS, strlen(WORDS)};
    const ArgandTextLayoutOptions lo = {
        .width = widths, .bounds = {.columns = {.min = 0, .max = 40, .bounded = true}, .rows = {.min = 0, .max = UINT32_MAX, .bounded = false}},
        .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 8};
    ArgandResult r = argand_surface_root(frame, &root);
    if (!r) r = argand_text_layout_create_borrowed(NULL, text, &lo, &layout);
    if (!r) r = argand_text_transition_create(NULL, name, 2030, text, &options, &transition);
    if (!r) r = argand_text_transition_effect(transition, &effect);
    if (!r) {
        const ArgandTextPaintOptions paint = {.base = {.color = {.foreground = ink, .background = {0}}}, .elapsed_us = time, .motion = ARGAND_MOTION_FULL};
        r = argand_text_effect_paint(&root, options.position, layout, &paint, &effect);
    }
    argand_text_transition_destroy(transition);
    argand_text_layout_destroy(layout);
    *result = r;
    if (!r) return frame;
    argand_frame_destroy(frame);
    return NULL;
}

static void texts(const Set *beneath_set)
{
    static const char *const models[4] = {"canonical", "source", "reverse-show", "source-paint"};
    Set source = {0}, allowed = *beneath_set;
    add_text(&source, WORDS);
    add_text(&allowed, WORDS);
    static const char *const marks = "\xc2\xb7\xe2\x88\x99\xe2\xa0\x81\xe2\xa0\x88\xe2\x94\x80 ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
        "*+-:'./|\xe2\x81\x98\xe2\x96\xae";
    Set with_marks = allowed;
    add_text(&with_marks, marks);
    size_t frames = 0, bad = 0, refused = 0, settled = 0, moving = 0;
    for (int model = 0; model < 4; ++model)
        for (int hide = 0; hide < 2; ++hide)
            for (size_t i = 0; i < argand_text_transition_count(); ++i) {
                ArgandTextTransitionInfo info;
                CHECK(!argand_text_transition_info(i, &info));
                const ArgandTextTransitionOptions o = {.model = (ArgandTextTransitionModel)model, .hide = hide};
                Seen during = {0}, last = {0};
                for (ArgandTimeUs time = 0; time <= 12000000; time = time < 2400000 ? time + 150000 : time + 9600000) {
                    char what[128];
                    snprintf(what, sizeof what, "%s %s%s at %llu ms", info.name, models[model], hide ? " hiding" : "", (unsigned long long)time / 1000);
                    ArgandResult r;
                    ArgandFrame *frame = text_at(info.name, o, time, &r);
                    ++frames;
                    if (!frame) {
                        if (!refused++) fprintf(stderr, "%s: the text is refused, result %d\n", what, (int)r);
                        continue;
                    }
                    Seen seen = {0};
                    bad += strange(frame, &with_marks, &source, &seen, what) != 0;
                    if (time == 12000000) last = seen;
                    else { during.wide += seen.wide; during.accents += seen.accents; }
                    argand_frame_destroy(frame);
                }
                /* Two ideographs, a family and a flag; two accented letters. */
                settled += hide ? !last.wide && !last.accents : last.wide == 4 && last.accents == 2 && last.sequences == 2;
                moving += during.wide && during.accents;
            }
    CHECK(!bad && !refused);
    /* Hiding, two kinds show nothing from the start and two scramble every one-column letter: in four models each. */
    CHECK(settled == 416 && moving == 400);
    printf("text transitions: %zu of %zu frames hold a broken cluster, %zu are refused; %zu of 416 runs end whole or empty, %zu show every kind on the way\n",
           bad, frames, refused, settled, moving);
}

int main(void)
{
    Set source = {0}, under = {0}, allowed;
    for (int y = 0; y < ROWS; ++y) add_text(&source, source_text[y]);
    add_text(&under, under_text);
    allowed = source;
    for (size_t i = 0; i < under.count; ++i) add(&allowed, under.item[i].glyph);
    add(&allowed, (ArgandByteView){"\xe2\x88\x99", 3});  /* The dot on a shape's rim. */
    window_in_place(&source, &allowed);
    windows(&source, &allowed);
    texts(&under);
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
