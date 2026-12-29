#include "input_internal.h"

#include "allocator.h"
#include <argand/text.h>

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(ArgandInputDecoder);

enum { ESC = 0x1b };

ArgandResult argand_input_create(const ArgandAllocator *allocator, const ArgandInputOptions *options,
                          ArgandInputDecoder **out)
{
    ArgandAllocator memory;
    if (!out || !argand_allocator_get(allocator, &memory) ||
        (options && options->keyboard != ARGAND_KEYBOARD_XTERM && options->keyboard != ARGAND_KEYBOARD_KITTY))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandInputDecoder *decoder = argand_allocate(&memory, sizeof(*decoder), ARGAND_ALIGNMENT(ArgandInputDecoder));
    if (!decoder) return ARGAND_RESULT_ALLOCATION_FAILED;
    *decoder = (ArgandInputDecoder){.allocator=memory,
        .options=options ? *options : (ArgandInputOptions){.escape_delay=25000,.paste_limit=1024u * 1024u,.keyboard=ARGAND_KEYBOARD_XTERM}};
    *out = decoder;
    return ARGAND_RESULT_OK;
}

void argand_input_destroy(ArgandInputDecoder *decoder)
{
    if (!decoder) return;
    const ArgandAllocator allocator = decoder->allocator;
    argand_release(&allocator, decoder->paste, decoder->paste_capacity, 1);
    argand_release(&allocator, decoder, sizeof(*decoder), ARGAND_ALIGNMENT(ArgandInputDecoder));
}

bool argand_input_deadline(const ArgandInputDecoder *decoder, ArgandTimeUs *out)
{
    if (!decoder || !out) return false;
    if (decoder->let_go.key) {
        *out = decoder->last_time;
        return true;
    }
    const bool escape = decoder->mode == ARGAND_INPUT_ESCAPE, waiting = decoder->attributes == ARGAND_TERMINAL_WAITING;
    if (!escape && !waiting) return false;
    *out = escape && (!waiting || decoder->escape_due < decoder->attributes_due) ? decoder->escape_due : decoder->attributes_due;
    return true;
}

ArgandResult argand_input_expect_attributes(ArgandInputDecoder *decoder, ArgandTimeUs until)
{
    if (!decoder) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (until < decoder->last_time) return ARGAND_RESULT_OUT_OF_RANGE;
    decoder->attributes = ARGAND_TERMINAL_WAITING;
    decoder->attributes_due = until;
    decoder->attribute_bytes = 0;
    return ARGAND_RESULT_OK;
}

ArgandTerminalAnswer argand_input_attribute(const ArgandInputDecoder *decoder, uint32_t attribute, bool *has)
{
    if (has) *has = decoder && decoder->attributes == ARGAND_TERMINAL_ANSWERED &&
        argand_input_lists((ArgandByteView){decoder->attribute_list,decoder->attribute_bytes},attribute);
    return decoder ? decoder->attributes : ARGAND_TERMINAL_UNASKED;
}

void argand_input_expect_keys(ArgandInputDecoder *decoder, bool asked)
{
    decoder->keys = asked ? ARGAND_INPUT_KEYS_ASKED : ARGAND_INPUT_KEYS_OFF;
    decoder->let_go = (ArgandKeyInput){0};
}

uint32_t argand_input_status_reports(const ArgandInputDecoder *decoder) { return decoder ? decoder->status_reports : 0; }

ArgandResult argand_input_expect_cursor_report(ArgandInputDecoder *decoder, bool expected)
{
    if (!decoder) return ARGAND_RESULT_INVALID_ARGUMENT;
    decoder->cursor_report = expected;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_input_cancel(ArgandInputDecoder *decoder, ArgandTimeUs now, ArgandCancelReason reason, ArgandEvent *out)
{
    if (!decoder || !out || now < decoder->last_time) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandEvent event = {.kind=ARGAND_EVENT_HOST_CANCEL,.at=now,.data.reason=reason};
    if (argand_event_validate(&event) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    decoder->last_time = now;
    decoder->mode = ARGAND_INPUT_GROUND;
    decoder->cursor_report = false;
    decoder->pressed = 0;
    decoder->let_go = (ArgandKeyInput){0};
    decoder->paste_count = decoder->paste_match = 0;
    *out = event;
    return ARGAND_RESULT_OK;
}

void argand_input_key(ArgandInputRead *out, ArgandTimeUs now, uint32_t key, uint32_t mods, ArgandKeyState state)
{
    out->status = ARGAND_INPUT_READY;
    out->event = (ArgandEvent){.kind=ARGAND_EVENT_KEY,.at=now,.data.key={.key=key,.modifiers=mods,.state=state}};
}

void argand_input_scalar(ArgandInputDecoder *decoder, ArgandInputRead *out, ArgandTimeUs now, uint32_t scalar)
{
    uint32_t mods = decoder->alt ? ARGAND_MOD_ALT : 0;
    decoder->typed = true;
    if (argand_input_printable(scalar)) {
        uint32_t key = scalar;
        if (scalar >= 'A' && scalar <= 'Z') {
            key = scalar - 'A' + 'a';
            mods |= ARGAND_MOD_SHIFT;
        }
        argand_input_key(out, now, key, mods, ARGAND_KEY_PRESS);
        if (!decoder->alt) {
            memcpy(decoder->text, decoder->sequence, decoder->count);
            out->key_text = (ArgandByteView){decoder->text,decoder->count};
        }
        return;
    }
    switch (scalar) {
        case 0x08: case 0x7f: argand_input_key(out,now,ARGAND_KEY_BACKSPACE,mods,ARGAND_KEY_PRESS); return;
        case 0x09: argand_input_key(out,now,ARGAND_KEY_TAB,mods,ARGAND_KEY_PRESS); return;
        case 0x0a: case 0x0d: argand_input_key(out,now,ARGAND_KEY_ENTER,mods,ARGAND_KEY_PRESS); return;
        default: break;
    }
    if (scalar < 0x20 && scalar != ESC) {
        const uint32_t key = scalar == 0 ? ' ' :
            scalar <= 26 ? 'a' + scalar - 1 : '\\' + scalar - 28;
        argand_input_key(out,now,key,mods | ARGAND_MOD_CONTROL,ARGAND_KEY_PRESS);
    } else out->status = ARGAND_INPUT_DISCARDED;
}

static void raw_byte(ArgandInputDecoder *decoder, unsigned char byte, bool alt,
                     ArgandTimeUs now, ArgandInputRead *out)
{
    decoder->mode = ARGAND_INPUT_GROUND;
    decoder->alt = alt;
    decoder->sequence[0] = (char)byte;
    decoder->count = 1;
    if (byte < 0x80) {
        argand_input_scalar(decoder,out,now,byte);
        return;
    }
    if (byte >= 0xc2 && byte <= 0xdf) decoder->utf8_size = 2;
    else if (byte >= 0xe0 && byte <= 0xef) decoder->utf8_size = 3;
    else if (byte >= 0xf0 && byte <= 0xf4) decoder->utf8_size = 4;
    else {
        out->status = ARGAND_INPUT_DISCARDED;
        return;
    }
    decoder->mode = ARGAND_INPUT_UTF8;
}

static void bare_escape(ArgandInputDecoder *decoder, ArgandInputRead *out)
{
    decoder->mode = ARGAND_INPUT_GROUND;
    decoder->typed = true;
    argand_input_key(out,decoder->escape_at,ARGAND_KEY_ESCAPE,0,ARGAND_KEY_PRESS);
}

static void escape_byte(ArgandInputDecoder *decoder, unsigned char byte, ArgandTimeUs now,
                        bool *take, ArgandInputRead *out)
{
    if (byte == ESC) {
        *take = false;
        bare_escape(decoder,out);
    } else if (byte == '[' || byte == 'O') {
        decoder->mode = byte == '[' ? ARGAND_INPUT_CSI : ARGAND_INPUT_SS3;
        decoder->count = 0;
        decoder->discard = false;
    } else if (byte == ']' || byte == 'P' || byte == 'X' || byte == '^' || byte == '_') {
        decoder->mode = ARGAND_INPUT_STRING;
        decoder->osc = byte == ']';
        decoder->string_escape = false;
        /* The answers to questions of ours come in such strings, and some come late. */
        const bool late = decoder->attributes == ARGAND_TERMINAL_SILENT && decoder->answers.round != ASK_DONE;
        const bool pictures = (decoder->attributes == ARGAND_TERMINAL_WAITING || late) && decoder->answers.round != ASK_NOTHING;
        decoder->answers.kind = pictures || (byte == 'P' && decoder->colors.asked) ? byte : 0;
        decoder->answers.count = 0;
    } else raw_byte(decoder,byte,true,now,out);
}

static void utf8_byte(ArgandInputDecoder *decoder, unsigned char byte, ArgandTimeUs now,
                      bool *take, ArgandInputRead *out)
{
    if ((byte & 0xc0) != 0x80) {
        *take = false;
        decoder->mode = ARGAND_INPUT_GROUND;
        out->status = ARGAND_INPUT_DISCARDED;
        return;
    }
    decoder->sequence[decoder->count++] = (char)byte;
    if (decoder->count != decoder->utf8_size) return;
    decoder->mode = ARGAND_INPUT_GROUND;
    size_t offset = 0;
    uint32_t scalar;
    const ArgandByteView source = {decoder->sequence,decoder->count};
    if (argand_utf8_decode(source,&offset,&scalar) != ARGAND_RESULT_OK) out->status = ARGAND_INPUT_DISCARDED;
    else argand_input_scalar(decoder,out,now,scalar);
}

static void sequence_byte(ArgandInputDecoder *decoder, unsigned char byte, ArgandTimeUs now,
                          bool *take, ArgandInputRead *out)
{
    if (byte == ESC) {
        *take = false;
        decoder->mode = ARGAND_INPUT_GROUND;
        out->status = ARGAND_INPUT_DISCARDED;
    } else if (byte >= 0x40 && byte <= 0x7e) {
        const ArgandInputMode mode = decoder->mode;
        decoder->mode = ARGAND_INPUT_GROUND;
        if (decoder->discard) out->status = ARGAND_INPUT_DISCARDED;
        else argand_input_sequence(decoder,out,now,mode,byte);
    } else if (byte < 0x20 || byte > 0x3f || decoder->count == ARGAND_INPUT_SEQUENCE_LIMIT) {
        decoder->discard = true;
    } else if (!decoder->discard) decoder->sequence[decoder->count++] = (char)byte;
}

static ArgandResult grow_paste(ArgandInputDecoder *decoder, size_t required)
{
    if (required <= decoder->paste_capacity) return ARGAND_RESULT_OK;
    const size_t limit = decoder->options.paste_limit;
    size_t capacity = decoder->paste_capacity;
    if (!capacity) capacity = limit < 64 ? limit : 64;
    while (capacity < required)
        capacity = capacity > limit / 2 ? limit : capacity * 2;
    char *copy = argand_allocate(&decoder->allocator,capacity,1);
    if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (decoder->paste_count) memcpy(copy,decoder->paste,decoder->paste_count);
    argand_release(&decoder->allocator,decoder->paste,decoder->paste_capacity,1);
    decoder->paste = copy;
    decoder->paste_capacity = capacity;
    return ARGAND_RESULT_OK;
}

static ArgandResult paste_byte(ArgandInputDecoder *decoder, unsigned char byte, ArgandTimeUs now, ArgandInputRead *out)
{
    static const char end[] = "\x1b[201~";
    const size_t match = decoder->paste_match;
    if (byte == (unsigned char)end[match]) {
        if (++decoder->paste_match != sizeof(end) - 1) return ARGAND_RESULT_OK;
        const ArgandByteView text = {decoder->paste,decoder->paste_count};
        decoder->mode = ARGAND_INPUT_GROUND;
        decoder->paste_match = 0;
        if (decoder->discard || argand_utf8_validate(text,NULL) != ARGAND_RESULT_OK)
            out->status = ARGAND_INPUT_DISCARDED;
        else {
            out->status = ARGAND_INPUT_READY;
            out->event = (ArgandEvent){.kind=ARGAND_EVENT_PASTE,.at=now,.data.text=text};
        }
        return ARGAND_RESULT_OK;
    }
    const size_t added = match + (byte != ESC);
    if (!decoder->discard && added > decoder->options.paste_limit - decoder->paste_count)
        decoder->discard = true;
    if (!decoder->discard && added) {
        const ArgandResult result = grow_paste(decoder,decoder->paste_count + added);
        if (result != ARGAND_RESULT_OK) return result;
        if (match) memcpy(decoder->paste + decoder->paste_count,end,match);
        decoder->paste_count += match;
        if (byte != ESC) decoder->paste[decoder->paste_count++] = (char)byte;
    }
    decoder->paste_match = byte == ESC ? 1 : 0;
    return ARGAND_RESULT_OK;
}

/* One that is longer than any answer is none. */
static void keep_answer(ArgandPictureAnswers *answers, unsigned char byte)
{
    if (answers->count == ARGAND_ANSWER_LIMIT) answers->kind = 0;
    else answers->text[answers->count++] = (char)byte;
}

static ArgandResult step(ArgandInputDecoder *decoder, unsigned char byte, ArgandTimeUs now,
                         bool *take, ArgandInputRead *out)
{
    switch (decoder->mode) {
        case ARGAND_INPUT_GROUND:
            if (byte == ESC) {
                decoder->mode = ARGAND_INPUT_ESCAPE;
                decoder->escape_at = now;
                const ArgandTimeUs delay = decoder->options.escape_delay;
                decoder->escape_due = now > UINT64_MAX - delay ? UINT64_MAX : now + delay;
            } else raw_byte(decoder,byte,false,now,out);
            break;
        case ARGAND_INPUT_ESCAPE: escape_byte(decoder,byte,now,take,out); break;
        case ARGAND_INPUT_UTF8: utf8_byte(decoder,byte,now,take,out); break;
        case ARGAND_INPUT_CSI: case ARGAND_INPUT_SS3: sequence_byte(decoder,byte,now,take,out); break;
        case ARGAND_INPUT_STRING:
            if ((decoder->osc && byte == 0x07) || (decoder->string_escape && byte == '\\')) {
                ArgandPictureAnswers *answers = &decoder->answers;
                const ArgandByteView text = {answers->text,answers->count};
                if (answers->kind == 'P') argand_color_answer(&decoder->colors,text);
                if (answers->kind) argand_picture_answer(answers,answers->kind,text);
                answers->kind = 0;
                decoder->mode = ARGAND_INPUT_GROUND;
                out->status = ARGAND_INPUT_DISCARDED;
            } else {
                decoder->string_escape = byte == ESC;
                if (byte != ESC && decoder->answers.kind) keep_answer(&decoder->answers,byte);
            }
            break;
        case ARGAND_INPUT_PASTE: return paste_byte(decoder,byte,now,out);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_input_read(ArgandInputDecoder *decoder, ArgandByteView bytes, ArgandTimeUs now, ArgandInputRead *out)
{
    if (!decoder || !out || (bytes.count && !bytes.data) || now < decoder->last_time)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    decoder->last_time = now;
    ArgandInputRead read = {0};
    ArgandResult result = ARGAND_RESULT_OK;
    decoder->typed = false;
    if (decoder->let_go.key) {
        argand_input_key(&read,now,decoder->let_go.key,decoder->let_go.modifiers,ARGAND_KEY_RELEASE);
        decoder->let_go = (ArgandKeyInput){0};
    } else if (decoder->mode == ARGAND_INPUT_ESCAPE && now >= decoder->escape_due) bare_escape(decoder,&read);
    if (decoder->attributes == ARGAND_TERMINAL_WAITING && now >= decoder->attributes_due) decoder->attributes = ARGAND_TERMINAL_SILENT;
    while (read.status == ARGAND_INPUT_PENDING && read.consumed < bytes.count) {
        bool take = true;
        result = step(decoder,(unsigned char)bytes.data[read.consumed],now,&take,&read);
        if (result != ARGAND_RESULT_OK) break;
        if (take) ++read.consumed;
    }
    if (decoder->typed && decoder->keys == ARGAND_INPUT_KEYS_COME && read.status == ARGAND_INPUT_READY)
        decoder->let_go = read.event.data.key;
    *out = read;
    return result;
}
