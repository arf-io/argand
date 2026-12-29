#ifndef ARGAND_INTERNAL_ROW_RANK_H
#define ARGAND_INTERNAL_ROW_RANK_H

#include <argand/text.h>

/* A cell to sort by. A number is 0.d1d2d3... times ten to the magnitude: its
 * key runs from the first digit that is not zero to the last of the mantissa,
 * with the point and commas between them. Zero has the sign 0 and no key. */
typedef struct ArgandRank {
    ArgandByteView key;
    int64_t magnitude;
    uint32_t row;
    int8_t sign;
    bool number;
} ArgandRank;

static inline bool argand_rank_digit(char c) { return c >= '0' && c <= '9'; }

/* What the cells of a column sort by: their bytes, the number they hold, the last of several numbers, or their place in a
 * list of names. */
typedef struct ArgandRankBy {
    bool numeric, last;
    const ArgandByteView *names;
    size_t name_count;
} ArgandRankBy;

/* The key lies in the text. */
ArgandRank argand_rank(ArgandByteView text, uint32_t row, ArgandRankBy by);
/* The number of a rank that has one, to 17 digits, and never more than 1e100 either way. */
double argand_rank_value(const ArgandRank *rank);
/* What follows the last space of a text. */
ArgandByteView argand_rank_last_word(ArgandByteView text);
/* How to compare two ranks, for qsort. Rows that are equal stay in their order whichever way. */
typedef int (*ArgandRankOrder)(const void *left, const void *right);
ArgandRankOrder argand_rank_order(ArgandRankBy by, bool descending);

#endif
