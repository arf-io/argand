/* The examples' numeric helpers: table trigonometry, roots, easing,
 * hashing and colour mixing. They are art: the look depends on their
 * exact rounding. */
#include "look_math.h"

#include <math.h>
#include <string.h>

#include "tables.inc"

double look_floor(double x)
{
    const int64_t i = (int64_t)x;
    return (double)i - (x < (double)i);
}

double look_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Degrees through a 4096-step Q30 table with linear interpolation. */
double look_sin(double d)
{
    double p = d / 360.0;
    p -= look_floor(p);
    p *= 4096;
    const int i = (int)p;
    return (SIN_Q30[i] + (SIN_Q30[i + 1] - (double)SIN_Q30[i]) * (p - i)) / 1073741824.0;
}
double look_cos(double d) { return look_sin(d + 90); }

double look_sqrt(double v)
{
    if (v <= 0) return 0;
    uint64_t bits;
    memcpy(&bits, &v, 8);
    bits = (bits >> 1) + 0x1ff8000000000000ull;
    double r;
    memcpy(&r, &bits, 8);
    for (int i = 0; i < 7; i++) r = (r + v / r) * .5;
    return r;
}

/* motion.c's bounded arc tangent approximation, degrees. */
double look_angle(double y, double x)
{
    if (fabs(x) + fabs(y) < 1e-12) return 0;
    const double a = fabs(y) + 1e-14;
    double r, theta;
    if (x >= 0) { r = (x - a) / (x + a); theta = 45; }
    else { r = (x + a) / (a - x); theta = 135; }
    theta += (.1963 * r * r - .9817) * r * 180 / 3.14159265358979323846;
    return y < 0 ? -theta : theta;
}

double look_ease(double p, int e)
{
    p = look_clamp(p, 0, 1);
    switch (e) {
    case 1: return p * p;
    case 2: return 1 - (1 - p) * (1 - p);
    case 3: return p * p * (3 - 2 * p);
    case 4: return p * p * p * (p * (p * 6 - 15) + 10);
    case 5: return .5 - .5 * look_cos(p * 180);
    case 6: return p >= 1 ? 1 : 0;
    default: return p;
    }
}

uint32_t look_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

double look_random(uint32_t s, uint32_t i, uint32_t p)
{
    return (look_hash(s ^ (i * 0x9e3779b9u) ^ (p * 0x85ebca6bu)) >> 8) / 16777216.0;
}

uint32_t look_mix(uint32_t a, uint32_t b, double t)
{
    t = look_clamp(t, 0, 1);
    uint32_t o = 0;
    for (int k = 0; k < 3; k++) {
        const int shift = k * 8;
        const double x = (a >> shift) & 255, y = (b >> shift) & 255;
        o |= (uint32_t)(x + (y - x) * t + .5) << shift;
    }
    return o;
}

static int gamma_byte(double c)
{
    c = look_clamp(c, 0, 1);
    int lo = 0, hi = 255;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (c > (SRGB_LINEAR[mid] + SRGB_LINEAR[mid + 1]) * .5) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static void lab_linear(double L, double a, double b, double out[3])
{
    double l = L + .3963377774 * a + .2158037573 * b, m = L - .1055613458 * a - .0638541728 * b,
           s = L - .0894841775 * a - 1.291485548 * b;
    l = l * l * l;
    m = m * m * m;
    s = s * s * s;
    out[0] = 4.0767416621 * l - 3.3077115913 * m + .2309699292 * s;
    out[1] = -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s;
    out[2] = -.0041960863 * l - .7034186147 * m + 1.707614701 * s;
}

static int in_gamut(const double v[3])
{
    return v[0] >= 0 && v[0] <= 1 && v[1] >= 0 && v[1] <= 1 && v[2] >= 0 && v[2] <= 1;
}

uint32_t look_lab_color(double L, double a, double b)
{
    double v[3];
    lab_linear(L, a, b, v);
    if (!in_gamut(v)) {
        double lo = 0, hi = 1;
        for (int i = 0; i < 16; i++) {
            const double mid = (lo + hi) / 2;
            lab_linear(L, a * mid, b * mid, v);
            if (in_gamut(v)) lo = mid;
            else hi = mid;
        }
        lab_linear(L, a * lo, b * lo, v);
    }
    return (uint32_t)gamma_byte(v[0]) << 16 | (uint32_t)gamma_byte(v[1]) << 8 | (uint32_t)gamma_byte(v[2]);
}

uint32_t look_oklch(int32_t l, int32_t c, int32_t h)
{
    if (l < 0 || l > 1000000 || c < 0 || c > 500000 || h < -36000000 || h > 36000000) return 0xffffffffu;
    if (!l) return 0;
    if (l == 1000000) return 0xffffffu;
    return look_lab_color(l / 1e6, c / 1e6 * look_cos(h / 1000.0), c / 1e6 * look_sin(h / 1000.0));
}

static double table_sine(void *user, double degrees) { (void)user; return look_sin(degrees); }
static double table_cosine(void *user, double degrees) { (void)user; return look_cos(degrees); }
static double approximate_angle(void *user, double y, double x) { (void)user; return look_angle(y, x); }
static double newton_root(void *user, double v) { (void)user; return look_sqrt(v); }

const ArgandMath look_table_math = {.sine = table_sine, .cosine = table_cosine, .arc_tangent = approximate_angle, .square_root = newton_root, .user = NULL};

double look_pow_positive(double x, double power)
{
    if (x <= 0) return power == 0 ? 1 : 0;
    if (power == 0 || x == 1) return 1;
    int e = 0;
    while (x < .75) { x *= 2; e--; }
    while (x > 1.5) { x *= .5; e++; }
    double z = (x - 1) / (x + 1), z2 = z * z, term = z, sum = 0;
    for (int i = 1; i <= 39; i += 2) { sum += term / i; term *= z2; }
    double y = (2 * sum + e * .69314718055994530942) * power;
    if (y < -700) return 0;
    if (y > 700) y = 700;
    int n = (int)look_floor(y / .69314718055994530942 + .5);
    double r = y - n * .69314718055994530942, value = 1, t = 1;
    for (int i = 1; i <= 18; i++) { t *= r / i; value += t; }
    while (n > 0) { value *= 2; n--; }
    while (n < 0) { value *= .5; n++; }
    return value;
}

/* Names the carried-over window palette source links against. */
double nrClamp(double v, double lo, double hi) { return look_clamp(v, lo, hi); }
double nrAbs(double x) { return x < 0 ? -x : x; }
double nrPowPositive(double x, double power) { return look_pow_positive(x, power); }
double nrSqrt(double v) { return look_sqrt(v); }
