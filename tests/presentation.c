#include <argand/content.h>
#include <argand/present.h>
#include <argand/text_paint.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); exit(1); } } while (0)
#define POINT(x,y) ((ArgandCellPoint){x,y})
#define RECT(x,y,w,h) ((ArgandCellRect){{x,y},{w,h}})
#define BYTES(s) ((ArgandByteView){s,sizeof(s)-1})

static const ArgandCellStyle ink = {.foreground={255,255,255,255},.background={0}};

static ArgandFrame *make_frame(uint32_t columns, uint32_t rows)
{
    ArgandFrame *frame;
    CHECK(argand_frame_create(NULL,(ArgandCellSize){columns,rows},&frame) == ARGAND_RESULT_OK);
    return frame;
}

static ArgandCellView cell(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView result;
    CHECK(argand_frame_cell(frame,POINT(x,y),&result) == ARGAND_RESULT_OK);
    return result;
}

static bool glyph(ArgandCellView cell, ArgandByteView expected)
{
    return cell.glyph.count == expected.count && (!expected.count ||
        memcmp(cell.glyph.data, expected.data, expected.count) == 0);
}

static void styled_text(void)
{
    static const char text[] = "e\xcc\x81\t\xe7\x95\x8c " "\xd7\x90\xd7\x91";
    const ArgandTextLayoutOptions layout_options = {
        .width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}, .tab_stop=4, .base_direction=ARGAND_DIRECTION_LTR
    };
    ArgandTextLayout *layout;
    CHECK(argand_text_layout_create_borrowed(NULL,BYTES(text),&layout_options,&layout) == ARGAND_RESULT_OK);
    CHECK(argand_text_layout_source(layout).count == sizeof(text)-1);
    ArgandFrame *frame = make_frame(12,2);
    ArgandSurfaceView root;
    CHECK(argand_surface_root(frame,&root) == ARGAND_RESULT_OK);

    const ArgandPaint tint = {.kind=ARGAND_PAINT_SOLID,.content.solid={.space=ARGAND_COLOR_SRGB,.channel={1,0,0},.alpha=1},.opacity=1};
    ArgandTextPaintSpan spans[] = {
        {.source={0,3},.style={.color=ink,.owner=18}},
        {.source={0,1},.style={.color=ink,.owner=19,.foreground=&tint}},
        {.source={1,3},.style={.color=ink,.owner=20}},
        {.source={3,4},.style={.color={.foreground={255,255,255,255},.background={30,45,55,255}},.owner=21}},
        {.source={4,7},.style={.color={.foreground={0,255,0,255},.background={60,40,20,255}},.owner=22}},
        {.source={8,10},.style={.color={.foreground={0,0,255,255},.background={0}},.owner=23}}
    };
    const ArgandTextPaintOptions styles = {.base={.color=ink,.owner=7}, .spans=spans,
                                           .count=sizeof spans/sizeof spans[0]};
    CHECK(argand_text_paint(&root,POINT(0,0),layout,&styles) == ARGAND_RESULT_OK);
    CHECK(glyph(cell(frame,0,0),BYTES("e\xcc\x81")) && cell(frame,0,0).owner == 19 &&
          cell(frame,0,0).style.foreground.red == 255 && cell(frame,0,0).style.foreground.green == 0);
    for (int x=1;x<4;++x) CHECK(glyph(cell(frame,x,0),BYTES(" ")) && cell(frame,x,0).owner == 21);
    CHECK(glyph(cell(frame,4,0),BYTES("\xe7\x95\x8c")) && cell(frame,5,0).lead.x == 4 &&
          cell(frame,5,0).owner == 22);
    CHECK(glyph(cell(frame,7,0),BYTES("\xd7\x91")) && cell(frame,7,0).owner == 7);
    CHECK(glyph(cell(frame,8,0),BYTES("\xd7\x90")) && cell(frame,8,0).owner == 23);

    ArgandSurfaceView clip;
    CHECK(argand_surface_child(&root,RECT(5,1,1,1),NULL,&clip) == ARGAND_RESULT_OK);
    CHECK(argand_text_paint(&clip,POINT(-5,0),layout,&styles) == ARGAND_RESULT_OK);
    CHECK(!cell(frame,5,1).glyph_columns && cell(frame,5,1).style.background.red == 60 &&
          cell(frame,5,1).owner == 22 && !cell(frame,4,1).style.background.alpha);

    const char *borrow = cell(frame,0,0).glyph.data;
    const ArgandPaint invalid = {.kind=ARGAND_PAINT_SOLID,.opacity=2};
    spans[4].style.foreground = &invalid;
    CHECK(argand_text_paint(&root,POINT(1,0),layout,&styles) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(cell(frame,0,0).glyph.data == borrow && glyph(cell(frame,1,0),BYTES(" ")));
    spans[4].source.end = 100;
    CHECK(argand_text_paint(&root,POINT(0,0),layout,&styles) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(cell(frame,0,0).glyph.data == borrow);
    argand_frame_destroy(frame);
    argand_text_layout_destroy(layout);
}

static void cells_and_images(void)
{
    char original[] = "\xe7\x95\x8c";
    const ArgandPlacedGlyph cells[] = {
        {.position=POINT(0,0),.glyph=BYTES(original),.columns=2,.style={.foreground={255,0,0,255},.background={0}},.owner=31},
        {.position=POINT(1,0),.glyph={0},.columns=0,.style={.foreground={0},.background={0,255,0,255}},.owner=32},
        {.position=POINT(2,0),.glyph=BYTES("Z"),.columns=1,.style={.foreground={0,0,255,255},.background={0}},.owner=33}
    };
    ArgandFrame *frame;
    CHECK(argand_frame_from_cells(NULL,(ArgandCellSize){3,1},cells,3,&frame) == ARGAND_RESULT_OK);
    original[0] = 'X';
    CHECK(glyph(cell(frame,1,0),BYTES("\xe7\x95\x8c")) && cell(frame,1,0).owner == 31 &&
          cell(frame,1,0).style.background.green == 255);
    const ArgandPlacedGlyph bad = {.position=POINT(0,0),.glyph=BYTES("x"),.columns=0,.style={.foreground={0},.background={0}},.owner=0};
    CHECK(argand_frame_from_cells(NULL,(ArgandCellSize){1,1},&bad,1,&frame) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_size(frame).columns == 3);
    argand_frame_destroy(frame);

    const ArgandRgba pixels[] = {{255,0,0,255},{0,0,255,0},{0,0,0,0},
                                 {2,2,2,255},{9,9,9,255}};
    ArgandImageView image = {.pixels=pixels,.size={2,2},.stride=3,.count=5};
    ArgandImageSampling sampling = {.filter=ARGAND_IMAGE_BILINEAR,.horizontal=ARGAND_PAINT_PAD,.vertical=ARGAND_PAINT_PAD};
    ArgandRgba color;
    CHECK(argand_image_sample(&image,sampling,.5,.25,&color) == ARGAND_RESULT_OK &&
          color.red == 255 && color.blue == 0 && color.alpha == 128);
    CHECK(argand_image_sample(&image,sampling,.5,.75,&color) == ARGAND_RESULT_OK && color.red == 6);
    sampling.horizontal = ARGAND_PAINT_REPEAT;
    CHECK(argand_image_sample(&image,sampling,0,.75,&color) == ARGAND_RESULT_OK && color.red == 6);
    sampling.horizontal = ARGAND_PAINT_REFLECT;
    CHECK(argand_image_sample(&image,sampling,-.25,.75,&color) == ARGAND_RESULT_OK && color.red == 2);
    sampling.filter = ARGAND_IMAGE_NEAREST;
    CHECK(argand_image_sample(&image,sampling,nextafter(.5,0),.75,&color) == ARGAND_RESULT_OK && color.red == 2);
    CHECK(argand_image_sample(&image,sampling,.5,.75,&color) == ARGAND_RESULT_OK && color.red == 9);
    image.count = 4;
    CHECK(argand_image_sample(&image,sampling,.5,.75,&color) == ARGAND_RESULT_INSUFFICIENT_BUFFER &&
          color.red == 9);
    image.count = 5;
    CHECK(argand_image_rasterize(&image,sampling,(ArgandCellSize){3,5},ARGAND_GLYPHS_BRAILLE,42,NULL,&frame) ==
          ARGAND_RESULT_OK);
    CHECK(argand_frame_size(frame).columns == 2 && argand_frame_size(frame).rows == 2);
    CHECK(cell(frame,1,1).owner == 42 && glyph(cell(frame,1,1),BYTES("\xe2\xa0\x81")));
    argand_frame_destroy(frame);
}

static void texture_edge_midpoints(void)
{
    const ArgandRgba pixels[] = {{0,0,0,8},{0,0,0,3},{0,0,0,255},{1,1,1,255}};
    const ArgandRgba alpha_plane[] = {{0,0,0,8},{0,0,0,3},{0,0,0,2},{0,0,0,9}};
    const ArgandRgba color_plane[] = {{0,0,0,255},{2,2,2,255},{5,5,5,255},{3,3,3,255}};
    const ArgandImageView alpha_image = {.pixels=alpha_plane,.size={2,2},.stride=2,.count=4};
    const ArgandImageView color_image = {.pixels=color_plane,.size={2,2},.stride=2,.count=4};
    const ArgandImageSampling sampling = {.filter=ARGAND_IMAGE_BILINEAR,.horizontal=ARGAND_PAINT_PAD,.vertical=ARGAND_PAINT_PAD};
    for (unsigned i = 0; i <= 100; ++i) {
        const double perpendicular = i / 100.0;
        ArgandImageView row = {.pixels=pixels,.size={2,1},.stride=2,.count=2};
        ArgandImageView column = {.pixels=pixels,.size={1,2},.stride=1,.count=2};
        ArgandRgba color;
        CHECK(argand_image_sample(&row,sampling,.5,perpendicular,&color) == ARGAND_RESULT_OK &&
              color.alpha == 6);
        CHECK(argand_image_sample(&column,sampling,perpendicular,.5,&color) == ARGAND_RESULT_OK &&
              color.alpha == 6);
        row.pixels = column.pixels = pixels + 2;
        CHECK(argand_image_sample(&row,sampling,.5,perpendicular,&color) == ARGAND_RESULT_OK &&
              color.red == 1 && color.green == 1 && color.blue == 1);
        CHECK(argand_image_sample(&column,sampling,perpendicular,.5,&color) == ARGAND_RESULT_OK &&
              color.red == 1 && color.green == 1 && color.blue == 1);
        CHECK(argand_image_sample(&alpha_image,sampling,.5,perpendicular,&color) == ARGAND_RESULT_OK &&
              color.alpha == 6);
        CHECK(argand_image_sample(&color_image,sampling,perpendicular,.5,&color) == ARGAND_RESULT_OK &&
              color.red == 3 && color.green == 3 && color.blue == 3);
    }
}

typedef struct Output {
    char bytes[1024];
    size_t count, calls, stop;
} Output;

static ArgandResult collect(void *context, ArgandByteView bytes)
{
    Output *output = context;
    if (++output->calls == output->stop) return ARGAND_RESULT_TRANSPORT_FAILED;
    if (bytes.count > sizeof(output->bytes)-1-output->count) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    memcpy(output->bytes+output->count,bytes.data,bytes.count);
    output->count += bytes.count;
    output->bytes[output->count] = 0;
    return ARGAND_RESULT_OK;
}

static void sinks(void)
{
    ArgandFrame *frame = make_frame(5,2);
    CHECK(argand_frame_set_glyph(frame,POINT(0,0),BYTES("\xe7\x95\x8c"),2,ink,1) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame,POINT(2,0),BYTES("\xe2\x96\x80"),1,ink,2) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame,POINT(3,0),BYTES("\xe2\xa0\x81"),1,ink,3) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame,POINT(4,0),BYTES("X"),1,ink,4) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame,POINT(0,1),BYTES("\x1b"),1,ink,9) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    Output output = {0};
    ArgandAnsiPresenter presenter = {
        .capabilities={.color=ARGAND_COLOR_TRUECOLOR,.utf8=true,.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
        .matte={8,16,24,255},.write=collect,.write_context=&output
    };
    const ArgandFrameSink sink = {.context=&presenter,.present=argand_ansi_present};
    CHECK(argand_frame_present(&sink,frame,NULL,9) == ARGAND_RESULT_OK);
    CHECK(!strcmp(output.bytes,"\xe7\x95\x8c" "??X\n     \n"));
    /* Each set stands alone: with braille alone the half block is replaced and the dot kept, and the other way round. */
    presenter.capabilities.glyphs = ARGAND_GLYPH_SET_BRAILLE;
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,9) == ARGAND_RESULT_OK && !strcmp(output.bytes,"\xe7\x95\x8c" "?\xe2\xa0\x81X\n     \n"));
    presenter.capabilities.glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS;
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,9) == ARGAND_RESULT_OK && !strcmp(output.bytes,"\xe7\x95\x8c" "\xe2\x96\x80?X\n     \n"));
    /* The sets a cell fit uses say nothing of what a terminal shows. */
    presenter.capabilities.glyphs = ARGAND_GLYPH_SET_FINEST;
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,9) == ARGAND_RESULT_OK && !strcmp(output.bytes,"\xe7\x95\x8c" "??X\n     \n"));
    presenter.capabilities.glyphs = 0;
    presenter.capabilities.utf8 = false;
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,10) == ARGAND_RESULT_OK && !strcmp(output.bytes,"????X\n     \n"));
    presenter.capabilities.interactive = true;
    presenter.capabilities.utf8 = true;
    presenter.capabilities.glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE;
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,11) == ARGAND_RESULT_OK &&
          strstr(output.bytes,"\x1b[1;1H") && strstr(output.bytes,"\x1b[2;1H") &&
          strstr(output.bytes,"\x1b[38;2;255;255;255;48;2;8;16;24m") &&
          strstr(output.bytes,"\xe7\x95\x8c\xe2\x96\x80\xe2\xa0\x81X"));
    const ArgandRgba palette[] = {{8,16,24,255},{255,255,255,255}};
    presenter.capabilities.color = ARGAND_COLOR_INDEXED;
    presenter.palette = (ArgandPaletteView){.colors=palette,.count=2};
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_OK &&
          strstr(output.bytes,"\x1b[38;5;1;48;5;0m"));
    /* No palette is the reference xterm palette: the same bytes as passing it. */
    ArgandRgba xterm[ARGAND_XTERM256_COLORS];
    CHECK(argand_xterm256_palette(xterm, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_OK);
    presenter.palette = (ArgandPaletteView){.colors=xterm,.count=ARGAND_XTERM256_COLORS};
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_OK);
    Output given = output;
    presenter.palette = (ArgandPaletteView){0};
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_OK && given.count && output.count == given.count &&
          !memcmp(output.bytes, given.bytes, given.count) && strstr(output.bytes,"\x1b[38;5;"));
    /* Sixteen: the nearest of the first sixteen, by the numbers every terminal of sixteen knows; bright ones from 90 and 100.
     * A palette of fewer is the reference one's sixteen. */
    presenter.capabilities.color = ARGAND_COLOR_SIXTEEN;
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_OK && strstr(output.bytes,"\x1b[97;40m") && !strstr(output.bytes,"8;5;") && !strstr(output.bytes,"8;2;"));
    ArgandRgba swapped[ARGAND_XTERM256_COLORS];
    memcpy(swapped, xterm, sizeof swapped);
    swapped[0] = xterm[15], swapped[15] = xterm[0], swapped[4] = (ArgandRgba){8,16,24,255};
    presenter.palette = (ArgandPaletteView){.colors=swapped,.count=ARGAND_XTERM256_COLORS};
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_OK && strstr(output.bytes,"\x1b[30;44m"));
    presenter.palette = (ArgandPaletteView){.colors=palette,.count=2};
    output = (Output){0};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_OK && strstr(output.bytes,"\x1b[97;40m"));
    presenter.capabilities.color = (ArgandColorMode)(ARGAND_COLOR_SIXTEEN + 1);
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_INVALID_ARGUMENT);
    presenter.capabilities.color = ARGAND_COLOR_INDEXED;
    /* A palette that is there must be whole: entries for its count, at most 256, all opaque. */
    presenter.palette = (ArgandPaletteView){.colors=NULL,.count=2};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_INVALID_ARGUMENT);
    presenter.palette = (ArgandPaletteView){.colors=xterm,.count=ARGAND_XTERM256_COLORS + 1};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_INVALID_ARGUMENT);
    xterm[7].alpha = 128;
    presenter.palette = (ArgandPaletteView){.colors=xterm,.count=ARGAND_XTERM256_COLORS};
    CHECK(argand_frame_present(&sink,frame,NULL,12) == ARGAND_RESULT_INVALID_ARGUMENT);
    presenter.capabilities.color = ARGAND_COLOR_MONO;
    output = (Output){.stop=3};
    CHECK(argand_frame_present(&sink,frame,NULL,13) == ARGAND_RESULT_TRANSPORT_FAILED && output.calls == 3);
    CHECK(argand_frame_present(NULL,frame,NULL,0) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_frame_destroy(frame);
}

typedef struct Recorder {
    const ArgandFrame *frame;
    const ArgandDamageView *damage;
    ArgandTimeUs now;
    size_t calls;
} Recorder;

static ArgandResult record(void *context, const ArgandFrame *frame, const ArgandDamageView *damage, ArgandTimeUs now)
{
    Recorder *recorder = context;
    recorder->frame = frame;
    recorder->damage = damage;
    recorder->now = now;
    ++recorder->calls;
    return ARGAND_RESULT_OK;
}

/* A sink is given the damage it was passed, as it was passed; damage no presenter may take is refused first. */
static void sink_damage(void)
{
    ArgandFrame *frame = make_frame(6,3);
    Recorder recorder = {0};
    const ArgandFrameSink sink = {.context=&recorder,.present=record};
    CHECK(argand_frame_present(&sink,frame,NULL,5) == ARGAND_RESULT_OK && recorder.calls == 1 &&
          recorder.frame == frame && !recorder.damage && recorder.now == 5);
    const ArgandCellRect rects[ARGAND_DAMAGE_RECTS + 1] = {{.origin={1,1},.size={2,1}}};
    ArgandDamageView damage = {.generation=4,.reason=ARGAND_DAMAGE_PARTIAL,.rects=rects,.count=1};
    CHECK(argand_frame_present(&sink,frame,&damage,6) == ARGAND_RESULT_OK && recorder.calls == 2 &&
          recorder.damage == &damage && recorder.damage->generation == 4 && recorder.damage->rects == rects);
    damage = (ArgandDamageView){.generation=5,.reason=ARGAND_DAMAGE_GAP};
    CHECK(argand_frame_present(&sink,frame,&damage,7) == ARGAND_RESULT_OK && recorder.calls == 3);

    /* Refused, and the sink is not called. */
    const ArgandDamageView refused[] = {
        {.reason=(ArgandDamageReason)(ARGAND_DAMAGE_GAP + 1)},
        {.reason=ARGAND_DAMAGE_PARTIAL,.rects=rects,.count=ARGAND_DAMAGE_RECTS + 1},
        {.reason=ARGAND_DAMAGE_PARTIAL,.count=1},
    };
    for (size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i)
        CHECK(argand_frame_present(&sink,frame,&refused[i],8) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(recorder.calls == 3);

    /* argand_ansi_present writes every cell whatever the damage says, and refuses what the sink path refuses. */
    CHECK(argand_frame_set_glyph(frame,POINT(0,0),BYTES("A"),1,ink,1) == ARGAND_RESULT_OK);
    CHECK(argand_frame_set_glyph(frame,POINT(5,2),BYTES("Z"),1,ink,2) == ARGAND_RESULT_OK);
    Output whole = {0}, partial = {0};
    ArgandAnsiPresenter presenter = {
        .capabilities={.color=ARGAND_COLOR_TRUECOLOR,.interactive=true,.utf8=true,
                       .width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
        .matte={8,16,24,255},.write=collect,.write_context=&whole
    };
    CHECK(argand_ansi_present(&presenter,frame,NULL,0) == ARGAND_RESULT_OK);
    presenter.write_context = &partial;
    damage = (ArgandDamageView){.generation=9,.reason=ARGAND_DAMAGE_PARTIAL,.rects=rects,.count=1};
    CHECK(argand_ansi_present(&presenter,frame,&damage,0) == ARGAND_RESULT_OK);
    CHECK(whole.count && whole.count == partial.count && !memcmp(whole.bytes,partial.bytes,whole.count) &&
          strchr(partial.bytes,'A') && strchr(partial.bytes,'Z'));
    partial = (Output){0};
    for (size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i)
        CHECK(argand_ansi_present(&presenter,frame,&refused[i],0) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(partial.calls == 0);
    argand_frame_destroy(frame);
}

static void sink_grapheme_boundaries(void)
{
    const ArgandPlacedGlyph cells[] = {
        {.position=POINT(0,0),.glyph=BYTES("\xf0\x9f\x87\xba"),.columns=2,.style=ink,.owner=1},
        {.position=POINT(2,0),.glyph=BYTES("\xf0\x9f\x87\xb8"),.columns=2,.style=ink,.owner=1},
        {.position=POINT(0,1),.glyph=BYTES("\xf0\x9f\x91\xa9\xe2\x80\x8d"),.columns=2,.style=ink,.owner=1},
        {.position=POINT(2,1),.glyph=BYTES("\xf0\x9f\x92\xbb"),.columns=2,.style=ink,.owner=1},
        {.position=POINT(0,2),.glyph=BYTES("\xe1\x84\x80"),.columns=2,.style=ink,.owner=1},
        {.position=POINT(2,2),.glyph=BYTES("\xe1\x85\xa1"),.columns=1,.style=ink,.owner=1},
        {.position=POINT(3,2),.glyph=BYTES("D"),.columns=1,.style=ink,.owner=1},
        {.position=POINT(0,3),.glyph=BYTES("\xf0\x9f\x87\xba\xf0\x9f\x87\xb8"),.columns=2,.style=ink,.owner=1},
        {.position=POINT(2,3),.glyph=BYTES("X"),.columns=1,.style=ink,.owner=1},
        {.position=POINT(3,3),.glyph=BYTES("\xe1\x86\xa8"),.columns=1,.style=ink,.owner=1},
        {.position=POINT(0,4),.glyph=BYTES("A"),.columns=1,.style=ink,.owner=1},
        {.position=POINT(1,4),.glyph=BYTES("\xe1\x85\x9f\xe1\x85\xa1"),.columns=1,.style=ink,.owner=1},
        {.position=POINT(2,4),.glyph=BYTES("B"),.columns=1,.style=ink,.owner=1}
    };
    ArgandFrame *frame;
    CHECK(argand_frame_from_cells(NULL,(ArgandCellSize){4,5},cells,sizeof(cells)/sizeof(*cells),&frame) ==
          ARGAND_RESULT_OK);
    Output output = {0};
    ArgandAnsiPresenter presenter = {
        .capabilities={.utf8=true,.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
        .write=collect,.write_context=&output
    };
    const ArgandFrameSink sink = { .context = &presenter, .present = argand_ansi_present };
    CHECK(argand_frame_present(&sink,frame,NULL,0) == ARGAND_RESULT_OK);
    const char expected[] = "??" "??\n" "\xf0\x9f\x91\xa9\xe2\x80\x8d" "??\n"
                            "\xe1\x84\x80" "?D\n" "\xf0\x9f\x87\xba\xf0\x9f\x87\xb8" "X?\n"
                            "A?B \n";
    CHECK(!strcmp(output.bytes,expected));
    argand_frame_destroy(frame);
}

static void indexed_reference_palette(void)
{
    ArgandRgba colors[ARGAND_XTERM256_COLORS + 1] = {{1,2,3,4}};
    CHECK(argand_xterm256_palette(NULL, ARGAND_XTERM256_COLORS) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_xterm256_palette(colors, ARGAND_XTERM256_COLORS - 1) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    CHECK(colors[0].alpha == 4 && !colors[ARGAND_XTERM256_COLORS - 1].alpha);
    CHECK(argand_xterm256_palette(colors, ARGAND_XTERM256_COLORS + 1) == ARGAND_RESULT_OK);
    CHECK(colors[74].red == 95 && colors[74].green == 175 && colors[74].blue == 215);
    CHECK(colors[232].red == 8 && colors[255].blue == 238 && !colors[256].alpha);
    for (size_t i = 0; i < ARGAND_XTERM256_COLORS; ++i) CHECK(colors[i].alpha == 255);
}

int main(void)
{
    styled_text();
    cells_and_images();
    texture_edge_midpoints();
    sinks();
    sink_damage();
    sink_grapheme_boundaries();
    indexed_reference_palette();
    puts("Styled Unicode, borrowed content, textures, plain and ANSI sinks, and the damage a sink is given passed.");
    return EXIT_SUCCESS;
}
