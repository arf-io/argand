/* The stock window transitions: 43 formulas that move a window's grid
 * with a visibility, its outlines, the camera and pose that place it, and
 * the blends of its mesh and splat programs. Every operation rounds
 * separately, and the trigonometry comes from the SDK's deterministic
 * sources (argand_table_sin, argand_series_sin, argand_sin) or from the series below,
 * so a frame is the same on every platform. */
#include <argand/window_transition.h>

#include <argand/mix.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "allocator.h"
#include "window_transition_internal.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define PI 3.14159265358979323846

typedef struct Identity { const char *name, *description; int kind, algorithm; } Identity;

static const Identity identities[] = {
    {"glass-dissolve", "Fades in place.", 0, 0},
    {"elastic-pop", "Scales up from its centre with an elastic overshoot.", 0, 1},
    {"lamp-genie", "Pours out of an anchor below the window, bending like smoke from a lamp.", 0, 2},
    {"scroll-up", "Unrolls downward from its top edge, rippling in depth.", 0, 3},
    {"scroll-down", "Unrolls upward from its bottom edge, rippling in depth.", 0, 4},
    {"rail-left", "Grows across from its left edge.", 0, 5},
    {"rail-right", "Grows across from its right edge.", 0, 6},
    {"rail-top", "Grows down from its top edge.", 0, 7},
    {"rail-bottom", "Grows up from its bottom edge.", 0, 8},
    {"center-aperture", "Opens out from its centre.", 0, 9},
    {"northwest-aperture", "Opens out from its top-left corner.", 0, 10},
    {"northeast-aperture", "Opens out from its top-right corner.", 0, 11},
    {"southwest-aperture", "Opens out from its bottom-left corner.", 0, 12},
    {"southeast-aperture", "Opens out from its bottom-right corner.", 0, 13},
    {"circular-iris", "A circle opens from its centre to reveal it.", 0, 14},
    {"shard-burst", "Shards fly together out of a seeded burst in depth.", 0, 15},
    {"concertina", "Unfolds in depth like a concertina.", 0, 16},
    {"portal-fold", "Spins in through a full turn out of the distance.", 0, 17},
    {"orbital-bloom", "Swings down into place on a half-turn orbit.", 0, 18},
    {"venetian", "Its slats turn open like a venetian blind.", 0, 19},
    {"ribbon-unfurl", "Unfurls across with a twisting ribbon.", 0, 20},
    {"silk-dissolve", "Fades in place.", 1, 0},
    {"center-bloom", "Blooms out from its centre.", 1, 9},
    {"northwest-bloom", "Blooms out from its top-left corner.", 1, 10},
    {"northeast-bloom", "Blooms out from its top-right corner.", 1, 11},
    {"southwest-bloom", "Blooms out from its bottom-left corner.", 1, 12},
    {"southeast-bloom", "Blooms out from its bottom-right corner.", 1, 13},
    {"circle-bloom", "A circle opens from its centre to reveal it.", 1, 14},
    {"reel-up", "Reels down from its top edge.", 1, 3},
    {"reel-down", "Reels up from its bottom edge.", 1, 4},
    {"pocket-left", "Slides in from the left, clipped to its frame.", 1, 5},
    {"pocket-right", "Slides in from the right, clipped to its frame.", 1, 6},
    {"pocket-top", "Slides down from the top, clipped to its frame.", 1, 7},
    {"pocket-bottom", "Slides up from the bottom, clipped to its frame.", 1, 8},
    {"spring-pop", "Springs up from its bottom edge with an overshoot.", 1, 1},
    {"ribbon-genie", "Pours up from its bottom edge, narrow at the top, with a sideways bend.", 1, 2},
    {"fragment-scatter", "Gathers its blocks out of a seeded scatter.", 1, 15},
    {"accordion-fold", "Unfolds across like an accordion, rippling as it opens.", 1, 16},
    {"origami", "Unfolds from a crease down its middle like paper.", 1, 21},
    {"vortex-fold", "Spirals in out of a vortex through one and a half turns.", 1, 22},
    {"ribbon-unspool", "Unspools from the top row by row with a ripple.", 1, 23},
    {"petal-bloom", "Opens through a six-petal outline.", 1, 24},
    {"gravity-well", "Spirals out of a gravity well through half a turn.", 1, 25},
};
enum { COUNT = sizeof identities / sizeof *identities };

typedef struct Vec { double x, y, z; } Vec;

struct ArgandWindowTransition {
    ArgandAllocator allocator;
    size_t bytes;                       /* Zero: memory the caller owns. */
    const Identity *identity;
    uint32_t seed;
    ArgandWindowTransitionOptions o;    /* Stock values resolved; polygon points at points. */
    ArgandPoint *points;                /* polygon_count points, in the same block just after the transition */
    double visibility;
    /* The camera and pose of the current program. */
    Vec right, up, forward, eye;
    double focal, cx, cy, near_plane, far_plane;
    ArgandCellSize screen;
    Vec pose_right, pose_up, pose_forward;      /* VERTICAL */
    double ycos, ysin, pcos, psin, rcos, rsin;  /* HORIZONTAL and TEXEL */
    /* TEXEL */
    double texture_w, texture_h;
    Vec center;
    bool anchor;
    double anchor_x, anchor_y;
};

/* ---- arithmetic ---- */

static double minimum(double a, double b) { return a < b ? a : b; }
static double maximum(double a, double b) { return a > b ? a : b; }
static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double absolute(double x) { return x < 0 ? -x : x; }

static double floor_of(double x)
{
    const int64_t i = (int64_t)x;
    return (double)(i - (x < (double)i));
}

static double random_at(uint32_t s, uint32_t i, uint32_t p)
{
    return (argand_hash32(s ^ (i * 0x9e3779b9u) ^ (p * 0x85ebca6bu)) >> 8) / 16777216.0;
}

/* The compensated sine of the SOURCE THEATRE formulas. */
static double sin_precise(double radians)
{
    const double pi_low = 1.2246467991473532072e-16;
    const double turns = floor_of(radians / (2 * PI) + .5);
    radians = (radians - turns * (2 * PI)) - turns * (2 * pi_low);
    if (radians > PI / 2) radians = (PI - radians) + pi_low;
    else if (radians < -PI / 2) radians = (-PI - radians) - pi_low;
    double square = radians * radians, term = radians, sum = radians, error = 0;
    for (int i = 1; i <= 12; i++) {
        term *= -square / ((2 * i) * (2 * i + 1));
        const double add = term - error, next = sum + add;
        error = (next - sum) - add;
        sum = next;
    }
    return sum;
}

/* The outline tests' root and short series. */
static double texture_sqrt(double value)
{
    if (value <= 0.0) return 0.0;
    double estimate = value >= 1.0 ? value : 1.0;
    for (int i = 0; i < 24; ++i) estimate = (estimate + value / estimate) * 0.5;
    return estimate;
}

static double texture_sin(double value)
{
    const double tau = 6.28318530717958647692528676655900576;
    const double turns = floor_of(value / tau + 0.5);
    const double x = value - turns * tau, x2 = x * x;
    double term = x, sum = term;
    for (int k = 1; k <= 9; ++k) { term *= -x2 / ((2.0 * k) * (2.0 * k + 1.0)); sum += term; }
    return sum;
}

static double texture_cos(double value)
{
    const double tau = 6.28318530717958647692528676655900576;
    const double turns = floor_of(value / tau + 0.5);
    const double x = value - turns * tau, x2 = x * x;
    double term = 1.0, sum = term;
    for (int k = 1; k <= 10; ++k) { term *= -x2 / ((2.0 * k - 1.0) * (2.0 * k)); sum += term; }
    return sum;
}

static double series_tan(double r)
{
    const double square = r * r;
    double sine = r, cosine = 1, st = r, ct = 1;
    for (int i = 1; i <= 10; i++) {
        st *= -square / ((2 * i) * (2 * i + 1)); sine += st;
        ct *= -square / ((2 * i - 1) * (2 * i)); cosine += ct;
    }
    return sine / cosine;
}

/* An angle in degrees by bisection on the table sine: 24 steps for the
 * native petal, 36 for the source one. */
static double bisected_angle(double x, double y, int steps)
{
    double a = absolute(x), b = absolute(y), lo = 0, hi = 90;
    for (int i = 0; i < steps; i++) {
        const double m = (lo + hi) * .5;
        if (a * argand_table_sin(m) < b * argand_table_cos(m)) lo = m; else hi = m;
    }
    double angle = (lo + hi) * .5;
    if (x < 0) angle = 180 - angle;
    if (y < 0) angle = -angle;
    return angle;
}

static Vec vec(double x, double y, double z) { return (Vec){x, y, z}; }
static Vec add(Vec a, Vec b) { return vec(a.x + b.x, a.y + b.y, a.z + b.z); }
static Vec sub(Vec a, Vec b) { return vec(a.x - b.x, a.y - b.y, a.z - b.z); }
static Vec scale(Vec a, double b) { return vec(a.x * b, a.y * b, a.z * b); }
static double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/* A basis from yaw, pitch and roll: table sines in degrees, or the given
 * cosines and sines. */
static void basis(double cy, double sy, double cp, double sp, double cr, double sr, Vec *r, Vec *u, Vec *f)
{
    *f = vec(sy * cp, sp, -cy * cp);
    const Vec a = vec(cy, 0, sy), b = vec(-sy * sp, cp, cy * sp);
    *r = add(scale(a, cr), scale(b, sr));
    *u = add(scale(b, cr), scale(a, -sr));
}

static void table_basis(double yaw, double pitch, double roll, Vec *r, Vec *u, Vec *f)
{
    basis(argand_table_cos(yaw), argand_table_sin(yaw), argand_table_cos(pitch), argand_table_sin(pitch), argand_table_cos(roll), argand_table_sin(roll), r, u, f);
}

static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }
static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }

static uint32_t mix(uint32_t a, uint32_t b, double amount)
{
    const ArgandMixRules rules = {.rounding = ARGAND_MIX_ROUND_WEIGHTED, .flatten = ARGAND_FLATTEN_STOCK, .scale = 0};
    return packed(argand_rgba_mix(rgb(a), rgb(b), amount, &rules));
}

/* Each byte a*(1-t)+b*t rounded half up, t clamped to [0,1]. */
static uint32_t splat_mix(uint32_t a, uint32_t b, double t)
{
    t = clamp(t, 0, 1);
    uint32_t out = 0;
    for (int k = 0; k < 24; k += 8) {
        const double av = (a >> k) & 255, bv = (b >> k) & 255;
        out |= (uint32_t)floor_of(av * (1 - t) + bv * t + .5) << k;
    }
    return out;
}

/* The code point of a glyph, 32 for none. A cluster of several, such as a
 * letter and its accent, is no one code point: it reads as ink that is none
 * of the marks the programs look for. */
enum { CLUSTER = 0x110000 };
static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count != (b[0] >= 0xf0 ? 4u : b[0] >= 0xe0 ? 3u : b[0] >= 0xc0 ? 2u : 1u)) return CLUSTER;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

/* ---- the formulas ---- */

static Vec native_point(const ArgandWindowTransition *w, double u, double v, double visibility, double *opacity)
{
    const ArgandWindowTransitionOptions *o = &w->o;
    const double p = clamp(visibility, 0, 1), q = 1 - p, W = o->width, H = o->height;
    double x = (u - .5) * W, y = (.5 - v) * H, z = 0, alpha = 1;
    const int a = w->identity->algorithm;
    if (p <= 0) { *opacity = 0; return vec(x, y, z); }
    if (p >= 1) { *opacity = 1; return vec(x, y, z); }
    if (w->identity->kind) {
        const double dx = (u - .5) * W, dy = (v - .5) * H;
        switch (a) {
        case 0: alpha = p; break;
        case 1: { const double s = p + argand_table_sin(p * 180) * o->overshoot;
            x = dx * s; y = -H * .5 + (1 - v) * H * s; alpha = minimum(1, p * 3); break; }
        case 2: { const double s = argand_series_pow(p, .5 + v * 1.4);
            x = dx * s + argand_table_sin(v * 180) * q * o->bend; y = -H * .5 + (1 - v) * H * p; alpha = minimum(1, p * 3); break; }
        case 3: case 4: y = (a == 3 ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p); alpha = minimum(1, p * 4); break;
        case 5: case 6: x = dx + (a == 5 ? -1 : 1) * W * q; if (x < -W * .5 || x > W * .5) alpha = 0; break;
        case 7: case 8: y = -dy + (a == 7 ? 1 : -1) * H * q; if (y < -H * .5 || y > H * .5) alpha = 0; break;
        case 9: x *= p; y *= p; alpha = minimum(1, p * 2); break;
        case 10: case 11: case 12: case 13: {
            const double ax = (a == 10 || a == 12) ? -W * .5 : W * .5, ay = (a == 10 || a == 11) ? H * .5 : -H * .5;
            x = ax + (x - ax) * p; y = ay + (y - ay) * p; alpha = minimum(1, p * 2); break; }
        case 14: if (argand_newton_sqrt((2 * u - 1) * (2 * u - 1) + (2 * v - 1) * (2 * v - 1)) > argand_newton_sqrt(2) * p) alpha = 0; break;
        case 15: { const uint32_t block = (uint32_t)(u * W / 3) + (uint32_t)(v * H / 2) * 101;
            const double r = random_at(w->seed, block, 22);
            x = dx + (2 * u - 1) * q * q * o->scatter + (r - .5) * q * 6;
            y = -dy - (2 * v - 1) * q * q * o->scatter * .5 - q * q * 8; alpha = p; break; }
        case 16: x *= p; y -= argand_table_sin(u * W * .5 * 180 / PI) * q * 3; alpha = p; break;
        case 21: x *= argand_table_cos(q * 90); y -= absolute(2 * u - 1) * argand_table_sin(q * 180) * H * .35 * (u < .5 ? -1 : 1); alpha = p; break;
        case 22: case 25: { const double angle = q * (a == 22 ? 540 : 180), s = p * p;
            x = (dx * argand_table_cos(angle) - dy * 2 * argand_table_sin(angle)) * s;
            y = -(dx * argand_table_sin(angle) + dy * 2 * argand_table_cos(angle)) * s * .5; alpha = p; break; }
        case 23: { const double t = clamp(p * 1.6 - v * .6, 0, 1);
            x = dx * t; y = -dy * t - argand_table_sin((v * H * .55 + q * 4) * 180 / PI) * q * 3; alpha = t; break; }
        case 24: { const double petal = .78 + .22 * argand_table_cos(bisected_angle(2 * u - 1, 2 * v - 1, 24) * 6), s = clamp(p / petal, 0, 1);
            x *= s; y *= s; alpha = s; break; }
        default: x *= p; y *= p; alpha = p; break;
        }
    } else {
        switch (a) {
        case 0: alpha = p; break;
        case 1: { const double s = p + o->overshoot * argand_table_sin(p * 540) * argand_table_sin(p * 180);
            x *= s; y *= s; alpha = minimum(1, p * 4); break; }
        case 2: x = x * (p + q * (1 - v) * (1 - v) * (1 - v) * .18) + (o->anchor_x - .5) * W * q * (.2 + .8 * v);
            y = y * p + (.5 - o->anchor_y) * H * q; z = argand_table_sin(v * 180) * q * W * .3; alpha = minimum(1, p * 5); break;
        case 3: case 4: y = a == 3 ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p; z = argand_table_sin(v * 360) * q * 2; alpha = minimum(1, p * 8); break;
        case 5: case 6: x = a == 5 ? -W * .5 + u * W * p : W * .5 - (1 - u) * W * p; alpha = minimum(1, p * 6); break;
        case 7: case 8: y = a == 7 ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p; alpha = minimum(1, p * 6); break;
        case 9: x *= p; y *= p; break;
        case 10: case 11: case 12: case 13:
            x = (a == 10 || a == 12) ? -W * .5 + u * W * p : W * .5 - (1 - u) * W * p;
            y = (a == 10 || a == 11) ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p; break;
        case 14: alpha = p; break;
        case 15: { const int fu = (int)(u * 6), fv = (int)(v * 4);
            const double angle = (fu * 71 + fv * 113 + w->seed) % 360;
            x += argand_table_cos(angle) * q * o->scatter; y += argand_table_sin(angle) * q * o->scatter * .7;
            z = q * ((fu + fv) % 3 - 1) * 12; alpha = p * p; break; }
        case 16: y *= p; z = argand_table_sin(v * 180 * o->folds) * q * W * .13; alpha = minimum(1, p * 5); break;
        case 17: { const double angle = q * 360, ox = x;
            x = (x * argand_table_cos(angle) - y * argand_table_sin(angle)) * p; y = (ox * argand_table_sin(angle) + y * argand_table_cos(angle)) * p;
            z = q * 30; alpha = minimum(1, p * 3); break; }
        case 18: { const double angle = q * 180, ox = x;
            x = (x * argand_table_cos(angle) - y * argand_table_sin(angle)) * p;
            y = (ox * argand_table_sin(angle) + y * argand_table_cos(angle)) * p + argand_table_sin(q * 180) * H;
            z = argand_table_sin(q * 180) * W; alpha = argand_newton_sqrt(p); break; }
        case 19: { const double stripe = floor_of(v * o->folds), mid = (stripe + .5) / o->folds;
            y = (.5 - mid) * H + (mid - v) * H * p; z = argand_table_sin(q * 90) * (v - mid) * H * 2; alpha = p; break; }
        case 20: { const double angle = q * (u - .5) * 720;
            x *= p; y = y * p + argand_table_sin(angle) * H * q * .5; z = argand_table_cos(angle) * q * W * .3; alpha = minimum(1, p * 4); break; }
        default: x *= p; y *= p; alpha = p; break;
        }
    }
    *opacity = clamp(alpha, 0, 1);
    return vec(x, y, z);
}

static Vec source_point(const ArgandWindowTransition *w, double u, double v, double visibility, double *opacity)
{
    const ArgandWindowTransitionOptions *o = &w->o;
    const double p = clamp(visibility, 0, 1), q = 1 - p, W = o->width, H = o->height;
    double x = (u - .5) * W, y = (.5 - v) * H, z = 0, alpha = 1;
    const int a = w->identity->algorithm;
    if (!w->identity->kind) {
        switch (a) {
        case 0: alpha = p; break;
        case 1: { const double s = p + o->overshoot * sin_precise(p * PI * 3) * sin_precise(p * PI);
            x *= s; y *= s; alpha = minimum(1, p * 4); break; }
        case 2: x = x * (p + q * (1 - v) * (1 - v) * (1 - v) * .18) + (o->anchor_x - .5) * W * q * (.2 + .8 * v);
            y = y * p + (.5 - o->anchor_y) * H * q; z = sin_precise(v * PI) * q * W * .3; alpha = minimum(1, p * 5); break;
        case 3: case 4: y = a == 3 ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p;
            z = sin_precise(v * PI * 2) * q * 2; alpha = minimum(1, p * 8); break;
        case 5: case 6: x = a == 5 ? -W * .5 + u * W * p : W * .5 - (1 - u) * W * p; alpha = minimum(1, p * 6); break;
        case 7: case 8: y = a == 7 ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p; alpha = minimum(1, p * 6); break;
        case 9: x *= p; y *= p; break;
        case 10: case 11: case 12: case 13:
            x = (a == 10 || a == 12) ? -W * .5 + u * W * p : W * .5 - (1 - u) * W * p;
            y = (a == 10 || a == 11) ? H * .5 - v * H * p : -H * .5 + (1 - v) * H * p; break;
        case 14: alpha = p; break;
        case 15: { const int fu = (int)(u * 6), fv = (int)(v * 4);
            double angle = (double)fu * 71 + (double)fv * 113 + w->seed;
            angle -= 360 * floor_of(angle / 360);
            angle = angle * PI / 180;
            x += argand_series_cos(angle) * q * o->scatter; y += sin_precise(angle) * q * o->scatter * .7;
            z = q * ((fu + fv) % 3 - 1) * 12; alpha = p * p; break; }
        case 16: y *= p; z = sin_precise(v * PI * o->folds) * q * W * .13; alpha = minimum(1, p * 5); break;
        case 17: { const double angle = q * PI * 2, ox = x;
            x = (x * argand_series_cos(angle) - y * sin_precise(angle)) * p;
            y = (ox * sin_precise(angle) + y * argand_series_cos(angle)) * p; z = q * 30; alpha = minimum(1, p * 3); break; }
        case 18: { const double angle = q * PI, ox = x;
            x = (x * argand_series_cos(angle) - y * sin_precise(angle)) * p;
            y = (ox * sin_precise(angle) + y * argand_series_cos(angle)) * p + sin_precise(q * PI) * H;
            z = sin_precise(q * PI) * W; alpha = argand_newton_sqrt(p); break; }
        case 19: { const double stripe = floor_of(v * o->folds), mid = (stripe + .5) / o->folds;
            y = (.5 - mid) * H + (mid - v) * H * p; z = sin_precise(q * PI / 2) * (v - mid) * H * 2; alpha = p; break; }
        case 20: { const double angle = q * (u - .5) * PI * 4;
            x *= p; y = y * p + sin_precise(angle) * H * q * .5; z = argand_series_cos(angle) * q * W * .3;
            alpha = minimum(1, p * 4); break; }
        default: x *= p; y *= p; alpha = p; break;
        }
    } else {
        if (p <= 0) { *opacity = 0; return vec(x, y, z); }
        const double U = u * (W - 1), V = v * (H - 1), cx = (W - 1) * .5, cy = (H - 1) * .5;
        const double nx = (U - cx) / maximum(1, cx), ny = (V - cy) / maximum(1, cy);
        x = U; y = V;
        switch (a) {
        case 0: alpha = p; break;
        case 9: case 10: case 11: case 12: case 13: {
            const double ax = a == 10 || a == 12 ? 0 : a == 9 || a == 11 || a == 13 ? W - 1 : cx;
            const double ay = a == 9 || a == 10 || a == 11 ? 0 : a == 12 || a == 13 ? H - 1 : cy;
            x = ax + (U - ax) * p; y = ay + (V - ay) * p; alpha = minimum(1, p * 2); break; }
        case 14: if (argand_newton_sqrt(nx * nx + ny * ny) > 1.4142135623730950488 * p) { *opacity = 0; return vec((u - .5) * W, (.5 - v) * H, 0); } break;
        case 3: case 4: { const double edge = a == 3 ? 0 : H - 1; y = edge + (V - edge) * p;
            if (V > 1 && p < .08) { *opacity = 0; return vec((u - .5) * W, (.5 - v) * H, 0); }
            alpha = minimum(1, p * 4); break; }
        case 5: case 6: case 7: case 8:
            if (a == 5) x = U - W * q;
            if (a == 6) x = U + W * q;
            if (a == 7) y = V - H * q;
            if (a == 8) y = V + H * q;
            if (x < 0 || x >= W || y < 0 || y >= H) { *opacity = 0; return vec((u - .5) * W, (.5 - v) * H, 0); }
            break;
        case 1: { const double s = p + argand_table_sin(p * 180) * o->overshoot;
            x = cx + (U - cx) * s; y = H - 1 + (V - H + 1) * s; alpha = minimum(1, p * 3); break; }
        case 2: { const double row = V / H, s = argand_series_pow(p, .5 + row * 1.4);
            x = cx + (U - cx) * s + argand_table_sin(row * 180) * q * o->bend; y = H - 1 + (V - H + 1) * p; alpha = minimum(1, p * 3); break; }
        case 15: { double block = floor_of(U / 3) + floor_of(V / 2) * 101;
            block -= 4294967296.0 * floor_of(block / 4294967296.0);
            const uint32_t index = (uint32_t)block;
            const double r = argand_hash32(w->seed ^ ((index + 1u) * 2654435769u)) / 4294967296.0;
            x = U + nx * q * q * o->scatter + (r - .5) * q * 6; y = V + ny * q * q * o->scatter * .5 + q * q * 8; alpha = p; break; }
        case 16: x = cx + (U - cx) * p; y = V + argand_table_sin(U * .5 * 180 / PI) * q * 3; alpha = p; break;
        case 21: { const double fold = nx < 0 ? -1 : 1;
            x = cx + (U - cx) * argand_table_cos(q * 90); y = V + absolute(nx) * argand_table_sin(q * 180) * H * .35 * fold; alpha = p; break; }
        case 22: case 25: { const double angle = q * (a == 22 ? 540 : 180), s = p * p, dx = U - cx, dy = (V - cy) * 2;
            x = cx + (dx * argand_table_cos(angle) - dy * argand_table_sin(angle)) * s;
            y = cy + (dx * argand_table_sin(angle) + dy * argand_table_cos(angle)) * s * .5; alpha = p; break; }
        case 23: { const double t = clamp(p * 1.6 - V / H * .6, 0, 1);
            x = cx + (U - cx) * t; y = cy + (V - cy) * t + argand_table_sin((V * .55 + q * 4) * 180 / PI) * q * 3; alpha = t; break; }
        case 24: { const double petal = .78 + .22 * argand_table_cos((nx == 0 && ny == 0 ? 0 : bisected_angle(nx, ny, 36)) * 6),
                   s = clamp(p / petal, 0, 1);
            x = cx + (U - cx) * s; y = cy + (V - cy) * s; alpha = s; break; }
        default: break;
        }
        x = (x - cx) * W / maximum(1, W - 1);
        y = (cy - y) * H / maximum(1, H - 1);
    }
    *opacity = alpha;
    return vec(x, y, z);
}

/* The per-texel formula: texel coordinates of a W x H texture. */
static bool texel_point(const ArgandWindowTransition *w, double u, double v, double Wd, double Hd, double p, double *x, double *y,
                        double *alpha)
{
    const ArgandWindowTransitionOptions *o = &w->o;
    p = clamp(p, 0, 1);
    if (p <= 0) return false;
    const double q = 1 - p, cx = (Wd - 1) / 2, cy = (Hd - 1) / 2, nx = (u - cx) / maximum(1, cx), ny = (v - cy) / maximum(1, cy);
    *x = u; *y = v; *alpha = 1;
    const int a = w->identity->algorithm;
    switch (a) {
    case 0: *alpha = p; break;
    case 9: case 10: case 11: case 12: case 13: {
        const double ax = a == 10 || a == 12 ? 0 : a == 9 || a == 11 || a == 13 ? Wd - 1 : cx;
        const double ay = a == 9 || a == 10 || a == 11 ? 0 : a == 12 || a == 13 ? Hd - 1 : cy;
        *x = ax + (u - ax) * p; *y = ay + (v - ay) * p; *alpha = minimum(1, p * 2); break; }
    case 14: if (argand_newton_sqrt(nx * nx + ny * ny) > 1.4142135623730951 * p) return false; break;
    case 3: case 4: { const double e = a == 3 ? 0 : Hd - 1; *y = e + (v - e) * p; if (v > 1 && p < .08) return false;
        *alpha = minimum(1, p * 4); break; }
    case 5: case 6: case 7: case 8:
        if (a == 5) *x = u - Wd * q;
        if (a == 6) *x = u + Wd * q;
        if (a == 7) *y = v - Hd * q;
        if (a == 8) *y = v + Hd * q;
        if (*x < 0 || *x >= Wd || *y < 0 || *y >= Hd) return false;
        break;
    case 1: { const double s = p + argand_sin(p * PI) * o->overshoot; *x = cx + (u - cx) * s; *y = Hd - 1 + (v - Hd + 1) * s;
        *alpha = minimum(1, p * 3); break; }
    case 2: { const double row = v / Hd, s = argand_series_pow(p, .5 + row * 1.4);
        *x = cx + (u - cx) * s + argand_sin(row * PI) * q * o->bend; *y = Hd - 1 + (v - Hd + 1) * p; *alpha = minimum(1, p * 3); break; }
    case 15: { const uint32_t index = (uint32_t)(floor_of(u / 3) + floor_of(v / 2) * 101);
        const double r = argand_hash32(w->seed ^ ((index + 1u) * 2654435769u)) / 4294967296.0;
        *x = u + nx * q * q * o->scatter + (r - .5) * q * 6; *y = v + ny * q * q * o->scatter * .5 + q * q * 8; *alpha = p; break; }
    case 16: *x = cx + (u - cx) * p; *y = v + argand_sin(u * .5) * q * 3; *alpha = p; break;
    case 21: *x = cx + (u - cx) * argand_cos(q * PI / 2); *y = v + absolute(nx) * argand_sin(q * PI) * Hd * .35 * (nx < 0 ? -1 : 1);
        *alpha = p; break;
    case 22: case 25: { const double angle = q * PI * (a == 22 ? 3 : 1), s = p * p, dx = u - cx, dy = (v - cy) * 2;
        *x = cx + (dx * argand_cos(angle) - dy * argand_sin(angle)) * s; *y = cy + (dx * argand_sin(angle) + dy * argand_cos(angle)) * s * .5;
        *alpha = p; break; }
    case 23: { const double t = clamp(p * 1.6 - v / Hd * .6, 0, 1);
        *x = cx + (u - cx) * t; *y = cy + (v - cy) * t + argand_sin(v * .55 + q * 4) * q * 3; *alpha = t; break; }
    case 24: { const double angle = argand_atan2(ny, nx), petal = .78 + .22 * argand_cos(angle * 6), z = clamp(p / petal, 0, 1);
        *x = cx + (u - cx) * z; *y = cy + (v - cy) * z; *alpha = z; break; }
    default: break;
    }
    return true;
}

/* ---- outlines ---- */

static bool mesh_contains(int shape, double u, double v)
{
    if (shape < 0 || shape > 9 || u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0) return false;
    const double x = absolute(u - 0.5) * 2.0, y = absolute(v - 0.5) * 2.0;
    switch (shape) {
    case 0: return true;
    case 1: { const double ax = x > 0.78 ? (x - 0.78) / 0.22 : 0.0, ay = y > 0.65 ? (y - 0.65) / 0.35 : 0.0;
        return ax * ax + ay * ay <= 1.0; }
    case 2: return x * x + y * y <= 1.0;
    case 3: return x <= 1.0 - y * 0.32;
    case 4: return x + y <= 1.0;
    case 5: { if (x < 0.5) return true; const double dx = (x - 0.5) * 2.0; return dx * dx + y * y <= 1.0; }
    case 6: return !((u < 0.075 || u > 0.925) && absolute(v - 0.5) < 0.14);
    case 7: return x * x * x * x + y * y * y * y <= 1.0;
    case 8: { const double dx = u - 0.5, dy = v - 0.5, radius = texture_sqrt(dx * dx + dy * dy);
        if (radius == 0.0) return true;
        const double c = dx / radius, c2 = c * c, c6 = 32.0 * c2 * c2 * c2 - 48.0 * c2 * c2 + 18.0 * c2 - 1.0;
        return x * x + y * y <= 0.78 + 0.22 * c6; }
    case 9: return v > 0.04 + 0.04 * texture_sin(u * 13.0) && v < 0.94 + 0.035 * texture_cos(u * 15.0);
    default: return false;
    }
}

static bool texel_outline(int shape, const ArgandPoint *points, size_t count, double u, double v)
{
    if (u < 0 || u > 1 || v < 0 || v > 1) return false;
    const double x = absolute(u - .5) * 2, y = absolute(v - .5) * 2;
    switch (shape) {
    case 7: return x * x * x * x + y * y * y * y <= 1;
    case 8: return x * x + y * y <= .78 + .22 * argand_table_cos(bisected_angle(u - .5, v - .5, 24) * 6);
    case 9: return v > .04 + .04 * argand_table_sin(u * 13 * 180 / PI) && v < .94 + .035 * argand_table_cos(u * 15 * 180 / PI);
    case 11: {
        bool inside = false;
        for (size_t i = 0, j = count - 1; i < count; j = i++) {
            const double ax = points[i].x, ay = points[i].y, bx = points[j].x, by = points[j].y;
            if ((ay > v) != (by > v) && u < (bx - ax) * (v - ay) / (by - ay) + ax) inside = !inside;
        }
        return inside;
    }
    default: return true;
    }
}

static bool texel_contains(int shape, const ArgandPoint *points, size_t count, double u, double v)
{
    const double x = (u - .5) * 2, y = (v - .5) * 2;
    if (u < 0 || u > 1 || v < 0 || v > 1) return false;
    switch (shape) {
    case 0: return true;
    case 1: { const double a = maximum(absolute(x) - .82, 0), b = maximum(absolute(y) - .72, 0); return a * a + b * b <= .0784; }
    case 2: return x * x + y * y <= 1;
    case 3: return absolute(x) <= 1 - maximum(0, absolute(y) - .45) * .45;
    case 4: return absolute(x) + absolute(y) <= 1;
    case 5: { const double a = maximum(absolute(x) - .62, 0) / .38; return a * a + y * y <= 1; }
    case 10: return x * x / (.9 * .9) + y * y / (.7 * .7) <= 1 || (x + .48) * (x + .48) + (y + .28) * (y + .28) < .3 ||
                    (x - .34) * (x - .34) + (y + .3) * (y + .3) < .38;
    case 6: return argand_newton_sqrt(u * u + (v - .5) * (v - .5)) > .105 && argand_newton_sqrt((1 - u) * (1 - u) + (v - .5) * (v - .5)) > .105;
    default: return texel_outline(shape, points, count, u, v);
    }
}

bool argand_window_transition_contains(const ArgandWindowTransition *t, double u, double v)
{
    if (!t) return false;
    return t->o.geometry == ARGAND_WINDOW_GEOMETRY_TEXEL ? texel_contains((int)t->o.shape, t->points, t->o.polygon_count, u, v)
                                                     : mesh_contains((int)t->o.shape, u, v);
}

/* ---- names and options ---- */

size_t argand_window_transition_count(void) { return COUNT; }

ArgandResult argand_window_transition_info(size_t index, ArgandWindowTransitionInfo *out)
{
    if (!out || index >= COUNT) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandWindowTransitionInfo){identities[index].name, identities[index].description, (ArgandWindowTransitionKind)identities[index].kind};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_transition_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < COUNT; i++)
        if (!strcmp(identities[i].name, name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static bool within(double v, double lo, double hi) { return isfinite(v) && v >= lo && v <= hi; }

/* The options with stock values filled in, checked; the polygon still points at the caller's points. */
static ArgandResult resolve(const ArgandWindowTransitionOptions *given, ArgandWindowTransitionOptions *o)
{
    static const ArgandWindowTransitionOptions stock = {0};
    *o = given ? *given : stock;
    const uint32_t set = o->set;
    if (set & ~0xffu) return ARGAND_RESULT_INVALID_ARGUMENT;
    if ((unsigned)o->geometry > ARGAND_WINDOW_GEOMETRY_TEXEL || (unsigned)o->shape > ARGAND_SHAPE_POLYGON) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->geometry != ARGAND_WINDOW_GEOMETRY_TEXEL && o->shape > ARGAND_SHAPE_WAVE) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!within(o->width, 0, 2147483647.0) || !within(o->height, 0, 2147483647.0)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (!o->width) o->width = 30;
    if (!o->height) o->height = 14;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_OVERSHOOT)) o->overshoot = .18;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_BEND)) o->bend = 9;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_SCATTER)) o->scatter = 32;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_ANCHOR_X)) o->anchor_x = .5;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_ANCHOR_Y)) o->anchor_y = 1.15;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_ALPHA)) o->alpha = .8;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_FADE)) o->fade = 1;
    if (!(set & ARGAND_WINDOW_TRANSITION_SET_BODY)) o->body = 1;
    if (!o->folds) o->folds = 6;
    if (!within(o->overshoot, 0, 3) || !within(o->bend, -100, 100) || !within(o->scatter, 0, 500) ||
        !within(o->anchor_x, -10, 10) || !within(o->anchor_y, -10, 10) || o->folds > 64 || !within(o->alpha, 0, 1) ||
        !within(o->fade, 0, 1) || !within(o->body, 0, 1) || !within(o->settle, 0, 1) || o->header_rows > 4096)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const double big = 1e9;
    if (!within(o->position.x, -big, big) || !within(o->position.y, -big, big) || !within(o->position.z, -big, big) ||
        !within(o->yaw, -big, big) || !within(o->pitch, -big, big) || !within(o->roll, -big, big) ||
        !within(o->anchor.x, -big, big) || !within(o->anchor.y, -big, big))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandWindowCamera *c = &o->camera;
    if ((unsigned)c->projection > ARGAND_WINDOW_PROJECTION_HORIZONTAL) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (c->fov_degrees == 0) {
        const ArgandWindowProjection projection = c->projection;
        const bool exact = c->exact;
        const ArgandCellSize screen = c->screen;
        *c = (ArgandWindowCamera){.position = {0, 0, 40}, .fov_degrees = 60, .near_plane = .1, .far_plane = 1000,
                                  .projection = projection, .exact = exact, .screen = screen};
    }
    if (!c->near_plane) c->near_plane = .1;
    if (!c->far_plane) c->far_plane = 1000;
    if (!within(c->fov_degrees, 1e-6, 179) || !within(c->near_plane, 1e-9, big) || !within(c->far_plane, c->near_plane, 1e300) ||
        !within(c->position.x, -big, big) || !within(c->position.y, -big, big) || !within(c->position.z, -big, big) ||
        !within(c->yaw, -big, big) || !within(c->pitch, -big, big) || !within(c->roll, -big, big))
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (o->shape == ARGAND_SHAPE_POLYGON) {
        if (!o->polygon || o->polygon_count < 3) return ARGAND_RESULT_INVALID_ARGUMENT;
        const size_t most = o->max_polygon_points ? o->max_polygon_points : ARGAND_WINDOW_POLYGON_MAX;
        if (o->polygon_count > most || o->polygon_count > (SIZE_MAX - sizeof(ArgandWindowTransition)) / sizeof(ArgandPoint))
            return ARGAND_RESULT_OUT_OF_RANGE;
        for (size_t i = 0; i < o->polygon_count; i++)
            if (!within(o->polygon[i].x, -big, big) || !within(o->polygon[i].y, -big, big)) return ARGAND_RESULT_OUT_OF_RANGE;
    } else {
        o->polygon_count = 0;
        o->polygon = NULL;
    }
    return ARGAND_RESULT_OK;
}

/* A transition and its polygon are one block: the points follow the record. */
static size_t block_bytes(const ArgandWindowTransitionOptions *resolved)
{
    return sizeof(ArgandWindowTransition) + resolved->polygon_count * sizeof(ArgandPoint);
}

static void lay_out(ArgandWindowTransition *t, size_t index, uint32_t seed, const ArgandWindowTransitionOptions *resolved)
{
    memset(t, 0, sizeof *t);
    t->o = *resolved;
    t->points = (ArgandPoint *)(t + 1);
    for (size_t i = 0; i < resolved->polygon_count; i++) t->points[i] = resolved->polygon[i];
    t->o.polygon = t->points;
    t->identity = &identities[index];
    t->seed = seed;
}

size_t argand_window_transition_size_(const ArgandWindowTransitionOptions *options)
{
    ArgandWindowTransitionOptions o;
    return resolve(options, &o) ? sizeof(ArgandWindowTransition) : block_bytes(&o);
}

ArgandResult argand_window_transition_init_(void *memory, const char *name, uint32_t seed, const ArgandWindowTransitionOptions *options)
{
    size_t index;
    ArgandWindowTransitionOptions o;
    if (!memory) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = argand_window_transition_find(name, &index);
    if (!r) r = resolve(options, &o);
    if (r) return r;
    lay_out(memory, index, seed, &o);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_transition_create(const ArgandAllocator *allocator, const char *name, uint32_t seed,
                                             const ArgandWindowTransitionOptions *options, ArgandWindowTransition **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    size_t index;
    ArgandWindowTransitionOptions o;
    ArgandResult r = argand_window_transition_find(name, &index);
    if (!r) r = resolve(options, &o);
    if (r) return r;
    const size_t bytes = block_bytes(&o);
    ArgandWindowTransition *t = argand_allocate(&a, bytes, 8);
    if (!t) return ARGAND_RESULT_ALLOCATION_FAILED;
    lay_out(t, index, seed, &o);
    t->allocator = a;
    t->bytes = bytes;
    *out = t;
    return ARGAND_RESULT_OK;
}

void argand_window_transition_destroy(ArgandWindowTransition *transition)
{
    if (!transition || !transition->bytes) return;
    const ArgandAllocator a = transition->allocator;
    argand_release(&a, transition, transition->bytes, 8);
}

/* ---- the camera and the pose ---- */

static void prepare_camera(ArgandWindowTransition *t, ArgandCellRect viewport)
{
    const ArgandWindowCamera *c = &t->o.camera;
    t->screen = c->screen.columns && c->screen.rows ? c->screen : viewport.size;
    t->eye = vec(c->position.x, c->position.y, c->position.z);
    t->near_plane = c->near_plane;
    t->far_plane = c->far_plane;
    const double rad = PI / 180;
    if (c->projection == ARGAND_WINDOW_PROJECTION_VERTICAL) {
        table_basis(c->yaw, c->pitch, c->roll, &t->right, &t->up, &t->forward);
        t->cx = t->screen.columns;
        t->cy = t->screen.rows * 2;
        t->focal = t->screen.rows * 2 * argand_table_cos(c->fov_degrees * .5) / argand_table_sin(c->fov_degrees * .5);
        table_basis(t->o.yaw, t->o.pitch, t->o.roll, &t->pose_right, &t->pose_up, &t->pose_forward);
    } else {
        if (c->exact)
            basis(argand_cos(c->yaw * PI / 180), argand_sin(c->yaw * PI / 180), argand_cos(c->pitch * PI / 180), argand_sin(c->pitch * PI / 180),
                  argand_cos(c->roll * PI / 180), argand_sin(c->roll * PI / 180), &t->right, &t->up, &t->forward);
        else
            basis(argand_series_cos(c->yaw * rad), argand_series_sin(c->yaw * rad), argand_series_cos(c->pitch * rad), argand_series_sin(c->pitch * rad),
                  argand_series_cos(c->roll * rad), argand_series_sin(c->roll * rad), &t->right, &t->up, &t->forward);
        const double radians = c->fov_degrees * PI / 180 / 2;
        t->focal = t->screen.columns / (2 * (c->exact ? argand_tan(radians) : series_tan(radians)));
    }
    if (t->o.geometry == ARGAND_WINDOW_GEOMETRY_TEXEL) {
        const double yaw = t->o.yaw * rad, pitch = t->o.pitch * rad, roll = t->o.roll * rad;
        t->ycos = argand_cos(yaw); t->ysin = argand_sin(yaw); t->pcos = argand_cos(pitch); t->psin = argand_sin(pitch);
        t->rcos = argand_cos(roll); t->rsin = argand_sin(roll);
    } else if (c->projection == ARGAND_WINDOW_PROJECTION_HORIZONTAL) {
        t->ycos = argand_series_cos(t->o.yaw * rad); t->ysin = argand_series_sin(t->o.yaw * rad);
        t->pcos = argand_series_cos(t->o.pitch * rad); t->psin = argand_series_sin(t->o.pitch * rad);
        t->rcos = argand_series_cos(t->o.roll * rad); t->rsin = argand_series_sin(t->o.roll * rad);
    }
}

static bool project(const ArgandWindowTransition *t, Vec world, double *x, double *y, double *z)
{
    const Vec d = sub(world, t->eye);
    *z = dot(d, t->forward);
    if (*z < t->near_plane || *z > t->far_plane) return false;
    if (t->o.camera.projection == ARGAND_WINDOW_PROJECTION_VERTICAL) {
        const double f = t->focal / *z;
        *x = (t->cx + dot(d, t->right) * f) / 2;
        *y = (t->cy - dot(d, t->up) * f) / 4;
    } else {
        *x = t->screen.columns / 2.0 + dot(d, t->right) * t->focal / *z;
        *y = t->screen.rows / 2.0 - dot(d, t->up) * t->focal / (*z * 2);
    }
    return true;
}

/* ---- the mesh program ---- */

ArgandResult argand_window_transition_point(const ArgandWindowTransition *t, ArgandPoint at, double visibility, ArgandCellSize texture,
                                            ArgandVec3 *local, double *opacity, bool *visible)
{
    if (!t || !local || !opacity || !visible || !isfinite(at.x) || !isfinite(at.y) || !within(visibility, 0, 1))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (t->o.geometry == ARGAND_WINDOW_GEOMETRY_TEXEL) {
        double x = 0, y = 0;
        *opacity = 0;
        *visible = texel_point(t, at.x, at.y, texture.columns, texture.rows, visibility, &x, &y, opacity);
        *local = (ArgandVec3){x, y, 0};
        return ARGAND_RESULT_OK;
    }
    const Vec p = t->o.geometry == ARGAND_WINDOW_GEOMETRY_SOURCE ? source_point(t, at.x, at.y, visibility, opacity)
                                                             : native_point(t, at.x, at.y, visibility, opacity);
    *local = (ArgandVec3){p.x, p.y, p.z};
    *visible = true;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_transition_place(void *context, ArgandPoint uv, ArgandMeshVertex *out, bool *visible)
{
    const ArgandWindowTransition *t = context;
    if (t->visibility < .001) { *visible = false; return ARGAND_RESULT_OK; }
    double opacity;
    const Vec local = t->o.geometry == ARGAND_WINDOW_GEOMETRY_SOURCE ? source_point(t, uv.x, uv.y, t->visibility, &opacity)
                                                                 : native_point(t, uv.x, uv.y, t->visibility, &opacity);
    const Vec position = vec(t->o.position.x, t->o.position.y, t->o.position.z);
    Vec world;
    if (t->o.camera.projection == ARGAND_WINDOW_PROJECTION_VERTICAL) {
        world = add(position, add(scale(t->pose_right, local.x), add(scale(t->pose_up, local.y), scale(t->pose_forward, -local.z))));
    } else {
        const double a = local.x * t->ycos + local.z * t->ysin, b = -local.x * t->ysin + local.z * t->ycos;
        const double c = local.y * t->pcos - b * t->psin;
        world = add(position, vec(a * t->rcos - c * t->rsin, a * t->rsin + c * t->rcos, -(local.y * t->psin + b * t->pcos)));
    }
    double x, y, z;
    if (!project(t, world, &x, &y, &z)) { *visible = false; return ARGAND_RESULT_OK; }
    *out = (ArgandMeshVertex){.position = {x, y}, .depth = z, .opacity = opacity * t->o.alpha};
    return ARGAND_RESULT_OK;
}

static uint32_t flattened(const ArgandShadeCell *cell)
{
    const uint32_t g = decode(cell->glyph);
    if (g == 0x2580 || g == 0x2584 || g == 0x258c || g == 0x2590)
        return mix(packed(cell->style.foreground), packed(cell->style.background), .5);
    return packed(cell->style.background);
}

static const ArgandByteView blank = {" ", 1}, rim_dot = {"\xe2\x88\x99", 3};

/* The shape, and circular-iris's circle. */
static bool window_holds(const ArgandWindowTransition *t, double u, double v)
{
    if (!mesh_contains((int)t->o.shape, u, v)) return false;
    if (t->identity->kind != ARGAND_WINDOW_TRANSITION_THEATRE || t->identity->algorithm != 14) return true;
    const double dx = (u - .5) * 2, dy = (v - .5) * 2;
    return !(texture_sqrt(dx * dx + dy * dy) > t->visibility * 1.4142135623730950488);
}

/* Whether a texel lies on the rim of a shape that draws one. */
static bool on_rim(const ArgandWindowTransition *t, double u, double v, double tw, double th)
{
    const int shape = (int)t->o.shape;
    return shape != 0 && shape != 1 &&
           (!mesh_contains(shape, u - 1.0 / tw, v) || !mesh_contains(shape, u + 1.0 / tw, v) ||
            !mesh_contains(shape, u, v - 1.0 / th) || !mesh_contains(shape, u, v + 1.0 / th));
}

double argand_window_transition_opacity_(const ArgandWindowTransition *t, const ArgandMeshFragment *f)
{
    const double p = t->visibility, q = 1 - p, u = f->uv.x, v = f->uv.y;
    const int a = t->identity->algorithm;
    if (!(t->o.settle > 0) || t->identity->kind != ARGAND_WINDOW_TRANSITION_BLOOM || !((a >= 5 && a <= 8) || a == 14)) return f->opacity;
    /* A pocket's cells beyond the edge it slides in at are out of the window's frame: they stay as thin as they are. Drawn
     * from the source they stand at their own place in it, and fill there. */
    if (t->o.geometry != ARGAND_WINDOW_GEOMETRY_SOURCE &&
        ((a == 5 && u < q) || (a == 6 && u > p) || (a == 7 && v < q) || (a == 8 && v > p))) return f->opacity;
    const double there = clamp((p - (1 - t->o.settle)) / (t->o.settle * .9), 0, 1);
    return f->opacity + (t->o.alpha - f->opacity) * there;
}

ArgandResult argand_window_transition_shade(void *context, const ArgandMeshFragment *f, ArgandShadeCell *out, bool *keep)
{
    const ArgandWindowTransition *t = context;
    const double u = f->uv.x, v = f->uv.y;
    if (!window_holds(t, u, v)) { *keep = false; return ARGAND_RESULT_OK; }
    const double opacity = clamp(argand_window_transition_opacity_(t, f), 0, 1);
    if (opacity < .005) { *keep = false; return ARGAND_RESULT_OK; }
    const uint32_t below = decode(f->destination.glyph), below_ink = packed(f->destination.style.foreground);
    const uint32_t source_ink = packed(f->source.style.foreground);
    const uint32_t background = mix(flattened(&f->destination), packed(f->source.style.background), opacity);
    const double tw = f->region_size.columns, th = f->region_size.rows;
    /* Of a wide glyph each cell asks whether the window holds the other one too, off the rim. */
    const double beside = f->source.glyph.count ? u + 1.0 / tw : u - 1.0 / tw;
    const bool whole = f->source.columns != 2 || (window_holds(t, beside, v) && !on_rim(t, beside, v, tw, th));
    const bool source_blank = !whole || decode(f->source.glyph) == 32;
    ArgandShadeCell shown = {.glyph = source_blank ? blank : f->source.glyph, .columns = source_blank ? 1 : f->source.columns};
    uint32_t ink = mix(background, source_ink, opacity * 1.2 > 1 ? 1 : opacity * 1.2);
    if (whole && f->source.columns == 2 && !f->source.glyph.count) shown = (ArgandShadeCell){0};  /* A wide glyph's second cell. */
    else if (source_blank && opacity < .995 && (below > 32 || f->destination.columns == 2)) {
        shown = f->destination;                              /* Its second cell keeps the glyph beneath. */
        ink = mix(background, below_ink, 1 - opacity);
    }
    if (on_rim(t, u, v, tw, th)) {
        shown = (ArgandShadeCell){.glyph = rim_dot, .columns = 1};
        ink = mix(background, source_ink, opacity * 1.6 > 1 ? 1 : opacity * 1.6);
    }
    *out = (ArgandShadeCell){.glyph = shown.glyph, .columns = shown.columns, .style = {.foreground = rgb(ink), .background = rgb(background)}};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_transition_mesh(ArgandWindowTransition *t, double visibility, const ArgandFrame *texture, ArgandCellRect region,
                                           ArgandCellRect viewport, ArgandPanelMesh *out)
{
    if (!t || !texture || !out || t->o.geometry == ARGAND_WINDOW_GEOMETRY_TEXEL || !within(visibility, 0, 1))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    t->visibility = visibility;
    prepare_camera(t, viewport);
    const bool source = t->o.geometry == ARGAND_WINDOW_GEOMETRY_SOURCE;
    const bool explosion = source && t->identity->kind == ARGAND_WINDOW_TRANSITION_THEATRE && t->identity->algorithm == 15;
    const uint32_t rows = explosion ? 4 : (t->o.folds * 2 > 12 ? t->o.folds * 2 : 12);
    *out = (ArgandPanelMesh){.source = texture, .region = region, .viewport = viewport,
                             .columns = source ? (explosion ? 6 : 8) : 12, .rows = source ? rows : 8, .seam = explosion ? 1e-6 : 0,
                             .place = argand_window_transition_place, .place_context = t,
                             .shade = argand_window_transition_shade, .shade_context = t, .owner = 1};
    return ARGAND_RESULT_OK;
}

/* ---- the splat program ---- */

static bool texel_map(const ArgandWindowTransition *t, double u, double v, double *x, double *y, double *z, double *alpha)
{
    double xx, yy;
    const double header = t->o.header_rows;
    v = v < header ? v : header + (v - header) * t->o.body;
    if (!texel_point(t, u, v, t->texture_w, t->texture_h, t->visibility, &xx, &yy, alpha)) return false;
    double dx = xx - t->texture_w / 2, dy = -(yy - t->texture_h / 2) * 2, dz = 0, a = dx * t->ycos + dz * t->ysin;
    dz = -dx * t->ysin + dz * t->ycos; dx = a;
    a = dy * t->pcos - dz * t->psin; dz = dy * t->psin + dz * t->pcos; dy = a;
    a = dx * t->rcos - dy * t->rsin; dy = dx * t->rsin + dy * t->rcos; dx = a;
    if (!project(t, add(t->center, vec(dx, dy, -dz)), x, y, z)) return false;
    if (t->anchor) { *x += t->anchor_x * (1 - t->visibility); *y += t->anchor_y * (1 - t->visibility); }
    return true;
}

ArgandResult argand_window_transition_splat_place(void *context, ArgandPoint texel, bool neighbour, ArgandSplatPoint *out, bool *visible)
{
    const ArgandWindowTransition *t = context;
    double x, y, z, alpha;
    *visible = texel_map(t, texel.x, texel.y, &x, &y, &z, &alpha);
    if (*visible && !neighbour) {
        const double row = floor_of(texel.y), column = floor_of(texel.x), header = t->o.header_rows;
        const ArgandCellRect clip = t->o.clip;
        const bool clipped = clip.size.columns && clip.size.rows &&
            (y < clip.origin.y || y >= (double)clip.origin.y + clip.size.rows || x < clip.origin.x ||
             x >= (double)clip.origin.x + clip.size.columns);
        if ((t->o.body < .015 && row >= header) ||
            (row >= header && !texel_contains((int)t->o.shape, t->points, t->o.polygon_count, (column + .5) / t->texture_w,
                                              (row + .5) / t->texture_h)) ||
            clipped)
            *visible = false;
    }
    if (*visible) *out = (ArgandSplatPoint){.position = {x, y}, .depth = z, .opacity = alpha};
    return ARGAND_RESULT_OK;
}

static uint32_t splat_flat(uint32_t glyph, uint32_t fg, uint32_t bg)
{
    return glyph == 0x2580 || glyph == 0x2584 || glyph == 0x258c || glyph == 0x2590 ? splat_mix(fg, bg, .5) : bg;
}

ArgandResult argand_window_transition_splat_shade(void *context, const ArgandSplatFragment *f, ArgandShadeCell *out, bool *keep)
{
    const ArgandWindowTransition *t = context;
    ArgandShadeCell shown = {.glyph = blank, .columns = 1};
    uint32_t fg = packed(f->destination.style.foreground), bg = packed(f->destination.style.background);
    if (f->pass == ARGAND_SPLAT_BACKGROUND) {
        const uint32_t color = packed(f->source.style.background);
        fg = color;
        bg = splat_mix(bg, color, t->o.fade * t->o.alpha * f->opacity);
    } else {
        if (decode(f->source.glyph) == 32) { *keep = false; return ARGAND_RESULT_OK; }
        const uint32_t b = splat_flat(decode(f->destination.glyph), fg, bg);
        shown = f->source;
        fg = splat_mix(b, packed(f->source.style.foreground), t->o.fade * f->opacity);
        bg = b;
    }
    *out = (ArgandShadeCell){.glyph = shown.glyph, .columns = shown.columns, .style = {.foreground = rgb(fg), .background = rgb(bg)}};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_transition_splat(ArgandWindowTransition *t, double visibility, const ArgandFrame *texture, ArgandCellRect region,
                                            ArgandCellRect viewport, ArgandPanelSplat *out)
{
    if (!t || !texture || !out || t->o.geometry != ARGAND_WINDOW_GEOMETRY_TEXEL || !within(visibility, 0, 1) ||
        !region.size.columns || !region.size.rows)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    t->visibility = visibility;
    prepare_camera(t, viewport);
    const double W = t->screen.columns, H = t->screen.rows;
    t->texture_w = region.size.columns;
    t->texture_h = region.size.rows;
    const double x = t->o.position.x, y = t->o.position.y, z = t->o.position.z;
    t->center = vec(x + region.size.columns / 2.0 - W / 2.0, (H / 2.0 - y - region.size.rows / 2.0) * 2, z);
    t->anchor = false;
    double ax, ay, az;
    if (t->o.anchored && t->identity->algorithm == 2 &&
        project(t, vec(x + region.size.columns / 2.0 - W / 2.0, (H / 2.0 - y - region.size.rows) * 2, z), &ax, &ay, &az)) {
        t->anchor = true;
        t->anchor_x = t->o.anchor.x - ax;
        t->anchor_y = t->o.anchor.y - ay;
    }
    *out = (ArgandPanelSplat){.source = texture, .region = region, .viewport = viewport,
                              .place = argand_window_transition_splat_place, .place_context = t,
                              .shade = argand_window_transition_splat_shade, .shade_context = t, .max_extent = {5, 4}, .owner = 1};
    return ARGAND_RESULT_OK;
}
