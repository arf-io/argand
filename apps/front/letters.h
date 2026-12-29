/* The headings of the front page: a heavy face (font/) set as large as the window lets it, each letter a block with a
 * face and a side. They are not cells laid over a picture: they are put into the picture that the shader drew, at its
 * own points, and the SDK makes characters of both together, in whichever way it is drawing. */
#ifndef ARGAND_FRONT_LETTERS_H
#define ARGAND_FRONT_LETTERS_H

#include "kit.h"

/* The most lines a heading has: a tape wrapped one word a line on a narrow window. */
enum { LETTER_LINES = 8 };

typedef struct LetterLine {
    char text[32];
    double x, base, cap;        /* where it begins, its foot and how tall, in cells */
    double run, from, to;       /* on a tape: how far it has run to the left, and between which columns it is seen */
} LetterLine;

typedef struct Lettering {
    LetterLine line[LETTER_LINES];
    int lines;
    double narrow;              /* how wide its letters are for their height, by the face's own measure; 0 is 1 */
    double age, pace;           /* seconds since it began to rise, and how slowly it does: 1 is the wordmark's pace */
    double t;                   /* for the colours, which move through it */
    bool still;
    bool sweep;                 /* a light that crosses it */
    bool tape;                  /* each line runs on across the window, over and over */
    /* To grow about a point, which comes to the middle of the window meanwhile; 0 is 1. */
    double scale, focus_x, focus_y, by;
    double fade;                /* 1: gone */
    double veil;                /* 1: the window is inside a letter, and is its colour; 0: it is not */
} Lettering;

bool letters_open(const char *font, size_t bytes);
void letters_close(void);
/* How long a line is, for a height of capitals of 1; both in the same measure, which is square. */
double letters_span(const char *text);
/* A spot inside the ink of a line, as far from every edge as there is one: from where the line begins and up from its foot,
 * and how far the ink goes round it; all for a height of capitals of 1. */
void letters_inside(const char *text, double *x, double *up, double *round);
/* What is wanted from now on. */
void letters_show(const Lettering *lettering);
/* Whether they are still rising. */
bool letters_moving(const Lettering *lettering);
/* Into a picture of so many points for a window of w by h cells. Where there is no picture under them (through), only
 * what they cover is opaque. */
void letters_into(ArgandRgba *points, int across, int down, int w, int h, bool through);
/* Without a shader: as cells over what is there. False: out of memory. */
bool letters_paint(const ArgandKitInk *ink, ArgandKitStrokes *strokes);
/* A painter that draws what another does, and the letters into it. Both last as long as whoever uses it. */
ArgandShaderPainter letters_painter(const ArgandShaderPainter *under, const ArgandCellSize *window);

#endif
