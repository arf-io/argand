#ifndef ARGAND_INTERNAL_INPUT_H
#define ARGAND_INTERNAL_INPUT_H

#include <argand/input.h>

#include "color_ask.h"
#include "picture_ask.h"

enum { ARGAND_INPUT_SEQUENCE_LIMIT = 64, ARGAND_INPUT_TEXT_LIMIT = 64 };

typedef enum ArgandInputMode {
    ARGAND_INPUT_GROUND, ARGAND_INPUT_ESCAPE, ARGAND_INPUT_UTF8, ARGAND_INPUT_CSI, ARGAND_INPUT_SS3,
    ARGAND_INPUT_STRING, ARGAND_INPUT_PASTE
} ArgandInputMode;

/* Whether the terminal tells when keys are let go. The host asks for it and for the answer (posix_host.c); the decoder
 * takes the answer, and from then on reads the keys as that protocol says them, by the names a plain terminal has. */
typedef enum ArgandInputKeys { ARGAND_INPUT_KEYS_OFF, ARGAND_INPUT_KEYS_ASKED, ARGAND_INPUT_KEYS_REFUSED, ARGAND_INPUT_KEYS_COME } ArgandInputKeys;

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
    ArgandTerminalAnswer attributes;                 /* Whether the terminal said what it can do, and what it said. */
    ArgandTimeUs attributes_due;
    char attribute_list[ARGAND_INPUT_SEQUENCE_LIMIT];
    size_t attribute_bytes;
    uint32_t status_reports;                         /* How often it said that it is ready (ESC [ 5 n). */
    ArgandColorAnswers colors;                       /* What it said about colors (color_ask.c). */
    ArgandPictureAnswers answers;                    /* What it said about pictures (picture_ask.c). */
    ArgandInputKeys keys;
    bool typed;                                      /* This key came as bare bytes, which have no release, */
    ArgandKeyInput let_go;                           /* so here is one for it. No key: none is due. */
};

bool argand_input_printable(uint32_t scalar);
void argand_input_key(ArgandInputRead *out, ArgandTimeUs now, uint32_t key, uint32_t mods, ArgandKeyState state);
void argand_input_scalar(ArgandInputDecoder *decoder, ArgandInputRead *out, ArgandTimeUs now, uint32_t scalar);
/* OFF or ASKED; the terminal's answer makes the rest. */
void argand_input_expect_keys(ArgandInputDecoder *decoder, bool asked);
/* Whether a list of decimal numbers between semicolons holds this one. */
bool argand_input_lists(ArgandByteView list, uint32_t number);
void argand_input_sequence(ArgandInputDecoder *decoder, ArgandInputRead *out, ArgandTimeUs now,
                           ArgandInputMode mode, unsigned char final);

#endif
