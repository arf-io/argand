#include "input_internal.h"

/* The first 83 numbers are those a PC keyboard has always sent; Linux and Windows both kept them. */
uint32_t argand_key_place_scan(uint32_t code)
{
    static const unsigned char places[] =
        "\0\0" "1234567890-=" "\0\0" "qwertyuiop[]" "\0\0" "asdfghjkl;'`" "\0" "\\" "zxcvbnm,./" "\0\0\0" " ";
    if (code >= 59 && code <= 68) return ARGAND_KEY_F1 + (code - 59);
    switch (code) {
        case 1: return ARGAND_KEY_ESCAPE;
        case 14: return ARGAND_KEY_BACKSPACE;
        case 15: return ARGAND_KEY_TAB;
        case 28: return ARGAND_KEY_ENTER;
        case 87: return ARGAND_KEY_F11;
        case 88: return ARGAND_KEY_F12;
        default: return code < sizeof places - 1 ? places[code] : 0;
    }
}

/* The numbers of a Mac's keys. 10 is the key beside the left Shift that a US keyboard does not have. */
uint32_t argand_key_place_mac(uint32_t code)
{
    static const unsigned char places[] = "asdfhgzxcv" "\0" "bqweryt" "123465=97-80" "]ou[ip" "\0" "lj'k;" "\\,/nm." "\0" " `";
    switch (code) {
        case 36: return ARGAND_KEY_ENTER;
        case 48: return ARGAND_KEY_TAB;
        case 51: return ARGAND_KEY_BACKSPACE;
        case 53: return ARGAND_KEY_ESCAPE;
        default: return code < sizeof places - 1 ? places[code] : 0;
    }
}
