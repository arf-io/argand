#ifndef ARGAND_INTERNAL_INPUT_H
#define ARGAND_INTERNAL_INPUT_H

#include <argand/input.h>

enum { ARGAND_INPUT_SEQUENCE_LIMIT = 64, ARGAND_INPUT_TEXT_LIMIT = 64 };

typedef enum ArgandInputMode {
    ARGAND_INPUT_GROUND, ARGAND_INPUT_ESCAPE, ARGAND_INPUT_UTF8, ARGAND_INPUT_CSI, ARGAND_INPUT_SS3,
    ARGAND_INPUT_STRING, ARGAND_INPUT_PASTE
} ArgandInputMode;

struct ArgandInputDecoder {
    ArgandAllocator allocator;
    ArgandInputOptions options;
    ArgandTimeUs last_time, escape_at, escape_due;
    ArgandInputMode mode;
    char sequence[ARGAND_INPUT_SEQUENCE_LIMIT], text[ARGAND_INPUT_TEXT_LIMIT];
    size_t count, utf8_size;
    bool alt, discard, string_escape, osc, cursor_report;
    char *paste;
    size_t paste_count, paste_capacity, paste_match;
    uint32_t pressed;
};

bool argand_input_printable(uint32_t scalar);
void argand_input_key(ArgandInputRead *out, ArgandTimeUs now, uint32_t key, uint32_t mods, ArgandKeyState state);
void argand_input_scalar(ArgandInputDecoder *decoder, ArgandInputRead *out, ArgandTimeUs now, uint32_t scalar);
void argand_input_sequence(ArgandInputDecoder *decoder, ArgandInputRead *out, ArgandTimeUs now,
                           ArgandInputMode mode, unsigned char final);

#endif
