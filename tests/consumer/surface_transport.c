#include <argand/simulation.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "simulation_worker.h"

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"surface transport line %d: %s\n",__LINE__,#test); return 1; \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define SECOND UINT64_C(1000000)

static bool near(double value, double expected)
{
    return fabs(value-expected) <= 5e-12*fmax(1.0,fabs(expected));
}

static bool same(ArgandTransportCell a, ArgandTransportCell b)
{
    return a.water == b.water && a.foam == b.foam && a.energy == b.energy;
}

static int exchange(void)
{
    ArgandThermalPair pair = {.first={.heat_capacity=2,.energy=600},.second={.heat_capacity=6,.energy=600}}, result;
    OK(argand_thermal_exchange(&pair,3,SECOND,&result));
    const double difference = 200*exp(-2);
    CHECK(near(result.first.energy,2*(150+.75*difference)));
    CHECK(near(result.second.energy,6*(150-.25*difference)));
    CHECK(near(result.first.energy+result.second.energy,1200));
    OK(argand_thermal_exchange(&pair,3,0,&pair));
    CHECK(pair.first.energy==600 && pair.second.energy==600);
    CHECK(argand_thermal_exchange(&pair,3,SECOND+1,&result)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(near(result.first.energy,2*(150+.75*difference)));
    pair = (ArgandThermalPair){.first={.heat_capacity=1e-6,.energy=1e24},.second={.heat_capacity=1e12,.energy=0}};
    OK(argand_thermal_exchange(&pair,1e6,SECOND,&result));
    CHECK(near(result.first.energy,1e6) && result.second.energy==1e24);
    pair = (ArgandThermalPair){.first={.heat_capacity=1e-6,.energy=1e24},.second={.heat_capacity=1e-6,.energy=1e24}};
    OK(argand_thermal_exchange(&pair,1e-6,SECOND,&result));
    CHECK(result.first.energy==1e24 && result.second.energy==1e24);
    pair = (ArgandThermalPair){.first={.heat_capacity=2,.energy=1e24},.second={.heat_capacity=1,.energy=5e23}};
    OK(argand_thermal_exchange(&pair,.25,SECOND,&result));
    CHECK(result.first.energy==pair.first.energy && result.second.energy==pair.second.energy);
    pair = (ArgandThermalPair){.first={.heat_capacity=1,.energy=1e24},.second={.heat_capacity=1,.energy=.9999*1e24}};
    OK(argand_thermal_exchange(&pair,1e-7,1,&result));
    CHECK(result.first.energy==pair.first.energy && result.second.energy==pair.second.energy);
    pair = (ArgandThermalPair){.first={.heat_capacity=98943258681.00027,.energy=1e24},.second={.heat_capacity=2.257004654260098e-5,.energy=186396561.61701056}};
    OK(argand_thermal_exchange(&pair,348.8634777583258,483723,&result));
    CHECK(result.first.energy<=pair.first.energy && result.second.energy>pair.second.energy);
    pair = (ArgandThermalPair){.first={.heat_capacity=1e-6,.energy=1e24},.second={.heat_capacity=1e-6,.energy=0}};
    OK(argand_thermal_exchange(&pair,0x1p-1074,1,&result));
    CHECK(result.first.energy==1e24 && fabs(result.second.energy/0x1.a784379d99db4p-995-1) < 1e-12);
    const ArgandThermalPair previous = result;
    pair = (ArgandThermalPair){.first={.heat_capacity=0x1.a784379d99db4p-1,.energy=1e24},.second={.heat_capacity=0x1.a784379d99db3p-1,.energy=1e24}};
    CHECK(argand_thermal_exchange(&pair,1000,SECOND,&result)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(result.first.energy==previous.first.energy && result.second.energy==previous.second.energy);
    pair = (ArgandThermalPair){.first={.heat_capacity=1,.energy=0x1p-1074},.second={.heat_capacity=4,.energy=0}};
    OK(argand_thermal_exchange(&pair,.64,SECOND,&result));
    CHECK(result.first.energy==0x1p-1074 && result.second.energy==0);
    return 0;
}

static int transport(void)
{
    const double ln2 = 0x1.62e42fefa39efp-1;
    const ArgandTransportCellOptions locals[] = {
        {.water_capacity=8,.foam_capacity=4,.substrate_heat_capacity=2,.foam_generation=2},
        {.water_capacity=3,.foam_capacity=1,.substrate_heat_capacity=2,
         .inlet_rate=2,.inlet_temperature=300,.foam_decay=ln2},
        {.water_capacity=8,.foam_capacity=8,.substrate_heat_capacity=2},
    };
    const ArgandTransportEdge edges[] = {
        {.source=0,.destination=1,.water_rate=6,.foam_rate=1,.conductance=0},{.source=0,.destination=ARGAND_TRANSPORT_DRAIN,.water_rate=2,.foam_rate=1,.conductance=0},{.source=1,.destination=2,.water_rate=9,.foam_rate=1,.conductance=0}
    };
    const ArgandTransportOptions o = {.cells=locals,.cell_count=3,.edges=edges,.edge_count=3,.water_heat_capacity=2};
    const ArgandTransportCell original[] = {{.water=4,.foam=4,.energy=2000},{.water=0,.foam=0,.energy=200},{.water=3,.foam=1,.energy=3200}};
    ArgandTransportCell cells[3];
    memcpy(cells,original,sizeof cells);
    ArgandTransportBudget budget;
    OK(argand_surface_transport_step(&o,cells,SECOND,&budget));
    CHECK(cells[0].water==0 && cells[0].foam==2 && near(cells[0].energy,400));
    CHECK(cells[1].water==3 && cells[1].foam==1 && near(cells[1].energy,5200.0/3));
    CHECK(same(cells[2],original[2]));
    CHECK(budget.water_drained==1 && budget.water_spilled==2 && budget.water_inlet==2);
    CHECK(budget.foam_drained==2 && budget.foam_generated==2 && near(budget.foam_decayed,1));
    CHECK(near(budget.heat_inlet,1200) && near(budget.heat_drained,400) &&
          near(budget.heat_spilled,2600.0/3));
    CHECK(near(cells[0].energy+cells[1].energy+cells[2].energy,
               5400+budget.heat_inlet-budget.heat_drained-budget.heat_spilled));

    ArgandTransportCell restored[3];
    memcpy(restored,original,sizeof restored);
    OK(argand_surface_transport_step(&o,restored,SECOND,NULL));
    for (unsigned i=0;i<3;++i) CHECK(same(cells[i],restored[i]));
    /* A caller can remove a cell by supplying a new topology and snapshot. */
    ArgandTransportOptions cropped = {.cells=locals,.cell_count=1,.edges=NULL,.edge_count=0,.water_heat_capacity=2};
    OK(argand_surface_transport_step(&cropped,restored,SECOND,NULL));
    CHECK(same(cells[1],restored[1]) && same(cells[2],restored[2]));
    return 0;
}

static int atmosphere(void)
{
    const double ln2 = 0x1.62e42fefa39efp-1;
    ArgandTransportCellOptions local = {
        .water_capacity=4,.foam_capacity=2,.substrate_heat_capacity=2,.evaporation=ln2,
        .latent_heat=5,.ambient_temperature=50,.ambient_conductance=3*ln2,.power=4
    };
    const ArgandTransportOptions o = {.cells=&local,.cell_count=1,.edges=NULL,.edge_count=0,.water_heat_capacity=1};
    ArgandTransportCell cell = {.water=2,.foam=0,.energy=400};
    ArgandTransportBudget b;
    OK(argand_surface_transport_step(&o,&cell,SECOND,&b));
    const double pre = 295, expected = pre*.5+150*.5+2/ln2;
    CHECK(near(cell.water,1) && near(cell.energy,expected));
    CHECK(near(b.heat_evaporated,100) && near(b.heat_latent,5) && b.heat_applied==4);
    CHECK(near(cell.energy,400-b.heat_evaporated-b.heat_latent+b.heat_applied+b.heat_ambient));

    local.latent_heat=1000;
    local.ambient_conductance=0;
    local.power=0;
    cell = (ArgandTransportCell){.water=2,.foam=0,.energy=44};
    OK(argand_surface_transport_step(&o,&cell,SECOND,&b));
    CHECK(near(b.water_evaporated,44.0/1011) && cell.energy==0);
    CHECK(near(b.heat_evaporated+b.heat_latent,44));

    local.evaporation=40;
    local.latent_heat=0;
    local.foam_decay=40;
    cell = (ArgandTransportCell){.water=2,.foam=1,.energy=400};
    OK(argand_surface_transport_step(&o,&cell,SECOND,&b));
    CHECK(fabs(cell.water/(2*exp(-40))-1) < 1e-12);
    CHECK(fabs(cell.foam/exp(-40)-1) < 1e-12);
    CHECK(near(cell.energy,200));
    local.evaporation=50;
    local.latent_heat=1e-30;
    local.water_capacity=100000;
    local.substrate_heat_capacity=1e-6;
    const ArgandTransportOptions high_specific_heat = {.cells=&local,.cell_count=1,.edges=NULL,.edge_count=0,.water_heat_capacity=1e6};
    cell = (ArgandTransportCell){.water=100000,.foam=0,.energy=1e20};
    OK(argand_surface_transport_step(&high_specific_heat,&cell,SECOND,&b));
    CHECK(fabs(cell.water/(100000*exp(-50))-1) < 1e-12);
    CHECK(near(cell.energy,(1e-6+cell.water*1e6)*1e9));
    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1,.power=-1e18};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=33e12};
    const ArgandTransportOptions dry = {.cells=&local,.cell_count=1,.edges=NULL,.edge_count=0,.water_heat_capacity=0};
    OK(argand_surface_transport_step(&dry,&cell,33,&b));
    CHECK(cell.energy==0 && b.heat_applied==-33e12);

    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1e6,.water_capacity=999999,
                                         .power=1e18,.ambient_conductance=1e-5};
    cell = (ArgandTransportCell){.water=999999,.foam=0,.energy=0};
    OK(argand_surface_transport_step(&high_specific_heat,&cell,SECOND,&b));
    CHECK(cell.energy==1e18 && fabs(b.heat_ambient+5) < 1e-10);
    local.power=-1e18;
    cell = (ArgandTransportCell){.water=999999,.foam=0,.energy=1e18};
    CHECK(argand_surface_transport_step(&high_specific_heat,&cell,SECOND,&b)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(cell.energy==1e18 && fabs(b.heat_ambient+5) < 1e-10);
    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1,.ambient_temperature=1,
                                         .ambient_conductance=6,.power=-6};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=0};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(cell.energy==0 && b.heat_applied==-6 && b.heat_ambient==6);
    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1e6,.ambient_temperature=1e6,
                                         .ambient_conductance=20000,.power=-2e10};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=1e-10};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(fabs(cell.energy/(1e-10*exp(-.02))-1) < 1e-12);
    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1,.ambient_temperature=1,
                                         .ambient_conductance=750,.power=-750};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=1e24};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(fabs(cell.energy/0x1.a150b00730349p-1003-1) < 1e-12);
    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1e-6,.ambient_conductance=0x1p-1074};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=1e24};
    OK(argand_surface_transport_step(&dry,&cell,1,&b));
    CHECK(cell.energy==1e24 && fabs(b.heat_ambient/-0x1.a784379d99db4p-995-1) < 1e-12);
    local = (ArgandTransportCellOptions){.water_capacity=1e6,.foam_capacity=1e6,
                                         .substrate_heat_capacity=1,.foam_decay=750,.evaporation=750};
    const ArgandTransportOptions wet = {.cells=&local,.cell_count=1,.edges=NULL,.edge_count=0,.water_heat_capacity=1};
    cell = (ArgandTransportCell){.water=1e6,.foam=1e6,.energy=0};
    OK(argand_surface_transport_step(&wet,&cell,SECOND,&b));
    CHECK(cell.water==0x0.0000000000f09p-1022 && cell.foam==cell.water);

    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1,.ambient_conductance=4,
                                         .power=-0x1.53601abd13d8fp+49};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=1e16};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(fabs(cell.energy/0x1.563c329e7b0c9p-7-1) < 1e-10);
    local = (ArgandTransportCellOptions){.substrate_heat_capacity=1,.ambient_temperature=.5,
                                         .ambient_conductance=0x1p-60,.power=-1};
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=1};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(fabs(cell.energy/0x1.5555555555555p-124-1) < 1e-12 && cell.energy==b.heat_ambient);
    local.substrate_heat_capacity = 0x1.0000000000001p+0;
    local.ambient_temperature = 0x1.ffffffffffffep-2;
    local.ambient_conductance = 0x1p-102;
    cell = (ArgandTransportCell){.water=0,.foam=0,.energy=1};
    CHECK(argand_surface_transport_step(&dry,&cell,SECOND,&b)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(cell.energy==1);
    local = (ArgandTransportCellOptions){.water_capacity=1,.substrate_heat_capacity=1,
                                         .latent_heat=0x1p-1074,.evaporation=.25};
    cell = (ArgandTransportCell){.water=1,.foam=0,.energy=0};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(cell.water==1 && b.water_evaporated==0 && b.heat_latent==0);
    local.latent_heat = 0x1p-1073;
    local.evaporation = 1;
    cell = (ArgandTransportCell){.water=1,.foam=0,.energy=0x1p-1074};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(cell.water==.5 && b.water_evaporated==.5 && b.heat_latent==0x1p-1074);
    local.evaporation = .6;
    cell = (ArgandTransportCell){.water=1,.foam=0,.energy=0x1p-1074};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(near(cell.water,exp(-.6)) && b.water_evaporated<.5);
    local = (ArgandTransportCellOptions){.water_capacity=1e6,.substrate_heat_capacity=1,
                                         .latent_heat=1e12,.evaporation=ln2,.power=-10};
    cell = (ArgandTransportCell){.water=1e6,.foam=0,.energy=5e17};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(near(cell.energy,1.595234069231497) && b.heat_applied==-10);
    local.evaporation=40;
    local.power=-1;
    cell = (ArgandTransportCell){.water=1e6,.foam=0,.energy=1e18};
    OK(argand_surface_transport_step(&dry,&cell,SECOND,&b));
    CHECK(near(cell.energy,1e18*exp(-40)-1) && b.heat_applied==-1);
    return 0;
}

static int small_transfers(void)
{
    const double capacity = 0x1p19, added = 0x1p-34, energy = 1e18;
    ArgandTransportCellOptions local = {
        .water_capacity=capacity,.foam_capacity=capacity,.substrate_heat_capacity=1,
        .inlet_rate=added,.foam_generation=added
    };
    const ArgandTransportOptions one = {.cells=&local,.cell_count=1,.edges=NULL,.edge_count=0,.water_heat_capacity=1};
    const ArgandTransportCell full = {.water=capacity,.foam=capacity,.energy=energy};
    ArgandTransportCell cell = full;
    ArgandTransportBudget b;
    OK(argand_surface_transport_step(&one,&cell,SECOND,&b));
    CHECK(cell.water==capacity && cell.foam==capacity && cell.energy==nextafter(energy,0));
    CHECK(b.water_spilled==added && b.foam_spilled==added);
    CHECK(near(b.heat_spilled,energy*added/(capacity+1+added)));

    local.power = -energy;
    cell = full;
    b = (ArgandTransportBudget){.water_spilled=17,.heat_applied=93};
    CHECK(argand_surface_transport_step(&one,&cell,SECOND,&b)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same(cell,full) && b.water_spilled==17 && b.heat_applied==93);
    cell.water = nextafter(capacity,0);
    OK(argand_surface_transport_step(&one,&cell,SECOND,&b));
    CHECK(cell.energy==0 && b.water_spilled==0);

    const double tiny = 0x1p-1074;
    const ArgandTransportCellOptions cells[] = {
        {.water_capacity=1,.foam_capacity=1,.substrate_heat_capacity=1},
        {.water_capacity=1,.foam_capacity=1,.substrate_heat_capacity=1},
        {.water_capacity=1,.foam_capacity=1,.substrate_heat_capacity=1,.power=-4*tiny}
    };
    const ArgandTransportEdge edges[] = {
        {.source=0,.destination=2,.water_rate=tiny,.foam_rate=tiny,.conductance=0},{.source=0,.destination=2,.water_rate=tiny,.foam_rate=tiny,.conductance=0},{.source=1,.destination=2,.water_rate=tiny,.foam_rate=tiny,.conductance=0},{.source=1,.destination=2,.water_rate=tiny,.foam_rate=tiny,.conductance=0}
    };
    const ArgandTransportOptions network = {.cells=cells,.cell_count=3,.edges=edges,.edge_count=4,.water_heat_capacity=1};
    ArgandTransportCell state[] = {{.water=1,.foam=1,.energy=4},{.water=1,.foam=1,.energy=4},{0}};
    OK(argand_surface_transport_step(&network,state,SECOND/4,&b));
    CHECK(same(state[2],(ArgandTransportCell){.water=tiny,.foam=tiny,.energy=tiny}) && b.heat_applied==-tiny);
    return 0;
}

static int routed_midpoints(void)
{
    ArgandTransportCellOptions local[] = {
        {.water_capacity=1,.substrate_heat_capacity=1},
        {.water_capacity=1,.substrate_heat_capacity=1},
        {.water_capacity=2,.substrate_heat_capacity=1}
    };
    ArgandTransportEdge edges[] = {
        {.source=0,.destination=2,.water_rate=1,.foam_rate=0,.conductance=0},{.source=0,.destination=ARGAND_TRANSPORT_DRAIN,.water_rate=5,.foam_rate=0,.conductance=0},{.source=1,.destination=2,.water_rate=5,.foam_rate=0,.conductance=0},{.source=1,.destination=ARGAND_TRANSPORT_DRAIN,.water_rate=1,.foam_rate=0,.conductance=0},
        {.source=0,.destination=ARGAND_TRANSPORT_DRAIN,.water_rate=0x1p-150,.foam_rate=0,.conductance=0}
    };
    ArgandTransportOptions network = {.cells=local,.cell_count=3,.edges=edges,.edge_count=4,.water_heat_capacity=1};
    const ArgandTransportCell warm[] = {{.water=1,.foam=0,.energy=0x1p27},{.water=1,.foam=0,.energy=0x1p27},{.water=0,.foam=0,.energy=1e24}};
    ArgandTransportCell cells[3];
    ArgandTransportBudget b;
    for (size_t count=4;count<=5;++count) {
        network.edge_count = count;
        memcpy(cells,warm,sizeof cells);
        OK(argand_surface_transport_step(&network,cells,SECOND,&b));
        CHECK(cells[2].water==1 && cells[2].energy==1e24 && b.heat_drained==0x1p26);
    }
    edges[4].destination = 2;
    memcpy(cells,warm,sizeof cells);
    CHECK(argand_surface_transport_step(&network,cells,SECOND,NULL)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same(cells[2],warm[2]));

    network.edge_count = 4;
    local[2].power = -0x1p-1074;
    const ArgandTransportCell cold[] = {{.water=1,.foam=0,.energy=0x1p-1074},{.water=1,.foam=0,.energy=0x1p-1074},{.water=0,.foam=0,.energy=0}};
    memcpy(cells,cold,sizeof cells);
    b = (ArgandTransportBudget){.heat_applied=19};
    CHECK(argand_surface_transport_step(&network,cells,SECOND,&b)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same(cells[0],cold[0]) && same(cells[2],cold[2]) && b.heat_applied==19);

    /* At the receiver cap of zero, the exact mixed heat is halved by
     * spilling one unit of water. The retained heat still ties down. */
    local[2].water_capacity = 0;
    local[2].power = -nextafter(5e16,INFINITY);
    const ArgandTransportCell spill[] = {{.water=1,.foam=0,.energy=16},{.water=1,.foam=0,.energy=16},{.water=0,.foam=0,.energy=1e17}};
    memcpy(cells,spill,sizeof cells);
    CHECK(argand_surface_transport_step(&network,cells,SECOND,NULL)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same(cells[0],spill[0]) && same(cells[2],spill[2]));
    return 0;
}

static int failures(void)
{
    ArgandTransportCellOptions local = {.water_capacity=4,.foam_capacity=3,.substrate_heat_capacity=2,
                                        .inlet_rate=1,.power=-1e10};
    ArgandTransportEdge edge = {.source=0,.destination=ARGAND_TRANSPORT_DRAIN,.water_rate=1,.foam_rate=1,.conductance=0};
    const ArgandTransportOptions o = {.cells=&local,.cell_count=1,.edges=&edge,.edge_count=1,.water_heat_capacity=1};
    const ArgandTransportCell original = {.water=3,.foam=2,.energy=100};
    ArgandTransportCell cell = original;
    ArgandTransportBudget b = {.water_inlet=91,.heat_ambient=92};
    CHECK(argand_surface_transport_step(&o,&cell,SECOND+1,&b)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_surface_transport_step(&o,&cell,SECOND,&b)==ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(same(cell,original) && b.water_inlet==91 && b.heat_ambient==92);
    edge.conductance=1;
    CHECK(argand_surface_transport_step(&o,&cell,0,&b)==ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(same(cell,original) && b.water_inlet==91 && b.heat_ambient==92);
    edge.conductance=0;
    OK(argand_surface_transport_step(&o,&cell,0,&b));
    CHECK(same(cell,original) && b.water_inlet==0 && b.heat_ambient==0);
    local.power=0;
#if !defined(__wasm__)
    fenv_t save;
    CHECK(fegetenv(&save)==0 && fesetround(FE_UPWARD)==0 && feclearexcept(FE_ALL_EXCEPT)==0 &&
          feraiseexcept(FE_DIVBYZERO)==0);
    const int earlier = fetestexcept(FE_ALL_EXCEPT);
    const ArgandResult status = argand_surface_transport_step(&o,&cell,SECOND,&b);
    const int rounding = fegetround(), later = fetestexcept(FE_ALL_EXCEPT);
    CHECK(fesetenv(&save)==0 && status==ARGAND_RESULT_OK && rounding==FE_UPWARD && earlier==later);
#else
    OK(argand_surface_transport_step(&o,&cell,SECOND,&b));
#endif
    CHECK(near(b.water_drained,1) && near(b.foam_drained,2));
    return 0;
}

static ArgandTransportCell inventory(const ArgandTransportCell *cells, size_t count)
{
    ArgandTransportCell total = {0};
    for (size_t i=0;i<count;++i) {
        total.water += cells[i].water;
        total.foam += cells[i].foam;
        total.energy += cells[i].energy;
    }
    return total;
}

static int stress(void)
{
    ArgandTransportCellOptions local[ARGAND_TRANSPORT_MAX_CELLS] = {{0}};
    ArgandTransportCell current[ARGAND_TRANSPORT_MAX_CELLS], original[ARGAND_TRANSPORT_MAX_CELLS];
    ArgandTransportEdge edges[ARGAND_TRANSPORT_MAX_EDGES];
    for (size_t i=0;i<ARGAND_TRANSPORT_MAX_CELLS;++i) {
        local[i] = (ArgandTransportCellOptions){.water_capacity=10,.foam_capacity=4,.substrate_heat_capacity=2,
                   .inlet_rate=1,.inlet_temperature=4,.foam_generation=.2,.foam_decay=.3,
                   .evaporation=.2,.latent_heat=3,.ambient_temperature=5,.ambient_conductance=2,.power=1};
        original[i] = (ArgandTransportCell){.water=(double)(i%9),.foam=(double)(i%4),.energy=(double)(10+i)};
        for (unsigned j=0;j<4;++j) {
            const size_t destination = j==3 ? ARGAND_TRANSPORT_DRAIN : (i+1+17*j)%ARGAND_TRANSPORT_MAX_CELLS;
            edges[4*i+j] = (ArgandTransportEdge){.source=i,.destination=destination,.water_rate=.25*(j+1),.foam_rate=.125*(j+1),.conductance=j<3 ? .75 : 0};
        }
    }
    const ArgandTransportOptions o = {.cells=local,.cell_count=ARGAND_TRANSPORT_MAX_CELLS,.edges=edges,.edge_count=ARGAND_TRANSPORT_MAX_EDGES,.water_heat_capacity=1.5};
    memcpy(current,original,sizeof current);
    for (unsigned j=1;j<=128;++j) {
        const ArgandTransportCell before = inventory(current,o.cell_count);
        ArgandTransportBudget b;
        OK(argand_surface_transport_step(&o,current,1000*j,&b));
        const ArgandTransportCell after = inventory(current,o.cell_count);
        CHECK(near(after.water,before.water+b.water_inlet-b.water_drained-b.water_spilled-b.water_evaporated));
        CHECK(near(after.foam,before.foam+b.foam_generated-b.foam_drained-b.foam_spilled-b.foam_decayed));
        CHECK(near(after.energy,before.energy+b.heat_inlet-b.heat_drained-b.heat_spilled-b.heat_evaporated-
                               b.heat_latent+b.heat_applied+b.heat_ambient));
    }
    for (unsigned j=1;j<=128;++j) OK(argand_surface_transport_step(&o,original,1000*j,NULL));
    for (size_t i=0;i<o.cell_count;++i) CHECK(same(current[i],original[i]));
    return 0;
}

static int run_contract(void)
{
    return exchange() || transport() || atmosphere() || small_transfers() || routed_midpoints() ||
           failures() || stress();
}
