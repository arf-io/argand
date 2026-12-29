/* An even beat for pictures in a terminal.
 *
 * A terminal shows what it is sent when it is sent, so pictures that come now
 * after 16 and now after 40 milliseconds are seen to stop and go, and ones
 * that come 62 times a second on a display of 60 skip twice a second. Here
 * every picture has its time: the sixtieths of a second counted from the
 * first one. Where pictures keep taking longer than that, to draw or for the
 * terminal to take, every second, third... sixtieth is used, and the spaces
 * stay even. Once there has been time to spare for a second it goes straight
 * to the beat those pictures fit: a computer that was busy for a moment does
 * not leave them slow. Where it soon has to go slower again, it waits longer
 * before the next try.
 *
 * It asks no clock and waits for nothing, so a test gives it any times. */
#ifndef ARGAND_KIT_PACE_H
#define ARGAND_KIT_PACE_H

#include <argand/base.h>

#include <stdbool.h>

enum {
    ARGAND_KIT_PACE_SECOND = 60,       /* beats in a second */
    ARGAND_KIT_PACE_MOST = 12,         /* the slowest: five pictures a second */
    ARGAND_KIT_PACE_LATE = 9,          /* what a picture that took too long counts against ones that did not */
    ARGAND_KIT_PACE_TURN = 27,         /* three such close together, and it goes slower */
    ARGAND_KIT_PACE_SPARE = 60,        /* so many sixtieths with time to spare, and it goes quicker */
    ARGAND_KIT_PACE_SPARE_MOST = 180,  /* the same, where going quicker did not last: twice as many each time, up to this */
    ARGAND_KIT_PACE_LASTED = 300       /* so many sixtieths at a quicker beat, and it did last */
};

typedef struct ArgandKitPace {
    ArgandTimeUs from;          /* beat 0 */
    uint64_t beat;              /* the next picture's */
    unsigned every;             /* a picture every so many beats; 0 before the first */
    unsigned late, need;        /* pictures that took too long, and the beats that each of them needed at least */
    unsigned spare, fit, wait;  /* ones with time to spare, the beats they all fit, and how many sixtieths of them to wait for */
    ArgandTimeUs quicker;       /* when it last went quicker; 0 before that */
} ArgandKitPace;

/* When the next picture is due: now, before the first. */
ArgandTimeUs argand_kit_pace_due(const ArgandKitPace *pace);
/* The time a picture that is begun at `now` is drawn for: the beat, where it is begun on it or a little after, so that
 * what moves goes as far from each picture to the next; `now` itself between beats. */
ArgandTimeUs argand_kit_pace_at(const ArgandKitPace *pace, ArgandTimeUs now);
/* How long to wait between the steps of a motion that is stepped every `usual`: to the middle between two pictures, so
 * that at sixty a second a step comes with every one, every second... of them, whichever is nearest. Where pictures come
 * less often it comes with each: one that has a costly step and one that has none are shown after different times, and
 * the spaces between them are uneven again. `usual` before the first picture. */
ArgandTimeUs argand_kit_pace_step(const ArgandKitPace *pace, ArgandTimeUs usual);
/* A picture begun at `began` was out at `done`. The next one is due at the first beat after that which is its turn. */
void argand_kit_pace_done(ArgandKitPace *pace, ArgandTimeUs began, ArgandTimeUs done);

#endif
