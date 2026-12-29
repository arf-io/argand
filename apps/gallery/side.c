#include "side.h"

#if defined(ARGAND_KIT_WEB_PAGE) || defined(__wasm__)

bool side_give(Exhibit *exhibit, ArgandTimeUs now, ArgandCellSize size) { (void)exhibit; (void)now; (void)size; return false; }
bool side_there(void) { return false; }
bool side_free(void) { return false; }
void side_take(const Exhibit *exhibit) { (void)exhibit; }
void side_close(void) { }

#else

#include <pthread.h>
#include <signal.h>

static struct {
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t changed;
    bool open, refused;             /* refused: the system gave no thread, and is not asked again. */
    Exhibit *away;                  /* The program's own: what it has given and not taken back. */
    Exhibit *work;                  /* Under the lock: what is to be done. NULL once it is. */
    ArgandTimeUs now;
    ArgandCellSize size;
    ArgandFrame *picture;           /* A copy of what the piece drew, made over there. */
    bool quit;
} side = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};

static void *run(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&side.lock);
    for (;;) {
        while (!side.work && !side.quit) pthread_cond_wait(&side.changed, &side.lock);
        if (!side.work) break;
        Exhibit *exhibit = side.work;
        const ArgandTimeUs now = side.now;
        const ArgandCellSize size = side.size;
        pthread_mutex_unlock(&side.lock);
        exhibit_advance(exhibit, now, size);
        ArgandFrame *picture = exhibit_picture(exhibit);
        pthread_mutex_lock(&side.lock);
        side.picture = picture;
        side.work = NULL;
        pthread_cond_signal(&side.changed);
    }
    pthread_mutex_unlock(&side.lock);
    return NULL;
}

bool side_there(void)
{
    if (side.open || side.refused) return side.open;
    /* Signals are for the program's own thread, which waits for them. */
    sigset_t all, before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    side.quit = false;
    side.open = pthread_create(&side.thread, NULL, run, NULL) == 0;
    side.refused = !side.open;
    pthread_sigmask(SIG_SETMASK, &before, NULL);
    return side.open;
}

/* The other thread is done with the piece: it is the program's again, with a picture for its next way. */
static void back(void)
{
    if (side.picture) {
        argand_frame_destroy(side.away->still);
        side.away->still = side.picture;
        side.away->still_fresh = true;
        side.picture = NULL;
    }
    side.away->away = false;
    side.away = NULL;
}

bool side_free(void)
{
    if (!side_there()) return false;
    if (!side.away) return true;
    pthread_mutex_lock(&side.lock);
    const bool done = !side.work;
    pthread_mutex_unlock(&side.lock);
    if (done) back();
    return done;
}

bool side_give(Exhibit *exhibit, ArgandTimeUs now, ArgandCellSize size)
{
    if (exhibit->pictures || !side_free()) return false;
    if (!exhibit->still_fresh) {
        ArgandFrame *picture = exhibit_picture(exhibit);
        if (!picture) return false;
        argand_frame_destroy(exhibit->still);
        exhibit->still = picture;
        exhibit->still_fresh = true;
    }
    exhibit->away = true;
    side.away = exhibit;
    pthread_mutex_lock(&side.lock);
    side.work = exhibit;
    side.now = now;
    side.size = size;
    pthread_cond_signal(&side.changed);
    pthread_mutex_unlock(&side.lock);
    return true;
}

void side_take(const Exhibit *exhibit)
{
    if (!side.away || (exhibit && exhibit != side.away)) return;
    pthread_mutex_lock(&side.lock);
    while (side.work) pthread_cond_wait(&side.changed, &side.lock);
    pthread_mutex_unlock(&side.lock);
    back();
}

void side_close(void)
{
    if (!side.open) return;
    side_take(NULL);
    pthread_mutex_lock(&side.lock);
    side.quit = true;
    pthread_cond_signal(&side.changed);
    pthread_mutex_unlock(&side.lock);
    pthread_join(side.thread, NULL);
    side.open = false;
}

#endif
