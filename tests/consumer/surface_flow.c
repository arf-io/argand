#include <argand/simulation.h>

#include <fenv.h>
#include <math.h>
#include <stdio.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"surface flow line %d: %s\n",__LINE__,#test); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define US(t) (UINT64_C(1000000)*(t))

static bool near(double actual, double reference)
{
    return fabs(actual-reference) <= 3e-13*fmax(fabs(reference),1.0);
}

static int waves(void)
{
    ArgandWaterWaveSample sample;
    OK(argand_water_wave_sample(NULL,0,(ArgandPoint){3,5},-7,&sample));
    CHECK(sample.height == 0 && sample.normal.y == 1 && sample.laplacian == 0);
    const ArgandWaterWave wave = {.amplitude=2,.cycles_per_unit={.5,.25},.cycles_per_second=.125,.phase_turns=.25};
    const double pi = 0x1.921fb54442d18p+1;
    OK(argand_water_wave_sample(&wave,1,(ArgandPoint){0,0},0,&sample));
    CHECK(near(sample.height,0) && near(sample.gradient.x,-2*pi) && near(sample.gradient.y,-pi));
    CHECK(near(sample.vertical_velocity,pi/2) && near(sample.laplacian,0));
    CHECK(near(sample.normal.x,2*pi/sqrt(1+5*pi*pi)));
    OK(argand_water_wave_sample(&wave,1,(ArgandPoint){0,0},-2,&sample));
    CHECK(near(sample.height,-2) && near(sample.laplacian,2*1.25*pi*pi));
    CHECK(argand_water_wave_sample(&wave,1,(ArgandPoint){INFINITY,0},0,&sample) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(near(sample.height,-2));
    const ArgandWaterWave cancellation = {.amplitude=1e6,.cycles_per_unit={999999,1},.cycles_per_second=1,.phase_turns=0};
    OK(argand_water_wave_sample(&cancellation,1,(ArgandPoint){999999.5,0x1p-56},.5,&sample));
    const double gradient = -1e6*sin(2*pi*0x1p-56)*(2*pi*999999);
    CHECK(fabs(sample.gradient.x-gradient) < 1e-16);
    const ArgandWaterWave quarter = {.amplitude=1e6,.cycles_per_unit={1,1},.cycles_per_second=0,.phase_turns=.25};
    OK(argand_water_wave_sample(&quarter,1,(ArgandPoint){0,0},0,&sample));
    CHECK(sample.height == 0 && sample.laplacian == 0);

    ArgandWaterWave modes[] = {{.amplitude=1e6,.cycles_per_unit={1e6,-1e6},.cycles_per_second=1e6,.phase_turns=.25},
                               {.amplitude=1e-5,.cycles_per_unit={1,2},.cycles_per_second=3,.phase_turns=.25},
                               {.amplitude=-1e6,.cycles_per_unit={1e6,-1e6},.cycles_per_second=1e6,.phase_turns=.25}};
    for (unsigned i = 0; i < 2; ++i) {
        ArgandWaterWaveSample small;
        OK(argand_water_wave_sample(&modes[1],1,(ArgandPoint){0,0},0,&small));
        OK(argand_water_wave_sample(modes,3,(ArgandPoint){0,0},0,&sample));
        CHECK(sample.height == small.height && sample.laplacian == small.laplacian);
        CHECK(sample.gradient.x == small.gradient.x && sample.gradient.y == small.gradient.y);
        CHECK(sample.vertical_velocity == small.vertical_velocity);
        CHECK(sample.normal.x == small.normal.x && sample.normal.y == small.normal.y &&
              sample.normal.z == small.normal.z);
        modes[0].phase_turns = modes[1].phase_turns = modes[2].phase_turns = 0;
    }

    const ArgandWaterWave residual[] = {{.amplitude=1e6,.cycles_per_unit={1000.5,0},.cycles_per_second=0,.phase_turns=0},{.amplitude=-999999.999,.cycles_per_unit={1000.5,0},.cycles_per_second=0,.phase_turns=0}};
    OK(argand_water_wave_sample(residual,2,(ArgandPoint){.1,0},0,&sample));
    CHECK(near(sample.normal.y,.4576946852791475));
    return 0;
}

static int flow(void)
{
    const ArgandFlowStage stages[] = {{.transit_us=US(2),.residence_us=0},{.transit_us=US(1),.residence_us=US(1)},{.transit_us=0,.residence_us=US(1)}};
    const ArgandFlowInput inputs[] = {{.begin_us=US(1),.end_us=US(4),.rate=6},{.begin_us=US(5),.end_us=US(6),.rate=2}};
    const ArgandFlow channel = {.stages=stages,.stage_count=3,.inputs=inputs,.input_count=2};
    ArgandFlowPort ports[4];
    double retained[3];
    ArgandFlowSample sample = {.ports=ports,.retained=retained,.capacity=3};
    /* Storage for fewer stages than the flow has is refused and left as it was; so is no storage. */
    ArgandFlowSample short_sample = {.ports=ports,.retained=retained,.capacity=2};
    ports[0].volume = -1;
    CHECK(argand_flow_sample(&channel,US(3),&short_sample)==ARGAND_RESULT_OUT_OF_RANGE && ports[0].volume==-1 && !short_sample.stage_count);
    CHECK(argand_flow_sample(&channel,US(3),&(ArgandFlowSample){.ports=NULL,.retained=retained,.capacity=3})==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_flow_sample(&channel,US(3),&(ArgandFlowSample){.ports=ports,.retained=NULL,.capacity=3})==ARGAND_RESULT_INVALID_ARGUMENT);
    /* A flow with no stages needs only the inlet. */
    ArgandFlowSample inlet = {.ports=ports,.retained=NULL,.capacity=0};
    OK(argand_flow_sample(&(ArgandFlow){.stages=NULL,.stage_count=0,.inputs=inputs,.input_count=2},US(3),&inlet));
    CHECK(inlet.stage_count==0 && ports[0].volume==12);
    OK(argand_flow_sample(&channel,US(3),&sample));
    CHECK(sample.stage_count==3 && sample.ports[0].volume==12 && sample.ports[0].rate==6);
    CHECK(sample.ports[1].volume==0 && sample.ports[1].rate==6 && sample.retained[0]==12);
    CHECK(sample.ports[2].volume==0 && sample.ports[2].rate==0);
    OK(argand_flow_sample(&channel,US(6),&sample));
    const double e = exp(-2);
    CHECK(near(sample.ports[2].rate,6*(1-e)) && near(sample.ports[2].volume,6*(1+e)));
    CHECK(near(sample.ports[3].rate,6*(1-3*e)) && near(sample.ports[3].volume,24*e));
    for (size_t i = 0; i < sample.stage_count; ++i)
        CHECK(sample.ports[i+1].volume >= 0 && sample.retained[i] >= 0 &&
              near(sample.ports[i+1].volume+sample.retained[i],sample.ports[i].volume));

    /* At t=7 the first pulse just shut off at both delayed reservoirs. */
    OK(argand_flow_sample(&channel,US(7),&sample));
    CHECK(near(sample.ports[2].rate,6*(1-exp(-3))));
    CHECK(near(sample.ports[3].rate,6*(1-4*exp(-3))));
    OK(argand_flow_sample(&channel,UINT64_MAX,&sample));
    CHECK(near(sample.ports[3].volume,20) && sample.ports[3].rate==0);
    CHECK(sample.ports[0].volume==20 && sample.retained[0]==0);
    const ArgandFlowStage disparate[] = {{.transit_us=0,.residence_us=1},{.transit_us=0,.residence_us=US(86400)}};
    OK(argand_flow_sample(&(ArgandFlow){.stages=disparate,.stage_count=2,.inputs=inputs,.input_count=2},UINT64_MAX,&sample));
    CHECK(near(sample.ports[2].volume,20) && sample.ports[2].rate==0);
    const ArgandFlowInput overlaps[] = {{.begin_us=0,.end_us=US(2),.rate=1},{.begin_us=US(1),.end_us=US(3),.rate=1}};
    CHECK(argand_flow_sample(&(ArgandFlow){.stages=NULL,.stage_count=0,.inputs=overlaps,.input_count=2},0,&sample)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(sample.stage_count==2 && near(sample.ports[2].volume,20));
    return 0;
}

static int section_and_spray(void)
{
    const ArgandFlowSection section = {.width=4,.speed=2,.maximum_depth=.5};
    ArgandFlowSectionSample channel;
    OK(argand_flow_section_sample(&section,6,&channel));
    CHECK(channel.depth==.5 && channel.carried_rate==4 && channel.excess_rate==2);
    ArgandVec3 p;
    OK(argand_flow_section_point((ArgandVec3){2,3,4},(ArgandVec3){0,1,0},channel.depth,.5,&p));
    CHECK(p.x==2 && p.y==3.25 && p.z==4);

    ArgandFlowSectionSample thin;
    OK(argand_flow_section_sample(&(ArgandFlowSection){.width=1e-6,.speed=1e-6,.maximum_depth=0x1p-1040},0x1p-1074,&thin));
    CHECK(thin.depth == 0x1p-1040 && thin.carried_rate == 0 && thin.excess_rate == 0x1p-1074);
    ArgandVec3 offset;
    OK(argand_flow_section_point((ArgandVec3){-1,0,0},(ArgandVec3){1,0,0},0x1.0000000000001p+0,
                                 0x1.ffffffffffffep-1,&offset));
    CHECK(offset.x == -0x1p-104);
    const ArgandVec3 outside = {1,0x1.7ba0041887017p-20,0};
    CHECK(argand_flow_section_point((ArgandVec3){0},outside,1,1,&offset)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(offset.x == -0x1p-104);
    const ArgandVec3 inside = {1,0x1.7ba0041887016p-20,0};
    OK(argand_flow_section_point((ArgandVec3){0},inside,1,1,&offset));
    CHECK(offset.x == 1 && offset.y == inside.y);

    const ArgandSprayOptions options = {
        .origin={p.x,p.y,p.z},.velocity={3,1,0},.acceleration={0,-2,0},.lifetime_us=US(2),
        .droplet_volume=.125,.seed=73,.stream=49
    };
    ArgandSprayBatch batch;
    OK(argand_spray_emit(&options,channel.excess_rate,5,401,US(2),&batch));
    CHECK(batch.count==5 && batch.emitted_volume==.625 && batch.remaining_volume==1.375);
    ArgandSpraySample drop = {.id=100};
    bool active = true;
    OK(argand_spray_sample(&batch,3,US(1),&active,&drop));
    CHECK(!active && drop.id==100);
    OK(argand_spray_sample(&batch,3,US(3),&active,&drop));
    CHECK(active && drop.id==404 && drop.position.x==5 && drop.position.y==3.25);
    CHECK(drop.velocity.y==-1 && drop.progress==.5 && drop.volume==.125);
    OK(argand_spray_sample(&batch,3,US(4),&active,&drop));
    CHECK(!active && drop.id==404);
    CHECK(argand_spray_emit(&options,1,2,UINT64_MAX,0,&batch)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(batch.count==5 && batch.first_id==401);
    OK(argand_spray_emit(&options,nextafter(.25,0),5,UINT64_MAX,0,&batch));
    CHECK(batch.count==1 && batch.remaining_volume < .125);
    OK(argand_spray_emit(&options,1,0,1,0,&batch));
    CHECK(batch.count==0 && batch.remaining_volume==1);
    return 0;
}

static int fp_environment(void)
{
#if !defined(__wasm__)
    fenv_t saved;
    CHECK(fegetenv(&saved)==0 && fesetround(FE_DOWNWARD)==0 &&
          feclearexcept(FE_ALL_EXCEPT)==0 && feraiseexcept(FE_DIVBYZERO)==0);
    const int before = fetestexcept(FE_ALL_EXCEPT);
    ArgandFlowPort ports[2];
    double retained[1];
    ArgandFlowSample sample = {.ports=ports,.retained=retained,.capacity=1};
    const ArgandFlowStage stage = {.transit_us=0,.residence_us=123456};
    const ArgandFlowInput input = {.begin_us=0,.end_us=US(1),.rate=.13};
    OK(argand_flow_sample(&(ArgandFlow){.stages=&stage,.stage_count=1,.inputs=&input,.input_count=1},321123,&sample));
    const int mode = fegetround(), after = fetestexcept(FE_ALL_EXCEPT);
    CHECK(fesetenv(&saved)==0 && mode==FE_DOWNWARD && after==before);
#endif
    return 0;
}

int main(void)
{
    return waves() || flow() || section_and_spray() || fp_environment();
}
