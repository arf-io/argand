#include "input_internal.h"
#include <argand/text.h>

#include <string.h>

static size_t fields(ArgandByteView bytes, char separator, ArgandByteView *out, size_t capacity)
{
    size_t first = 0, count = 0;
    for (size_t i = 0; i <= bytes.count; ++i) {
        if (i != bytes.count && bytes.data[i] != separator) continue;
        if (count == capacity) return 0;
        out[count++] = (ArgandByteView){bytes.data + first,i - first};
        first = i + 1;
    }
    return count;
}

static bool decimal(ArgandByteView field, uint32_t *out)
{
    if (!field.count) return false;
    uint32_t value = 0;
    for (size_t i = 0; i < field.count; ++i) {
        const unsigned char byte = (unsigned char)field.data[i];
        if (byte < '0' || byte > '9') return false;
        const uint32_t digit = byte - '0';
        if (value > (UINT32_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    *out = value;
    return true;
}

static bool modifiers(ArgandByteView field, bool kitty, uint32_t *flags, ArgandKeyState *state)
{
    uint32_t mask = 1, type = 1;
    ArgandByteView parts[2];
    if (field.count) {
        const size_t n = fields(field,':',parts,2);
        if (!n || !decimal(parts[0],&mask) || !mask) return false;
        if (n == 2 && (!kitty || !decimal(parts[1],&type) || type < 1 || type > 3)) return false;
    }
    --mask;
    if (mask > (kitty ? 255u : 15u)) return false;
    *flags = kitty ? mask : (mask & 7u) | (mask & 8u ? ARGAND_MOD_META : 0u);
    *state = (ArgandKeyState)(type - 1);
    return true;
}

static size_t encode_scalar(char *out, uint32_t scalar)
{
    if (scalar <= 0x7f) {
        out[0] = (char)scalar;
        return 1;
    }
    if (scalar <= 0x7ff) {
        out[0] = (char)(0xc0u | (scalar >> 6));
        out[1] = (char)(0x80u | (scalar & 0x3f));
        return 2;
    }
    if (scalar <= 0xffff) {
        out[0] = (char)(0xe0u | (scalar >> 12));
        out[1] = (char)(0x80u | ((scalar >> 6) & 0x3f));
        out[2] = (char)(0x80u | (scalar & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0u | (scalar >> 18));
    out[1] = (char)(0x80u | ((scalar >> 12) & 0x3f));
    out[2] = (char)(0x80u | ((scalar >> 6) & 0x3f));
    out[3] = (char)(0x80u | (scalar & 0x3f));
    return 4;
}

static bool associated_text(ArgandInputDecoder *decoder, ArgandByteView field, size_t *count)
{
    size_t start = 0;
    for (size_t end = 0; end <= field.count; ++end) {
        if (end != field.count && field.data[end] != ':') continue;
        uint32_t scalar;
        if (!decimal((ArgandByteView){field.data + start,end - start},&scalar) ||
            !argand_input_printable(scalar)) return false;
        char utf8[4];
        const size_t size = encode_scalar(utf8,scalar);
        if (size > sizeof(decoder->text) - *count) return false;
        for (size_t i = 0; i < size; ++i) decoder->text[(*count)++] = utf8[i];
        start = end + 1;
    }
    return true;
}

static uint32_t scalar_key(uint32_t scalar, bool unicode)
{
    switch (scalar) {
        case 8: case 127: return ARGAND_KEY_BACKSPACE;
        case 9: return ARGAND_KEY_TAB;
        case 10: case 13: return ARGAND_KEY_ENTER;
        case 27: return ARGAND_KEY_ESCAPE;
        default: break;
    }
    if (unicode && scalar >= 57344 && scalar <= 63743) return 0;
    if (!argand_input_printable(scalar)) return 0;
    return scalar >= 'A' && scalar <= 'Z' ? scalar - 'A' + 'a' : scalar;
}

/* The keys of the number pad, from 57399 on: the digits, the signs, and what they are without Num Lock. */
static uint32_t pad_key(uint32_t scalar)
{
    static const uint32_t keys[] = {
        '0','1','2','3','4','5','6','7','8','9','.','/','*','-','+',ARGAND_KEY_ENTER,'=',',',
        ARGAND_KEY_LEFT,ARGAND_KEY_RIGHT,ARGAND_KEY_UP,ARGAND_KEY_DOWN,ARGAND_KEY_PAGE_UP,ARGAND_KEY_PAGE_DOWN,
        ARGAND_KEY_HOME,ARGAND_KEY_END,ARGAND_KEY_INSERT,ARGAND_KEY_DELETE
    };
    return scalar >= 57399 && scalar - 57399 < sizeof(keys) / sizeof(keys[0]) ? keys[scalar - 57399] : 0;
}

static uint32_t locks(uint32_t mods)
{
    return mods & (uint32_t)(ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK);
}

/* The one character of a text, or zero. */
static uint32_t only_scalar(ArgandByteView text)
{
    size_t offset = 0;
    uint32_t scalar;
    return text.count && argand_utf8_decode(text,&offset,&scalar) == ARGAND_RESULT_OK && offset == text.count ? scalar : 0;
}

/* The key by the name it has in a plain terminal: '!' and not Shift and '1', 'a' with Shift for A. What it typed says
 * so, or what Shift makes of it; and with Control a keyboard of another script counts by its Latin letters. */
static void plain_key(ArgandInputRead *out, uint32_t scalar, uint32_t shifted, uint32_t base)
{
    ArgandKeyInput *key = &out->event.data.key;
    const bool caps = (key->modifiers & ARGAND_MOD_CAPS_LOCK) && !(key->modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT));
    key->modifiers &= ~locks(key->modifiers);
    const uint32_t pad = pad_key(scalar);
    if (pad) return;        /* Where it is, no other key of a US keyboard is: its place stays unknown. */
    key->place = scalar_key(base ? base : scalar,true);
    if (!argand_input_printable(scalar)) return;
    const uint32_t text = only_scalar(out->key_text);
    uint32_t typed = text ? text : shifted;
    if (!text && key->modifiers & ARGAND_MOD_CONTROL && scalar > 0x7f && base && base <= 0x7f && !(shifted && shifted <= 0x7f)) {
        key->key = key->place;
        return;
    }
    /* A release has no text, and what Caps Lock makes of a letter is not said. */
    if (!text && caps && scalar >= 'a' && scalar <= 'z') typed = key->modifiers & ARGAND_MOD_SHIFT ? scalar : scalar - 'a' + 'A';
    if (!typed) return;
    key->modifiers &= ~(uint32_t)(text ? ARGAND_MOD_SHIFT | ARGAND_MOD_ALT : ARGAND_MOD_SHIFT);
    if (typed >= 'A' && typed <= 'Z') key->modifiers |= ARGAND_MOD_SHIFT;
    key->key = scalar_key(typed,true);
}

static void unicode_key(ArgandInputDecoder *decoder, ArgandByteView *parts, size_t n,
                         ArgandTimeUs now, ArgandInputRead *out)
{
    ArgandByteView keys[3];
    const size_t key_count = fields(parts[0],':',keys,3);
    uint32_t scalar, shifted = 0, base = 0;
    const bool plain = decoder->keys == ARGAND_INPUT_KEYS_COME;
    if (!key_count || !decimal(keys[0],&scalar) ||
        (key_count > 1 && keys[1].count &&
         (!decimal(keys[1],&shifted) || !argand_input_printable(shifted))) ||
        (key_count > 2 && (!decimal(keys[2],&base) || !argand_input_printable(base)))) return;
    uint32_t mods;
    ArgandKeyState state;
    if (!modifiers(parts[1],true,&mods,&state)) return;
    if (shifted && !(mods & ARGAND_MOD_SHIFT)) return;
    size_t size = 0;
    if (n == 3 && (!associated_text(decoder,parts[2],&size) || state == ARGAND_KEY_RELEASE)) {
        /* Some terminals say that Enter types a return, or what a key typed that is let go. */
        if (!plain) return;
        size = 0;
    }
    if (scalar == 0) {
        if (size && state == ARGAND_KEY_PRESS) {
            out->status = ARGAND_INPUT_READY;
            out->event = (ArgandEvent){.kind=ARGAND_EVENT_TEXT,.at=now,.data.text={decoder->text,size}};
        }
        return;
    }
    uint32_t key = scalar_key(scalar,true);
    if (!key && plain) key = pad_key(scalar);
    if (!key) return;
    argand_input_key(out,now,key,mods,state);
    out->key_text = (ArgandByteView){size ? decoder->text : NULL,size};
    if (plain) plain_key(out,scalar,shifted,base);
}

static uint32_t tilde_key(uint32_t number)
{
    static const uint32_t keys[] = {
        0,ARGAND_KEY_HOME,ARGAND_KEY_INSERT,ARGAND_KEY_DELETE,ARGAND_KEY_END,ARGAND_KEY_PAGE_UP,ARGAND_KEY_PAGE_DOWN,
        ARGAND_KEY_HOME,ARGAND_KEY_END,0,0,ARGAND_KEY_F1,ARGAND_KEY_F2,ARGAND_KEY_F3,ARGAND_KEY_F4,ARGAND_KEY_F5,
        0,ARGAND_KEY_F6,ARGAND_KEY_F7,ARGAND_KEY_F8,ARGAND_KEY_F9,ARGAND_KEY_F10,0,ARGAND_KEY_F11,ARGAND_KEY_F12
    };
    return number < sizeof(keys) / sizeof(keys[0]) ? keys[number] : 0;
}

static uint32_t letter_key(unsigned char final, ArgandInputMode mode, bool kitty)
{
    switch (final) {
        case 'A': return ARGAND_KEY_UP;
        case 'B': return ARGAND_KEY_DOWN;
        case 'C': return ARGAND_KEY_RIGHT;
        case 'D': return ARGAND_KEY_LEFT;
        case 'H': return ARGAND_KEY_HOME;
        case 'F': return ARGAND_KEY_END;
        case 'P': return ARGAND_KEY_F1;
        case 'Q': return ARGAND_KEY_F2;
        case 'R': return mode == ARGAND_INPUT_SS3 || !kitty ? ARGAND_KEY_F3 : 0;
        case 'S': return ARGAND_KEY_F4;
        case 'Z': return ARGAND_KEY_TAB;
        default: return 0;
    }
}

static void emit_wheel(ArgandInputRead *out, ArgandTimeUs now, ArgandCellPoint position,
                       uint32_t button, uint32_t mods)
{
    ArgandWheelInput wheel = {.position=position,.modifiers=mods};
    if (button < 2) wheel.dy = button ? 1 : -1;
    else wheel.dx = button == 3 ? 1 : -1;
    out->event = (ArgandEvent){.kind=ARGAND_EVENT_WHEEL,.at=now,.data.wheel=wheel};
    out->status = ARGAND_INPUT_READY;
}

static void mouse(ArgandInputDecoder *decoder, ArgandByteView bytes, unsigned char final,
                  ArgandTimeUs now, ArgandInputRead *out)
{
    ArgandByteView values[3];
    uint32_t code, x, y;
    const uint32_t limit = (uint32_t)INT32_MAX + 1u;
    if ((final != 'M' && final != 'm') || fields(bytes,';',values,3) != 3 ||
        !decimal(values[0],&code) || code > 255 ||
        !decimal(values[1],&x) || x == 0 || x > limit ||
        !decimal(values[2],&y) || y == 0 || y > limit) return;

    const uint32_t low = code & 3u;
    const uint32_t mods = ((code & 4u) ? ARGAND_MOD_SHIFT : 0u) |
        ((code & 8u) ? ARGAND_MOD_ALT : 0u) | ((code & 16u) ? ARGAND_MOD_CONTROL : 0u);
    const ArgandCellPoint position = {(int32_t)(x - 1),(int32_t)(y - 1)};
    const bool motion = (code & 32u) != 0;
    if (code & 64u) {
        if (final == 'M' && !motion && !(code & 128u)) emit_wheel(out,now,position,low,mods);
        return;
    }
    const bool extended = (code & 128u) != 0;
    const uint32_t button = extended ? 1u << (low + 3) : low < 3 ? 1u << low : 0;
    ArgandEventKind kind = ARGAND_EVENT_POINTER_MOVE;
    if (motion) {
        if (final != 'M' || (button && !(decoder->pressed & button)) ||
            (!button && decoder->pressed)) return;
    } else {
        if (!button) return;
        const bool down = (decoder->pressed & button) != 0;
        if (final == 'M') {
            if (down) return;
            kind = ARGAND_EVENT_POINTER_DOWN;
            decoder->pressed |= button;
        } else {
            if (!down) return;
            kind = ARGAND_EVENT_POINTER_UP;
            decoder->pressed &= ~button;
        }
    }
    out->event = (ArgandEvent){.kind=kind,.at=now,
        .data.pointer={.id=0,.position=position,.button=motion ? 0 : button,.pressed=decoder->pressed,.has_position=true,.modifiers=mods}};
    out->status = ARGAND_INPUT_READY;
}

static void xterm_character(ArgandInputDecoder *decoder, uint32_t scalar, uint32_t mods,
                            ArgandTimeUs now, ArgandInputRead *out)
{
    const uint32_t key = scalar_key(scalar,false);
    if (!key) return;
    argand_input_key(out,now,key,mods,ARGAND_KEY_PRESS);
    if (argand_input_printable(scalar) && !(mods & ~(uint32_t)ARGAND_MOD_SHIFT))
        out->key_text = (ArgandByteView){decoder->text,encode_scalar(decoder->text,scalar)};
}

static void legacy_key(ArgandInputDecoder *decoder, ArgandByteView *parts, size_t n, ArgandInputMode mode,
                        unsigned char final, ArgandTimeUs now, ArgandInputRead *out)
{
    uint32_t parameter = 1, mods;
    ArgandKeyState state;
    const bool plain = decoder->keys == ARGAND_INPUT_KEYS_COME, kitty = plain || decoder->options.keyboard == ARGAND_KEYBOARD_KITTY;
    if ((parts[0].count && !decimal(parts[0],&parameter)) ||
        !modifiers(parts[1],kitty,&mods,&state)) return;
    if (n == 3) {
        uint32_t scalar;
        if (kitty || mode != ARGAND_INPUT_CSI || final != '~' || parameter != 27 ||
            !decimal(parts[2],&scalar)) return;
        xterm_character(decoder,scalar,mods,now,out);
        return;
    }
    uint32_t key;
    if (final == '~') {
        if (mode != ARGAND_INPUT_CSI || !parts[0].count) return;
        if (parameter == 200 && n == 1) {
            decoder->mode = ARGAND_INPUT_PASTE;
            decoder->discard = false;
            decoder->paste_count = decoder->paste_match = 0;
            out->status = ARGAND_INPUT_PENDING;
            return;
        }
        key = tilde_key(parameter);
    } else {
        if (parameter != 1) return;
        key = letter_key(final,mode,kitty);
        if (final == 'Z') mods |= ARGAND_MOD_SHIFT;
    }
    if (!key) return;
    argand_input_key(out,now,key,plain ? mods & ~locks(mods) : mods,state);
    if (plain) out->event.data.key.place = key;
}

bool argand_input_lists(ArgandByteView list, uint32_t number)
{
    size_t first = 0;
    for (size_t i = 0; i <= list.count; ++i) {
        if (i != list.count && list.data[i] != ';') continue;
        uint32_t value;
        if (decimal((ArgandByteView){list.data + first,i - first},&value) && value == number) return true;
        first = i + 1;
    }
    return false;
}

/* How many colors an image of sixels has, or how large it may be. */
static void graphics_limit(ArgandPictureAnswers *answers, ArgandByteView bytes)
{
    ArgandByteView parts[4] = {{0}};
    uint32_t item, status, value, height;
    const size_t n = fields(bytes,';',parts,4);
    if (answers->round != ASK_WAYS || n < 3 || !decimal(parts[0],&item) || !decimal(parts[1],&status) || !decimal(parts[2],&value) || status) return;
    if (item == 1 && n == 3 && value >= 2) answers->colors = value;
    if (item == 2 && n == 4 && decimal(parts[3],&height) && value && height) answers->image_pixels = (ArgandCellSize){value,height};
}

void argand_input_sequence(ArgandInputDecoder *decoder, ArgandInputRead *out, ArgandTimeUs now,
                           ArgandInputMode mode, unsigned char final)
{
    out->status = ARGAND_INPUT_DISCARDED;
    const ArgandByteView bytes = {decoder->sequence,decoder->count};
    if (mode == ARGAND_INPUT_CSI && bytes.count && bytes.data[0] == '<') {
        mouse(decoder,(ArgandByteView){bytes.data + 1,bytes.count - 1},final,now,out);
        return;
    }
    if (mode == ARGAND_INPUT_CSI && final == 'O' && !bytes.count) {
        decoder->pressed = 0;
        out->event = (ArgandEvent){.kind=ARGAND_EVENT_HOST_CANCEL,.at=now,.data.reason=ARGAND_CANCEL_FOCUS_LOSS};
        out->status = ARGAND_INPUT_READY;
        return;
    }
    if (mode == ARGAND_INPUT_CSI && final == 'c' && bytes.count && bytes.data[0] == '?') {
        /* A late answer still counts; one nobody asked for does not. */
        if (decoder->attributes != ARGAND_TERMINAL_UNASKED) {
            decoder->attribute_bytes = bytes.count - 1;
            memcpy(decoder->attribute_list,bytes.data + 1,decoder->attribute_bytes);
            decoder->attributes = ARGAND_TERMINAL_ANSWERED;
        }
        return;
    }
    if (mode == ARGAND_INPUT_CSI && final == 'c' && bytes.count && bytes.data[0] == '>') {
        argand_color_version(&decoder->colors,(ArgandByteView){bytes.data + 1,bytes.count - 1});
        return;
    }
    if (mode == ARGAND_INPUT_CSI && final == 'S' && bytes.count && bytes.data[0] == '?') {
        graphics_limit(&decoder->answers,(ArgandByteView){bytes.data + 1,bytes.count - 1});
        return;
    }
    if (mode == ARGAND_INPUT_CSI && final == 'u' && bytes.count && bytes.data[0] == '?') {
        /* What is said of the keys from here on: it is of use when all of them are told, and that they are let go. */
        enum { EVENTS = 2, ALL_KEYS = 8 };
        uint32_t flags;
        if (decoder->keys == ARGAND_INPUT_KEYS_ASKED && decimal((ArgandByteView){bytes.data + 1,bytes.count - 1},&flags))
            decoder->keys = flags & EVENTS && flags & ALL_KEYS ? ARGAND_INPUT_KEYS_COME : ARGAND_INPUT_KEYS_REFUSED;
        return;
    }
    if (mode == ARGAND_INPUT_CSI && final == 'n' && bytes.count == 1 && bytes.data[0] == '0') {
        ++decoder->status_reports;
        return;
    }
    ArgandByteView parts[3] = {{0}};
    const size_t n = fields(bytes,';',parts,3);
    if (!n) return;
    if (decoder->cursor_report && mode == ARGAND_INPUT_CSI && final == 'R' && n == 2) {
        uint32_t row, column;
        if (decimal(parts[0],&row) && decimal(parts[1],&column) && row && column) {
            decoder->cursor_report = false;
            return;
        }
    }
    if (mode == ARGAND_INPUT_CSI && final == 'u') {
        if (decoder->keys == ARGAND_INPUT_KEYS_COME || decoder->options.keyboard == ARGAND_KEYBOARD_KITTY) {
            unicode_key(decoder,parts,n,now,out);
        } else {
            uint32_t scalar, mods;
            ArgandKeyState state;
            if (n <= 2 && decimal(parts[0],&scalar) && modifiers(parts[1],false,&mods,&state))
                xterm_character(decoder,scalar,mods,now,out);
        }
    } else if (mode == ARGAND_INPUT_CSI && final == 't') {
        uint32_t type, rows, columns;
        if (n != 3 || !decimal(parts[0],&type) || !decimal(parts[1],&rows) || !decimal(parts[2],&columns)) return;
        if (type == 6 && decoder->answers.round != ASK_NOTHING && rows && columns && rows <= 4096 && columns <= 4096)
            decoder->answers.cell = (ArgandCellSize){columns,rows};
        if (type != 8) return;
        const ArgandEvent event = {.kind=ARGAND_EVENT_RESIZE,.at=now,.data.resize={columns,rows}};
        if (argand_event_validate(&event) == ARGAND_RESULT_OK) {
            out->event = event;
            out->status = ARGAND_INPUT_READY;
        }
    } else legacy_key(decoder,parts,n,mode,final,now,out);
}
