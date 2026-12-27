/* A value being typed on a row: its text, where the caret is in it, and
 * whether all of it is chosen.
 *
 * Opening a value chooses all of it, so typing replaces it, as typing over a
 * focused row does; an arrow puts the caret in it instead. Nothing typed is
 * dropped without a word: what does not fit is said, and what a row refuses
 * stays in it, still being typed (form_commit). */
#include "studio.h"

#include <stdio.h>
#include <string.h>

/* The start of the character before at, and the end of the one at it. */
static size_t step_back(const char *text, size_t at)
{
    while (at > 0 && ((unsigned char)text[--at] & 0xc0) == 0x80) {}
    return at;
}

static size_t step_on(const char *text, size_t at)
{
    if (text[at]) ++at;
    while (((unsigned char)text[at] & 0xc0) == 0x80) ++at;
    return at;
}

void text_drop_last(char *text)
{
    text[step_back(text, strlen(text))] = 0;
}

void typing_start(Studio *studio, Form *form, const char *text)
{
    snprintf(studio->edit, sizeof studio->edit, "%s", text);
    studio->edit_at = strlen(studio->edit);
    studio->edit_all = studio->edit[0] != 0;
    studio->edit_touched = !studio->edit[0];
    studio->editing = true;
    studio->edit_form = form;
}

/* Cuts the bytes from one place to another, with the caret where they were. */
static void cut(Studio *studio, size_t from, size_t to)
{
    memmove(studio->edit + from, studio->edit + to, strlen(studio->edit + to) + 1);
    studio->edit_at = from;
    studio->edit_all = false;
    studio->edit_touched = true;
}

void typing_take(Studio *studio, const char *bytes, size_t count, bool lines)
{
    if (!studio->editing || !count) return;
    char *text = studio->edit;
    if (studio->edit_all) cut(studio, 0, strlen(text));
    size_t length = strlen(text), left = 0;
    for (size_t i = 0, n; i < count; i += n) {
        for (n = 1; i + n < count && ((unsigned char)bytes[i + n] & 0xc0) == 0x80;) ++n;
        char one = bytes[i];
        const char *from = bytes + i;
        if (one == '\n' && !lines) { one = ' '; from = &one; }
        else if ((unsigned char)one < 0x20 ? one != '\n' : one == 0x7f) continue;
        if (length + n + 1 > sizeof studio->edit) { left = count - i; break; }
        memmove(text + studio->edit_at + n, text + studio->edit_at, length - studio->edit_at + 1);
        memcpy(text + studio->edit_at, from, n);
        studio->edit_at += n;
        length += n;
    }
    studio->edit_touched = true;
    if (left) studio_status(studio, true, "A row holds %zu bytes of text: the last %zu were not taken.", sizeof studio->edit - 1, left);
}

ArgandEvent copying_key(const ArgandEvent *event)
{
    const uint32_t key = event->kind == ARGAND_EVENT_COPY ? 'c' : event->kind == ARGAND_EVENT_CUT ? 'x' : 'a';
    return (ArgandEvent){ARGAND_EVENT_KEY, event->at, {.key = {.key = key, .modifiers = ARGAND_MOD_CONTROL, .state = ARGAND_KEY_PRESS}}};
}

bool field_key(Studio *studio, const ArgandEvent *event, char *text)
{
    const uint32_t code = event->data.key.key;
    if (!(event->data.key.modifiers & ARGAND_MOD_CONTROL) || (code != 'c' && code != 'x' && code != 'u')) return false;
    if (code == 'u' || (studio_copy(studio, text, "what is typed") && code == 'x')) text[0] = 0;
    return true;
}

void field_take(char *text, size_t size, const char *bytes, size_t count)
{
    size_t length = strlen(text);
    for (size_t i = 0, n; i < count; i += n) {
        for (n = 1; i + n < count && ((unsigned char)bytes[i + n] & 0xc0) == 0x80;) ++n;
        if ((unsigned char)bytes[i] < 0x20 || bytes[i] == 0x7f) continue;
        if (length + n + 1 > size) break;
        memcpy(text + length, bytes + i, n);
        length += n;
        text[length] = 0;
    }
}

bool typing_key(Studio *studio, const ArgandEvent *event)
{
    const uint32_t code = event->data.key.key;
    const bool control = (event->data.key.modifiers & ARGAND_MOD_CONTROL) != 0, all = studio->edit_all;
    char *text = studio->edit;
    const size_t length = strlen(text), at = studio->edit_at;
    if (control) {
        if (code == 'a') { studio->edit_all = length > 0; studio->edit_at = length; return true; }
        if (code == 'u') { cut(studio, 0, length); return true; }
        if (code == 'c' || code == 'x') {
            if (studio_copy(studio, text, "what is typed") && code == 'x') cut(studio, 0, length);
            return true;
        }
    }
    switch (code) {
    case ARGAND_KEY_LEFT: studio->edit_at = all ? 0 : step_back(text, at); break;
    case ARGAND_KEY_RIGHT: studio->edit_at = all ? length : step_on(text, at); break;
    case ARGAND_KEY_HOME: studio->edit_at = 0; break;
    case ARGAND_KEY_END: studio->edit_at = length; break;
    case ARGAND_KEY_BACKSPACE: if (all) cut(studio, 0, length); else if (at) cut(studio, step_back(text, at), at); return true;
    case ARGAND_KEY_DELETE: if (all) cut(studio, 0, length); else if (at < length) cut(studio, at, step_on(text, at)); return true;
    default: return false;
    }
    studio->edit_all = false;
    return true;
}

bool studio_copy(Studio *studio, const char *text, const char *what)
{
    if (!text || !text[0]) { studio_status(studio, false, "There is nothing to copy."); return false; }
    if (!argand_kit_app_copy(text, strlen(text))) {
        studio_status(studio, true, "Copying is not possible in this window.");
        return false;
    }
    studio_status(studio, false, "Copied %s.", what);
    return true;
}
