/* The run session as a GSource (kit_glib.h). */
#include "kit_glib.h"
#include "kit_harness.h"

/* The terminal and the web host's listener, pending connections and browsers. */
enum { ARGAND_KIT_GLIB_FDS = 96 };

typedef struct ArgandKitSource {
    GSource source;
    ArgandKitRun *run;
    struct pollfd fds[ARGAND_KIT_GLIB_FDS];
    gpointer tags[ARGAND_KIT_GLIB_FDS];
    size_t count;
} ArgandKitSource;

static GIOCondition condition(short events)
{
    return (GIOCondition)((events & POLLIN ? G_IO_IN : 0) | (events & POLLOUT ? G_IO_OUT : 0) | G_IO_HUP | G_IO_ERR);
}

/* The terminal comes and goes (it is lent to a child) and the web host's
 * sockets change with its clients, so the descriptors are compared with
 * the run's before every wait. */
static void sync_fds(ArgandKitSource *s)
{
    struct pollfd fds[ARGAND_KIT_GLIB_FDS];
    size_t n = argand_kit_run_poll_fds(s->run, fds, ARGAND_KIT_GLIB_FDS);
    if (n > ARGAND_KIT_GLIB_FDS) n = ARGAND_KIT_GLIB_FDS;
    bool same = n == s->count;
    for (size_t i = 0; same && i < n; ++i) same = fds[i].fd == s->fds[i].fd;
    if (same) {
        for (size_t i = 0; i < n; ++i)
            if (fds[i].events != s->fds[i].events) {
                g_source_modify_unix_fd(&s->source, s->tags[i], condition(fds[i].events));
                s->fds[i].events = fds[i].events;
            }
        return;
    }
    for (size_t i = 0; i < s->count; ++i) g_source_remove_unix_fd(&s->source, s->tags[i]);
    for (size_t i = 0; i < n; ++i) {
        s->fds[i] = fds[i];
        s->tags[i] = g_source_add_unix_fd(&s->source, fds[i].fd, condition(fds[i].events));
    }
    s->count = n;
}

static bool due(const ArgandKitSource *s, gint *timeout)
{
    ArgandTimeUs deadline = 0;
    (void)argand_kit_run_next_deadline(s->run, &deadline);
    const ArgandTimeUs now = argand_kit_run_clock(s->run);
    if (deadline <= now) { if (timeout) *timeout = 0; return true; }
    if (timeout) *timeout = (gint)((deadline - now + 999) / 1000);
    return false;
}

static gboolean prepare(GSource *source, gint *timeout)
{
    ArgandKitSource *s = (ArgandKitSource *)source;
    sync_fds(s);
    return due(s, timeout);
}

static gboolean check(GSource *source)
{
    ArgandKitSource *s = (ArgandKitSource *)source;
    if (due(s, NULL)) return TRUE;
    for (size_t i = 0; i < s->count; ++i)
        if (g_source_query_unix_fd(source, s->tags[i])) return TRUE;
    return FALSE;
}

static gboolean dispatch(GSource *source, GSourceFunc callback, gpointer data)
{
    ArgandKitSource *s = (ArgandKitSource *)source;
    const ArgandResult status = argand_kit_run_step(s->run, argand_kit_run_clock(s->run));
    if (status == ARGAND_RESULT_WRONG_PHASE) return G_SOURCE_CONTINUE;  /* re-entered from a hook */
    if (argand_kit_run_done(s->run) || status != ARGAND_RESULT_OK) {
        if (callback) callback(data);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void finalize(GSource *source)
{
    ArgandKitSource *s = (ArgandKitSource *)source;
    argand_kit_run_set_glib(s->run, false);
}

static GSourceFuncs funcs = {prepare, check, dispatch, finalize, NULL, NULL};

GSource *argand_kit_run_glib_source(ArgandKitRun *run)
{
    GSource *source = g_source_new(&funcs, sizeof(ArgandKitSource));
    ArgandKitSource *s = (ArgandKitSource *)source;
    s->run = run;
    s->count = 0;
    g_source_set_name(source, "argand kit run");
    /* Below GTK's input (G_PRIORITY_DEFAULT) and redraw (G_PRIORITY_HIGH_IDLE
     * + 20): a step that takes longer than a frame must not keep the window
     * from painting, or from ticking the frame clock that paces the steps. */
    g_source_set_priority(source, G_PRIORITY_HIGH_IDLE + 30);
    argand_kit_run_set_glib(run, true);
    return source;
}

static gboolean stop(gpointer loop)
{
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

/* argand_kit_run's loop when a window is attached at open. */
int argand_kit_glib_loop(ArgandKitRun *run)
{
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    GSource *source = argand_kit_run_glib_source(run);
    g_source_set_callback(source, stop, loop, NULL);
    g_source_attach(source, NULL);
    g_main_loop_run(loop);
    g_source_destroy(source);
    g_source_unref(source);
    g_main_loop_unref(loop);
    return argand_kit_run_failed(run) ? 1 : 0;
}
