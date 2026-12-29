/* The colour picker: the SDK's (<argand/color_picker.h>) as a sheet over the desk, for the row a colour is in.
 *
 * The picker is the library's: what it draws, what a key or a press does in it, the colours that go with one and the
 * palettes. Here is what Argand Stage adds: each colour goes to the row as it changes, so that the stage beside the sheet
 * shows it; a drag is one step of undo; Escape puts the project back as it was; the palettes of the screens' stories
 * can be given to the screen; and the words are Argand Stage's. */
#include "studio.h"

#include <argand/color_picker.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The picker for the row as it is now: made when there is none, otherwise with other options and the same colour. */
static bool dress(Studio *studio, const ArgandColor *color)
{
    ColorSheet *c = &studio->colors;
    const ArgandPagePalette page = argand_kit_story_page();
    char take[160], bad[256], cannot[96];
    snprintf(take, sizeof take, "Click one for %s.", c->row.label);
    snprintf(bad, sizeof bad, c->hex_only ? "%s takes a colour as #rrggbb." : "%s takes #rrggbb or #rrggbbaa, or a space and its channels: oklch 0.7 0.12 250, hsl 200 0.5 0.6 0.8.", c->row.label);
    snprintf(cannot, sizeof cannot, "is a list of colours, not a story a screen can have. The first %d are.", ARGAND_KIT_STORY_COUNT);
    const char *words[ARGAND_COLOR_WORDS] = {
        [ARGAND_COLOR_WORD_TITLE] = "COLOUR", [ARGAND_COLOR_WORD_SOLID] = "always 1 here: #rrggbb",
        [ARGAND_COLOR_WORD_FEWER] = "this terminal shows fewer colours\nfewer colours here", [ARGAND_COLOR_WORD_NEIGHBORS] = "neighbours\nnear",
        [ARGAND_COLOR_WORD_PALETTES] = "story colours\nstory", [ARGAND_COLOR_WORD_COLORS_OF] = "The colours of", [ARGAND_COLOR_WORD_TAKE] = take,
        [ARGAND_COLOR_WORD_GIVE] = "u: give the screen this story", [ARGAND_COLOR_WORD_GIVEN] = "the story this screen has", [ARGAND_COLOR_WORD_CANNOT_GIVE] = cannot,
        [ARGAND_COLOR_WORD_BAD_COLOR] = bad,
        [ARGAND_COLOR_WORD_HINT_PALETTES] = "up and down: another palette \xc2\xb7 right: its colours \xc2\xb7 u: give the screen it\n"
                                         "up and down: another palette \xc2\xb7 right: its colours\nup and down: another palette",
        [ARGAND_COLOR_WORD_HINT_SWATCHES] = "arrows, then space or a click: take a colour \xc2\xb7 left: the palettes\narrows, then space or a click: take a colour\narrows, then space",
    };
    const ArgandColorPickerOptions options = {
        .page = &page, .palette_sets = ARGAND_COLOR_PICKER_PAGES | ARGAND_COLOR_PICKER_SHIPPED,
        .give = true, .given = (size_t)studio->project.story + 1, .give_sets = ARGAND_COLOR_PICKER_PAGES,
        .gamut = c->gamut == ARGAND_GAMUT_REDUCE_CHROMA ? ARGAND_GAMUT_REDUCE_CHROMA : ARGAND_GAMUT_CLIP,
        .dialog = true, .opaque = c->hex_only, .few_colors = !argand_kit_app_truecolor(), .title = c->row.label, .words = words};
    return (c->picker ? argand_color_picker_configure(c->picker, &options) : argand_color_picker_create(NULL, &options, *color, &c->picker)) == ARGAND_RESULT_OK;
}

/* The colour the row has; false where it has none. One written in digits is in OKLCH here. */
static bool row_color(Studio *studio, ArgandColor *out, bool *digits)
{
    ColorSheet *c = &studio->colors;
    char *value = form_value(studio, &c->row);
    const bool there = value && color_read(value, out, &c->gamut, digits);
    free(value);
    ArgandColor lch;
    if (there && *digits && argand_color_convert(*out, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &lch) == ARGAND_RESULT_OK) *out = lch;
    return there;
}

/* The picker's colour as the row has it: malloc'd. */
static char *written(const ColorSheet *c, int gamut)
{
    const ArgandColor color = argand_color_picker_color(c->picker);
    return color_write(color, c->hex_only ? -1 : (int)color.space, c->hex_only ? -1 : gamut);
}

/* The colour goes to the row; where the row does not take it, the status line says why. A row of digits has the same
 * ones for a colour in another space, which is no change. */
static void put(Studio *studio)
{
    ColorSheet *c = &studio->colors;
    char *json = written(c, c->gamut), *now = c->hex_only ? form_value(studio, &c->row) : NULL;
    if (json && !(now && !strcmp(json, now))) (void)form_set(studio, &c->row, json);
    free(now);
    free(json);
}

/* Closes the picker on the colour it has, and says what the row holds now when that is another one. */
static void keep(Studio *studio)
{
    ColorSheet *c = &studio->colors;
    c->close = true;
    if (edits_at(studio, c->mark)) return;
    /* The screen has another story and the colour is as it was: what was said of the story stays. */
    char *value = form_value(studio, &c->row);
    const bool same = value && c->before ? !strcmp(value, c->before) : value == c->before;
    free(value);
    if (same) return;
    char words[160] = "";
    char *json = written(c, -1);
    color_words(json, words, sizeof words);
    free(json);
    if (words[0]) studio_status(studio, false, c->row.keyed ? "%s is %s at the playhead. Ctrl+Z goes back." : "%s is %s now. Ctrl+Z goes back.", c->row.label, words);
}

ArgandResult colors_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    ColorSheet *c = &((Studio *)state)->colors;
    const int w = (int)assigned.columns, h = (int)assigned.rows;
    ++c->paints;
    /* Over the desk, so that the stage to the right of it shows the colour as it changes. The last row of the window is
     * the status line's, where a refusal is said. */
    const int bw = w >= 160 ? 96 : w >= 80 ? 78 : w - 2, bh = h >= 48 ? 33 : h >= 32 ? 28 : h > 24 ? 24 : h - 1;
    const int bx = w >= 110 ? 1 : (w - bw) / 2, by = h >= 32 ? 2 : h > 24 ? (h - bh) / 2 : 0;
    if (!c->picker || bw < 1 || bh < 1) return ARGAND_RESULT_OK;
    const ArgandPagePalette page = argand_kit_story_page();
    const ArgandResult result = argand_color_picker_set_page(c->picker, &page);
    return result != ARGAND_RESULT_OK ? result : argand_color_picker_paint(c->picker, paint, (ArgandCellRect){{bx, by}, {(uint32_t)bw, (uint32_t)bh}}, true);
}

void colors_undo(Studio *studio, bool redo)
{
    ColorSheet *c = &studio->colors;
    if (!redo && edits_at(studio, c->mark)) { studio_status(studio, false, "The colour is as it was when the picker opened."); return; }
    studio_undo(studio, redo);
    ArgandColor color;
    bool digits;
    if (row_color(studio, &color, &digits)) (void)(digits ? argand_color_picker_set_color : argand_color_picker_restore)(c->picker, color);
    (void)dress(studio, NULL);
}

/* The keys that are Argand Stage's here too. */
static bool own_key(Studio *studio, const ArgandKeyInput *key)
{
    if (!(key->modifiers & ARGAND_MOD_CONTROL) || argand_color_picker_typing(studio->colors.picker, NULL)) return false;
    if (key->key == 'z' || key->key == 'y') colors_undo(studio, key->key == 'y');
    else if (key->key == 'q') (void)studio_leave(studio, LEAVE_QUIT, 0, NULL, NULL, false);
    else if (key->key == 's') studio_save(studio);
    else return false;
    return true;
}

static void follow(Studio *studio, const ArgandColorPickerReply *answer, bool typing)
{
    ColorSheet *c = &studio->colors;
    const uint32_t changes = answer->changes;
    if (changes & ARGAND_COLOR_PICKER_LEFT) { edits_back(studio, c->mark); c->close = true; return; }
    if (changes & ARGAND_COLOR_PICKER_HELD) edits_hold(studio);
    if (changes & ARGAND_COLOR_PICKER_CHANGED) put(studio);
    if (changes & ARGAND_COLOR_PICKER_RELEASED) edits_release(studio);
    char text[200];
    snprintf(text, sizeof text, "%.*s", (int)answer->text.count, answer->text.count ? answer->text.data : "");
    if (changes & ARGAND_COLOR_PICKER_REFUSED) {
        if (answer->refused == ARGAND_COLOR_WORD_SOLID) studio_status(studio, false, "%s is written #rrggbb, which has no alpha.", c->row.label);
        else studio_status(studio, answer->refused != ARGAND_COLOR_WORD_CANNOT_GIVE, "%s", text);
    }
    if (changes & ARGAND_COLOR_PICKER_COPIED) (void)studio_copy(studio, text, typing ? "what is typed" : text);
    if (changes & ARGAND_COLOR_PICKER_GIVEN) { studio_take_story(studio, (int)answer->palette); (void)dress(studio, NULL); }
    /* Why what was typed is not taken stays to be read. */
    if (changes & ARGAND_COLOR_PICKER_KEPT) { if (changes & ARGAND_COLOR_PICKER_REFUSED) c->close = true; else keep(studio); }
}

ArgandResult colors_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Studio *studio = state;
    ColorSheet *c = &studio->colors;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET || !c->picker) return ARGAND_RESULT_OK;
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    if (argand_kit_key_pastes(event)) return ARGAND_RESULT_OK;     /* left to the host, which pastes */
    if (argand_kit_event_asks(event)) { reply->consume = argand_color_picker_typing(c->picker, NULL); return ARGAND_RESULT_OK; }
    if (event->kind == ARGAND_EVENT_SELECT_ALL) return ARGAND_RESULT_OK;
    const ArgandEvent chord = argand_kit_event_copies(event) ? copying_key(event) : *event;
    event = &chord;
    reply->consume = true;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && own_key(studio, &event->data.key)) return ARGAND_RESULT_OK;
    ArgandCellPoint at = {0, 0};
    const bool positioned = argand_event_local_position(context, &at), typing = argand_color_picker_typing(c->picker, NULL);
    ArgandColorPickerReply answer;
    const ArgandResult result = argand_color_picker_event(c->picker, event, positioned ? &at : NULL, &answer);
    if (result != ARGAND_RESULT_OK) return result;
    if (!answer.paint) reply->invalidate = ARGAND_INVALIDATE_NONE;
    /* A key whose character is wanted comes again as text; the rest ends here: the sheet stands over everything. */
    if (event->kind == ARGAND_EVENT_KEY) reply->consume = answer.consume;
    reply->capture = answer.capture;
    follow(studio, &answer, typing);
    return ARGAND_RESULT_OK;
}

void colors_open(Studio *studio, const Row *row)
{
    ColorSheet *c = &studio->colors;
    edits_release(studio);
    colors_free(c);
    c->row = *row;
    c->hex_only = row->screen || (row->field && row->field->hex_only);
    c->gamut = -1;
    c->close = false;
    c->before = form_value(studio, row);
    ArgandColor color = {.space = ARGAND_COLOR_OKLCH, .channel = {1, 0, 0, 0}, .alpha = 1};
    bool digits;
    const bool had = row_color(studio, &color, &digits);
    if (!dress(studio, &color)) { studio_status(studio, true, "There is no room in memory for the colour picker."); return; }
    if (!had) (void)argand_color_picker_set_before(c->picker, NULL);
    /* The list of palettes begins at the screen's own story. */
    (void)argand_color_picker_show_palette(c->picker, (size_t)studio->project.story);
    c->mark = edits_mark(studio);
    c->want = true;
}

void colors_free(ColorSheet *c)
{
    free(c->mark);
    free(c->before);
    argand_color_picker_destroy(c->picker);
    c->picker = NULL;
    c->mark = c->before = NULL;
}
