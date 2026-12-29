#include <argand/controls.h>
#include <argand/event_rules.h>
#include <argand/posix_host.h>
#include <argand/spatial_mesh.h>
#include <argand/spatial_surface.h>

#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { ORBIT_LEFT = 1, ORBIT_RIGHT, MOVE_MODEL, SELECT_FACE, ORBIT_STEPS = 16 };
enum { TITLE, NOTES_TITLE, MODEL_TITLE, NOTES, MODEL, STATUS, HELP, SLOT_COUNT };

typedef struct ViewFrame {
    ArgandSpatialRaster *raster;
    ArgandCellPoint origin;
} ViewFrame;

typedef struct Bench {
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandSpatialMesh *mesh;
    ArgandNodeId slots[SLOT_COUNT], desired_focus, last_focus;
    ArgandControlStyle style;
    ArgandGlyphStyle sampling;
    ViewFrame current, next;
    unsigned orbit;
    uint64_t object, face;
    bool raised, selected, quit, ascii_mesh;
} Bench;

static ArgandByteView bytes(const char *text)
{
    return (ArgandByteView){text,strlen(text)};
}

static bool same_node(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static ArgandLabelOptions label(const Bench *app, const char *text, ArgandCellStyle color)
{
    return (ArgandLabelOptions){.text=bytes(text),.style={.width=app->style.width,.tab_stop=4,
        .direction=ARGAND_DIRECTION_LTR,.ellipsis=true,.color=color}};
}

static ArgandResult layout_measure(const void *state, ArgandMeasureContext *context,
                                ArgandConstraints constraints, ArgandCellSize *out)
{
    const Bench *app = state;
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
        ArgandCellSize size;
        const ArgandResult status = argand_measure_child(context,app->slots[i],(ArgandConstraints){0},&size);
        if (status != ARGAND_RESULT_OK) return status;
    }
    *out = (ArgandCellSize){constraints.columns.min,constraints.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout_place(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Bench *app = state;
    if (size.columns < 24 || size.rows < 6) return ARGAND_RESULT_OK;
    const uint32_t left = size.columns/2, right = size.columns-left;
    const ArgandCellRect areas[SLOT_COUNT] = {
        {{1,0},{size.columns-2,1}},
        {{1,1},{left-2,1}},
        {{(int32_t)left+1,1},{right-2,1}},
        {{1,2},{left-2,size.rows-4}},
        {{(int32_t)left+1,2},{right-2,size.rows-4}},
        {{1,(int32_t)size.rows-2},{size.columns-2,1}},
        {{1,(int32_t)size.rows-1},{size.columns-2,1}}
    };
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
        const ArgandResult status = argand_layout_place(context,app->slots[i],areas[i],0,NULL);
        if (status != ARGAND_RESULT_OK) return status;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_ascii_mesh(ViewFrame frame, ArgandPaintContext *paint, ArgandCellStyle style)
{
    const ArgandCellSize size = argand_spatial_raster_cell_size(frame.raster);
    for (uint32_t y = 0; y < size.rows; ++y) {
        for (uint32_t x = 0; x < size.columns; ++x) {
            const ArgandCellPoint cell = {(int32_t)x, (int32_t)y};
            bool covered;
            ArgandSpatialCellHit hit;
            ArgandResult result = argand_spatial_raster_cell_hit(frame.raster, cell, &covered, &hit);
            if (result != ARGAND_RESULT_OK) return result;
            if (!covered) continue;
            const ArgandCellPoint at = {frame.origin.x + cell.x, frame.origin.y + cell.y};
            result = argand_paint_glyph(paint, at, (ArgandByteView){"#", 1}, 1, style);
            if (result != ARGAND_RESULT_OK) return result;
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult view_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)assigned;
    const Bench *app = state;
    const ViewFrame frame = app->next.raster ? app->next : app->current;
    if (!frame.raster) return ARGAND_RESULT_OK;
    if (app->ascii_mesh) return paint_ascii_mesh(frame, paint, app->style.normal);
    return argand_spatial_raster_paint(frame.raster, paint, frame.origin, app->sampling);
}

static ArgandResult view_measure(const void *state, ArgandMeasureContext *context,
                              ArgandConstraints constraints, ArgandCellSize *out)
{
    (void)state;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandCellSize){constraints.columns.min,constraints.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult leaf_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)context;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult layout_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)state;
    (void)paint;
    (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult select_cell(const Bench *app, ArgandEventContext *context)
{
    ArgandCellPoint point;
    if (!app->current.raster || !argand_event_local_position(context,&point)) return ARGAND_RESULT_OK;
    const ArgandCellSize size = argand_spatial_raster_cell_size(app->current.raster);
    const int64_t x = (int64_t)point.x-app->current.origin.x, y = (int64_t)point.y-app->current.origin.y;
    bool found = false;
    ArgandSpatialCellHit hit;
    if (x >= 0 && y >= 0 && x < size.columns && y < size.rows) {
        const ArgandResult status = argand_spatial_raster_cell_hit(app->current.raster,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                                                   &found,&hit);
        if (status != ARGAND_RESULT_OK) return status;
    }
    const ArgandIntentField fields[] = {
        {.id=1,.value={.kind=ARGAND_VALUE_BOOL,.as.flag=found}},
        {.id=2,.value={.kind=ARGAND_VALUE_U64,.as.u64=found ? hit.sample.object_id : 0}},
        {.id=3,.value={.kind=ARGAND_VALUE_U64,.as.u64=found ? hit.sample.primitive_id : 0}}
    };
    return argand_event_emit_fields(context,SELECT_FACE,fields,sizeof(fields)/sizeof(fields[0]));
}

static ArgandResult view_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const Bench *app = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && event->data.pointer.button == ARGAND_BUTTON_PRIMARY) {
        reply->consume = reply->focus = true;
        return select_cell(app,context);
    }
    if (event->kind != ARGAND_EVENT_KEY || event->data.key.state == ARGAND_KEY_RELEASE ||
        event->data.key.modifiers) return ARGAND_RESULT_OK;
    const uint32_t key = event->data.key.key;
    const uint32_t action = key == ARGAND_KEY_LEFT ? ORBIT_LEFT : key == ARGAND_KEY_RIGHT ? ORBIT_RIGHT :
                            key == ARGAND_KEY_ENTER ? MOVE_MODEL : 0;
    if (!action) return ARGAND_RESULT_OK;
    reply->consume = true;
    return argand_event_emit(context,action,(ArgandByteView){0});
}

static ArgandResult make_mesh(ArgandSpatialMesh **out)
{
    const ArgandSpatialVertex vertices[] = {
        {.position={-1.2,-.65,0},.uv={0,1}}, {.position={1.2,-.65,0},.uv={1,1}},
        {.position={1.05,.65,-.2},.uv={1,0}}, {.position={-.85,.7,-.15},.uv={0,0}},
        {.position={.15,.10,.7},.uv={.5,.5}}
    };
    const ArgandSpatialFace faces[] = {{.indices={0,1,4},.primitive_id=10},{.indices={1,2,4},.primitive_id=11},{.indices={2,3,4},.primitive_id=12},{.indices={3,0,4},.primitive_id=13}};
    const ArgandSpatialMeshData mesh = {.vertices=vertices,.vertex_count=5,.faces=faces,.face_count=4};
    return argand_spatial_mesh_create(NULL,&mesh,out);
}

static ArgandResult set_status(Bench *app, ArgandNodeId focus)
{
    char picked[48] = "Click a face";
    if (app->selected)
        (void)snprintf(picked,sizeof(picked),"Object %" PRIu64 " / face %" PRIu64,app->object,app->face);
    char line[120];
    const char *name = same_node(focus,app->slots[MODEL]) ? "View" : "Editor";
    (void)snprintf(line,sizeof(line),"%s  |  Orbit %u  |  %s  |  %s",name,app->orbit,
                   app->raised ? "Raised" : "Level",picked);
    const ArgandLabelOptions options = label(app,line,app->style.focused);
    return argand_label_set(app->tree,app->slots[STATUS],&options);
}

static ArgandResult build(Bench *app)
{
    static const ArgandComponentOps layout_ops = {.measure=layout_measure,.layout=layout_place,.paint=layout_paint};
    static const ArgandComponentOps view_ops = {
        .measure=view_measure,.layout=leaf_layout,.paint=view_paint,.event=view_event
    };
    const ArgandMountOptions passive = {.enabled=true,.focusable=false,.hit_testable=false}, interactive = {.enabled=true,.focusable=true,.hit_testable=true};
    const ArgandEditorOptions options = {.lines=ARGAND_EDITOR_MULTILINE,.read_only=false};
    const ArgandEditorBinding bindings[] = {
        {.chord={.key=ARGAND_KEY_LEFT,.modifiers=0},.action=ARGAND_EDITOR_ACTION_MOVE,.move=ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER,.slot=0,.extend=false,.repeat=true},
        {.chord={.key=ARGAND_KEY_RIGHT,.modifiers=0},.action=ARGAND_EDITOR_ACTION_MOVE,.move=ARGAND_TEXT_MOVE_NEXT_CLUSTER,.slot=0,.extend=false,.repeat=true},
        {.chord={.key=ARGAND_KEY_BACKSPACE,.modifiers=0},.action=ARGAND_EDITOR_ACTION_DELETE_PREVIOUS,.move=0,.slot=0,.extend=false,.repeat=true}
    };
    const ArgandEditorKeyMap keys = {.bindings=bindings,.count=sizeof(bindings)/sizeof(bindings[0]),.registers=NULL};
    ArgandResult status = argand_tree_create(NULL,&app->tree);
    if (status == ARGAND_RESULT_OK) status = make_mesh(&app->mesh);
    if (status == ARGAND_RESULT_OK) status = argand_editor_create(NULL,bytes("Material: clay\n"),&options,&app->editor);
    if (status == ARGAND_RESULT_OK) status = argand_editor_move(app->editor,ARGAND_TEXT_MOVE_DOCUMENT_END,false);
    ArgandNodeId layout;
    if (status == ARGAND_RESULT_OK)
        status = argand_tree_mount(app->tree,(ArgandNodeId){0},&layout_ops,app,passive,&layout);
    const char *titles[SLOT_COUNT] = {
        [TITLE]="Model bench",[NOTES_TITLE]="Notes",[MODEL_TITLE]="Mesh view",
        [STATUS]="Editor  |  Orbit 0  |  Level  |  Click a face",
        [HELP]="Tab switches panes  |  Arrows orbit  |  Enter lifts  |  Ctrl+Q quits"
    };
    for (unsigned i = 0; i < SLOT_COUNT && status == ARGAND_RESULT_OK; ++i) {
        if (i == NOTES) {
            const ArgandEditorViewOptions view = {
                .editor=app->editor,.keys=&keys,.style=&app->style,.wrap=ARGAND_WRAP_WORD,
                .follow_caret=true,.show_caret=true
            };
            status = argand_editor_view_mount(app->tree,layout,interactive,&view,&app->slots[i]);
        } else if (i == MODEL) {
            status = argand_tree_mount(app->tree,layout,&view_ops,app,interactive,&app->slots[i]);
        } else {
            const ArgandCellStyle color = i == HELP ? app->style.normal : app->style.focused;
            const ArgandLabelOptions text = label(app,titles[i],color);
            status = argand_label_mount(app->tree,layout,passive,&text,&app->slots[i]);
        }
    }
    app->desired_focus = app->slots[NOTES];
    return status;
}

static ArgandResult stage_scene(Bench *app)
{
    ArgandNodeGeometry view;
    ArgandResult status = argand_tree_geometry(app->tree,app->slots[MODEL],&view);
    if (status != ARGAND_RESULT_OK) return status;
    const ArgandCellSize area = view.placed ? view.bounds.size : (ArgandCellSize){0};
    const uint32_t columns = area.columns > 64 ? 64 : area.columns;
    const uint32_t rows = area.rows > 24 ? 24 : area.rows;
    const ArgandCellPoint origin = {(int32_t)((area.columns-columns)/2),(int32_t)((area.rows-rows)/2)};
    ArgandSpatialCamera camera;
    const double azimuth = app->orbit*(0x1.921fb54442d18p2/ORBIT_STEPS);
    status = argand_spatial_camera_orbit((ArgandVec3){0,0,0},4,azimuth,.18,&camera);
    const ArgandSpatialSurfaceMotion lift = {.linear_velocity={0,.53,0}};
    ArgandSpatialTransform transform;
    if (status == ARGAND_RESULT_OK) status = argand_spatial_surface_pose(&lift,app->raised ? 1 : 0,&transform);
    static const ArgandRgba colors[] = {{244,153,108,255},{133,204,237,255},
                                        {157,182,228,255},{224,131,116,255}};
    const ArgandImageView texture = {.pixels=colors,.size={2,2},.stride=2,.count=4};
    const ArgandSpatialMeshInstance model = {
        .mesh=app->mesh,.transform=&transform,.object_id=401,.tint={255,255,255,255},
        .texture=&texture,.sampling={.filter=ARGAND_IMAGE_BILINEAR,.horizontal=ARGAND_PAINT_PAD,.vertical=ARGAND_PAINT_PAD}
    };
    const double aspect = columns && rows ? (double)columns/(2*rows) : 1;
    const ArgandSpatialRasterOptions opts = {
        .projection={.kind=ARGAND_SPATIAL_PERSPECTIVE,.half_width=.35*aspect,.half_height=.35,.near_depth=.1,.far_depth=16},.camera=&camera,
        .samples={2*columns,4*rows},.background={21,27,41,255},.sample_limit=64*24*8,.triangle_limit=4
    };
    ArgandSpatialRaster *raster = NULL;
    if (status == ARGAND_RESULT_OK) status = argand_spatial_rasterize(NULL,&opts,&model,1,&raster);
    if (status == ARGAND_RESULT_OK) status = argand_tree_invalidate(app->tree,app->slots[MODEL],ARGAND_INVALIDATE_PAINT);
    if (status == ARGAND_RESULT_OK) {
        argand_spatial_raster_destroy(app->next.raster);
        app->next = (ViewFrame){raster,origin};
    } else argand_spatial_raster_destroy(raster);
    return status;
}

static void commit_view(Bench *app)
{
    if (app->next.raster) {
        argand_spatial_raster_destroy(app->current.raster);
        app->current = app->next;
        app->next = (ViewFrame){0};
    }
}

static ArgandResult update_status(Bench *app, bool changed)
{
    const ArgandNodeId focus = argand_tree_focus(app->tree);
    if (focus.tree) app->desired_focus = focus;
    if (!changed && same_node(app->last_focus,focus)) return ARGAND_RESULT_OK;
    const ArgandResult status = set_status(app,focus);
    if (status == ARGAND_RESULT_OK) app->last_focus = focus;
    return status;
}

static ArgandResult after_resize(void *context, ArgandCellSize size)
{
    Bench *app = context;
    ArgandResult status = stage_scene(app);
    if (status == ARGAND_RESULT_OK && !argand_tree_focus(app->tree).tree) {
        ArgandNodeGeometry geometry;
        status = argand_tree_geometry(app->tree,app->desired_focus,&geometry);
        if (status == ARGAND_RESULT_OK && geometry.enabled && geometry.clip.size.columns && geometry.clip.size.rows)
            status = argand_tree_set_focus(app->tree,app->desired_focus);
    }
    if (status == ARGAND_RESULT_OK) status = update_status(app,true);
    /* Commit raster and focus before this host step reads its input batch. */
    if (status == ARGAND_RESULT_OK) status = argand_tree_publish(app->tree,size);
    if (status == ARGAND_RESULT_OK) commit_view(app);
    return status;
}

static ArgandResult after_input(void *context, const ArgandDispatchResult *dispatch)
{
    (void)dispatch;
    Bench *app = context;
    bool redraw = false, changed = false;
    ArgandEventIntentView intent;
    while (argand_tree_peek_event_intent(app->tree,&intent)) {
        if (same_node(intent.intent.source,app->slots[MODEL])) {
            switch (intent.intent.kind) {
            case ORBIT_RIGHT: app->orbit = (app->orbit+1)%ORBIT_STEPS; redraw = true; break;
            case ORBIT_LEFT: app->orbit = (app->orbit+ORBIT_STEPS-1)%ORBIT_STEPS; redraw = true; break;
            case MOVE_MODEL: app->raised = !app->raised; redraw = true; break;
            case SELECT_FACE:
                if (intent.payload_kind == ARGAND_INTENT_FIELDS && intent.field_count == 3) {
                    app->selected = intent.fields[0].value.as.flag;
                    app->object = intent.fields[1].value.as.u64;
                    app->face = intent.fields[2].value.as.u64;
                    changed = true;
                }
                break;
            default: break;
            }
        }
        argand_tree_pop_intent(app->tree);
    }
    const ArgandResult status = redraw ? stage_scene(app) : ARGAND_RESULT_OK;
    return status == ARGAND_RESULT_OK ? update_status(app,changed || redraw) : status;
}

static ArgandResult quit_key(void *context, const ArgandEvent *key, ArgandByteView text)
{
    (void)text;
    Bench *app = context;
    if (key->data.key.state == ARGAND_KEY_PRESS) app->quit = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult current_time(ArgandTimeUs *out)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC,&now)) return ARGAND_RESULT_TRANSPORT_FAILED;
    *out = (ArgandTimeUs)now.tv_sec*1000000+(ArgandTimeUs)now.tv_nsec/1000;
    return ARGAND_RESULT_OK;
}

static ArgandResult wait_input(ArgandPosixHost *host)
{
    ArgandTimeUs now, deadline;
    ArgandResult status = current_time(&now);
    if (status != ARGAND_RESULT_OK) return status;
    ArgandTimeUs wait = 40000;
    if (argand_posix_host_input_deadline(host,&deadline)) {
        if (now >= deadline) return ARGAND_RESULT_OK;
        if (deadline-now < wait) wait = deadline-now;
    }
    struct pollfd input = {STDIN_FILENO,POLLIN,0};
    return poll(&input,1,(int)((wait+999)/1000)) < 0 && errno != EINTR ?
        ARGAND_RESULT_TRANSPORT_FAILED : ARGAND_RESULT_OK;
}

static ArgandResult run(Bench *app, const ArgandPosixTerminalReport *terminal, int *signal)
{
    const ArgandTerminalCapabilities capabilities = terminal->capabilities;
    ArgandRgba indexed[ARGAND_XTERM256_COLORS];
    ArgandPaletteView palette = {0};
    if (capabilities.color == ARGAND_COLOR_INDEXED) {
        const ArgandResult status = argand_xterm256_palette(indexed,ARGAND_XTERM256_COLORS);
        if (status != ARGAND_RESULT_OK) return status;
        palette = (ArgandPaletteView){.colors=indexed,.count=ARGAND_XTERM256_COLORS};
    }
    const ArgandPosixHostOptions options = {
        .input_fd=STDIN_FILENO,.output_fd=STDOUT_FILENO,.capabilities=capabilities,.palette=palette,
        .color_reason=terminal->color_reason,.ask_color=terminal->ask_color,
        .matte={13,17,28,255},.output_timeout_ms=250,.alternate_screen=true,.hide_cursor=true,.catch_signals=true,
        .reserved_key=quit_key,.reserved_context=app,.after_input=after_input,.input_context=app
    };
    const ArgandKeyChord quit = {.key='q',.modifiers=ARGAND_MOD_CONTROL};
    const ArgandDispatchPolicy policy = {.reserved=&quit,.reserved_count=1,.traverse_focus=true};
    ArgandTimeUs now;
    ArgandPosixHost *host = NULL;
    ArgandResult status = current_time(&now);
    if (status == ARGAND_RESULT_OK) status = argand_posix_host_open(app->tree,now,NULL,&options,&host);
    if (status == ARGAND_RESULT_OK) status = argand_posix_host_set_after_resize(host,after_resize,app);
    while (status == ARGAND_RESULT_OK && !app->quit && !*signal) {
        status = current_time(&now);
        if (status != ARGAND_RESULT_OK) break;
        ArgandPosixStep step = {0};
        status = argand_posix_host_step(host,now,&policy,&step);
        *signal = step.signal_number;
        if (status != ARGAND_RESULT_OK || app->quit || *signal) break;
        if (step.presented) commit_view(app);
        status = wait_input(host);
    }
    if (host) {
        const ArgandResult cleanup = argand_posix_host_close(host);
        argand_posix_host_destroy(host);
        if (status == ARGAND_RESULT_OK) status = cleanup;
    }
    return status;
}

int main(void)
{
    ArgandPosixTerminalReport terminal;
    ArgandResult status = argand_posix_terminal_probe(STDIN_FILENO,STDOUT_FILENO,NULL,&terminal);
    if (status != ARGAND_RESULT_OK || !terminal.host_available) {
        fprintf(stderr,"model_bench requires a terminal on stdin and stdout\n");
        return EXIT_FAILURE;
    }
    const ArgandGlyphStyle sampling = terminal.capabilities.glyphs & ARGAND_GLYPH_SET_BRAILLE ? ARGAND_GLYPHS_BRAILLE :
                                     terminal.capabilities.glyphs & ARGAND_GLYPH_SET_HALF_BLOCKS ? ARGAND_GLYPHS_HALF_BLOCK : ARGAND_GLYPHS_CELL;
    Bench app = {.style=argand_control_style_default(),.sampling=sampling,
                 .ascii_mesh=sampling == ARGAND_GLYPHS_CELL && terminal.capabilities.color == ARGAND_COLOR_MONO};
    app.style.width = terminal.capabilities.width;
    status = build(&app);
    int signal = 0;
    if (status == ARGAND_RESULT_OK) status = run(&app,&terminal,&signal);
    argand_tree_destroy(app.tree);
    argand_editor_destroy(app.editor);
    argand_spatial_mesh_destroy(app.mesh);
    argand_spatial_raster_destroy(app.current.raster);
    argand_spatial_raster_destroy(app.next.raster);
    if (status != ARGAND_RESULT_OK) {
        fprintf(stderr,"model_bench stopped with Argand status %d\n",(int)status);
        return EXIT_FAILURE;
    }
    return signal ? 128+signal : EXIT_SUCCESS;
}
