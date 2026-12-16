/* An even beat for pictures in a terminal.
 *
 * A terminal shows what it is sent when it is sent, so pictures that come now
 * after 16 and now after 40 milliseconds are seen to stop and go, and ones
 * that come 62 times a second on a display of 60 skip twice a second. Here
 * every picture has its time: the sixtieths of a second counted from the
 * first one. Where pictures keep taking longer than that, to draw or for the
 * terminal to take, every second, third... sixtieth is used, and the spaces
 * stay even; once there is time to spare for a while it goes back.
 *
 * It asks no clock and waits for nothing, so a test gives it any times. */
#ifndef ARGAND_KIT_PACE_H
#define ARGAND_KIT_PACE_H

#include <argand/base.h>

#include <stdbool.h>

enum {
    AK_PACE_SECOND = 60,        /* beats in a second */
    AK_PACE_MOST = 12,          /* the slowest: five pictures a second */
    AK_PACE_LATE = 9,           /* what a picture that took too long counts against ones that did not */
    AK_PACE_TURN = 27,          /* three such close together, and it goes slower */
    AK_PACE_SPARE = 180         /* so many sixtieths with time to spare, and it goes quicker */
};

typedef struct AkPace {
    ArgandTimeUs from;          /* beat 0 */
    uint64_t beat;              /* the next picture's */
    unsigned every;             /* a picture every so many beats; 0 before the first */
    unsigned late, need, spare;
} AkPace;

/* When the next picture is due: now, before the first. */
ArgandTimeUs ak_pace_due(const AkPace *pace);
/* The time a picture that is begun at `now` is drawn for: the beat, where it is begun on it or a little after, so that
 * what moves goes as far from each picture to the next; `now` itself between beats. */
ArgandTimeUs ak_pace_at(const AkPace *pace, ArgandTimeUs now);
/* How long to wait between the steps of a motion that is stepped every `usual`: to the middle between two pictures, so
 * that at sixty a second a step comes with every one, every second... of them, whichever is nearest. Where pictures come
 * less often it comes with each: one that has a costly step and one that has none are shown after different times, and
 * the spaces between them are uneven again. `usual` before the first picture. */
ArgandTimeUs ak_pace_step(const AkPace *pace, ArgandTimeUs usual);
/* A picture begun at `began` was out at `done`. The next one is due at the first beat after that which is its turn. */
void ak_pace_done(AkPace *pace, ArgandTimeUs began, ArgandTimeUs done);

#endif
