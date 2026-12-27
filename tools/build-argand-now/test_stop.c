/* A step that is stopped at the moment it begins ends then, and not when it would have ended by itself. The program that
 * starts it catches the signal, as one with a screen does, and what it forks has its handlers until it is the step. */
#include "show.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static void caught(int number) { (void)number; }

int main(void)
{
    enum { TIMES = 200 };
    const struct sigaction act = {.sa_handler = caught};
    sigset_t before, after;
    if (sigaction(SIGTERM, &act, NULL) || sigaction(SIGINT, &act, NULL) || sigprocmask(SIG_BLOCK, NULL, &before)) return EXIT_FAILURE;
    for (int i = 0; i < TIMES; ++i) {
        Run run = {.root = ".", .count = 1, .apart = true, .step = {{.title = "Sleep", .share = 1, .words = {"sleep", "20"}}}};
        const double began = run_clock();
        (void)run_on(&run);
        /* Most of them at once, and some a moment later. */
        if (i % 4 == 3) (void)nanosleep(&(struct timespec){.tv_nsec = i * 50000L}, NULL);
        run_stop(&run);
        const double took = run_clock() - began;
        if (took < 10.0 && run.failed && !run.child) continue;
        fprintf(stderr, "stopped for the %dth time, a step went on for %.1f s\n", i + 1, took);
        return EXIT_FAILURE;
    }
    /* The program itself catches what it caught before. */
    struct sigaction still;
    if (sigaction(SIGTERM, NULL, &still) || still.sa_handler != caught || sigprocmask(SIG_BLOCK, NULL, &after) ||
        sigismember(&before, SIGTERM) != sigismember(&after, SIGTERM)) {
        fputs("starting a step changed what the program does with a signal\n", stderr);
        return EXIT_FAILURE;
    }
    printf("a step was stopped %d times as it began\n", TIMES);
    return EXIT_SUCCESS;
}
