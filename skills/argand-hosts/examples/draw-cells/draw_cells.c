/* Draw a frame's cells yourself: the drawing half of a window host, with
 * no window. A scene document is rendered, then the frame is read cell by
 * cell with the public frame API and written as an SVG picture, and as a
 * dump in the format of scene_json --dump so the reading can be checked.
 *
 *   draw_cells SCREEN.json OUT.svg OUT.cells [--time MS] [--size CxR]
 *
 * What a toolkit host does per cell is the same: fill the background, then
 * draw the glyph in the foreground at the lead cell, across glyph_columns.
 * Braille, block elements and the light box-drawing lines are drawn as
 * shapes so that neighbouring cells meet; other glyphs go to the text
 * renderer (here, an SVG <text>). */
#include <argand/json.h>
#include <argand/scene.h>
#include <argand/text.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CELL_W = 10, CELL_H = 20 };
static const ArgandRgba matte = {12, 13, 22, 255};

/* Source-over in encoded sRGB onto an opaque colour. */
static ArgandRgba over(ArgandRgba below, ArgandRgba above)
{
    const unsigned a = above.alpha;
    return (ArgandRgba){(uint8_t)((above.red * a + below.red * (255 - a) + 127) / 255),
                        (uint8_t)((above.green * a + below.green * (255 - a) + 127) / 255),
                        (uint8_t)((above.blue * a + below.blue * (255 - a) + 127) / 255), 255};
}

static void rect(FILE *svg, double x, double y, double w, double h, ArgandRgba c)
{
    fprintf(svg, "<rect x='%.2f' y='%.2f' width='%.2f' height='%.2f' fill='#%02x%02x%02x'/>\n", x, y, w, h, c.red, c.green, c.blue);
}

/* Light box drawing as arms from the centre: up, right, down, left. */
static int box_arms(uint32_t s)
{
    switch (s) {
    case 0x2500: return 0xa; case 0x2502: return 0x5;            /* ─ │ */
    case 0x250c: case 0x256d: return 0x6; case 0x2510: case 0x256e: return 0xc;   /* ┌ ┐ */
    case 0x2514: case 0x2570: return 0x3; case 0x2518: case 0x256f: return 0x9;   /* └ ┘ */
    case 0x251c: return 0x7; case 0x2524: return 0xd; case 0x252c: return 0xe; case 0x2534: return 0xb;
    case 0x253c: return 0xf;
    default: return 0;
    }
}

static bool shape(FILE *svg, uint32_t s, double x, double y, ArgandRgba fg)
{
    const double w = CELL_W, h = CELL_H;
    if (s >= 0x2800 && s <= 0x28ff) {                   /* braille: 2 x 4 dots */
        static const int dots[8][2] = {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {0, 3}, {1, 3}};
        const double d = w / 2 * 0.6;
        for (int k = 0; k < 8; ++k)
            if ((s - 0x2800) >> k & 1)
                rect(svg, x + dots[k][0] * w / 2 + (w / 2 - d) / 2, y + dots[k][1] * h / 4 + (h / 4 - d) / 2, d, d, fg);
        return true;
    }
    if (s == 0x2580) { rect(svg, x, y, w, h / 2, fg); return true; }
    if (s >= 0x2581 && s <= 0x2588) { const double f = (s - 0x2580) / 8.0; rect(svg, x, y + h * (1 - f), w, h * f, fg); return true; }
    if (s >= 0x2589 && s <= 0x258f) { rect(svg, x, y, w * (0x2590 - s) / 8.0, h, fg); return true; }
    if (s == 0x2590) { rect(svg, x + w / 2, y, w / 2, h, fg); return true; }
    const int arms = box_arms(s);
    if (arms) {
        const double t = 1.0, cx = x + w / 2 - t / 2, cy = y + h / 2 - t / 2;
        if (arms & 1) rect(svg, cx, y, t, h / 2 + t / 2, fg);
        if (arms & 2) rect(svg, cx, cy, w / 2 + t / 2, t, fg);
        if (arms & 4) rect(svg, cx, cy, t, h / 2 + t / 2, fg);
        if (arms & 8) rect(svg, x, cy, w / 2 + t / 2, t, fg);
        return true;
    }
    return false;
}

static void text(FILE *svg, ArgandByteView glyph, double x, double y, double width, ArgandRgba fg)
{
    fprintf(svg, "<text x='%.2f' y='%.2f' fill='#%02x%02x%02x'>", x + width / 2, y + CELL_H * 0.72, fg.red, fg.green, fg.blue);
    for (size_t i = 0; i < glyph.count; ++i) {
        const char c = glyph.data[i];
        if (c == '<') fputs("&lt;", svg); else if (c == '&') fputs("&amp;", svg); else fputc(c, svg);
    }
    fputs("</text>\n", svg);
}

static int draw(const ArgandFrame *frame, const char *svg_path, const char *dump_path)
{
    const ArgandCellSize size = argand_frame_size(frame);
    FILE *svg = fopen(svg_path, "w"), *dump = fopen(dump_path, "w");
    if (!svg || !dump) { if (svg) fclose(svg); if (dump) fclose(dump); return 1; }
    fprintf(svg, "<svg xmlns='http://www.w3.org/2000/svg' width='%u' height='%u' shape-rendering='crispEdges' "
                 "font-family='Menlo, monospace' font-size='%d' text-anchor='middle'>\n",
            size.columns * CELL_W, size.rows * CELL_H, CELL_H * 7 / 10);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) { fclose(svg); fclose(dump); return 1; }
            uint32_t scalar = 32;
            size_t offset = 0;
            if (cell.glyph.count) (void)argand_utf8_decode(cell.glyph, &offset, &scalar);
            const ArgandRgba f = cell.style.foreground, b = cell.style.background;
            fprintf(dump, "%d\t%d\t%u\t%u\t%u\n", (int)x, (int)y, (unsigned)scalar,
                    (unsigned)f.red << 16 | (unsigned)f.green << 8 | f.blue, (unsigned)b.red << 16 | (unsigned)b.green << 8 | b.blue);
            /* Every cell paints its own background, flattened over the matte. */
            const ArgandRgba background = over(matte, cell.style.background);
            rect(svg, x * CELL_W, y * CELL_H, CELL_W, CELL_H, background);
        }
    /* Glyphs after all backgrounds, so a wide glyph is not covered by its continuation's background. */
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) != ARGAND_RESULT_OK) continue;
            /* No glyph, an invisible one, or the continuation of a wide glyph drawn at its lead. */
            if (!cell.glyph.count || !cell.style.foreground.alpha || cell.lead.x != x || cell.lead.y != y) continue;
            uint32_t scalar = 32;
            size_t offset = 0;
            (void)argand_utf8_decode(cell.glyph, &offset, &scalar);
            if (scalar == 32) continue;
            const ArgandRgba fg = over(over(matte, cell.style.background), cell.style.foreground);
            const bool single = offset == cell.glyph.count;     /* one scalar: a shape may draw it */
            if (!(single && shape(svg, scalar, x * CELL_W, y * CELL_H, fg)))
                text(svg, cell.glyph, x * CELL_W, y * CELL_H, (cell.glyph_columns ? cell.glyph_columns : 1) * (double)CELL_W, fg);
        }
    fputs("</svg>\n", svg);
    const int failed = fclose(svg) != 0;
    return (fclose(dump) != 0 || failed) ? 1 : 0;
}

static char *slurp(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    if (!file || fseek(file, 0, SEEK_END) != 0) { if (file) fclose(file); return NULL; }
    const long n = ftell(file);
    char *text = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (!text || fseek(file, 0, SEEK_SET) != 0 || fread(text, 1, (size_t)n, file) != (size_t)n) { free(text); fclose(file); return NULL; }
    fclose(file);
    *length = (size_t)n;
    return text;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fputs("usage: draw_cells SCREEN.json OUT.svg OUT.cells [--time MS] [--size CxR]\n", stderr); return 2; }
    long long time_ms = 0;
    ArgandCellSize size = {0, 0};
    for (int i = 4; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--time")) time_ms = atoll(argv[i + 1]);
        else if (!strcmp(argv[i], "--size")) {
            unsigned c = 0, r = 0;
            if (sscanf(argv[i + 1], "%ux%u", &c, &r) == 2 && c && r) size = (ArgandCellSize){c, r};
        }
    }
    size_t length = 0;
    char *source = slurp(argv[1], &length);
    ArgandJson *doc = NULL;
    if (!source || argand_json_parse(NULL, (ArgandByteView){source, length}, NULL, &doc, NULL) != ARGAND_RESULT_OK) {
        fprintf(stderr, "draw_cells: cannot read %s\n", argv[1]);
        free(source);
        return 2;
    }
    const uint32_t steps = argand_json_field(doc, 0, "steps"), designed = argand_json_field(doc, 0, "size");
    if (!size.columns && designed != ARGAND_JSON_NONE && argand_json_token(doc, designed)->count == 2)
        size = (ArgandCellSize){(uint32_t)argand_json_token(doc, designed + 1)->number, (uint32_t)argand_json_token(doc, designed + 2)->number};
    if (!size.columns) size = (ArgandCellSize){80, 24};
    ArgandScene *scene = NULL;
    const ArgandFrame *frame = NULL;
    int status = 1;
    if (steps == ARGAND_JSON_NONE || argand_scene_create(NULL, NULL, &scene) != ARGAND_RESULT_OK || argand_scene_register_stock(scene) != ARGAND_RESULT_OK)
        fputs("draw_cells: no steps, or no scene\n", stderr);
    else if (argand_scene_command(scene, argand_json_span(doc, steps)) != ARGAND_RESULT_OK ||
             argand_scene_advance(scene, (ArgandTimeUs)time_ms * 1000u, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK ||
             argand_scene_render(scene, size, &frame) != ARGAND_RESULT_OK)
        fprintf(stderr, "draw_cells: %s\n", argand_scene_error(scene));
    else status = draw(frame, argv[2], argv[3]);
    argand_scene_destroy(scene);
    argand_json_destroy(doc);
    free(source);
    return status;
}
