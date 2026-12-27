/* Pictures in a terminal, against a small one that keeps what it is sent (picture_terminal.inc): every cell of a picture
 * shows its own part of it, pixel for pixel what argand_picture_draw draws, and nothing is sent twice or left behind. */
#include <argand/canvas.h>
#include <argand/picture_view.h>
#include <argand/present.h>
#include <argand/text.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "present pictures line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

#include "picture_files.inc"
#include "picture_terminal.inc"

static const ArgandRgba blue = {0, 0, 255, 255}, green = {0, 255, 0, 255}, white = {255, 255, 255, 255};

/* ---- memory that can run out ---- */

static long left = -1;
static size_t held;
static void *take(void *context, size_t size, size_t alignment)
{
    (void)context;
    (void)alignment;
    if (!left) return NULL;
    if (left > 0) --left;
    held += size;
    return malloc(size);
}
static void give(void *context, void *memory, size_t size, size_t alignment)
{
    (void)context;
    (void)alignment;
    held -= size;
    free(memory);
}
static const ArgandAllocator allocator = {.allocate = take, .release = give};

/* ---- a screen, a presenter and its terminal ---- */

typedef struct Line {
    char *bytes;
    size_t count, fail_after;      /* A write that ends early: so many bytes get through. */
    bool fail;
} Line;

static ArgandResult keep(void *context, ArgandByteView bytes)
{
    Line *line = context;
    const size_t count = line->fail && line->fail_after < bytes.count ? line->fail_after : bytes.count;
    line->bytes = realloc(line->bytes, line->count + count + 1);
    CHECK(line->bytes);
    memcpy(line->bytes + line->count, bytes.data, count);
    line->count += count;
    return count < bytes.count ? ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}

/* The presenter is given no palette: the reference xterm palette. */
static bool no_palette;

typedef struct Set {
    ArgandFrame *frame;
    ArgandSurfaceView root;
    ArgandAnsiDiff *diff;
    ArgandAnsiPresenter presenter;
    ArgandRgba palette[ARGAND_XTERM256_COLORS];
    Line line;
    Terminal terminal;
    bool chosen;                   /* A painted pixel has the nearest of a few colors, and not always its own. */
} Set;

static const ArgandCellSize cell_pixels = {6, 12};

static void start(Set *s, uint32_t columns, uint32_t rows, ArgandPictureWay way)
{
    memset(s, 0, sizeof *s);
    OK(argand_frame_create(NULL, (ArgandCellSize){columns, rows}, &s->frame));
    OK(argand_surface_root(s->frame, &s->root));
    OK(argand_ansi_diff_create(&allocator, &s->diff));
    OK(argand_xterm256_palette(s->palette, ARGAND_XTERM256_COLORS));
    s->presenter = (ArgandAnsiPresenter){
        .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                         .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO},
                         .pictures = {.way = way, .cell = cell_pixels, .step_pixels = 2000}},
        .matte = {9, 8, 7, 255}, .palette = {no_palette ? NULL : s->palette, no_palette ? 0 : ARGAND_XTERM256_COLORS}, .write = keep, .write_context = &s->line};
    terminal_start(&s->terminal, columns, rows);
    s->chosen = way == ARGAND_PICTURES_SIXEL;
}

static void end(Set *s)
{
    argand_ansi_diff_destroy(s->diff);
    argand_frame_destroy(s->frame);
    terminal_end(&s->terminal);
    free(s->line.bytes);
}

static ArgandResult present(Set *s, const ArgandDamageView *damage)
{
    s->line.count = 0;
    const ArgandResult result = argand_ansi_diff_present(s->diff, &s->presenter, s->frame, damage, true);
    if (result == ARGAND_RESULT_OK) terminal_read(&s->terminal, s->line.bytes, s->line.count);
    CHECK(result != ARGAND_RESULT_OK || !s->terminal.bracket);
    return result;
}

/* Present until everything is there; how many times it took. */
static unsigned settle(Set *s)
{
    unsigned times = 0;
    do {
        OK(present(s, NULL));
        CHECK(++times < 1000);
    } while (argand_ansi_diff_pending(s->diff));
    OK(present(s, NULL));
    CHECK(!s->line.count);
    return times;
}

static bool close(int a, int b) { return a - b <= 1 && b - a <= 1; }
static uint32_t rgb(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* The screen is the frame: pictures as pixels where `pixels`, everything else as characters. Returns the picture cells. */
static unsigned check_screen(Set *s, bool pixels)
{
    unsigned count = 0;
    const ArgandCellSize size = argand_frame_size(s->frame);
    for (uint32_t y = 0; y < size.rows; ++y) {
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            const Shown *is = &s->terminal.cells[y * size.columns + x];
            ArgandPicturePlace place;
            ArgandCellView view;
            OK(argand_frame_cell(s->frame, at, &view));
            if (!argand_frame_picture(s->frame, at, &place) || !pixels) {
                CHECK(!is->image && !is->painted);
                const bool blank = !view.glyph.count || (view.glyph.count == 1 && view.glyph.data[0] == ' ');
                CHECK(blank ? is->bytes == 1 && is->text[0] == ' ' : is->bytes == view.glyph.count && !memcmp(is->text, view.glyph.data, is->bytes));
                if (s->presenter.capabilities.color == ARGAND_COLOR_TRUECOLOR && view.style.background.alpha == 255) CHECK(is->paper == rgb(view.style.background));
                continue;
            }
            ++count;
            const Stored *stored = is->image ? terminal_find(&s->terminal, is->image) : NULL;
            CHECK(stored && stored->columns == place.box.columns && stored->rows == place.box.rows && is->column == (uint32_t)place.tile.x && is->row == (uint32_t)place.tile.y);
            ArgandImageView all;
            OK(argand_picture_pixels(stored->picture, 0, &all));
            CHECK(all.size.columns == place.box.columns * cell_pixels.columns && all.size.rows == place.box.rows * cell_pixels.rows);
            ArgandRgba want[12 * 6];
            const ArgandPictureDraw draw = {.frame = place.frame, .look = place.look, .box = place.box, .cell = cell_pixels,
                                            .area = {{place.tile.x * 6, place.tile.y * 12}, cell_pixels}};
            OK(argand_picture_draw(place.picture, &draw, want, 6, 72));
            for (int row = 0; row < 12; ++row)
                for (int column = 0; column < 6; ++column) {
                    const ArgandRgba a = want[row * 6 + column], b = all.pixels[(size_t)(place.tile.y * 12 + row) * all.stride + (size_t)(place.tile.x * 6 + column)];
                    /* The frame was laid out by cells of eight by sixteen: the last digit may be another. */
                    CHECK(close(a.alpha, b.alpha) && (a.alpha < 2 || (close(a.red, b.red) && close(a.green, b.green) && close(a.blue, b.blue))));
                }
            /* A translucent ground is mixed with the matte as every background is. */
            if (s->presenter.capabilities.color == ARGAND_COLOR_TRUECOLOR && (!place.ground.alpha || place.ground.alpha == 255))
                CHECK(is->paper == rgb(place.ground.alpha ? place.ground : s->presenter.matte));
        }
    }
    return count;
}

static ArgandPicture *of_file(const char *name)
{
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) {
        ArgandPicture *picture;
        if (strcmp(files[i].name, name)) continue;
        OK(argand_picture_decode((ArgandByteView){(const char *)files[i].bytes, files[i].count}, NULL, NULL, &picture, NULL));
        return picture;
    }
    abort();
}

static void draw(Set *s, ArgandPicture *picture, ArgandCellRect box, ArgandPicturePaint paint)
{
    OK(argand_surface_picture(&s->root, box, picture, &paint, 1));
}
static const ArgandPicturePaint stretched = {.look.fit = ARGAND_PICTURE_STRETCH};

/* ---- tests ---- */

/* First characters, then the picture; then nothing more. */
static void check_still(void)
{
    ArgandPicture *photo = of_file("jpeg_420"), *art = of_file("png_rgba");
    Set s;
    start(&s, 30, 10, ARGAND_PICTURES_KITTY);
    const ArgandCellRect box = {{2, 1}, {20, 6}}, other = {{23, 2}, {5, 5}};
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{0, 0}, {30, 5}}, blue, 0));
    draw(&s, photo, box, stretched);
    OK(present(&s, NULL));
    CHECK(argand_ansi_diff_pending(s.diff) && !s.terminal.pictures && s.terminal.brackets == 1);
    CHECK(check_screen(&s, false) == 0);
    /* 120 by 72 pixels, 2,000 in a step: sixteen rows, and the characters stay until the last of them. */
    CHECK(settle(&s) == 4 && s.terminal.pictures == 1 && check_screen(&s, true) == 120);
    CHECK(argand_ansi_diff_stats(s.diff).pictures == 1 && argand_ansi_diff_stats(s.diff).picture_bytes > 1000);

    /* What is written over it takes its cells, and gives them back; the picture is not sent again. */
    OK(argand_surface_glyph(&s.root, (ArgandCellPoint){5, 3}, TEXT("x"), 1, (ArgandCellStyle){.foreground = white, .background = green}, 2));
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{8, 2}, {4, 2}}, (ArgandRgba){255, 255, 0, 80}, 2));
    CHECK(settle(&s) == 1 && check_screen(&s, true) == 111);
    draw(&s, photo, box, stretched);
    CHECK(settle(&s) == 1 && check_screen(&s, true) == 120 && s.terminal.pictures == 1);

    /* Another one, with clear parts: what is beneath them is the cell's background. The same picture twice is sent once. */
    draw(&s, art, other, (ArgandPicturePaint){.look.transparency = 0.25});
    CHECK(settle(&s) >= 1 && check_screen(&s, true) > 120 && s.terminal.pictures == 2);
    draw(&s, photo, (ArgandCellRect){{8, 4}, {20, 6}}, stretched);
    (void)settle(&s);
    CHECK(s.terminal.pictures == 2 && check_screen(&s, true) > 120);
    /* At another size it is another. */
    draw(&s, photo, (ArgandCellRect){{0, 0}, {9, 4}}, stretched);
    (void)settle(&s);
    CHECK(s.terminal.pictures == 3 && check_screen(&s, true) > 120);

    /* Whoever knows nothing of the terminal any more sends everything again, and takes back the old ones first. */
    const unsigned deletes = s.terminal.deletes, holds = terminal_holds(&s.terminal);
    argand_ansi_diff_invalidate(s.diff);
    (void)settle(&s);
    (void)check_screen(&s, true);
    CHECK(s.terminal.deletes == deletes + holds && !s.terminal.strays);
    /* And at the end nothing stays there. */
    s.line.count = 0;
    OK(argand_ansi_diff_drop_pictures(s.diff, &s.presenter));
    terminal_read(&s.terminal, s.line.bytes, s.line.count);
    CHECK(!terminal_holds(&s.terminal) && !s.terminal.strays && !argand_ansi_diff_pending(s.diff));
    (void)settle(&s);
    (void)check_screen(&s, true);
    end(&s);
    CHECK(argand_picture_info(photo).holders == 1 && argand_picture_info(art).holders == 1);
    argand_picture_release(photo);
    argand_picture_release(art);
}

/* A moving picture: a frame stays until the next one is there, and the second time round nothing is sent. */
static void check_moving(void)
{
    ArgandPicture *film = of_file("gif_kept");
    const uint32_t frames = argand_picture_info(film).frames;
    Set s;
    start(&s, 20, 6, ARGAND_PICTURES_KITTY);
    /* The numbers of its frames are as near to each other as colors nobody can tell apart, and are told apart. */
    OK(argand_ansi_diff_set_tolerance(s.diff, ARGAND_ANSI_TOLERANCE_LIMIT));
    const ArgandCellRect box = {{1, 1}, {16, 4}};
    CHECK(frames >= 3);
    ArgandPicturePaint paint = stretched;
    draw(&s, film, box, paint);
    (void)settle(&s);
    const unsigned cells = check_screen(&s, true);
    CHECK(cells);
    const uint32_t first = s.terminal.cells[2 * 20 + 4].image;
    paint.frame = 1;
    draw(&s, film, box, paint);
    OK(present(&s, NULL));
    CHECK(argand_ansi_diff_pending(s.diff) && s.terminal.cells[2 * 20 + 4].image == first);
    /* It goes on to the third before the second is there: the second is finished, stands in, and then comes the third. */
    paint.frame = 2;
    draw(&s, film, box, paint);
    bool seen[3] = {true, false, false};
    for (int i = 0; i < 40 && argand_ansi_diff_pending(s.diff); ++i) {
        OK(present(&s, NULL));
        const uint32_t image = s.terminal.cells[2 * 20 + 4].image;
        CHECK(image >= first && image <= first + 2);
        seen[image - first] = true;
    }
    CHECK(seen[1] && seen[2] && !argand_ansi_diff_pending(s.diff) && check_screen(&s, true));
    for (uint32_t i = 0; i < frames; ++i) {
        paint.frame = i;
        draw(&s, film, box, paint);
        (void)settle(&s);
        (void)check_screen(&s, true);
    }
    CHECK(s.terminal.pictures == frames);
    for (uint32_t i = 0; i < 3 * frames; ++i) {
        paint.frame = i % frames;
        draw(&s, film, box, paint);
        OK(present(&s, NULL));
        (void)check_screen(&s, true);
    }
    CHECK(s.terminal.pictures == frames && !s.terminal.deletes);

    /* One on its way that nobody waits for any more is broken off, and what it had sent is taken back. */
    s.presenter.capabilities.pictures.cell = (ArgandCellSize){36, 72};
    for (int i = 0; !s.terminal.uploading; ++i) {
        OK(present(&s, NULL));
        CHECK(i < 40);
    }
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{0, 0}, {20, 6}}, blue, 0));
    OK(present(&s, NULL));
    CHECK(!s.terminal.uploading && !argand_ansi_diff_pending(s.diff) && !terminal_holds(&s.terminal));
    end(&s);
    argand_picture_release(film);
}

/* The terminal holds no more than it may: what was seen longest ago goes, and what does not fit is characters. */
static void check_limits(void)
{
    ArgandPicture *photo = of_file("jpeg_420");
    Set s;
    start(&s, 20, 6, ARGAND_PICTURES_KITTY);
    const ArgandCellRect box = {{0, 0}, {10, 4}};
    s.presenter.capabilities.pictures.terminal_bytes = 3 * 60 * 48 * 4;
    s.presenter.capabilities.pictures.step_pixels = 1 << 20;
    for (int i = 0; i < 9; ++i) {
        draw(&s, photo, box, (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = i / 16.0}});
        (void)settle(&s);
        (void)check_screen(&s, true);
        CHECK(terminal_holds(&s.terminal) == (i < 3 ? (unsigned)i + 1 : 3u));
    }
    CHECK(s.terminal.deletes == 6 && !s.terminal.strays);
    /* The last three are there still. */
    draw(&s, photo, box, (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = 6 / 16.0}});
    (void)settle(&s);
    CHECK(s.terminal.pictures == 9);
    /* One that is larger than all of it: no waiting for what cannot come. */
    s.presenter.capabilities.pictures.terminal_bytes = 60 * 48 * 4 - 1;
    argand_ansi_diff_invalidate(s.diff);
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{0, 0}, {20, 6}}, blue, 0));
    draw(&s, photo, box, stretched);
    CHECK(settle(&s) == 1);
    (void)check_screen(&s, false);
    CHECK(!terminal_holds(&s.terminal));
    end(&s);

    /* A box with more columns than the protocol can count. */
    start(&s, 20, 6, ARGAND_PICTURES_KITTY);
    draw(&s, photo, (ArgandCellRect){{0, 0}, {298, 4}}, stretched);
    CHECK(settle(&s) == 1);
    (void)check_screen(&s, false);
    draw(&s, photo, (ArgandCellRect){{-277, -290}, {297, 296}}, stretched);
    s.presenter.capabilities.pictures.step_pixels = s.presenter.capabilities.pictures.most_pixels = 1 << 24;
    CHECK(settle(&s) == 1 && s.terminal.pictures == 1);
    CHECK(check_screen(&s, true) == 120);
    /* A cell of many pixels: the picture is sent smaller, and the terminal makes it fit. */
    s.presenter.capabilities.pictures.cell = (ArgandCellSize){60, 120};
    s.presenter.capabilities.pictures.most_pixels = 0;
    (void)settle(&s);
    const Stored *stored = terminal_find(&s.terminal, s.terminal.cells[0].image);
    CHECK(stored && stored->columns == 297);
    const ArgandPictureInfo info = argand_picture_info(stored->picture);
    CHECK((uint64_t)info.width * info.height <= 1u << 22 && (uint64_t)info.width * info.height > 1u << 21 && info.width <= 8192 && info.height <= 8192);
    const double shape = (double)info.width / info.height, want = 297.0 * 60 / (296.0 * 120);
    CHECK(shape > want * 0.999 && shape < want * 1.001);
    end(&s);
    argand_picture_release(photo);
}

/* The bytes of the same screen with characters only. */
static void check_characters(ArgandPictureWay way, ArgandColorMode color, bool same, bool off)
{
    ArgandPicture *photo = of_file("jpeg_420");
    Set plain, s;
    start(&plain, 20, 6, ARGAND_PICTURES_CHARACTERS);
    start(&s, 20, 6, way);
    s.presenter.capabilities.color = plain.presenter.capabilities.color = color;
    draw(&plain, photo, (ArgandCellRect){{0, 0}, {10, 4}}, stretched);
    draw(&s, photo, (ArgandCellRect){{0, 0}, {10, 4}}, stretched);
    OK(argand_ansi_diff_set_tolerance(s.diff, 8));
    OK(argand_ansi_diff_set_tolerance(plain.diff, 8));
    OK(present(&plain, NULL));
    OK(present(&s, NULL));
    if (same) {
        CHECK(!argand_ansi_diff_pending(s.diff) && s.line.count == plain.line.count && !memcmp(s.line.bytes, plain.line.bytes, s.line.count));
    } else {
        (void)settle(&s);
        CHECK(check_screen(&s, true) == 40);
        /* A letter in the color that is a picture's number is a letter in a color. */
        const uint32_t number = s.terminal.cells[0].image;
        const ArgandRgba ink = {(uint8_t)(number >> 16), (uint8_t)(number >> 8), (uint8_t)number, 255};
        ArgandSurfaceView one;
        ArgandFrame *frame = s.frame;
        OK(argand_frame_create(NULL, (ArgandCellSize){20, 6}, &s.frame));
        OK(argand_surface_root(s.frame, &one));
        OK(argand_surface_glyph(&one, (ArgandCellPoint){0, 0}, TEXT("x"), 1, (ArgandCellStyle){.foreground = ink}, 1));
        if (off) {
            /* Pictures are turned off, and the first write after that does not get through. */
            s.presenter.capabilities.pictures.way = ARGAND_PICTURES_CHARACTERS;
            s.line.fail = true;
            s.line.fail_after = 0;
            CHECK(present(&s, NULL) != ARGAND_RESULT_OK);
            s.line.fail = false;
        }
        OK(present(&s, NULL));
        CHECK(s.terminal.cells[0].text[0] == 'x' && s.terminal.cells[0].ink >> 24 == (color == ARGAND_COLOR_INDEXED || color == ARGAND_COLOR_SIXTEEN));
        CHECK(color != ARGAND_COLOR_SIXTEEN || (s.terminal.cells[0].ink & 0xffffff) < 16);
        CHECK(color != ARGAND_COLOR_INDEXED || (s.terminal.cells[0].ink & 0xffffff) < ARGAND_XTERM256_COLORS);
        argand_frame_destroy(frame);
    }
    end(&s);
    end(&plain);
    argand_picture_release(photo);
}

/* The rows a frame's damage leaves alone are not looked at, except when a picture has arrived for them. */
static void check_damage(void)
{
    ArgandPicture *photo = of_file("jpeg_420");
    Set s;
    start(&s, 20, 6, ARGAND_PICTURES_KITTY);
    draw(&s, photo, (ArgandCellRect){{0, 0}, {10, 4}}, stretched);
    s.presenter.capabilities.pictures.step_pixels = 500;
    uint64_t generation = 1;
    OK(present(&s, &(ArgandDamageView){.reason = ARGAND_DAMAGE_FIRST, .generation = generation}));
    size_t kept = 0;
    while (argand_ansi_diff_pending(s.diff)) {
        const ArgandCellRect last = {{0, 5}, {20, 1}};
        OK(argand_surface_glyph(&s.root, (ArgandCellPoint){(int32_t)generation, 5}, TEXT("-"), 1, (ArgandCellStyle){.foreground = white, .background = blue}, 2));
        OK(present(&s, &(ArgandDamageView){.reason = ARGAND_DAMAGE_PARTIAL, .rects = &last, .count = 1, .generation = ++generation}));
        kept += argand_ansi_diff_stats(s.diff).last_rows_kept;
        CHECK(generation < 20);
    }
    CHECK(kept && check_screen(&s, true) == 40);
    end(&s);
    argand_picture_release(photo);
}

static void check_tmux(void)
{
    ArgandPicture *photo = of_file("jpeg_420");
    Set s;
    start(&s, 20, 6, ARGAND_PICTURES_KITTY);
    s.presenter.capabilities.pictures.tmux = s.terminal.wrapped = true;
    draw(&s, photo, (ArgandCellRect){{0, 0}, {10, 4}}, stretched);
    (void)settle(&s);
    CHECK(check_screen(&s, true) == 40 && s.terminal.pictures == 1);
    /* Another way in the middle: what the old one had sent is taken back in the old manner, before the new one begins. */
    s.presenter.capabilities.pictures.way = ARGAND_PICTURES_CHARACTERS;
    (void)settle(&s);
    (void)check_screen(&s, false);
    CHECK(!terminal_holds(&s.terminal));
    end(&s);
    argand_picture_release(photo);
}

/* ---- a terminal that keeps no pictures ---- */

/* The color beneath a cell as the terminal shows it. */
static ArgandRgba beneath(const Set *s, ArgandRgba ground)
{
    ArgandRgba color = s->presenter.matte;
    OK(argand_rgba_composite(color, ground, NULL, &color));
    if (s->presenter.capabilities.color == ARGAND_COLOR_INDEXED || s->presenter.capabilities.color == ARGAND_COLOR_SIXTEEN) {
        const size_t colors = s->presenter.capabilities.color == ARGAND_COLOR_SIXTEEN ? 16 : ARGAND_XTERM256_COLORS;
        size_t index;
        OK(argand_palette_nearest((ArgandPaletteView){s->palette, colors}, argand_color_from_rgba(color), ARGAND_GAMUT_CLIP, &index));
        color = s->palette[index];
    }
    return color;
}

/* Whether a painted cell shows this part of this frame, over what is beneath. */
static bool cell_shows(const Set *s, size_t index, const ArgandPicturePlace *place, uint32_t frame)
{
    ArgandRgba want[PIXELS];
    const ArgandRgba ground = beneath(s, place->ground), *has = &s->terminal.pixels[index * PIXELS];
    const ArgandPictureDraw draw = {.frame = frame, .look = place->look, .box = place->box, .cell = cell_pixels, .area = {{place->tile.x * 6, place->tile.y * 12}, cell_pixels}};
    OK(argand_picture_draw(place->picture, &draw, want, 6, PIXELS));
    int sum = 0;
    for (int k = 0; k < PIXELS; ++k) {
        ArgandRgba c = ground;
        OK(argand_rgba_composite(ground, want[k], NULL, &c));
        /* One digit for the cells the frame was laid out by, and one for the mixing. */
        const int most = want[k].alpha == 255 ? 1 : 2;
        /* Where the picture is clear, sixels are not drawn, and the paper is seen. */
        if (s->presenter.capabilities.pictures.way == ARGAND_PICTURES_SIXEL && !want[k].alpha) {
            const uint32_t paper = s->terminal.cells[index].paper;
            const ArgandRgba seen = paper >> 24 == 1 ? s->palette[paper & 255] : (ArgandRgba){(uint8_t)(paper >> 16), (uint8_t)(paper >> 8), (uint8_t)paper, 255};
            if (has[k].alpha || paper == UNSET || memcmp(&seen, &ground, sizeof seen)) return false;
            continue;
        }
        if (s->chosen) {
            /* As the encoder measures it, where green counts most and blue least: a color farther than 48 from all others
             * gets a place of its own, the grain moves one by up to 15, and the mixing by 6. Over a cell it is less: 26 at
             * most was measured, and twice that with colors that are chosen for something else. */
            const int r = c.red - has[k].red, g = c.green - has[k].green, b = c.blue - has[k].blue;
            const int apart = 3 * r * r + 4 * g * g + 2 * b * b;
            if (apart > (48 + 15 + 6) * (48 + 15 + 6) || has[k].alpha != 255) return false;
            sum += apart;
            continue;
        }
        if (abs(c.red - has[k].red) > most || abs(c.green - has[k].green) > most || abs(c.blue - has[k].blue) > most || has[k].alpha != 255) return false;
    }
    return sum <= 36 * 36 * PIXELS;
}

/* The screen while pictures come in piece by piece: a cell shows the pixels it should, or characters, or with `film`
 * those of another frame. `rest`: nothing is outstanding. Returns the painted cells. */
static unsigned check_painted(Set *s, bool rest, bool film)
{
    unsigned count = 0;
    const ArgandCellSize size = argand_frame_size(s->frame);
    for (uint32_t y = 0; y < size.rows; ++y)
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandCellPoint at = {(int32_t)x, (int32_t)y};
            const size_t index = (size_t)y * size.columns + x;
            const Shown *is = &s->terminal.cells[index];
            ArgandPicturePlace place;
            ArgandCellView view;
            OK(argand_frame_cell(s->frame, at, &view));
            const bool picture = argand_frame_picture(s->frame, at, &place) && y + 1 < size.rows;
            if (is->painted) {
                bool shows = picture && cell_shows(s, index, &place, place.frame);
                for (uint32_t k = 0; picture && film && !shows && k < argand_picture_info(place.picture).frames; ++k) shows = cell_shows(s, index, &place, k);
                CHECK(shows);
                ++count;
                continue;
            }
            CHECK(!is->image && !(rest && picture));
            const bool blank = !view.glyph.count || (view.glyph.count == 1 && view.glyph.data[0] == ' ');
            CHECK(blank ? is->bytes == 1 && is->text[0] == ' ' : is->bytes == view.glyph.count && !memcmp(is->text, view.glyph.data, is->bytes));
        }
    return count;
}

static void check_direct(ArgandPictureWay way, ArgandColorMode color)
{
    ArgandPicture *photo = of_file("jpeg_420"), *art = of_file("png_rgba");
    Set s;
    start(&s, 30, 10, way);
    s.presenter.capabilities.color = color;
    const ArgandCellRect box = {{2, 1}, {20, 6}};
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{0, 0}, {30, 5}}, blue, 0));
    draw(&s, photo, box, stretched);
    /* 2,000 pixels are 27 cells: the first of them with the first frame, and the others are characters until it is their turn. */
    OK(present(&s, NULL));
    CHECK(argand_ansi_diff_pending(s.diff) && check_painted(&s, false, false) == 27);
    OK(present(&s, NULL));
    CHECK(check_painted(&s, false, false) == 54);
    CHECK(settle(&s) == 3 && check_painted(&s, true, false) == 120 && s.terminal.painted == 120);
    CHECK(argand_ansi_diff_stats(s.diff).pictures == 1 && argand_ansi_diff_stats(s.diff).picture_bytes > 1000);

    /* What is written over it takes its cells, and only those are painted again. */
    OK(argand_surface_glyph(&s.root, (ArgandCellPoint){5, 3}, TEXT("x"), 1, (ArgandCellStyle){.foreground = white, .background = green}, 2));
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{8, 2}, {4, 2}}, (ArgandRgba){0, 0, 255, 255}, 2));
    CHECK(settle(&s) == 1 && check_painted(&s, true, false) == 111 && s.terminal.painted == 120);
    draw(&s, photo, box, stretched);
    CHECK(settle(&s) == 1 && check_painted(&s, true, false) == 120 && s.terminal.painted == 129);

    /* One row down: no cell shows a part that belongs to another. */
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{0, 0}, {30, 10}}, green, 0));
    draw(&s, photo, (ArgandCellRect){{2, 2}, {20, 6}}, stretched);
    OK(present(&s, NULL));
    CHECK(check_painted(&s, false, false) == 27);
    CHECK(settle(&s) == 4 && check_painted(&s, true, false) == 120);

    /* Clear parts show the ground, and another ground is another image. */
    draw(&s, art, (ArgandCellRect){{23, 2}, {5, 5}}, (ArgandPicturePaint){.look.transparency = 0.25});
    (void)settle(&s);
    const unsigned cells = check_painted(&s, true, false);
    CHECK(cells > 120);
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{22, 0}, {8, 10}}, (ArgandRgba){200, 60, 60, 255}, 0));
    draw(&s, art, (ArgandCellRect){{23, 2}, {5, 5}}, (ArgandPicturePaint){.look.transparency = 0.25});
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == cells);

    /* Half of it on black and half on white: both have their colors. */
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{0, 0}, {15, 10}}, (ArgandRgba){0, 0, 0, 255}, 0));
    OK(argand_surface_fill(&s.root, (ArgandCellRect){{15, 0}, {15, 10}}, white, 0));
    draw(&s, photo, (ArgandCellRect){{5, 1}, {20, 6}}, (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = 0.3}});
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == 120);

    /* The last row stays characters: an image there would move the screen. */
    draw(&s, photo, (ArgandCellRect){{0, 7}, {12, 3}}, stretched);
    (void)settle(&s);
    (void)check_painted(&s, true, false);
    CHECK(s.terminal.cells[8 * 30].painted && !s.terminal.cells[9 * 30].painted);

    /* Whoever knows nothing of the terminal any more paints everything again. */
    const unsigned painted = s.terminal.painted, all = check_painted(&s, true, false);
    argand_ansi_diff_invalidate(s.diff);
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == all && s.terminal.painted == painted + all);
    OK(argand_ansi_diff_drop_pictures(s.diff, &s.presenter));
    CHECK(!argand_ansi_diff_pending(s.diff));
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == all && s.terminal.painted == painted + 2 * all);

    /* Turned off, with damage that leaves the pictures' rows alone: they are characters all the same. And on again. */
    const ArgandCellRect corner = {{0, 0}, {1, 1}};
    OK(present(&s, &(ArgandDamageView){.reason = ARGAND_DAMAGE_FIRST, .generation = 1}));
    s.presenter.capabilities.pictures.way = ARGAND_PICTURES_CHARACTERS;
    OK(present(&s, &(ArgandDamageView){.reason = ARGAND_DAMAGE_PARTIAL, .rects = &corner, .count = 1, .generation = 2}));
    CHECK(check_painted(&s, false, false) == 0 && !argand_ansi_diff_pending(s.diff));
    s.presenter.capabilities.pictures.way = way;
    uint64_t generation = 2;
    do OK(present(&s, &(ArgandDamageView){.reason = ARGAND_DAMAGE_PARTIAL, .rects = &corner, .count = 1, .generation = ++generation})); while (argand_ansi_diff_pending(s.diff));
    CHECK(check_painted(&s, true, false) == all);
    CHECK(argand_ansi_diff_stats(s.diff).last_rows_kept == 0 || generation > 3);
    end(&s);

    /* Letters on both sides of a picture one column wide: writing its cell again would be shorter than moving over it. */
    start(&s, 12, 5, way);
    s.presenter.capabilities.color = color;
    OK(argand_ansi_diff_set_tolerance(s.diff, 8));
    const ArgandCellRect whole = {{0, 0}, {12, 5}}, column = {{5, 0}, {1, 3}};
    OK(argand_surface_fill(&s.root, whole, blue, 0));
    draw(&s, photo, column, (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = 0.5}});
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == 3);
    for (int32_t x = 4; x <= 6; x += 2) OK(argand_surface_glyph(&s.root, (ArgandCellPoint){x, 1}, TEXT("x"), 1, (ArgandCellStyle){.foreground = white, .background = blue}, 2));
    CHECK(settle(&s) == 1 && check_painted(&s, true, false) == 3 && s.terminal.painted == 3);
    /* Gone, and what is there now is a space on the ground it stood on. */
    for (int32_t y = 0; y < 3; ++y) OK(argand_surface_glyph(&s.root, (ArgandCellPoint){5, y}, TEXT(" "), 1, (ArgandCellStyle){.foreground = white, .background = blue}, 2));
    CHECK(settle(&s) == 1 && check_painted(&s, true, false) == 0);
    /* Clear parts are on the very ground of the cell, and not on one that is as good for a letter. */
    for (int i = 0; i < 3; ++i) {
        OK(argand_surface_fill(&s.root, whole, (ArgandRgba){(uint8_t)(60 + 6 * i), 90, 90, 255}, 0));
        draw(&s, art, (ArgandCellRect){{1, 0}, {6, 4}}, (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .transparency = 0.9}});
        (void)settle(&s);
        CHECK(check_painted(&s, true, false) > 12);
    }
    end(&s);

    /* A step of one pixel paints one cell. */
    start(&s, 8, 4, way);
    s.presenter.capabilities.color = color;
    s.presenter.capabilities.pictures.step_pixels = 1;
    draw(&s, photo, (ArgandCellRect){{1, 0}, {4, 3}}, stretched);
    CHECK(settle(&s) == 12 && check_painted(&s, true, false) == 12 && s.terminal.images == 12);
    end(&s);
    CHECK(argand_picture_info(photo).holders == 1 && argand_picture_info(art).holders == 1);
    argand_picture_release(photo);
    argand_picture_release(art);
}

/* Three of the still files, one after the other. */
static ArgandPicture *of_stills(void)
{
    static const char *const names[] = {"jpeg_420", "png_grey", "png_rgba"};
    ArgandPictureFrame frames[3] = {{.duration_us = 1000}, {.duration_us = 1000}, {.duration_us = 1000}};
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i)
        for (int k = 0; k < 3; ++k) if (!strcmp(files[i].name, names[k])) frames[k].bytes = (ArgandByteView){(const char *)files[i].bytes, files[i].count};
    ArgandPicture *film;
    OK(argand_picture_decode_frames(frames, 3, 0, NULL, NULL, &film, NULL));
    return film;
}

/* Whether all that is painted belongs to two frames at most: the one that is being painted, and the one before. */
static bool two_frames(const Set *s, uint32_t frames)
{
    const ArgandCellSize size = argand_frame_size(s->frame);
    unsigned all[32] = {0}, count = 0;
    CHECK(frames <= 32);
    for (size_t i = 0; i < (size_t)size.columns * size.rows; ++i) {
        ArgandPicturePlace place;
        if (!s->terminal.cells[i].painted || !argand_frame_picture(s->frame, (ArgandCellPoint){(int32_t)(i % size.columns), (int32_t)(i / size.columns)}, &place)) continue;
        uint32_t has = 0;
        for (uint32_t k = 0; k < frames; ++k) has |= (uint32_t)cell_shows(s, i, &place, k) << k;
        ++count;
        for (uint32_t a = 0; a < frames; ++a) for (uint32_t b = 0; b < a; ++b) all[a] |= (uint32_t)!(has & (1u << a | 1u << b)) << b;
    }
    for (uint32_t a = 1; a < frames; ++a) for (uint32_t b = 0; b < a; ++b) if (!(all[a] >> b & 1)) return true;
    return !count;
}

/* A film faster than its pixels: every cell moves on, and when it stops they all show the frame it stopped at. */
static void check_direct_film(ArgandPictureWay way)
{
    enum { CELLS = 20 * 9 };
    ArgandPicture *film = of_stills(), *photo = of_file("jpeg_420");
    const ArgandCellRect box = {{1, 1}, {16, 6}}, screen = {{0, 0}, {20, 9}};
    ArgandPicturePaint paint = stretched;
    Set s;
    start(&s, 20, 9, way);
    OK(argand_ansi_diff_set_tolerance(s.diff, 8));
    draw(&s, film, box, paint);
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == 96);
    /* A step is 27 cells, so a frame takes four of them. */
    const unsigned before = s.terminal.painted;
    static ArgandRgba last[CELLS * PIXELS];
    unsigned moved[CELLS] = {0};
    for (uint32_t i = 1; i <= 60; ++i) {
        memcpy(last, s.terminal.pixels, sizeof last);
        OK(argand_surface_fill(&s.root, screen, blue, 0));
        paint.frame = i % 3;
        draw(&s, film, box, paint);
        OK(present(&s, NULL));
        (void)check_painted(&s, false, true);
        CHECK(two_frames(&s, 3));
        for (size_t k = 0; k < CELLS; ++k) moved[k] += memcmp(&last[k * PIXELS], &s.terminal.pixels[k * PIXELS], sizeof *last * PIXELS) != 0;
    }
    for (size_t y = 1; y < 7; ++y) for (size_t x = 1; x < 17; ++x) CHECK(moved[y * 20 + x] >= 5);
    CHECK(s.terminal.painted - before >= 60 * 20);
    (void)settle(&s);
    paint.frame = 0;
    draw(&s, film, box, paint);
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == 96);

    /* Two at once, and a still: each gets its turn. */
    unsigned stills = 0;
    for (uint32_t i = 0; i < 60; ++i) {
        OK(argand_surface_fill(&s.root, screen, blue, 0));
        paint.frame = i % 3;
        draw(&s, film, (ArgandCellRect){{0, 0}, {9, 4}}, paint);
        paint.frame = (i + 1) % 3;
        draw(&s, film, (ArgandCellRect){{10, 0}, {9, 4}}, paint);
        draw(&s, photo, (ArgandCellRect){{0, 4}, {12, 4}}, stretched);
        OK(present(&s, NULL));
        (void)check_painted(&s, false, true);
        stills = 0;
        for (size_t y = 4; y < 8; ++y) for (size_t x = 0; x < 12; ++x) stills += s.terminal.cells[y * 20 + x].painted;
        CHECK(i < 10 || stills == 48);
    }
    (void)settle(&s);
    (void)check_painted(&s, true, false);
    end(&s);
    CHECK(argand_picture_info(film).holders == 1 && argand_picture_info(photo).holders == 1);
    argand_picture_release(film);
    argand_picture_release(photo);
}

/* A picture that packs badly, in cells of many pixels: no image is longer than a terminal takes. */
static void check_long(ArgandPictureWay way)
{
    enum { SIDE = 1600 };    /* As many as the box has. */
    ArgandRgba *noise = malloc(sizeof *noise * SIDE * SIDE);
    ArgandPicture *picture;
    CHECK(noise);
    uint32_t seed = 7;
    for (int i = 0; i < SIDE * SIDE; ++i) {
        seed = seed * 1664525u + 1013904223u;
        noise[i] = (ArgandRgba){(uint8_t)(seed >> 24), (uint8_t)(seed >> 16), (uint8_t)(seed >> 8), 255};
    }
    OK(argand_picture_from_pixels(&(ArgandImageView){noise, {SIDE, SIDE}, SIDE, SIDE * SIDE}, NULL, &picture));
    Set s;
    start(&s, 40, 21, way);
    s.presenter.capabilities.pictures.step_pixels = 1u << 30;
    s.presenter.capabilities.pictures.cell = (ArgandCellSize){40, 80};
    draw(&s, picture, (ArgandCellRect){{0, 0}, {40, 20}}, (ArgandPicturePaint){.look = {.fit = ARGAND_PICTURE_STRETCH, .nearest = true}});
    s.terminal.cell = s.presenter.capabilities.pictures.cell;
    CHECK(settle(&s) == 1 && s.terminal.painted == 800 && (way == ARGAND_PICTURES_SIXEL || s.terminal.longest > SEQUENCE / 3));
    s.presenter.capabilities.pictures.cell = (ArgandCellSize){1000, 2000};
    argand_ansi_diff_invalidate(s.diff);
    /* Sixels cannot be enlarged by the terminal, and this cell is larger than its images may be. */
    CHECK(settle(&s) == 1 && s.terminal.painted == (way == ARGAND_PICTURES_SIXEL ? 800 : 1600));
    end(&s);
    argand_picture_release(picture);
    free(noise);
}

/* ---- both ---- */

/* A write that breaks off at any byte: afterwards everything is right again. */
static void check_broken_writes(ArgandPictureWay way)
{
    ArgandPicture *photo = of_file("jpeg_420"), *film = of_file("gif_kept");
    for (size_t after = 0; after < 6000; after += after < 200 ? 7 : 397) {
        Set s;
        start(&s, 20, 6, way);
        draw(&s, film, (ArgandCellRect){{11, 0}, {4, 2}}, stretched);
        (void)settle(&s);
        draw(&s, photo, (ArgandCellRect){{0, 0}, {10, 4}}, stretched);
        s.line.fail = true;
        s.line.fail_after = after;
        ArgandResult result = ARGAND_RESULT_OK;
        for (int i = 0; result == ARGAND_RESULT_OK && i < 9; ++i) result = present(&s, NULL);
        CHECK(result == ARGAND_RESULT_TRANSPORT_FAILED || after > 1000);
        s.line.fail = false;
        /* What came of it so far is not read. The next begins with the end of whatever string it broke off in. */
        s.terminal.bracket = false;
        (void)settle(&s);
        CHECK((way == ARGAND_PICTURES_KITTY ? check_screen(&s, true) : check_painted(&s, true, false)) > 40);
        end(&s);
    }
    argand_picture_release(photo);
    argand_picture_release(film);
}

static void check_memory(ArgandPictureWay way)
{
    ArgandPicture *photo = of_file("jpeg_420"), *film = of_file("gif_kept");
    unsigned failures = 0;
    for (long allowed = 0; ; ++allowed) {
        Set s;
        start(&s, 20, 6, way);
        draw(&s, photo, (ArgandCellRect){{0, 0}, {10, 4}}, stretched);
        draw(&s, film, (ArgandCellRect){{11, 0}, {4, 2}}, (ArgandPicturePaint){.look.fit = ARGAND_PICTURE_STRETCH, .frame = 1});
        left = allowed;
        ArgandResult result = ARGAND_RESULT_OK;
        do result = present(&s, NULL); while (result == ARGAND_RESULT_OK && argand_ansi_diff_pending(s.diff));
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        left = -1;
        (void)settle(&s);
        CHECK((way == ARGAND_PICTURES_KITTY ? check_screen(&s, true) : check_painted(&s, true, false)) > 40);
        end(&s);
        if (result == ARGAND_RESULT_OK) break;
        ++failures;
    }
    CHECK(failures > 12 && argand_picture_info(photo).holders == 1 && argand_picture_info(film).holders == 1);
    argand_picture_release(photo);
    argand_picture_release(film);
}

/* Every cell a color of its own, with a mark that no other has: as sixels each is where it belongs, and exactly so. */
static void check_exact(void)
{
    enum { ACROSS = 12, DOWN = 6, WIDTH = ACROSS * 6, HEIGHT = DOWN * 12 };
    static ArgandRgba pixels[WIDTH * HEIGHT];
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const int cell = y / 12 * ACROSS + x / 6, in = y % 12 * 6 + x % 6;
            pixels[y * WIDTH + x] = in == cell ? (ArgandRgba){255, 255, 255, 255} : (ArgandRgba){(uint8_t)(51 * (cell % 5)), (uint8_t)(51 * (cell / 5 % 5)), (uint8_t)(51 * (cell / 25)), 255};
        }
    ArgandPicture *picture;
    OK(argand_picture_from_pixels(&(ArgandImageView){pixels, {WIDTH, HEIGHT}, WIDTH, WIDTH * HEIGHT}, NULL, &picture));
    Set s;
    start(&s, 16, 9, ARGAND_PICTURES_SIXEL);
    s.chosen = false;
    draw(&s, picture, (ArgandCellRect){{2, 1}, {ACROSS, DOWN}}, stretched);
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == ACROSS * DOWN);
    /* Without the size of a cell there are none, and with two colors there are two. */
    s.presenter.capabilities.pictures.cell = (ArgandCellSize){0, 0};
    CHECK(settle(&s) == 1 && !check_painted(&s, false, false));
    s.presenter.capabilities.pictures.cell = cell_pixels;
    s.presenter.capabilities.pictures.colors = 2;
    s.terminal.most_colors = 0;
    (void)settle(&s);
    CHECK(s.terminal.most_colors == 2);
    /* No image is larger than the terminal says. */
    s.presenter.capabilities.pictures.colors = 0;
    s.presenter.capabilities.pictures.step_pixels = 1 << 20;
    s.presenter.capabilities.pictures.image_pixels = (ArgandCellSize){18, 40};
    argand_ansi_diff_invalidate(s.diff);
    const unsigned images = s.terminal.images;
    CHECK(settle(&s) == 1 && s.terminal.images == images + 4 * 2 && check_painted(&s, true, false) == ACROSS * DOWN);
    end(&s);
    argand_picture_release(picture);

    /* So is a large drawing in a hundred flat colors, of which only some pixels are looked at: none of them is speckled. */
    enum { WIDE = 40 * 6, HIGH = 18 * 12 };
    static ArgandRgba flat[WIDE * HIGH];
    for (int y = 0; y < HIGH; ++y)
        for (int x = 0; x < WIDE; ++x) {
            const int d = (x - 120) * (x - 120) + (y - 100) * (y - 100), field = y / 9 * 24 + x / 10;
            flat[y * WIDE + x] = d < 3600 ? (ArgandRgba){255, 204, 0, 255} : x % 31 < 2 ? (ArgandRgba){255, 255, 255, 255} : (ArgandRgba){(uint8_t)(51 * (field % 5)), (uint8_t)(51 * (field / 5 % 5)), (uint8_t)(51 * (field / 25 % 4)), 255};
        }
    OK(argand_picture_from_pixels(&(ArgandImageView){flat, {WIDE, HIGH}, WIDE, WIDE * HIGH}, NULL, &picture));
    start(&s, 42, 20, ARGAND_PICTURES_SIXEL);
    s.chosen = false;
    draw(&s, picture, (ArgandCellRect){{1, 1}, {40, 18}}, stretched);
    (void)settle(&s);
    CHECK(check_painted(&s, true, false) == 40 * 18);
    end(&s);
    argand_picture_release(picture);
}

static void check_refusals(void)
{
    for (int i = ARGAND_PICTURES_CHARACTERS; i <= ARGAND_PICTURES_SIXEL; ++i) {
        ArgandPictureWay way = ARGAND_PICTURES_ASK;
        CHECK(argand_picture_way_name((ArgandPictureWay)i) && argand_picture_way_parse(argand_picture_way_name((ArgandPictureWay)i), &way) == ARGAND_RESULT_OK && (int)way == i);
    }
    ArgandPictureWay kept = ARGAND_PICTURES_KITTY;
    CHECK(!argand_picture_way_name((ArgandPictureWay)5) && !argand_picture_way_name((ArgandPictureWay)-1) && argand_picture_way_parse("Kitty", &kept) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(kept == ARGAND_PICTURES_KITTY && argand_picture_way_parse(NULL, &kept) == ARGAND_RESULT_INVALID_ARGUMENT && argand_picture_way_parse("kitty", NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    Set s;
    start(&s, 4, 2, ARGAND_PICTURES_KITTY);
    const ArgandTerminalPictures bad[] = {{.way = (ArgandPictureWay)5}, {.way = (ArgandPictureWay)-1}, {.way = ARGAND_PICTURES_KITTY, .cell = {8, 0}},
                                          {.way = ARGAND_PICTURES_KITTY, .cell = {0, 8}}, {.cell = {4097, 8}},
                                          {.colors = 1}, {.image_pixels = {100, 0}}, {.image_pixels = {0, 100}}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        s.presenter.capabilities.pictures = bad[i];
        CHECK(argand_ansi_diff_present(s.diff, &s.presenter, s.frame, NULL, true) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(argand_ansi_present(&s.presenter, s.frame, NULL, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    }
    CHECK(argand_ansi_diff_drop_pictures(NULL, &s.presenter) == ARGAND_RESULT_INVALID_ARGUMENT && argand_ansi_diff_drop_pictures(s.diff, NULL) == ARGAND_RESULT_INVALID_ARGUMENT &&
          !argand_ansi_diff_pending(NULL));
    end(&s);
}

int main(void)
{
    check_still();
    check_moving();
    check_limits();
    check_characters(ARGAND_PICTURES_ASK, ARGAND_COLOR_TRUECOLOR, true, false);
    check_characters(ARGAND_PICTURES_KITTY, ARGAND_COLOR_MONO, true, false);
    check_characters(ARGAND_PICTURES_ITERM, ARGAND_COLOR_MONO, true, false);
    check_characters(ARGAND_PICTURES_KITTY, ARGAND_COLOR_TRUECOLOR, false, false);
    check_characters(ARGAND_PICTURES_KITTY, ARGAND_COLOR_INDEXED, false, false);
    check_characters(ARGAND_PICTURES_KITTY, ARGAND_COLOR_TRUECOLOR, false, true);
    check_characters(ARGAND_PICTURES_KITTY, ARGAND_COLOR_INDEXED, false, true);
    check_characters(ARGAND_PICTURES_KITTY, ARGAND_COLOR_SIXTEEN, false, false);
    check_direct(ARGAND_PICTURES_ITERM, ARGAND_COLOR_TRUECOLOR);
    check_direct(ARGAND_PICTURES_ITERM, ARGAND_COLOR_INDEXED);
    check_direct_film(ARGAND_PICTURES_ITERM);
    check_long(ARGAND_PICTURES_ITERM);
    check_direct(ARGAND_PICTURES_SIXEL, ARGAND_COLOR_TRUECOLOR);
    check_direct(ARGAND_PICTURES_SIXEL, ARGAND_COLOR_INDEXED);
    check_direct(ARGAND_PICTURES_ITERM, ARGAND_COLOR_SIXTEEN);
    check_direct(ARGAND_PICTURES_SIXEL, ARGAND_COLOR_SIXTEEN);
    no_palette = true;
    check_direct(ARGAND_PICTURES_ITERM, ARGAND_COLOR_INDEXED);
    check_direct(ARGAND_PICTURES_SIXEL, ARGAND_COLOR_INDEXED);
    no_palette = false;
    check_direct_film(ARGAND_PICTURES_SIXEL);
    check_long(ARGAND_PICTURES_SIXEL);
    check_exact();
    check_broken_writes(ARGAND_PICTURES_KITTY);
    check_broken_writes(ARGAND_PICTURES_ITERM);
    check_broken_writes(ARGAND_PICTURES_SIXEL);
    check_memory(ARGAND_PICTURES_KITTY);
    check_memory(ARGAND_PICTURES_ITERM);
    check_memory(ARGAND_PICTURES_SIXEL);
    check_damage();
    check_tmux();
    check_refusals();
    CHECK(!held);
    return 0;
}
