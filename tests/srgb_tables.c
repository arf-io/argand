/* The byte-precision sRGB fast paths return what the transfer function
 * returns: every table entry, and the encoded byte across the interval,
 * densely round every rounding boundary and at random. */
#include "../src/color_internal.h"

#include <stdio.h>

static const double decoded[256] = {
#include "../src/srgb_decode_bytes.inc"
};
static const double thresholds[255] = {
#include "../src/srgb_encode_thresholds.inc"
};

static unsigned failures;

static void check_encode(double linear)
{
    const uint8_t expected = (uint8_t)round(255.0 * argand_srgb_encode(linear));
    const uint8_t actual = argand_srgb_encode_byte(linear);
    if (expected != actual && failures++ < 8) fprintf(stderr, "encode %a: %u, formula %u\n", linear, actual, expected);
}

int main(void)
{
    for (int byte = 0; byte < 256; ++byte) {
        const double formula = byte / 255.0 <= 0.04045 ? byte / 255.0 / 12.92 : argand_pow((byte / 255.0 + 0.055) / 1.055, 2.4);
        if (decoded[byte] != formula || argand_srgb_decode_byte((uint8_t)byte) != formula || argand_srgb_decode(byte / 255.0) != formula)
            if (failures++ < 8) fprintf(stderr, "decode %d differs\n", byte);
    }
    for (int byte = 1; byte < 256; ++byte) {
        const double at = (byte - 0.5) / 255.0;
        const double formula = at <= 0.04045 ? at / 12.92 : argand_pow((at + 0.055) / 1.055, 2.4);
        if (thresholds[byte - 1] != formula && failures++ < 8) fprintf(stderr, "threshold %d differs\n", byte);
        /* Both sides of the boundary, from one ulp out to well past the guard. */
        double below = formula, above = formula;
        for (int step = 0; step < 4000; ++step) {
            check_encode(below);
            check_encode(above);
            below = step < 64 ? nextafter(below, 0.0) : below - formula * 1e-15 * step;
            above = step < 64 ? nextafter(above, 2.0) : above + formula * 1e-15 * step;
        }
    }
    uint64_t state = UINT64_C(88172645463325252);
    for (int i = 0; i < 2000000; ++i) {
        state ^= state << 13; state ^= state >> 7; state ^= state << 17;
        check_encode((double)(state >> 11) / 9007199254740992.0);
    }
    const double edges[] = {0.0, -0.0, -1e-9, 1e-300, 5e-12, 1e-11, 2e-11, 0.0031308, 1.0, 1.0000001, 2.0, -1.0};
    for (size_t i = 0; i < sizeof edges / sizeof edges[0]; ++i)
        if (edges[i] >= 0.0 && edges[i] <= 1.0) check_encode(edges[i]);
    if (failures) { fprintf(stderr, "%u failures\n", failures); return 1; }
    puts("srgb tables: ok");
    return 0;
}
