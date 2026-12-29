// SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0
/* Sines, roots and the OKLab conversions of src/color.c and src/numeric.c. */
#include "internal.h"
#include "argand_integer_tables.h"

int64_t argand_int_sin(uint32_t turn)
{
    const uint32_t i = turn >> 20;
    return argand_int_sine[i] + (((int64_t)argand_int_sine[i + 1] - argand_int_sine[i]) * (int64_t)(turn & 0xfffffu) >> 20);
}

int64_t argand_int_root(uint64_t v)
{
    uint64_t r = 0, bit = UINT64_C(1) << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
        bit >>= 2;
    }
    return (int64_t)r;
}

static int64_t cube_root(int64_t v)                          /* Q30 to Q30, v in [0, 2] */
{
    int64_t lo = 0, hi = 2 * ONE30;
    while (lo < hi) {
        const int64_t mid = (lo + hi + 1) >> 1;
        if (m30((mid * mid) >> 30, mid) <= v) lo = mid; else hi = mid - 1;
    }
    return lo;
}

static void lab_to_linear(const int64_t lab[3], int64_t out[3])
{
    int64_t l = lab[0] + m30(LAB_TO_LMS_0, lab[1]) + m30(LAB_TO_LMS_1, lab[2]);
    int64_t m = lab[0] + m30(LAB_TO_LMS_2, lab[1]) + m30(LAB_TO_LMS_3, lab[2]);
    int64_t s = lab[0] + m30(LAB_TO_LMS_4, lab[1]) + m30(LAB_TO_LMS_5, lab[2]);
    l = m30(m30(l, l), l); m = m30(m30(m, m), m); s = m30(m30(s, s), s);
    out[0] = m30(LMS_TO_RGB_0, l) + m30(LMS_TO_RGB_1, m) + m30(LMS_TO_RGB_2, s);
    out[1] = m30(LMS_TO_RGB_3, l) + m30(LMS_TO_RGB_4, m) + m30(LMS_TO_RGB_5, s);
    out[2] = m30(LMS_TO_RGB_6, l) + m30(LMS_TO_RGB_7, m) + m30(LMS_TO_RGB_8, s);
}

void argand_int_rgb_to_lab(uint32_t rgb, int64_t lab[3])
{
    const int64_t r = argand_int_srgb_decoded[rgb >> 16 & 255], g = argand_int_srgb_decoded[rgb >> 8 & 255],
                  b = argand_int_srgb_decoded[rgb & 255];
    if (r == g && g == b) { lab[0] = cube_root(r); lab[1] = lab[2] = 0; return; }
    const int64_t l = cube_root(m30(RGB_TO_LMS_0, r) + m30(RGB_TO_LMS_1, g) + m30(RGB_TO_LMS_2, b));
    const int64_t m = cube_root(m30(RGB_TO_LMS_3, r) + m30(RGB_TO_LMS_4, g) + m30(RGB_TO_LMS_5, b));
    const int64_t s = cube_root(m30(RGB_TO_LMS_6, r) + m30(RGB_TO_LMS_7, g) + m30(RGB_TO_LMS_8, b));
    lab[0] = clip(m30(LMS_TO_LAB_0, l) + m30(LMS_TO_LAB_1, m) + m30(LMS_TO_LAB_2, s), 0, ONE30);
    lab[1] = m30(LMS_TO_LAB_3, l) + m30(LMS_TO_LAB_4, m) + m30(LMS_TO_LAB_5, s);
    lab[2] = m30(LMS_TO_LAB_6, l) + m30(LMS_TO_LAB_7, m) + m30(LMS_TO_LAB_8, s);
}

/* The byte nearest a linear value by the thresholds between bytes. */
static uint32_t quantize(const int64_t v[3], const int32_t between[255])
{
    uint32_t rgb = 0;
    for (int k = 0; k < 3; k++) {
        unsigned lo = 0, hi = 255;
        while (lo < hi) {
            const unsigned mid = (lo + hi) / 2;
            if (v[k] > between[mid]) lo = mid + 1; else hi = mid;
        }
        rgb = rgb << 8 | lo;
    }
    return rgb;
}

uint32_t argand_int_lab_clipped(const int64_t lab[3])
{
    int64_t linear[3];
    lab_to_linear(lab, linear);
    return quantize(linear, argand_int_srgb_nearest_encoded);
}

static int inside(const int64_t c[3])
{
    return c[0] >= 0 && c[0] <= ONE30 && c[1] >= 0 && c[1] <= ONE30 && c[2] >= 0 && c[2] <= ONE30;
}

uint32_t argand_int_lab_reduced(const int64_t lab[3], int steps)
{
    int64_t out[3];
    lab_to_linear(lab, out);
    if (!inside(out)) {
        int64_t lo = 0, hi = ONE30;
        const int64_t gray[3] = {lab[0], 0, 0};
        lab_to_linear(gray, out);
        for (int i = 0; i < steps && i < 40; i++) {
            const int64_t mid = (lo + hi) >> 1;
            const int64_t test[3] = {lab[0], m30(lab[1], mid), m30(lab[2], mid)};
            int64_t candidate[3];
            lab_to_linear(test, candidate);
            if (inside(candidate)) { lo = mid; out[0] = candidate[0]; out[1] = candidate[1]; out[2] = candidate[2]; }
            else hi = mid;
        }
    }
    return quantize(out, argand_int_srgb_nearest_linear);
}
