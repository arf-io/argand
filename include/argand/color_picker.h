#ifndef ARGAND_COLOR_PICKER_H
#define ARGAND_COLOR_PICKER_H

#include <argand/color.h>
#include <argand/component.h>
#include <argand/page_palette.h>
#include <argand/palette.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- A color picker ------------------------------------------------------
 *
 * One color, chosen in any of the seven color spaces: a field of two
 * channels or hue round a wheel, a track for each channel painted with the
 * colors it leads to, the color typed as #rrggbb or in words, the colors
 * that go with it, and palettes to take one from. What a screen cannot show
 * is drawn dark, and the nearest color it can show is one key away.
 *
 * It comes in two layers. ArgandColorPicker is an object that paints itself
 * into a part of any component and takes events, for a program that draws
 * its own pages. argand_color_picker_view_mount is the component over it. Both
 * take the same options, and a zero record is the whole picker. */

typedef enum ArgandColorPickerForm {
    ARGAND_COLOR_PICKER_SHEET,   /* All of it, in two columns where there is room. */
    ARGAND_COLOR_PICKER_WHEEL,   /* The same with hue round a wheel and chroma (or saturation) to its edge. */
    ARGAND_COLOR_PICKER_COLUMN,  /* One column, for the side of a page. */
    ARGAND_COLOR_PICKER_STRIP,   /* A row for each channel there is room for: the color, its track and its number. */
    /* One piece alone, over all of its cells and without words. */
    ARGAND_COLOR_PICKER_FIELD_ONLY, ARGAND_COLOR_PICKER_WHEEL_ONLY, ARGAND_COLOR_PICKER_TRACK_ONLY, ARGAND_COLOR_PICKER_SWATCHES_ONLY
} ArgandColorPickerForm;

/* What a SHEET, WHEEL or COLUMN has, to be combined with |. */
typedef enum ArgandColorPickerPart {
    ARGAND_COLOR_PICKER_SPACES = 1,   /* The color spaces, a key for each. */
    ARGAND_COLOR_PICKER_COMPARE = 2,  /* The color now and the one before, and what to do about a color no screen shows. */
    ARGAND_COLOR_PICKER_FIELD = 4,    /* The field or the wheel. */
    ARGAND_COLOR_PICKER_TRACKS = 8,
    ARGAND_COLOR_PICKER_ALPHA = 16,
    ARGAND_COLOR_PICKER_ENTRY = 32,    /* The color typed. */
    ARGAND_COLOR_PICKER_MATCHES = 64,  /* The colors that go with it. */
    ARGAND_COLOR_PICKER_PALETTES = 128,
    ARGAND_COLOR_PICKER_HINTS = 256,  /* What the keys do here, in a line at the foot. */
    ARGAND_COLOR_PICKER_ALL = 511
} ArgandColorPickerPart;

/* Which palettes are offered, to be combined with |; they stand in this order. */
typedef enum ArgandColorPickerPalettes {
    ARGAND_COLOR_PICKER_OWN = 1,     /* options.palettes */
    ARGAND_COLOR_PICKER_PAGES = 2,   /* The page palettes, with all sixteen roles of each. */
    ARGAND_COLOR_PICKER_SHIPPED = 4  /* argand_shipped_palette_get */
} ArgandColorPickerPalettes;

/* Every word it writes but the names of the spaces and their channels. A
 * word can have shorter forms after line breaks, "complement\nopposite": the
 * first that fits its place is written. Keys in them are told, not set. */
typedef enum ArgandColorPickerWord {
    ARGAND_COLOR_WORD_TITLE,        /* "COLOR", over a dialog, spaced out */
    ARGAND_COLOR_WORD_KEEP,         /* "enter: keep\nkeep" */
    ARGAND_COLOR_WORD_BACK,         /* "esc: put back\nback" */
    ARGAND_COLOR_WORD_NOW, ARGAND_COLOR_WORD_WAS, ARGAND_COLOR_WORD_NOT_SET,
    ARGAND_COLOR_WORD_HEX, ARGAND_COLOR_WORD_ALPHA,
    ARGAND_COLOR_WORD_SOLID,            /* "always 1 here", in place of the alpha's track with options.opaque */
    ARGAND_COLOR_WORD_OUTSIDE,          /* "outside sRGB, shown as", and the color after it */
    ARGAND_COLOR_WORD_NEAREST,          /* "n: take the nearest,", and the color after it */
    ARGAND_COLOR_WORD_OUTSIDE_NEAREST,  /* Both in one line: "outside sRGB, n: nearest" */
    ARGAND_COLOR_WORD_FEWER,            /* "this terminal shows fewer colors", with options.few_colors */
    ARGAND_COLOR_WORD_PALETTES,         /* The last tab. Its first letter is its key. */
    ARGAND_COLOR_WORD_COLORS_OF,        /* "The colors of", and the palette's name after it */
    ARGAND_COLOR_WORD_TAKE,             /* "Click one to take it.", after that */
    ARGAND_COLOR_WORD_GIVE, ARGAND_COLOR_WORD_GIVEN,  /* "u: use this palette" and "the palette in use", with options.give */
    ARGAND_COLOR_WORD_CANNOT_GIVE,  /* "cannot be used here.", after the palette's name: one of no set in give_sets */
    ARGAND_COLOR_WORD_COMPLEMENT, ARGAND_COLOR_WORD_SPLIT, ARGAND_COLOR_WORD_TRIAD, ARGAND_COLOR_WORD_NEIGHBORS,
    ARGAND_COLOR_WORD_LIGHTER, ARGAND_COLOR_WORD_DARKER, ARGAND_COLOR_WORD_TEXT,
    ARGAND_COLOR_WORD_MATCHES,      /* "goes with it", over them in one column */
    ARGAND_COLOR_WORD_GREY,         /* "a grey goes with every hue" */
    ARGAND_COLOR_WORD_ACROSS, ARGAND_COLOR_WORD_UP,      /* "chroma across, lightness up" */
    ARGAND_COLOR_WORD_ROUND, ARGAND_COLOR_WORD_OUTWARD,  /* "hue round, chroma outward" */
    ARGAND_COLOR_WORD_BAD_COLOR,    /* Why what was typed is not taken. */
    ARGAND_COLOR_WORD_BAD_NUMBER,   /* "takes a number.", after the channel's name */
    ARGAND_COLOR_WORD_COPIED,       /* "Copied", and the color after it */
    ARGAND_COLOR_WORD_HINT, ARGAND_COLOR_WORD_HINT_MATCHES, ARGAND_COLOR_WORD_HINT_PALETTES, ARGAND_COLOR_WORD_HINT_SWATCHES,
    ARGAND_COLOR_WORDS
} ArgandColorPickerWord;
/* The stock word, or NULL past the last. */
const char *argand_color_picker_word(ArgandColorPickerWord word);

typedef struct ArgandColorPickerOptions {
    ArgandColorPickerForm form;
    uint32_t parts;                 /* ArgandColorPickerPart; zero is all of them. */
    uint32_t spaces;                /* Bits 1 << ArgandColorSpace of the spaces offered; zero is all seven. */
    uint32_t channel;               /* TRACK_ONLY: the channel, or ARGAND_COLOR_PICKER_ALPHA_CHANNEL. */
    ArgandGlyphStyle glyphs;        /* How the field, the wheel and the tracks are drawn; zero is FINEST, with
                                       edges at an angle. A tree with a glyph style of its own has that. */
    const ArgandPagePalette *page;  /* The colors of the picker itself, by role; NULL is velvet. */

    uint32_t palette_sets;          /* ArgandColorPickerPalettes; zero is all of them. */
    const ArgandNamedPalette *palettes; /* The program's own. */
    size_t palette_count;
    size_t palette;                 /* SWATCHES_ONLY: which of those offered. */
    bool give;                      /* A palette shown can be given to the program: u or a click reports PALETTE. */
    size_t given;                   /* One more than the palette in use, which is marked; zero is none. */
    uint32_t give_sets;             /* Which sets can be given; zero is all. */

    ArgandGamutPolicy gamut;        /* What a color outside sRGB is shown as: clipped, or with its chroma reduced. */
    bool dialog;                    /* Stands over a page: a frame, the title, and the two ways out. */
    bool opaque;                    /* The color has no alpha: it is kept at 1 and no track is shown for it. */
    bool few_colors;                /* The screen shows fewer colors than the picker, which says so. */
    const char *title;              /* What the color is for, beside the first word of a dialog. */
    const char *const *words;       /* ARGAND_COLOR_WORDS pointers by ArgandColorPickerWord, NULL where the stock word stays; NULL is the stock. */
} ArgandColorPickerOptions;
enum { ARGAND_COLOR_PICKER_ALPHA_CHANNEL = 4 };

/* What an event came to, combined with |. */
typedef enum ArgandColorPickerChange {
    ARGAND_COLOR_PICKER_CHANGED = 1,  /* It has another color. */
    ARGAND_COLOR_PICKER_HELD = 2,     /* A drag begins: the changes until RELEASED are one step to undo. */
    ARGAND_COLOR_PICKER_RELEASED = 4,
    ARGAND_COLOR_PICKER_KEPT = 8,      /* Enter, its button, or a press beside the dialog: done with this color. */
    ARGAND_COLOR_PICKER_LEFT = 16,     /* Escape or its button: a dialog has the color from before again. */
    ARGAND_COLOR_PICKER_COPIED = 32,   /* text is for the clipboard. */
    ARGAND_COLOR_PICKER_REFUSED = 64,  /* What was asked cannot be: refused is the word for it, text the whole line. */
    ARGAND_COLOR_PICKER_GIVEN = 128    /* palette is to be used by the program. */
} ArgandColorPickerChange;
typedef struct ArgandColorPickerReply {
    uint32_t changes;
    bool consume;                   /* The picker took the event. A key whose character it waits for is not taken:
                                       let the text come. */
    bool paint;                     /* It looks different now. */
    ArgandCaptureRequest capture;
    size_t palette;                 /* GIVEN: by index of those offered. */
    ArgandColorPickerWord refused;  /* BAD_COLOR, BAD_NUMBER, SOLID or CANNOT_GIVE. */
    ArgandByteView text;            /* The picker's, until the next event. */
} ArgandColorPickerReply;

typedef struct ArgandColorPicker ArgandColorPicker;
/* The options, their strings and their palettes are copied. An unknown form,
 * part, space, style or gamut policy (REJECT is none), a channel or a
 * palette that is not there, a palette without colors and malformed UTF-8
 * are INVALID_ARGUMENT. */
ArgandResult argand_color_picker_create(const ArgandAllocator *allocator, const ArgandColorPickerOptions *options, ArgandColor color, ArgandColorPicker **out);
void argand_color_picker_destroy(ArgandColorPicker *picker);
/* Other options, with the color, the focus within it and a drag kept. */
ArgandResult argand_color_picker_configure(ArgandColorPicker *picker, const ArgandColorPickerOptions *options);
/* Other colors for the picker itself and everything else as it is; NULL is
 * velvet. It allocates nothing, so a program can set them for every picture
 * while it fades from one palette to another. */
ArgandResult argand_color_picker_set_page(ArgandColorPicker *picker, const ArgandPagePalette *page);
/* The color in the space it is chosen in; with a screen's conversion
 * (argand_color_to_rgba) it is what the picker shows as "now". */
ArgandColor argand_color_picker_color(const ArgandColorPicker *picker);
/* Another color, as a program sets it: no change is reported. A color that
 * shows as the one it has is left alone, so a bound value that comes back
 * as #rrggbb does not move what is under the pointer. */
ArgandResult argand_color_picker_set_color(ArgandColorPicker *picker, ArgandColor color);
/* The color as it was at some time before, in its own space and with the tab
 * of that, even where it shows as the one there is: for a program's undo. */
ArgandResult argand_color_picker_restore(ArgandColorPicker *picker, ArgandColor color);
/* The color "was", which Escape in a dialog puts back: NULL is "not set".
 * Create takes the first color. */
ArgandResult argand_color_picker_set_before(ArgandColorPicker *picker, const ArgandColor *before);
/* Whether text is being typed, so that keys are letters, and what stands there. */
bool argand_color_picker_typing(const ArgandColorPicker *picker, ArgandByteView *text);
/* The palettes offered, and one of them by index as the sixteen roles of a
 * page: itself, or one made of its colors (argand_page_palette_make). With
 * argand_color_map_story a whole program is drawn in it. Either may be NULL. */
size_t argand_color_picker_palette_count(const ArgandColorPicker *picker);
ArgandResult argand_color_picker_palette(const ArgandColorPicker *picker, size_t index, ArgandPagePalette *page, ArgandByteView *name);
/* Show a palette on the palettes' tab, in sight in its list. */
ArgandResult argand_color_picker_show_palette(ArgandColorPicker *picker, size_t index);
/* The size at which all of it is seen. */
ArgandCellSize argand_color_picker_preferred(const ArgandColorPicker *picker);

/* Draw it into a part of the node being painted. `focused` shows where the
 * keys go. What the field and the tracks sample is kept, and sampled again
 * only for another color, size or style. */
ArgandResult argand_color_picker_paint(ArgandColorPicker *picker, ArgandPaintContext *paint, ArgandCellRect area, bool focused);
/* An event, with the pointer's cell in the coordinates `area` had, or NULL
 * without one. */
ArgandResult argand_color_picker_event(ArgandColorPicker *picker, const ArgandEvent *event, const ArgandCellPoint *at, ArgandColorPickerReply *out);

/* ---- The component ------------------------------------------------------
 *
 * The same, mounted. A person's change is an intent of the kind
 * ARGAND_INTENT_COLOR; a program's is not. Tab goes through its parts and then
 * on to the next node, Shift+Tab back. Copied text and refusals are said
 * in the hints, and the copy is an intent for the host's clipboard. With
 * ArgandDispatchPolicy.clipboard the copy also goes there by itself
 * (clipboard.h), and a menu's copy and cut act as the picker's own keys: it
 * always has a color to copy, so a copy key never does anything else there. */
enum { ARGAND_INTENT_COLOR = 0x4e430002 };
typedef struct ArgandColorPickerEvent {
    uint32_t changes;               /* CHANGED, KEPT, LEFT, COPIED, GIVEN */
    ArgandColor color;
    uint32_t palette;               /* GIVEN */
    char text[ARGAND_COLOR_TEXT_BYTES]; /* COPIED */
} ArgandColorPickerEvent;
ArgandResult argand_color_picker_event_decode(ArgandIntentView intent, ArgandColorPickerEvent *out);
ArgandResult argand_color_picker_view_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandColorPickerOptions *options,
                                            ArgandColor color, ArgandNodeId *out);
ArgandResult argand_color_picker_view_configure(ArgandTree *tree, ArgandNodeId node, const ArgandColorPickerOptions *options);
ArgandResult argand_color_picker_view_get(const ArgandTree *tree, ArgandNodeId node, ArgandColor *out);
ArgandResult argand_color_picker_view_set(ArgandTree *tree, ArgandNodeId node, ArgandColor color);

#ifdef __cplusplus
}
#endif
#endif
