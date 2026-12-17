#include <argand/canvas.h>
#include <argand/present.h>
#include <argand/text_paint.h>

#include <stdio.h>
#include <string.h>

static ArgandResult write_bytes(void *context, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, context) == bytes.count ?
           ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static ArgandResult make_text(ArgandFrame **out)
{
    static const char source[] = "\xe7\x95\x8c" " caf\xc3\xa9 " "\xd7\x90\xd7\x91" "\n"
                                "Clipped text";
    ArgandTextLayout *layout = NULL;
    ArgandFrame *text = NULL;
    const ArgandTextLayoutOptions options = {
        .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .base_direction = ARGAND_DIRECTION_LTR, .tab_stop = 4
    };
    ArgandResult result = argand_text_layout_create_borrowed(NULL, (ArgandByteView){source, sizeof(source)-1},
                                                       &options, &layout);
    if (result != ARGAND_RESULT_OK) goto done;
    result = argand_frame_create(NULL, argand_text_layout_size(layout), &text);
    if (result != ARGAND_RESULT_OK) goto done;
    ArgandSurfaceView root_text;
    result = argand_surface_root(text, &root_text);
    if (result != ARGAND_RESULT_OK) goto done;
    const ArgandTextPaintSpan spans[] = {
        {{0,3}, {.color={{255,178,88,255},{49,34,55,255}}, .owner=20}},
        {{4,9}, {.color={{118,220,180,255},{0}}, .owner=21}}
    };
    const ArgandTextPaintOptions styles = {
        .base={.color={{237,240,250,255},{0}},.owner=22}, .spans=spans, .count=2
    };
    result = argand_text_paint(&root_text, (ArgandCellPoint){0,0}, layout, &styles);
    if (result != ARGAND_RESULT_OK) goto done;

done:
    argand_text_layout_destroy(layout);
    if (result == ARGAND_RESULT_OK) *out = text;
    else argand_frame_destroy(text);
    return result;
}

static ArgandResult make_diagram(ArgandFrame **out)
{
    ArgandCanvas *canvas;
    ArgandResult result = argand_canvas_create(NULL, (ArgandCellSize){20,4}, &canvas);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCanvasInk ink = {{130,170,255,255},40,NULL};
    result = argand_canvas_line(canvas,(ArgandCellPoint){0,3},(ArgandCellPoint){19,0},ink);
    if (result == ARGAND_RESULT_OK) result = argand_canvas_render(canvas, ARGAND_GLYPHS_BRAILLE, NULL, out);
    argand_canvas_destroy(canvas);
    return result;
}

static ArgandResult paint_title(ArgandFrame *frame, const ArgandFrame *text, const ArgandFrame *diagram, int32_t offset)
{
    ArgandResult result;
    ArgandSurfaceView root, viewport;
    result = argand_surface_root(frame, &root);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandCellRect bounds = {{2,1},{12,2}};
    result = argand_surface_child(&root, bounds, NULL, &viewport);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_surface_fill(&viewport, (ArgandCellRect){{0,0},bounds.size},
                              (ArgandRgba){27,32,51,255}, 30);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandSurfaceLayer text_layer = {
        .source=text, .region={{0,0},argand_frame_size(text)}, .position={offset,0},
        .opacity=1, .owners=ARGAND_SURFACE_OWNERS_SHARED
    };
    result = argand_surface_compose(&viewport, &text_layer, 1);
    if (result != ARGAND_RESULT_OK) return result;

    const ArgandCellStyle marker = {{140,162,200,255},{0}};
    result = argand_surface_glyph(&root,(ArgandCellPoint){1,1},(ArgandByteView){"|",1},1,marker,31);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_surface_glyph(&root,(ArgandCellPoint){14,1},(ArgandByteView){"|",1},1,marker,31);
    if (result != ARGAND_RESULT_OK) return result;

    const ArgandSurfaceLayer ruler = {
        .source=diagram,.region={{0,0},argand_frame_size(diagram)},.position={2,3},
        .opacity=1,.owners=ARGAND_SURFACE_OWNERS_SHARED
    };
    return argand_surface_compose(&root,&ruler,1);
}

static ArgandResult show(const ArgandFrameSink *sink, const ArgandFrame *text, const ArgandFrame *diagram, bool shifted)
{
    ArgandFrame *frame;
    ArgandResult result = argand_frame_create(NULL,(ArgandCellSize){18,4},&frame);
    if (result != ARGAND_RESULT_OK) return result;
    result = paint_title(frame,text,diagram,shifted ? -1 : 0);
    if (result == ARGAND_RESULT_OK) result = argand_frame_present(sink,frame,NULL,shifted ? 0 : 100000);
    argand_frame_destroy(frame);
    if (result == ARGAND_RESULT_OK && fflush(stdout) != 0) return ARGAND_RESULT_TRANSPORT_FAILED;
    return result;
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[1],"0") && strcmp(argv[1],"1") && strcmp(argv[1],"move")) ||
        (strcmp(argv[2],"plain") && strcmp(argv[2],"ansi"))) return 2;
    const bool ansi = !strcmp(argv[2],"ansi"), move = !strcmp(argv[1],"move");
    const bool shifted = move || !strcmp(argv[1],"0");
    ArgandFrame *text = NULL, *diagram = NULL;
    ArgandResult result = make_text(&text);
    if (result == ARGAND_RESULT_OK) result = make_diagram(&diagram);
    ArgandAnsiPresenter presenter = {
        .capabilities = {.color=ARGAND_COLOR_TRUECOLOR,.interactive=ansi,.utf8=true,
                         .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,.width={ARGAND_WIDTH_ONE,ARGAND_WIDTH_TWO}},
        .matte={13,17,26,255}, .write=write_bytes,.write_context=stdout
    };
    const ArgandFrameSink sink = {&presenter, argand_ansi_present};
    if (result == ARGAND_RESULT_OK) result = show(&sink,text,diagram,shifted);
    if (result == ARGAND_RESULT_OK && move) {
        if (getchar() == EOF) result = ARGAND_RESULT_TRANSPORT_FAILED;
        else result = show(&sink,text,diagram,false);
    }
    argand_frame_destroy(diagram);
    argand_frame_destroy(text);
    if (result == ARGAND_RESULT_OK) return 0;
    fprintf(stderr,"presentation failed (%d)\n", result);
    return 4;
}
