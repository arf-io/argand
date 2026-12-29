#ifndef ARGAND_INTERNAL_COLOR_ASK_H
#define ARGAND_INTERNAL_COLOR_ASK_H

#include <argand/base.h>

/* Whether a terminal shows every color, found by asking it: a color is set, and it is asked which color is set (DECRQSS).
 * One that says another, the nearest that it has, does not show every color. So does a GNU screen before version 5, which
 * is known by its number (DA2) and by nothing else. Saying the same color, saying that it does not know the question, as
 * tmux does, or saying nothing lowers nothing. The questions go out before the first picture, for a terminal that does not
 * know them can print a few letters of them. */
#define ARGAND_COLOR_QUESTION "\x1b[38;2;1;2;3m\x1bP$qm\x1b\\\x1b[0m\x1b[>c"

typedef struct ArgandColorAnswers {
    bool asked, ended;          /* the second question has been answered, and so has the first, if it ever is */
    bool fewer;                 /* it does not show every color */
} ArgandColorAnswers;

/* A string (after ESC P) and the numbers of DA2 (between ESC [ > and c). */
void argand_color_answer(ArgandColorAnswers *answers, ArgandByteView text);
void argand_color_version(ArgandColorAnswers *answers, ArgandByteView numbers);

#endif
