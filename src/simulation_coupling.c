#include "simulation_internal.h"
#include "spatial_geometry_internal.h"

#define DRAG_INERTIA_MIN 1e-6
#define DRAG_INERTIA_MAX 1e12

typedef struct DragAxis {
    double first, second, impulse;
    ArgandSpatialExact dissipated, unit;
} DragAxis;

static bool valid_axis(double inertia, double conductance)
{
    return inertia>=DRAG_INERTIA_MIN && inertia<=DRAG_INERTIA_MAX &&
        conductance>=0 && conductance<=ARGAND_SIMULATION_COORDINATE_LIMIT;
}

static void drag_velocity(DragAxis *result, const ArgandSpatialExact *equilibrium,
                          const ArgandSpatialExact *relative, const ArgandSpatialExact *first_mass,
                          const ArgandSpatialExact *second_mass, const ArgandSpatialExact *total_mass,
                          const ArgandSpatialExact *loss, const ArgandSpatialExact *unit)
{
    ArgandSpatialExact retained, tail, mean, denominator, weighted, endpoint;
    argand_spatial_exact_subtract(&retained,unit,loss);
    argand_spatial_exact_multiply(&tail,relative,&retained);
    argand_spatial_exact_multiply(&mean,equilibrium,unit);
    argand_spatial_exact_multiply(&denominator,total_mass,unit);
    argand_spatial_exact_multiply(&weighted,&tail,second_mass);
    argand_spatial_exact_add(&endpoint,&mean,&weighted);
    result->first = argand_spatial_exact_quotient(&endpoint,&denominator);
    argand_spatial_exact_multiply(&weighted,&tail,first_mass);
    argand_spatial_exact_subtract(&endpoint,&mean,&weighted);
    result->second = argand_spatial_exact_quotient(&endpoint,&denominator);
}

static void drag_budgets(DragAxis *result, const ArgandSpatialExact *relative, const ArgandSpatialExact *product,
                         const ArgandSpatialExact *mass, const ArgandSpatialExact *n, const ArgandSpatialExact *d,
                         const ArgandSpatialExact *loss, const ArgandSpatialExact *unit)
{
    ArgandSpatialExact relative_mass, moved, denominator;
    argand_spatial_exact_multiply(&relative_mass,relative,product);
    argand_spatial_exact_multiply(&moved,&relative_mass,loss);
    argand_spatial_exact_multiply(&denominator,mass,unit);
    result->impulse = argand_spatial_exact_quotient(&moved,&denominator);

    ArgandSpatialExact twice, exponent, energy_loss, energy_unit, energy;
    argand_spatial_exact_number(&twice,2,0);
    argand_spatial_exact_multiply(&exponent,n,&twice);
    argand_simulation_loss(&exponent,d,&energy_loss,&energy_unit);
    argand_spatial_exact_multiply(&energy,&relative_mass,relative);
    argand_spatial_exact_multiply(&result->dissipated,&energy,&energy_loss);
    argand_spatial_exact_multiply(&denominator,mass,&energy_unit);
    argand_spatial_exact_multiply(&result->unit,&denominator,&twice);
}

static void drag_axis(double a, double b, double conductance, ArgandTimeUs elapsed,
                      double u, double v, DragAxis *out)
{
    if (!conductance || !elapsed || u==v) {
        out->first = u;
        out->second = v;
        out->impulse = 0;
        argand_spatial_exact_number(&out->dissipated,0,0);
        argand_spatial_exact_number(&out->unit,1,0);
        return;
    }
    ArgandSpatialExact first_mass, second_mass, mass, product, time, micros, n, d, loss, unit;
    argand_spatial_exact_number(&first_mass,a,0);
    argand_spatial_exact_number(&second_mass,b,0);
    argand_spatial_exact_add(&mass,&first_mass,&second_mass);
    argand_spatial_exact_multiply(&product,&first_mass,&second_mass);
    argand_simulation_product(&time,conductance,(double)elapsed);
    argand_spatial_exact_multiply(&n,&time,&mass);
    argand_spatial_exact_number(&micros,1000000,0);
    argand_spatial_exact_multiply(&d,&product,&micros);
    argand_simulation_loss(&n,&d,&loss,&unit);

    ArgandSpatialExact first, second, equilibrium, relative;
    argand_simulation_product(&first,a,u);
    argand_simulation_product(&second,b,v);
    argand_spatial_exact_add(&equilibrium,&first,&second);
    argand_exact_difference(u,v,&relative);
    drag_velocity(out,&equilibrium,&relative,&first_mass,&second_mass,&mass,&loss,&unit);
    drag_budgets(out,&relative,&product,&mass,&n,&d,&loss,&unit);
}

static void add_energy(ArgandSpatialExact *total, ArgandSpatialExact *unit, const DragAxis *axis)
{
    if (!axis->dissipated.count) return;
    ArgandSpatialExact a, b, sum, denominator;
    argand_spatial_exact_multiply(&a,total,&axis->unit);
    argand_spatial_exact_multiply(&b,&axis->dissipated,unit);
    argand_spatial_exact_add(&sum,&a,&b);
    argand_spatial_exact_multiply(&denominator,unit,&axis->unit);
    argand_spatial_exact_copy(total,&sum);
    argand_spatial_exact_copy(unit,&denominator);
}

static ArgandResult drag_exchange(ArgandVec3 first_inertia, ArgandVec3 second_inertia, ArgandVec3 conductance,
                                  ArgandVec3 first, ArgandVec3 second, ArgandTimeUs elapsed, ArgandDragResult *out)
{
    if (elapsed>ARGAND_SIMULATION_STEP_LIMIT) return ARGAND_RESULT_OUT_OF_RANGE;
    fenv_t saved;
    if (!argand_begin_standard_fp(&saved)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    const double a[3] = {first_inertia.x,first_inertia.y,first_inertia.z};
    const double b[3] = {second_inertia.x,second_inertia.y,second_inertia.z};
    const double g[3] = {conductance.x,conductance.y,conductance.z};
    if (!argand_simulation_vector(first) || !argand_simulation_vector(second))
        return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);
    for (unsigned i=0;i<3;++i)
        if (!valid_axis(a[i],g[i]) || !valid_axis(b[i],g[i]))
            return argand_simulation_finish(&saved,ARGAND_RESULT_INVALID_ARGUMENT);

    const double u[3] = {first.x,first.y,first.z}, v[3] = {second.x,second.y,second.z};
    double updated_a[3], updated_b[3], impulse[3];
    ArgandSpatialExact dissipated, unit;
    argand_spatial_exact_number(&dissipated,0,0);
    argand_spatial_exact_number(&unit,1,0);
    for (unsigned i=0;i<3;++i) {
        DragAxis axis;
        drag_axis(a[i],b[i],g[i],elapsed,u[i],v[i],&axis);
        updated_a[i] = axis.first;
        updated_b[i] = axis.second;
        impulse[i] = axis.impulse;
        add_energy(&dissipated,&unit,&axis);
    }
    const ArgandDragResult result = {
        .first_velocity={updated_a[0],updated_a[1],updated_a[2]},
        .second_velocity={updated_b[0],updated_b[1],updated_b[2]},
        .impulse_on_second={impulse[0],impulse[1],impulse[2]},
        .dissipated_energy=argand_spatial_exact_quotient(&dissipated,&unit)
    };
    const ArgandResult status = argand_simulation_finish(&saved,ARGAND_RESULT_OK);
    if (status==ARGAND_RESULT_OK) *out = result;
    return status;
}

ArgandResult argand_linear_drag_exchange(const ArgandLinearPair *stores, double conductance, ArgandTimeUs elapsed,
                                  ArgandDragResult *out)
{
    if (!stores || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double a = stores->first.mass, b = stores->second.mass;
    return drag_exchange((ArgandVec3){a,a,a},(ArgandVec3){b,b,b},(ArgandVec3){conductance,conductance,conductance},
                         stores->first.velocity,stores->second.velocity,elapsed,out);
}

ArgandResult argand_angular_drag_exchange(const ArgandAngularPair *stores, ArgandVec3 conductance, ArgandTimeUs elapsed,
                                   ArgandDragResult *out)
{
    if (!stores || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    return drag_exchange(stores->first.inertia,stores->second.inertia,conductance,
                         stores->first.velocity,stores->second.velocity,elapsed,out);
}
