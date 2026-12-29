/* Forms: every option of the selection as a field with an editor that fits
 * its type, generated from the vocabulary the scene describes.
 *
 * The desk shows the options that matter most for the selected piece (the
 * ones set, and the basics and data); the All options sheet shows every
 * option, the common element ones too, grouped in layers. Numbers scrub,
 * step and take typed values; toggles flip; choices, resources and named
 * formulas open a picker; colours open the colour picker and take an
 * exact value; groups and tuples fold; lists add, move and remove rows.
 * Nobody types JSON: what is typed is a number, a colour or text. */
#include "studio.h"

#include <argand/pattern_material.h>
#include <argand/tdf.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HIT_FORM = 100 };
/* The path of the desk's row that takes a picture's file; a model's row has none. */
#define PICTURE_ROW "/picture-file"
enum { SUB_BODY, SUB_KEY, SUB_ADD, SUB_UP, SUB_DOWN, SUB_REMOVE, SUB_ALL, SUB_WAVE, SUB_TRACK, SUB_COLOR, SUB_BACK, SUB_DATA };

/* A number that oscillates: the scene's {"wave": ...} leaf, as fields. */
static char *wave_shapes[] = {"sine", "triangle", "saw", "square"};
static Field wave_fields[] = {
    {.name = "shape", .help = "sine starts at min; triangle, saw (rising) and square.", .kind = FIELD_CHOICE, .choices = wave_shapes, .choice_count = 4, .fallback = "\"sine\""},
    {.name = "periodUs", .help = "One cycle, in seconds.", .kind = FIELD_INTEGER, .bounded = true, .minimum = 1000, .maximum = 3600000000.0},
    {.name = "min", .help = "The low value.", .kind = FIELD_NUMBER, .fallback = "0"},
    {.name = "max", .help = "The high value.", .kind = FIELD_NUMBER, .fallback = "1"},
    {.name = "phase", .help = "Where in the cycle it starts, in turns (0 to 1).", .kind = FIELD_NUMBER, .bounded = true, .minimum = 0, .maximum = 1, .fallback = "0"},
};
static Field wave_field = {.name = "wave", .help = "A number that oscillates over time.", .kind = FIELD_OBJECT, .fields = wave_fields, .field_count = 5};

const char *const layer_names[LAYER_COUNT] = {"Basics", "Layout", "Style", "Motion", "Data", "Interaction"};
static const char *const geometry_names[4] = {"x", "y", "width", "height"};
static Field geometry_fields[4] = {
    {.name = "x", .help = "The column of the piece's left edge on the screen.", .kind = FIELD_INTEGER},
    {.name = "y", .help = "The row of the piece's top edge on the screen.", .kind = FIELD_INTEGER},
    {.name = "width", .help = "How many columns the piece takes.", .kind = FIELD_INTEGER},
    {.name = "height", .help = "How many rows the piece takes.", .kind = FIELD_INTEGER},
};

/* ---- what a piece does when the screen runs -------------------------- */

static char *feed_sources[] = {"walk", "series", "bars", "clock", "counter", "cycle", "log", "messages", "follow"};
static char *status_modes[] = {"fade", "static", "horizontal", "vertical", "pop", "horizontal-fade", "vertical-fade"};
static char *feed_restarts[] = {"false", "true", "change"};
static const char *const feed_restart_help[] = {"It plays once, when it appears.", "It plays again at every write, changed or not.",
                                                "It plays again only when the value has changed."};
static Field feed_members[] = {
    {.name = "target", .help = "The element it writes: this piece or one of its parts.", .kind = FIELD_ELEMENT},
    {.name = "field", .help = "The option it writes: value, data, text, entries, messages, label...", .kind = FIELD_STRING},
    {.name = "source", .help = "walk, series (plot data), bars, clock, counter, cycle, log (list entries), messages, follow (a list's selection or a checkbox).",
     .kind = FIELD_CHOICE, .choices = feed_sources, .choice_count = 9, .fallback = "\"walk\""},
    {.name = "min", .help = "The low end of the numbers.", .kind = FIELD_NUMBER, .fallback = "0"},
    {.name = "max", .help = "The high end of the numbers.", .kind = FIELD_NUMBER, .fallback = "100"},
    {.name = "step", .help = "How far a walk moves at most, or what a counter adds.", .kind = FIELD_NUMBER, .fallback = "1"},
    {.name = "intervalUs", .help = "How often it writes, in seconds.", .kind = FIELD_INTEGER, .bounded = true, .minimum = 16000, .maximum = 3600000000.0, .fallback = "500000"},
    {.name = "count", .help = "Points of a series, bars, or lines of a log.", .kind = FIELD_INTEGER, .bounded = true, .minimum = 1, .maximum = 128, .fallback = "24"},
    {.name = "round", .help = "Whole numbers only.", .kind = FIELD_BOOLEAN, .fallback = "false"},
    {.name = "restart", .help = "When a text effect plays its entrance again: true at every write, change only when the value has changed. With false it plays once.",
     .kind = FIELD_CHOICE, .choices = feed_restarts, .choice_count = 3, .flags = true, .fallback = "false"},
    {.name = "lines", .help = "Text for cycle, messages and follow; templates for log, where each # becomes a number.", .kind = FIELD_STRING, .list = true, .max_items = 32},
    {.name = "colors", .help = "Colours for bars, in turn.", .kind = FIELD_COLOR, .hex_only = true, .list = true, .max_items = 32},
    {.name = "format", .help = "How a clock reads, as strftime: %H:%M:%S.", .kind = FIELD_STRING, .fallback = "\"%H:%M:%S\""},
    {.name = "member", .help = "The member of each log entry the line goes in.", .kind = FIELD_STRING, .fallback = "\"label\""},
    {.name = "mode", .help = "How a message arrives.", .kind = FIELD_CHOICE, .choices = status_modes, .choice_count = 7, .fallback = "\"fade\""},
    {.name = "from", .help = "For follow: the list whose selection picks the line. For log: the prompt or editor whose text filters it.", .kind = FIELD_ELEMENT},
    {.name = "seed", .help = "Starts the numbers somewhere else.", .kind = FIELD_INTEGER, .bounded = true, .minimum = 0, .maximum = 4294967295.0},
};
/* Every event an element raises: the seven control events of
 * argand_scene_dispatch, and the prompt's input-effect records (with "effects"
 * on). test/run.py checks this list against the SDK's sources. */
static char *rule_events[] = {"activated", "choice-changed", "checkbox-changed", "item-changed", "editor-submitted", "editor-changed",
                              "scroll-changed", "input-effect", "color-changed", "color-kept", "color-left", "color-copied", "palette-given"};
static const char *const rule_event_help[] = {
    "A button, item or notification action is pressed.", "A choice list, radio group or select changes.", "A checkbox is checked or cleared.",
    "A list item is chosen.", "Enter in an editor or prompt that submits.", "The text of an editor or prompt changes.",
    "A scrollbar or scroll view moves.", "Each character typed, pasted, drafted or deleted in a prompt with effects on: typing can drive particles.",
    "A color picker's color changes.", "Enter keeps the color of a picker.", "Escape leaves a picker, with the color put back.", "A color is copied from a picker.",
    "A palette is given from a picker: event-text is its name."};
static char *rule_actions[] = {"set", "show", "hide", "focus"};
static char *rule_sources[] = {"typed", "event-value", "event-text", "event-time"};
static Field rule_members[] = {
    {.name = "when", .help = "What happens: a press, a change, a submitted line, a typed character (input-effect)...", .kind = FIELD_CHOICE, .choices = rule_events, .choice_count = 13, .fallback = "\"activated\""},
    {.name = "source", .help = "Whose event: this piece, or one of its parts.", .kind = FIELD_ELEMENT},
    {.name = "do", .help = "set an option, show a hidden part, hide an element, or move focus.", .kind = FIELD_CHOICE, .choices = rule_actions, .choice_count = 4, .fallback = "\"set\""},
    {.name = "target", .help = "The element it acts on.", .kind = FIELD_ELEMENT},
    {.name = "field", .help = "For set: any option of the target, the ones inside another too.", .kind = FIELD_MEMBER},
    {.name = "value", .help = "For set, when from is typed: a number, true or false, or text.", .kind = FIELD_STRING},
    {.name = "from", .help = "For set: the typed value, the event's value (a typed character's serial...), its text (a color's #rrggbb, a palette's name), or the time of the event in microseconds.",
     .kind = FIELD_CHOICE, .choices = rule_sources, .choice_count = 4, .fallback = "\"typed\""},
};
static Field data_fields[] = {
    {.name = "feeds", .help = "Live data written into this piece while the screen runs, in Argand Stage and the exported program.",
     .kind = FIELD_OBJECT, .list = true, .max_items = 32, .fields = feed_members, .field_count = 17},
    {.name = "rules", .help = "What happens when the person uses this piece: compiled to scene triggers.",
     .kind = FIELD_OBJECT, .list = true, .max_items = 32, .fields = rule_members, .field_count = 7},
    {.name = "hidden", .help = "Parts that start hidden, for a rule to show.", .kind = FIELD_ELEMENT, .list = true, .max_items = 12},
};
const Field *studio_data_field(const char *name)
{
    for (size_t k = 0; k < sizeof data_fields / sizeof data_fields[0]; ++k)
        if (!strcmp(data_fields[k].name, name)) return &data_fields[k];
    return NULL;
}

static bool building_data;      /* rows being built edit the piece's data */
static bool building_resource;  /* rows being built edit one of the screen's resources */
static const char *building_op; /* the op whose fields are being built, for the rules of what it takes together */
/* The piece that follows its component whose fields are being built, and the id of the part they are of. */
static const Piece *building_placed;
static char building_part[64];
static char relation_note[300]; /* what the last change cleared */

int form_hit(void) { return HIT_FORM; }
Form *form_of(Studio *studio, int data) { return (data >> 24) == 1 ? &studio->options : &studio->desk; }

/* ---- what a field is ------------------------------------------------- */

static bool named(const char *name, const char *const *names)
{
    for (; *names; ++names)
        if (!strcmp(name, *names)) return true;
    return false;
}

int field_layer(const Field *field)
{
    static const char *const basics[] = {"text", "label", "value", "title", "message", "kind", "face", "draw", "prefix", "glyph",
                                         "dismissLabel", "provider", "mesh", "art", "notification", "lines", NULL};
    static const char *const layout[] = {"padding", "preferred", "width", "gap", "item", "items", "horizontal", "vertical", "align",
                                         "wrap", "bounds", "columns", "rows", "layout", "position", "insets", "region", "floating",
                                         "dock", "dockExtent", "mode", "side", "inset", "top", "control", "minRows", "maxRows",
                                         "extraRows", "sizeByTextRows", "overhangRows", "visibleRows", "raster", "cardClip",
                                         "transform", "direction", "tabStop", "ellipsis", "flow", "center", "scrollColumns",
                                         "scrollRows", "requested", "size", "messageRows", "margin", "maximum", "reversed",
                                         "vertical", "offset", "unit", "show", "gutter", NULL};
    static const char *const style[] = {"foreground", "background", "fill", "border", "borderInk", "glyphs", "style", "filled",
                                        "remaining", "thumb", "track", "tint", "wire", "ink", "scrim", "mix", "fillMix", "material", "ownColors",
                                        "ascii", "framed", "ramp", "sample", "sampling", "composite", "light", "paint", "marks",
                                        "textInk", "prefixInk", "textScrim", "textMix", "selection", "caret", "action", "actionBorder",
                                        "actionUsed", "node", "pinned", "edge", "selected", "stroke", "shade", "subcells", "inkAlpha",
                                        "paintHook", "palette", "colors", "texture", "textureSampling", "meshSampling", "edgeTag",
                                        "frames", "sequence", "thumbGlyph", "trackGlyph", "focusedThumbGlyph", "focusedTrackGlyph",
                                        "newline", "spans", "gamut", NULL};
    static const char *const motion[] = {"effect", "pattern", "motion", "clock", "emitter", "schedule", "settle", "expiresAt", "lasts",
                                         "speedX", "speedY", "easing", "azimuth", "elevation", "distance", "turnPerSecond", "camera",
                                         "projection", "view", "fieldOfView", "orthographic", "customCamera", "focus", "rig", "flight",
                                         "pose", NULL};
    static const char *const data[] = {"data", "entries", "nodes", "edges", "labels", "content", "viewport", "meshes", "layers",
                                       "points", "lines", "messages", "controls", "actions", "source", "cells", "words", "obj",
                                       "triangles", "surfaces", "thickness", "flows", "sinks", "bodies", "emitters", "backdrop",
                                       "draws", "paints", "overlays", "environment", "series", "ansi", "ansiBase64", NULL};
    static const char *const interaction[] = {"enabled", "focusable", "hitTestable", "role", "keys", "readOnly", "submitOnEnter",
                                              "scrollKeys", "dismissible", "draggable", "resizable", "followCaret", "showCaret",
                                              "dismissOnAction", "checked", "modal", "effects", "draft", "hovered",
                                              "shownWhen", "shownAfterUs", "hiddenSpace", "enter", "leave", NULL};
    const char *name = field->name;
    /* "selected" is an index on a list and a colour on a graph. */
    if (!strcmp(name, "selected") || !strcmp(name, "node")) return field->kind == FIELD_COLOR ? LAYER_STYLE : LAYER_INTERACTION;
    if (named(name, basics)) return LAYER_BASICS;
    if (named(name, interaction)) return LAYER_INTERACTION;
    if (named(name, data)) return LAYER_DATA;
    if (named(name, motion)) return LAYER_MOTION;
    if (named(name, layout)) return LAYER_LAYOUT;
    if (named(name, style)) return LAYER_STYLE;
    const size_t n = strlen(name);
    if (n > 2 && !strcmp(name + n - 2, "Us")) return LAYER_MOTION;
    if (field->kind == FIELD_COLOR || field->kind == FIELD_GLYPH) return LAYER_STYLE;
    if (field->list) return LAYER_DATA;
    return LAYER_BASICS;
}

static void number_text(double value, char *out, size_t capacity) { sj_number_text(value, out, capacity); }

void field_describe(const Field *field, char *out, size_t capacity)
{
    char lo[32], hi[32];
    (field_seconds(field) ? seconds_text : number_text)(field->minimum, lo, sizeof lo);
    (field_seconds(field) ? seconds_text : number_text)(field->maximum, hi, sizeof hi);
    if (field->help[0]) {
        snprintf(out, capacity, "%s", field->help);
        /* A closed set is listed, unless the help already names every value or the choice speaks for itself. */
        bool named_all = true;
        for (int i = 0; field->kind == FIELD_CHOICE && i < field->choice_count && named_all; ++i) named_all = strstr(field->help, field->choices[i]) != NULL;
        if (field->kind == FIELD_CHOICE && !named_all && !field->unlisted && field->choice_count) {
            size_t used = strlen(out);
            used += (size_t)snprintf(out + used, capacity > used ? capacity - used : 0, "%sOne of ", out[0] && out[used - 1] != ' ' ? " " : "");
            for (int i = 0; i < field->choice_count && used + 2 < capacity; ++i)
                used += (size_t)snprintf(out + used, capacity - used, "%s%s", i ? ", " : "", field->choices[i]);
            if (used + 2 < capacity) snprintf(out + used, capacity - used, ".");
        }
    }
    else if (field->list) snprintf(out, capacity, "A list of %s.", field->kind == FIELD_OBJECT ? "rows, each a group of options" :
                                                                  field->kind == FIELD_TUPLE ? "rows of numbers" :
                                                                  field->kind == FIELD_COLOR ? "colours" : field->kind == FIELD_GLYPH ? "glyphs" : "values");
    else switch (field->kind) {
    case FIELD_NUMBER:
        if (field->bounded) snprintf(out, capacity, "A number from %s to %s.", lo, hi);
        else snprintf(out, capacity, "A number.");
        break;
    case FIELD_INTEGER:
        if (field_seconds(field)) snprintf(out, capacity, "A time in seconds.");
        else if (field->bounded && field->maximum < 1e9) snprintf(out, capacity, "A whole number from %s to %s.", lo, hi);
        else snprintf(out, capacity, "A whole number.");
        break;
    case FIELD_BOOLEAN: snprintf(out, capacity, "On or off."); break;
    case FIELD_STRING: snprintf(out, capacity, "Text."); break;
    case FIELD_CHOICE: {
        size_t used = (size_t)snprintf(out, capacity, "One of ");
        for (int i = 0; i < field->choice_count && used + 2 < capacity; ++i)
            used += (size_t)snprintf(out + used, capacity - used, "%s%s", i ? ", " : "", field->choices[i]);
        if (used + 2 < capacity) snprintf(out + used, capacity - used, ".");
        break;
    }
    case FIELD_COLOR:
        snprintf(out, capacity, field->hex_only ? "A colour, kept as #rrggbb. Enter opens the colour picker."
                                                : "A colour in any of seven spaces, with alpha. Enter opens the colour picker; or type #rrggbb, or #oklch 0.7 0.12 250.");
        break;
    case FIELD_MEMBER: snprintf(out, capacity, "An option of the target, picked from its list."); break;
    case FIELD_NAMED: snprintf(out, capacity, "One of what the screen holds, picked from its list."); break;
    case FIELD_GLYPH: snprintf(out, capacity, "One character cell."); break;
    case FIELD_OBJECT: snprintf(out, capacity, "A group of %d options.", field->field_count); break;
    case FIELD_TUPLE: {
        size_t used = (size_t)snprintf(out, capacity, "%d values: ", field->field_count);
        for (int i = 0; i < field->field_count && used + 2 < capacity; ++i) {
            char name[64];
            field_label(&field->fields[i], name, sizeof name);
            used += (size_t)snprintf(out + used, capacity - used, "%s%s", i ? ", " : "", name);
        }
        break;
    }
    case FIELD_RESOURCE: snprintf(out, capacity, "A %s this piece uses.", field->choice_count ? field->choices[0] : "resource"); break;
    case FIELD_CALLBACK: snprintf(out, capacity, "A named formula of kind %s, registered by the program.", field->choice_count ? field->choices[0] : "any"); break;
    case FIELD_ELEMENT: snprintf(out, capacity, "Another piece on the screen."); break;
    case FIELD_PATH: snprintf(out, capacity, "A value path beginning with /."); break;
    case FIELD_MAP: snprintf(out, capacity, "Names with their numbers: level 0.5, tint 1 0.3 0.2."); break;
    default: snprintf(out, capacity, "A value."); break;
    }
    if (field->fallback[0] && strlen(out) + 16 < capacity) {
        char text[64];
        double us;
        if (field_seconds(field) && sj_number(field->fallback, &us)) {
            seconds_text(us, text, sizeof text - 2);
            strcat(text, " s");
        } else if (!sj_string(field->fallback, text, sizeof text)) snprintf(text, sizeof text, "%s", field->fallback);
        snprintf(out + strlen(out), capacity - strlen(out), " Default %s.", text);
    }
}

/* A choice's value as JSON: its name as text, or false and true where the field takes those; malloc'd. */
static char *choice_json(const Field *field, int i)
{
    const char *name = field->choices[i];
    return field->flags && (!strcmp(name, "true") || !strcmp(name, "false")) ? sj_dup(name) : sj_quote(name);
}

/* The name of the choice a value holds; the stock one for none. */
static void choice_text(const Field *field, const char *value, char *out, size_t capacity)
{
    out[0] = 0;
    if (value && !sj_string(value, out, capacity)) snprintf(out, capacity, "%s", field->flags ? value : "");
    else if (!value && field->flags) snprintf(out, capacity, "%s", field->fallback);
}

bool field_editable(const Field *field, char *why, size_t capacity)
{
    switch (field->kind) {
    case FIELD_NUMBER: case FIELD_INTEGER: case FIELD_BOOLEAN: case FIELD_STRING: case FIELD_COLOR: case FIELD_GLYPH:
    case FIELD_RESOURCE: case FIELD_CALLBACK: case FIELD_ELEMENT: case FIELD_PATH: case FIELD_MEMBER: case FIELD_NAMED:
        return true;
    case FIELD_MAP:      /* What is kept by name is numbers. */
        if (field->field_count == 1 && field->fields[0].kind == FIELD_JSON) return true;
        snprintf(why, capacity, "%s: a map of something other than numbers", field->name);
        return false;
    case FIELD_CHOICE:
        if (field->choice_count > 0) return true;
        snprintf(why, capacity, "%s: a choice with no names", field->name);
        return false;
    case FIELD_OBJECT: case FIELD_TUPLE:
        if (!field->field_count) { snprintf(why, capacity, "%s: a %s with no members", field->name, field->type); return false; }
        for (int i = 0; i < field->field_count; ++i)
            if (!field_editable(&field->fields[i], why, capacity)) {
                char inner[200];
                snprintf(inner, sizeof inner, "%s", why);
                snprintf(why, capacity, "%s.%s", field->name, inner);
                return false;
            }
        return true;
    default:
        snprintf(why, capacity, "%s: no editor for type %s", field->name, field->type);
        return false;
    }
}

/* ---- the target ------------------------------------------------------ */

char **desk_target(Studio *studio, const Op **op)
{
    if (studio->resource >= 0 && studio->resource < studio->project.command_count) {
        char name[32];
        command_op_id(studio->project.commands[studio->resource], name, sizeof name, NULL, 0);
        if (op) *op = vocab_op(name);
        return &studio->project.commands[studio->resource];
    }
    Piece *piece = &studio->project.pieces[studio->selected];
    if (studio->part >= 0 && studio->part < piece->part_count) {
        char *name = sj_get(piece->parts[studio->part], "op"), text[32] = "";
        if (name) sj_string(name, text, sizeof text);
        free(name);
        if (op) *op = vocab_op(text);
        return &piece->parts[studio->part];
    }
    if (op) *op = vocab_op(piece->op);
    return &piece->fields;
}

static const char *target_text(const Studio *studio)
{
    if (studio->resource >= 0 && studio->resource < studio->project.command_count) return studio->project.commands[studio->resource];
    if (studio->selected < 0 || studio->selected >= studio->project.count) return "{}";
    return *desk_target((Studio *)studio, NULL);
}

static bool is_track(const char *value)
{
    return value && strstr(value, "\"track\"") && strstr(value, "\"expression\"");
}

static bool is_expression(const char *value)
{
    return value && value[0] == '{' && strstr(value, "\"expression\"");
}

/* ---- building -------------------------------------------------------- */

static bool form_open(const Form *form, const char *path)
{
    bool listed = false;
    for (int i = 0; i < form->open_count && !listed; ++i) listed = !strcmp(form->open[i], path);
    return form->all ? !listed : listed;
}

/* Whether a value is one of the shared data, and whether a row can take one: an option of a piece, in a project that has
 * more than one screen or data its screens share. */
static bool is_given(const char *value)
{
    Given given;
    return value && value[0] == '{' && given_read(value, &given);
}

static bool takes_data(const Studio *studio, const Row *row)
{
    static const char *const kinds[] = {"number", "text", "yes-no", "one-of", "numbers", "table"};
    if (!project_is_wide(&studio->project) || (row->kind != ROW_VALUE && row->kind != ROW_LIST) || row->data || row->resource || row->geometry || row->screen ||
        row->special || row->keyed || strstr(row->path, ".expression.") || !row->field) return false;
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; ++i) if (given_fits(row->field, kinds[i])) return true;
    return false;
}

static void toggle_open(Form *form, const char *path)
{
    for (int i = 0; i < form->open_count; ++i)
        if (!strcmp(form->open[i], path)) {
            memmove(&form->open[i], &form->open[i + 1], (size_t)(form->open_count - i - 1) * sizeof form->open[0]);
            --form->open_count;
            return;
        }
    if (form->open_count < FORM_OPEN) snprintf(form->open[form->open_count++], sizeof form->open[0], "%s", path);
}

static int page_of(const Form *form, const char *path)
{
    for (int i = 0; i < form->page_count; ++i)
        if (!strcmp(form->page_path[i], path)) return form->page_at[i];
    return 0;
}

static void set_page(Form *form, const char *path, int at)
{
    for (int i = 0; i < form->page_count; ++i)
        if (!strcmp(form->page_path[i], path)) { form->page_at[i] = at; return; }
    if (form->page_count == FORM_PAGES) form->page_count = 0;
    snprintf(form->page_path[form->page_count], sizeof form->page_path[0], "%s", path);
    form->page_at[form->page_count++] = at;
}

static Row *add_row(Form *form, RowKind kind, const char *path, const char *label, int depth)
{
    if (form->count >= ROWS_MAX) return NULL;
    Row *row = &form->rows[form->count++];
    memset(row, 0, sizeof *row);
    row->data = building_data;
    row->resource = building_resource;
    row->kind = kind;
    row->depth = depth;
    row->item = -1;
    /* The path may be one this form already holds, so it is moved, not printed. */
    size_t path_length = strlen(path);
    if (path_length >= sizeof row->path) path_length = sizeof row->path - 1;
    memmove(row->path, path, path_length);
    row->path[path_length] = 0;
    snprintf(row->label, sizeof row->label, "%s", label);
    return row;
}

static int array_length(const char *json)
{
    if (!json || json[0] != '[') return 0;
    int n = 0;
    for (;; ++n) {
        char path[16];
        snprintf(path, sizeof path, "%d", n);
        char *item = sj_get(json, path);
        if (!item) return n;
        free(item);
    }
}

static void add_field(Studio *studio, Form *form, const char *target, const Field *field, const char *path, const char *label, int depth,
                      const Field *tuple, const char *tuple_path);

/* How solid a colour is: under it whether it is folded open or not, and for one written #rrggbb too. */
static void alpha_row(Form *form, const char *value, const char *path, int depth, bool brief, bool keyed)
{
    char sub[112];
    ArgandColor color;
    if (!keyed && !color_read(value, &color, NULL, NULL)) return;
    snprintf(sub, sizeof sub, "%s.alpha", path);
    Row *row = add_row(form, ROW_VALUE, sub, "alpha", depth);
    if (!row) return;
    row->special = SPECIAL_ALPHA;
    row->field = color_alpha_field();
    row->value_kind = FIELD_NUMBER;
    row->brief = brief;
    row->keyed = keyed;
    char *member = value[0] == '{' ? sj_get(value, "alpha") : NULL;
    row->set = member != NULL || value[0] != '{';
    free(member);
    snprintf(row->color_path, sizeof row->color_path, "%s", path);
}

/* The parts of a colour, under it: its space, its alpha, and in a space other than hex its channels and gamut policy. */
static void color_rows(Form *form, const char *value, const Field *field, const char *path, int depth)
{
    ArgandColor color;
    bool hex = true;
    if (!value || !color_read(value, &color, NULL, &hex)) hex = true;
    Row *row = add_row(form, ROW_VALUE, path, "space", depth);
    if (!row) return;
    row->special = SPECIAL_SPACE;
    row->field = color_space_field(field);
    row->value_kind = FIELD_CHOICE;
    row->set = value != NULL;
    snprintf(row->color_path, sizeof row->color_path, "%s", path);
    for (int k = 0; !hex && k < color_channel_count(color.space); ++k) {
        char sub[112];
        snprintf(sub, sizeof sub, "%s.channels.%d", path, k);
        const Field *channel = color_channel_field(color.space, k);
        row = add_row(form, ROW_VALUE, sub, channel->name, depth);
        if (!row) return;
        row->special = SPECIAL_CHANNEL;
        row->field = channel;
        row->value_kind = FIELD_NUMBER;
        row->set = true;
        snprintf(row->color_path, sizeof row->color_path, "%s", path);
    }
    if (value && !field->hex_only) alpha_row(form, value, path, depth, false, false);
    if (hex || field->parts_only) return;
    char sub[112];
    snprintf(sub, sizeof sub, "%s.gamut", path);
    row = add_row(form, ROW_VALUE, sub, "gamut", depth);
    if (!row) return;
    row->special = SPECIAL_GAMUT;
    row->field = color_gamut_field();
    row->value_kind = FIELD_CHOICE;
    char *member = sj_get(value, "gamut");
    row->set = member != NULL;
    free(member);
    snprintf(row->color_path, sizeof row->color_path, "%s", path);
}

/* The members of an object or the positions of a tuple, under path. */
static void add_members(Studio *studio, Form *form, const char *target, const Field *field, const char *path, int depth)
{
    for (int i = 0; i < field->field_count; ++i) {
        char member[112];
        if (field->kind == FIELD_TUPLE) snprintf(member, sizeof member, "%s.%d", path, i);
        else snprintf(member, sizeof member, "%s.%s", path, field->fields[i].name);
        add_field(studio, form, target, &field->fields[i], member, NULL, depth,
                  field->kind == FIELD_TUPLE ? field : NULL, field->kind == FIELD_TUPLE ? path : NULL);
    }
}

/* A field as rows: a value, a folding group, or a list of rows. With no label it is called what its name says in words. */
static void add_field(Studio *studio, Form *form, const char *target, const Field *field, const char *path, const char *label, int depth,
                      const Field *tuple, const char *tuple_path)
{
    char name_in_words[44];
    if (!label) {
        field_label(field, name_in_words, sizeof name_in_words);
        label = name_in_words;
    }
    /* Only what the component takes beside its other options. */
    if (!building_data && building_op && !relation_offered(building_op, target, path)) return;
    char *value = sj_get(target, path);
    const bool moving = is_expression(value);
    if (field->list) {
        const int n = value && value[0] == '[' ? array_length(value) : 0;
        Row *row = add_row(form, ROW_LIST, path, label, depth);
        if (!row) { free(value); return; }
        if (building_placed && !building_data && depth == 0)
            row->origin = (int)pack_origin(studio, building_placed, building_part, path, value, row->who, sizeof row->who, NULL);
        row->field = field;
        row->set = value != NULL;
        row->items = n;
        row->given = is_given(value);
        row->open = form_open(form, path);
        if (row->open && depth < 6) {
            const int first = page_of(form, path);
            int across = 0, down = 0;
            const bool placed = building_op && grid_list(building_op) && !strcmp(path, grid_list(building_op)) && grid_size(target, &across, &down);
            for (int k = first; k < n && k < first + LIST_PAGE; ++k) {
                char item[112], name[40];
                snprintf(item, sizeof item, "%s.%d", path, k);
                if (placed) snprintf(name, sizeof name, "row %d, %d", k / across + 1, k % across + 1);
                else snprintf(name, sizeof name, "%d", k + 1);
                const bool scalar = field->kind != FIELD_OBJECT && field->kind != FIELD_TUPLE;
                Row *entry = add_row(form, ROW_ITEM, item, name, depth + 1);
                if (!entry) break;
                entry->field = field;
                entry->item = k;
                entry->items = n;
                entry->set = true;
                entry->value_kind = field->kind;
                entry->open = scalar || form_open(form, item);
                if (scalar) continue;
                if (entry->open) add_members(studio, form, target, field, item, depth + 2);
            }
            if (n > LIST_PAGE) {
                char note[44];
                snprintf(note, sizeof note, "%d\xe2\x80\x93%d of %d", first + 1, first + LIST_PAGE < n ? first + LIST_PAGE : n, n);
                Row *more = add_row(form, ROW_NOTE, path, note, depth + 1);
                if (more) { more->field = field; more->items = n; more->item = first; }
            }
        }
        free(value);
        return;
    }
    /* A number that is a wave: its own small group. */
    if ((field->kind == FIELD_NUMBER || field->kind == FIELD_INTEGER) && moving && strstr(value, "\"wave\"")) {
        char wave_path[112];
        snprintf(wave_path, sizeof wave_path, "%s.expression.%swave", path, strstr(value, "\"round\"") ? "round." : "");
        char *wave = sj_get(target, wave_path);
        Row *row = add_row(form, ROW_GROUP, path, label, depth);
        if (!row) { free(value); free(wave); return; }
        if (building_placed && !building_data && depth == 0)
            row->origin = (int)pack_origin(studio, building_placed, building_part, path, value, row->who, sizeof row->who, NULL);
        row->field = field;
        row->set = true;
        row->moving = true;
        row->value_kind = field->kind;
        row->open = form_open(form, path);
        if (row->open && wave) add_members(studio, form, target, &wave_field, wave_path, depth + 1);
        free(wave);
        free(value);
        return;
    }
    const bool group = (field->kind == FIELD_OBJECT || field->kind == FIELD_TUPLE) && field->field_count > 0 && !moving;
    Row *row = add_row(form, group ? ROW_GROUP : ROW_VALUE, path, label, depth);
    if (!row) { free(value); return; }
    if (building_placed && !building_data && !tuple && depth == 0)
        row->origin = (int)pack_origin(studio, building_placed, building_part, path, value, row->who, sizeof row->who, NULL);
    row->field = field;
    row->set = value != NULL;
    row->keyed = is_track(value);
    row->moving = moving && !row->keyed;
    row->given = row->moving && is_given(value);
    row->value_kind = field->kind;
    if (tuple) {
        row->tuple = tuple;
        snprintf(row->tuple_path, sizeof row->tuple_path, "%s", tuple_path);
    }
    if (group) {
        row->open = form_open(form, path);
        if (row->open && depth < 6) add_members(studio, form, target, field, path, depth + 1);
    } else if (row->value_kind == FIELD_COLOR) {
        const bool unfolds = !row->keyed && !row->moving;
        row->open = unfolds && form_open(form, path);
        if (row->open) color_rows(form, value, field, path, depth + 1);
        else if (!row->moving && value && !field->hex_only) alpha_row(form, value, path, depth + 1, true, row->keyed);
    }
    free(value);
}

/* Whether the public Gallery may show the screen: the choices as they read, and as the project keeps them. "later" is
 * the same as no answer, and nothing is kept for it. */
static char *gallery_choices[] = {"decide later", "yes", "no"};

static int gallery_choice(const Project *project)
{
    return !strcmp(project->share, "yes") ? 1 : !strcmp(project->share, "no") ? 2 : 0;
}

/* The screen itself, shown when no piece is selected. A screen may be any
 * size up to 65535 cells a side: the scene places a piece with a box's
 * padding, and that is the padding's range. */

enum { GLYPH_NAMES = ARGAND_GLYPHS_SHAPES_SEXTANTS + 1 };
static Field screen_fields[] = {
    {.name = "name", .help = "What the screen is called: the title of the exported program.", .kind = FIELD_STRING},
    {.name = "columns", .help = "Width of the screen in cells, 4 to 4000, whatever the window; at most 1048576 cells in all.", .kind = FIELD_INTEGER,
     .bounded = true, .minimum = 4, .maximum = PROJECT_COLUMNS_MAX},
    {.name = "rows", .help = "Height of the screen in cells, 2 to 2000; at most 1048576 cells in all.", .kind = FIELD_INTEGER, .bounded = true,
     .minimum = 2, .maximum = PROJECT_ROWS_MAX},
    {.name = "background", .help = "The colour behind every piece.", .kind = FIELD_COLOR, .hex_only = true},
    {.name = "glyphs", .help = "What its pictures are drawn with.", .kind = FIELD_CHOICE, .unlisted = true},
    {.name = "colors", .help = "The palette all of it is shown in.", .kind = FIELD_CHOICE, .unlisted = true},
    {.name = "note", .help = "What the screen is for and what to look at; shown here when nothing is selected.", .kind = FIELD_STRING},
    {.name = "gallery", .help = "Whether the public Gallery may show this screen. Nothing is sent until you share it from the library.", .kind = FIELD_CHOICE,
     .choices = gallery_choices, .choice_count = 3},
};

/* The note, as lines of the desk. */
static void note_rows(const Studio *studio, Form *form)
{
    const char *note = studio->project.note;
    if (!note || !note[0]) return;
    const int width = studio->desk_w > 12 ? studio->desk_w - 5 : 20;
    add_row(form, ROW_SECTION, "", "ABOUT", 0);
    const char *p = note;
    char line[sizeof form->rows[0].label];
    while (*p && form->count < ROWS_MAX - 8) {
        /* Break at a space within the width (counted in bytes, close enough for a note) and within what a row holds. */
        const int room = width < (int)sizeof line - 1 ? width : (int)sizeof line - 1;
        int n = 0, last = -1;
        while (p[n] && n < room) { if (p[n] == ' ') last = n; ++n; }
        if (p[n] && last > 0) n = last;
        while (n > 1 && ((unsigned char)p[n] & 0xc0) == 0x80) --n;        /* a letter stays whole */
        memcpy(line, p, (size_t)n);
        line[n] = 0;
        Row *row = add_row(form, ROW_NOTE, "", line, 0);
        if (row) row->items = -1;
        p += n;
        while (*p == ' ') ++p;
    }
}

/* The names the two rows offer come from the SDK: its glyph styles, its page palettes, and the palettes it ships. */
static void screen_names(void)
{
    static char *glyphs[GLYPH_NAMES], *colors[320];
    if (glyphs[0]) return;
    int n = 0;
    for (int k = 0; k < GLYPH_NAMES; ++k) glyphs[k] = (char *)argand_glyph_style_name((ArgandGlyphStyle)k);
    colors[n++] = "as-made";
    ArgandPagePalette page;
    ArgandNamedPalette named;
    for (size_t k = 0; argand_page_palette_get(k, &page) == ARGAND_RESULT_OK; ++k) colors[n++] = (char *)page.name;
    for (size_t k = 0; n < 320 && argand_shipped_palette_get(k, &named) == ARGAND_RESULT_OK; ++k) {
        char id[64];
        snprintf(id, sizeof id, "%.*s", (int)named.id.count, named.id.data);
        size_t page_index;      /* one that is a page palette too is in the list above */
        if (argand_page_palette_find(id, &page_index) != ARGAND_RESULT_OK && strlen(id) < sizeof ((Project *)0)->colors && (colors[n] = sj_dup(id))) ++n;
    }
    for (size_t i = 0; i < sizeof screen_fields / sizeof screen_fields[0]; ++i) {
        if (!strcmp(screen_fields[i].name, "glyphs")) { screen_fields[i].choices = glyphs; screen_fields[i].choice_count = GLYPH_NAMES; }
        if (!strcmp(screen_fields[i].name, "colors")) { screen_fields[i].choices = colors; screen_fields[i].choice_count = n; }
    }
}

/* First what the screen is, and, below its resources, how it is shown. */
static void screen_rows(const Studio *studio, Form *form, bool shown)
{
    screen_names();
    add_row(form, ROW_SECTION, "", shown ? "HOW IT IS SHOWN" : "SCREEN", 0);

    for (size_t i = 0; i < sizeof screen_fields / sizeof screen_fields[0]; ++i) {
        /* A file opened by its path is not one of the library's screens, which are what the Gallery takes. */
        if (screen_fields[i].choices == gallery_choices && studio->file_given) continue;
        const char *name = screen_fields[i].name;
        if (shown != (!strcmp(name, "glyphs") || !strcmp(name, "colors"))) continue;
        Row *row = add_row(form, ROW_VALUE, name, !strcmp(name, "glyphs") ? "drawn with" : !strcmp(name, "colors") ? "shown in" : name, 0);
        if (!row) return;
        row->screen = true;
        row->set = true;
        row->field = &screen_fields[i];
        row->value_kind = screen_fields[i].kind;
        /* The name comes first, then what the screen is, when its note says so. */
        if (!i && studio->project.note && studio->project.note[0]) {
            note_rows(studio, form);
            add_row(form, ROW_SECTION, "", "SIZE AND COLOUR", 0);
        }
    }
}

/* "+ new resource": a choice of every resource kind the scene knows. */
static Field new_field = {.name = "new", .help = "A new resource of the screen: pick its kind.", .kind = FIELD_CHOICE};

static const Field *new_resource_field(void)
{
    if (!new_field.choices) {
        int n = 0;
        for (int i = 0; i < vocab_count(); ++i) n += vocab_at(i)->resource;
        new_field.choices = calloc((size_t)(n ? n : 1), sizeof *new_field.choices);
        for (int i = 0; new_field.choices && i < vocab_count(); ++i)
            if (vocab_at(i)->resource) new_field.choices[new_field.choice_count++] = (char *)vocab_at(i)->name;
    }
    return &new_field;
}

static Row *action_row(Form *form, const char *label, RowSpecial special)
{
    Row *row = add_row(form, ROW_ACTION, "", label, 0);
    if (row) row->special = special;
    return row;
}

/* The screen's resources, each a row that opens it on the desk, and "+ new resource". */
static void resource_list_rows(Studio *studio, Form *form)
{
    add_row(form, ROW_SECTION, "", "RESOURCES", 0);
    for (int k = 0; k < studio->project.command_count; ++k) {
        if (!command_is_resource(studio->project.commands[k])) continue;
        char op[32], id[64];
        command_op_id(studio->project.commands[k], op, sizeof op, id, sizeof id);
        Row *row = add_row(form, ROW_RESOURCE, op, id, 0);
        if (!row) return;
        row->item = k;
    }
    Row *row = action_row(form, "+ new resource", SPECIAL_NEW);
    if (row) { row->field = new_resource_field(); row->value_kind = FIELD_CHOICE; }
}

/* The screen's own values (define commands: a Gallery document's, or a project file's), each its path and the value it
 * starts with, to read; the scene sets them before the pieces. Only printable ASCII is drawn of what a file wrote. */
static void value_list_rows(Studio *studio, Form *form)
{
    bool heading = false;
    for (int k = 0; k < studio->project.command_count; ++k) {
        char op[32];
        command_op_id(studio->project.commands[k], op, sizeof op, NULL, 0);
        if (strcmp(op, "define")) continue;
        if (!heading && !add_row(form, ROW_SECTION, "", "VALUES", 0)) return;
        heading = true;
        char *path = sj_get(studio->project.commands[k], "path"), *value = sj_get(studio->project.commands[k], "value");
        char text[96] = "", line[200];
        if (!path || !sj_string(path, text, sizeof text)) snprintf(text, sizeof text, "?");
        snprintf(line, sizeof line, "%s  %s", text, value ? value : "0");
        free(path);
        free(value);
        for (char *c = line; *c; ++c) if ((unsigned char)*c < 0x20 || (unsigned char)*c >= 0x7f) *c = '?';
        if (!add_row(form, ROW_NOTE, "", line, 0)) return;
    }
}

/* The tdfiglet collection, as a value with a searchable list of its files. */
static Field tdf_collection_field = {.name = "collection", .type = "choice", .kind = FIELD_CHOICE,
                                     .help = "A font file of the tdfiglet collection (github.com/arf-io/tdfiglet), read from a clone "
                                             "named by ARGAND_TDFIGLET, or fetched once and kept. Type to search its 1198 files."};

/* One of the screen's resources: its id, the file it can be read from, every option, who names it. */
static void resource_rows(Studio *studio, Form *form)
{
    const Op *op;
    char **target = desk_target(studio, &op);
    if (!op) return;
    add_row(form, ROW_SECTION, "", "RESOURCE", 0);
    building_resource = true;
    Row *row = add_row(form, ROW_VALUE, "id", "id", 0);
    if (row) { row->special = SPECIAL_RENAME; row->value_kind = FIELD_STRING; row->set = true; }
    if (resource_file_field(op) && (row = add_row(form, ROW_VALUE, resource_file_field(op), "from a file", 0))) {
        row->special = SPECIAL_FILE;
        row->value_kind = FIELD_STRING;
        row->set = true;
    }
    if (!strcmp(op->name, "tdf-font") && (row = add_row(form, ROW_VALUE, "collection", "from tdfiglet's fonts", 0))) {
        row->special = SPECIAL_TDF;
        row->field = &tdf_collection_field;
        row->value_kind = FIELD_CHOICE;
        row->set = true;
    }
    for (int i = 0; i < op->field_count; ++i)
        add_field(studio, form, *target, &op->fields[i], op->fields[i].name, NULL, 0, NULL, NULL);
    building_resource = false;
    char id[64], users[400];
    command_op_id(*target, NULL, 0, id, sizeof id);
    const int n = resource_consumers(&studio->project, id, users, sizeof users);
    add_row(form, ROW_SECTION, "", "NAMED BY", 0);
    char line[44];
    snprintf(line, sizeof line, "%.43s", n ? users : "nothing yet");
    row = add_row(form, ROW_NOTE, "", line, 0);
    if (row) row->items = -1;
    action_row(form, "remove this resource", SPECIAL_DELETE);
}

/* A font waits for the path of its file. */
static void pending_rows(Studio *studio, Form *form)
{
    char title[44];
    snprintf(title, sizeof title, "NEW %s", resource_name(studio->pending_op));
    add_row(form, ROW_SECTION, "", title, 0);
    Row *row = add_row(form, ROW_VALUE, "file", "file", 0);
    if (row) { row->special = SPECIAL_PENDING; row->value_kind = FIELD_STRING; }
    row = add_row(form, ROW_NOTE, "", "Type its path, or drag the file", 0);
    if (row) row->items = -1;
    row = add_row(form, ROW_NOTE, "", "here; Enter reads it.", 0);
    if (row) row->items = -1;
    action_row(form, "cancel", SPECIAL_PENDING);
}

static void form_rows(Studio *studio, Form *form, const Piece *piece, const Op *op, char **target);

void form_build(Studio *studio, Form *form)
{
    form->count = 0;
    building_op = NULL;
    if (studio->resource >= 0 || (studio->selected >= 0 && studio->selected < studio->project.count)) {
        const Op *op = NULL;
        if (studio->resource < studio->project.command_count) desk_target(studio, &op);
        building_op = op ? op->name : NULL;
    }
    if (studio->pending_op[0]) {
        if (!form->all) pending_rows(studio, form);
        return;
    }
    if (studio->resource >= studio->project.command_count) studio->resource = -1;
    if (studio->resource >= 0) {
        if (!form->all) resource_rows(studio, form);
        return;
    }
    if (studio->selected < 0 || studio->selected >= studio->project.count) {
        if (!form->all) { screen_rows(studio, form, false); resource_list_rows(studio, form); value_list_rows(studio, form); screen_rows(studio, form, true); }
        return;
    }
    const Piece *piece = &studio->project.pieces[studio->selected];
    if (studio->part >= piece->part_count) studio->part = -1;
    char title[96], base[96];
    if (!form->all && pack_made_from(studio, piece, title, sizeof title, base, sizeof base)) {
        /* It follows its component: what it was placed from, and what that is made from. */
        char line[200];
        snprintf(line, sizeof line, "placed from %s", title);
        Row *note = add_row(form, ROW_NOTE, "", line, 0);
        if (note) note->items = -1;
        if (base[0]) {
            snprintf(line, sizeof line, "made from %s", base);
            note = add_row(form, ROW_NOTE, "", line, 0);
            if (note) note->items = -1;
        }
        if (studio->part < 0) {
            action_row(form, "keep as a component", SPECIAL_KEEP);
            action_row(form, "change the base", SPECIAL_BASE);
        }
    }
    if (!form->all && piece->part_count) {
        /* The piece and what it brings, each edited on its own. */
        add_row(form, ROW_SECTION, "", "PARTS", 0);
        for (int k = -1; k < piece->part_count; ++k) {
            char id[48] = "", op[32] = "";
            if (k < 0) { snprintf(id, sizeof id, "%s", piece->id); snprintf(op, sizeof op, "%s", piece->op); }
            else {
                char *text = sj_get(piece->parts[k], "id");
                if (text) sj_string(text, id, sizeof id);
                free(text);
                text = sj_get(piece->parts[k], "op");
                if (text) sj_string(text, op, sizeof op);
                free(text);
            }
            Row *row = add_row(form, ROW_PART, op, id, k < 0 ? 0 : 1);
            if (!row) return;
            row->part = k;
            row->set = k == studio->part;
        }
    }
    if (!form->all && studio->part < 0 && !strcmp(piece->op, "model-view")) {
        /* The Model's mesh from a file of one's own; a path dragged onto the terminal does the same. */
        add_row(form, ROW_SECTION, "", "MODEL", 0);
        Row *row = add_row(form, ROW_VALUE, "obj-file", "from an OBJ file", 0);
        if (row) { row->special = SPECIAL_OBJ; row->value_kind = FIELD_STRING; row->set = true; }
    }
    if (!form->all && studio->part < 0 && !strcmp(piece->op, "image-view")) {
        /* The same for a Picture. */
        add_row(form, ROW_SECTION, "", "PICTURE", 0);
        Row *row = add_row(form, ROW_VALUE, PICTURE_ROW, "from an image file", 0);
        if (row) { row->special = SPECIAL_OBJ; row->value_kind = FIELD_STRING; row->set = true; }
    }
    if (!form->all && studio->part < 0) {
        add_row(form, ROW_SECTION, "", "PLACE", 0);
        for (int i = 0; i < 4; ++i) {
            Row *row = add_row(form, ROW_VALUE, geometry_names[i], geometry_names[i], 0);
            if (!row) return;
            row->geometry = true;
            row->set = true;
            row->field = &geometry_fields[i];
            row->value_kind = FIELD_INTEGER;
            char *track = piece->motion ? sj_get(piece->motion, geometry_names[i]) : NULL;
            row->keyed = track != NULL;
            free(track);
        }
    }
    const Op *op;
    char **target = desk_target(studio, &op);
    if (!op) return;
    building_placed = piece->placed ? piece : NULL;
    building_part[0] = 0;
    if (studio->part < 0) snprintf(building_part, sizeof building_part, "%s", piece->id);
    else {
        char *id = sj_get(*target, "id");
        if (!id || !sj_string(id, building_part, sizeof building_part)) building_part[0] = 0;
        free(id);
    }
    form_rows(studio, form, piece, op, target);
    building_placed = NULL;
}

/* The rows of the selected piece's own fields, or of one of its parts. */
static void form_rows(Studio *studio, Form *form, const Piece *piece, const Op *op, char **target)
{
    int common_count = 0;
    const Field *common = op->element ? vocab_common(&common_count) : NULL;
    if (form->all) {
        /* Every option of one layer, the common element ones included. */
        for (int pass = 0; pass < 2; ++pass) {
            const Field *fields = pass ? common : op->fields;
            const int count = pass ? common_count : op->field_count;
            for (int i = 0; i < count; ++i)
                if (field_layer(&fields[i]) == form->layer) add_field(studio, form, *target, &fields[i], fields[i].name, NULL, 0, NULL, NULL);
        }
        if (!form->count) add_row(form, ROW_NOTE, "", "Nothing of this kind.", 0);
        return;
    }
    /* The desk: what is set, and the basics and data; everything else in All options. */
    add_row(form, ROW_SECTION, "", studio->part >= 0 ? "PART" : "COMPONENT", 0);
    int hidden = 0;
    for (int pass = 0; pass < 2; ++pass) {
        const Field *fields = pass ? common : op->fields;
        const int count = pass ? common_count : op->field_count;
        for (int i = 0; i < count; ++i) {
            char *value = sj_get(*target, fields[i].name);
            const int layer = field_layer(&fields[i]);
            const bool shown = value || (!pass && (layer == LAYER_BASICS || layer == LAYER_DATA));
            free(value);
            if (shown) add_field(studio, form, *target, &fields[i], fields[i].name, NULL, 0, NULL, NULL);
            else ++hidden;
        }
    }
    Row *all = add_row(form, ROW_ACTION, "", "", 0);
    if (all) { snprintf(all->label, sizeof all->label, "All options (%d more)", hidden); all->items = hidden; }
    if (studio->part >= 0) return;
    /* What the piece does when the screen runs. */
    building_data = true;
    const char *data = piece->data ? piece->data : "{}";
    add_row(form, ROW_SECTION, "", "LIVE DATA", 0);
    add_field(studio, form, data, &data_fields[0], "feeds", "feeds", 0, NULL, NULL);
    add_row(form, ROW_SECTION, "", "WHEN USED", 0);
    add_field(studio, form, data, &data_fields[1], "rules", "rules", 0, NULL, NULL);
    add_field(studio, form, data, &data_fields[2], "hidden", "starts hidden", 0, NULL, NULL);
    building_data = false;
}

/* ---- values ---------------------------------------------------------- */

static int geometry_index(const char *name)
{
    for (int i = 0; i < 4; ++i)
        if (!strcmp(name, geometry_names[i])) return i;
    return -1;
}

/* How far a piece's place and size go: its first cell on the screen, as when it is dragged, so that it can be seen
 * and taken hold of; and no larger than the largest screen. Beyond that a piece shows nothing more, and one of millions of
 * cells stops Argand Stage for as long as its frame takes to lay out. A place that is keyed may pass the screen's edge
 * at some times, which is how a piece slides in. */
static void geometry_limits(const Studio *studio, const Row *row, int *least, int *most)
{
    const int index = geometry_index(row->path);
    *most = index == 0 || index == 2 ? PROJECT_COLUMNS_MAX : PROJECT_ROWS_MAX;
    if (index < 2 && !row->keyed) *most = (index ? studio->project.rows : studio->project.columns) - 1;
    *least = index >= 2 ? 1 : 0;
}

static int *geometry_slot(Piece *piece, int index)
{
    return index == 0 ? &piece->x : index == 1 ? &piece->y : index == 2 ? &piece->w : &piece->h;
}

/* The row of the colour that a SPACE or ALPHA row belongs to. */
static Row whole_color(const Row *row)
{
    Row color = *row;
    color.special = SPECIAL_NONE;
    color.value_kind = FIELD_COLOR;
    snprintf(color.path, sizeof color.path, "%s", row->color_path);
    return color;
}

/* How solid a colour is. Where that is not written apart: what #rrggbbaa holds of it, what its keys make of it now,
 * else 1. */
static char *alpha_value(const Studio *studio, const char *target, const Row *row)
{
    const Row keyed = whole_color(row);
    char *value = row->keyed ? NULL : sj_get(target, row->path), text[64];
    char *whole = value ? NULL : row->keyed ? form_value(studio, &keyed) : sj_get(target, row->color_path);
    ArgandColor color;
    if (whole && color_read(whole, &color, NULL, NULL)) {
        sj_number_text(floor(color.alpha * 1000.0 + 0.5) / 1000.0, text, sizeof text);
        value = sj_dup(text);
    }
    free(whole);
    return value;
}

char *form_value(const Studio *studio, const Row *row)
{
    char text[64];
    if (row->screen) {
        const Project *project = &studio->project;
        if (!strcmp(row->path, "name")) return sj_quote(project->name);
        if (!strcmp(row->path, "background")) return sj_quote(project->background);
        if (!strcmp(row->path, "note")) return project->note ? sj_quote(project->note) : NULL;
        if (!strcmp(row->path, "glyphs")) return sj_quote(project->glyphs[0] ? project->glyphs : argand_glyph_style_name(ARGAND_GLYPHS_AS_DRAWN));
        if (!strcmp(row->path, "colors")) return sj_quote(project->colors[0] ? project->colors : "as-made");
        if (!strcmp(row->path, "gallery")) return sj_quote(gallery_choices[gallery_choice(project)]);
        snprintf(text, sizeof text, "%d", !strcmp(row->path, "columns") ? project->columns : project->rows);
        return sj_dup(text);
    }
    if (row->special == SPECIAL_SPACE) {
        char *color = sj_get(target_text(studio), row->color_path);
        ArgandColor c;
        bool hex = true;
        if (color && color_read(color, &c, NULL, &hex) && !hex) { free(color); return sj_quote(color_space_name(c.space)); }
        free(color);
        return sj_quote("hex");
    }
    if (row->special == SPECIAL_RENAME) {
        char id[64];
        command_op_id(target_text(studio), NULL, 0, id, sizeof id);
        return sj_quote(id);
    }
    if (row->special == SPECIAL_PENDING) return NULL;
    if (row->resource && row->special != SPECIAL_ALPHA) return studio->resource >= 0 ? sj_get(target_text(studio), row->path) : NULL;
    if (row->resource) return studio->resource >= 0 ? alpha_value(studio, target_text(studio), row) : NULL;
    if (studio->selected < 0 || studio->selected >= studio->project.count) return NULL;
    const Piece *piece = &studio->project.pieces[studio->selected];
    if (row->geometry) {
        const int index = geometry_index(row->path);
        double value = (double)*geometry_slot((Piece *)piece, index);
        if (row->keyed) {
            char *track = sj_get(piece->motion, row->path);
            Lane lane;
            if (track && lane_read(track, &lane)) value = floor(lane_sample(&lane, studio->playhead) + 0.5);
            free(track);
        }
        sj_number_text(value, text, sizeof text);
        return sj_dup(text);
    }
    const Piece *owner = &studio->project.pieces[studio->selected];
    if (row->special == SPECIAL_ALPHA) return alpha_value(studio, row->data ? (owner->data ? owner->data : "{}") : target_text(studio), row);
    char *value = sj_get(row->data ? (owner->data ? owner->data : "{}") : target_text(studio), row->path);
    if (value && row->keyed) {
        Lane lane;
        if (lane_read(value, &lane) && lane.color) {
            free(value);
            return color_write(lane_sample_color(&lane, studio->playhead), lane.space, lane.gamut);
        }
        if (lane_read(value, &lane)) {
            double sampled = lane_sample(&lane, studio->playhead);
            if (row->value_kind == FIELD_INTEGER) sampled = floor(sampled + 0.5);
            sj_number_text(sampled, text, sizeof text);
            free(value);
            return sj_dup(text);
        }
    }
    return value;
}

/* A value for a field nobody has set yet: its default, or the zero of its type. */
static char *zero_of(const Field *field)
{
    if (field->list) return sj_dup("[]");
    if (field->fallback[0]) return sj_dup(field->fallback);
    char text[64];
    switch (field->kind) {
    case FIELD_NUMBER: case FIELD_INTEGER:
        sj_number_text(field->bounded && field->minimum > 0 ? field->minimum : 0.0, text, sizeof text);
        return sj_dup(text);
    case FIELD_BOOLEAN: return sj_dup("false");
    case FIELD_CHOICE: return field->choice_count ? choice_json(field, 0) : sj_quote("");
    /* White, in OKLCH wherever a space can be written. */
    case FIELD_COLOR: return color_write((ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {1, 0, 0, 0}, .alpha = 1}, field->hex_only ? -1 : ARGAND_COLOR_OKLCH, -1);
    case FIELD_GLYPH: return sj_dup("\" \"");
    case FIELD_MAP: return sj_dup("{}");
    case FIELD_STRING:
        /* Text with a least length: that many letters to start from. */
        if (field->bounded && field->minimum >= 1 && field->minimum <= 16) {
            char text[20];
            const int n = (int)field->minimum;
            for (int i = 0; i < n; ++i) text[i] = 'a';
            text[n] = 0;
            return sj_quote(text);
        }
        return sj_dup("\"\"");
    case FIELD_TUPLE: {
        SjBuffer out = {0};
        sj_puts(&out, "[");
        for (int i = 0; i < field->field_count; ++i) {
            char *item = zero_of(&field->fields[i]);
            sj_printf(&out, "%s%s", i ? "," : "", item ? item : "0");
            free(item);
        }
        sj_puts(&out, "]");
        return sj_take(&out);
    }
    case FIELD_OBJECT: {
        /* Required members only. */
        SjBuffer out = {0};
        sj_puts(&out, "{");
        bool first = true;
        for (int i = 0; i < field->field_count; ++i) {
            if (!field->fields[i].required) continue;
            char *member = zero_of(&field->fields[i]);
            sj_printf(&out, "%s\"%s\":%s", first ? "" : ",", field->fields[i].name, member ? member : "0");
            first = false;
            free(member);
        }
        sj_puts(&out, "}");
        return sj_take(&out);
    }
    default: return sj_dup("\"\"");
    }
}

typedef struct Change { const Row *row; const char *value; } Change;

/* What a change of an image's or a frame's size did to its list. */
static char grid_note[160];

static void apply_change(Studio *studio, void *context)
{
    const Change *change = context;
    if (change->row->screen) {
        Project *project = &studio->project;
        double number;
        char text[64];
        if (!strcmp(change->row->path, "background") && change->value && sj_string(change->value, text, sizeof text) && text[0] == '#')
            snprintf(project->background, sizeof project->background, "%.7s", text);
        else if (!strcmp(change->row->path, "note")) {
            char note[2048] = "";
            if (change->value) sj_string(change->value, note, sizeof note);
            free(project->note);
            project->note = note[0] ? sj_dup(note) : NULL;
        }
        else if (!strcmp(change->row->path, "glyphs") || !strcmp(change->row->path, "colors")) {
            const bool glyphs = change->row->path[0] == 'g';
            char name[sizeof project->colors] = "";
            if (change->value) sj_string(change->value, name, sizeof name);
            if (!strcmp(name, glyphs ? argand_glyph_style_name(ARGAND_GLYPHS_AS_DRAWN) : "as-made")) name[0] = 0;
            if (glyphs && project_glyphs_valid(name)) snprintf(project->glyphs, sizeof project->glyphs, "%.19s", name);
            if (!glyphs && project_colors_valid(name)) snprintf(project->colors, sizeof project->colors, "%s", name);
        }
        else if (!strcmp(change->row->path, "gallery")) {
            char answer[24] = "";
            if (change->value) sj_string(change->value, answer, sizeof answer);
            if (!strcmp(answer, "yes") || !strcmp(answer, "no")) library_mark(studio, answer);
            else project->share[0] = project->share_date[0] = 0;
        }
        else if (change->value && sj_number(change->value, &number)) {
            const Field *field = change->row->field;
            const int cells = (int)argand_kit_clamp(floor(number + 0.5), field->minimum, field->maximum);
            /* Within the most cells a screen holds: the side being set gives way. */
            if (!strcmp(change->row->path, "columns")) {
                project->columns = cells;
                if ((long long)project->columns * project->rows > PROJECT_CELLS_MAX) project->columns = PROJECT_CELLS_MAX / project->rows;
            } else {
                project->rows = cells;
                if ((long long)project->columns * project->rows > PROJECT_CELLS_MAX) project->rows = PROJECT_CELLS_MAX / project->columns;
            }
        }
        return;
    }
    if (change->row->geometry) {
        Piece *piece = &studio->project.pieces[studio->selected];
        double value;
        if (!sj_number(change->value, &value)) return;
        const int index = geometry_index(change->row->path);
        int *slot = geometry_slot(piece, index);
        int least, most;
        geometry_limits(studio, change->row, &least, &most);
        /* Whatever way the number came: typed, stepped or wheeled. */
        *slot = (int)argand_kit_clamp(floor(value + 0.5), least, most);
        return;
    }
    char **target;
    if (change->row->data) {
        Piece *piece = &studio->project.pieces[studio->selected];
        if (!piece->data) piece->data = sj_dup("{}");
        target = &piece->data;
    } else target = desk_target(studio, NULL);
    /* An image's or a frame's size takes its list with it. */
    const Op *held = NULL;
    if (!change->row->data) desk_target(studio, &held);
    int columns, rows;
    double side;
    const bool across = !strcmp(change->row->path, "size.columns");
    if (held && grid_list(held->name) && (across || !strcmp(change->row->path, "size.rows")) && change->value && sj_number(change->value, &side) &&
        grid_size(*target, &columns, &rows)) {
        const int most = grid_room(across ? rows : columns), wanted = (int)argand_kit_clamp(floor(side + 0.5), 1, most);
        if (grid_fit(target, held->name, across ? wanted : columns, across ? rows : wanted, grid_note, sizeof grid_note)) return;
    }
    /* A position of an absent tuple: the whole tuple first. */
    if (change->row->tuple && change->value) {
        char *whole = sj_get(*target, change->row->tuple_path);
        if (!whole || whole[0] != '[') {
            char *zero = zero_of(change->row->tuple);
            char *filled = zero ? sj_set(*target, change->row->tuple_path, zero) : NULL;
            if (filled) { free(*target); *target = filled; }
            free(zero);
        }
        free(whole);
    }
    /* A colour typed as #rrggbb where only a space and its channels go. */
    ArgandColor color;
    char *parts = change->value && change->value[0] == '"' && change->row->value_kind == FIELD_COLOR && change->row->field && change->row->field->parts_only &&
                          color_read(change->value, &color, NULL, NULL)
                      ? color_write(color, ARGAND_COLOR_OKLCH, -1) : NULL;
    char *fields = sj_set(*target, change->row->path, parts ? parts : change->value);
    free(parts);
    if (fields) { free(*target); *target = fields; }
    relation_note[0] = 0;
    const Op *op = NULL;
    if (!change->row->data) desk_target(studio, &op);
    if (op) relation_apply(op->name, target, change->row->path, change->value != NULL, relation_note, sizeof relation_note);
}

/* A colour's space row sets the whole colour, converted. */
static char *space_change(Studio *studio, const Row *row, const char *value, Row *color)
{
    char space[24] = "hex";
    if (value) sj_string(value, space, sizeof space);
    *color = whole_color(row);
    char *current = sj_get(target_text(studio), row->color_path);
    ArgandColor c = {.space = ARGAND_COLOR_SRGB, .channel = {1, 1, 1, 0}, .alpha = 1};
    int gamut = -1;
    if (current) color_read(current, &c, &gamut, NULL);
    free(current);
    const int index = color_space_index(space);
    return color_write(c, index, index < 0 ? -1 : gamut);
}

/* The alpha of a colour written #rrggbb is part of it, and one that is keyed has keys for the whole: the colour with
 * another alpha, or NULL for a colour that holds its alpha apart. */
static char *alpha_change(Studio *studio, const Row *row, const char *value, Row *color)
{
    *color = whole_color(row);
    char *current = form_value(studio, color);
    ArgandColor c;
    bool hex = false;
    int gamut = -1;
    const bool read = current && color_read(current, &c, &gamut, &hex);
    free(current);
    if (!read || (!hex && !row->keyed)) return NULL;
    c.alpha = 1;
    if (value) (void)sj_number(value, &c.alpha);
    return color_write(c, hex ? -1 : (int)c.space, hex ? -1 : gamut);
}

bool form_accepts(Studio *studio, const Row *row, const char *json, char *why, size_t capacity)
{
    if (why) why[0] = 0;
    if (row->special == SPECIAL_SPACE || row->special == SPECIAL_ALPHA) {
        Row color;
        char *whole = row->special == SPECIAL_ALPHA ? alpha_change(studio, row, json, &color) : space_change(studio, row, json, &color);
        if (whole || row->special == SPECIAL_SPACE) {
            const bool ok = whole && form_accepts(studio, &color, whole, why, capacity);
            free(whole);
            return ok;
        }
    }
    Project before = {0};
    project_copy(&before, &studio->project);
    Change change = {row, json && strcmp(json, "null") ? json : NULL};
    apply_change(studio, &change);
    const bool ok = stage_accepts(&studio->project, studio->playhead, why, capacity);
    project_clear(&studio->project);
    studio->project = before;
    return ok;
}

bool form_set(Studio *studio, const Row *row, const char *value)
{
    const bool piece = studio->selected >= 0 && studio->selected < studio->project.count;
    const bool resource = studio->resource >= 0 && studio->resource < studio->project.command_count;
    if (!row->screen && !(row->resource ? resource : piece)) return false;
    if (row->special == SPECIAL_RENAME || row->special == SPECIAL_FILE || row->special == SPECIAL_PENDING ||
        row->special == SPECIAL_NEW || row->special == SPECIAL_DELETE || row->special == SPECIAL_OBJ || row->special == SPECIAL_TDF) return false;
    if (row->special == SPECIAL_SPACE) {
        /* Another space: the colour converted, its gamut policy kept. */
        Row color;
        char *json = space_change(studio, row, value, &color);
        const bool ok = json && form_set(studio, &color, json);
        free(json);
        return ok;
    }
    if (row->special == SPECIAL_ALPHA) {
        Row color;
        char *json = alpha_change(studio, row, value, &color);
        if (json) {
            const bool ok = form_set(studio, &color, json);
            free(json);
            return ok;
        }
    }
    if (row->screen && !strcmp(row->path, "name")) {
        char typed[sizeof studio->edit];
        return value && sj_string(value, typed, sizeof typed) && studio_rename(studio, typed);
    }
    if (row->screen && !strcmp(row->path, "gallery")) {
        /* The answer is about the screen and not a change to it: Undo does not take it back. */
        Change answer = {row, value};
        apply_change(studio, &answer);
        studio->unsaved = studio->edited = true;
        studio_status(studio, false, !strcmp(studio->project.share, "yes") ? "The Gallery may show it. Save it, then share it from the library (Ctrl+L, then S)."
                                   : !strcmp(studio->project.share, "no") ? "It stays out of the public Gallery. Save it to keep that answer."
                                   : "Nothing is decided about the Gallery. Save it to keep that.");
        return true;
    }
    if (row->keyed && value && row->value_kind == FIELD_COLOR) { key_set_color(studio, row, value); return true; }
    if (row->keyed && value) {
        double number;
        if (sj_number(value, &number)) { key_set(studio, row, number); return true; }
    }
    Change change = {row, value};
    char what[160];
    snprintf(what, sizeof what, "%s", row->label);
    relation_note[0] = grid_note[0] = 0;
    const bool ok = stage_try(studio, apply_change, &change, what);
    if (ok && grid_note[0]) studio_status(studio, false, "%s", grid_note);
    if (ok && relation_note[0])
        studio_status(studio, false, value ? "%s set; %s cleared, which %s does not take beside it." : "%s cleared, and %s with it, which needed it.",
                      row->label, relation_note, row->label);
    return ok;
}

/* A value set here on a piece that follows its component, back to what the component gives (or to the op's own where
 * it gives none): one step of undo. False where the row has no value of its own to put back. */
static bool put_back(Studio *studio, const Row *row)
{
    if (row->origin != PACK_ORIGIN_HERE || studio->selected < 0 || studio->selected >= studio->project.count) return false;
    const Piece *piece = &studio->project.pieces[studio->selected];
    char part[64] = "", who[48];
    if (studio->part < 0) snprintf(part, sizeof part, "%s", piece->id);
    else if (studio->part < piece->part_count) {
        char *id = sj_get(piece->parts[studio->part], "id");
        if (!id || !sj_string(id, part, sizeof part)) part[0] = 0;
        free(id);
    }
    char *now = sj_get(*desk_target(studio, NULL), row->path), *given = NULL;
    const PackOrigin origin = pack_origin(studio, piece, part, row->path, now, who, sizeof who, &given);
    free(now);
    if (origin != PACK_ORIGIN_HERE) { free(given); return false; }
    const bool ok = form_set(studio, row, given);
    if (ok && given) studio_status(studio, false, "%s is back to what %s gives it.", row->label, who[0] ? who : "its component");
    else if (ok) studio_status(studio, false, "%s is back to its default: its component does not set it.", row->label);
    free(given);
    return true;
}

/* ---- list rows ------------------------------------------------------- */

typedef struct ListChange { const Row *row; int op, item; } ListChange;

/* The items of the list at path, rebuilt: with one added, moved or removed. */
static void list_once(Studio *studio, const ListChange *change)
{
    char **target;
    const Op *held = NULL;
    int columns, rows;
    if (change->op == SUB_ADD && !change->row->data && (target = desk_target(studio, &held)) && held && grid_list(held->name) &&
        !strcmp(grid_list(held->name), change->row->path) && grid_size(*target, &columns, &rows)) {
        /* One entry more would not fit columns by rows: one row more does. */
        (void)grid_fit(target, held->name, columns, rows + 1, grid_note, sizeof grid_note);
        return;
    }
    if (change->row->data) {
        Piece *owner = &studio->project.pieces[studio->selected];
        if (!owner->data) owner->data = sj_dup("{}");
        target = &owner->data;
    } else target = desk_target(studio, NULL);
    const char *path = change->row->path;
    char list_path[112];
    snprintf(list_path, sizeof list_path, "%s", path);
    if (change->row->kind == ROW_ITEM) {
        char *dot = strrchr(list_path, '.');
        if (dot) *dot = 0;
    }
    char *list = sj_get(*target, list_path);
    const int n = array_length(list);
    char **items = calloc((size_t)n + 1, sizeof *items);
    if (!items) { free(list); return; }
    for (int k = 0; k < n; ++k) {
        char at[16];
        snprintf(at, sizeof at, "%d", k);
        items[k] = sj_get(list, at);
    }
    int count = n;
    const Op *op = NULL;
    if (!change->row->data) desk_target(studio, &op);
    /* A list that must hold several rows starts with that many. */
    const Field *list_field = change->row->field;
    /* One entry of it: the list's field, not a list and without its default. */
    Field one = list_field ? *list_field : (Field){0};
    one.list = false;
    one.fallback[0] = 0;
    while (change->op == SUB_ADD && !n && count + 1 < list_field->min_items) {
        char **grown = realloc(items, (size_t)(count + 2) * sizeof *items);
        if (!grown) break;
        items = grown;
        items[count++] = zero_of(&one);
    }
    if (change->op == SUB_ADD) {
        /* A new row copies the last one, with a fresh "id" when the rows are numbered. */
        char *row = count ? sj_dup(items[count - 1]) : zero_of(&one);
        if (op && row && row[0] == '{' && !count) {
            char item_path[128];
            snprintf(item_path, sizeof item_path, "%s.%d", list_path, count);
            relation_seed(op->name, item_path, &row);
        }
        char *id = row && row[0] == '{' ? sj_get(row, "id") : NULL;
        double number;
        if (id && sj_number(id, &number)) {
            double top = number;
            for (int k = 0; k < n; ++k) {
                char *other = sj_get(items[k], "id");
                double v;
                if (other && sj_number(other, &v) && v > top) top = v;
                free(other);
            }
            char text[32];
            sj_number_text(top + 1, text, sizeof text);
            char *renumbered = sj_set(row, "id", text);
            if (renumbered) { free(row); row = renumbered; }
        } else if (id && id[0] == '"') {
            /* Named rows (palettes): the name with the lowest free number. */
            char stem[64], name[80];
            sj_string(id, stem, sizeof stem);
            for (size_t k = strlen(stem); k > 0 && stem[k - 1] >= '0' && stem[k - 1] <= '9'; --k) stem[k - 1] = 0;
            for (int number = 2; number < 10000; ++number) {
                snprintf(name, sizeof name, "%s%d", stem, number);
                bool taken = false;
                for (int k = 0; k < n && !taken; ++k) {
                    char *other = sj_get(items[k], "id"), text[80] = "";
                    if (other) sj_string(other, text, sizeof text);
                    taken = !strcmp(text, name);
                    free(other);
                }
                if (!taken) break;
            }
            char *quoted = sj_quote(name), *renamed = quoted ? sj_set(row, "id", quoted) : NULL;
            if (renamed) { free(row); row = renamed; }
            free(quoted);
        }
        free(id);
        items[count++] = row;
    } else if (change->op == SUB_REMOVE && change->item >= 0 && change->item < n) {
        free(items[change->item]);
        memmove(&items[change->item], &items[change->item + 1], (size_t)(n - change->item - 1) * sizeof *items);
        --count;
    } else if ((change->op == SUB_UP || change->op == SUB_DOWN) && change->item >= 0 && change->item < n) {
        const int other = change->item + (change->op == SUB_UP ? -1 : 1);
        if (other >= 0 && other < n) { char *swap = items[other]; items[other] = items[change->item]; items[change->item] = swap; }
    }
    SjBuffer out = {0};
    sj_puts(&out, "[");
    for (int k = 0; k < count; ++k) {
        if (k) sj_puts(&out, ",");
        sj_puts(&out, items[k] ? items[k] : "null");
        free(items[k]);
    }
    sj_puts(&out, "]");
    free(items);
    free(list);
    char *array = sj_take(&out);
    char *fields = array ? sj_set(*target, list_path, array) : NULL;
    if (fields) { free(*target); *target = fields; }
    free(array);
    relation_note[0] = 0;
    if (op) relation_apply(op->name, target, list_path, count > 0, relation_note, sizeof relation_note);
}

/* Two lists of a mesh that go together, entry by entry, when both have any. */
static const char *const paired[][2] = {{"vertices", "vertexColors"}, {"faces", "faceColors"}, {"vertexColors", "vertices"}, {"faceColors", "faces"}};

static void apply_list(Studio *studio, void *context)
{
    const ListChange *change = context;
    const Op *op = NULL;
    Row other;
    bool both = false;
    char **target = change->row->data ? NULL : desk_target(studio, &op);
    if (op && !strcmp(op->name, "mesh")) {
        const char *path = change->row->path, *dot = strchr(path, '.');
        const size_t n = dot ? (size_t)(dot - path) : strlen(path);
        for (size_t i = 0; i < sizeof paired / sizeof paired[0] && !both; ++i) {
            if (strlen(paired[i][0]) != n || strncmp(paired[i][0], path, n)) continue;
            char *one = sj_get(*target, paired[i][0]), *two = sj_get(*target, paired[i][1]);
            both = array_length(two) > 0 && array_length(two) == array_length(one);
            free(one);
            free(two);
            if (!both) break;
            other = *change->row;
            snprintf(other.path, sizeof other.path, "%s%.60s", paired[i][1], dot ? dot : "");
            for (int f = 0; f < op->field_count; ++f) if (!strcmp(op->fields[f].name, paired[i][1])) other.field = &op->fields[f];
        }
    }
    list_once(studio, change);
    if (both) list_once(studio, &(ListChange){&other, change->op, change->item});
}

bool form_list_add(Studio *studio, Form *form, const Row *row)
{
    ListChange change = {row, SUB_ADD, row->item};
    const bool ok = stage_try(studio, apply_list, &change, row->label);
    if (ok && !form_open(form, row->path)) toggle_open(form, row->path);
    return ok;
}

static void list_change(Studio *studio, Form *form, const Row *row, int op)
{
    const int n = row->items;
    const Row copy = *row;
    if (row->given) { studio_status(studio, false, "%s comes from the shared data. = takes something else, delete puts back its own.", row->label); return; }
    const Op *owner = NULL;
    if (!row->data) desk_target(studio, &owner);
    const char *grid = owner ? grid_list(owner->name) : NULL;
    const bool in_grid = grid && !strncmp(row->path, grid, strlen(grid)) && (!row->path[strlen(grid)] || row->path[strlen(grid)] == '.');
    if (op == SUB_REMOVE && in_grid) {
        studio_status(studio, false, "%s are columns by rows: make either smaller to cut some, or give this one no alpha.", grid);
        return;
    }
    if (op == SUB_ADD && n >= row->field->max_items) { studio_status(studio, true, "%s holds at most %d entries.", row->label, row->field->max_items); return; }
    if (op == SUB_REMOVE && n <= row->field->min_items) {
        studio_status(studio, true, "%s needs at least %d %s: change this one instead.", row->field->name, row->field->min_items, row->field->min_items == 1 ? "entry" : "entries");
        return;
    }
    ListChange change = {&copy, op, copy.item};
    char what[96];
    if (op == SUB_REMOVE) snprintf(what, sizeof what, "Removing entry %d of %s", copy.item + 1, copy.field->name);
    else snprintf(what, sizeof what, "%s", copy.field->name);
    grid_note[0] = 0;
    if (stage_try(studio, apply_list, &change, what)) {
        if (op == SUB_ADD && in_grid) studio_status(studio, !grid_note[0], "%s", grid_note[0] ? grid_note : "This is as many as one holds here.");
        if (op == SUB_ADD && copy.kind == ROW_LIST && !form_open(form, copy.path)) toggle_open(form, copy.path);
        if (op == SUB_ADD && n + 1 > LIST_PAGE) set_page(form, copy.path, (n / LIST_PAGE) * LIST_PAGE);
    }
}

/* A line saying what a list item holds. */
static void item_summary(const Studio *studio, const Row *row, char *out, size_t capacity)
{
    out[0] = 0;
    const Piece *owner = row->data ? &studio->project.pieces[studio->selected] : NULL;
    char *item = sj_get(owner ? (owner->data ? owner->data : "{}") : target_text(studio), row->path);
    if (!item) return;
    static const char *const names[] = {"label", "text", "title", "name", "id", "action", "kind", "node", "source", NULL};
    if (item[0] == '{') {
        for (const char *const *name = names; *name && !out[0]; ++name) {
            char *v = sj_get(item, *name);
            if (v && !sj_string(v, out, capacity)) snprintf(out, capacity, "%s %s", *name, v);
            free(v);
        }
        if (!out[0]) {
            /* The first value in it. */
            for (int i = 0; i < row->field->field_count && !out[0]; ++i) {
                char *v = sj_get(item, row->field->fields[i].name);
                if (v && v[0] != '{' && v[0] != '[') {
                    char text[80];
                    if (!sj_string(v, text, sizeof text)) snprintf(text, sizeof text, "%s", v);
                    snprintf(out, capacity, "%s %s", row->field->fields[i].name, text);
                }
                free(v);
            }
        }
    } else if (item[0] == '[') {
        size_t used = 0;
        for (int k = 0; k < 4 && used + 8 < capacity; ++k) {
            char at[8], text[48];
            snprintf(at, sizeof at, "%d", k);
            char *v = sj_get(item, at);
            if (!v) break;
            if (!sj_string(v, text, sizeof text)) snprintf(text, sizeof text, "%s", v[0] == '{' ? "\xe2\x88\xbf" : v);
            used += (size_t)snprintf(out + used, capacity - used, "%s%s", k ? ", " : "", text);
            free(v);
        }
    } else if (!sj_string(item, out, capacity)) snprintf(out, capacity, "%s", item);
    free(item);
}

/* ---- painting -------------------------------------------------------- */

static bool picks(const Row *row)
{
    return row->value_kind == FIELD_CHOICE || row->value_kind == FIELD_RESOURCE || row->value_kind == FIELD_CALLBACK ||
           row->value_kind == FIELD_ELEMENT || row->value_kind == FIELD_PATH || row->value_kind == FIELD_MEMBER || row->value_kind == FIELD_NAMED;
}

/* A colour row that folds open to its parts. */
static bool color_folds(const Row *row)
{
    return row->kind == ROW_VALUE && row->value_kind == FIELD_COLOR && !row->keyed && !row->moving && !row->screen && !row->special;
}

/* A colour the picker opens on. */
static bool color_opens(const Row *row)
{
    return (row->kind == ROW_VALUE || row->kind == ROW_ITEM) && row->value_kind == FIELD_COLOR && !row->moving && !row->special;
}

/* A number being entered: a value of its own, or one of a list of numbers. One that moves with time is shown as
 * that, and its wave's numbers have tracks of their own. */
bool row_slides(const Row *row)
{
    return (row->kind == ROW_VALUE || row->kind == ROW_ITEM) && !row->moving &&
           (row->value_kind == FIELD_NUMBER || row->value_kind == FIELD_INTEGER);
}

/* A number beside this one, in the same group ("maximum" beside "value"). */
static bool number_beside(const Studio *studio, const Row *row, const char *name, double *out)
{
    const char *dot = strrchr(row->path, '.');
    const int lead = dot ? (int)(dot + 1 - row->path) : 0;
    char path[160];
    snprintf(path, sizeof path, "%.*s%s", lead, row->path, name);
    char *text = sj_get(target_text(studio), path);
    const bool ok = text && sj_number(text, out);
    free(text);
    return ok;
}

Slide row_slide(const Studio *studio, const Row *row, double value)
{
    const bool whole = row->value_kind == FIELD_INTEGER;
    if (row->geometry) {
        /* A place and a size slide over the screen, or as far as the piece already reaches beyond it. */
        const int index = geometry_index(row->path);
        const double span = index == 0 || index == 2 ? studio->project.columns : studio->project.rows;
        const double low = index >= 2 ? 1 : 0, high = index >= 2 ? span : span - 1;
        return slide_of(true, true, value < low ? value : low, value > high ? value : high, value);
    }
    const Field *field = row->field;
    const bool limited = field && field->bounded;
    double low = limited ? field->minimum : 0, high = limited ? field->maximum : 0, most;
    if (field && !strcmp(field->name, "value") && !row->data && !row->special && (!limited || high - low > 1000.0) &&
        number_beside(studio, row, "maximum", &most)) {
        /* A value out of a maximum (a progress bar's) slides from its least to that. */
        double least = 0;
        (void)number_beside(studio, row, "minimum", &least);
        if (most > least && value >= least && value <= most) return slide_of(whole, true, least, most, value);
    }
    Slide slide = slide_of(whole, limited, low, high, value);
    /* A large whole number steps by one, as a small one does: it may be a seed or an id. Only a duration, which is
     * counted in microseconds, steps by its size. */
    const size_t n = field ? strlen(field->name) : 0;
    if (whole && !slide.ranged && !(n > 2 && !strcmp(field->name + n - 2, "Us"))) slide.key = 1.0;
    return slide;
}

/* Whether a row's number is a time that is shown and typed in seconds. */
static bool row_seconds(const Row *row) { return !row->special && !row->geometry && !row->screen && !row->moving && field_seconds(row->field); }

static int hit_data(const Form *form, int row, int sub) { return form->index << 24 | row << 8 | sub; }

/* ---- layout ---------------------------------------------------------- */

/* The row that holds a file's bytes as text. */
static bool file_row(const Row *row)
{
    const size_t n = strlen(row->path);
    return row->value_kind == FIELD_STRING && !row->special && n >= 6 && !strcmp(row->path + n - 5, "ase64");
}

static bool callback_fits(const Field *field, const Callback *callback);
static bool callback_fits_kind(const Field *field, const Callback *callback) { return callback_fits(field, callback); }
static void item_summary(const Studio *studio, const Row *row, char *out, size_t capacity);

/* Whether a callback field has nothing of its kind registered. */
static bool callbacks_none(const Row *row)
{
    if (row->value_kind != FIELD_CALLBACK || !row->field) return false;
    for (int i = 0; i < vocab_callback_count(); ++i)
        if (callback_fits_kind(row->field, vocab_callback_at(i))) return false;
    return true;
}

void form_value_text(Studio *studio, const Form *form, const Row *row, int index, char *out, size_t capacity)
{
    out[0] = 0;
    if (index == form->focus && studio->editing && studio->edit_form == form) { snprintf(out, capacity, "%s", studio->edit); return; }
    if (row->special == SPECIAL_OBJ) {
        snprintf(out, capacity, !strcmp(row->path, PICTURE_ROW) ? "enter a path, or drag a PNG, JPEG or GIF file onto the terminal"
                                                               : "enter a path, or drag an .obj file onto the terminal");
        return;
    }
    if (row->special == SPECIAL_TDF) {
        snprintf(out, capacity, "choose one of %d files", tdf_collection_count());
        return;
    }
    if (row->special == SPECIAL_FILE || row->special == SPECIAL_PENDING) {
        char *bytes = row->special == SPECIAL_FILE ? sj_get(target_text(studio), row->path) : NULL;
        if (base64_bytes(bytes)) snprintf(out, capacity, "%zu bytes \xc2\xb7 enter a path to replace them", base64_bytes(bytes));
        else snprintf(out, capacity, "enter a path, or drag the file here");
        free(bytes);
        return;
    }
    if (row->given) {
        char *value = form_value(studio, row);
        Given given;
        out[0] = '=', out[1] = ' ', out[2] = 0;
        if (value && given_read(value, &given)) given_words(&studio->project, &given, out + 2, capacity - 2);
        free(value);
        return;
    }
    if (row->moving) { snprintf(out, capacity, "\xe2\x88\xbf moves with time"); return; }
    char *value = form_value(studio, row);
    if (value && row->resource && file_row(row)) {
        /* A file's own bytes say nothing to a reader. */
        snprintf(out, capacity, "the file's %zu bytes", base64_bytes(value));
        free(value);
        return;
    }
    if (!value) {
        /* Absent: the default the SDK applies. */
        char text[64] = "";
        double us;
        if (row_seconds(row) && sj_number(row->field->fallback, &us)) {
            seconds_text(us, text, sizeof text - 2);
            strcat(text, " s");
        } else if (row->field && row->field->fallback[0] && !sj_string(row->field->fallback, text, sizeof text))
            snprintf(text, sizeof text, "%s", row->field->fallback);
        if (callbacks_none(row)) snprintf(out, capacity, "none \xc2\xb7 this program registers no formula of this kind");
        else snprintf(out, capacity, "%s", text[0] ? text : "\xe2\x80\x94");
    } else if (row->value_kind == FIELD_BOOLEAN) snprintf(out, capacity, "%s", !strcmp(value, "true") ? "\xe2\x97\x8f on" : "\xe2\x97\x8b off");
    else if (row->value_kind == FIELD_COLOR) {
        ArgandRgba color;
        if (color_rgba(value, &color)) color_label(value, out, capacity);
        else snprintf(out, capacity, "not a colour");
    } else if (picks(row)) {
        if (!sj_string(value, out, capacity)) {
            char *name = value[0] == '{' ? sj_get(value, "callback") : NULL;
            char text[64] = "";
            if (name && sj_string(name, text, sizeof text)) snprintf(out, capacity, "%s with parameters", text);
            else snprintf(out, capacity, "%s", value[0] == '{' ? "with parameters" : value);
            free(name);
        } else if (row->value_kind == FIELD_MEMBER) {
            char path[112];
            snprintf(path, sizeof path, "%s", out);
            path_words(path, out, capacity);
        }
    } else if ((row->value_kind == FIELD_STRING || row->value_kind == FIELD_GLYPH) && strlen(value) > 380) {
        /* File contents: their size. */
        const size_t n = strlen(row->path);
        const bool encoded = n >= 5 && !strcmp(row->path + n - 5, "ase64");
        snprintf(out, capacity, "%zu %s", encoded ? (strlen(value) - 2) / 4 * 3 : strlen(value) - 2, encoded ? "bytes" : "characters");
    } else if (row->value_kind == FIELD_STRING || row->value_kind == FIELD_GLYPH) {
        if (sj_string(value, out, capacity)) {
            for (char *p = out; *p; ++p) if (*p == '\n' || *p == '\t') *p = ' ';
            if (!out[0]) snprintf(out, capacity, "\xc2\xb7");
        }
    } else if (row->value_kind == FIELD_NUMBER || row->value_kind == FIELD_INTEGER) {
        double us;
        if (row_seconds(row) && sj_number(value, &us)) {
            char text[64];
            seconds_text(us, text, sizeof text);
            snprintf(out, capacity, "%s s", text);
        } else snprintf(out, capacity, "%s", value);
    } else if (row->value_kind == FIELD_MAP && sj_named_numbers_text(value, out, capacity)) {
        if (!out[0]) snprintf(out, capacity, "\xc2\xb7");
    } else snprintf(out, capacity, row->value_kind == FIELD_MAP ? "set by the code" : "set");
    free(value);
}

/* The width of the first n bytes of text. */
static int measure_bytes(const char *text, size_t n)
{
    char buffer[400];
    if (n >= sizeof buffer) n = sizeof buffer - 1;
    memcpy(buffer, text, n);
    buffer[n] = 0;
    return argand_kit_measure(buffer, 0);
}

/* Where a line of the value being typed starts in it. The lines are the text in order, without the spaces it was broken
 * at; from is where the line before it ended. */
static size_t typed_start(const Studio *studio, const Segment *seg, size_t from)
{
    const char *at = strstr(studio->edit + from, seg->text);
    return at ? (size_t)(at - studio->edit) : from;
}

/* Break text into pieces no wider than width, at spaces when it can, and add
 * each as a segment on its own line from line on. Returns the lines used. */
static int wrap(Form *form, int row, char part, int line, int x, int width, const char *text)
{
    if (width < 4) width = 4;
    int used = 0;
    const char *p = text;
    bool glued = false;
    if (!*p) return 0;
    while (*p) {
        /* The longest prefix that fits, in whole scalars; it breaks at a
         * space, else after a hyphen, slash or dot, else where it must. */
        size_t fit = 0, space = 0, mark = 0;
        for (size_t k = 0; p[k];) {
            size_t next = k + 1;
            while (p[next] && ((unsigned char)p[next] & 0xc0) == 0x80) ++next;
            if (measure_bytes(p, next) > width || next >= sizeof form->segments[0].text - 1) break;
            k = next;
            fit = k;
            if (p[k] == ' ') space = k;
            if (p[k - 1] == '-' || p[k - 1] == '/' || p[k - 1] == '.') mark = k;
        }
        if (!fit) {
            /* One scalar wider than the room: it goes alone. */
            fit = 1;
            while (p[fit] && ((unsigned char)p[fit] & 0xc0) == 0x80) ++fit;
        }
        bool at_space = !p[fit] || p[fit] == ' ';
        if (!at_space && space > 0) { fit = space; at_space = true; }
        else if (!at_space && mark > 0) fit = mark;
        if (form->segment_count < SEGMENTS_MAX) {
            Segment *segment = &form->segments[form->segment_count++];
            segment->row = (short)row;
            segment->line = (short)(line + used);
            segment->x = (short)x;
            segment->part = part;
            segment->glued = glued;
            snprintf(segment->text, sizeof segment->text, "%.*s", (int)fit, p);
        }
        glued = !at_space;
        ++used;
        p += fit;
        while (*p == ' ') ++p;
    }
    return used;
}

static void segment(Form *form, int row, char part, int line, int x, const char *text)
{
    if (form->segment_count >= SEGMENTS_MAX) return;
    Segment *segment = &form->segments[form->segment_count++];
    segment->row = (short)row;
    segment->line = (short)line;
    segment->x = (short)x;
    segment->part = part;
    segment->glued = false;
    snprintf(segment->text, sizeof segment->text, "%s", text);
}

/* The columns a form lays out in: where labels start (by depth), where values start and end. A number's track is
 * beside its value, at track_x, where the form is wide enough for a useful one; else track_w is zero and the track has
 * a line of its own under the value, as has that of a number too long to stand before it. Which of the two depends on
 * the form's width, so the tracks of a form line up. */
typedef struct Columns { int x, w, value_x, value_end, text_end, track_x, track_w; } Columns;
enum { TRACK_AFTER = 9, TRACK_BESIDE = 18, TRACK_MOST = 48 };

static Columns columns_of(int x, int w)
{
    int label = w * 2 / 5;
    if (label < 12) label = 12;
    if (label > 30) label = 30;
    /* Values end before the key, wave and list controls on the right. */
    Columns c = {x, w, x + 2 + label, x + w - 10, x + w - 2, x + 2 + label + TRACK_AFTER, 0};
    if (c.value_end - c.track_x >= TRACK_BESIDE) c.track_w = c.value_end - c.track_x < TRACK_MOST ? c.value_end - c.track_x : TRACK_MOST;
    return c;
}

static int label_x(const Columns *c, const Row *row)
{
    const int lx = c->x + 2 + row->depth * 2;
    return lx < c->value_x - 6 ? lx : c->value_x - 6;
}

void form_layout(Studio *studio, Form *form, int x, int w)
{
    form->segment_count = 0;
    const Columns c = columns_of(x, w);
    int line = 0;
    for (int i = 0; i < form->count; ++i) {
        const Row *row = &form->rows[i];
        const int lx = label_x(&c, row), first = line;
        form->row_line[i] = (short)line;
        form->track_line[i] = -1;
        switch (row->kind) {
        case ROW_SECTION: segment(form, i, 'h', line++, c.x + 2, row->label); break;
        case ROW_NOTE: {
            /* A pager keeps "prev" and "next" on its right. */
            const int end = row->items > LIST_PAGE ? c.x + c.w - 14 : c.text_end;
            line += wrap(form, i, 'n', line, lx, end - lx, row->label);
            break;
        }
        case ROW_ACTION: {
            char label[64];
            snprintf(label, sizeof label, "%s \xe2\x80\xba", row->label);
            line += wrap(form, i, 'a', line, lx + 1, c.text_end - lx - 1, label);
            break;
        }
        case ROW_PART: case ROW_RESOURCE: {
            /* The id, and its op beside it or under it. */
            const char *op = row->kind == ROW_RESOURCE ? resource_name(row->path) : row->path;
            const int lines = wrap(form, i, 'p', line, lx + 2, c.text_end - lx - 2, row->label);
            if (lines == 1 && lx + 2 + argand_kit_measure(row->label, 0) + 1 <= c.value_x) {
                line += wrap(form, i, 'o', line, c.value_x, c.text_end - c.value_x, op);
            } else {
                line += lines;
                line += wrap(form, i, 'o', line, lx + 4, c.text_end - lx - 4, op);
            }
            break;
        }
        default: {
            const bool folds = row->kind == ROW_GROUP || row->kind == ROW_LIST || color_folds(row) ||
                               (row->kind == ROW_ITEM && (row->value_kind == FIELD_OBJECT || row->value_kind == FIELD_TUPLE));
            const int at = folds ? lx + 2 : lx;
            /* The label, whole: on the value's line when it fits before the value column, else above it. */
            const int label_lines = wrap(form, i, 'l', line, at, c.text_end - at, row->label);
            const bool beside = label_lines == 1 && at + argand_kit_measure(row->label, 0) < c.value_x - 1;
            int value_line = beside ? line : line + label_lines;
            char text[600] = "";
            int vx = c.value_x;
            char part = 'v';
            if (row->kind == ROW_LIST) {
                int across = 0, down = 0;
                if (row->given) form_value_text(studio, form, row, i, text, sizeof text);
                else if (row->resource && building_op && grid_list(building_op) && !strcmp(row->path, grid_list(building_op)) && grid_size(target_text(studio), &across, &down))
                    snprintf(text, sizeof text, "%d by %d", across, down);
                else snprintf(text, sizeof text, row->items == 1 ? "1 row" : "%d rows", row->items);
                part = 'c';
            } else if (row->kind == ROW_GROUP || (row->kind == ROW_ITEM && folds)) {
                if (row->moving) snprintf(text, sizeof text, "\xe2\x88\xbf wave");
                else if (row->kind == ROW_ITEM || (row->set && !row->open && row->value_kind == FIELD_TUPLE)) item_summary(studio, row, text, sizeof text);
                part = 's';
            } else {
                form_value_text(studio, form, row, i, text, sizeof text);
                if (row->value_kind == FIELD_COLOR && !(i == form->focus && studio->editing && studio->edit_form == form)) vx += 3;   /* the swatch */
            }
            const bool slides = row_slides(row), shares = slides && c.track_w && argand_kit_measure(text, 0) < c.track_x - vx;
            const int room = (row->kind == ROW_LIST ? c.text_end - 9 : shares ? c.track_x - 1 : c.value_end) - vx;
            const int value_lines = text[0] ? wrap(form, i, part, value_line, vx, room, text) : 0;
            line = value_line + (value_lines ? value_lines : beside ? 1 : 0);
            if (line == first) line = first + 1;
            if (slides) {
                form->track_known[i] = (row_seconds(row) ? seconds_read : sj_number)(text, &form->track_value[i]) && isfinite(form->track_value[i]);
                /* A value of its own has only the wave and the key after it, and = where there is data to take; a list's has its three controls. */
                const int rest = c.track_w + (row->kind == ROW_ITEM || takes_data(studio, row) ? 0 : 4), own = c.text_end - at;
                form->track_line[i] = (short)(shares ? value_line : line++);
                form->track_x[i] = (short)(shares ? c.track_x : at);
                form->track_w[i] = (short)(shares ? rest : own < TRACK_MOST ? own : TRACK_MOST);
            }
            /* Of a piece that follows its component: who set the value. */
            if (row->origin && row->kind != ROW_ITEM) {
                char who[80];
                if (row->origin == PACK_ORIGIN_HERE) snprintf(who, sizeof who, "set here");
                else if (row->origin == PACK_ORIGIN_BASE) snprintf(who, sizeof who, "from %s", row->who);
                else snprintf(who, sizeof who, "stock");
                line += wrap(form, i, 'w', line, at + 2, c.text_end - at - 4, who);
            }
            /* What the setting does, whole, under it. */
            if (row->field && row->kind != ROW_ITEM && !row->brief) {
                char help[1600];
                field_describe(row->field, help, sizeof help);
                line += wrap(form, i, 'd', line, at + 2, c.text_end - at - 2, help);
            }
            break;
        }
        }
        if (line == first) line = first + 1;
        form->row_lines[i] = (short)(line - first);
    }
    form->line_count = line;
}

/* ---- painting -------------------------------------------------------- */

/* What gives a row one of the shared data: bright where it has one. */
static void data_mark(const Studio *studio, const Form *form, const Row *row, int index, const ArgandKitInk *ink, ArgandKitHits *hits, int x, int y)
{
    if (!row->given && !takes_data(studio, row)) return;
    const ArgandKitStory *s = argand_kit_now();
    argand_kit_text(ink, x, y, "=", row->given ? s->c : s->faint);
    argand_kit_hits_add(hits, ink, x - 1, y, 3, 1, HIT_FORM, hit_data(form, index, SUB_DATA));
}

void form_paint(Studio *studio, Form *form, const ArgandKitInk *ink, int x, int y, int w, int h, ArgandKitHits *hits, bool describe)
{
    (void)describe;
    const ArgandKitStory *s = argand_kit_now();
    const ArgandRgba none = {0, 0, 0, 0};
    form_layout(studio, form, x, w - 1);
    const Columns c = columns_of(x, w - 1);
    form->visible = h;
    form->paint_x = x + ink->ox;
    form->paint_y = y + ink->oy;
    form->paint_w = w;
    form->paint_at = x;
    /* The focused row in view, whole when it fits, until the wheel moves the rows: another row in focus, or a key for
     * this one, brings it back. */
    if (form->focus != form->loose_focus) form->loose = false;
    if (!form->loose && form->focus >= 0 && form->focus < form->count) {
        const int top = form->row_line[form->focus], bottom = top + form->row_lines[form->focus];
        if (top < form->scroll) form->scroll = top;
        if (bottom > form->scroll + h) form->scroll = bottom - h < top ? bottom - h : top;
    }
    if (form->scroll > form->line_count - h) form->scroll = form->line_count - h;
    if (form->scroll < 0) form->scroll = 0;
    if (form->focus < 0) form->rest = form->scroll;
    const bool editing = studio->editing && studio->edit_form == form;
    for (int i = 0; i < form->count; ++i) {
        const Row *row = &form->rows[i];
        const int top = form->row_line[i] - form->scroll, lines = form->row_lines[i];
        const bool clicks = row->kind != ROW_SECTION && (row->kind != ROW_NOTE || row->items > LIST_PAGE);
        if (clicks ? !argand_kit_hits_rows(hits, ROWS_FORM, &form->scroll, y + top, lines, y, h) : top + lines <= 0 || top >= h) continue;
        const bool focus = i == form->focus;
        const int ry = y + top, lx = label_x(&c, row);
        if (row->kind == ROW_SECTION || row->kind == ROW_NOTE) {
            if (row->kind == ROW_NOTE && row->items > LIST_PAGE && top >= 0) {
                argand_kit_text(ink, x + w - 13, ry, "\xe2\x80\xb9 prev", s->dim);
                argand_kit_text(ink, x + w - 7, ry, "next \xe2\x80\xba", s->dim);
                argand_kit_hits_add(hits, ink, x + w - 13, ry, 6, 1, HIT_FORM, hit_data(form, i, SUB_UP));
                argand_kit_hits_add(hits, ink, x + w - 7, ry, 6, 1, HIT_FORM, hit_data(form, i, SUB_DOWN));
            }
        } else {
            /* The row's lines: focus and a hit on each. */
            for (int k = 0; k < lines; ++k) {
                if (top + k < 0 || top + k >= h) continue;
                if (focus || (row->kind == ROW_PART && row->set)) argand_kit_fill(ink, x + 1, ry + k, w - 2, 1, argand_kit_alpha(s->raised, focus ? 0.9 : 0.95));
                if (focus) argand_kit_clear(ink, x + 1, ry + k, 1, 1, s->c);  /* the row the keys go to */
                argand_kit_hits_add(hits, ink, x + 1, ry + k, w - 2, 1, HIT_FORM, hit_data(form, i, row->kind == ROW_ACTION ? SUB_ALL : SUB_BODY));
            }
            if (focus && (form != &studio->desk || studio_desk_has_keys())) argand_kit_hits_chosen(hits, ink);
        }
        if (top < 0) goto segments;
        /* What sits on the row's first line besides its text: fold marks, swatches, controls. */
        switch (row->kind) {
        case ROW_PART: argand_kit_glyph(ink, lx, ry, row->set ? "\xe2\x96\xb8" : " ", s->c, none); break;
        case ROW_RESOURCE: argand_kit_glyph(ink, lx, ry, "\xe2\x97\x87", s->c, none); break;
        case ROW_ACTION: break;
        case ROW_GROUP: case ROW_LIST: case ROW_ITEM: case ROW_VALUE: {
            const bool folds = row->kind == ROW_GROUP || row->kind == ROW_LIST || color_folds(row) ||
                               (row->kind == ROW_ITEM && (row->value_kind == FIELD_OBJECT || row->value_kind == FIELD_TUPLE));
            if (folds) argand_kit_glyph(ink, lx, ry, row->open ? "\xe2\x96\xbe" : "\xe2\x96\xb8", s->dim, none);
            if (row->kind == ROW_LIST) {
                argand_kit_fill(ink, c.text_end - 8, ry, 7, 1, argand_kit_alpha(s->raised, 0.95));
                argand_kit_text(ink, c.text_end - 7, ry, "+ add", s->c);
                argand_kit_hits_add(hits, ink, c.text_end - 8, ry, 7, 1, HIT_FORM, hit_data(form, i, SUB_ADD));
                data_mark(studio, form, row, i, ink, hits, c.text_end - 11, ry);
            }
            if (row->kind == ROW_ITEM) {
                /* Move up, move down, remove: three cells each to press, side by side. */
                const int ax = x + w - 9;
                argand_kit_glyph(ink, ax, ry, "\xe2\x86\x91", row->item > 0 ? s->dim : s->line, none);
                argand_kit_glyph(ink, ax + 3, ry, "\xe2\x86\x93", row->item + 1 < row->items ? s->dim : s->line, none);
                argand_kit_glyph(ink, ax + 6, ry, "\xc3\x97", s->bad, none);
                argand_kit_hits_add(hits, ink, ax - 1, ry, 3, 1, HIT_FORM, hit_data(form, i, SUB_UP));
                argand_kit_hits_add(hits, ink, ax + 2, ry, 3, 1, HIT_FORM, hit_data(form, i, SUB_DOWN));
                argand_kit_hits_add(hits, ink, ax + 5, ry, 3, 1, HIT_FORM, hit_data(form, i, SUB_REMOVE));
            }
            if (row->kind == ROW_GROUP && row->moving) {
                argand_kit_glyph(ink, x + w - 6, ry, "\xe2\x88\xbf", s->d, none);
                argand_kit_hits_add(hits, ink, x + w - 7, ry, 3, 1, HIT_FORM, hit_data(form, i, SUB_WAVE));
            }
            if (row->kind != ROW_VALUE && !(row->kind == ROW_ITEM && !folds)) break;
            /* The value's line: a swatch, a pick mark, and key and wave. */
            int vy = ry;
            for (int k = 0; k < form->segment_count; ++k)
                if (form->segments[k].row == i && form->segments[k].part == 'v') { vy = y + form->segments[k].line - form->scroll; break; }
            if (row->value_kind == FIELD_COLOR && !(focus && editing)) {
                char *value = form_value(studio, row);
                ArgandRgba color;
                if (value && color_rgba(value, &color)) {
                    if (color.alpha < 255) { argand_kit_fill(ink, c.value_x, vy, 1, 1, s->faint); argand_kit_fill(ink, c.value_x + 1, vy, 1, 1, s->dim); }
                    argand_kit_fill(ink, c.value_x, vy, 2, 1, color);
                }
                free(value);
                if (color_opens(row)) argand_kit_hits_add(hits, ink, c.value_x, vy, c.value_end - c.value_x, 1, HIT_FORM, hit_data(form, i, SUB_COLOR));
            }
            if (picks(row) && !callbacks_none(row) && !(focus && editing)) argand_kit_glyph(ink, c.value_end + 1, vy, "\xe2\x96\xbe", s->dim, none);
            const bool keys = (row->value_kind == FIELD_NUMBER || row->value_kind == FIELD_INTEGER ||
                               (row->value_kind == FIELD_COLOR && !row->moving)) && !row->special && row->kind == ROW_VALUE;
            if (keys && !row->screen && !row->resource && !strstr(row->path, ".expression.")) {
                argand_kit_glyph(ink, x + w - 3, vy, row->keyed ? "\xe2\x97\x86" : "\xe2\x97\x87", row->keyed ? s->d : s->faint, none);
                argand_kit_hits_add(hits, ink, x + w - 4, vy, 3, 1, HIT_FORM, hit_data(form, i, SUB_KEY));
                if (!row->geometry && !row->keyed && row->value_kind != FIELD_COLOR) {
                    argand_kit_glyph(ink, x + w - 6, vy, "\xe2\x88\xbf", s->faint, none);
                    argand_kit_hits_add(hits, ink, x + w - 7, vy, 3, 1, HIT_FORM, hit_data(form, i, SUB_WAVE));
                }
            }
            data_mark(studio, form, row, i, ink, hits, picks(row) ? x + w - 6 : c.value_end + 1, vy);
            break;
        }
        default: break;
        }
    segments:
        if (form->track_line[i] >= 0) {
            const int sy = y + form->track_line[i] - form->scroll, tx = form->track_x[i], tw = form->track_w[i];
            if (sy >= y && sy < y + h) {
                const Slide slide = row_slide(studio, row, form->track_known[i] ? form->track_value[i] : 0.0);
                /* A track that goes on from the value keeps its knob under the pointer while it is dragged. */
                const bool dragged = focus && studio->drag == DRAG_SLIDE && studio->scrub_form == form && !slide.ranged;
                const int knob = dragged ? studio->slide_cell : form->track_known[i] || !slide.ranged ? slide_knob(&slide, form->track_value[i], tw) : -1;
                slide_paint(ink, tx, sy, tw, &slide, knob, row->set, focus);
                argand_kit_hits_area(hits, ink, tx, sy, tw, 1, HIT_FORM, hit_data(form, i, SUB_TRACK));      /* where on it matters: the row has the same by key */
            }
        }
        /* The text, exactly as laid out. */
        for (int k = 0; k < form->segment_count; ++k) {
            const Segment *seg = &form->segments[k];
            if (seg->row != i) continue;
            const int sy = y + seg->line - form->scroll;
            if (sy < y || sy >= y + h) continue;
            ArgandRgba fg = s->text;
            switch (seg->part) {
            case 'h': argand_kit_spaced(ink, seg->x, sy, seg->text, s->faint); continue;
            case 'n': fg = row->items < 0 ? s->text : s->faint; break;
            case 'a': fg = s->c; argand_kit_fill(ink, seg->x - 1, sy, argand_kit_measure(seg->text, 0) + 2, 1, argand_kit_alpha(s->raised, 0.95)); break;
            case 'p': fg = row->set ? s->bright : s->text; break;
            case 'o': fg = s->c; break;
            case 'l': fg = focus ? s->bright : row->set ? s->text : s->dim; break;
            case 'd': fg = s->faint; break;
            case 'w':
                /* Set here: bright, and x puts back what the component gives. */
                fg = row->origin == PACK_ORIGIN_HERE ? s->bright : row->origin == PACK_ORIGIN_BASE ? s->dim : s->faint;
                if (row->origin == PACK_ORIGIN_HERE) {
                    const int ex = seg->x + argand_kit_measure(seg->text, 0) + 2;
                    argand_kit_glyph(ink, ex, sy, "x", s->c, none);
                    argand_kit_hits_add(hits, ink, ex - 1, sy, 3, 1, HIT_FORM, hit_data(form, i, SUB_BACK));
                }
                break;
            case 'c': fg = row->items ? s->text : s->faint; break;
            case 's': fg = row->moving ? s->d : s->dim; break;
            case 'v':
                if (focus && editing) {
                    argand_kit_fill(ink, seg->x - 1, sy, c.value_end - seg->x + 2, 1, s->ink);
                    /* All of it chosen: typing replaces it. */
                    fg = studio->edit_all ? s->ink : s->bright;
                    if (studio->edit_all) argand_kit_fill(ink, seg->x, sy, argand_kit_measure(seg->text, 0), 1, s->c);
                }
                else if (row->moving || row->keyed) fg = s->d;
                else if (!row->set && !row->screen && !row->special) fg = s->faint;
                else if (row->value_kind == FIELD_BOOLEAN) fg = strstr(seg->text, "on") ? s->c : s->dim;
                else if (row->special == SPECIAL_FILE || row->special == SPECIAL_PENDING || row->special == SPECIAL_OBJ) fg = s->dim;
                break;
            default: break;
            }
            /* A name just opened for editing is selected whole: the first character typed replaces it. */
            const bool selected = seg->part == 'v' && focus && editing && studio->edit_all;
            if (selected) argand_kit_fill(ink, seg->x, sy, argand_kit_measure(seg->text, 0), 1, s->c);
            argand_kit_text(ink, seg->x, sy, seg->text, selected ? s->ink : fg);
        }
        if (focus && editing && top >= 0 && ((int)(ink->t * 2.0)) % 2 == 0) {
            int cx = c.value_x, cy = ry;
            size_t from = 0;
            bool placed = false;
            for (int k = 0; k < form->segment_count; ++k) {
                const Segment *seg = &form->segments[k];
                if (seg->row != i || seg->part != 'v') continue;
                const size_t start = typed_start(studio, seg, from), length = strlen(seg->text);
                if (placed && start > studio->edit_at) break;
                const size_t into = studio->edit_at <= start ? 0 : studio->edit_at - start;
                cx = seg->x + measure_bytes(seg->text, into < length ? into : length);
                cy = y + seg->line - form->scroll;
                from = start + length;
                placed = true;
            }
            if (cy >= y && cy < y + h) {
                /* At the end a bar; in the text the character it is before, inverted, so that it is still read. */
                char under[8] = "";
                const char *next = studio->edit + studio->edit_at;
                if ((unsigned char)*next > ' ') {
                    size_t n = 1;
                    while (n < sizeof under - 1 && ((unsigned char)next[n] & 0xc0) == 0x80) ++n;
                    snprintf(under, sizeof under, "%.*s", (int)n, next);
                }
                if (under[0] && cx < c.value_end) { argand_kit_fill(ink, cx, cy, argand_kit_measure(under, 0), 1, s->c); argand_kit_text(ink, cx, cy, under, s->ink); }
                else argand_kit_glyph(ink, cx, cy, "\xe2\x96\x8f", s->c, none);
            }
        }
    }
    if (form->line_count > h) {
        /* Where the visible lines sit in the whole. */
        const int len = h * h / form->line_count > 1 ? h * h / form->line_count : 1;
        const int at = (int)((double)form->scroll / (double)(form->line_count - h) * (h - len) + 0.5);
        for (int j = 0; j < h; ++j) argand_kit_glyph(ink, x + w - 1, y + j, j >= at && j < at + len ? "\xe2\x94\x83" : "\xe2\x94\x82", j >= at && j < at + len ? s->dim : s->line, none);
    }
}

/* Text in lines no wider than w, whole; the lines used. */
static int paint_wrapped(const ArgandKitInk *ink, int x, int y, int w, const char *text, ArgandRgba fg)
{
    static Form scratch;
    scratch.segment_count = 0;
    const int lines = wrap(&scratch, 0, 'd', 0, x, w, text);
    for (int k = 0; k < scratch.segment_count; ++k) argand_kit_text(ink, scratch.segments[k].x, y + scratch.segments[k].line, scratch.segments[k].text, fg);
    return lines;
}

/* The configurator: what is selected, what it is, and its form. */
void desk_paint(Studio *studio, const ArgandKitInk *ink, int x, int y, int w, int h)
{
    const ArgandKitStory *s = argand_kit_now();
    char name[64] = "", kind[48] = "", words[400];
    const char *about = NULL;
    if (studio->pending_op[0]) {
        snprintf(name, sizeof name, "new %s", resource_name(studio->pending_op));
        about = resource_what(studio->pending_op);
    } else if (studio->resource >= 0 && studio->resource < studio->project.command_count) {
        command_op_id(studio->project.commands[studio->resource], kind, sizeof kind, name, sizeof name);
        snprintf(words, sizeof words, "%s %s", resource_what(kind), resource_where(kind));
        about = words;
        char label[48];
        resource_label(kind, label, sizeof label);
        snprintf(kind, sizeof kind, "%s", label);
    } else if (studio->selected < 0 || studio->selected >= studio->project.count) {
        snprintf(name, sizeof name, "%s", studio->project.name);
        snprintf(kind, sizeof kind, "the screen");
        about = "Its name, size, background and note, and the resources its pieces share. Components to place on it are under BUILD.";
    } else {
        const Piece *piece = &studio->project.pieces[studio->selected];
        const Op *op;
        desk_target(studio, &op);
        snprintf(name, sizeof name, "%s", piece->id);
        if (studio->part >= 0 && studio->part < piece->part_count) command_op_id(piece->parts[studio->part], NULL, 0, name, sizeof name);
        snprintf(kind, sizeof kind, "%s", op ? op->name : piece->op);
        about = op ? op->help : NULL;
    }
    int line = y;
    argand_kit_text(ink, x + 2, line, name, s->bright);
    if (kind[0]) {
        if (x + 4 + argand_kit_measure(name, 0) + argand_kit_measure(kind, 0) < x + w - 1) argand_kit_text(ink, x + 4 + argand_kit_measure(name, 0), line, kind, s->c);
        else argand_kit_text(ink, x + 2, ++line, kind, s->c);
    }
    ++line;
    if (about) line += paint_wrapped(ink, x + 2, line, w - 4, about, s->dim);
    ++line;
    Form *form = &studio->desk;
    form_paint(studio, form, ink, x, line, w, y + h - line, &studio->hits, true);
}

/* ---- input ----------------------------------------------------------- */

/* The list of what a value can come from. */
static int data_offered;            /* how many are made; 0: make them */

static void row_data_open(Studio *studio, Form *form, int index, int x)
{
    const Row *row = &form->rows[index];
    if (row->keyed) { studio_status(studio, false, "%s is keyed. Take its keys away (k) and it can come from the shared data.", row->label); return; }
    if (!row->given && !takes_data(studio, row)) {
        studio_status(studio, false, project_is_wide(&studio->project) ? "%s does not take a value from the shared data." : "%s can come from data once the project has some to share, or a second screen.",
                      row->label[0] ? row->label : "This row");
        return;
    }
    Row asked = *row;
    asked.special = SPECIAL_DATA;
    data_offered = 0;
    if (picker_count(studio, &asked) < 1) { studio_status(studio, false, "Nothing of the shared data fits %s, and no part of another screen gives such a thing.", row->label); return; }
    picker_open(studio, form, &asked, x, form->paint_y + form->row_line[index] - form->scroll + 1);
}

static void begin_edit(Studio *studio, Form *form, const Row *row)
{
    char *value = row->special == SPECIAL_FILE || row->special == SPECIAL_OBJ ? NULL : form_value(studio, row);
    char text[sizeof studio->edit] = "";
    if (value && !row->moving) {
        if (value[0] == '"' && !sj_string(value, text, sizeof text)) {
            /* Opened cut, it would be kept cut. */
            studio_status(studio, false, "%s is longer than the %zu bytes a row types. It stays as it is.", row->label, sizeof text - 1);
            free(value);
            return;
        }
        if (row->value_kind == FIELD_MAP && !sj_named_numbers_text(value, text, sizeof text)) {
            studio_status(studio, false, "%s holds an expression, or more than a row types. It stays as it is.", row->label);
            free(value);
            return;
        }
        double us;
        if (row_seconds(row) && sj_number(value, &us)) seconds_text(us, text, sizeof text);
        else if (value[0] != '"' && value[0] != '{' && value[0] != '[') snprintf(text, sizeof text, "%s", value);
    }
    free(value);
    typing_start(studio, form, text);
    /* An empty text left empty is no change. */
    if (row->value_kind == FIELD_STRING && !row->special) studio->edit_touched = false;
}

/* A press on the value being typed puts the caret there. */
static void typing_press(Studio *studio, const Form *form, int index, int x, int y)
{
    const int line = y - form->paint_y + form->scroll, cell = x - form->paint_x + form->paint_at;
    size_t from = 0, at = strlen(studio->edit);
    for (int k = 0; k < form->segment_count; ++k) {
        const Segment *seg = &form->segments[k];
        if (seg->row != index || seg->part != 'v') continue;
        const size_t start = typed_start(studio, seg, from), length = strlen(seg->text);
        from = start + length;
        if (seg->line != line) continue;
        for (at = start; at < from;) {
            size_t next = at + 1;
            while (next < from && ((unsigned char)studio->edit[next] & 0xc0) == 0x80) ++next;
            if (seg->x + measure_bytes(seg->text, next - start) > cell) break;
            at = next;
        }
        break;
    }
    studio->edit_at = at;
    studio->edit_all = false;
}

/* A number that was not taken as it was typed is said, with why. */
static void say_kept(Studio *studio, const Row *row, double typed)
{
    char *value = form_value(studio, row);
    double held;
    /* #rrggbbaa holds an alpha to a step of 256. */
    if (value && !(row->special == SPECIAL_ALPHA && sj_number(value, &held) && fabs(held - typed) < 0.003) && sj_number(value, &held) && fabs(held - typed) > 1e-9 * (fabs(typed) > 1.0 ? fabs(typed) : 1.0))
    {
        char shown[64];
        if (row_seconds(row)) { seconds_text(held, shown, sizeof shown - 2); strcat(shown, " s"); }
        else snprintf(shown, sizeof shown, "%s", value);
        studio_status(studio, false, "%s is %s: %s.", row->label, shown,
                      row->value_kind == FIELD_INTEGER && held == floor(typed + 0.5) ? "it takes whole numbers" : held < typed ? "that is the most it takes here" : "that is the least it takes");
    }
    free(value);
}

/* What was typed on the row in focus, as a value of the row's type and never JSON: false when the row does not take it, with the reason in the status line. */
static bool commit_row(Studio *studio, Form *form)
{
    if (form->focus < 0 || form->focus >= form->count) return true;
    const Row row = form->rows[form->focus];
    const char *typed = studio->edit;
    if (row.special == SPECIAL_RENAME) { studio->status_bad = false; resource_rename(studio, typed); return !studio->status_bad; }
    if (row.special == SPECIAL_FILE) {
        char op[32] = "";
        if (studio->resource >= 0 && studio->resource < studio->project.command_count)
            command_op_id(studio->project.commands[studio->resource], op, sizeof op, NULL, 0);
        studio->status_bad = false;
        if (typed[0] && !strcmp(op, "tdf-font")) tdf_load(studio, typed, true, NULL);
        else if (typed[0]) resource_load_file(studio, typed);
        return !studio->status_bad;
    }
    if (row.special == SPECIAL_OBJ) return !typed[0] || (!strcmp(row.path, PICTURE_ROW) ? picture_load(studio, typed) : model_load_obj(studio, typed));
    if (row.special == SPECIAL_PENDING) {
        if (!typed[0]) return true;
        char op[32];
        snprintf(op, sizeof op, "%s", studio->pending_op);
        const Row assign = studio->pending_assign;
        const bool assigns = studio->pending_assigns;
        studio->pending_op[0] = 0;
        const bool made = !strcmp(op, "tdf-font") ? tdf_load(studio, typed, false, assigns ? &assign : NULL)
                                                  : resource_create(studio, op, typed, assigns ? &assign : NULL);
        if (!made && studio->status_bad) {
            /* Not read: ask again. */
            snprintf(studio->pending_op, sizeof studio->pending_op, "%s", op);
            return false;
        }
        return true;
    }
    /* A place, a size and the screen's own values have no default to go back to: nothing typed keeps the value. */
    if (!typed[0] && row.value_kind != FIELD_STRING && (row.geometry || row.screen)) {
        studio_status(studio, false, "%s is as it was: nothing was typed.", row.label);
        return true;
    }
    if (!typed[0] && row.moving) { studio_status(studio, false, "%s moves still: nothing was typed.", row.label); return true; }
    if (!typed[0] && row.value_kind != FIELD_STRING) return !row.set || form_set(studio, &row, NULL);
    if (row.screen && !strcmp(row.path, "name") && strlen(typed) >= sizeof studio->project.name) {
        studio_status(studio, true, "A name holds %zu bytes, and this one has %zu. Type a shorter one.", sizeof studio->project.name - 1, strlen(typed));
        return false;
    }
    char *value = NULL;
    int held = 0;
    bool limited = false;
    double asked = NAN;
    switch (row.value_kind) {
    case FIELD_NUMBER: case FIELD_INTEGER: {
        double number;
        Row still = row;
        still.moving = false;
        if (row_seconds(&still)) {
            /* What moves with time is held still at a time typed the same way. */
            if (!seconds_read(typed, &number)) { studio_status(studio, true, "%s takes a time in seconds: 4, 0.25 or 250 ms.", row.label); return false; }
        } else if (!sj_number(typed, &number) || !isfinite(number)) { studio_status(studio, true, "%s takes a number.", row.label); return false; }
        asked = number;
        if (row.field && row.field->bounded) number = argand_kit_clamp(number, row.field->minimum, row.field->maximum);
        if (row.geometry) {
            int least, most;
            geometry_limits(studio, &row, &least, &most);
            if (number > most) { number = most; limited = true; held = most; }
        }
        if (row.value_kind == FIELD_INTEGER) number = floor(number + 0.5);
        char text[64];
        sj_number_text(number, text, sizeof text);
        value = sj_dup(text);
        break;
    }
    case FIELD_COLOR: {
        const bool hex_only = row.field && row.field->hex_only;
        value = color_typed(typed, hex_only);
        if (!value) {
            studio_status(studio, true, hex_only ? "%s takes a colour as #rrggbb." : "%s takes #rrggbb or #rrggbbaa, or a space and its channels: oklch 0.7 0.12 250, hsl 200 0.5 0.6 0.8.",
                          row.label);
            return false;
        }
        break;
    }
    case FIELD_MAP:
        value = sj_named_numbers(typed);
        if (!value) {
            studio_status(studio, true, "%s takes names with their numbers, each name once: level 0.5, tint 1 0.3 0.2.", row.label);
            return false;
        }
        break;
    default: value = sj_quote(typed); break;
    }
    const bool set = value && form_set(studio, &row, value);
    free(value);
    if (set && limited && !row.keyed && geometry_index(row.path) < 2)
        studio_status(studio, false, "%s is %d, the last %s of the screen: farther off, nothing of the piece would show.", row.label, held,
                      geometry_index(row.path) ? "row" : "column");
    else if (set && limited)
        studio_status(studio, false, "%s is %d, as far as a piece goes: the largest screen is %d by %d cells.", row.label, held, PROJECT_COLUMNS_MAX, PROJECT_ROWS_MAX);
    else if (set && isfinite(asked)) {
        Row kept = row;
        kept.moving = false;
        say_kept(studio, &kept, asked);
    }
    return set;
}

void form_keep(Studio *studio)
{
    if (studio->editing) (void)form_commit(studio, true);
}

bool form_commit(Studio *studio, bool stay)
{
    Form *form = studio->edit_form ? studio->edit_form : &studio->desk;
    if (!studio->editing) return true;
    studio->editing = false;
    if (!studio->edit_touched) return true;
    const bool taken = commit_row(studio, form);
    if (!taken && stay) studio->editing = true;
    return taken;
}

/* The number a row holds, or its default, or zero. */
static double row_number(const Studio *studio, const Row *row)
{
    char *value = form_value(studio, row);
    double number = 0.0;
    if (value) sj_number(value, &number);
    else if (row->field && row->field->fallback[0]) sj_number(row->field->fallback, &number);
    free(value);
    return number;
}

static void set_number(Studio *studio, const Row *row, double number)
{
    if (row->field && row->field->bounded) number = argand_kit_clamp(number, row->field->minimum, row->field->maximum);
    if (row->value_kind == FIELD_INTEGER) number = floor(number + 0.5);
    char text[64], *current = form_value(studio, row);
    sj_number_text(number, text, sizeof text);
    if (!current || strcmp(current, text)) form_set(studio, row, text);
    free(current);
}

/* A step of a number, by presses of an arrow or notches of the wheel. */
static void step(Studio *studio, const Row *row, double presses, uint32_t modifiers)
{
    const double number = row_number(studio, row);
    const Slide slide = row_slide(studio, row, number);
    set_number(studio, row, number + presses * slide_key(&slide, modifiers));
}

static void toggle(Studio *studio, const Row *row)
{
    char *value = form_value(studio, row);
    bool on = value && !strcmp(value, "true");
    if (!value && row->field && !strcmp(row->field->fallback, "true")) on = true;
    form_set(studio, row, on ? "false" : "true");
    free(value);
}

/* What an action row does. */
static void action(Studio *studio, Form *form, int index, int x)
{
    const Row row = form->rows[index];
    switch (row.special) {
    case SPECIAL_NEW: picker_open(studio, form, &form->rows[index], x, 0); return;
    case SPECIAL_DELETE: resource_delete(studio); return;
    case SPECIAL_PENDING: studio_back(studio); return;
    case SPECIAL_KEEP: case SPECIAL_BASE: {
        char message[600];
        const bool ok = (row.special == SPECIAL_KEEP ? pack_keep_selection : pack_change_base)(studio, message, sizeof message);
        studio_status(studio, !ok, "%s", message);
        return;
    }
    default: options_open(studio); return;
    }
}

/* The next choice the element takes, from at in a direction: the ones it would refuse are passed by. */
static void step_choice(Studio *studio, const Row *row, int at, int direction)
{
    const int n = row->field->choice_count;
    for (int k = 1; k < n; ++k) {
        const int next = ((at + direction * k) % n + n) % n;
        char *quoted = choice_json(row->field, next);
        const bool taken = quoted && form_accepts(studio, row, quoted, NULL, 0);
        if (taken) form_set(studio, row, quoted);
        free(quoted);
        if (taken) return;
    }
    studio_status(studio, false, "%s takes no other value with these options.", row->label);
}

/* A part of the piece on the desk, or with -1 the piece itself again. */
static void part_select(Studio *studio, Form *form, int part)
{
    if (part < 0) { if (studio->part >= 0) studio_back(studio); return; }
    if (studio->part < 0) studio_deeper(studio);
    studio->part = part;
    form->focus = -1;
}

void form_press(Studio *studio, Form *form, int data, int x, int y, bool secondary)
{
    const int index = (data >> 8) & 0xffff, sub = data & 0xff;
    edits_release(studio);
    if (index < 0 || index >= form->count) return;
    if (studio->editing && index == form->focus && studio->edit_form == form && sub == SUB_BODY) { typing_press(studio, form, index, x, y); return; }
    /* The line of a number says the number anew; whatever else is pressed, what was typed is taken first. */
    if (studio->editing && !(index == form->focus && studio->edit_form == form && sub == SUB_TRACK)) (void)form_commit(studio, false);
    if (index >= form->count) return;
    const Row row = form->rows[index];
    const int before = form->focus;
    form->focus = index;
    switch (sub) {
    case SUB_KEY: key_toggle(studio, &row); return;
    case SUB_BACK: (void)put_back(studio, &row); return;
    case SUB_WAVE: form_wave(studio, form); return;
    case SUB_ALL: action(studio, form, index, x); return;
    case SUB_ADD: list_change(studio, form, &row, SUB_ADD); return;
    case SUB_UP: case SUB_DOWN:
        if (row.kind == ROW_NOTE) {
            const int at = row.item + (sub == SUB_UP ? -LIST_PAGE : LIST_PAGE);
            if (at >= 0 && at < row.items) set_page(form, row.path, at);
        } else list_change(studio, form, &row, sub);
        return;
    case SUB_REMOVE: list_change(studio, form, &row, SUB_REMOVE); return;
    case SUB_COLOR: colors_open(studio, &row); return;
    case SUB_DATA: row_data_open(studio, form, index, x); return;
    case SUB_TRACK:
        /* The value moves to where the track is pressed and follows the pointer until it is let go. A press on the
         * knob takes hold of it where it is. */
        studio->editing = false;
        studio->drag_row = row;
        studio->scrub_form = form;
        studio->slide_from = row_number(studio, &row);
        studio->slide = row_slide(studio, &row, studio->slide_from);
        studio->slide_x = form->track_x[index] + form->paint_x - form->paint_at;
        studio->slide_w = form->track_w[index];
        studio->slide_cell = form->track_known[index] || !studio->slide.ranged ? slide_knob(&studio->slide, studio->slide_from, studio->slide_w) : -1;
        if (row.keyed) studio_hold_still(studio);
        edits_hold(studio);
        studio_drag_start(studio, DRAG_SLIDE);
        form_slide(studio, x);
        return;
    default: break;
    }
    switch (row.kind) {
    case ROW_PART:
        form->focus = before;           /* the desk is left as it was, to come back to */
        part_select(studio, form, row.part);
        studio->key_lane = studio->key_index = -1;
        return;
    case ROW_ACTION: action(studio, form, index, x); return;
    case ROW_RESOURCE: form->focus = before; resource_select(studio, row.item); return;
    case ROW_GROUP: case ROW_LIST: if (row.given) row_data_open(studio, form, index, x); else toggle_open(form, row.path); return;
    case ROW_ITEM:
        if (row.value_kind == FIELD_OBJECT || row.value_kind == FIELD_TUPLE) { toggle_open(form, row.path); return; }
        break;
    case ROW_VALUE: break;
    default: return;
    }
    if (row.given) { row_data_open(studio, form, index, x); return; }
    if (row.moving) { studio_status(studio, false, "%s moves with time; type a number to hold it still.", row.label); begin_edit(studio, form, &row); return; }
    if (row.special == SPECIAL_RENAME || row.special == SPECIAL_FILE || row.special == SPECIAL_PENDING || row.special == SPECIAL_OBJ) { begin_edit(studio, form, &row); return; }
    switch (row.value_kind) {
    case FIELD_BOOLEAN: toggle(studio, &row); break;
    case FIELD_CHOICE: case FIELD_RESOURCE: case FIELD_CALLBACK: case FIELD_ELEMENT: case FIELD_PATH: case FIELD_MEMBER: case FIELD_NAMED:
        if (secondary && row.value_kind == FIELD_CHOICE) {
            /* The previous choice, without the list. */
            char *value = form_value(studio, &row), current[64] = "";
            choice_text(row.field, value, current, sizeof current);
            free(value);
            int at = 0;
            for (int i = 0; i < row.field->choice_count; ++i) if (!strcmp(row.field->choices[i], current)) at = i;
            step_choice(studio, &row, at, -1);
        } else picker_open(studio, form, &form->rows[index], x, 0);
        break;
    case FIELD_NUMBER: case FIELD_INTEGER:
        studio->drag_row = row;
        studio->scrub_from = row_number(studio, &row);
        studio->scrub_x = x;
        studio->scrub_form = form;
        if (row.keyed) studio_hold_still(studio);
        edits_hold(studio);
        studio_drag_start(studio, DRAG_SCRUB);
        break;
    case FIELD_COLOR:
        /* A click on the name folds its parts open; on the colour, or Enter, it opens the picker. */
        if (color_folds(&row) && row.kind == ROW_VALUE) toggle_open(form, row.path);
        break;
    default: begin_edit(studio, form, &row); break;
    }
}

void form_scrub(Studio *studio, int x)
{
    const Row row = studio->drag_row;
    const Slide slide = row_slide(studio, &row, studio->scrub_from);
    set_number(studio, &row, studio->scrub_from + (double)(x - studio->scrub_x) * slide.key);
}

void form_slide(Studio *studio, int x)
{
    const Row row = studio->drag_row;
    int cell = x - studio->slide_x;
    cell = cell < 0 ? 0 : cell >= studio->slide_w ? studio->slide_w - 1 : cell;
    if (cell == studio->slide_cell) return;
    studio->slide_cell = cell;
    set_number(studio, &row, slide_value(&studio->slide, studio->slide_from, cell, studio->slide_w));
}

void form_release(Studio *studio, int x)
{
    /* A second click on the same number edits it as text; the first only focuses it. */
    edits_release(studio);
    Form *form = studio->scrub_form ? studio->scrub_form : &studio->desk;
    static int last_row = -1;
    static Form *last_form;
    static ArgandTimeUs last_at;
    if (x != studio->scrub_x || form->focus < 0) return;
    /* Enter on a row that Tab went to is not the first of two clicks: it is typed over at once. */
    const bool by_key = argand_tree_focus_stop(studio->tree, &(ArgandNodeId){0}, &(ArgandFocusStop){0});
    if (by_key || (last_row == form->focus && last_form == form && studio->now - last_at < 450000)) {
        begin_edit(studio, form, &form->rows[form->focus]);
        last_row = -1;
    } else {
        last_row = form->focus;
        last_form = form;
        last_at = studio->now;
    }
}

void form_loosen(Form *form)
{
    form->rest = form->scroll;
    form->loose = true;
    form->loose_focus = form->focus;
}

/* The wheel moves the rows, whatever is in focus. It steps a number only over the one being typed on: what is typed so
 * far is taken first, and the row stays open. */
void form_wheel(Studio *studio, Form *form, int index, int dy)
{
    if (studio->editing && studio->edit_form == form && index >= 0 && index == form->focus && index < form->count && row_slides(&form->rows[index])) {
        const Row row = form->rows[index];
        if (!form_commit(studio, true)) return;
        step(studio, &row, -dy, 0);
        begin_edit(studio, form, &row);
        return;
    }
    form->scroll += dy * 2;
    form_loosen(form);
}

/* Whether the row being typed on keeps the ends of lines: text does, but for the screen's name. */
static bool typing_lines(const Studio *studio)
{
    const Form *form = studio->edit_form ? studio->edit_form : &studio->desk;
    if (form->focus < 0 || form->focus >= form->count) return false;
    const Row *row = &form->rows[form->focus];
    return row->value_kind == FIELD_STRING && !row->special && !(row->screen && !strcmp(row->path, "name"));
}

void form_text(Studio *studio, const char *bytes, size_t count)
{
    if (studio->edit_form) studio->edit_form->loose = false;
    typing_take(studio, bytes, count, typing_lines(studio));
}

/* Whether a row's value is typed as text: not a switch, a choice or a group. */
static bool row_types(const Row *row)
{
    if (row->kind != ROW_VALUE && row->kind != ROW_ITEM) return false;
    return row->special == SPECIAL_RENAME || row->special == SPECIAL_FILE || row->special == SPECIAL_PENDING || row->special == SPECIAL_OBJ ||
           (!row->special && (row->value_kind == FIELD_NUMBER || row->value_kind == FIELD_INTEGER || row->value_kind == FIELD_STRING ||
                              row->value_kind == FIELD_GLYPH || row->value_kind == FIELD_COLOR || row->value_kind == FIELD_MAP));
}

/* The value of the row in focus to the clipboard: false when it has none, or the clipboard took none. */
static bool copy_row(Studio *studio, const Form *form)
{
    const Row row = form->rows[form->focus];
    if (row.kind != ROW_VALUE && row.kind != ROW_ITEM && row.kind != ROW_GROUP && row.kind != ROW_LIST) return false;
    char *value = row.special == SPECIAL_FILE || row.special == SPECIAL_OBJ ? NULL : form_value(studio, &row);
    if (!value) return false;
    /* Text as it reads and a colour as it is typed; a group or a list as the project's file holds it. */
    const size_t size = strlen(value) + 160;
    char *text = malloc(size);
    if (text) {
        text[0] = 0;
        double us;
        if (row.value_kind == FIELD_COLOR) color_words(value, text, size);
        else if (row_seconds(&row) && sj_number(value, &us)) seconds_text(us, text, size);
        if (!text[0] && (value[0] != '"' || !sj_string(value, text, size))) snprintf(text, size, "%s", value);
    }
    const bool copied = text && studio_copy(studio, text, row.label);
    free(text);
    free(value);
    return copied;
}

bool form_copy(Studio *studio, const Form *form)
{
    if (form->focus < 0 || form->focus >= form->count) return false;
    studio->status_bad = false;
    if (!copy_row(studio, form) && !studio->status_bad) studio_status(studio, false, "%s holds nothing to copy.", form->rows[form->focus].label);
    return true;
}

bool form_cut(Studio *studio, Form *form)
{
    if (form->focus < 0 || form->focus >= form->count) return false;
    studio->status_bad = false;
    if (!copy_row(studio, form)) {
        if (!studio->status_bad) studio_status(studio, false, "%s holds nothing to cut.", form->rows[form->focus].label);
        return true;
    }
    char label[sizeof form->rows[0].label];
    snprintf(label, sizeof label, "%s", form->rows[form->focus].label);
    ArgandEvent clear = {.kind = ARGAND_EVENT_KEY, .at = studio->now};
    clear.data.key = (ArgandKeyInput){.key = ARGAND_KEY_BACKSPACE};
    (void)form_key(studio, form, &clear);
    if (!studio->editing && !studio->status_bad) studio_status(studio, false, "Cut %s.", label);
    return true;
}

bool form_paste(Studio *studio, Form *form, const char *bytes, size_t count)
{
    if (!studio->editing) {
        if (form->focus < 0 || form->focus >= form->count || !row_types(&form->rows[form->focus])) return false;
        typing_start(studio, form, "");
    }
    form_text(studio, bytes, count);
    return true;
}

bool form_take_file(Studio *studio, const char *path, bool in_use)
{
    if (studio->bar_shelf || strlen(path) + 1 > sizeof studio->edit) return false;
    Form *form = studio->editing && studio->edit_form ? studio->edit_form : &studio->desk;
    for (int i = in_use ? form->focus : 0; i >= 0 && i < form->count; ++i) {
        const Row *row = &form->rows[i];
        if (row->special == SPECIAL_FILE || row->special == SPECIAL_PENDING || row->special == SPECIAL_OBJ) {
            form->focus = i;
            typing_start(studio, form, path);
            studio->edit_touched = true;
            form_keep(studio);
            return true;
        }
        if (in_use) break;
    }
    return false;
}

/* Keys a form takes. True when it used the key. */
static bool row_key(Studio *studio, Form *form, const ArgandEvent *event)
{
    const uint32_t code = event->data.key.key;
    if (studio->editing && studio->edit_form == form) {
        if (code == ARGAND_KEY_ENTER) (void)form_commit(studio, true);
        else (void)typing_key(studio, event);
        return true;
    }
    if (code == ARGAND_KEY_UP || code == ARGAND_KEY_DOWN) {
        int next = form->focus;
        do next += code == ARGAND_KEY_UP ? -1 : 1;
        while (next >= 0 && next < form->count &&
               (form->rows[next].kind == ROW_SECTION || form->rows[next].kind == ROW_NOTE));
        if (next >= 0 && next < form->count) form->focus = next;
        return true;
    }
    if (form->focus < 0 || form->focus >= form->count) return false;
    const Row row = form->rows[form->focus];
    const bool numeric = (row.value_kind == FIELD_NUMBER || row.value_kind == FIELD_INTEGER) && (row.kind == ROW_VALUE || row.kind == ROW_ITEM);
    if ((code == '=' && !(event->data.key.modifiers & ~ARGAND_MOD_SHIFT) && takes_data(studio, &row)) || (code == ARGAND_KEY_ENTER && row.given)) { row_data_open(studio, form, form->focus, -1); return true; }
    if ((code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT) && row_slides(&row)) { step(studio, &row, code == ARGAND_KEY_LEFT ? -1 : 1, event->data.key.modifiers); return true; }
    if ((code == ARGAND_KEY_LEFT || code == ARGAND_KEY_RIGHT) && row.kind == ROW_VALUE && row.value_kind == FIELD_CHOICE) {
        char *value = form_value(studio, &row), current[64] = "";
        choice_text(row.field, value, current, sizeof current);
        free(value);
        int at = -1;
        for (int i = 0; i < row.field->choice_count; ++i) if (!strcmp(row.field->choices[i], current)) at = i;
        step_choice(studio, &row, at < 0 ? 0 : at, code == ARGAND_KEY_LEFT ? -1 : 1);
        return true;
    }
    if (code == ARGAND_KEY_ENTER || code == ' ') {
        if (row.kind == ROW_VALUE && row.value_kind == FIELD_BOOLEAN) { toggle(studio, &row); return true; }
        if (code == ' ') return false;
        if (row.kind == ROW_VALUE && picks(&row) && !row.special) { picker_open(studio, form, &form->rows[form->focus], -1, -1); return true; }
        if (row.kind == ROW_VALUE && (row.special == SPECIAL_SPACE || row.special == SPECIAL_GAMUT)) {
            picker_open(studio, form, &form->rows[form->focus], -1, -1);
            return true;
        }
        if (color_opens(&row)) { colors_open(studio, &row); return true; }
        if (row.kind == ROW_VALUE || (row.kind == ROW_ITEM && row.value_kind != FIELD_OBJECT && row.value_kind != FIELD_TUPLE)) {
            begin_edit(studio, form, &row);
            return true;
        }
        if (row.kind == ROW_GROUP || row.kind == ROW_LIST || row.kind == ROW_ITEM) { toggle_open(form, row.path); return true; }
        if (row.kind == ROW_ACTION) { action(studio, form, form->focus, form->paint_x + form->paint_w / 3); return true; }
        if (row.kind == ROW_RESOURCE) { resource_select(studio, row.item); return true; }
        if (row.kind == ROW_PART) { part_select(studio, form, row.part); return true; }
        return false;
    }
    if (code == '+' && (row.kind == ROW_LIST || row.kind == ROW_ITEM)) {
        Row list = row;
        if (row.kind == ROW_ITEM) { char *dot = strrchr(list.path, '.'); if (dot) *dot = 0; list.kind = ROW_LIST; }
        list_change(studio, form, &list, SUB_ADD);
        return true;
    }
    if (code == ARGAND_KEY_BACKSPACE || code == ARGAND_KEY_DELETE) {
        if (row.kind == ROW_ITEM) { list_change(studio, form, &row, SUB_REMOVE); return true; }
        if (put_back(studio, &row)) return true;
        if (row.origin == PACK_ORIGIN_BASE) {
            studio_status(studio, false, "%s is what %s gives it: there is nothing of this piece's own to clear.", row.label, row.who);
            return true;
        }
        if ((row.kind == ROW_VALUE || row.kind == ROW_GROUP || row.kind == ROW_LIST) && !row.geometry && !row.screen &&
            (!row.special || row.special == SPECIAL_ALPHA || row.special == SPECIAL_GAMUT)) {
            form_set(studio, &row, NULL);
            studio_status(studio, false, "%s is back to its default.", row.label);
            return true;
        }
        /* A place, a size and the screen's own values have no default: the key clears the value to type another,
         * and Escape keeps the one it had. */
        if (row.kind == ROW_VALUE && (row.geometry || row.screen)) {
            typing_start(studio, form, "");
            studio_status(studio, false, "%s: type the new value and press Enter. Escape keeps it as it was.", row.label);
            return true;
        }
        /* With a row of the desk in focus the key is the desk's. It is never the stage's Delete, which removes the piece. */
        studio_status(studio, false, "Nothing on this row to clear. To remove a piece, click it on the stage and press Delete.");
        return true;
    }
    /* Typing over a focused value replaces it: digits for a number, anything for text or a colour. */
    if (argand_kit_key_types(event) && (row.kind == ROW_VALUE || row.kind == ROW_ITEM) && code != ' ') {
        const FieldKind kind = row.value_kind;
        /* A point starts a number that takes a fraction; on a whole one it steps the playhead, as anywhere else. */
        const bool digit = (code >= '0' && code <= '9') || code == '-' || code == '+' || (code == '.' && (kind == FIELD_NUMBER || row_seconds(&row)));
        /* A colour is typed from a # or a digit: #rrggbb, or # and a space (#oklch 0.7 0.12 250). A letter is the key it is
         * on any other row: o for all options, c for the code, k to key it. */
        const bool colorish = kind == FIELD_COLOR && (code == '#' || (code >= '0' && code <= '9'));
        if ((numeric && digit) || kind == FIELD_STRING || kind == FIELD_GLYPH || kind == FIELD_MAP || colorish) {
            if (row.special == SPECIAL_RENAME || row.special == SPECIAL_FILE || row.special == SPECIAL_PENDING || row.special == SPECIAL_OBJ) { typing_start(studio, form, ""); return true; }
            typing_start(studio, form, "");
            return true;
        }
    }
    return false;
}

bool form_key(Studio *studio, Form *form, const ArgandEvent *event)
{
    const bool took = row_key(studio, form, event);
    if (took) form->loose = false;
    return took;
}

void form_wave(Studio *studio, Form *form)
{
    if (form->focus < 0 || form->focus >= form->count) { studio_status(studio, false, "Choose a number first: click its row, then W makes it a wave."); return; }
    const Row row = form->rows[form->focus];
    if (row.geometry) {
        studio_status(studio, false, "%s moves with keys, not as a wave: K keys it at the playhead. W is for the numbers further down.", row.label);
        return;
    }
    if (!row.field || (row.value_kind != FIELD_NUMBER && row.value_kind != FIELD_INTEGER) || row.screen) {
        studio_status(studio, false, "%s is not a number that can swing: W makes a number with \xe2\x88\xbf beside it a wave.", row.label[0] ? row.label : "This row");
        return;
    }
    if (row.keyed) { studio_status(studio, true, "%s is keyed; remove its keys before making it a wave.", row.label); return; }
    if (row.moving) {
        form_set(studio, &row, NULL);
        studio_status(studio, false, "%s holds still again.", row.label);
        return;
    }
    /* From the value it has, swinging to half of it, every 4 seconds. */
    char *value = form_value(studio, &row);
    double v = 1.0;
    if (!value || !sj_number(value, &v)) { if (row.field->fallback[0]) sj_number(row.field->fallback, &v); }
    free(value);
    double low = v * 0.5, high = v;
    if (row.field->bounded) { low = argand_kit_clamp(low, row.field->minimum, row.field->maximum); high = argand_kit_clamp(high, row.field->minimum, row.field->maximum); }
    if (low == high) high = low + 1.0;
    char a[32], b[32], wave[200];
    sj_number_text(low, a, sizeof a);
    sj_number_text(high, b, sizeof b);
    snprintf(wave, sizeof wave, row.value_kind == FIELD_INTEGER ? "{\"expression\":{\"round\":{\"wave\":{\"shape\":\"sine\",\"periodUs\":4000000,\"min\":%s,\"max\":%s}}}}"
                                                                 : "{\"expression\":{\"wave\":{\"shape\":\"sine\",\"periodUs\":4000000,\"min\":%s,\"max\":%s}}}", a, b);
    Row plain = row;
    plain.keyed = false;
    const double before = studio->project.seconds;
    form_set(studio, &plain, wave);
    if (!form_open(form, row.path)) toggle_open(form, row.path);
    char length[24], follows[64] = "";
    sj_number_text(studio->project.seconds, length, sizeof length);
    if (studio->project.seconds != before) snprintf(follows, sizeof follows, " The timeline is %s s now, to loop with it.", length);
    studio_status(studio, false, "%s is a wave between %s and %s every 4 s. Its period, shape and range are under it.%s", row.label, a, b, follows);
}

/* ---- pickers --------------------------------------------------------- */

/* The resources of the project an op may name: parts of every piece, and
 * the screen's own. A screen resource can name only another screen
 * resource: the parts are made after it. */
static int resource_ids(const Studio *studio, const Row *row, char ids[][48], int capacity)
{
    const Field *field = row->field;
    int n = 0;
    for (int i = 0; i < studio->project.count && n < capacity && !row->resource; ++i) {
        const Piece *piece = &studio->project.pieces[i];
        for (int k = 0; k < piece->part_count && n < capacity; ++k) {
            char name[32], id[64];
            command_op_id(piece->parts[k], name, sizeof name, id, sizeof id);
            bool wanted = false;
            for (int c = 0; c < field->choice_count; ++c) wanted = wanted || !strcmp(field->choices[c], name);
            if (wanted && id[0]) snprintf(ids[n++], 48, "%s", id);
        }
    }
    for (int k = 0; k < studio->project.command_count && n < capacity; ++k) {
        if (row->resource && k == studio->resource) continue;
        char name[32], id[64];
        command_op_id(studio->project.commands[k], name, sizeof name, id, sizeof id);
        bool wanted = false;
        for (int c = 0; c < field->choice_count; ++c) wanted = wanted || !strcmp(field->choices[c], name);
        if (wanted && id[0]) snprintf(ids[n++], 48, "%s", id);
    }
    return n;
}

static bool callback_fits(const Field *field, const Callback *callback)
{
    if (!field->choice_count) return true;
    return !strcmp(field->choices[0], callback->kind) || !strcmp(field->choices[0], callback->signature);
}

/* The op of an element of the screen by id: a piece or one of its parts. */
static const Op *element_op(const Studio *studio, const char *id)
{
    for (int i = 0; i < studio->project.count; ++i) {
        const Piece *piece = &studio->project.pieces[i];
        if (!strcmp(piece->id, id)) return vocab_op(piece->op);
        for (int k = 0; k < piece->part_count; ++k) {
            char op[32], part[64];
            command_op_id(piece->parts[k], op, sizeof op, part, sizeof part);
            if (!strcmp(part, id)) return vocab_op(op);
        }
    }
    return NULL;
}

enum { OPTIONS_MAX = 1600 };   /* room for the 1198 files of the tdfiglet collection beside a field's own choices */
typedef struct Option { char label[64], json[160], help[240]; } Option;
static Option options[OPTIONS_MAX];

static int option_add(int n, const char *label, const char *json, const char *help)
{
    if (n >= OPTIONS_MAX) return n;
    snprintf(options[n].label, sizeof options[n].label, "%s", label);
    snprintf(options[n].json, sizeof options[n].json, "%s", json);
    snprintf(options[n].help, sizeof options[n].help, "%s", help ? help : "");
    return n + 1;
}

static int option_text(int n, const char *text, const char *help)
{
    char *quoted = sj_quote(text);
    n = option_add(n, text, quoted ? quoted : "\"\"", help);
    free(quoted);
    return n;
}

/* The options of an element's op: every field, nested object members as paths (a.b). */
static int member_options(int n, const Field *fields, int count, const char *prefix, int depth)
{
    for (int i = 0; i < count && n < OPTIONS_MAX; ++i) {
        const Field *field = &fields[i];
        char path[112];
        snprintf(path, sizeof path, "%s%s%s", prefix, *prefix ? "." : "", field->name);
        if (field->kind == FIELD_OBJECT && !field->list && depth < 3) n = member_options(n, field->fields, field->field_count, path, depth + 1);
        else {
            char help[240];
            field_describe(field, help, sizeof help);
            /* Called what the desk calls it; what is kept is its name. */
            char words[112], *quoted = sj_quote(path);
            path_words(path, words, sizeof words);
            n = option_add(n, words, quoted ? quoted : "\"\"", help);
            free(quoted);
        }
    }
    return n;
}

/* A command of the screen (or a part) by id; borrowed, or NULL. */
static const char *command_named(const Studio *studio, const char *id)
{
    const int k = project_command_find(&studio->project, id);
    if (k >= 0) return studio->project.commands[k];
    for (int i = 0; i < studio->project.count; ++i)
        for (int p = 0; p < studio->project.pieces[i].part_count; ++p) {
            char part[64];
            command_op_id(studio->project.pieces[i].parts[p], NULL, 0, part, sizeof part);
            if (!strcmp(part, id)) return studio->project.pieces[i].parts[p];
        }
    return NULL;
}

/* base64 to bytes; malloc'd. */
static unsigned char *unbase64(const char *text, size_t *count)
{
    const size_t n = strlen(text);
    unsigned char *out = malloc(n / 4 * 3 + 3);
    if (!out) return NULL;
    size_t o = 0;
    uint32_t bits = 0;
    int have = 0;
    for (size_t i = 0; i < n; ++i) {
        const char c = text[i];
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        bits = bits << 6 | (uint32_t)v;
        if ((have += 6) >= 8) { have -= 8; out[o++] = (unsigned char)(bits >> have); }
    }
    *count = o;
    return out;
}

/* The sibling member of a row's path ("palette.named.set" for "palette.named.palette"), as text. */
static bool sibling(const Studio *studio, const Row *row, const char *name, char *out, size_t capacity)
{
    char path[160];
    snprintf(path, sizeof path, "%s", row->path);
    char *dot = strrchr(path, '.');
    if (dot) snprintf(dot + 1, sizeof path - (size_t)(dot + 1 - path), "%s", name);
    else snprintf(path, sizeof path, "%s", name);
    char *value = sj_get(target_text(studio), path);
    const bool ok = value && sj_string(value, out, capacity);
    free(value);
    return ok;
}

static int named_options(Studio *studio, const Row *row, int n)
{
    const char *name = row->field->name;
    if (!strcmp(name, "palette")) {
        /* The palettes of the set named beside it. */
        char set[64];
        const char *command = sibling(studio, row, "set", set, sizeof set) ? command_named(studio, set) : NULL;
        for (int k = 0; command && k < 4096; ++k) {
            char path[48], id[64] = "", title[64] = "";
            snprintf(path, sizeof path, "json.%d.id", k);
            char *value = sj_get(command, path);
            if (!value) break;
            sj_string(value, id, sizeof id);
            free(value);
            snprintf(path, sizeof path, "json.%d.name", k);
            value = sj_get(command, path);
            if (value) sj_string(value, title, sizeof title);
            free(value);
            n = option_text(n, id, title[0] ? title : NULL);
        }
        return n;
    }
    if (!strcmp(name, "fontIndex")) {
        /* The fonts of the TheDraw file it letters with. */
        char font[64];
        const char *command = sibling(studio, row, "font", font, sizeof font) ? command_named(studio, font) : NULL;
        char *base64 = command ? sj_get(command, "base64") : NULL;
        char *text = base64 ? malloc(strlen(base64) + 1) : NULL;
        size_t count = 0;
        unsigned char *bytes = text && sj_string(base64, text, strlen(base64) + 1) ? unbase64(text, &count) : NULL;
        ArgandTdfFontSet *fonts = NULL;
        if (bytes && argand_tdf_decode((ArgandByteView){(const char *)bytes, count}, NULL, &fonts) == ARGAND_RESULT_OK) {
            for (size_t i = 0; i < argand_tdf_font_count(fonts) && n < OPTIONS_MAX; ++i) {
                ArgandTdfFontInfo info;
                if (argand_tdf_font_info(fonts, i, &info) != ARGAND_RESULT_OK) continue;
                char label[64], json[16], help[96];
                snprintf(label, sizeof label, "%zu Â· %.*s", i, (int)info.name.count, info.name.data);
                snprintf(json, sizeof json, "%zu", i);
                snprintf(help, sizeof help, "%u rows tall, %u of the 94 characters drawn.", info.height, info.glyphs);
                n = option_add(n, label, json, help);
            }
            argand_tdf_destroy(fonts);
        }
        free(bytes); free(text); free(base64);
        return n;
    }
    /* The modes of the prompt's modal editing by their labels: initialMode
     * counts from zero; returnMode and nextMode are one-based, nextMode 0
     * staying in the mode it is in (<argand/modal_edit.h>). */
    const bool one_based = strcmp(name, "initialMode") != 0;
    if (!strcmp(name, "nextMode")) n = option_add(n, "stay", "0", "Stay in the current mode.");
    for (int k = 0; k < 64; ++k) {
        char path[48];
        snprintf(path, sizeof path, "modal.modes.%d", k);
        char *mode = sj_get(target_text(studio), path);
        if (!mode) break;
        char *label = sj_get(mode, "label"), text[48] = "";
        if (label) sj_string(label, text, sizeof text);
        free(label);
        free(mode);
        char shown[64], json[16];
        snprintf(shown, sizeof shown, "mode %d%s%s", k, text[0] ? " \xc2\xb7 " : "", text);
        snprintf(json, sizeof json, "%d", one_based ? k + 1 : k);
        n = option_add(n, shown, json, NULL);
    }
    return n;
}

/* What one of the screen's own materials is, in a line: the stock material
 * it is, with that stock's description, or the paint that inks it. */
static bool material_about(const Studio *studio, const char *id, char *out, size_t capacity)
{
    const char *command = command_named(studio, id);
    char op[32], held[64], name[64] = "";
    if (!command) return false;
    command_op_id(command, op, sizeof op, held, sizeof held);
    if (strcmp(op, "material")) return false;
    char *value = sj_get(command, "stock");
    const bool stock = value && sj_string(value, name, sizeof name) && name[0];
    free(value);
    if (stock) {
        ArgandStockMaterialInfo info;
        for (size_t i = 0; i < argand_material_stock_count(); ++i)
            if (argand_material_stock_info(i, &info) == ARGAND_RESULT_OK && !strcmp(info.name, name)) {
                snprintf(out, capacity, "The stock material %s. %s", name, info.description);
                return true;
            }
        snprintf(out, capacity, "The stock material %s.", name);
        return true;
    }
    value = sj_get(command, "ink");
    const bool inked = value && sj_string(value, name, sizeof name) && name[0];
    free(value);
    if (inked) snprintf(out, capacity, "One of the screen's own, inked with the paint %s.", name);
    return inked;
}

/* Everything a picker offers for a row, in order: its label, the JSON it
 * sets (or an action: \001new:op, \001make:op, \001edit:id, \001stock:name)
 * and a line of help. */
static void data_option(void *context, const char *label, const char *value)
{
    int *n = context;
    char json[220];
    snprintf(json, sizeof json, "\001data:%s", value);
    *n = option_add(*n, label, json, value[0] == '=' ? "One of the data the screens share." : "From a part of another screen: it becomes one of the shared data, kept up to date by that part.");
}

static int options_for(Studio *studio, const Row *row)
{
    const Field *field = row->field;
    int n = 0;
    if (!field) return 0;
    if (row->special == SPECIAL_DATA) {
        if (data_offered) return data_offered;
        if (row->given) n = option_add(n, "a value of its own", "\001data:", "It stands still again, with what the part has by itself.");
        given_options(studio, field, data_option, &n);
        return data_offered = n;
    }
    data_offered = 0;
    if (row->special == SPECIAL_NEW) {
        for (int i = 0; i < field->choice_count; ++i) {
            char json[64];
            snprintf(json, sizeof json, "\001make:%s", field->choices[i]);
            char label[64], help[400], font[32];
            resource_label(field->choices[i], label, sizeof label);
            snprintf(help, sizeof help, "%s%s", resource_what(field->choices[i]),
                     resource_font(&studio->project, field->choices[i], font, sizeof font) ? "" : " It asks for the font first.");
            n = option_add(n, label, json, help);
        }
        return n;
    }
    if (row->special == SPECIAL_TDF) {
        for (int i = 0; i < tdf_collection_count(); ++i) {
            char json[120];
            snprintf(json, sizeof json, "\001tdfload:%s", tdf_collection_at(i));
            n = option_add(n, tdf_collection_at(i), json, "Read into this font: from a clone, the cache, or fetched once.");
        }
        return n;
    }
    switch (row->value_kind) {
    case FIELD_CHOICE:
        for (int i = 0; i < field->choice_count; ++i)
        {
            char *json = choice_json(field, i);
            n = option_add(n, field->choices[i], json ? json : "\"\"", field->choices == rule_events && i < 13 ? rule_event_help[i] :
                           field->choices == feed_restarts ? feed_restart_help[i] : NULL);
            free(json);
        }
        return n;
    case FIELD_RESOURCE: {
        static char ids[128][48];
        const int count = resource_ids(studio, row, ids, 128);
        for (int i = 0; i < count; ++i) {
            char about[240];
            n = option_text(n, ids[i], material_about(studio, ids[i], about, sizeof about) ? about : NULL);
        }
        /* Edit the one it names, when that is the screen's own; or make a new one for it. */
        char *current = form_value(studio, row), id[64] = "";
        if (current && sj_string(current, id, sizeof id) && project_command_find(&studio->project, id) >= 0) {
            char label[64], json[80];
            snprintf(label, sizeof label, "edit %s \xe2\x80\xba", id);
            snprintf(json, sizeof json, "\001edit:%s", id);
            n = option_add(n, label, json, "Open it on the desk.");
        }
        free(current);
        for (int c = 0; c < field->choice_count; ++c) {
            char label[64], json[64];
            char kind[56];
            resource_label(field->choices[c], kind, sizeof kind);
            snprintf(label, sizeof label, "+ new %s", kind);
            snprintf(json, sizeof json, "\001new:%s", field->choices[c]);
            n = option_add(n, label, json, resource_what(field->choices[c]));
            /* Every stock material by name, each with what it is: picked here it is one of the
             * screen's own under that name, made the first time. One the screen already holds
             * under that name is in the list above. */
            if (!strcmp(field->choices[c], "material"))
                for (size_t i = 0; i < argand_material_stock_count(); ++i) {
                    ArgandStockMaterialInfo info;
                    char stock[80];
                    if (argand_material_stock_info(i, &info) != ARGAND_RESULT_OK || command_named(studio, info.name)) continue;
                    snprintf(stock, sizeof stock, "\001stock:%s", info.name);
                    n = option_add(n, info.name, stock, info.description);
                }
            /* A TheDraw font straight from the tdfiglet collection, made and named here. */
            if (!strcmp(field->choices[c], "tdf-font"))
                for (int i = 0; i < tdf_collection_count(); ++i) {
                    char tdf[120];
                    snprintf(tdf, sizeof tdf, "\001tdf:%s", tdf_collection_at(i));
                    n = option_add(n, tdf_collection_at(i), tdf, "A new font from the tdfiglet collection: from a clone, the cache, or fetched once.");
                }
        }
        return n;
    }
    case FIELD_CALLBACK:
        n = option_add(n, "none", "null", "No formula: the element's own drawing.");
        for (int i = 0; i < vocab_callback_count(); ++i) {
            const Callback *callback = vocab_callback_at(i);
            if (!callback_fits(field, callback)) continue;
            char help[300];
            snprintf(help, sizeof help, "%s%s", callback->help, callback->parameters ? " Its params keep their defaults until set." : "");
            n = option_text(n, callback->name, help);
        }
        return n;
    case FIELD_PATH:
        for (int i = 0; i < studio->project.count; ++i) {
            char path[64];
            snprintf(path, sizeof path, "/%s", studio->project.pieces[i].id);
            n = option_text(n, path, NULL);
        }
        return n;
    case FIELD_ELEMENT:
        /* The pieces, each followed by its element parts. */
        for (int i = 0; i < studio->project.count; ++i) {
            const Piece *piece = &studio->project.pieces[i];
            n = option_text(n, piece->id, piece->op);
            for (int k = 0; k < piece->part_count; ++k) {
                char *parent = sj_get(piece->parts[k], "parent");
                char op[32], id[64];
                command_op_id(piece->parts[k], op, sizeof op, id, sizeof id);
                if (parent && id[0]) n = option_text(n, id, op);
                free(parent);
            }
        }
        return n;
    case FIELD_MEMBER: {
        /* The options of the rule's target (this piece when it names none). */
        char sibling[112], target[64] = "";
        snprintf(sibling, sizeof sibling, "%s", row->path);
        char *dot = strrchr(sibling, '.');
        if (dot) snprintf(dot + 1, sizeof sibling - (size_t)(dot + 1 - sibling), "target");
        const Piece *piece = studio->selected >= 0 && studio->selected < studio->project.count ? &studio->project.pieces[studio->selected] : NULL;
        char *named = piece && piece->data ? sj_get(piece->data, sibling) : NULL;
        if (!named || !sj_string(named, target, sizeof target) || !target[0]) snprintf(target, sizeof target, "%s", piece ? piece->id : "");
        free(named);
        const Op *op = element_op(studio, target);
        if (!op) return 0;
        n = member_options(n, op->fields, op->field_count, "", 0);
        int common_count = 0;
        const Field *common = vocab_common(&common_count);
        return member_options(n, common, common_count, "", 0);
    }
    case FIELD_NAMED: return named_options(studio, row, n);
    default: return 0;
    }
}

int picker_count(Studio *studio, const Row *row) { return options_for(studio, row); }

bool picker_option(Studio *studio, const Row *row, int index, char *label, size_t label_size, char *json, size_t json_size)
{
    if (index < 0 || index >= options_for(studio, row)) return false;
    snprintf(label, label_size, "%s", options[index].label);
    snprintf(json, json_size, "%s", options[index].json);
    return true;
}

bool picker_help(Studio *studio, const Row *row, int index, char *help, size_t capacity)
{
    help[0] = 0;
    if (index < 0 || index >= options_for(studio, row)) return false;
    snprintf(help, capacity, "%s", options[index].help);
    return help[0] != 0;
}

/* The words round it and what stands there without a value stay when another of the shared data takes its place. */
static void data_pick(Studio *studio, const Row *asked, const char *what)
{
    Row row = *asked;
    row.special = SPECIAL_NONE;
    char *was = form_value(studio, &row), said[200];
    if (!what[0]) {
        free(was);
        if (!form_set(studio, &row, NULL)) {
            char *plain = zero_of(row.field);
            (void)(plain && form_set(studio, &row, plain));
            free(plain);
        }
        studio_status(studio, false, "%s has a value of its own again.", row.label);
        return;
    }
    Given given;
    if (!was || !given_read(was, &given)) given = (Given){.decimals = -1};
    free(was);
    edits_hold(studio);             /* the field that is made and the option that takes it are one step of undo */
    char *value = given_take(studio, what, &given) ? given_write(&studio->project, &given, row.field) : NULL;
    if (value && form_set(studio, &row, value)) {
        given_words(&studio->project, &given, said, sizeof said);
        studio_status(studio, false, "%s is %s now, whatever it becomes.", row.label, said);
    }
    free(value);
    edits_release(studio);
}

void form_pick(Studio *studio, const Row *picked, const char *json)
{
    const Row row = *picked;
    if (json[0] != '\001') { form_set(studio, &row, !strcmp(json, "null") ? NULL : json); return; }
    const char *what = json + 1;
    if (!strncmp(what, "data:", 5)) { data_pick(studio, &row, what + 5); return; }
    if (!strncmp(what, "tdfload:", 8)) { tdf_load(studio, what + 8, true, NULL); return; }
    if (!strncmp(what, "tdf:", 4)) { tdf_load(studio, what + 4, false, &row); studio->close_options = true; return; }
    if (!strncmp(what, "stock:", 6)) { resource_stock_material(studio, what + 6, &row); return; }
    if (!strncmp(what, "edit:", 5)) {
        const int index = project_command_find(&studio->project, what + 5);
        if (index >= 0) { resource_select(studio, index); studio->close_options = true; }
        return;
    }
    const bool assign = !strncmp(what, "new:", 4);
    const char *op = strchr(what, ':') + 1, *lettering = NULL;
    char font[32];
    if (!resource_font(&studio->project, op, font, sizeof font)) { lettering = op; op = font; }
    if (resource_needs_file(op)) {
        /* A font: the desk asks for its file. */
        studio_deeper(studio);
        studio_show_desk(studio);
        snprintf(studio->pending_op, sizeof studio->pending_op, "%s", op);
        studio->pending_assign = row;
        studio->pending_assigns = assign && !lettering;
        studio->desk.focus = 1;
        studio->desk.scroll = 0;
        typing_start(studio, &studio->desk, "");
        studio->close_options = true;
        if (lettering) studio_status(studio, false, "Lettering is written in a font, so the font first: type its file's path, or drag the file here.");
        else studio_status(studio, false, "The %s is read from a file: type its path, or drag the file here.", resource_name(op));
        return;
    }
    resource_create(studio, op, NULL, assign ? &row : NULL);
}
