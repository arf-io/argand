#ifndef ARGAND_TEXT_PATH_H
#define ARGAND_TEXT_PATH_H

#include <argand/animation.h>
#include <argand/color.h>
#include <argand/base.h>
#include <argand/text.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Letters that leave their place, as data: the members path, light, sparks
 * and extras of ArgandTextEffect (<argand/text_effect.h>). A letter sets out
 * from the path's start, follows its legs and ends on its own cell in its own
 * color, so the last picture is the plain text. Everything is a function of
 * the seed and the time: any moment can be painted by itself, the length of
 * the whole is known before it starts (argand_text_effect_measure), and an
 * effect with any of this that hides is the same one played backwards.
 *
 * Distances are in columns, and a row counts as two of them, as a cell is
 * about twice as high as it is wide; offsets and scatter are in cells of
 * their own axis. Blanks do not travel: they are there once their turn has
 * come. Numbers have to be finite and at most a million either way.
 * All pointers are borrowed for the call; a text effect view copies them. */

/* Where a point is, for each axis by itself. */
typedef enum ArgandTextPlace {
    ARGAND_TEXT_PLACE_HOME,      /* The letter's own cell. */
    ARGAND_TEXT_PLACE_BOX,       /* share of the way from the text's middle to its edge: -1 left or top, 0 middle, 1 right or bottom; more goes past it. */
    ARGAND_TEXT_PLACE_RING,      /* On a circle around the middle: radius, angle and the path's rings. */
    ARGAND_TEXT_PLACE_HERE,      /* Where the leg begins, moved by share of the way home. In a path's start it is HOME. */
    ARGAND_TEXT_PLACE_OTHER,     /* The cell of another letter. All letters trade places, none keeps its own. */
    ARGAND_TEXT_PLACE_OTHER_ROW  /* Down: the row of another line, the same for the whole line. Across: HOME. */
} ArgandTextPlace;

/* A zero point is the letter's own cell. */
typedef struct ArgandTextWaypoint {
    ArgandTextPlace across, down;
    ArgandPoint share;           /* For BOX and HERE. */
    ArgandPoint offset;          /* Cells added. */
    ArgandPoint scatter;         /* Cells at most to either side, by chance: one chance for each of the path's groups. */
    ArgandPoint stray;           /* The same with a chance for each letter. */
    double radius;               /* RING: in rows; zero: around the whole text. */
    double angle_degrees;        /* RING: clockwise, zero is right of the middle. */
    double angle_scatter_degrees; /* At most this much to either side, for each group. */
} ArgandTextWaypoint;

typedef enum ArgandTextWay {
    ARGAND_TEXT_WAY_STRAIGHT,    /* From point to point. */
    ARGAND_TEXT_WAY_CURVED,      /* One bow through all points. */
    ARGAND_TEXT_WAY_AROUND       /* Around the text's middle, by the shorter side of it and turns. */
} ArgandTextWay;

/* One leg of the way. The letter's own cell is always added behind the
 * points of a path's last leg; another leg without points stays where it
 * is, and may turn there. With both duration_us and speed zero it takes no
 * time, unless the effect gives the letters a duration.
 *
 * glyphs stand in for the letter where they are as wide as it is. With
 * glyph_us they follow one another in that step and begin again; with zero
 * they are spread over the way, the last one before its end. An empty entry
 * is the letter itself. colors are laid over the letter's own color, alpha
 * saying how much of it they hide, and blend into one another the same two
 * ways: with color_us a round through all of them takes count steps. */
typedef struct ArgandTextLeg {
    const ArgandTextWaypoint *points;
    size_t count;                /* At most 16. */
    ArgandTextWay way;
    int32_t turns;               /* AROUND: whole turns more, below zero against the clock. */
    int32_t turns_step;          /* Added once for each ring further out. */
    bool counter;                /* Every second ring turns the other way. */
    ArgandTimeUs wait_us;        /* Before it sets out. */
    ArgandTimeUs duration_us;    /* Time on the way, or zero for speed. */
    double speed;                /* Columns a second. */
    ArgandEasing easing;
    uint32_t repeat;             /* How often, each time with new chances; zero: once. At most 64. */
    const ArgandByteView *glyphs;
    size_t glyph_count;          /* At most 256. */
    ArgandTimeUs glyph_us;
    const ArgandRgba *colors;
    size_t color_count;          /* At most 16. */
    ArgandTimeUs color_us;
    double dim;                  /* How much of its strength the letter has lost at the end, 0..1. */
} ArgandTextLeg;

/* Who shares one chance of the points' scatter. */
typedef enum ArgandTextGroup {
    ARGAND_TEXT_GROUP_LETTER, ARGAND_TEXT_GROUP_WORD, ARGAND_TEXT_GROUP_ROW, ARGAND_TEXT_GROUP_COLUMN,
    ARGAND_TEXT_GROUP_ALL
} ArgandTextGroup;

/* A path without legs moves nothing. When each letter sets out is the
 * effect's order and schedule. The effect's duration_us, when it is not
 * zero, is the time each letter takes for all its legs together. */
typedef struct ArgandTextPath {
    ArgandTextWaypoint start;
    const ArgandTextLeg *legs;
    size_t count;                /* At most 16. */
    ArgandTextGroup group;
    uint32_t rings;              /* The letters are dealt to so many circles, further ones holding more; at most 64. RING puts them there side by side. */
    bool shown;                  /* The letters stand at the start before they set out. */
    double fade;                 /* The share of the way on which a letter appears; zero: at once. */
} ArgandTextPath;

/* Lights wander over the text by chance and show what they fall on. After
 * duration_us they open until all is lit. Without count and flash_every_us
 * there is none; with flashes alone the whole text is at rest between them. */
typedef struct ArgandTextLight {
    uint32_t count;              /* At most 16. */
    double radius;               /* In columns; zero: 8. */
    double soft;                 /* The share of the radius on which it fades, 0..1. */
    double rest;                 /* How strong the letters are where no light falls, 0..1. */
    ArgandRgba color;            /* Laid over the lit letters, alpha saying how much. */
    ArgandTimeUs wander_us;      /* From one turning point to the next; zero: 0.9 s. */
    ArgandTimeUs duration_us;    /* Zero: until every letter has arrived. */
    ArgandTimeUs open_us;        /* Zero: at once. */
    ArgandTimeUs flash_every_us; /* A flash that lights all falls once in so long, by chance; zero: none. */
    ArgandTimeUs flash_us;       /* How long one lasts, fading; zero: 0.12 s. */
} ArgandTextLight;

/* Thrown where a letter arrives, over the text, in the letter's color. */
typedef struct ArgandTextSparks {
    uint32_t count;              /* For each arrival, at most 16; zero: none. */
    uint32_t every;              /* Only every so manyth letter by rank; zero: all. */
    ArgandTimeUs life_us;        /* Zero: 0.4 s. */
    double speed;                /* Columns a second, half to whole by chance; zero: 12. */
    double spread_degrees;       /* The fan they fly up in; zero: 160. */
    double gravity;              /* Rows a second faster downwards each second. */
    const ArgandByteView *glyphs; /* One column wide, over the life; none: a middle dot. */
    size_t glyph_count;
    const ArgandRgba *colors;    /* Over the life, laid over the letter's color. */
    size_t color_count;
} ArgandTextSparks;

/* Characters that are not in the text. Each copy sets out step_us after the
 * one before and goes its own path to a cell of the text found by chance,
 * where it is gone. With writes it has no path: it stands on the letter that
 * set out last, copy n on the nth before it, until all have arrived. */
typedef struct ArgandTextExtra {
    const ArgandByteView *glyphs; /* One column wide, over its way, or by glyph_us; at least one. */
    size_t glyph_count;
    ArgandTimeUs glyph_us;
    uint32_t count;              /* Copies, at most 1024; zero: one. */
    bool writes;
    ArgandTextPath path;
    ArgandTimeUs start_us, step_us, jitter_us;
    ArgandPoint offset;          /* With writes: cells from the letter. */
    const ArgandRgba *colors;    /* Over its way, or from copy to copy; laid over the text's base color. */
    size_t color_count;
    double dim;                  /* How much of its strength it has lost at the end of the way or at the last copy, 0..1. */
} ArgandTextExtra;

#ifdef __cplusplus
}
#endif
#endif
