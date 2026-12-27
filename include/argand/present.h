#ifndef ARGAND_PRESENT_H
#define ARGAND_PRESENT_H

#include <argand/color.h>
#include <argand/damage.h>
#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A program gives every color in full, and what a terminal shows of it is made at the end, by the presenter: the nearest of
 * a palette for INDEXED, sent as SGR 38;5, and the nearest of its first sixteen for SIXTEEN, sent as SGR 30 to 37 and 90
 * to 97. SIXTEEN came later, so it is not less than TRUECOLOR: compare these for being equal only. */
typedef enum ArgandColorMode { ARGAND_COLOR_MONO, ARGAND_COLOR_INDEXED, ARGAND_COLOR_TRUECOLOR, ARGAND_COLOR_SIXTEEN } ArgandColorMode;

/* What the person at the terminal wants of colors. AUTO is every color, unless this terminal is known to show fewer. */
typedef enum ArgandColorChoice {
    ARGAND_COLORS_AUTO, ARGAND_COLORS_TRUECOLOR, ARGAND_COLORS_256, ARGAND_COLORS_16, ARGAND_COLORS_NONE
} ArgandColorChoice;
/* "auto", "truecolor", "256", "16" and "none", for an option of your program and for the environment variable ARGAND_COLORS;
 * "24bit", "indexed" and "mono" are taken too. The name of an unknown choice is NULL; an unknown name is
 * UNSUPPORTED_CAPABILITY and leaves *out. */
const char *argand_color_choice_name(ArgandColorChoice choice);
ArgandResult argand_color_choice_parse(const char *name, ArgandColorChoice *out);

/* Why a terminal is sent the colors it is sent. */
typedef enum ArgandColorReason {
    ARGAND_COLOR_BY_PROGRAM,       /* The program said so itself. */
    ARGAND_COLOR_BY_CHOICE,        /* The person did: ARGAND_COLORS, or an option of the program. */
    ARGAND_COLOR_BY_NO_COLOR,      /* The environment has NO_COLOR. */
    ARGAND_COLOR_BY_COLORTERM,     /* COLORTERM says every color. */
    ARGAND_COLOR_BY_TERM,          /* The name in TERM is one that is known. */
    ARGAND_COLOR_BY_TERM_PROGRAM,  /* The program in TERM_PROGRAM is, in this version. */
    ARGAND_COLOR_BY_DEFAULT,       /* Nothing speaks against every color. */
    ARGAND_COLOR_BY_ANSWER,        /* The terminal was asked, and shows fewer. */
    ARGAND_COLOR_BY_OUTPUT         /* The output is no terminal, or one that knows no controls. */
} ArgandColorReason;
/* One word each: "program", "chosen", "NO_COLOR", "COLORTERM", "TERM", "TERM_PROGRAM", "assumed", "answered", "output". */
const char *argand_color_reason_name(ArgandColorReason reason);

/* How pictures (picture_view.h) go to a terminal. */
typedef enum ArgandPictureWay {
    ARGAND_PICTURES_CHARACTERS,    /* As the characters they are drawn with, which every terminal shows. */
    ARGAND_PICTURES_ASK,           /* The terminal host asks the terminal and takes the best way it knows. Elsewhere: characters. */
    ARGAND_PICTURES_KITTY,         /* The kitty graphics protocol, by placeholders: kitty 0.28 and others. */
    ARGAND_PICTURES_ITERM,         /* The inline images of iTerm2, OSC 1337. */
    ARGAND_PICTURES_SIXEL          /* Sixels, at most 255 colors to a picture. */
} ArgandPictureWay;
/* "characters", "ask", "kitty", "iterm" and "sixel", for an option of your program. The name of an unknown way is NULL; an
 * unknown name is UNSUPPORTED_CAPABILITY and leaves *out. */
const char *argand_picture_way_name(ArgandPictureWay way);
ArgandResult argand_picture_way_parse(const char *name, ArgandPictureWay *out);

/* Zero members are stock. A picture is on the screen as characters at once, and its pixels follow. A terminal that speaks
 * the kitty protocol keeps pictures: the characters stay until it has all of one, and then it moves and is covered like
 * text. The other ways paint pixels over cells, so they fill in from the top, a step at a time, and a cell that was
 * covered or has moved is painted again; the last row stays characters, for an image there can scroll the screen. With
 * ARGAND_COLOR_MONO, in plain output and in a full presentation a picture is characters. */
typedef struct ArgandTerminalPictures {
    ArgandPictureWay way;
    ArgandCellSize cell;           /* The pixels of a cell of this terminal; zero: as the tree lays pictures out. Sixels need
                                    * it, and exactly: without it pictures are characters. */
    uint32_t step_pixels;          /* Pixels drawn and sent with one frame, so that nothing else waits; zero: 65,536. */
    uint32_t most_pixels;          /* Kitty: of one picture; a larger one is sent smaller, and the terminal enlarges it; zero: 4,194,304. */
    size_t terminal_bytes;         /* Kitty: what the terminal may hold of them, four bytes to a pixel; zero: 128 MiB. */
    uint32_t first_id;             /* Kitty: where the numbers of the pictures begin, for every program in a terminal
                                    * takes them from the same store; zero: a fixed one. The terminal host picks one. */
    bool tmux;                     /* Kitty: wrapped for tmux to pass on, which needs its option allow-passthrough. iTerm2's
                                    * images and sixels are characters then: tmux does not know which cells they are in. */
    uint32_t colors;               /* Sixels: how many the terminal has for an image, from 2; zero: 256. */
    ArgandCellSize image_pixels;   /* Sixels: the largest image it takes; a picture is several. Zero: 1,000 by 1,000. */
} ArgandTerminalPictures;

typedef struct ArgandTerminalCapabilities {
    ArgandColorMode color;
    bool interactive, utf8, pointer, bracketed_paste;
    ArgandGlyphSet glyphs;         /* HALF_BLOCKS and BRAILLE: what the terminal shows (base.h). */
    ArgandWidthPolicy width;
    bool clipboard;                /* Copied text goes to the terminal's clipboard, and the clipboard's keys work (clipboard.h). */
    bool links;                    /* Glyphs that lead to an address (argand_frame_link) are sent as links, OSC 8. Off, they are plain text. */
    uint32_t link_bytes;           /* A longer address is sent as plain text; zero: ARGAND_LINK_TERMINAL_BYTES. */
    ArgandTerminalPictures pictures;
    uint32_t letters;              /* The ARGAND_LETTERS_ marks the terminal shows (frame.h): they are sent as SGR 1, 3, 4
                                    * and 9, also without colours. A mark that is not named is not sent, and its glyph is
                                    * plain; zero sends none. */
} ArgandTerminalCapabilities;

/* The stock limit for an address: what common terminals take. */
enum { ARGAND_LINK_TERMINAL_BYTES = 2083 };

enum { ARGAND_XTERM256_COLORS = 256 };
/* Fill the first 256 entries with the reference xterm palette. A terminal
 * with a custom palette can supply those entries directly instead. */
ArgandResult argand_xterm256_palette(ArgandRgba *colors, size_t count);

/* A sink shows frames. `damage` (damage.h) says what changed since the frame before: NULL, or any reason
 * but PARTIAL, means every cell. A sink that ignores it and shows every cell is always right. */
typedef struct ArgandFrameSink {
    void *context;
    ArgandResult (*present)(void *context, const ArgandFrame *frame, const ArgandDamageView *damage, ArgandTimeUs now);
} ArgandFrameSink;

/* The sink borrows the frame and the damage during the call. The caller owns clock and I/O. Damage with a
 * reason past ARGAND_DAMAGE_GAP, more than ARGAND_DAMAGE_RECTS rectangles, or a count without rectangles is
 * refused before the sink is called. */
ArgandResult argand_frame_present(const ArgandFrameSink *sink, const ArgandFrame *frame, const ArgandDamageView *damage,
                                  ArgandTimeUs now);

typedef ArgandResult (*ArgandOutputWrite)(void *context, ArgandByteView bytes);

typedef struct ArgandAnsiPresenter {
    ArgandTerminalCapabilities capabilities;
    ArgandRgba matte;           /* RGB beneath transparent frame colors. */
    ArgandPaletteView palette;  /* Opaque entries in the terminal's index order; none (a count of zero): the
                                 * reference xterm palette of argand_xterm256_palette. */
    ArgandOutputWrite write;
    void *write_context;
} ArgandAnsiPresenter;

/* Compatible with ArgandFrameSink.present. Context points to an ArgandAnsiPresenter.
 * Interactive output clears and addresses the display. Noninteractive
 * output writes plain rows. Every cell is written whatever the damage says;
 * damage that argand_frame_present would refuse is refused here too. Write
 * callbacks must consume the entire slice before returning success.
 * Transport failures can leave partial output. */
ArgandResult argand_ansi_present(void *context, const ArgandFrame *frame, const ArgandDamageView *damage, ArgandTimeUs now);

/* A differential presenter. It remembers what the terminal shows and writes
 * only the cells that changed, each resolved exactly as argand_ansi_present
 * resolves it, so the terminal ends up showing the same cells. A space is
 * sent without a foreground, which nobody sees. It owns the
 * frame rectangle from the terminal origin and never clears the display:
 * content outside the rectangle is left as it is. The caller serializes
 * access; the differ borrows nothing between calls. */
typedef struct ArgandAnsiDiff ArgandAnsiDiff;
typedef struct ArgandAnsiDiffStats {
    uint64_t frames, bytes, cells_changed, runs;   /* totals since create */
    size_t last_bytes, last_cells_changed;         /* the latest present */
    uint64_t rows_kept;                            /* rows taken as they were because the damage left them alone */
    size_t last_rows_kept;
    uint64_t pictures, picture_bytes;              /* pictures, or frames of them, that the terminal got whole, and the bytes of all that was sent of them */
    ArgandPictureWay picture_way;                  /* How those of the latest frame go out. Characters also where the way that was named cannot be used. */
} ArgandAnsiDiffStats;
ArgandResult argand_ansi_diff_create(const ArgandAllocator *allocator, ArgandAnsiDiff **out);
void argand_ansi_diff_destroy(ArgandAnsiDiff *diff);
/* Forget what the terminal shows: the next present repaints every cell. Call after a resize the caller
 * did not present, after another writer drew on the terminal, or after re-entering the alternate screen. */
void argand_ansi_diff_invalidate(ArgandAnsiDiff *diff);
/* Present `frame` through `presenter`, writing only what changed since the last successful present.
 * `damage`, which may be NULL, is the frame's damage (damage.h) from the tree that made it: when it is
 * PARTIAL and its generation follows the one this differ showed last, a row no rectangle touches is taken
 * as it was, without reading the frame. Any other damage, or none, compares every cell. Damage that does
 * not describe this frame against the one shown last gives a wrong picture: pass NULL when unsure.
 * Interactive output goes to the write callback in one call per frame, as cursor-addressed runs with
 * colour changes only where they change; with `synchronized` it is bracketed by DEC 2026. Nothing
 * changed writes nothing. The first present, and the first after an invalidation, a frame size change
 * or a change of capabilities, matte or palette, rewrites every cell in place after an attribute reset.
 * Attributes stay set between frames. Noninteractive presenters get argand_ansi_present's plain rows in
 * one call. Any failure leaves the statistics unchanged and makes the next present a full repaint. */
ArgandResult argand_ansi_diff_present(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter, const ArgandFrame *frame,
                                      const ArgandDamageView *damage, bool synchronized);
/* How far a color may be from the cell's own, in levels of 255 in each channel, where that saves a
 * write: a cell that is that near to what it shows already is left, and one that is written takes the
 * color that is set already if that is as near. Zero, as created, shows every color exactly; more than
 * ARGAND_ANSI_TOLERANCE_LIMIT is INVALID_ARGUMENT. It is measured from the cell's own color each time, so it
 * does not add up from frame to frame. In a slow change of many cells most steps are of one level, and a
 * tolerance of 1, which nobody sees, sends a half to a third of the bytes. Truecolor only. The next
 * present after it is set to zero writes the cells that are not exact. */
enum { ARGAND_ANSI_TOLERANCE_LIMIT = 8 };
ArgandResult argand_ansi_diff_set_tolerance(ArgandAnsiDiff *diff, uint8_t levels);
/* Columns the terminal shows within the tolerance and not exactly; zero before the first present and
 * after an invalidation. */
size_t argand_ansi_diff_held(const ArgandAnsiDiff *diff);
ArgandAnsiDiffStats argand_ansi_diff_stats(const ArgandAnsiDiff *diff);
/* Whether some of a picture is still on its way to the terminal, or there and not yet shown: present again soon, the same
 * frame if there is no newer one. Each present sends capabilities.pictures.step_pixels of it. */
bool argand_ansi_diff_pending(const ArgandAnsiDiff *diff);
/* Take back from the terminal the pictures it was given: when the program leaves it, before the alternate screen is left.
 * The next present sends them again. */
ArgandResult argand_ansi_diff_drop_pictures(ArgandAnsiDiff *diff, const ArgandAnsiPresenter *presenter);

#ifdef __cplusplus
}
#endif
#endif
