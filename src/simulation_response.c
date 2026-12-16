#include "simulation_internal.h"

/* A high and low binary64 pair keeps an extra term when a finite
 * relaxation ratio can affect a small endpoint or a range boundary. */

static ArgandSimulationDouble thermal_sum(double a, double b)
{
    const double sum = a+b;
    const double position = sum-a;
    return (ArgandSimulationDouble){sum,(a-(sum-position))+(b-position)};
}

static ArgandSimulationDouble thermal_add(ArgandSimulationDouble a, ArgandSimulationDouble b)
{
    const ArgandSimulationDouble sum = thermal_sum(a.high,b.high);
    return thermal_sum(sum.high,sum.low+a.low+b.low);
}

static ArgandSimulationDouble thermal_multiply(ArgandSimulationDouble a, ArgandSimulationDouble b)
{
    const double high = a.high*b.high;
    return thermal_sum(high,fma(a.high,b.high,-high)+a.high*b.low+a.low*b.high);
}

static ArgandSimulationDouble thermal_divide_integer(ArgandSimulationDouble value, unsigned divisor)
{
    const double q = value.high/divisor;
    return thermal_sum(q,(fma(-q,divisor,value.high)+value.low)/divisor);
}

ArgandSimulationDouble argand_simulation_ratio(const ArgandSpatialExact *n, const ArgandSpatialExact *d)
{
    const double high = argand_spatial_exact_quotient(n,d);
    ArgandSpatialExact h, multiple, remainder;
    argand_spatial_exact_number(&h,high,0);
    argand_spatial_exact_multiply(&multiple,&h,d);
    argand_spatial_exact_subtract(&remainder,n,&multiple);
    return (ArgandSimulationDouble){high,argand_spatial_exact_quotient(&remainder,d)};
}

void argand_simulation_double_exact(ArgandSpatialExact *out, ArgandSimulationDouble value, int power)
{
    ArgandSpatialExact h, l;
    argand_spatial_exact_number(&h,value.high,power);
    argand_spatial_exact_number(&l,value.low,power);
    argand_spatial_exact_add(out,&h,&l);
}

void argand_simulation_decay(ArgandSimulationDouble x, ArgandSpatialExact *out)
{
    unsigned squares = 0;
    while (x.high > .125) {
        x.high *= .5;
        x.low *= .5;
        ++squares;
    }
    const ArgandSimulationDouble neg = {-x.high,-x.low};
    ArgandSimulationDouble term = neg, difference = term;
    for (unsigned k=2;k<=24;++k) {
        term = thermal_divide_integer(thermal_multiply(term,neg),k);
        difference = thermal_add(difference,term);
    }
    if (!squares) {
        ArgandSpatialExact one, change;
        argand_spatial_exact_number(&one,1,0);
        argand_simulation_double_exact(&change,difference,0);
        argand_spatial_exact_add(out,&one,&change);
        return;
    }
    ArgandSimulationDouble decay = thermal_add((ArgandSimulationDouble){1,0},difference);
    int exponent = 0;
    while (squares--) {
        decay = thermal_multiply(decay,decay);
        int shift;
        decay.high = frexp(decay.high,&shift);
        decay.low = scalbn(decay.low,-shift);
        exponent = 2*exponent+shift;
    }
    argand_simulation_double_exact(out,decay,exponent);
}

void argand_simulation_small_response(const ArgandSpatialExact *n, const ArgandSpatialExact *d,
                           ArgandSpatialExact *numerator, ArgandSpatialExact *denominator)
{
    /* Evaluate through x^4 for response=(1-exp(-x))/x, with x=n/d. */
    const double coefficients[] = {120,-60,20,-5};
    ArgandSpatialExact polynomial, scale;
    argand_spatial_exact_number(&polynomial,1,0);
    argand_spatial_exact_number(&scale,1,0);
    for (unsigned i=4;i>0;--i) {
        ArgandSpatialExact next_scale, term, weighted, next;
        argand_spatial_exact_multiply(&next_scale,&scale,d);
        argand_spatial_exact_number(&term,coefficients[i-1],0);
        argand_spatial_exact_multiply(&weighted,&term,&next_scale);
        argand_spatial_exact_multiply(&term,&polynomial,n);
        argand_spatial_exact_add(&next,&term,&weighted);
        argand_spatial_exact_copy(&polynomial,&next);
        argand_spatial_exact_copy(&scale,&next_scale);
    }
    ArgandSpatialExact factor;
    argand_spatial_exact_number(&factor,120,0);
    argand_spatial_exact_multiply(denominator,&scale,&factor);
    argand_spatial_exact_copy(numerator,&polynomial);
}

void argand_simulation_loss(const ArgandSpatialExact *numerator, const ArgandSpatialExact *denominator,
                            ArgandSpatialExact *loss, ArgandSpatialExact *unit)
{
    const ArgandSimulationDouble x = argand_simulation_ratio(numerator,denominator);
    if (x.high <= 1e-6) {
        ArgandSpatialExact response, scale;
        argand_simulation_small_response(numerator,denominator,&response,&scale);
        argand_spatial_exact_multiply(loss,numerator,&response);
        argand_spatial_exact_multiply(unit,denominator,&scale);
        return;
    }
    argand_spatial_exact_number(unit,1,0);
    if (x.high > 4096) {
        argand_spatial_exact_copy(loss,unit);
        return;
    }
    ArgandSpatialExact decay;
    argand_simulation_decay(x,&decay);
    argand_spatial_exact_subtract(loss,unit,&decay);
}

void argand_simulation_exponential_loss(double rate, ArgandTimeUs elapsed, ArgandSpatialExact *loss, ArgandSpatialExact *unit)
{
    if (!rate) {
        argand_spatial_exact_number(loss,0,0);
        argand_spatial_exact_number(unit,1,0);
        return;
    }
    ArgandSpatialExact numerator, micros;
    argand_simulation_product(&numerator,rate,(double)elapsed);
    argand_spatial_exact_number(&micros,1000000,0);
    argand_simulation_loss(&numerator,&micros,loss,unit);
}
