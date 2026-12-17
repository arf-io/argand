#include <argand/plot.h>
#include <argand/simulation.h>
#include <argand/widgets.h>

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRY(call) do { const ArgandResult status = (call); if (status!=ARGAND_RESULT_OK) return status; } while (0)

enum { SAMPLE_COUNT = 41, STEP_US = 10000, FRAME_COLUMNS = 72, FRAME_ROWS = 16, MAX_STEPS = 160 };

typedef struct Lab {
    ArgandTree *tree;
    ArgandHull *hull;
    ArgandNodeId panel, plot, track;
    ArgandFloatingBody body;
    ArgandTimeUs time;
} Lab;

typedef struct FrameMarks {
    char title[FRAME_COLUMNS+1];
    uint32_t marker_column;
    size_t panel_glyphs, plot_glyphs, markers;
    uint64_t plot_map;
} FrameMarks;

static const ArgandCellSize frame_size = {FRAME_COLUMNS,FRAME_ROWS};
static const ArgandMountOptions visible = {.enabled=true};
static const ArgandCellStyle ink = {.foreground={205,225,233,255},.background={18,33,43,255}};
static const ArgandRgba tide = {93,206,190,255};
static const ArgandWaterWave waves[] = {
    {.amplitude=.115,.cycles_per_unit={.7,.25},.cycles_per_second=.62,.phase_turns=.125},
    {.amplitude=.025,.cycles_per_unit={1.4,-.4},.cycles_per_second=.9,.phase_turns=.18}
};
static const ArgandVec3 vertices[] = {
    {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
    {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}
};
static const ArgandHullTriangle faces[] = {
    {.indices={0,2,1}},{.indices={0,3,2}},{.indices={4,5,6}},{.indices={4,6,7}},{.indices={0,1,5}},{.indices={0,5,4}},
    {.indices={3,7,6}},{.indices={3,6,2}},{.indices={0,4,7}},{.indices={0,7,3}},{.indices={1,2,6}},{.indices={1,6,5}}
};

static double seconds(ArgandTimeUs time)
{
    return (double)time/1e6;
}

static ArgandResult wave_at(const Lab *lab, double x, double z, ArgandWaterWaveSample *out)
{
    return argand_water_wave_sample(waves,sizeof waves/sizeof waves[0],(ArgandPoint){x,z},seconds(lab->time),out);
}

static ArgandResult immersion(const Lab *lab, ArgandHullImmersion *out)
{
    const ArgandVec3 p = lab->body.position;
    ArgandWaterWaveSample wave;
    TRY(wave_at(lab,p.x,p.z,&wave));
    const ArgandWaterPlane plane = {.point={p.x,wave.height,p.z},.normal=wave.normal};
    return argand_hull_immerse_plane(lab->hull,&lab->body,&plane,out);
}

static ArgandResult advance(Lab *lab, unsigned steps)
{
    for (unsigned step = 0; step<steps; ++step) {
        ArgandHullImmersion wet;
        ArgandBuoyancy buoyancy;
        TRY(immersion(lab,&wet));
        TRY(argand_hull_buoyancy(&wet,&lab->body,1,10,&buoyancy));
        const ArgandBodyLoad load = {.force=buoyancy.force,.torque=buoyancy.torque};
        TRY(argand_floating_body_step(&lab->body,&load,STEP_US,&lab->body));
        lab->time += STEP_US;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_track(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Lab *lab = state;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    /* Fixed world-domain projection onto the heave rail. */
    const double u = fmin(1,fmax(0,.5+lab->body.position.y));
    const int32_t at = (int32_t)lround(u*(size.columns-1));
    for (uint32_t x = 0; x<size.columns; ++x) {
        const char *glyph = (int32_t)x==at ? "B" : "-";
        const ArgandCellStyle color = (int32_t)x==at ? (ArgandCellStyle){.foreground={255,209,119,255},.background=ink.background} : ink;
        TRY(argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,0},(ArgandByteView){glyph,1},1,color));
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult measure_track(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    *out = (ArgandCellSize){bounds.columns.min,bounds.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout_track(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)state;
    (void)context;
    (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandPlotOptions plot_options(const ArgandPlotDatum *data, size_t count)
{
    return (ArgandPlotOptions){.kind=ARGAND_PLOT_LINE,.data=data,.count=count,.domain={.x={.min=-1,.max=1},.y={.min=-.16,.max=.16}},
        .ascii=true,.sampling=ARGAND_GLYPHS_CELL,.foreground=tide,.background=ink.background};
}

static ArgandPanelOptions panel_options(const char *title)
{
    return (ArgandPanelOptions){.fill=ink.background,.padding={.left=1,.top=0,.right=1,.bottom=0},.framed=true,.ascii=true,.border=ink,
        .title={.text={title,strlen(title)},.style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,.color=ink}}};
}

static ArgandResult mount(Lab *lab)
{
    const ArgandHullGeometry geometry = {.vertices=vertices,.vertex_count=sizeof vertices/sizeof vertices[0],.triangles=faces,.triangle_count=sizeof faces/sizeof faces[0]};
    TRY(argand_hull_create(NULL,&geometry,&lab->hull));
    lab->body = (ArgandFloatingBody){.mass=4,.principal_inertia={6,6,6}};
    TRY(argand_tree_create(NULL,&lab->tree));
    const ArgandPanelOptions panel = panel_options("Surface Lab");
    TRY(argand_panel_mount(lab->tree,(ArgandNodeId){0},visible,&panel,&lab->panel));
    const ArgandBoxItem items[] = {{.grow_columns=true,.grow_rows=true},
                              {.rows={.min=1,.max=1,.bounded=true},.grow_columns=true}};
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.items=items,.item_count=2};
    ArgandNodeId content;
    TRY(argand_box_layout_mount(lab->tree,lab->panel,visible,&column,&content));
    const ArgandPlotOptions empty = plot_options(NULL,0);
    TRY(argand_plot_mount(lab->tree,content,visible,&empty,&lab->plot));
    static const ArgandComponentOps track = {.measure=measure_track,.layout=layout_track,.paint=paint_track};
    return argand_tree_mount(lab->tree,content,&track,lab,visible,&lab->track);
}

static ArgandResult render(Lab *lab)
{
    ArgandHullImmersion wet;
    TRY(immersion(lab,&wet));
    ArgandPlotDatum section[SAMPLE_COUNT];
    for (unsigned i = 0; i<SAMPLE_COUNT; ++i) {
        const double x = -1+2*(double)i/(SAMPLE_COUNT-1);
        ArgandWaterWaveSample wave;
        TRY(wave_at(lab,x,0,&wave));
        section[i] = (ArgandPlotDatum){.point={x,wave.height}};
    }
    char title[72];
    const int count = snprintf(title,sizeof title,"Surface Lab  %.2f s  Wet %.3f m^3  Heave %+.3f m",
                               seconds(lab->time),wet.displaced_volume,lab->body.position.y);
    if (count<0 || (size_t)count>=sizeof title) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandPanelOptions panel = panel_options(title);
    const ArgandPlotOptions plot = plot_options(section,SAMPLE_COUNT);
    TRY(argand_panel_set(lab->tree,lab->panel,&panel));
    TRY(argand_plot_set(lab->tree,lab->plot,&plot));
    return argand_tree_publish(lab->tree,frame_size);
}

static ArgandResult inspect_frame(const Lab *lab, FrameMarks *out)
{
    const ArgandFrame *frame = argand_tree_frame(lab->tree);
    const ArgandOwnerToken plot = argand_node_owner(lab->plot), panel = argand_node_owner(lab->panel);
    const ArgandOwnerToken track = argand_node_owner(lab->track);
    *out = (FrameMarks){0};
    memset(out->title,' ',FRAME_COLUMNS);
    for (int32_t y = 0; y<FRAME_ROWS; ++y) {
        for (int32_t x = 0; x<FRAME_COLUMNS; ++x) {
            ArgandCellView cell;
            TRY(argand_frame_cell(frame,(ArgandCellPoint){x,y},&cell));
            if (!cell.glyph.count) continue;
            if (cell.owner==panel) {
                ++out->panel_glyphs;
                if (!y && cell.glyph.count==1) out->title[x] = cell.glyph.data[0];
            }
            if (cell.owner==plot) {
                ++out->plot_glyphs;
                out->plot_map = out->plot_map*UINT64_C(1099511628211)+(uint32_t)(y*FRAME_COLUMNS+x+1);
            }
            if (cell.owner==track && cell.glyph.count==1 && cell.glyph.data[0]=='B') {
                ++out->markers;
                out->marker_column = (uint32_t)x;
            }
        }
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult verify(Lab *lab)
{
    FrameMarks first, later, removed;
    TRY(render(lab));
    TRY(inspect_frame(lab,&first));
    TRY(advance(lab,80));
    TRY(render(lab));
    TRY(inspect_frame(lab,&later));
    if (!first.panel_glyphs || !later.panel_glyphs || !first.plot_glyphs || !later.plot_glyphs ||
        first.markers!=1 || later.markers!=1 || first.marker_column==later.marker_column ||
        first.plot_map==later.plot_map || !strstr(first.title,"Surface Lab  0.00 s") ||
        !strstr(later.title,"Surface Lab  0.80 s")) return ARGAND_RESULT_INVALID_ARGUMENT;

    TRY(argand_tree_remove(lab->tree,lab->panel));
    TRY(argand_tree_publish(lab->tree,frame_size));
    TRY(inspect_frame(lab,&removed));
    if (removed.panel_glyphs || removed.plot_glyphs || removed.markers)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return ARGAND_RESULT_OK;
}

static ArgandResult write_frame(void *context, ArgandByteView bytes)
{
    return fwrite(bytes.data,1,bytes.count,context)==bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

int main(int argc, char **argv)
{
    bool check = false;
    unsigned steps = 80;
    if (argc==2 && strcmp(argv[1],"--verify")==0) check = true;
    else if (argc==2) {
        char *end;
        errno = 0;
        const unsigned long count = strtoul(argv[1],&end,10);
        if (argv[1][0]<'0' || argv[1][0]>'9' || *end || errno || count>MAX_STEPS) {
            fprintf(stderr,"Usage: %s [steps 0-%u | --verify]\n",argv[0],(unsigned)MAX_STEPS);
            return EXIT_FAILURE;
        }
        steps = (unsigned)count;
    } else if (argc!=1) {
        fprintf(stderr,"Usage: %s [steps 0-%u | --verify]\n",argv[0],(unsigned)MAX_STEPS);
        return EXIT_FAILURE;
    }

    Lab lab = {0};
    ArgandResult status = mount(&lab);
    if (status==ARGAND_RESULT_OK) status = check ? verify(&lab) : advance(&lab,steps);
    if (!check && status==ARGAND_RESULT_OK) status = render(&lab);
    if (!check && status==ARGAND_RESULT_OK) {
        ArgandAnsiPresenter presenter = {.capabilities={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO}},
            .matte=ink.background,.write=write_frame,.write_context=stdout};
        const ArgandFrameSink sink = {.context=&presenter,.present=argand_ansi_present};
        status = argand_frame_present(&sink,argand_tree_frame(lab.tree),NULL,lab.time);
        if (fflush(stdout)!=0) status = ARGAND_RESULT_TRANSPORT_FAILED;
    }
    argand_tree_destroy(lab.tree);
    argand_hull_destroy(lab.hull);
    if (status!=ARGAND_RESULT_OK) fprintf(stderr,"Surface Lab ended with result %d\n",(int)status);
    return status==ARGAND_RESULT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
