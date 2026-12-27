/* The GTK host's probe: one tree in a window, driven over a command pipe by
 * tests/consumer/gtk_host.py.
 *
 *   gtk_host COMMANDS REPORTS [options]
 *
 * COMMANDS and REPORTS are descriptors the driver passes (the terminal, when
 * there is one, is standard input and output). The program runs the
 * application's own loop: it waits on the host's descriptors, the command
 * pipe and the host's deadline, then steps. Every tree event, every step
 * that did something and every answer is one line on REPORTS.
 *
 *   --mirror          the window mirrors a POSIX host on the terminal (standard input and output)
 *   --glib            run a GMainLoop with the step at a low priority instead of the poll loop
 *   --glib-default    the same with the step at G_PRIORITY_DEFAULT (shows why the priority matters)
 *   --size CxR        initial window size in cells
 *   --scene sky       the animated sky of examples/camera-sky instead of the test scene
 *   --slow US         each tree update takes US microseconds
 *   --close-window    the close request closes the window (ARGAND_GTK_CLOSE_WINDOW)
 *   --report-focus    the terminal host asks for focus reports
 *   --view-only, --key-release, --wheel-scale X, --scale X, --cell WxH, --queue N, --frame-interval US
 *
 * Commands: ping, stats, dump PATH, close, destroy, quit, hold-close CLOSE|DESTROY, slow US, press-stat. */
#define _XOPEN_SOURCE 700

#include <argand/backdrop.h>
#include <argand/clipboard.h>
#include <argand/gtk_host.h>
#include <argand/layout.h>
#include <argand/paint.h>
#include <argand/posix_host.h>
#include <argand/sky.h>

#include <glib.h>
#include <gtk/gtk.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* The ring that holds queued input doubles when it is full: the probe can fail that allocation, and only that one,
 * when it is built beside the host's sources (the internal header is not installed). */
#if defined(__has_include)
#if __has_include("gtk_host_internal.h")
#include "gtk_host_internal.h"
#define HAVE_HOST_INTERNALS 1
#endif
#endif

/* GCC says it sanitizes by __SANITIZE_ADDRESS__ and __SANITIZE_UNDEFINED__; Clang (before 18) only by __has_feature. */
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(undefined_behavior_sanitizer)
#define SANITIZED_BY_CLANG 1
#endif
#endif
#ifndef SANITIZED_BY_CLANG
#define SANITIZED_BY_CLANG 0
#endif

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "gtk host probe line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct App {
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandGtkHost *gtk;
    ArgandPosixHost *terminal;
    FILE *reports;
    unsigned slow_us, updates;
    bool sky;
    enum { HOLD_NONE, HOLD_CLOSE, HOLD_DESTROY } hold;
    unsigned after_inputs;
    ArgandSky *backdrop_sky;
    ArgandBackdropLayer layers[4];
    size_t layer_count;
    bool destroyed;
    ArgandGlyphStyle sampling;
    uint32_t stars;
    const char *field;
    bool flow;
    bool frozen;                    /* the slow scene stopped changing: it keeps the picture of its last update */
    bool idle;                      /* the scene schedules one update, far off, and never repaints */
    bool destroy_on_host_cancel;    /* the application destroys the host while close runs its handlers */
    const char *kill_title;         /* the window with this title is destroyed by the application, not the host */
    bool kill_on_resize;            /* ... from inside a step: when the tree is handed its size */
    char selected[64];              /* what a copy key copies; empty for nothing */
    bool kill_on_cancel;            /* ... from inside close: when the tree is handed the host cancel */
} App;

static ArgandTimeUs clock_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000u + (ArgandTimeUs)t.tv_nsec / 1000u;
}

static ArgandTimeUs cpu_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (ArgandTimeUs)t.tv_sec * 1000000u + (ArgandTimeUs)t.tv_nsec / 1000u;
}

/* Something other than the host takes a toplevel down, as GTK itself or the application's own code can. */
static void kill_titled(const char *title)
{
    GListModel *list = gtk_window_get_toplevels();
    for (guint i = g_list_model_get_n_items(list); i-- > 0;) {
        GtkWindow *window = g_list_model_get_item(list, i);
        const char *name = gtk_window_get_title(window);
        if (!title || (name && !strcmp(name, title))) gtk_window_destroy(window);
        g_object_unref(window);
    }
}

/* The allocator the probe gives the host: plain memory, except that a command can make the next few allocations
 * of one exact size fail (the growth of the input ring from 64 slots to 128). */
typedef struct ProbeAllocator {
    size_t fail_bytes;
    unsigned fail_count;
    long live;                  /* blocks the host holds: what a pending read or a texture keeps shows here */
    FILE *reports;
} ProbeAllocator;

static void *probe_allocate(void *context, size_t bytes, size_t alignment)
{
    ProbeAllocator *p = context;
    (void)alignment;
    if (p->fail_count && bytes == p->fail_bytes) {
        --p->fail_count;
        fprintf(p->reports, "F allocation of %zu bytes refused\n", bytes);
        fflush(p->reports);
        return NULL;
    }
    void *memory = malloc(bytes);
    if (memory) ++p->live;
    return memory;
}

static void probe_release(void *context, void *address, size_t bytes, size_t alignment)
{
    ProbeAllocator *p = context;
    (void)bytes; (void)alignment;
    if (address) --p->live;
    free(address);
}

static ProbeAllocator probe_memory;

static void say(App *app, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vfprintf(app->reports, format, arguments);
    va_end(arguments);
    fputc('\n', app->reports);
    fflush(app->reports);
}

/* ---- the test scene -------------------------------------------------- */

static ArgandRgba rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { return (ArgandRgba){r, g, b, a}; }

static ArgandResult measure(const void *value, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)value; (void)context;
    *out = (ArgandCellSize){limits.columns.min, limits.rows.min};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *value, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)value; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult update(void *value, ArgandUpdateInfo info, ArgandUpdateReply *reply)
{
    App *app = value;
    if (app->slow_us || app->flow) {
        ++app->updates;
        const ArgandTimeUs end = clock_us() + app->slow_us;
        while (clock_us() < end) {}
        reply->invalidate = ARGAND_INVALIDATE_PAINT;
        reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + 1000};
    }
    if (app->idle) {
        /* A caret that blinks every 2 s and nothing else: the window has no frame to show in between. */
        ++app->updates;
        reply->next = (ArgandDeadline){.scheduled = true, .at = info.now + 2000000};
    }
    return ARGAND_RESULT_OK;
}

#define BYTES(s) (ArgandByteView){s, sizeof(s) - 1}

/* The cell background at x, y, as the test driver computes it. */
static ArgandRgba base(uint32_t x, uint32_t y)
{
    return rgba((uint8_t)(30 + x * 7 % 64), (uint8_t)(30 + y * 13 % 64), (uint8_t)(90 + (x + y) % 32), 255);
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    const App *app = value;
    for (uint32_t y = 0; y < assigned.rows; ++y)
        for (uint32_t x = 0; x < assigned.columns; ++x) {
            if (y == 7 && x < 3) continue;     /* left empty: the matte shows through */
            ArgandRgba color = base(x, y);
            /* The flow scene changes every cell at every update, as cheaply as a scene can. */
            if (app->flow) color = rgba((uint8_t)(x * 5 + app->updates * 3), (uint8_t)(y * 9 + app->updates * 5), (uint8_t)(x + y + app->updates * 7), 255);
            /* A slow tree changes its picture with every update, so every update has to be shown. */
            if ((app->slow_us || app->frozen) && y == assigned.rows - 1) color.red = (uint8_t)(color.red + app->updates % 64);
            const ArgandResult r = argand_paint_fill(context, (ArgandCellRect){{(int32_t)x, (int32_t)y}, {1, 1}}, color);
            if (r != ARGAND_RESULT_OK) return r;
        }
    const ArgandCellStyle text = {.foreground = rgba(250, 250, 230, 255), .background = rgba(0, 0, 0, 0)};
    static const char hello[] = "GTK host";
    for (int i = 0; i < 8 && (uint32_t)i < assigned.columns; ++i)
        if (argand_paint_glyph(context, (ArgandCellPoint){i, 0}, (ArgandByteView){hello + i, 1}, 1, text) != ARGAND_RESULT_OK) return ARGAND_RESULT_OK;
    if (assigned.rows < 8 || assigned.columns < 8) return ARGAND_RESULT_OK;
    /* Letters: plain and bold, plain and slanted, a space underlined and one struck, and a wide glyph with both lines. */
    static const struct { const char *text; uint8_t columns; uint32_t letters; } looks[] = {
        {"H", 1, 0}, {"H", 1, ARGAND_LETTERS_BOLD}, {"l", 1, 0}, {"l", 1, ARGAND_LETTERS_ITALIC}, {" ", 1, ARGAND_LETTERS_UNDERLINE},
        {" ", 1, ARGAND_LETTERS_STRIKE}, {"\xe6\xbc\xa2", 2, ARGAND_LETTERS_UNDERLINE | ARGAND_LETTERS_STRIKE}};
    int32_t at = 0;
    for (size_t i = 0; i < sizeof looks / sizeof *looks; at += looks[i++].columns) {
        (void)argand_paint_letters(context, looks[i].letters);
        (void)argand_paint_glyph(context, (ArgandCellPoint){at, 1}, (ArgandByteView){looks[i].text, strlen(looks[i].text)}, looks[i].columns, text);
    }
    (void)argand_paint_letters(context, 0);
    /* A wide glyph over its own background. */
    (void)argand_paint_glyph(context, (ArgandCellPoint){0, 2}, BYTES("\xe6\xbc\xa2"), 2,
                             (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(10, 60, 10, 255)});
    /* Half and full blocks. */
    (void)argand_paint_glyph(context, (ArgandCellPoint){0, 3}, BYTES("\xe2\x96\x80"), 1, (ArgandCellStyle){rgba(255, 0, 0, 255), rgba(0, 0, 255, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){1, 3}, BYTES("\xe2\x96\x84"), 1, (ArgandCellStyle){rgba(255, 0, 0, 255), rgba(0, 0, 255, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){2, 3}, BYTES("\xe2\x96\x88"), 1, (ArgandCellStyle){rgba(0, 255, 0, 255), rgba(0, 0, 0, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){3, 3}, BYTES("\xe2\x96\x8c"), 1, (ArgandCellStyle){rgba(255, 255, 0, 255), rgba(0, 0, 80, 255)});
    /* Braille: full, one dot, left column. */
    (void)argand_paint_glyph(context, (ArgandCellPoint){0, 4}, BYTES("\xe2\xa3\xbf"), 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){1, 4}, BYTES("\xe2\xa0\x81"), 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){2, 4}, BYTES("\xe2\xa1\x87"), 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    /* Translucent background and foreground over the matte. */
    (void)argand_paint_glyph(context, (ArgandCellPoint){0, 5}, BYTES("T"), 1, (ArgandCellStyle){rgba(255, 255, 255, 128), rgba(200, 40, 40, 128)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){1, 5}, BYTES("\xe2\x96\x88"), 1, (ArgandCellStyle){rgba(40, 200, 40, 64), rgba(20, 20, 200, 255)});
    /* Cells nothing was painted under: a translucent background lands on the matte. */
    (void)argand_paint_fill(context, (ArgandCellRect){{0, 7}, {1, 1}}, rgba(200, 40, 40, 128));
    (void)argand_paint_glyph(context, (ArgandCellPoint){2, 7}, BYTES("T"), 1, (ArgandCellStyle){rgba(255, 255, 255, 128), rgba(40, 40, 200, 128)});
    /* Box drawing. */
    (void)argand_paint_glyph(context, (ArgandCellPoint){0, 6}, BYTES("\xe2\x94\x8c"), 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){1, 6}, BYTES("\xe2\x94\x80"), 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    (void)argand_paint_glyph(context, (ArgandCellPoint){2, 6}, BYTES("\xe2\x94\x90"), 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    /* Rounded corners, and the three diagonals in the row of the braille. */
    static const char *const curves[7] = {"\xe2\x95\xad", "\xe2\x95\xae", "\xe2\x95\xb0", "\xe2\x95\xaf", "\xe2\x95\xb1", "\xe2\x95\xb2", "\xe2\x95\xb3"};
    for (int i = 0; i < 7; ++i)
        (void)argand_paint_glyph(context, i < 4 ? (ArgandCellPoint){3 + i, 6} : (ArgandCellPoint){i - 1, 4}, (ArgandByteView){curves[i], 3}, 1,
                                 (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    /* A sextant, an octant, a wedge, and the wedge with a triangle out of its left side. */
    static const char *const shapes[4] = {"\xf0\x9f\xac\x80", "\xf0\x9c\xb4\x80", "\xf0\x9f\xad\x8a", "\xf0\x9f\xad\xa8"};
    for (int i = 0; i < 4; ++i)
        (void)argand_paint_glyph(context, (ArgandCellPoint){3 + i, 7}, (ArgandByteView){shapes[i], 4}, 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    /* The four corner triangles, U+25E2 to U+25E5. */
    static const char *const corners[4] = {"\xe2\x97\xa2", "\xe2\x97\xa3", "\xe2\x97\xa4", "\xe2\x97\xa5"};
    for (int i = 0; i < 4; ++i)
        (void)argand_paint_glyph(context, (ArgandCellPoint){4 + i, 3}, (ArgandByteView){corners[i], 3}, 1, (ArgandCellStyle){rgba(255, 255, 255, 255), rgba(0, 0, 0, 255)});
    return ARGAND_RESULT_OK;
}

static ArgandResult event(void *value, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    App *app = value;
    switch (input->kind) {
    case ARGAND_EVENT_COPY:
        reply->consume = app->selected[0] != 0;
        if (reply->consume) return argand_event_copy(context, (ArgandByteView){app->selected, strlen(app->selected)});
        break;
    case ARGAND_EVENT_KEY:
        say(app, "E key %u mods %u state %d", input->data.key.key, input->data.key.modifiers, (int)input->data.key.state);
        if (argand_tree_key_releases(app->tree)) {
            char held[256] = "";
            const ArgandKeysView keys = argand_event_keys_down(context);
            for (size_t i = 0, at = 0; i < keys.count && at < sizeof held; ++i)
                at += (size_t)snprintf(held + at, sizeof held - at, " %u at %u", keys.keys[i].key, keys.keys[i].place);
            say(app, "H%s", held);
        }
        break;
    case ARGAND_EVENT_TEXT:
        say(app, "E text %.*s", (int)input->data.text.count, input->data.text.data);
        break;
    case ARGAND_EVENT_PASTE:
        say(app, "E paste %zu %.*s", input->data.text.count, (int)(input->data.text.count < 40 ? input->data.text.count : 40), input->data.text.data);
        break;
    case ARGAND_EVENT_POINTER_DOWN:
        say(app, "E down id %" PRIu64 " x %d y %d button %u pressed %u", input->data.pointer.id, input->data.pointer.position.x,
            input->data.pointer.position.y, input->data.pointer.button, input->data.pointer.pressed);
        reply->capture = ARGAND_CAPTURE_TAKE;
        break;
    case ARGAND_EVENT_POINTER_MOVE:
        say(app, "E move id %" PRIu64 " x %d y %d pressed %u", input->data.pointer.id, input->data.pointer.position.x,
            input->data.pointer.position.y, input->data.pointer.pressed);
        break;
    case ARGAND_EVENT_POINTER_UP:
        say(app, "E up id %" PRIu64 " x %d y %d button %u pressed %u", input->data.pointer.id, input->data.pointer.position.x,
            input->data.pointer.position.y, input->data.pointer.button, input->data.pointer.pressed);
        break;
    case ARGAND_EVENT_WHEEL:
        say(app, "E wheel x %d y %d dx %d dy %d", input->data.wheel.position.x, input->data.wheel.position.y,
            input->data.wheel.dx, input->data.wheel.dy);
        break;
    case ARGAND_EVENT_POINTER_CANCEL:
        say(app, "E cancel id %" PRIu64 " reason %d", input->data.pointer_cancel.id, (int)input->data.pointer_cancel.reason);
        break;
    case ARGAND_EVENT_HOST_CANCEL:
        say(app, "E hostcancel reason %d", (int)input->data.reason);
        break;
    case ARGAND_EVENT_FOCUS_LOSS:
        say(app, "E focusloss");
        if (app->kill_on_cancel) {
            app->kill_on_cancel = false;
            kill_titled(app->kill_title);
        }
        if (app->destroy_on_host_cancel) {
            app->destroy_on_host_cancel = false;
            app->destroyed = true;
            argand_gtk_host_destroy(app->gtk);
        }
        break;
    case ARGAND_EVENT_RESIZE:
        say(app, "E resize %u %u", input->data.resize.columns, input->data.resize.rows);
        reply->focus = true;
        if (app->kill_on_resize) {
            app->kill_on_resize = false;
            kill_titled(app->kill_title);
        }
        break;
    default:
        break;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult reserved_key(void *value, const ArgandEvent *key, ArgandByteView text)
{
    App *app = value;
    (void)text;
    say(app, "E reserved %u mods %u", key->data.key.key, key->data.key.modifiers);
    return ARGAND_RESULT_OK;
}

/* Called after each delivered window event: the application closes (or
 * destroys) the host from inside a handler for the window's own input. */
static ArgandResult after_input(void *value, const ArgandDispatchResult *dispatch)
{
    App *app = value;
    (void)dispatch;
    ++app->after_inputs;
    if (app->hold == HOLD_CLOSE) {
        app->hold = HOLD_NONE;
        say(app, "A close-from-handler %d", (int)argand_gtk_host_close(app->gtk));
    } else if (app->hold == HOLD_DESTROY) {
        app->hold = HOLD_NONE;
        app->destroyed = true;
        argand_gtk_host_destroy(app->gtk);
        say(app, "A destroy-from-handler");
    }
    return ARGAND_RESULT_OK;
}

static void mount_scene(App *app)
{
    CHECK(argand_tree_create(NULL, &app->tree) == ARGAND_RESULT_OK);
    const ArgandMountOptions mount = {.enabled = true, .focusable = true, .hit_testable = true};
    if (!app->sky) {
        const ArgandComponentOps ops = {.measure = measure, .layout = layout, .update = update, .paint = paint, .event = event};
        CHECK(argand_tree_mount(app->tree, (ArgandNodeId){0}, &ops, app, mount, &app->node) == ARGAND_RESULT_OK);
        return;
    }
    /* The sky of examples/camera-sky: a haze field and the study starfield,
     * repainted at every step so the window has to keep up. */
    ArgandSkyOptions options = {.set = ARGAND_SKY_SET_BACKGROUND | ARGAND_SKY_SET_SAMPLING | ARGAND_SKY_SET_SEED, .background = rgba(17, 16, 24, 255),
                                .sampling = app->sampling, .seed = 2030};
    if (app->stars) {
        options.stars = ARGAND_SKY_STUDY_STARS;
        options.set |= ARGAND_SKY_SET_STAR_COUNT | ARGAND_SKY_SET_STAR_FAR;
        options.star_count = app->stars;
        options.star_far = 150;
    }
    CHECK(argand_sky_create(NULL, app->field, &options, &app->backdrop_sky) == ARGAND_RESULT_OK);
    CHECK(argand_sky_layers(app->backdrop_sky, app->layers, &app->layer_count) == ARGAND_RESULT_OK);
    ArgandBackdropOptions backdrop = {.layers = app->layers, .count = app->layer_count, .repaint_us = 1000};
    backdrop.view.background = rgba(17, 16, 24, 255);
    backdrop.view.fov_degrees = 70;
    backdrop.view.near_depth = 0.2;
    backdrop.view.far_depth = 400;
    CHECK(argand_backdrop_mount(app->tree, (ArgandNodeId){0}, (ArgandMountOptions){true, false, false}, &backdrop, &app->node) == ARGAND_RESULT_OK);
}

/* ---- a clipboard that never ends ---------------------------------------- */

/* Text with no end: a source that writes as long as it is read. A host that reads the clipboard whole never finishes
 * with it; one that applies the paste limit while it reads stops at the limit and discards the paste. */
typedef struct EndlessProvider { GdkContentProvider parent; } EndlessProvider;
typedef struct EndlessProviderClass { GdkContentProviderClass parent_class; } EndlessProviderClass;
G_DEFINE_TYPE(EndlessProvider, endless_provider, GDK_TYPE_CONTENT_PROVIDER)

static char endless_text[65536];
static const char *endless_mime = "text/plain;charset=utf-8";   /* what the next endless source offers its text as */

static GdkContentFormats *endless_formats(GdkContentProvider *provider)
{
    (void)provider;
    return gdk_content_formats_new(&endless_mime, 1);
}

static void endless_wrote(GObject *source, GAsyncResult *result, gpointer data)
{
    GTask *task = data;
    GError *error = NULL;
    if (g_output_stream_write_finish(G_OUTPUT_STREAM(source), result, &error) < 0) {
        g_task_return_error(task, error);
        g_object_unref(task);
        return;
    }
    g_output_stream_write_async(G_OUTPUT_STREAM(source), endless_text, sizeof endless_text, G_PRIORITY_DEFAULT,
                                g_task_get_cancellable(task), endless_wrote, task);
}

static void endless_write(GdkContentProvider *provider, const char *mime_type, GOutputStream *stream, int io_priority,
                          GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
    (void)mime_type;
    GTask *task = g_task_new(provider, cancellable, callback, user_data);
    g_task_set_task_data(task, g_object_ref(stream), g_object_unref);
    g_output_stream_write_async(stream, endless_text, sizeof endless_text, io_priority, cancellable, endless_wrote, task);
}

static gboolean endless_write_finish(GdkContentProvider *provider, GAsyncResult *result, GError **error)
{
    (void)provider;
    return g_task_propagate_boolean(G_TASK(result), error);
}

static void endless_provider_class_init(EndlessProviderClass *class)
{
    GdkContentProviderClass *provider = GDK_CONTENT_PROVIDER_CLASS(class);
    provider->ref_formats = endless_formats;
    provider->write_mime_type_async = endless_write;
    provider->write_mime_type_finish = endless_write_finish;
    memset(endless_text, 'x', sizeof endless_text);
}

static void endless_provider_init(EndlessProvider *provider) { (void)provider; }

/* ---- a clipboard that never answers --------------------------------------- */

/* Text whose owner accepts the request and then writes nothing: the read of it brings no byte and never ends. A
 * host that waits for it waits for good. The probe ends the request itself ("clipunstall"), so nothing of it is
 * left at exit. */
typedef struct StalledProvider { GdkContentProvider parent; } StalledProvider;
typedef struct StalledProviderClass { GdkContentProviderClass parent_class; } StalledProviderClass;
G_DEFINE_TYPE(StalledProvider, stalled_provider, GDK_TYPE_CONTENT_PROVIDER)

static GTask *stalled_task;

static GdkContentFormats *stalled_formats(GdkContentProvider *provider)
{
    (void)provider;
    return gdk_content_formats_new((const char *[]){"text/plain;charset=utf-8"}, 1);
}

static void stalled_write(GdkContentProvider *provider, const char *mime_type, GOutputStream *stream, int io_priority,
                          GCancellable *cancellable, GAsyncReadyCallback callback, gpointer user_data)
{
    (void)mime_type;
    (void)io_priority;
    GTask *task = g_task_new(provider, cancellable, callback, user_data);
    g_task_set_task_data(task, g_object_ref(stream), g_object_unref);
    if (stalled_task) {             /* one at a time: a second request is refused at once */
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_BUSY, "a request is already waiting");
        g_object_unref(task);
        return;
    }
    stalled_task = task;
}

static gboolean stalled_write_finish(GdkContentProvider *provider, GAsyncResult *result, GError **error)
{
    (void)provider;
    return g_task_propagate_boolean(G_TASK(result), error);
}

static void stalled_provider_class_init(StalledProviderClass *class)
{
    GdkContentProviderClass *provider = GDK_CONTENT_PROVIDER_CLASS(class);
    provider->ref_formats = stalled_formats;
    provider->write_mime_type_async = stalled_write;
    provider->write_mime_type_finish = stalled_write_finish;
}

static void stalled_provider_init(StalledProvider *provider) { (void)provider; }

/* ---- the loop -------------------------------------------------------- */

typedef struct Loop {
    App *app;
    FILE *commands;
    int command_fd;
    bool done, closed;
    ArgandDispatchPolicy policy;
    GMainLoop *main_loop;
    guint timer;
    int priority;
    ArgandGtkStep last;
    uint64_t steps;
    ArgandTimeUs paused_until;  /* the loop reads commands but does not step, so input piles up in the window system */
} Loop;

static void report_step(App *app, const ArgandGtkStep *step, ArgandResult result)
{
    if (result != ARGAND_RESULT_OK || step->input_events || step->dropped_events || step->resized || step->close_requested ||
        step->closed)
        say(app, "S result %d size %u %u input %zu dropped %zu resized %d presented %d close_requested %d closed %d", (int)result,
            step->size.columns, step->size.rows, step->input_events, step->dropped_events, step->resized, step->presented,
            step->close_requested, step->closed);
}

static bool step_once(Loop *loop)
{
    App *app = loop->app;
    if (app->destroyed || loop->closed) return false;
    if (app->terminal) {
        ArgandPosixStep posix;
        const ArgandResult r = argand_posix_host_step(app->terminal, clock_us(), &loop->policy, &posix);
        if (r != ARGAND_RESULT_OK) {
            say(app, "T posix-step-failed %d", (int)r);
            loop->done = true;
            return false;
        }
    }
    ArgandGtkStep step;
    const ArgandResult result = argand_gtk_host_step(app->gtk, clock_us(), &loop->policy, &step);
    ++loop->steps;
    if (app->destroyed) {
        say(app, "S destroyed-in-step");
        loop->closed = true;
        return false;
    }
    report_step(app, &step, result);
    if (step.closed) loop->closed = true;
    return true;
}

static gboolean count_runs(gpointer data);

/* A command is one line of at most this many bytes, and a path in a command is no longer. */
enum { COMMAND_BYTES = 600 };

static void answer(Loop *loop, const char *line)
{
    App *app = loop->app;
    if (!strncmp(line, "ping", 4)) {
        say(app, "PONG");
    } else if (!strncmp(line, "stats", 5)) {
        ArgandGtkPresentStats s;
        CHECK(argand_gtk_host_present_stats(app->gtk, &s) == ARGAND_RESULT_OK);
        say(app, "STATS presents %" PRIu64 " cells %" PRIu64 " ticks %" PRIu64 " paints %" PRIu64 " paint_us %" PRIu64
                 " first %" PRIu64 " last %" PRIu64 " last_cells %zu steps %" PRIu64 " present_us %" PRIu64 " bands %" PRIu64
                 " present_cpu %" PRIu64 " paint_cpu %" PRIu64 " updates %" PRIu64 " unread %" PRIu64 " rows_kept %" PRIu64,
            s.presents, s.cells_changed, s.frame_ticks, s.paints, s.paint_us, s.first_paint_us, s.last_paint_us,
            s.last_cells_changed, loop->steps, s.present_us, s.bands_drawn, s.present_cpu_us, s.paint_cpu_us, (uint64_t)app->updates,
            s.frames_unread, s.rows_kept);
    } else if (!strncmp(line, "dump ", 5)) {
        char path[COMMAND_BYTES];
        snprintf(path, sizeof path, "%s", line + 5);
        path[strcspn(path, "\n")] = 0;
        const ArgandFrame *frame = argand_tree_frame(app->tree);
        FILE *file = fopen(path, "w");
        CHECK(frame && file);
        const ArgandCellSize size = argand_frame_size(frame);
        for (uint32_t y = 0; y < size.rows; ++y)
            for (uint32_t x = 0; x < size.columns; ++x) {
                ArgandCellView v;
                CHECK(argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &v) == ARGAND_RESULT_OK);
                fprintf(file, "%u %u %u %u %u %u %u %u %u %u %u %d\n", x, y, v.style.background.red, v.style.background.green,
                        v.style.background.blue, v.style.background.alpha, v.style.foreground.red, v.style.foreground.green,
                        v.style.foreground.blue, v.style.foreground.alpha, (unsigned)v.glyph_columns,
                        v.glyph.count ? (int)(unsigned char)v.glyph.data[0] : 0);
            }
        fclose(file);
        say(app, "DUMPED %u %u", size.columns, size.rows);
    } else if (!strncmp(line, "close", 5)) {
        say(app, "CLOSED %d", (int)argand_gtk_host_close(app->gtk));
        loop->closed = true;
    } else if (!strncmp(line, "destroy", 7)) {
        argand_gtk_host_destroy(app->gtk);
        app->destroyed = true;
        say(app, "DESTROYED");
        loop->closed = true;
    } else if (!strncmp(line, "hold-close ", 11)) {
        app->hold = !strncmp(line + 11, "DESTROY", 7) ? HOLD_DESTROY : HOLD_CLOSE;
        say(app, "HOLD");
    } else if (!strncmp(line, "slow ", 5)) {
        app->slow_us = (unsigned)atoi(line + 5);
        say(app, "SLOW %u", app->slow_us);
    } else if (!strncmp(line, "build", 5)) {
        /* Whether the code measured is optimised: a frame budget is a statement about a release build. */
#if defined(__OPTIMIZE__) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_UNDEFINED__) && !SANITIZED_BY_CLANG
        say(app, "BUILD optimized");
#else
        say(app, "BUILD unoptimized");
#endif
    } else if (!strncmp(line, "freeze", 6)) {
        app->frozen = app->slow_us != 0;
        app->slow_us = 0;
        say(app, "FROZEN");
    } else if (!strncmp(line, "bench ", 6)) {
        /* The tree alone: ticks and publishes with no window, to tell what a frame costs. */
        const int n = atoi(line + 6);
        const ArgandTimeUs begin = clock_us(), cpu_begin = cpu_us();
        ArgandTimeUs t = begin;
        for (int i = 0; i < n; ++i) {
            t += 33333;
            CHECK(argand_tree_tick(app->tree, t, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
            CHECK(argand_tree_publish(app->tree, argand_frame_size(argand_tree_frame(app->tree))) == ARGAND_RESULT_OK);
        }
        say(app, "BENCH %d %" PRIu64 " %" PRIu64, n, (clock_us() - begin) / (ArgandTimeUs)(n ? n : 1),
            (cpu_us() - cpu_begin) / (ArgandTimeUs)(n ? n : 1));
    } else if (!strncmp(line, "kill-window", 11)) {
        /* Something other than the host takes the toplevel down, as GTK itself or the application's own code can. */
        kill_titled(NULL);
        say(app, "KILLED");
    } else if (!strncmp(line, "fail-queue-growth ", 18)) {
#ifdef HAVE_HOST_INTERNALS
        probe_memory.fail_bytes = 128 * sizeof(GtkQueued);
        probe_memory.fail_count = (unsigned)atoi(line + 18);
        say(app, "F armed %u", probe_memory.fail_count);
#else
        say(app, "F unavailable");
#endif
    } else if (!strncmp(line, "queue-text", 10)) {
        /* Text the input method committed, queued and not yet delivered: the queue holds a payload of the host's
         * allocator until a step delivers it or the host closes and drops it. */
#ifdef HAVE_HOST_INTERNALS
        const long before = probe_memory.live;
        g_signal_emit_by_name(app->gtk->im, "commit", "text that stays queued");
        say(app, "QUEUED %ld", probe_memory.live - before);
        if (strstr(line, "destroy")) {      /* in the same turn: no step delivers it first */
            argand_gtk_host_destroy(app->gtk);
            app->destroyed = true;
            say(app, "DESTROYED");
            loop->closed = true;
        }
#else
        say(app, "QUEUED unavailable");
#endif
    } else if (!strncmp(line, "pause ", 6)) {
        loop->paused_until = clock_us() + (ArgandTimeUs)atoi(line + 6) * 1000u;
        say(app, "PAUSED");
    } else if (!strncmp(line, "clip ", 5) || !strncmp(line, "primary ", 8) || !strncmp(line, "clipbig ", 8)) {
        /* Put text on the clipboard (or the primary selection) for the window to paste: "clipbig N" is N bytes. */
        const bool primary = !strncmp(line, "primary ", 8), big = !strncmp(line, "clipbig ", 8);
        GdkDisplay *display = gdk_display_get_default();
        GdkClipboard *clipboard = primary ? gdk_display_get_primary_clipboard(display) : gdk_display_get_clipboard(display);
        if (big) {
            const size_t n = (size_t)atol(line + 8);
            char *text = g_malloc(n + 1);
            memset(text, 'x', n);
            text[n] = 0;
            gdk_clipboard_set_text(clipboard, text);
            g_free(text);
        } else {
            gdk_clipboard_set_text(clipboard, line + (primary ? 8 : 5));
        }
        say(app, "CLIP");
    } else if (!strncmp(line, "clipbytes ", 10) || !strncmp(line, "clipplain ", 10)) {
        /* "clipbytes c|p HEX": the clipboard (or the primary selection) offers exactly these bytes as UTF-8 text, NULs and
         * all. "clipplain c|p HEX": the same bytes, offered only as plain text that names no encoding. */
        const bool primary = line[10] == 'p', plain = line[4] == 'p';
        GByteArray *bytes = g_byte_array_new();
        for (const char *h = line + 12; h[0] && h[1]; h += 2) {
            const guint8 value = (guint8)((g_ascii_xdigit_value(h[0]) << 4) | g_ascii_xdigit_value(h[1]));
            g_byte_array_append(bytes, &value, 1);
        }
        GdkDisplay *display = gdk_display_get_default();
        GdkClipboard *clipboard = primary ? gdk_display_get_primary_clipboard(display) : gdk_display_get_clipboard(display);
        GBytes *shared = g_byte_array_free_to_bytes(bytes);
        GdkContentProvider *provider = gdk_content_provider_new_for_bytes(plain ? "text/plain" : "text/plain;charset=utf-8", shared);
        g_bytes_unref(shared);
        CHECK(gdk_clipboard_set_content(clipboard, provider));
        g_object_unref(provider);
        say(app, "CLIP");
    } else if (!strncmp(line, "clipendless ", 12)) {
        /* "clipendless c|p [plain]": text with no end, as UTF-8 or as plain text that names no encoding. */
        const bool primary = line[12] == 'p';
        endless_mime = strstr(line, " plain") ? "text/plain" : "text/plain;charset=utf-8";
        GdkDisplay *display = gdk_display_get_default();
        GdkClipboard *clipboard = primary ? gdk_display_get_primary_clipboard(display) : gdk_display_get_clipboard(display);
        GdkContentProvider *provider = g_object_new(endless_provider_get_type(), NULL);
        CHECK(gdk_clipboard_set_content(clipboard, provider));
        g_object_unref(provider);
        say(app, "CLIP");
    } else if (!strncmp(line, "clipstall", 9)) {
        /* Text whose owner takes the request and never writes a byte. */
        GdkClipboard *clipboard = gdk_display_get_clipboard(gdk_display_get_default());
        GdkContentProvider *provider = g_object_new(stalled_provider_get_type(), NULL);
        CHECK(gdk_clipboard_set_content(clipboard, provider));
        g_object_unref(provider);
        say(app, "CLIP");
    } else if (!strncmp(line, "clipunstall", 11)) {
        /* End the request that was left waiting, so the probe holds nothing of it; WAITING says whether there was one. */
        const bool waiting = stalled_task != NULL;
        if (stalled_task) {
            g_task_return_new_error(stalled_task, G_IO_ERROR, G_IO_ERROR_CANCELLED, "the owner gave up");
            g_clear_object(&stalled_task);
        }
        say(app, "WAITING %d", (int)waiting);
    } else if (!strncmp(line, "busy", 4)) {
        /* An application source that is always ready, and how often the host's steps have let it run. */
        static unsigned runs;
        static bool attached;
        if (!attached) g_idle_add_full(G_PRIORITY_HIGH, count_runs, &runs, NULL);   /* ahead of GTK's own work: it runs in every iteration */
        attached = true;
        say(app, "BUSY %u steps %" PRIu64, runs, loop->steps);
    } else if (!strncmp(line, "live", 4)) {
        say(app, "LIVE %ld", probe_memory.live);
    } else if (!strncmp(line, "paste ", 6)) {
        say(app, "PASTE %d", (int)argand_gtk_host_paste(app->gtk, line[6] == 'p' ? ARGAND_GTK_PASTE_PRIMARY : ARGAND_GTK_PASTE_CLIPBOARD));
    } else if (!strncmp(line, "copies ", 7)) {
        /* The copy keys work from here on, and this is selected. */
        loop->policy.clipboard = true;
        snprintf(app->selected, sizeof app->selected, "%s", line + 7);
        say(app, "COPIES");
    } else if (!strncmp(line, "copy ", 5)) {
        say(app, "COPY %d", (int)argand_tree_copy(app->tree, (ArgandByteView){line + 5, strlen(line + 5)}));
    } else if (!strncmp(line, "clipped", 7)) {
        /* What this program put on the desktop's clipboard. */
        GdkContentProvider *content = gdk_clipboard_get_content(gdk_display_get_clipboard(gdk_display_get_default()));
        GValue text = G_VALUE_INIT;
        g_value_init(&text, G_TYPE_STRING);
        const bool is_text = content && gdk_content_provider_get_value(content, &text, NULL);
        say(app, "CLIPPED %s", is_text ? g_value_get_string(&text) : "");
        g_value_unset(&text);
    } else if (!strncmp(line, "destroy-in-close", 16)) {
        app->destroy_on_host_cancel = true;
        say(app, "ARMED");
    } else if (!strncmp(line, "cpu", 3)) {
        say(app, "CPU %" PRIu64, cpu_us());
    } else if (!strncmp(line, "quit", 4)) {
        loop->done = true;
    }
}

static void read_commands(Loop *loop)
{
    char line[COMMAND_BYTES];
    /* The descriptor is non-blocking: one line at a time while there are any. */
    while (fgets(line, sizeof line, loop->commands)) {
        line[strcspn(line, "\n")] = 0;
        answer(loop, line);
    }
    if (feof(loop->commands)) loop->done = true;
    clearerr(loop->commands);
}

/* The application's own loop: wait on the host's descriptors, the commands
 * and the deadline; step. */
static void poll_loop(Loop *loop)
{
    App *app = loop->app;
    while (!loop->done) {
        struct pollfd fds[40];
        ArgandPollFd host_fds[32];
        nfds_t n = 0;
        fds[n++] = (struct pollfd){.fd = loop->command_fd, .events = POLLIN};
        size_t count = loop->closed ? 0 : argand_gtk_host_poll_fds(app->gtk, host_fds, 32);
        if (count > 32) count = 32;
        for (size_t i = 0; i < count; ++i)
            fds[n++] = (struct pollfd){.fd = host_fds[i].fd, .events = (short)((host_fds[i].want_read ? POLLIN : 0) | (host_fds[i].want_write ? POLLOUT : 0))};
        ArgandTimeUs deadline = 0;
        int timeout = -1;
        const ArgandTimeUs now = clock_us();
        if (!loop->closed && argand_gtk_host_deadline(app->gtk, now, &deadline)) timeout = deadline <= now ? 0 : (int)((deadline - now + 999) / 1000);
        if (app->terminal && (timeout < 0 || timeout > 50)) timeout = 50;   /* the terminal's descriptors are the POSIX host's own */
        if (loop->closed && timeout < 0) timeout = 100;
        const int ready = poll(fds, n, timeout);
        if (ready < 0 && errno != EINTR) break;
        if (ready > 0 && (fds[0].revents & (POLLIN | POLLHUP))) read_commands(loop);
        if (!loop->done && clock_us() >= loop->paused_until) (void)step_once(loop);
        /* With the host closed or destroyed nobody steps: the application's loop still runs the context, as GTK
         * finishes what the host cancelled (a read of the clipboard, the release of a texture) there. */
        if (loop->closed) for (int i = 0; i < 10; ++i) (void)g_main_context_iteration(NULL, FALSE);
    }
}

/* The same loop in GLib: the step is a source at a priority of the
 * application's choice, rearmed from the host's deadline. */
static gboolean glib_step(gpointer data);

static void glib_arm(Loop *loop)
{
    if (loop->timer || loop->closed) return;
    ArgandTimeUs deadline = 0;
    const ArgandTimeUs now = clock_us();
    guint ms = 50;
    if (argand_gtk_host_deadline(loop->app->gtk, now, &deadline)) ms = deadline <= now ? 0 : (guint)((deadline - now + 999) / 1000);
    if (ms > 50) ms = 50;
    loop->timer = g_timeout_add_full(loop->priority, ms, glib_step, loop, NULL);
}

static gboolean glib_step(gpointer data)
{
    Loop *loop = data;
    loop->timer = 0;
    read_commands(loop);
    if (loop->done) {
        g_main_loop_quit(loop->main_loop);
        return G_SOURCE_REMOVE;
    }
    (void)step_once(loop);
    glib_arm(loop);
    return G_SOURCE_REMOVE;
}

static void glib_wake(void *context)
{
    Loop *loop = context;
    if (loop->timer) {
        g_source_remove(loop->timer);
        loop->timer = 0;
    }
    if (!loop->closed) loop->timer = g_idle_add_full(loop->priority > G_PRIORITY_DEFAULT_IDLE ? loop->priority : G_PRIORITY_DEFAULT_IDLE, glib_step, loop, NULL);
}


/* ---- unit checks ----------------------------------------------------- */

typedef struct Counting { size_t live; long calls, fail_at; bool fail_all; } Counting;

static void *counting_allocate(void *context, size_t bytes, size_t alignment)
{
    Counting *c = context;
    (void)alignment;
    if (c->fail_all || (c->fail_at && ++c->calls == c->fail_at)) return NULL;
    void *p = malloc(bytes);
    if (p) ++c->live;
    return p;
}

static void counting_release(void *context, void *address, size_t bytes, size_t alignment)
{
    Counting *c = context;
    (void)bytes; (void)alignment;
    --c->live;
    free(address);
}

/* An application source that is always ready: it runs once for each iteration of the context the host's step lets run. */
static gboolean count_runs(gpointer data)
{
    ++*(unsigned *)data;
    return G_SOURCE_CONTINUE;
}

/* A leaf of one row with a letter in its first cell, for the damage in the window: three of them in a column. */
typedef struct Letter {
    char letter;
} Letter;

static ArgandResult letter_measure(const void *value, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)value; (void)context; (void)limits;
    *out = (ArgandCellSize){4, 1};
    return ARGAND_RESULT_OK;
}

static ArgandResult letter_paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    const Letter *leaf = value;
    const ArgandRgba ground = rgba(60, 40, 60, 255);     /* the same for every letter: a new letter changes one cell */
    const ArgandResult filled = argand_paint_fill(context, (ArgandCellRect){{0, 0}, assigned}, ground);
    if (filled != ARGAND_RESULT_OK) return filled;
    const ArgandCellStyle ink = {.foreground = rgba(250, 250, 250, 255), .background = ground};
    return argand_paint_glyph(context, (ArgandCellPoint){0, 0}, (ArgandByteView){&leaf->letter, 1}, 1, ink);
}

#ifdef ARGAND_GTK_HOST_INTERNAL_H
/* Fingers on a window, from what the window system says of them to what the tree is told. The host has no window here, so
 * the test needs neither a display nor a touch screen; what it leaves out is GDK's own telling of a touch. */
typedef struct Fingers {
    ArgandEvent told[32];
    size_t count;
} Fingers;

static ArgandResult finger_event(void *value, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    Fingers *fingers = value;
    (void)context;
    if (input->kind < ARGAND_EVENT_POINTER_DOWN || input->kind > ARGAND_EVENT_POINTER_CANCEL) return ARGAND_RESULT_OK;
    if (fingers->count < sizeof fingers->told / sizeof *fingers->told) fingers->told[fingers->count++] = *input;
    if (input->kind == ARGAND_EVENT_POINTER_DOWN) reply->capture = ARGAND_CAPTURE_TAKE;
    return ARGAND_RESULT_OK;
}

static ArgandResult finger_paint(const void *value, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)value; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static bool put_finger(ArgandGtkHost *host, const char *name, ArgandEventKind kind, double x, double y)
{
    static const char glass[128];     /* one address for each name, as the window system has one for each touch */
    const ArgandHostTouch touch = {&glass[(unsigned char)*name & 127], kind, host->options.fingers, *name == 'a'};
    return argand_gtk_host_touch(host, &touch, (GtkSeen){.x = x, .y = y, .pressure = 0.25, .source = GDK_SOURCE_TOUCHSCREEN});
}

static int fingers_on_a_window(void)
{
    Fingers fingers = {0};
    ArgandTree *tree = NULL;
    ArgandNodeId node;
    const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = finger_paint, .event = finger_event};
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &fingers, (ArgandMountOptions){.enabled = true, .hit_testable = true}, &node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){20, 6}) == ARGAND_RESULT_OK);
    Counting counting = {0};
    ArgandGtkHost *host = counting_allocate(&counting, sizeof *host, 16);
    char *title = counting_allocate(&counting, 1, 1), *font = counting_allocate(&counting, 1, 1);
    CHECK(host && title && font);
    *title = *font = 0;
    *host = (ArgandGtkHost){.allocator = {&counting, counting_allocate, counting_release}, .tree = tree, .open = true,
                            .title = title, .font_family = font, .context = g_main_context_new(),
                            .options = {.fingers = true, .mode = ARGAND_HOST_MODE_MIRROR, .queue_limit = 4},
                            .columns = 20, .rows = 6, .cell_w = 10, .cell_h = 20};
    argand_host_points_start(&host->points, 5);
    ArgandGtkStep step;
    ArgandTimeUs now = 0;
#define STEP() do { fingers.count = 0; CHECK(argand_gtk_host_step(host, now += 1000, NULL, &step) == ARGAND_RESULT_OK); } while (0)
    /* Two at once, each its own, with what a finger says of itself. */
    CHECK(put_finger(host, "a", ARGAND_EVENT_POINTER_DOWN, 15, 30) && put_finger(host, "b", ARGAND_EVENT_POINTER_DOWN, 105, 30));
    CHECK(put_finger(host, "b", ARGAND_EVENT_POINTER_MOVE, 110, 30) && put_finger(host, "b", ARGAND_EVENT_POINTER_MOVE, 120, 50));
    STEP();
    CHECK(fingers.count == 3 && fingers.told[0].data.pointer.id == 6 && fingers.told[1].data.pointer.id == 7 && fingers.told[2].data.pointer.id == 7);
    CHECK(fingers.told[0].data.pointer.kind == ARGAND_POINTER_FINGER && fingers.told[0].data.pointer.pressure == 0.25f);
    CHECK(fingers.told[2].data.pointer.dx == 1.5f && fingers.told[2].data.pointer.dy == 1 && fingers.told[2].data.pointer.position.x == 12);
    CHECK(argand_tree_capture(tree, 6).tree && argand_tree_capture(tree, 7).tree);
    /* The window system takes one away: that one is cancelled, the other goes on. */
    CHECK(!put_finger(host, "a", ARGAND_EVENT_POINTER_CANCEL, 0, 0) && !put_finger(host, "a", ARGAND_EVENT_POINTER_UP, 15, 30));
    STEP();
    CHECK(fingers.count == 1 && fingers.told[0].kind == ARGAND_EVENT_POINTER_CANCEL && fingers.told[0].data.pointer_cancel.id == 6);
    CHECK(!argand_tree_capture(tree, 6).tree && argand_tree_capture(tree, 7).tree);
    CHECK(put_finger(host, "b", ARGAND_EVENT_POINTER_UP, 120, 50));
    STEP();
    CHECK(fingers.count == 1 && fingers.told[0].kind == ARGAND_EVENT_POINTER_UP && !argand_tree_capture(tree, 7).tree);
    /* The queue has room for four: the fifth press is refused, and its finger was never down. */
    static const char *const names[5] = {"p", "q", "r", "s", "t"};
    for (int i = 0; i < 5; ++i) CHECK(put_finger(host, names[i], ARGAND_EVENT_POINTER_DOWN, 10 * i, 10));
    CHECK(!put_finger(host, "t", ARGAND_EVENT_POINTER_MOVE, 0, 10) && !put_finger(host, "t", ARGAND_EVENT_POINTER_UP, 0, 10));
    STEP();
    CHECK(fingers.count == 4 && step.dropped_events == 1);
    /* An event that ends one could not be kept: all are let go of. */
    host->resync = true;
    STEP();
    CHECK(fingers.count == 4 && fingers.told[3].kind == ARGAND_EVENT_POINTER_CANCEL && !argand_tree_capture(tree, 11).tree);
    /* Fingers put down before the window has drawn once take no place for good. */
    host->columns = 0;
    for (int i = 0; i < 2 * ARGAND_HOST_POINTS; ++i) {
        (void)put_finger(host, "x", ARGAND_EVENT_POINTER_DOWN, 10, 10);
        (void)put_finger(host, "x", ARGAND_EVENT_POINTER_UP, 10, 10);
    }
    host->columns = 20;
    CHECK(put_finger(host, "x", ARGAND_EVENT_POINTER_DOWN, 10, 10) && put_finger(host, "x", ARGAND_EVENT_POINTER_UP, 10, 10));
    STEP();
    CHECK(fingers.count == 2);
    /* Without fingers the first stands for the mouse, and no other counts. */
    host->options.fingers = false;
    CHECK(put_finger(host, "a", ARGAND_EVENT_POINTER_DOWN, 10, 10) && !put_finger(host, "b", ARGAND_EVENT_POINTER_DOWN, 30, 10));
    STEP();
    CHECK(fingers.count == 1 && fingers.told[0].data.pointer.id == 5 && fingers.told[0].data.pointer.kind == ARGAND_POINTER_UNKNOWN);
    CHECK(!put_finger(host, "a", ARGAND_EVENT_POINTER_CANCEL, 0, 0));
    STEP();
    CHECK(fingers.count == 1 && fingers.told[0].kind == ARGAND_EVENT_POINTER_CANCEL);
    host->options.view_only = true;
    CHECK(!put_finger(host, "a", ARGAND_EVENT_POINTER_DOWN, 10, 10));
#undef STEP
    argand_gtk_host_destroy(host);
    CHECK(counting.live == 0);
    argand_tree_destroy(tree);
    printf("PASS fingers: two at once, one cancelled, one refused, before the first picture, and as the mouse\n");
    return 0;
}
#else
static int fingers_on_a_window(void)
{
    printf("SKIP fingers: the host's own header is not here\n");
    return 0;
}
#endif

static int unit(bool display)
{
    App app = {.reports = stderr};
    mount_scene(&app);
    Counting counting = {0};
    const ArgandAllocator allocator = {&counting, counting_allocate, counting_release};
    ArgandGtkHostOptions options = {.title = "argand gtk unit", .size = {20, 6}, .matte = {8, 8, 8, 255}};
    ArgandGtkHost *host = NULL;
    if (!display) {
        CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &options, &host) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
        CHECK(!host && counting.live == 0);
        argand_tree_destroy(app.tree);
        printf("PASS no display: open refuses with UNSUPPORTED_CAPABILITY and keeps nothing\n");
        return 0;
    }
    /* Arguments and options the host cannot act on. */
    CHECK(argand_gtk_host_open(NULL, 0, &allocator, &options, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, NULL, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &options, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    const ArgandAllocator half = {&counting, counting_allocate, NULL};
    CHECK(argand_gtk_host_open(app.tree, 0, &half, &options, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandGtkHostOptions bad = options;
    bad.mode = (ArgandHostMode)9;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = options; bad.close = (ArgandGtkClosePolicy)9;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = options; bad.motion = (ArgandMotionPolicy)9;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = options; bad.font_size = -1;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = options; bad.scale = 0.0 / 0.0;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    bad = options; bad.wheel_scale = 1.0 / 0.0;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* Values that cannot be sized are refused by name: nothing is clamped. */
    bad = options; bad.size.columns = 0x7fffffffu;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.cell_width = 0xffffffffu; bad.scale = 1e9;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.font_size = 1e12;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.idle_interval_us = (ArgandTimeUs)1 << 62;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.frame_interval_us = (ArgandTimeUs)1 << 62;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.title = "\xff\xfe";
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* A wheel step that could overflow the accumulated scroll is refused; the limit itself is accepted. */
    bad = options; bad.wheel_scale = 1e300;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.wheel_scale = -1000001;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    /* A cell too small to be a cell, and a grid too large to copy. */
    bad = options; bad.scale = 0.001;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.cell_width = 1; bad.cell_height = 1; bad.scale = 0.5;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    bad = options; bad.cell_width = 1; bad.cell_height = 1; bad.size = (ArgandCellSize){5000, 5000};
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!host && counting.live == 0);
    bad = options; bad.wheel_scale = -1e6; bad.cell_width = 1; bad.cell_height = 1;
    CHECK(argand_gtk_host_open(app.tree, 0, &allocator, &bad, &host) == ARGAND_RESULT_OK);
    argand_gtk_host_destroy(host);
    host = NULL;
    CHECK(counting.live == 0);
    printf("PASS open refuses a missing argument, a half allocator, unknown enumerators, a non-finite or negative number, sizes and intervals that cannot be counted, a title that is not UTF-8, a wheel scale that could overflow, a cell under a pixel and a grid of too many cells\n");

    /* An allocation that fails during open leaves nothing behind. */
    int failures = 0;
    for (long n = 1; n < 12; ++n) {
        counting.calls = 0;
        counting.fail_at = n;
        host = NULL;
        const ArgandResult r = argand_gtk_host_open(app.tree, 0, &allocator, &options, &host);
        counting.fail_at = 0;
        if (r == ARGAND_RESULT_OK) {
            CHECK(host && counting.live > 0);
            argand_gtk_host_destroy(host);
            CHECK(counting.live == 0);
            host = NULL;
            break;
        }
        CHECK(r == ARGAND_RESULT_ALLOCATION_FAILED && !host && counting.live == 0);
        ++failures;
    }
    CHECK(failures >= 3);
    printf("PASS an allocation failure at each of the %d allocations in open is reported and leaves nothing behind\n", failures);

    CHECK(argand_gtk_host_open(app.tree, 1000, &allocator, &options, &host) == ARGAND_RESULT_OK);
    ArgandGtkStep step, sentinel = {.input_events = 17};
    CHECK(argand_gtk_host_step(NULL, 1000, NULL, &step) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gtk_host_step(host, 1000, NULL, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gtk_host_step(host, 999, NULL, &sentinel) == ARGAND_RESULT_OUT_OF_RANGE && sentinel.input_events == 17);
    ArgandTimeUs deadline = 0;
    CHECK(argand_gtk_host_deadline(host, 1000, &deadline) && deadline == 1000);  /* nothing is published yet */
    ArgandPollFd fds[16];
    const size_t total = argand_gtk_host_poll_fds(host, fds, 16);
    if (!(total > 0 && total <= 16)) fprintf(stderr, "descriptor total %zu\n", total);
    CHECK(total > 0 && total <= 16);
    CHECK(argand_gtk_host_poll_fds(host, NULL, 0) == total);
    for (size_t i = 0; i < total; ++i) CHECK(fds[i].fd >= 0 && (fds[i].want_read || fds[i].want_write));
    printf("PASS arguments, time reversal and the descriptors the window system needs (%zu)\n", total);

    /* An allocation that fails while the frame is copied is reported, and the next step recovers. */
    counting.calls = 0;
    counting.fail_at = 1;
    CHECK(argand_gtk_host_step(host, 2000, NULL, &step) == ARGAND_RESULT_ALLOCATION_FAILED);
    counting.fail_at = 0;
    CHECK(argand_gtk_host_step(host, 3000, NULL, &step) == ARGAND_RESULT_OK);
    ArgandGtkPresentStats stats;
    CHECK(argand_gtk_host_present_stats(host, &stats) == ARGAND_RESULT_OK && stats.presents >= 1 && stats.cells_changed >= 120);
    CHECK(argand_gtk_host_present_stats(host, NULL) == ARGAND_RESULT_INVALID_ARGUMENT && argand_gtk_host_present_stats(NULL, &stats) == ARGAND_RESULT_INVALID_ARGUMENT);
    printf("PASS a frame copy that cannot allocate fails the step, the host stays open and the next step presents (%" PRIu64 " cells)\n", stats.cells_changed);

    /* A paint that cannot get memory is a failed paint, not an abort: the step says so, and the next paint recovers. */
    {
        /* Whether the window has drawn the frame above by now is the toolkit's frame clock's affair, and on a
         * loaded machine it has: there is then nothing left to draw, and no paint to fail. So the picture changes
         * here, in its last row, and the window has a row to draw again while it cannot allocate the row's
         * pixels. The change is given to the window while memory can still be had: a present writes into the
         * cells the window had before the last one, and grows them when they are the smaller, so whether a
         * present needs memory depends on how many came before it; with none to be had there would be no frame
         * to show and no paint to fail. Then nothing can be allocated, and the wait is for the paint, for up to
         * 30 seconds, and ends with it. Whenever a paint fails in a step, that step must say so. */
        ArgandGtkPresentStats seen;
        CHECK(argand_gtk_host_present_stats(host, &seen) == ARGAND_RESULT_OK);
        const uint64_t failures_before = seen.paint_failures;
        app.frozen = true;      /* the last row takes its colour from the count of updates */
        ++app.updates;
        CHECK(argand_tree_invalidate(app.tree, app.node, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
        ArgandTimeUs t = 23000;
        CHECK(argand_gtk_host_step(host, t, NULL, &step) == ARGAND_RESULT_OK && step.presented);
        CHECK(argand_gtk_host_present_stats(host, &seen) == ARGAND_RESULT_OK && seen.presents > 0 && seen.last_cells_changed > 0);
        const ArgandGtkPresentStats start = seen;     /* to say, if no paint fails, what the host did instead */
        counting.fail_all = true;
        bool failed = false;
        unsigned refused = 0;
        for (int i = 0; i < 1500 && !failed; ++i) {
            t += 20000;
            g_usleep(20000);
            const ArgandResult got = argand_gtk_host_step(host, t, NULL, &step);
            if (got == ARGAND_RESULT_ALLOCATION_FAILED) ++refused;
            ArgandGtkPresentStats now;
            CHECK(argand_gtk_host_present_stats(host, &now) == ARGAND_RESULT_OK);
            CHECK(now.paint_failures == seen.paint_failures || got == ARGAND_RESULT_ALLOCATION_FAILED);
            if (now.paint_failures > seen.paint_failures) failed = true;
            seen = now;
        }
        counting.fail_all = false;
        ArgandGtkPresentStats after;
        CHECK(argand_gtk_host_present_stats(host, &after) == ARGAND_RESULT_OK);
        if (!(failed && after.paint_failures > failures_before))
            fprintf(stderr, "failed %d paint_failures %" PRIu64 ", %" PRIu64 " before; during the wait: presents +%" PRIu64
                    " paints +%" PRIu64 " frame_ticks +%" PRIu64 " bands_drawn +%" PRIu64 " frames_unread +%" PRIu64
                    " rows_kept +%" PRIu64 ", last change %zu cells, %u steps refused\n", (int)failed, after.paint_failures, failures_before,
                    after.presents - start.presents, after.paints - start.paints, after.frame_ticks - start.frame_ticks,
                    after.bands_drawn - start.bands_drawn, after.frames_unread - start.frames_unread,
                    after.rows_kept - start.rows_kept, after.last_cells_changed, refused);
        CHECK(failed && after.paint_failures > failures_before);
        const uint64_t bands = after.bands_drawn;
        for (int i = 0; i < 1500 && after.bands_drawn == bands; ++i) {     /* the same wait, for the paint that recovers */
            t += 20000;
            g_usleep(20000);
            CHECK(argand_gtk_host_step(host, t, NULL, &step) == ARGAND_RESULT_OK);
            CHECK(argand_gtk_host_present_stats(host, &after) == ARGAND_RESULT_OK);
        }
        CHECK(after.bands_drawn > bands);
        printf("PASS a paint that cannot allocate fails the step (paint_failures %" PRIu64 "), draws nothing, and the next paint draws the rows again\n", after.paint_failures);
    }

    /* An allocation that fails inside argand_gtk_host_poll_fds or argand_gtk_host_deadline must leave the main context as it
     * was found: a thread that kept its ownership would run nothing in any later step (no window events, no
     * painting, no application source), and every step would still report OK. */
    {
        unsigned runs = 0;
        const guint source = g_idle_add(count_runs, &runs);
        ArgandTimeUs t = 3300000;   /* after the steps above, before the windows below (the tree's clock only runs forward) */
        CHECK(argand_gtk_host_step(host, t, NULL, &step) == ARGAND_RESULT_OK);
        CHECK(runs > 0);                         /* the control: a step runs an always-ready source */
        for (int which = 0; which < 2; ++which) {
            counting.fail_all = true;
            if (which == 0) CHECK(argand_gtk_host_poll_fds(host, fds, 16) == 0);
            else (void)argand_gtk_host_deadline(host, t, &deadline);
            counting.fail_all = false;
            const bool owned = g_main_context_is_owner(g_main_context_default());
            const unsigned before = runs;
            for (int i = 0; i < 10; ++i) {
                t += 20000;
                CHECK(argand_gtk_host_step(host, t, NULL, &step) == ARGAND_RESULT_OK);
            }
            if (owned || runs == before) fprintf(stderr, "%s under an allocation failure: context owned %d, source ran %u times in 10 steps\n",
                                                 which ? "deadline" : "poll_fds", (int)owned, runs - before);
            CHECK(!owned && runs > before);
            CHECK(argand_gtk_host_poll_fds(host, fds, 16) == total);  /* and it answers again */
        }
        g_source_remove(source);
        printf("PASS an allocation that fails in poll_fds or in deadline leaves the main context free: later steps still run what is ready\n");
        /* The record of a read of the clipboard is the host's memory: no memory, no read, and nothing left behind. */
        const size_t before = counting.live;
        counting.fail_all = true;
        CHECK(argand_gtk_host_paste(host, ARGAND_GTK_PASTE_CLIPBOARD) == ARGAND_RESULT_ALLOCATION_FAILED);
        counting.fail_all = false;
        CHECK(counting.live == before);
        printf("PASS a paste that cannot allocate its record fails and keeps nothing\n");
    }

    /* A paint that cannot allocate while the application's own loop (not a step) runs the context: the retry is a step,
     * and the loop that waits for the host's deadline has to be told one is due. MIRROR, so that no other state makes a
     * step due (nothing queued, nothing to tick). */
    {
        ArgandGtkHostOptions mirrored = options;
        mirrored.title = "argand gtk paint failure";
        mirrored.mode = ARGAND_HOST_MODE_MIRROR;
        ArgandGtkHost *window = NULL;
        ArgandTimeUs t = 3800000;
        CHECK(argand_gtk_host_open(app.tree, t, &allocator, &mirrored, &window) == ARGAND_RESULT_OK);
        counting.fail_all = true;
        ArgandGtkPresentStats seen = {0};
        for (int i = 0; i < 3000 && !seen.paint_failures; ++i) {     /* the new window's first paint: up to 30 seconds for it */
            g_main_context_iteration(NULL, FALSE);
            g_usleep(10000);
            CHECK(argand_gtk_host_present_stats(window, &seen) == ARGAND_RESULT_OK);
        }
        counting.fail_all = false;
        CHECK(seen.paint_failures > 0);
        for (int i = 0; i < 200 && g_main_context_iteration(NULL, FALSE); ++i) {}    /* nothing else is ready: GLib alone would not wake a loop */
        ArgandTimeUs due = 0;
        const bool have = argand_gtk_host_deadline(window, t, &due);
        if (!(have && due <= t)) fprintf(stderr, "paint failure: deadline %d at %" PRIu64 " (now %" PRIu64 ")\n", (int)have, (uint64_t)due, (uint64_t)t);
        CHECK(have && due <= t);
        CHECK(argand_gtk_host_step(window, t + 20000, NULL, &step) == ARGAND_RESULT_ALLOCATION_FAILED);  /* the step reports it */
        argand_gtk_host_destroy(window);
        printf("PASS a paint that fails outside a step makes a step due at once\n");
    }

    /* A zero size is the default: 80x24 cells. */
    {
        ArgandGtkHostOptions defaults = {.title = "argand gtk defaults", .matte = {8, 8, 8, 255}};
        ArgandGtkHost *window = NULL;
        ArgandTimeUs t = 4000000;
        CHECK(argand_gtk_host_open(app.tree, t, &allocator, &defaults, &window) == ARGAND_RESULT_OK);
        ArgandGtkStep seen = {0};
        for (int i = 0; i < 40 && !seen.resized; ++i) {
            t += 20000;
            g_usleep(10000);
            CHECK(argand_gtk_host_step(window, t, NULL, &seen) == ARGAND_RESULT_OK);
        }
        CHECK(seen.resized && seen.size.columns == 80 && seen.size.rows == 24);
        CHECK(argand_gtk_host_close(window) == ARGAND_RESULT_OK);
        argand_gtk_host_destroy(window);
        printf("PASS a window opened with no size is 80 by 24 cells\n");
    }

    /* The tree's damage in the window. A step whose frame the window shows already does not read it; a change to
     * one leaf of three, one row each, keeps the other rows as the window has them, glyphs and all; and a whole
     * reading afterwards finds nothing to change, so what was kept is what the frame holds. Only once the window
     * has painted what it was given are frames compared at all, so the wait is for the first frame left unread. */
    {
        ArgandTree *tree = NULL;
        CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
        ArgandNodeId column, leaves[3];
        const ArgandBoxLayout down = {.kind = ARGAND_BOX_LAYOUT_COLUMN};
        CHECK(argand_box_layout_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &down, &column) == ARGAND_RESULT_OK);
        Letter letters[3] = {{'a'}, {'b'}, {'c'}};
        const ArgandComponentOps ops = {.measure = letter_measure, .layout = layout, .paint = letter_paint};
        for (int i = 0; i < 3; ++i)
            CHECK(argand_tree_mount(tree, column, &ops, &letters[i], (ArgandMountOptions){.enabled = true}, &leaves[i]) == ARGAND_RESULT_OK);
        ArgandGtkHostOptions small = {.title = "argand gtk damage", .size = {12, 5}, .matte = {8, 8, 8, 255}};
        ArgandGtkHost *window = NULL;
        ArgandTimeUs t = 5000000;
        CHECK(argand_gtk_host_open(tree, t, &allocator, &small, &window) == ARGAND_RESULT_OK);
        ArgandGtkStep seen = {0};
        ArgandGtkPresentStats s = {0};
        for (int i = 0; i < 1500 && !s.frames_unread; ++i) {
            t += 20000;
            g_usleep(20000);
            CHECK(argand_gtk_host_step(window, t, NULL, &seen) == ARGAND_RESULT_OK);
            CHECK(argand_gtk_host_present_stats(window, &s) == ARGAND_RESULT_OK);
        }
        if (!s.frames_unread)
            fprintf(stderr, "no frame left unread: presents %" PRIu64 " paints %" PRIu64 " bands_drawn %" PRIu64 " rows_kept %" PRIu64 "\n",
                    s.presents, s.paints, s.bands_drawn, s.rows_kept);
        CHECK(s.frames_unread > 0 && s.presents > 0);
        const ArgandGtkPresentStats before = s;
        letters[1].letter = 'B';
        CHECK(argand_tree_invalidate(tree, leaves[1], ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
        t += 20000;
        CHECK(argand_gtk_host_step(window, t, NULL, &seen) == ARGAND_RESULT_OK);
        CHECK(argand_gtk_host_present_stats(window, &s) == ARGAND_RESULT_OK);
        if (!(s.presents == before.presents + 1 && s.last_cells_changed == 1 && s.rows_kept >= before.rows_kept + 2))
            fprintf(stderr, "one leaf changed: presents +%" PRIu64 ", %zu cells, rows_kept +%" PRIu64 ", frames_unread +%" PRIu64 "\n",
                    s.presents - before.presents, s.last_cells_changed, s.rows_kept - before.rows_kept, s.frames_unread - before.frames_unread);
        CHECK(s.presents == before.presents + 1 && s.last_cells_changed == 1 && s.rows_kept >= before.rows_kept + 2);
        const ArgandGtkPresentStats kept = s;
        CHECK(argand_tree_invalidate(tree, column, ARGAND_INVALIDATE_PAINT) == ARGAND_RESULT_OK);
        t += 20000;
        CHECK(argand_gtk_host_step(window, t, NULL, &seen) == ARGAND_RESULT_OK);
        CHECK(argand_gtk_host_present_stats(window, &s) == ARGAND_RESULT_OK);
        if (s.presents != kept.presents)
            fprintf(stderr, "the whole reading found %zu cells that differ from the rows kept\n", s.last_cells_changed);
        CHECK(s.presents == kept.presents);
        CHECK(argand_gtk_host_close(window) == ARGAND_RESULT_OK);
        argand_gtk_host_destroy(window);
        argand_tree_destroy(tree);
        printf("PASS the damage in the window: a frame shown already is not read (%" PRIu64 "), one changed leaf keeps the other rows (%" PRIu64 "), and a whole reading agrees\n",
               s.frames_unread, s.rows_kept - before.rows_kept);
    }

    /* Windows opened and closed again leave nothing live: what the host allocates (the rows' pixels are its
     * allocator's, held by their textures, so a texture that is not released shows here) and the toplevels GTK
     * still has. */
    {
        const guint toplevels = g_list_model_get_n_items(gtk_window_get_toplevels());
        size_t live = counting.live;
        ArgandTimeUs t = 5000000;
        for (int round = 0; round < 13; ++round) {
            if (round == 1) live = counting.live;   /* the first window may make what the tree keeps for the next: measure growth after it */
            ArgandGtkHost *window = NULL;
            CHECK(argand_gtk_host_open(app.tree, t, &allocator, &options, &window) == ARGAND_RESULT_OK);
            ArgandGtkPresentStats seen = {0};
            for (int i = 0; i < 60 && seen.bands_drawn == 0; ++i) {
                t += 20000;
                g_usleep(10000);
                CHECK(argand_gtk_host_step(window, t, NULL, &step) == ARGAND_RESULT_OK);
                CHECK(argand_gtk_host_present_stats(window, &seen) == ARGAND_RESULT_OK);
            }
            CHECK(seen.bands_drawn > 0);                 /* it did paint: there were textures to leak */
            CHECK(counting.live > live);
            CHECK(argand_gtk_host_close(window) == ARGAND_RESULT_OK);
            argand_gtk_host_destroy(window);
            t += 1000;
        }
        for (int i = 0; i < 20; ++i) g_main_context_iteration(NULL, FALSE);
        const bool settled = counting.live == live && g_list_model_get_n_items(gtk_window_get_toplevels()) == toplevels;
        if (!settled) fprintf(stderr, "live %zu (was %zu), toplevels %u (was %u)\n", counting.live, live, g_list_model_get_n_items(gtk_window_get_toplevels()), toplevels);
        CHECK(settled);
        printf("PASS twelve windows painted, closed and destroyed after a first leave no host memory live and no toplevel behind\n");
    }


    /* A window taken down by something other than the host (GTK, or the application's own code), in each state the host
     * can be in: between steps, inside a step, and inside close. The host must report it closed, touch nothing GTK has
     * freed (the sanitizer builds of this test are what see that), and give back everything it allocated. */
    {
        static const char *const states[] = {"between steps", "inside a step", "inside close"};
        const size_t live = counting.live;
        ArgandGtkHostOptions external = options;
        external.title = "argand gtk external";
        external.close = ARGAND_GTK_CLOSE_REPORT;
        ArgandTimeUs t = 6000000;
        for (int state = 0; state < 3; ++state) {
            ArgandGtkHost *window = NULL;
            app.kill_title = external.title;
            CHECK(argand_gtk_host_open(app.tree, t, &allocator, &external, &window) == ARGAND_RESULT_OK);
            app.gtk = window;
            if (state == 1) app.kill_on_resize = true;
            ArgandGtkPresentStats seen = {0};
            ArgandGtkStep last = {0};
            for (int i = 0; i < 60 && seen.bands_drawn == 0; ++i) {
                t += 20000;
                g_usleep(10000);
                CHECK(argand_gtk_host_step(window, t, NULL, &last) == ARGAND_RESULT_OK);
                CHECK(argand_gtk_host_present_stats(window, &seen) == ARGAND_RESULT_OK);
                if (state == 1 && !app.kill_on_resize) break;
            }
            CHECK(state == 1 || seen.bands_drawn > 0);
            CHECK(!app.kill_on_resize);
            if (state == 0) {
                kill_titled(external.title);
                for (int i = 0; i < 200 && g_main_context_iteration(NULL, FALSE); ++i) {}    /* nothing else is ready: GLib alone would not wake a loop */
                /* A step is due at once: it reports the window closed. A loop waiting on descriptors and this deadline must wake. */
                ArgandTimeUs due = 0;
                const bool have = argand_gtk_host_deadline(window, t, &due);
                if (!(have && due <= t)) fprintf(stderr, "external destroy: deadline %d at %" PRIu64 " (now %" PRIu64 ")\n", (int)have, (uint64_t)due, (uint64_t)t);
                CHECK(have && due <= t);
            }
            if (state == 2) {
                app.kill_on_cancel = true;
                CHECK(argand_gtk_host_close(window) == ARGAND_RESULT_OK);
                CHECK(!app.kill_on_cancel);
            } else {
                bool closed = false;
                for (int i = 0; i < 20 && !closed; ++i) {
                    t += 20000;
                    g_usleep(10000);
                    CHECK(argand_gtk_host_step(window, t, NULL, &last) == ARGAND_RESULT_OK);
                    closed = last.closed;
                }
                if (!closed) fprintf(stderr, "external destroy %s: the host did not report the window closed\n", states[state]);
                CHECK(closed);
                CHECK(argand_gtk_host_step(window, t + 1000, NULL, &last) == ARGAND_RESULT_WRONG_PHASE);
            }
            CHECK(argand_gtk_host_poll_fds(window, fds, 16) == 0);
            argand_gtk_host_destroy(window);
            for (int i = 0; i < 20; ++i) g_main_context_iteration(NULL, FALSE);
            if (counting.live != live) fprintf(stderr, "external destroy %s: live %zu (was %zu)\n", states[state], counting.live, live);
            CHECK(counting.live == live);
            t += 1000;
        }
        app.kill_title = NULL;
        app.gtk = NULL;
        printf("PASS a window destroyed by something else, between steps, inside a step and inside close, is reported closed and leaves no host memory live\n");
    }

    CHECK(argand_gtk_host_close(NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_gtk_host_close(host) == ARGAND_RESULT_OK);
    CHECK(argand_gtk_host_close(host) == ARGAND_RESULT_OK);
    sentinel.input_events = 17;
    CHECK(argand_gtk_host_step(host, 4000, NULL, &sentinel) == ARGAND_RESULT_WRONG_PHASE && sentinel.input_events == 17);
    CHECK(argand_gtk_host_poll_fds(host, fds, 16) == 0 && !argand_gtk_host_deadline(host, 5000, &deadline));
    CHECK(argand_gtk_host_present_stats(host, &stats) == ARGAND_RESULT_OK);
    argand_gtk_host_destroy(host);
    argand_gtk_host_destroy(NULL);
    CHECK(counting.live == 0);
    printf("PASS close is idempotent; a closed host refuses a step, has nothing to wait on, still reports its statistics, and destroy frees everything\n");

    /* A destroy asked for by a handler that close itself runs (the host cancel) is not lost: the host is freed. */
    host = NULL;
    CHECK(argand_gtk_host_open(app.tree, 10000000, &allocator, &options, &host) == ARGAND_RESULT_OK);
    app.gtk = host;
    CHECK(argand_gtk_host_step(host, 10001000, NULL, &step) == ARGAND_RESULT_OK);
    app.destroy_on_host_cancel = true;
    CHECK(argand_gtk_host_close(host) == ARGAND_RESULT_OK);
    CHECK(app.destroyed && counting.live == 0);
    printf("PASS a destroy asked for while close runs the application's handlers frees the host\n");
    argand_sky_destroy(app.backdrop_sky);
    argand_tree_destroy(app.tree);
    return 0;
}

int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN);       /* a clipboard source writing to a read that has ended is an error, not the end of the process */
    if (argc == 2 && !strcmp(argv[1], "unit")) return unit(true);
    if (argc == 2 && !strcmp(argv[1], "no-display")) return unit(false);
    if (argc == 2 && !strcmp(argv[1], "fingers")) return fingers_on_a_window();
    CHECK(argc >= 3);
    App app = {0};
    Loop loop = {.app = &app, .command_fd = atoi(argv[1])};
    app.reports = fdopen(atoi(argv[2]), "w");
    CHECK(app.reports);
    int flags = fcntl(loop.command_fd, F_GETFL);
    CHECK(fcntl(loop.command_fd, F_SETFL, flags | O_NONBLOCK) == 0);
    loop.commands = fdopen(loop.command_fd, "r");
    CHECK(loop.commands);
    ArgandGtkHostOptions options = {.title = "argand gtk probe", .matte = {8, 8, 8, 255}, .size = {40, 12},
                                    .close = ARGAND_GTK_CLOSE_REPORT};
    bool mirror = false, glib_loop = false, report_focus = false;
    app.sampling = ARGAND_GLYPHS_HYBRID;
    app.stars = 400;
    app.field = "haze";
    loop.priority = G_PRIORITY_DEFAULT_IDLE;
    for (int i = 3; i < argc; ++i) {
        const char *a = argv[i];
        if (!strcmp(a, "--mirror")) mirror = true;
        else if (!strcmp(a, "--glib")) glib_loop = true;
        else if (!strcmp(a, "--glib-default")) glib_loop = true, loop.priority = G_PRIORITY_DEFAULT;
        else if (!strcmp(a, "--scene") && i + 1 < argc) {
            const char *name = argv[++i];
            app.sky = !strcmp(name, "sky");
            app.flow = !strcmp(name, "flow");
            app.idle = !strcmp(name, "idle");
        }
        else if (!strcmp(a, "--field") && i + 1 < argc) app.field = argv[++i];
        else if (!strcmp(a, "--sampling") && i + 1 < argc) {
            const char *m = argv[++i];
            app.sampling = !strcmp(m, "cell") ? ARGAND_GLYPHS_CELL : !strcmp(m, "half") ? ARGAND_GLYPHS_HALF_BLOCK :
                           !strcmp(m, "braille") ? ARGAND_GLYPHS_BRAILLE : ARGAND_GLYPHS_HYBRID;
        }
        else if (!strcmp(a, "--stars") && i + 1 < argc) app.stars = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(a, "--size") && i + 1 < argc) sscanf(argv[++i], "%ux%u", &options.size.columns, &options.size.rows);
        else if (!strcmp(a, "--slow") && i + 1 < argc) app.slow_us = (unsigned)atoi(argv[++i]);
        else if (!strcmp(a, "--close-window")) options.close = ARGAND_GTK_CLOSE_WINDOW;
        else if (!strcmp(a, "--report-focus")) report_focus = true;
        else if (!strcmp(a, "--view-only")) options.view_only = true;
        else if (!strcmp(a, "--key-release")) options.key_release = true;
        else if (!strcmp(a, "--wheel-scale") && i + 1 < argc) options.wheel_scale = atof(argv[++i]);
        else if (!strcmp(a, "--scale") && i + 1 < argc) options.scale = atof(argv[++i]);
        else if (!strcmp(a, "--layout-cache") && i + 1 < argc) options.layout_cache = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(a, "--cell") && i + 1 < argc) sscanf(argv[++i], "%ux%u", &options.cell_width, &options.cell_height);
        else if (!strcmp(a, "--paste-limit") && i + 1 < argc) options.paste_limit = (size_t)atol(argv[++i]);
        else if (!strcmp(a, "--no-paste-chords")) options.no_paste_chords = true;
        else if (!strcmp(a, "--queue") && i + 1 < argc) options.queue_limit = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(a, "--pump-limit") && i + 1 < argc) options.pump_limit = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(a, "--idle-interval") && i + 1 < argc) options.idle_interval_us = (ArgandTimeUs)atoll(argv[++i]);
        else if (!strcmp(a, "--frame-interval") && i + 1 < argc) options.frame_interval_us = (ArgandTimeUs)atoll(argv[++i]);
        else CHECK(!"unknown option");
    }
    mount_scene(&app);
    options.mode = mirror ? ARGAND_HOST_MODE_MIRROR : ARGAND_HOST_MODE_DRIVE;
    options.reserved_key = reserved_key;
    options.reserved_context = &app;
    options.after_input = after_input;
    options.input_context = &app;
    if (glib_loop) {
        options.wake = glib_wake;
        options.wake_context = &loop;
    }
    const ArgandKeyChord chords[] = {{.key = 'q', .modifiers = ARGAND_MOD_CONTROL}};
    loop.policy = (ArgandDispatchPolicy){.reserved = chords, .reserved_count = 1, .traverse_focus = true};
    if (mirror) {
        /* The terminal host first, without focus reports unless asked (the caller contract). */
        const ArgandPosixHostOptions terminal = {
            .input_fd = STDIN_FILENO, .output_fd = STDOUT_FILENO,
            .capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = true, .utf8 = true, .pointer = true,
                             .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
            .motion = ARGAND_MOTION_FULL, .output_timeout_ms = 1000, .alternate_screen = true, .hide_cursor = true,
            .report_focus = report_focus, .matte = options.matte};
        CHECK(argand_posix_host_open(app.tree, clock_us(), NULL, &terminal, &app.terminal) == ARGAND_RESULT_OK);
    }
    probe_memory.reports = app.reports;
    const ArgandAllocator allocator = {&probe_memory, probe_allocate, probe_release};
    const ArgandResult opened = argand_gtk_host_open(app.tree, clock_us(), &allocator, &options, &app.gtk);
    if (opened != ARGAND_RESULT_OK) {
        say(&app, "OPEN-FAILED %d", (int)opened);
        return 3;
    }
    app.after_inputs = 0;
    CHECK(app.gtk);
    say(&app, "READY");
    if (glib_loop) {
        loop.main_loop = g_main_loop_new(NULL, FALSE);
        glib_arm(&loop);
        g_main_loop_run(loop.main_loop);
        g_main_loop_unref(loop.main_loop);
    } else {
        poll_loop(&loop);
    }
    if (!app.destroyed) {
        say(&app, "FINAL close %d", (int)argand_gtk_host_close(app.gtk));
        argand_gtk_host_destroy(app.gtk);
    }
    if (app.terminal) {
        (void)argand_posix_host_close(app.terminal);
        argand_posix_host_destroy(app.terminal);
    }
    argand_sky_destroy(app.backdrop_sky);
    argand_tree_destroy(app.tree);
    say(&app, "EXIT");
    return 0;
}
