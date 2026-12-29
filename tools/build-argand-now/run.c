#include "show.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

double run_clock(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0.0;
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

/* A line of this program's own, in the log too. */
static void note(Run *run, const char *text)
{
    run_hear(run, text, strlen(text));
    run_hear(run, "\n", 1);
}

/* ---- the steps ------------------------------------------------------- */

static void finish(Run *run, bool good)
{
    Step *step = &run->step[run->at];
    step->took = run_clock() - step->began;
    step->state = good ? STEP_DONE : STEP_FAILED;
    run->failed = !good;
    if (run->log) fflush(run->log);
    if (run->record) fprintf(run->record, "%.2f %d <\n", run->now - run->zero, run->at);
    if (good) ++run->at;
}

static void start(Run *run)
{
    Step *step = &run->step[run->at];
    int ends[2];
    step->state = STEP_RUNS;
    step->began = run_clock();
    step->done = step->total = 0;
    if (run->record) fprintf(run->record, "%.2f %d >\n", run->now - run->zero, run->at);
    if (run->log) {
        fputs("\n$", run->log);
        for (const char *const *word = step->words; *word; ++word) fprintf(run->log, " %s", *word);
        fputc('\n', run->log);
        fflush(run->log);
    }
    if (pipe(ends)) { note(run, "build-argand-now: no pipe to read the step from"); finish(run, false); return; }
    /* What is forked has this program's handlers until it is the step. A signal that came in between was caught by them and
     * lost, and run_stop waited until the step was over. So signals wait until the handlers are forgotten. */
    static const int ending[] = {SIGTERM, SIGINT, SIGHUP, SIGQUIT};
    sigset_t held, before;
    (void)sigemptyset(&held);
    for (size_t i = 0; i < sizeof ending / sizeof *ending; ++i) (void)sigaddset(&held, ending[i]);
    (void)sigprocmask(SIG_BLOCK, &held, &before);
    const pid_t child = fork();
    if (child) (void)sigprocmask(SIG_SETMASK, &before, NULL);
    if (child < 0) { close(ends[0]); close(ends[1]); note(run, "build-argand-now: the step cannot be started"); finish(run, false); return; }
    if (!child) {
        for (size_t i = 0; i < sizeof ending / sizeof *ending; ++i) (void)signal(ending[i], SIG_DFL);
        (void)sigprocmask(SIG_SETMASK, &before, NULL);
        if (run->apart) (void)setpgid(0, 0);
        const int nothing = open("/dev/null", O_RDONLY);
        if (nothing >= 0) (void)dup2(nothing, STDIN_FILENO);
        (void)dup2(ends[1], STDOUT_FILENO);
        (void)dup2(ends[1], STDERR_FILENO);
        close(ends[0]);
        close(ends[1]);
        if (nothing > STDERR_FILENO) close(nothing);
        if (chdir(run->root)) _exit(126);
        /* execvp takes char *const[], and changes nothing in it. */
        char *words[STEP_WORDS];
        memcpy(words, step->words, sizeof words);
        (void)execvp(words[0], words);
        (void)!write(STDERR_FILENO, words[0], strlen(words[0]));
        (void)!write(STDERR_FILENO, ": not found\n", 12);
        _exit(127);
    }
    if (run->apart) (void)setpgid(child, child);        /* here too: whichever comes first */
    close(ends[1]);
    (void)fcntl(ends[0], F_SETFL, O_NONBLOCK);
    (void)fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    run->child = child;
    run->pipe = ends[0];
}

static int child_status(pid_t child)
{
    int status = 0;
    while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return -1;
    return status;
}

bool run_on(Run *run)
{
    if (run->failed || run->at >= run->count) return false;
    if (run->waits) return true;
    run->now = run_clock();
    if (run->zero <= 0.0) run->zero = run->now;
    if (!run->child) start(run);
    run_second(run, run->now);
    if (!run->child) return !run->failed;
    for (int reads = 0; reads < 64; ++reads) {
        char bytes[4096];
        const ssize_t count = read(run->pipe, bytes, sizeof bytes);
        if (count > 0) { run_hear(run, bytes, (size_t)count); continue; }
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (run->part_bytes) run_hear(run, "\n", 1);
        close(run->pipe);
        const int status = child_status(run->child);
        run->child = 0;
        finish(run, status != -1 && WIFEXITED(status) && !WEXITSTATUS(status));
        break;
    }
    return !run->failed && run->at < run->count;
}

void run_stop(Run *run)
{
    if (!run->child) return;
    (void)kill(run->apart ? -run->child : run->child, SIGTERM);
    (void)child_status(run->child);
    close(run->pipe);
    run->child = 0;
    finish(run, false);
}

void run_again(Run *run)
{
    if (!run->failed) return;
    run->failed = false;
    run->step[run->at].state = STEP_WAITS;
}
