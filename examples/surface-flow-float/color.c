/* The example's OKLab to sRGB conversion: the OKLab matrices, a
 * 16-step chroma bisection back into gamut and its sRGB encoding table.
 * Particle inks that vary continuously (cinder heat) need the formula,
 * not a palette. */
#include "scene.h"

static const double srgb_linear[256] = {
#include "srgb.inc"
};

static ArgandVec3 lab_linear(double l, double a, double b)
{
    double x = l+.3963377774*a+.2158037573*b, m = l-.1055613458*a-.0638541728*b, s = l-.0894841775*a-1.291485548*b;
    x = x*x*x;
    m = m*m*m;
    s = s*s*s;
    return (ArgandVec3){4.0767416621*x-3.3077115913*m+.2309699292*s,-1.2684380046*x+2.6097574011*m-.3413193965*s,
                        -.0041960863*x-.7034186147*m+1.707614701*s};
}

static bool in_gamut(ArgandVec3 v)
{
    return v.x >= 0 && v.x <= 1 && v.y >= 0 && v.y <= 1 && v.z >= 0 && v.z <= 1;
}

static uint32_t gamma_byte(double c)
{
    c = c < 0 ? 0 : c > 1 ? 1 : c;
    int lo = 0, hi = 255;
    while (lo < hi) {
        const int mid = (lo+hi)/2;
        if (c > (srgb_linear[mid]+srgb_linear[mid+1])*.5) lo = mid+1;
        else hi = mid;
    }
    return (uint32_t)lo;
}

uint32_t lab_color(double l, double a, double b)
{
    ArgandVec3 v = lab_linear(l,a,b);
    if (!in_gamut(v)) {
        double lo = 0, hi = 1;
        for (int i = 0; i < 16; ++i) {
            const double mid = (lo+hi)/2;
            if (in_gamut(lab_linear(l,a*mid,b*mid))) lo = mid;
            else hi = mid;
        }
        v = lab_linear(l,a*lo,b*lo);
    }
    return gamma_byte(v.x) << 16 | gamma_byte(v.y) << 8 | gamma_byte(v.z);
}

/* Lightness and chroma in millionths, hue in thousandths of a degree, as
 * the example's integer entry point takes them. */
uint32_t oklch_color(double l, double c, double hue_degrees)
{
    const int32_t li = (int32_t)(l*1e6), ci = (int32_t)(c*1e6), hi = (int32_t)(hue_degrees*1000);
    if (!li) return 0;
    if (li == 1000000) return 0xffffff;
    return lab_color(li/1e6,ci/1e6*argand_table_cos(hi/1000.0),ci/1e6*argand_table_sin(hi/1000.0));
}
