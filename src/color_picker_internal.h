#ifndef ARGAND_INTERNAL_COLOR_PICKER_H
#define ARGAND_INTERNAL_COLOR_PICKER_H

#include <argand/color_picker.h>
#include <argand/shade.h>

enum { PICKER_HIT_BOX = 1, PICKER_HIT_TAB, PICKER_HIT_FIELD, PICKER_HIT_WHEEL, PICKER_HIT_TRACK, PICKER_HIT_VALUE, PICKER_HIT_ENTRY,
       PICKER_HIT_NEAREST, PICKER_HIT_SWATCH, PICKER_HIT_MATCH, PICKER_HIT_KEEP, PICKER_HIT_BACK, PICKER_HIT_PALETTE, PICKER_HIT_GIVE };
/* Where the keys go. */
enum { PICKER_TABS, PICKER_PALETTE, PICKER_SWATCHES, PICKER_FIELD, PICKER_CHANNEL, PICKER_ALPHA = PICKER_CHANNEL + 4, PICKER_ENTRY, PICKER_MATCH, PICKER_PARTS };
enum { PICKER_SPACES = 7, PICKER_TAB_COUNT = 8, PICKER_PALETTE_TAB = -1, ALPHA = ARGAND_COLOR_PICKER_ALPHA_CHANNEL };
/* The colors that go with one: seven by a turn of the hue, a lighter and a darker step, and text to read on it. */
enum { MATCH_GROUPS = 7, MATCH_HUE_GROUPS = 4, MATCH_LIGHTER = 7, MATCH_DARKER = 8, MATCH_TEXT = 9, MATCHES = 10 };

typedef struct PickerHit { int x, y, w, h, id, data; } PickerHit;

/* Cells sampled once and drawn until what they were sampled for changes. */
typedef struct PickerCells {
    ArgandShadeCell *cells;
    size_t capacity;
    int w, h, kind;
    ArgandColor of;
    ArgandRgba ground, opaque;
    ArgandGlyphStyle glyphs;
    bool known;
} PickerCells;

struct ArgandColorPicker {
    ArgandAllocator allocator;
    ArgandColorPickerOptions options;   /* its pointers are into copied, or NULL */
    char *copied;
    ArgandNamedPalette *own;
    ArgandRgba role[ARGAND_PAGE_ROLES];
    const char *words[ARGAND_COLOR_WORDS];
    int tabs[PICKER_TAB_COUNT], tab_count;      /* a color space each, the palettes last */

    ArgandColor color, before;
    bool had;
    int tab, part;
    /* The palette that is shown and the color of it, the first one of the list and how many it shows, and how many
     * colors stand in a row. */
    size_t palette;
    int swatch, palette_first, palette_rows, across;
    bool typing;
    char typed[ARGAND_COLOR_TEXT_BYTES];
    bool dragging;
    PickerHit drag;
    int drag_x, drag_y;
    ArgandColorSpace drag_space;  /* the space its channels are of */
    char said[160];                     /* in place of the hint until the next press */
    bool warned;

    ArgandColor match_of, match_took, match[MATCHES];
    ArgandRgba match_shown[MATCHES];
    double match_far;                   /* how far the text color is from it, 1 to 21 */
    int match_at;
    bool match_known, match_kept, match_grey;

    PickerCells field, track[5];
    PickerHit *hits;
    size_t hit_count, hit_capacity;
    uint32_t painted;                   /* the parts the last picture had; zero before the first */
    unsigned samples, paints;
};

typedef struct PickerPalette { ArgandNamedPalette named; ArgandPagePalette page; bool roles; int count; uint32_t set; } PickerPalette;
bool argand_picker_palette(const ArgandColorPicker *p, size_t index, PickerPalette *out);
ArgandRgba argand_picker_palette_color(const PickerPalette *palette, int index);
/* "accent a", "#7f73ad", "ground". */
const char *argand_picker_palette_called(const PickerPalette *palette, int index, char out[12]);
ArgandByteView argand_picker_palette_name(const PickerPalette *palette);

/* The word's longest form of no more than `room` columns, or its shortest. */
ArgandByteView argand_picker_word(const ArgandColorPicker *p, ArgandColorPickerWord word, int room, int *columns);
int argand_picker_columns(ArgandByteView text);

typedef struct PickerAxes { int across, up, fixed; } PickerAxes;
/* The channels the space's field has; across is below zero where it has tracks alone. */
PickerAxes argand_picker_axes(ArgandColorSpace space);
ArgandColorSpace argand_picker_space(const ArgandColorPicker *p);
bool argand_picker_palettes_shown(const ArgandColorPicker *p);
bool argand_picker_wheel(const ArgandColorPicker *p);
bool argand_picker_has_field(const ArgandColorPicker *p);
/* Whether a channel's value is this far along its track: 0 to width - 1, and back. */
int argand_picker_knob(ArgandColorSpace space, int channel, double value, int width);
double argand_picker_value(ArgandColorSpace space, int channel, int cell, int width);
void argand_picker_range(ArgandColorSpace space, int channel, double *low, double *high);

/* A wheel's place: hue and how far out, 0 to 1, of a point of w by h cells; and the color that is there. */
typedef struct PickerPolar { double hue, out; } PickerPolar;
PickerPolar argand_picker_polar(ArgandPoint at, int w, int h);
ArgandPoint argand_picker_polar_point(PickerPolar polar, int w, int h);
PickerPolar argand_picker_polar_of(ArgandColor color);
ArgandColor argand_picker_polar_color(ArgandColor base, PickerPolar polar);

/* What a screen shows for it, opaque; and whether that is another color. */
ArgandRgba argand_picker_shown(ArgandColor color, ArgandGamutPolicy gamut);
bool argand_picker_outside(ArgandColor color);
bool argand_picker_in_gamut(ArgandColor color, ArgandRgba *shown);
ArgandColor argand_picker_nearest(ArgandColor color);
bool argand_picker_to(ArgandColor *color, ArgandColorSpace space, ArgandGamutPolicy gamut);
/* The color in its own space, also when it shows as the one there is: for pieces of one picker that show one color.
 * False where it has it already. */
bool argand_picker_take(ArgandColorPicker *picker, ArgandColor color);
ArgandResult argand_picker_view_take(ArgandTree *tree, ArgandNodeId node, ArgandColor color);
bool argand_picker_same(ArgandColor a, ArgandColor b);
void argand_picker_matches(ArgandColorPicker *p);
int argand_picker_match_group(int match);
extern const struct PickerGroup { ArgandColorPickerWord word; int width, narrow, first, count; } argand_picker_groups[MATCH_GROUPS];

/* color_text.c: a number as it is written, and as a person types it. */
size_t argand_color_number_(double value, int places, char out[24]);
bool argand_color_number_typed_(const char *text, size_t count, double *out);

#endif
