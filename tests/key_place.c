#include "input_internal.h"

#include <argand/event.h>

#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "check at line %d failed: %s\n", __LINE__, #x); return 1; } } while (0)

int main(void)
{
    /* Rows of a US keyboard with the number of each row's first key on a PC. */
    const struct { uint32_t first; const char *keys; } rows[] = {
        {2, "1234567890-="}, {16, "qwertyuiop[]"}, {30, "asdfghjkl;'`"}, {43, "\\zxcvbnm,./"}, {57, " "},
    };
    /* The same keys on a Mac, in the same order. */
    const uint32_t mac[] = {
        18, 19, 20, 21, 23, 22, 26, 28, 25, 29, 27, 24, 12, 13, 14, 15, 17, 16, 32, 34, 31, 35, 33, 30,
        0, 1, 2, 3, 5, 4, 38, 40, 37, 41, 39, 50, 42, 6, 7, 8, 9, 11, 45, 46, 43, 47, 44, 49,
    };
    size_t n = 0;
    for (size_t row = 0; row < sizeof rows / sizeof *rows; ++row)
        for (uint32_t i = 0; rows[row].keys[i]; ++i, ++n) {
            const uint32_t key = (unsigned char)rows[row].keys[i];
            if (argand_key_place_scan(rows[row].first + i) != key || argand_key_place_mac(mac[n]) != key) {
                fprintf(stderr, "'%c' is %u on a PC and %u on a Mac\n", (int)key, argand_key_place_scan(rows[row].first + i), argand_key_place_mac(mac[n]));
                return 1;
            }
        }
    CHECK(n == sizeof mac / sizeof *mac);
    const uint32_t named[][3] = {
        {1, 53, ARGAND_KEY_ESCAPE}, {14, 51, ARGAND_KEY_BACKSPACE}, {15, 48, ARGAND_KEY_TAB}, {28, 36, ARGAND_KEY_ENTER},
    };
    for (size_t i = 0; i < sizeof named / sizeof *named; ++i)
        CHECK(argand_key_place_scan(named[i][0]) == named[i][2] && argand_key_place_mac(named[i][1]) == named[i][2]);
    CHECK(argand_key_place_scan(59) == ARGAND_KEY_F1 && argand_key_place_scan(68) == ARGAND_KEY_F1 + 9);
    CHECK(argand_key_place_scan(87) == ARGAND_KEY_F11 && argand_key_place_scan(88) == ARGAND_KEY_F12);
    /* Modifiers, the number pad and what no US keyboard has. */
    const uint32_t none[] = {0, 29, 42, 54, 55, 56, 58, 69, 71, 83, 86, 89, 255, UINT32_MAX};
    for (size_t i = 0; i < sizeof none / sizeof *none; ++i) CHECK(!argand_key_place_scan(none[i]));
    const uint32_t mac_none[] = {10, 52, 54, 55, 56, 65, 82, 126, UINT32_MAX};
    for (size_t i = 0; i < sizeof mac_none / sizeof *mac_none; ++i) CHECK(!argand_key_place_mac(mac_none[i]));
    /* No key is in two places. */
    for (uint32_t a = 0; a < 128; ++a)
        for (uint32_t b = a + 1; b < 128; ++b) {
            CHECK(!argand_key_place_scan(a) || argand_key_place_scan(a) != argand_key_place_scan(b));
            CHECK(!argand_key_place_mac(a) || argand_key_place_mac(a) != argand_key_place_mac(b));
        }
    return 0;
}
