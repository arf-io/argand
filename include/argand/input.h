#ifndef ARGAND_INPUT_H
#define ARGAND_INPUT_H

#include <argand/event.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandInputDecoder ArgandInputDecoder;

typedef enum ArgandKeyboardProtocol { ARGAND_KEYBOARD_XTERM, ARGAND_KEYBOARD_KITTY } ArgandKeyboardProtocol;
typedef struct ArgandInputOptions {
    ArgandTimeUs escape_delay;  /* Lone Escape disambiguation, in microseconds. */
    size_t paste_limit;         /* Maximum payload bytes. Zero permits empty paste. */
    ArgandKeyboardProtocol keyboard;
} ArgandInputOptions;

typedef enum ArgandInputStatus { ARGAND_INPUT_PENDING, ARGAND_INPUT_READY, ARGAND_INPUT_DISCARDED } ArgandInputStatus;
typedef struct ArgandInputRead {
    size_t consumed;
    ArgandInputStatus status;
    ArgandEvent event;         /* Present on READY. */
    ArgandByteView key_text;    /* Optional separate ARGAND_EVENT_TEXT for this key. */
} ArgandInputRead;

/* NULL options select a 25 ms Escape delay and a 1 MiB paste limit.
 * The caller serializes access and owns the transport and clock. */
ArgandResult argand_input_create(const ArgandAllocator *allocator, const ArgandInputOptions *options,
                          ArgandInputDecoder **out);
void argand_input_destroy(ArgandInputDecoder *decoder);
/* Read at most one record. Resume at bytes + consumed, including when a
 * pending Escape or a discarded prefix produces a record with consumed zero.
 * TEXT and PASTE and key_text borrow storage until the next mutation.
 * A zero-byte read can deliver an expired lone Escape. Timestamps supplied
 * to read and cancel are nondecreasing. Invalid calls leave output intact.
 * Allocation failure returns the accepted prefix and leaves the next byte
 * pending for retry. Input must not alias decoder-owned storage. */
ArgandResult argand_input_read(ArgandInputDecoder *decoder, ArgandByteView bytes, ArgandTimeUs now, ArgandInputRead *out);
bool argand_input_deadline(const ArgandInputDecoder *decoder, ArgandTimeUs *out);
/* Give the next CSI cursor-position reply precedence over XTerm F3.
 * Set before issuing a query. Clear on a caller-owned query timeout. */
ArgandResult argand_input_expect_cursor_report(ArgandInputDecoder *decoder, bool expected);
/* What a terminal says about itself: its answer to the device attributes question, ESC [ c. The answer names
 * features by number, 4 for sixel pictures and 52 for a clipboard that programs may write. It never becomes an
 * event. Call argand_input_expect_attributes when the question was written; with no answer at `until` the
 * terminal counts as silent, which argand_input_deadline covers. One question answers for every feature. */
typedef enum ArgandTerminalAnswer {
    ARGAND_TERMINAL_UNASKED, ARGAND_TERMINAL_WAITING, ARGAND_TERMINAL_ANSWERED, ARGAND_TERMINAL_SILENT
} ArgandTerminalAnswer;
ArgandResult argand_input_expect_attributes(ArgandInputDecoder *decoder, ArgandTimeUs until);
/* How far the question got. With an answer *has says whether it names this attribute; otherwise it is false. */
ArgandTerminalAnswer argand_input_attribute(const ArgandInputDecoder *decoder, uint32_t attribute, bool *has);
/* How many times the terminal has said that it is ready, the answer to the question ESC [ 5 n: whoever writes it after
 * a picture learns from the answer that the picture has been drawn. It never becomes an event. Counted since the
 * decoder was made, asked for or not; the count begins again after 4294967295. */
uint32_t argand_input_status_reports(const ArgandInputDecoder *decoder);
/* Clear buffered input, pressed buttons and any cursor reply expectation,
 * then return one host cancellation. */
ArgandResult argand_input_cancel(ArgandInputDecoder *decoder, ArgandTimeUs now, ArgandCancelReason reason, ArgandEvent *out);

#ifdef __cplusplus
}
#endif
#endif
