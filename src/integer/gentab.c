// SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0
/* A host tool, run at build time: writes the tables and constants the integer
 * core compiles in, as integers, to standard output. Only this file uses
 * floating point; its output holds none. */
#include <math.h>
#include <stdio.h>

static double decode(double c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }

static void table(const char *name, int n, double (*f)(int))
{
    printf("static const int32_t %s[%d] = {", name, n);
    for (int i = 0; i < n; i++) printf("%s%ld,", i % 8 ? "" : "\n", lround(f(i) * 1073741824.0));
    printf("\n};\n");
}

static double byte(int i) { return decode(i / 255.0); }
static double between_linear(int i) { return (decode(i / 255.0) + decode((i + 1) / 255.0)) / 2; }
static double between_encoded(int i) { return decode((i + 0.5) / 255.0); }
/* Argand's sine_q30 (src/numeric_sine.inc), one turn in 4096 steps. */
static double sine(int i) { return sin(i * (6.283185307179586476925 / 4096)); }

static void q30(const char *name, double v) { printf("#define %s INT64_C(%lld)\n", name, llround(v * 1073741824.0)); }

int main(void)
{
    printf("/* SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0 */\n");
    printf("/* Written by gentab.c at build time. Q30 unless named otherwise. */\n");
    table("argand_int_srgb_decoded", 256, byte);
    table("argand_int_srgb_nearest_linear", 255, between_linear);
    table("argand_int_srgb_nearest_encoded", 255, between_encoded);
    table("argand_int_sine", 4097, sine);
    /* Bjorn Ottosson's OKLab matrices, as src/color.c has them. */
    static const double to_lms[9] = {0.4122214708, 0.5363325363, 0.0514459929, 0.2119034982, 0.6806995451,
                                     0.1073969566, 0.0883024619, 0.2817188376, 0.6299787005};
    static const double to_lab[9] = {0.2104542553, 0.7936177850, -0.0040720468, 1.9779984951, -2.4285922050,
                                     0.4505937099, 0.0259040371, 0.7827717662, -0.8086757660};
    static const double from_lab[6] = {0.3963377774, 0.2158037573, -0.1055613458, -0.0638541728, -0.0894841775, -1.2914855480};
    static const double to_linear[9] = {4.0767416621, -3.3077115913, 0.2309699292, -1.2684380046, 2.6097574011,
                                        -0.3413193965, -0.0041960863, -0.7034186147, 1.7076147010};
    char name[32];
    for (int i = 0; i < 9; i++) { snprintf(name, sizeof name, "RGB_TO_LMS_%d", i); q30(name, to_lms[i]); }
    for (int i = 0; i < 9; i++) { snprintf(name, sizeof name, "LMS_TO_LAB_%d", i); q30(name, to_lab[i]); }
    for (int i = 0; i < 6; i++) { snprintf(name, sizeof name, "LAB_TO_LMS_%d", i); q30(name, from_lab[i]); }
    for (int i = 0; i < 9; i++) { snprintf(name, sizeof name, "LMS_TO_RGB_%d", i); q30(name, to_linear[i]); }
    /* A turn is 2^32. */
    printf("#define TURN_PER_RADIAN INT64_C(%lld)\n", llround(4294967296.0 / 6.283185307179586476925));
    /* ink-tide's wave: 0.55 radians a glyph. */
    printf("#define TURN_PER_TIDE_GLYPH UINT32_C(%lld)\n", llround(0.55 * 4294967296.0 / 6.283185307179586476925));
    return 0;
}
