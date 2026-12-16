#define _POSIX_C_SOURCE 200809L

#include <argand/controls.h>
#include <argand/field.h>
#include <argand/graph.h>
#include <argand/layout.h>
#include <argand/deposit.h>
#include <argand/plot.h>
#include <argand/posix_host.h>
#include <argand/text_effect.h>
#include <argand/window.h>

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define BYTES(s) ((ArgandByteView){(s),sizeof(s)-1})
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"survey terminal line %d: %s\n",__LINE__,#test); exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

enum { CONTACT_AT = 100000, TEXT_DURATION = 160000, HOLD = 120000 };
static const ArgandWidthPolicy width = {.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO};
static const ArgandMountOptions passive = {.enabled=true,.focusable=false,.hit_testable=false}, interactive = {.enabled=true,.focusable=true,.hit_testable=true};

typedef struct App App;
typedef struct Weather {
    App *app;
    ArgandParticleEmitter *falling;
    /* The pile: both contacts merge into one cell-keyed tile of the store
     * whose retention is the hold; its expiry releases a particle. */
    ArgandDeposits *deposits;
    ArgandParticleEmitter *release;
    ArgandRgba release_color;
    ArgandTextLayout *title;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    bool landed;
} Weather;

struct App {
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId workspace, notes, entry, charts, graph, plot, weather_window, weather_leaf;
    ArgandNodeId last_focus;
    Weather *weather;
    unsigned updates, removals, selections;
    ArgandGraphId last_selected;
    bool quit;
};

static void consider(ArgandDeadline *next, ArgandDeadline candidate)
{
    if (candidate.scheduled && (!next->scheduled || candidate.at < next->at)) *next = candidate;
}

static ArgandResult settle(Weather *weather)
{
    /* The application knows this floor is crossed at CONTACT_AT, even if
     * presentation skipped that tick. Deposit both real emitter samples. */
    for (uint64_t i = 0; i < 2; ++i) {
        bool alive;
        ArgandParticleSample sample;
        OK(argand_particle_emitter_particle(weather->falling,i,CONTACT_AT,&alive,&sample));
        CHECK(alive && sample.position.x == 18.5 && sample.position.y == 3);
        const ArgandDeposit contact = {.key={(int64_t)floor(sample.position.x),(int64_t)floor(sample.position.y)},
                                       .mass=2,.color=sample.color};
        ArgandDepositOutcome outcome;
        const ArgandResult result = argand_deposits_add(weather->deposits,&contact,NULL,CONTACT_AT,&outcome,NULL);
        if (result != ARGAND_RESULT_OK) return result;
        CHECK(outcome == ARGAND_DEPOSIT_TILED || outcome == ARGAND_DEPOSIT_MERGED);
    }
    weather->landed = true;
    return ARGAND_RESULT_OK;
}

/* A pile whose hold ended releases one particle from its cell center in
 * its color, falling back toward the title. */
static ArgandResult release(void *user, size_t slot, const ArgandDeposit *deposit, const ArgandDepositTile *tile)
{
    Weather *weather = user;
    (void)slot; (void)deposit;
    if (!tile) return ARGAND_RESULT_OK;
    const ArgandPoint center = {(double)tile->key[0]+.5,(double)tile->key[1]+.5};
    ArgandParticleEmitterOptions o = argand_particle_emitter_options_default();
    o.period_us = 0;
    o.births_per_tick = o.capacity = 1;
    o.start_us = tile->at_us+HOLD;
    o.lifetime_min_us = o.lifetime_max_us = 120000;
    o.origin = (ArgandParticleRange){.min=center,.max=center};
    o.velocity = (ArgandParticleRange){.min={0,-20},.max={0,-20}};
    o.acceleration = (ArgandPoint){0,6};
    o.color_easing = ARGAND_EASE_OUT;
    o.birth_color = tile->shape.color;
    o.end_color = weather->release_color;
    argand_particle_emitter_destroy(weather->release);
    weather->release = NULL;
    return argand_particle_emitter_create(NULL,&o,&weather->release);
}

static ArgandResult weather_update(void *context, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    Weather *weather = context;
    if (!weather->landed && info.now >= CONTACT_AT) {
        const ArgandResult result = settle(weather);
        if (result != ARGAND_RESULT_OK) return result;
    }
    ArgandResult result = argand_deposits_advance(weather->deposits,info.now);
    if (result != ARGAND_RESULT_OK) return result;
    weather->now = info.now;
    weather->motion = info.motion;
    ++weather->app->updates;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    reply->next = (ArgandDeadline){0};
    bool held;
    ArgandDepositTile pile;
    OK(argand_deposits_tile(weather->deposits,0,&held,&pile));
    if (held) consider(&reply->next,(ArgandDeadline){.scheduled=true,.at=pile.at_us+HOLD});
    if (weather->release) {
        ArgandDeadline next;
        result = argand_particle_emitter_deadline(weather->release,info.now,info.motion,10000,&next);
        if (result != ARGAND_RESULT_OK) return result;
        consider(&reply->next,next);
    }
    if (!weather->landed) consider(&reply->next,(ArgandDeadline){.scheduled=true,.at=CONTACT_AT});
    /* The Unicode sweep, finite optical pulse and falling particles share
     * the same clock and become idle when their last animation settles. */
    if (info.motion == ARGAND_MOTION_FULL && info.now < TEXT_DURATION)
        consider(&reply->next,(ArgandDeadline){.scheduled=true,.at=info.now+10000});
    return ARGAND_RESULT_OK;
}

static ArgandResult float_title(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    (void)context;
    pose->offset.y = 2*sample->travel;
    return ARGAND_RESULT_OK;
}

static ArgandResult weather_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Weather *weather = context;
    const ArgandField ripple = {.kind=ARGAND_FIELD_RIPPLE,.as.ripple={.origin={18.5,3.5},.aspect={1,2},
        .last_radius=10,.width=1,.peak=.6,.lifetime_us=TEXT_DURATION,.rings=1,
        .falloff=ARGAND_OPTICAL_GAUSSIAN,.fade=ARGAND_EASE_IN}};
    const ArgandFieldInk ink = {.color={50,155,162,255},.opacity=1};
    ArgandResult result = argand_field_draw(&ripple,&ink,paint,(ArgandCellRect){{0,0},size},weather->now,weather->motion);
    if (result != ARGAND_RESULT_OK) return result;
    const ArgandTextPaintOptions text = {.base={.color={.foreground={192,237,224,255}}},
        .elapsed_us=weather->now,.motion=weather->motion};
    const ArgandTextEffect effect = {.duration_us=TEXT_DURATION,.visibility=ARGAND_TEXT_VISIBLE,.transform=float_title};
    result = argand_paint_text_effect(paint,(ArgandCellPoint){1,0},weather->title,&text,&effect);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandParticlePaintOptions particles = argand_particle_paint_options_default();
    if (!weather->landed) {
        particles.glyph = BYTES("*");
        return argand_particle_emitter_draw(weather->falling,paint,weather->now,weather->motion,&particles);
    }
    bool held;
    ArgandDepositTile pile;
    OK(argand_deposits_tile(weather->deposits,0,&held,&pile));
    if (held && pile.shape.color.alpha) {
        result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)pile.key[0],(int32_t)pile.key[1]},BYTES("#"),1,
                                    (ArgandCellStyle){.foreground=pile.shape.color});
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!weather->release) return ARGAND_RESULT_OK;
    particles.glyph = BYTES("+");
    return argand_particle_emitter_draw(weather->release,paint,weather->now,weather->motion,&particles);
}

static void weather_dispose(void *context)
{
    Weather *weather = context;
    argand_particle_emitter_destroy(weather->falling);
    argand_deposits_destroy(weather->deposits);
    argand_particle_emitter_destroy(weather->release);
    argand_text_layout_destroy(weather->title);
    ++weather->app->removals;
    weather->app->weather = NULL;
    free(weather);
}

static void mount_weather(App *app)
{
    Weather *weather = calloc(1,sizeof(*weather));
    CHECK(weather);
    weather->app = app;
    ArgandParticleEmitterOptions falling = argand_particle_emitter_options_default();
    falling.period_us = 0;
    falling.births_per_tick = 2;
    falling.lifetime_min_us = falling.lifetime_max_us = 200000;
    falling.origin = (ArgandParticleRange){.min={18.5,.5},.max={18.5,.5}};
    falling.velocity = (ArgandParticleRange){.min={0,25},.max={0,25}};
    falling.birth_color = falling.end_color = (ArgandRgba){236,211,151,255};
    OK(argand_particle_emitter_create(NULL,&falling,&weather->falling));
    weather->release_color = falling.birth_color;
    const ArgandDepositsOptions deposits = {.capacity=2,.tile_capacity=2,.expired=release,.user=weather};
    OK(argand_deposits_create(NULL,&deposits,&weather->deposits));
    OK(argand_deposits_set_rules(weather->deposits,0,&(ArgandDepositRules){.max_tiles=2,.overflow=ARGAND_DEPOSIT_MERGE_TO_TILE,
                                                                           .retention_us=HOLD,.normal_agreement=-2,
                                                                           .tile_color=ARGAND_DEPOSIT_TILE_MASS_MEAN}));

    ArgandText *title;
    OK(argand_text_create(NULL,BYTES("Aube 界"),&title));
    const ArgandTextLayoutOptions layout = {.width=width,.tab_stop=4};
    OK(argand_text_layout_create(NULL,title,&layout,&weather->title));
    argand_text_destroy(title);
    const ArgandPanelContentProvider provider = {.context=weather,.preferred={23,4},.paint=weather_paint,
                                                 .update=weather_update,.dispose=weather_dispose};
    OK(argand_panel_content_mount(app->tree,app->weather_window,passive,&provider,&app->weather_leaf));
    app->weather = weather;
}

static void mount_charts(App *app)
{
    ArgandNodeId column;
    const ArgandBoxItem items[] = {{.rows={.min=8,.max=8,.bounded=true},.grow_columns=true},
                                   {.rows={.min=5,.max=5,.bounded=true},.grow_columns=true}};
    const ArgandBoxLayout layout = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.gap=1,
                                 .items=items,.item_count=sizeof(items)/sizeof(*items)};
    OK(argand_box_layout_mount(app->tree,app->charts,passive,&layout,&column));
    const ArgandGraphNode nodes[] = {{.id=1},{.id=2},{.id=3}};
    const ArgandGraphEdge edges[] = {{.id=1,.source=1,.target=2,.directed=true},{.id=2,.source=2,.target=3,.directed=true}};
    const ArgandGraphLabel labels[] = {{.node=1,.text=BYTES("Ridge")},{.node=2,.text=BYTES("Lake")},{.node=3,.text=BYTES("Cape")}};
    ArgandGraphViewOptions graph = argand_graph_view_options_default();
    graph.data = (ArgandGraphData){.nodes=nodes,.node_count=3,.edges=edges,.edge_count=2};
    graph.labels = labels;
    graph.label_count = 3;
    OK(argand_graph_view_mount(app->tree,column,interactive,&graph,&app->graph));
    const ArgandPlotDatum data[] = {{.point={0,1}},{.point={1,4}},{.point={2,2}},{.point={3,5}}};
    const ArgandPlotOptions plot = {.kind=ARGAND_PLOT_LINE,.data=data,.count=4,.auto_x=true,.auto_y=true,
                              .sampling=ARGAND_SAMPLE_BRAILLE,
                              .preferred={20,5},.foreground={132,225,211,255},.background={15,26,38,255}};
    OK(argand_plot_mount(app->tree,column,passive,&plot,&app->plot));
}

static void mount(App *app)
{
    OK(argand_tree_create(NULL,&app->tree));
    OK(argand_editor_create(NULL,(ArgandByteView){0},NULL,&app->editor));
    OK(argand_window_workspace_mount(app->tree,(ArgandNodeId){0},passive,(ArgandCellSize){72,18},&app->workspace));
    ArgandWindowOptions window = argand_window_options_default();
    window.placement.dock = ARGAND_WINDOW_DOCK_RIGHT;
    window.placement.dock_extent = 27;
    window.panel.title.text = BYTES("Route and altitude");
    OK(argand_window_mount(app->tree,app->workspace,interactive,&window,&app->charts));
    mount_charts(app);
    window.placement.dock = ARGAND_WINDOW_DOCK_BOTTOM;
    window.placement.dock_extent = 6;
    window.panel.title.text = BYTES("Airflow");
    OK(argand_window_mount(app->tree,app->workspace,passive,&window,&app->weather_window));
    mount_weather(app);
    window.placement.dock = ARGAND_WINDOW_FLOAT;
    window.placement.floating = (ArgandCellRect){{2,2},{22,7}};
    window.panel.title.text = BYTES("Survey notes");
    OK(argand_window_mount(app->tree,app->workspace,interactive,&window,&app->notes));
    const ArgandEditorViewOptions view = {.editor=app->editor,.follow_caret=true};
    OK(argand_editor_view_mount(app->tree,app->notes,interactive,&view,&app->entry));
}

static ArgandResult focus_visible(App *app, ArgandNodeId window, ArgandNodeId target)
{
    ArgandNodeGeometry region;
    const ArgandResult result = argand_tree_geometry(app->tree,target,&region);
    if (result != ARGAND_RESULT_OK) return result;
    if (!region.placed || !region.enabled || !region.clip.size.columns || !region.clip.size.rows)
        return ARGAND_RESULT_OK;
    return window.tree ? argand_window_focus(app->tree,window,target) : argand_tree_set_focus(app->tree,target);
}

static ArgandResult restore_focus(void *context, ArgandCellSize size)
{
    (void)size;
    App *app = context;
    if (argand_tree_focus(app->tree).tree) return ARGAND_RESULT_OK;
    return focus_visible(app,(ArgandNodeId){0},app->last_focus);
}

static ArgandResult reserved(void *context, const ArgandEvent *event, ArgandByteView text)
{
    (void)text;
    App *app = context;
    switch (event->data.key.key) {
    case 'r': return argand_window_animate(app->tree,app->notes,
                                      (ArgandWindowAnimation){.destination={{11,2},{22,7}},.start=event->at,.duration=80000,.easing=ARGAND_LINEAR});
    case 'g': return focus_visible(app,app->charts,app->graph);
    case 'e': return focus_visible(app,app->notes,app->entry);
    case 'd': return app->weather ? argand_tree_remove(app->tree,app->weather_window) : ARGAND_RESULT_OK;
    case 'q': app->quit = true; return ARGAND_RESULT_OK;
    default: return ARGAND_RESULT_OK;
    }
}

static ArgandResult selections(void *context, const ArgandDispatchResult *dispatch)
{
    (void)dispatch;
    App *app = context;
    ArgandEventIntentView intent;
    while (argand_tree_peek_event_intent(app->tree,&intent)) {
        if (argand_node_owner(intent.intent.source) == argand_node_owner(app->graph)) {
            ArgandGraphHit hit;
            OK(argand_graph_event_decode(intent,&hit));
            ++app->selections;
            app->last_selected = hit.id;
        }
        argand_tree_pop_intent(app->tree);
    }
    return ARGAND_RESULT_OK;
}

typedef struct Published {
    unsigned graph, plot, falling, piles, releases;
    int32_t title_row;
} Published;

static Published published(const App *app)
{
    Published counts = {.title_row=-1};
    const ArgandFrame *frame = argand_tree_frame(app->tree);
    const ArgandCellSize size = argand_frame_size(frame);
    for (uint32_t y = 0; y < size.rows; ++y) {
        for (uint32_t x = 0; x < size.columns; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell));
            if (!cell.glyph.count) continue;
            if (cell.owner == argand_node_owner(app->graph)) ++counts.graph;
            if (cell.owner == argand_node_owner(app->plot)) ++counts.plot;
            if (!app->weather || cell.owner != argand_node_owner(app->weather_leaf)) continue;
            if (cell.glyph.count == sizeof("界")-1 && !memcmp(cell.glyph.data,"界",sizeof("界")-1))
                counts.title_row = (int32_t)y;
            if (cell.glyph.count != 1) continue;
            if (*cell.glyph.data == '*') ++counts.falling;
            if (*cell.glyph.data == '#') ++counts.piles;
            if (*cell.glyph.data == '+') ++counts.releases;
        }
    }
    return counts;
}

static void report(const App *app, ArgandPosixStep step)
{
    ArgandWindowState notes;
    OK(argand_window_get(app->tree,app->notes,&notes));
    const Published shown = published(app);
    int32_t title_row = shown.title_row;
    if (app->weather && title_row >= 0) {
        ArgandNodeGeometry region;
        OK(argand_tree_geometry(app->tree,app->weather_leaf,&region));
        title_row -= region.bounds.origin.y;
    }
    const ArgandOwnerToken focus = argand_node_owner(argand_tree_focus(app->tree));
    const ArgandByteView document = argand_text_bytes(argand_editor_text(app->editor));
    bool stored = false;
    ArgandDepositTile pile;
    if (app->weather) OK(argand_deposits_tile(app->weather->deposits,0,&stored,&pile));
    fprintf(stderr,"{\"result\":0,\"resized\":%d,\"left\":%d,\"columns\":%u,\"rows\":%u,\"focus\":%d,"
                   "\"graph\":%u,\"plot\":%u,\"falling\":%u,\"piles\":%u,\"releases\":%u,\"title_row\":%d,"
                   "\"mass\":%" PRIu64 ",\"selected\":%" PRIu64 ",\"selections\":%u,\"updates\":%u,\"removals\":%u,"
                   "\"next\":%d,\"document\":\"",
            step.resized,notes.published.bounds.origin.x,step.size.columns,step.size.rows,
            focus == argand_node_owner(app->entry) ? 1 : focus == argand_node_owner(app->graph) ? 2 : 0,
            shown.graph,shown.plot,shown.falling,shown.piles,shown.releases,title_row,
            stored ? (uint64_t)pile.mass : (uint64_t)0,app->last_selected,app->selections,app->updates,app->removals,
            argand_tree_next_update(app->tree).scheduled);
    for (size_t i = 0; i < document.count; ++i) fprintf(stderr,"%02x",(unsigned char)document.data[i]);
    fputs("\"}\n",stderr);
}

static ArgandTimeUs clock_us(void)
{
    struct timespec now;
    CHECK(clock_gettime(CLOCK_MONOTONIC,&now) == 0);
    return (ArgandTimeUs)now.tv_sec*1000000+(ArgandTimeUs)now.tv_nsec/1000;
}

int main(int argc, char **argv)
{
    CHECK(argc <= 3);
    FILE *commands = argc > 1 ? fdopen(atoi(argv[1]),"r") : NULL;
    CHECK(argc == 1 || commands);
    App app = {0};
    mount(&app);
    app.last_focus = app.entry;
    const ArgandPosixHostOptions options = {
        .input_fd=STDIN_FILENO,.output_fd=STDOUT_FILENO,.matte={12,20,31,255},
        .capabilities={.color=ARGAND_COLOR_TRUECOLOR,.interactive=true,.utf8=true,.pointer=true,
                       .bracketed_paste=true,.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
        .motion=argc == 3 ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL,.output_timeout_ms=250,
        .alternate_screen=true,.hide_cursor=true,.report_focus=true,.catch_signals=true,
        .reserved_key=reserved,.reserved_context=&app,.after_input=selections,.input_context=&app
    };
    const ArgandKeyChord chords[] = {{.key='r',.modifiers=ARGAND_MOD_CONTROL},{.key='g',.modifiers=ARGAND_MOD_CONTROL},{.key='e',.modifiers=ARGAND_MOD_CONTROL},
                                  {.key='d',.modifiers=ARGAND_MOD_CONTROL},{.key='q',.modifiers=ARGAND_MOD_CONTROL}};
    const ArgandDispatchPolicy policy = {.reserved=chords,.reserved_count=sizeof(chords)/sizeof(*chords),.traverse_focus=true};
    ArgandPosixHost *host;
    OK(argand_posix_host_open(app.tree,0,NULL,&options,&host));
    OK(argand_posix_host_set_after_resize(host,restore_focus,&app));
    if (commands) fputs("READY\n",stderr);
    const ArgandTimeUs begun = clock_us();
    while (!app.quit) {
        ArgandTimeUs now;
        if (commands) {
            char command[80];
            if (!fgets(command,sizeof(command),commands) || command[0] == 'q') break;
            CHECK(sscanf(command,"s %" SCNu64,&now) == 1);
        } else now = clock_us()-begun;
        ArgandPosixStep step;
        OK(argand_posix_host_step(host,now,&policy,&step));
        if (step.signal_number) break;
        const ArgandNodeId focus = argand_tree_focus(app.tree);
        if (focus.tree) app.last_focus = focus;
        if (commands) report(&app,step);
        else if (argand_tree_pending(app.tree) == ARGAND_INVALIDATE_NONE) {
            struct pollfd input = {STDIN_FILENO,POLLIN,0};
            CHECK(poll(&input,1,10) >= 0 || errno == EINTR);
        }
    }
    OK(argand_posix_host_close(host));
    argand_posix_host_destroy(host);
    argand_tree_destroy(app.tree);
    argand_editor_destroy(app.editor);
    CHECK(!app.weather && app.removals == 1);
    if (commands) {
        fclose(commands);
        fputs("DONE\n",stderr);
    }
    return EXIT_SUCCESS;
}
