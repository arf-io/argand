/* kit_pace: pictures come evenly, whatever each one takes. The times are made up; nothing here waits. */
#include "kit_pace.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "pace line %d: %s\n", __LINE__, #test); exit(1); } } while (0)

typedef struct Run { ArgandKitPace pace; ArgandTimeUs now; } Run;

/* One picture that takes `took`, begun `late` after it is due. The time it is drawn for. */
static ArgandTimeUs picture(Run *run, ArgandTimeUs took, ArgandTimeUs late)
{
    const ArgandTimeUs due = argand_kit_pace_due(&run->pace);
    if (due > run->now) run->now = due;
    run->now += late;
    const ArgandTimeUs began = run->now, at = argand_kit_pace_at(&run->pace, began);
    run->now += took;
    argand_kit_pace_done(&run->pace, began, run->now);
    CHECK(argand_kit_pace_due(&run->pace) > run->now);
    return at;
}

static ArgandTimeUs apart(ArgandTimeUs a, ArgandTimeUs b) { return a > b ? a - b : b - a; }

int main(void)
{
    /* Sixty a second, and not one more in an hour: no fraction of a beat is lost. A picture that is begun a little late
     * is still drawn for its beat. */
    Run run = {.now = 5000000};
    ArgandTimeUs before = picture(&run, 4000, 0);
    CHECK(before == 5000000 && run.pace.every == 1);
    for (int i = 1; i <= 60 * 3600; ++i) {
        const ArgandTimeUs at = picture(&run, 3000 + (ArgandTimeUs)i * 7919 % 9000, (ArgandTimeUs)i * 104729 % 900);
        CHECK(apart(at - before, 16667) <= 1);
        before = at;
    }
    CHECK(before == 5000000 + (ArgandTimeUs)3600 * 1000000 && run.pace.every == 1);

    /* One long picture now and then misses its beats and changes nothing else. */
    for (int i = 1; i <= 600; ++i) {
        (void)picture(&run, i % 40 ? 5000 : 45000, 0);
        CHECK(run.pace.every == 1 && (run.now - 5000000) % 1000000 < 1000000);
    }

    /* Now short and now long, which alternated between one beat and two: after a few it keeps to the longer one. */
    run = (Run){.now = 1000};
    for (int i = 0; i < 12; ++i) (void)picture(&run, i % 2 ? 22000 : 9000, 0);
    CHECK(run.pace.every == 2);
    before = picture(&run, 9000, 0);
    for (int i = 0; i < 2000; ++i) {
        const ArgandTimeUs at = picture(&run, i % 2 ? 22000 : 9000, 100);
        CHECK(apart(at - before, 33333) <= 1);
        before = at;
    }

    /* A terminal that takes 70 milliseconds for each: every fifth beat, evenly, and not as fast as it can. */
    run = (Run){.now = 0};
    for (int i = 0; i < 8; ++i) (void)picture(&run, 70000, 0);
    CHECK(run.pace.every == 5);
    before = picture(&run, 70000, 0);
    for (int i = 0; i < 100; ++i) {
        const ArgandTimeUs at = picture(&run, 70000, 0);
        CHECK(apart(at - before, 83333) <= 1);
        before = at;
    }
    /* With time to spare it comes back to sixty in little more than a second, and not by way of every beat between. */
    ArgandTimeUs since = run.now;
    while (run.pace.every > 1) {
        (void)picture(&run, 4000, 0);
        CHECK(run.pace.every == 5 || run.pace.every == 1);
        CHECK(run.now - since < 1500000);
    }
    /* To the beat that the pictures fit, where that is not sixty: 20 milliseconds in every second one. */
    for (int i = 0; i < 8; ++i) (void)picture(&run, 70000, 0);
    CHECK(run.pace.every == 5);
    for (int i = 0; i < 200; ++i) (void)picture(&run, 20000, 0);
    CHECK(run.pace.every == 2);
    /* A busy computer holds three pictures up for a fifth of a second each: five a second, for a second or so. */
    run = (Run){.now = 0};
    for (int i = 0; i < 600; ++i) (void)picture(&run, 4000, 0);
    for (int i = 0; i < 3; ++i) (void)picture(&run, 200000, 0);
    CHECK(run.pace.every == ARGAND_KIT_PACE_MOST);
    for (since = run.now; run.pace.every > 1;) {
        (void)picture(&run, 4000, 0);
        CHECK(run.now - since < 1500000);
    }
    /* Of three late ones it is the quickest that says how slow: one long wait among them is not the next picture's. */
    run = (Run){.now = 0};
    (void)picture(&run, 4000, 0);
    (void)picture(&run, 20000, 0);
    (void)picture(&run, 400000, 0);
    (void)picture(&run, 20000, 0);
    CHECK(run.pace.every == 2);
    /* Where going quicker never lasts, it is tried less often: at most every three seconds. */
    run = (Run){.now = 0};
    unsigned tries = 0;
    while (run.now < 60000000) {
        const unsigned every = run.pace.every;
        (void)picture(&run, every > 1 ? 9000 : 30000, 0);
        if (every > 1 && run.pace.every == 1) ++tries;
    }
    CHECK(tries >= 15 && tries <= 20);
    /* A long one now and then does not keep it slow. */
    run = (Run){.now = 0};
    for (int i = 0; i < 8; ++i) (void)picture(&run, 20000, 0);
    CHECK(run.pace.every == 2);
    for (int i = 0; i < 400; ++i) (void)picture(&run, i % 40 ? 11000 : 19000, 0);
    CHECK(run.pace.every == 1);
    /* Ones that only just make their beat are not late. */
    for (int i = 0; i < 1000; ++i) (void)picture(&run, 16000, 0);
    CHECK(run.pace.every == 1);
    /* Where a quicker beat would just do, it stays: 14 milliseconds in every second beat. */
    run = (Run){.now = 0};
    for (int i = 0; i < 8; ++i) (void)picture(&run, 20000, 0);
    CHECK(run.pace.every == 2);
    for (int i = 0; i < 1000; ++i) (void)picture(&run, 14000, 0);
    CHECK(run.pace.every == 2);

    /* A motion with a step of its own keeps time with the pictures: every fourth at sixty a second, each one at twenty. */
    run = (Run){.now = 0};
    CHECK(argand_kit_pace_step(&run.pace, 66000) == 66000);
    for (int slow = 0; slow < 2; ++slow) {
        for (int i = 0; i < 8; ++i) (void)picture(&run, slow ? 40000 : 5000, 0);
        CHECK(run.pace.every == (slow ? 3 : 1));
        ArgandTimeUs stepped = picture(&run, 5000, 0);
        int steps = 0;
        for (int i = 1; i <= 120; ++i) {
            const ArgandTimeUs at = picture(&run, slow ? 40000 : 5000, (ArgandTimeUs)i * 7919 % 2000);
            if (at - stepped < argand_kit_pace_step(&run.pace, 66000)) continue;
            CHECK(apart(at - stepped, slow ? 50000 : 66667) <= 1);
            stepped = at;
            ++steps;
        }
        CHECK(steps == (slow ? 120 : 30));
    }
    /* Two pictures' worth of a step, at thirty a second: one in each all the same, so that no two differ in what they cost. */
    run = (Run){.now = 0};
    for (int i = 0; i < 8; ++i) (void)picture(&run, 20000, 0);
    CHECK(run.pace.every == 2 && argand_kit_pace_step(&run.pace, 66000) == 33333 - 16666);
    for (int i = 0; i < 8; ++i) (void)picture(&run, 40000, 0);
    /* A step shorter than a picture is one in each. */
    CHECK(argand_kit_pace_step(&run.pace, 1000) == 25000);

    /* Never slower than five a second, and past that it goes on as it can. */
    run = (Run){.now = 0};
    for (int i = 0; i < 20; ++i) (void)picture(&run, 900000, 0);
    CHECK(run.pace.every == ARGAND_KIT_PACE_MOST);

    /* A key between beats is drawn for when it came, and the beat stays where it was. */
    run = (Run){.now = 0};
    (void)picture(&run, 2000, 0);
    const ArgandTimeUs due = argand_kit_pace_due(&run.pace);
    CHECK(argand_kit_pace_at(&run.pace, 7000) == 7000);
    argand_kit_pace_done(&run.pace, 7000, 9000);
    CHECK(argand_kit_pace_due(&run.pace) == due);
    /* One that is still being drawn when the beat comes takes it. */
    argand_kit_pace_done(&run.pace, 12000, due + 100);
    CHECK(argand_kit_pace_due(&run.pace) > due + 100 && argand_kit_pace_due(&run.pace) <= due + 16667);
    /* A program that was stopped for an hour does not make up for it. */
    run.now = due + (ArgandTimeUs)3600 * 1000000;
    (void)picture(&run, 2000, 0);
    CHECK(argand_kit_pace_due(&run.pace) - run.now <= 16667);
    /* A clock that stands still. */
    argand_kit_pace_done(&run.pace, run.now, run.now - 1);
    printf("pace: even at sixty, at thirty with pictures of two lengths and at twelve in a slow terminal\n");
    return 0;
}
