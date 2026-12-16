#ifndef ARGAND_PAGE_PALETTE_H
#define ARGAND_PAGE_PALETTE_H

#include <argand/color.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Page palettes -------------------------------------------------------
 *
 * A page palette is every colour a whole screen is drawn in, by role: the
 * night itself (ink), a panel resting on it (deep) and one lifted off it
 * (raised), hairlines (line), four weights of type (faint for furniture,
 * dim for labels, text for content, bright for the one thing that
 * matters), five accent stops in order, and good, warn and bad. Nine stock
 * palettes are selected by name; within each, the sixteen roles are
 * sixteen different colours, so a screen drawn in one palette can be
 * redrawn in another role for role (argand_page_palette_recolor).
 *
 *   velvet  ink #0c0d16, accents #647795 #af88bb #69a9a5 #b89477 #7f73ad
 *   tidal   ink #061118, accents #3a7d9c #59b8b0 #8fd6c2 #d9c08a #4d6fa3
 *   copper  ink #110c0a, accents #b5653a #d99a5b #e7c88f #7fa39a #8d5a6b
 *   pearl   ink #0d0e11, accents #9aa7c7 #d7b9c9 #bfd8d2 #e3d3b0 #a99fc9
 *   ember   ink #140b0c, accents #c8553d #e08a4f #f0c27b #8fb3a6 #a45a7a
 *   moss    ink #0b100c, accents #6f9a5b #a9c46c #d8cf8a #6aa7a0 #9a86b8
 *   dusk    ink #100c16, accents #8f6fc2 #d07fa8 #f0a98a #6fa3c9 #b9a4e8
 *   frost   ink #0a0e14, accents #6fa8dc #9fc9e8 #d8e8f2 #8fd0c4 #a3a0dc
 *   desert  ink #120a13, accents #f0434f #c465f5 #ff8b3d #ff5c9e #8a5be8
 * (every role of every palette: argand_page_palette_get). */

typedef enum ArgandPageRole {
    ARGAND_PAGE_INK, ARGAND_PAGE_DEEP, ARGAND_PAGE_RAISED, ARGAND_PAGE_LINE, ARGAND_PAGE_FAINT, ARGAND_PAGE_DIM, ARGAND_PAGE_TEXT, ARGAND_PAGE_BRIGHT,
    ARGAND_PAGE_A, ARGAND_PAGE_B, ARGAND_PAGE_C, ARGAND_PAGE_D, ARGAND_PAGE_E, ARGAND_PAGE_GOOD, ARGAND_PAGE_WARN, ARGAND_PAGE_BAD, ARGAND_PAGE_ROLES
} ArgandPageRole;

typedef struct ArgandPagePalette {
    const char *name;                     /* "velvet" */
    const char *title, *subtitle;         /* "Velvet Circuitry", "smart dark" */
    ArgandRgba roles[ARGAND_PAGE_ROLES];  /* By ArgandPageRole; opaque. */
} ArgandPagePalette;

size_t argand_page_palette_count(void);
ArgandResult argand_page_palette_get(size_t index, ArgandPagePalette *out);
/* The index of a palette by name; unknown names are INVALID_ARGUMENT. */
ArgandResult argand_page_palette_find(const char *name, size_t *index);
/* A role's name ("ink" ... "bad"), or NULL past the last. */
const char *argand_page_role_name(ArgandPageRole role);

/* A page palette made of any list of colors.
 *   ground  what the page lies on; alpha zero takes the darkest color.
 *   ink     what is written on it; alpha zero takes the color farthest from
 *           the ground in lightness.
 *   colors  the accents, in their order. With more than five, the five that
 *           differ most; with fewer, the list starts again in a lighter or
 *           darker shade. A color that is the ground or the ink is left out
 *           while others remain.
 * The other roles stand between ground and ink in OKLab, as far apart as in
 * velvet; a ground and an ink too near each other to read (less than 0.4 in
 * lightness) have the ink moved away. good, warn and bad are green, amber
 * and red at a lightness that reads on this ground. The sixteen roles are
 * sixteen different colors. name, title and subtitle are NULL. An empty
 * list of colors needs a ground and an ink, and then uses shades between. */
ArgandResult argand_page_palette_make(ArgandPaletteView colors, ArgandRgba ground, ArgandRgba ink, ArgandPagePalette *out);

/* Redraw text in another palette: every "#rrggbb" in text (either case,
 * optionally followed by two alpha digits, which are kept) that is a role
 * of `from` becomes the same role of `to`, written in lower case; all else
 * is copied as it is. The text is JSON or anything else; nothing is
 * parsed. out receives at most size bytes and is NUL-terminated when size
 * allows; *written is the length the whole result needs (without the NUL),
 * so a call with too small a buffer is OUT_OF_RANGE and says how much to
 * give. */
ArgandResult argand_page_palette_recolor(const ArgandPagePalette *from, const ArgandPagePalette *to, ArgandByteView text, char *out, size_t size,
                                         size_t *written);

#ifdef __cplusplus
}
#endif
#endif
