#ifndef ARGAND_INTERNAL_PICTURE_ASK_H
#define ARGAND_INTERNAL_PICTURE_ASK_H

#include <argand/present.h>

/* What a terminal said about itself when it was asked how it shows pictures. The decoder writes it down
 * (input_internal.h), picture_ask.c asks and decides. */
enum { ARGAND_ANSWER_LIMIT = 256 };
typedef struct ArgandPictureAnswers {
    enum { ASK_NOTHING, ASK_NAME, ASK_WAYS, ASK_DONE } round;
    char name[64];                 /* Its name and version; empty when it gave none. */
    ArgandCellSize cell;           /* The pixels of a cell. */
    ArgandCellSize sharp;          /* The same from a terminal that counts in points and says how many pixels one has. */
    bool kitty, placeholders, files, sixels;
    uint32_t colors;               /* Of an image of sixels, and the largest that it takes; zero: it did not say. */
    ArgandCellSize image_pixels;
    /* The control string that is coming in, while an answer is expected. */
    char text[ARGAND_ANSWER_LIMIT];
    size_t count;
    unsigned char kind;            /* The letter it began with, or zero: not kept. */
} ArgandPictureAnswers;

/* A control string of this kind is whole. */
void argand_picture_answer(ArgandPictureAnswers *answers, unsigned char kind, ArgandByteView text);

#endif
