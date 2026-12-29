/* The GTK 4 host: one tree in one window (docs/CONTRACTS.md, "GTK host").
 *
 * GTK's callbacks only queue input; the tree is touched inside
 * argand_gtk_host_step. A step lets GLib run what is ready (the window's
 * events, its frame clock and its painting), delivers the queue, ticks and
 * publishes the tree when the frame clock has asked for a frame, and copies
 * the published frame into the cells the window draws. The window is
 * closed and the host freed only at the end of a step or outside one, never
 * from inside a GTK callback or a handler of the window's own input. */
#define _POSIX_C_SOURCE 200809L
#include <argand/clipboard.h>
#include <argand/damage.h>
#include <argand/gtk_host.h>

#include <argand/blend.h>
#include <argand/frame.h>
#include <argand/text.h>

#include "component_internal.h"
#include "gtk_host_internal.h"
#include "input_internal.h"

#include <limits.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include <stddef.h>

ARGAND_DECLARE_ALIGNMENT(ArgandGtkHost);
ARGAND_DECLARE_ALIGNMENT(GtkCell);
ARGAND_DECLARE_ALIGNMENT(GtkQueued);

#define DEFAULT_COLUMNS ARGAND_GTK_DEFAULT_COLUMNS
#define DEFAULT_ROWS ARGAND_GTK_DEFAULT_ROWS
#define DEFAULT_CELL_W ARGAND_GTK_DEFAULT_CELL_W
#define DEFAULT_CELL_H ARGAND_GTK_DEFAULT_CELL_H
#define DEFAULT_QUEUE 1024
#define DEFAULT_PUMP 64
#define DEFAULT_IDLE_US 16666
#define PASTE_POLL_US 10000     /* how often a loop looks at a pending read of the clipboard */
#define PASTE_STALL_US ((ArgandTimeUs)5000000)  /* a read that brings nothing for this long is given up */
#define DEFAULT_POINTER_ID ((ArgandPointerId)1 << 62)
#define CONTROL_MODIFIERS (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_SUPER | ARGAND_MOD_HYPER | ARGAND_MOD_META)

static ArgandTimeUs idle_us(const ArgandGtkHost *host)
{
    return host->options.idle_interval_us ? host->options.idle_interval_us : DEFAULT_IDLE_US;
}

static void wake(ArgandGtkHost *host)
{
    if (host->options.wake) host->options.wake(host->options.wake_context);
}

/* ---- memory ---------------------------------------------------------- */

void *argand_gtk_host_alloc(ArgandGtkHost *host, size_t bytes)
{
    void *memory = bytes ? argand_allocate(&host->allocator, bytes, 16) : NULL;
    if (memory) memset(memory, 0, bytes);
    return memory;
}

void argand_gtk_host_free(ArgandGtkHost *host, void *memory, size_t bytes)
{
    if (memory) argand_release(&host->allocator, memory, bytes, 16);
}

uint64_t argand_gtk_host_cpu_us(void)
{
#if defined(CLOCK_THREAD_CPUTIME_ID)
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) == 0) return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
#endif
    return (uint64_t)g_get_monotonic_time();
}

bool argand_gtk_host_reserve_rows(ArgandGtkHost *host, size_t rows)
{
    if (host->dirty_capacity >= rows) return true;
    if (rows > SIZE_MAX / sizeof(bool)) return false;
    bool *dirty = argand_gtk_host_alloc(host, rows * sizeof(bool));
    if (!dirty) return false;
    if (host->dirty) memcpy(dirty, host->dirty, host->dirty_capacity * sizeof(bool));
    argand_gtk_host_free(host, host->dirty, host->dirty_capacity * sizeof(bool));
    host->dirty = dirty;
    host->dirty_capacity = rows;
    return true;
}

static bool grow(ArgandGtkHost *host, void **memory, size_t *capacity, size_t needed, size_t element, size_t alignment, size_t used)
{
    if (*capacity >= needed) return true;
    size_t wanted = *capacity ? *capacity : 64;
    while (wanted < needed) {
        if (wanted > SIZE_MAX / 2) return false;
        wanted *= 2;
    }
    if (wanted > SIZE_MAX / element) return false;
    void *fresh = argand_allocate(&host->allocator, wanted * element, alignment);
    if (!fresh) return false;
    if (*memory) {
        memcpy(fresh, *memory, used * element);
        argand_release(&host->allocator, *memory, *capacity * element, alignment);
    }
    *memory = fresh;
    *capacity = wanted;
    return true;
}

/* ---- input queue ----------------------------------------------------- */

static uint32_t queue_limit(const ArgandGtkHost *host)
{
    return host->options.queue_limit ? host->options.queue_limit : DEFAULT_QUEUE;
}

/* An event that ends something: the other half of one the tree has seen.
 * Dropping it would leave a button, a key or a press held for good. */
static bool ends_something(const GtkQueued *item)
{
    return item->cancel_focus || item->event.kind == ARGAND_EVENT_POINTER_UP || item->event.kind == ARGAND_EVENT_POINTER_CANCEL ||
           (item->event.kind == ARGAND_EVENT_KEY && item->event.data.key.state == ARGAND_KEY_RELEASE);
}

static void drop_payload(ArgandGtkHost *host, GtkQueued *item)
{
    if (item->payload) argand_gtk_host_free(host, item->payload, item->payload_length + 1);
    item->payload = NULL;
    item->payload_length = 0;
}

/* Queue an event; the host owns item->payload from here, whether or not it is kept. True when the event is in
 * the queue (or merged into the motion that was). */
static bool enqueue(ArgandGtkHost *host, GtkQueued *item)
{
    if (!host->open) {
        drop_payload(host, item);
        return false;
    }
    /* A run of one pointer's motion keeps only its newest position. */
    if (item->event.kind == ARGAND_EVENT_POINTER_MOVE && host->queue_count) {
        GtkQueued *last = &host->queue[(host->queue_head + host->queue_count - 1) % host->queue_capacity];
        if (argand_host_moves_join(&last->event, &item->event)) return true;
    }
    const bool essential = ends_something(item);
    if (!essential && host->queue_count >= queue_limit(host)) {
        ++host->dropped_events;
        drop_payload(host, item);
        wake(host);                 /* the step that reports the drop is due */
        return false;
    }
    if (host->queue_count == host->queue_capacity) {
        /* Grow, keeping the ring in order. */
        size_t wanted = host->queue_capacity ? host->queue_capacity * 2 : 64;
        GtkQueued *fresh = wanted <= SIZE_MAX / sizeof *fresh ? argand_allocate(&host->allocator, wanted * sizeof *fresh, ARGAND_ALIGNMENT(GtkQueued)) : NULL;
        if (!fresh) {
            ++host->dropped_events;
            /* What was lost may have been the end of something: the next step cancels what is held. */
            if (essential) host->resync = true;
            drop_payload(host, item);
            wake(host);             /* the step that lets go of what was held is due */
            return false;
        }
        for (size_t i = 0; i < host->queue_count; ++i)
            fresh[i] = host->queue[(host->queue_head + i) % host->queue_capacity];
        if (host->queue)
            argand_release(&host->allocator, host->queue, host->queue_capacity * sizeof *fresh, ARGAND_ALIGNMENT(GtkQueued));
        host->queue = fresh;
        host->queue_capacity = wanted;
        host->queue_head = 0;
    }
    host->queue[(host->queue_head + host->queue_count) % host->queue_capacity] = *item;
    ++host->queue_count;
    wake(host);
    return true;
}

/* Queue text or a paste: a copy of the bytes the event will point at. */
static void enqueue_text(ArgandGtkHost *host, ArgandEventKind kind, const char *text, size_t length)
{
    GtkQueued item = {.event = {.kind = kind}};
    item.payload = argand_gtk_host_alloc(host, length + 1);
    if (!item.payload) {
        ++host->dropped_events;
        wake(host);
        return;
    }
    memcpy(item.payload, text, length);
    item.payload_length = length;
    enqueue(host, &item);
}

/* Where the key is. The number pad's keys share their names with others, and have no place. */
static uint32_t place_of(guint sym, guint code, uint32_t key)
{
    if (sym >= GDK_KEY_KP_Space && sym <= GDK_KEY_KP_Equal) return 0;
    if (key >= ARGAND_KEY_ESCAPE) return key;
#if defined(__APPLE__)
    return argand_key_place_mac(code);
#elif defined(_WIN32)
    (void)code;         /* It is what the key types here, not where it is. */
    return 0;
#else
    return code >= 8 ? argand_key_place_scan(code - 8) : 0;
#endif
}

static uint32_t modifiers_of(GdkModifierType state)
{
    return (state & GDK_CONTROL_MASK ? ARGAND_MOD_CONTROL : 0u) | (state & GDK_SHIFT_MASK ? ARGAND_MOD_SHIFT : 0u) |
           (state & GDK_ALT_MASK ? ARGAND_MOD_ALT : 0u) | (state & GDK_SUPER_MASK ? ARGAND_MOD_SUPER : 0u) |
           (state & GDK_META_MASK ? ARGAND_MOD_META : 0u) | (state & GDK_HYPER_MASK ? ARGAND_MOD_HYPER : 0u);
}

/* ---- keys held (while releases are wanted) --------------------------- */

/* A key is known by its hardware keycode: what it types can change between its press and its release (Shift+1 is
 * "!" when pressed and "1" when released after Shift), and the tree must get the release of the key it saw
 * pressed. */
static GtkHeldKey *held_find(const ArgandGtkHost *host, uint32_t code)
{
    for (size_t i = 0; i < host->held_count; ++i)
        if (host->held[i].code == code) return &host->held[i];
    return NULL;
}

/* Room to remember one more key: false when the memory cannot be had. */
static bool held_room(ArgandGtkHost *host)
{
    if (host->held_count < host->held_capacity) return true;
    const size_t wanted = host->held_capacity ? host->held_capacity * 2 : 8;
    GtkHeldKey *fresh = argand_gtk_host_alloc(host, wanted * sizeof *fresh);
    if (!fresh) return false;
    if (host->held) memcpy(fresh, host->held, host->held_count * sizeof *fresh);
    argand_gtk_host_free(host, host->held, host->held_capacity * sizeof *fresh);
    host->held = fresh;
    host->held_capacity = wanted;
    return true;
}

/* After held_room: a press was queued. */
static void held_add(ArgandGtkHost *host, uint32_t code, uint32_t key)
{
    GtkHeldKey *known = held_find(host, code);
    if (known) {
        known->key = key;
        return;
    }
    host->held[host->held_count++] = (GtkHeldKey){code, key};
}

static void held_remove(ArgandGtkHost *host, uint32_t code)
{
    for (size_t i = 0; i < host->held_count; ++i)
        if (host->held[i].code == code) {
            host->held[i] = host->held[--host->held_count];
            return;
        }
}

/* ---- keys ------------------------------------------------------------ */

/* With a modifier held, a shortcut is the key of the layout that types Latin letters, as a terminal's is:
 * on a Cyrillic layout Ctrl+the key that types "с" is Ctrl+c. The same physical key, in another group. */
static guint latin_sym(guint sym, guint code, GdkModifierType state)
{
    const gunichar u = gdk_keyval_to_unicode(sym);
    if (u && u < 0x80) return sym;
    if (!(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK | GDK_HYPER_MASK))) return sym;
    GdkDisplay *display = gdk_display_get_default();
    GdkKeymapKey *keys = NULL;
    guint *keyvals = NULL;
    gint count = 0;
    guint found = sym;
    if (display && gdk_display_map_keycode(display, code, &keys, &keyvals, &count)) {
        gint best = -1;
        for (gint i = 0; i < count; ++i) {
            const gunichar c = gdk_keyval_to_unicode(keyvals[i]);
            if (c && c < 0x80 && g_ascii_isprint((gchar)c) && (best < 0 || keys[i].level < keys[best].level)) best = i;
        }
        if (best >= 0) found = keyvals[best];
        g_free(keys);
        g_free(keyvals);
    }
    return found;
}

static bool paste_chord(guint sym, GdkModifierType state, bool *primary)
{
    const GdkModifierType mods = state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK | GDK_HYPER_MASK);
    *primary = false;
    if (gdk_keyval_to_lower(sym) == GDK_KEY_v && mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) return true;
    if (sym == GDK_KEY_Insert && mods == GDK_SHIFT_MASK) return true;
    return false;
}

static gboolean on_key(ArgandGtkHost *host, guint sym, guint code, GdkModifierType state, bool release)
{
    if (!host->open) return FALSE;
    if (host->options.view_only) return TRUE;
    if (!host->options.no_paste_chords) {
        bool primary;
        if (release && host->paste_sym && gdk_keyval_to_lower(sym) == host->paste_sym) {
            host->paste_sym = 0;
            return TRUE;                  /* the application never saw the press */
        }
        if (!release && paste_chord(sym, state, &primary)) {
            host->paste_sym = gdk_keyval_to_lower(sym);
            (void)argand_gtk_host_paste(host, ARGAND_GTK_PASTE_CLIPBOARD);
            return TRUE;
        }
    }
    if (release && !host->options.key_release) return FALSE;
    const bool tracked = host->options.key_release;
    uint32_t key = 0;
    if (release && tracked) {
        /* Only a key whose press the tree has is released, and as the key that was pressed, whatever it types now. */
        const GtkHeldKey *pressed = held_find(host, code);
        if (!pressed) return FALSE;
        key = pressed->key;
    } else {
        sym = latin_sym(sym, code, state);
        switch (sym) {
        case GDK_KEY_Escape: key = ARGAND_KEY_ESCAPE; break;
        case GDK_KEY_BackSpace: key = ARGAND_KEY_BACKSPACE; break;
        case GDK_KEY_Insert: case GDK_KEY_KP_Insert: key = ARGAND_KEY_INSERT; break;
        case GDK_KEY_Delete: case GDK_KEY_KP_Delete: key = ARGAND_KEY_DELETE; break;
        case GDK_KEY_Home: case GDK_KEY_KP_Home: key = ARGAND_KEY_HOME; break;
        case GDK_KEY_End: case GDK_KEY_KP_End: key = ARGAND_KEY_END; break;
        case GDK_KEY_Up: case GDK_KEY_KP_Up: key = ARGAND_KEY_UP; break;
        case GDK_KEY_Down: case GDK_KEY_KP_Down: key = ARGAND_KEY_DOWN; break;
        case GDK_KEY_Left: case GDK_KEY_KP_Left: key = ARGAND_KEY_LEFT; break;
        case GDK_KEY_Right: case GDK_KEY_KP_Right: key = ARGAND_KEY_RIGHT; break;
        case GDK_KEY_Page_Up: case GDK_KEY_KP_Page_Up: key = ARGAND_KEY_PAGE_UP; break;
        case GDK_KEY_Page_Down: case GDK_KEY_KP_Page_Down: key = ARGAND_KEY_PAGE_DOWN; break;
        case GDK_KEY_Tab: case GDK_KEY_ISO_Left_Tab: key = ARGAND_KEY_TAB; break;
        case GDK_KEY_Return: case GDK_KEY_KP_Enter: key = ARGAND_KEY_ENTER; break;
        default:
            if (sym >= GDK_KEY_F1 && sym <= GDK_KEY_F12) {
                key = ARGAND_KEY_F1 + (uint32_t)(sym - GDK_KEY_F1);
            } else {
                /* Keys the tree has no name for (F13 and above, media keys) and the modifiers themselves are not delivered. */
                key = (uint32_t)gdk_keyval_to_unicode(sym);
                if (!key || !argand_input_printable(key)) return FALSE;  /* a modifier, a dead key, a control */
            }
        }
    }
    uint32_t modifiers = modifiers_of(state);
    const uint32_t place = place_of(sym, code, key);
    char text[8] = {0};
    uint8_t length = 0;
    if (key < ARGAND_KEY_ESCAPE) {
        /* As the terminal decoder reports the same chord: a letter is
         * lower case with Shift, anything else carries no Shift, and
         * control chords carry no text. */
        const uint32_t original = key;
        if (key >= 'A' && key <= 'Z') {
            key += 'a' - 'A';
            modifiers |= ARGAND_MOD_SHIFT;
        } else if (!(key >= 'a' && key <= 'z')) {
            modifiers &= ~(uint32_t)ARGAND_MOD_SHIFT;
        }
        if (!(modifiers & CONTROL_MODIFIERS) && !release) length = (uint8_t)g_unichar_to_utf8(original, text);
    }
    GtkQueued item = {.event = {.kind = ARGAND_EVENT_KEY}};
    item.event.data.key = (ArgandKeyInput){.key = key, .modifiers = modifiers, .state = release ? ARGAND_KEY_RELEASE : ARGAND_KEY_PRESS, .place = place};
    item.length = length;
    memcpy(item.text, text, length);
    if (tracked && !release && !held_find(host, code) && !held_room(host)) {
        /* A key that cannot be remembered cannot be released later: it is not pressed. */
        ++host->dropped_events;
        wake(host);
        return TRUE;
    }
    /* A press the queue refuses is not held, and a release it refuses leaves the key held: the next step lets go
     * of it (resync). */
    if (enqueue(host, &item) && tracked) {
        if (release) held_remove(host, code);
        else held_add(host, code, key);
    }
    return TRUE;
}

/* What a key would type by itself, as the host reports it with the key (no modifier but Shift). */
static uint8_t own_text(guint sym, GdkModifierType state, char text[8])
{
    if (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK | GDK_HYPER_MASK)) return 0;
    const gunichar u = gdk_keyval_to_unicode(sym);
    if (!u || !argand_input_printable(u)) return 0;
    return (uint8_t)g_unichar_to_utf8(u, text);
}

static gboolean key_pressed(GtkEventControllerKey *c, guint sym, guint code, GdkModifierType state, gpointer data)
{
    ArgandGtkHost *host = data;
    if (host->im && host->open && !host->options.view_only) {
        /* The input method sees the key first. What it commits besides the key's own text arrives as TEXT
         * (from the commit handler, in order); a key it keeps (a dead key, part of a sequence) is not a key. */
        GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(c));
        host->in_filter = true;
        host->commit_matched = false;
        host->filter_length = own_text(sym, state, host->filter_text);
        const gboolean filtered = event && gtk_im_context_filter_keypress(host->im, event);
        host->in_filter = false;
        if (filtered && !host->commit_matched) return TRUE;
    }
    return on_key(data, sym, code, state, false);
}

static void key_released(GtkEventControllerKey *c, guint sym, guint code, GdkModifierType state, gpointer data)
{
    ArgandGtkHost *host = data;
    if (host->im && host->open && !host->options.view_only) {
        GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(c));
        if (event) (void)gtk_im_context_filter_keypress(host->im, event);   /* an engine may need it; the release is the key's own */
    }
    (void)on_key(data, sym, code, state, true);
}

/* Text the input method committed. */
static void im_commit(GtkIMContext *im, const char *text, gpointer data)
{
    (void)im;
    ArgandGtkHost *host = data;
    if (!host->open || host->options.view_only || !text || !*text) return;
    const size_t length = strlen(text);
    /* The key's own character is delivered with the key, not twice. */
    if (host->in_filter && length == host->filter_length && !memcmp(text, host->filter_text, length)) {
        host->commit_matched = true;
        return;
    }
    enqueue_text(host, ARGAND_EVENT_TEXT, text, length);
}

/* The cell under a window point, clamped to the frame. False before the
 * window has drawn once, or for a point GTK did not give. */
static bool cell_at(const ArgandGtkHost *host, double x, double y, ArgandCellPoint *out)
{
    if (host->cell_w <= 0 || !host->columns || !host->rows || !isfinite(x) || !isfinite(y)) return false;
    double cx = floor((x - host->origin_x) / host->cell_w), cy = floor((y - host->origin_y) / host->cell_h);
    cx = cx < 0 ? 0 : cx > host->columns - 1 ? host->columns - 1 : cx;
    cy = cy < 0 ? 0 : cy > host->rows - 1 ? host->rows - 1 : cy;
    *out = (ArgandCellPoint){(int32_t)cx, (int32_t)cy};
    return true;
}

static uint32_t button_of(guint button)
{
    switch (button) {
    case GDK_BUTTON_PRIMARY: return ARGAND_BUTTON_PRIMARY;
    case GDK_BUTTON_MIDDLE: return ARGAND_BUTTON_MIDDLE;
    case GDK_BUTTON_SECONDARY: return ARGAND_BUTTON_SECONDARY;
    case 8: return ARGAND_BUTTON_8;
    case 9: return ARGAND_BUTTON_9;
    case 10: return ARGAND_BUTTON_10;
    case 11: return ARGAND_BUTTON_11;
    default: return 0;
    }
}

static GtkSeen seen_with(GdkEvent *event, double x, double y, GdkModifierType state)
{
    GtkSeen seen = {.x = x, .y = y, .source = GDK_SOURCE_MOUSE, .state = state};
    GdkDevice *device = event ? gdk_event_get_device(event) : NULL;
    if (device) seen.source = gdk_device_get_source(device);
    double *axes = NULL;
    guint count = 0;        /* not gdk_event_get_axis: it reads the axes of an event that has none */
    if (event && gdk_event_get_axes(event, &axes, &count)) seen.pressure = argand_host_point_axis(axes, count, GDK_AXIS_PRESSURE);
    return seen;
}

/* What fingers ask to know of a pointer besides its cell: what it is, how hard it is pressed, how far it went. */
static void tell_more(ArgandGtkHost *host, ArgandHostPoint *point, GtkSeen seen, ArgandPointerInput *pointer)
{
    pointer->kind = argand_host_point_kind(point, seen.source == GDK_SOURCE_TOUCHSCREEN, seen.source == GDK_SOURCE_PEN);
    pointer->pressure = argand_host_point_pressure(pointer->kind, seen.pressure);
    argand_host_point_went(point, seen.x, seen.y, host->cell_w, host->cell_h, pointer);
}

static void pointer_event(ArgandGtkHost *host, ArgandEventKind kind, uint32_t button, ArgandHostPoint *point, GtkSeen seen)
{
    if (!host->open) return;
    host->px = seen.x;
    host->py = seen.y;
    host->pointer_seen = true;
    if (host->options.view_only) return;
    ArgandCellPoint at;
    if (!cell_at(host, seen.x, seen.y, &at)) {
        argand_host_point_queued(&host->points, point, kind, false); /* pressed before the first picture: it was never down */
        return;
    }
    GtkQueued item = {.event = {.kind = kind}, .finger = seen.touch};
    /* pressed is filled in when the event is delivered. */
    item.event.data.pointer = (ArgandPointerInput){.position = at, .button = button, .has_position = true,
                                                   .modifiers = modifiers_of(seen.state), .id = point->id};
    if (host->options.fingers) tell_more(host, point, seen, &item.event.data.pointer);
    argand_host_point_queued(&host->points, point, kind, enqueue(host, &item));
}

/* finger: the one to cancel; zero: all that is held. */
static void queue_cancel(ArgandGtkHost *host, ArgandPointerId finger, ArgandCancelReason reason)
{
    GtkQueued item = {.event = {.kind = ARGAND_EVENT_POINTER_CANCEL, .data.pointer_cancel = {finger, reason}}, .cancel_focus = true};
    enqueue(host, &item);
}

/* Where a GDK event happened, in the drawing's own coordinates: the event's position is the surface's, which
 * is the window's less the surface transform (a client-side shadow), and the drawing is inside the window. */
static bool event_point(const ArgandGtkHost *host, GdkEvent *event, double *x, double *y)
{
    double sx, sy;
    if (!event || !host->window || !host->area) return false;
    if (!gdk_event_get_position(event, &sx, &sy)) {
        /* GDK gives a scroll event no position: ask for where its device is now, which is where the
         * wheel turned (the last motion the window saw may be older than a move of the window). */
        GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(host->window));
        GdkSeat *seat = gdk_display_get_default_seat(gtk_widget_get_display(host->area));
        GdkDevice *device = seat ? gdk_seat_get_pointer(seat) : NULL;     /* the logical pointer: a scroll's own device is a slave one */
        if (!surface || !device || !gdk_surface_get_device_position(surface, device, &sx, &sy, NULL)) return false;
    }
    double tx = 0, ty = 0;
    gtk_native_get_surface_transform(GTK_NATIVE(host->window), &tx, &ty);
    graphene_point_t in = GRAPHENE_POINT_INIT((float)(sx - tx), (float)(sy - ty)), out;
    if (!gtk_widget_compute_point(host->window, host->area, &in, &out)) return false;
    *x = out.x;
    *y = out.y;
    return true;
}

bool argand_gtk_host_touch(ArgandGtkHost *host, const ArgandHostTouch *touch, GtkSeen seen)
{
    ArgandHostPoint *point = host->options.view_only ? NULL : argand_host_point_of(&host->points, touch);
    if (!point) return false;
    if (touch->kind != ARGAND_EVENT_POINTER_CANCEL) {
        seen.touch = true;
        pointer_event(host, touch->kind, touch->kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY, point, seen);
        return true;
    }
    queue_cancel(host, touch->fingers ? point->id : 0, ARGAND_CANCEL_HOST);
    argand_host_point_queued(&host->points, point, touch->kind, true);
    return false;
}

/* The buttons and touches, from the raw events: a gesture sees a second button as the end of the first, and
 * the tree has its own idea of which buttons are held. */
static gboolean legacy_event(GtkEventControllerLegacy *c, GdkEvent *event, gpointer data)
{
    (void)c;
    ArgandGtkHost *host = data;
    if (!host->open) return FALSE;
    double x, y;
    const GdkEventType type = gdk_event_get_event_type(event);
    const GdkModifierType state = gdk_event_get_modifier_state(event);
    switch (type) {
    case GDK_BUTTON_PRESS: case GDK_BUTTON_RELEASE: {
        const uint32_t button = button_of(gdk_button_event_get_button(event));
        if (!button || !event_point(host, event, &x, &y)) return FALSE;
        const bool press = type == GDK_BUTTON_PRESS;
        /* Shift and the middle button paste the primary selection, as in a terminal emulator. */
        if (!host->options.no_paste_chords && !host->options.view_only && button == ARGAND_BUTTON_MIDDLE) {
            if (press && (state & GDK_SHIFT_MASK)) {
                host->swallow_middle = true;
                (void)argand_gtk_host_paste(host, ARGAND_GTK_PASTE_PRIMARY);
                return TRUE;
            }
            if (!press && host->swallow_middle) {
                host->swallow_middle = false;
                return TRUE;
            }
        }
        pointer_event(host, press ? ARGAND_EVENT_POINTER_DOWN : ARGAND_EVENT_POINTER_UP, button, &host->points.at[0], seen_with(event, x, y, state));
        return TRUE;
    }
    case GDK_TOUCH_BEGIN: case GDK_TOUCH_UPDATE: case GDK_TOUCH_END: case GDK_TOUCH_CANCEL: {
        const bool cancel = type == GDK_TOUCH_CANCEL;
        if (!cancel && !event_point(host, event, &x, &y)) return FALSE;
        const ArgandHostTouch touch = {gdk_event_get_event_sequence(event),
                                       cancel ? ARGAND_EVENT_POINTER_CANCEL : type == GDK_TOUCH_BEGIN ? ARGAND_EVENT_POINTER_DOWN
                                       : type == GDK_TOUCH_END ? ARGAND_EVENT_POINTER_UP : ARGAND_EVENT_POINTER_MOVE,
                                       host->options.fingers, cancel || gdk_touch_event_get_emulating_pointer(event)};
        return argand_gtk_host_touch(host, &touch, cancel ? (GtkSeen){0} : seen_with(event, x, y, state));
    }
    case GDK_GRAB_BROKEN:
        if (!host->options.view_only) queue_cancel(host, 0, ARGAND_CANCEL_HOST);
        return FALSE;
    default:
        return FALSE;
    }
}

static void pointer_moved(GtkEventControllerMotion *c, double x, double y, gpointer data)
{
    ArgandGtkHost *host = data;
    GtkEventController *controller = GTK_EVENT_CONTROLLER(c);
    pointer_event(host, ARGAND_EVENT_POINTER_MOVE, 0, &host->points.at[0],
                  seen_with(gtk_event_controller_get_current_event(controller), x, y, gtk_event_controller_get_current_event_state(controller)));
}

static void pointer_entered(GtkEventControllerMotion *c, double x, double y, gpointer data)
{
    (void)c;
    ArgandGtkHost *host = data;
    host->px = x;
    host->py = y;
    host->pointer_seen = true;
}

static void pointer_left(GtkEventControllerMotion *c, gpointer data)
{
    (void)c;
    ((ArgandGtkHost *)data)->pointer_seen = false;
}

/* A wheel notch is one step (times wheel_scale), as a terminal reports one;
 * smooth scrolling accumulates until it makes a whole step. The step is at
 * the position the scroll event itself carries; where an event has none the
 * wheel is where the pointer was last seen, and with no pointer seen the
 * cell is unknown and nothing is sent. */
static gboolean scrolled(GtkEventControllerScroll *c, double dx, double dy, gpointer data)
{
    ArgandGtkHost *host = data;
    if (!host->open) return FALSE;
    if (host->options.view_only) return TRUE;
    ArgandCellPoint at;
    double x, y;
    if (!event_point(host, gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(c)), &x, &y)) {
        if (!host->pointer_seen) return TRUE;
        x = host->px;
        y = host->py;
    }
    if (!cell_at(host, x, y, &at)) return TRUE;
    if (!isfinite(dx) || !isfinite(dy)) return TRUE;
    const double factor = host->options.wheel_scale != 0 ? host->options.wheel_scale : 1;
    host->wheel_x += dx * factor;
    host->wheel_y += dy * factor;
    /* Open bounds the factor, and GTK gives finite deltas; a sum that is not finite anyway starts again. */
    if (!isfinite(host->wheel_x)) host->wheel_x = 0;
    if (!isfinite(host->wheel_y)) host->wheel_y = 0;
    const double whole_x = trunc(host->wheel_x), whole_y = trunc(host->wheel_y);
    host->wheel_x -= whole_x;
    host->wheel_y -= whole_y;
    if (whole_x == 0 && whole_y == 0) return TRUE;
    if (fabs(whole_x) > INT32_MAX || fabs(whole_y) > INT32_MAX) return TRUE;
    GtkQueued item = {.event = {.kind = ARGAND_EVENT_WHEEL}};
    item.event.data.wheel = (ArgandWheelInput){.position = at, .dx = (int32_t)whole_x, .dy = (int32_t)whole_y,
                                               .modifiers = modifiers_of(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(c)))};
    enqueue(host, &item);
    return TRUE;
}

static gboolean close_request(GtkWindow *window, gpointer data)
{
    (void)window;
    ArgandGtkHost *host = data;
    host->close_requested = true;
    wake(host);
    return TRUE;    /* the host closes the window itself, at the end of a step or on close */
}

static void active_changed(GObject *window, GParamSpec *spec, gpointer data)
{
    (void)spec;
    ArgandGtkHost *host = data;
    if (!host->open) return;
    const bool active = gtk_window_is_active(GTK_WINDOW(window));
    if (host->im) {
        if (active) gtk_im_context_focus_in(host->im);
        else gtk_im_context_focus_out(host->im);
    }
    if (active || host->options.view_only) return;
    /* The window losing focus ends its press, and lets go of the keys it holds (their release
     * goes to whatever has the focus now); the tree's own focus is the application's, as with the web host. */
    queue_cancel(host, 0, ARGAND_CANCEL_FOCUS_LOSS);
    while (host->held_count) {
        const uint32_t key = host->held[host->held_count - 1].key;
        GtkQueued item = {.event = {.kind = ARGAND_EVENT_KEY}};
        item.event.data.key = (ArgandKeyInput){.key = key, .state = ARGAND_KEY_RELEASE};
        /* A key is forgotten only once its release is in the queue. When the queue cannot grow the key stays
         * held, with those not reached yet, and the step's resync (which enqueue has asked for) releases them. */
        if (!enqueue(host, &item)) break;
        --host->held_count;
    }
}

/* The host's own reference on the drawing area ends here. GTK emits "destroy" on a window after its dispose
 * has already let go of its child, so without this reference the area could be freed by then: the host holds it
 * from open until the window is gone, whoever took the window down. The input method is told first, because
 * it keeps a pointer to the widget it was given. */
static void release_area(ArgandGtkHost *host)
{
    if (host->im) gtk_im_context_set_client_widget(host->im, NULL);
    if (host->held_area) {
        argand_gtk_surface_detach(host->held_area);
        g_clear_object(&host->held_area);
    }
}

/* Something other than the host destroyed the window (GTK itself, or the application's own code). Nothing
 * of the window is touched again; the next step reports it closed. */
static void window_destroyed(GtkWidget *window, gpointer data)
{
    (void)window;
    ArgandGtkHost *host = data;
    release_area(host);
    host->gone = true;
    host->window = host->area = NULL;
    host->key = host->click = host->motion = host->scroll = NULL;
    host->legacy = NULL;
    host->tick_id = 0;
    wake(host);
}

void argand_gtk_host_resized(ArgandGtkHost *host)
{
    wake(host);
}

void argand_gtk_host_paint_failed(ArgandGtkHost *host)
{
    if (!host->paint_failed) {
        host->paint_failed = true;
        wake(host);                 /* the retry is a step, and nothing else may be due */
    }
}

static gboolean frame_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer data)
{
    (void)widget; (void)clock;
    ArgandGtkHost *host = data;
    host->tick_id = 0;
    host->ticked = true;
    host->shown = true;
    ++host->stats.frame_ticks;
    wake(host);
    return G_SOURCE_REMOVE;
}

static void request_tick(ArgandGtkHost *host)
{
    if (host->open && !host->gone && !host->tick_id && host->area)
        host->tick_id = gtk_widget_add_tick_callback(host->area, frame_tick, host, NULL);
}

/* ---- the frame ------------------------------------------------------- */

static uint32_t rgb_of(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }

/* What the terminal presenter does: source-over in linear light, RGBA8. */
static ArgandRgba flatten(ArgandRgba below, ArgandRgba above)
{
    if (above.alpha == 255) return above;
    if (above.alpha == 0) return below;
    ArgandRgba color = below;
    (void)argand_rgba_composite(below, above, NULL, &color);
    return color;
}

static size_t scalar_bytes(unsigned char lead) { return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4; }

/* Copy the frame into scratch cells, compare them with the cells the
 * window has and, when any differ, make them the window's. */
static ArgandResult present_frame(ArgandGtkHost *host, const ArgandFrame *frame, ArgandGtkStep *step)
{
    const ArgandCellSize size = argand_frame_size(frame);
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const size_t count = (size_t)size.columns * size.rows;
    if (size.columns != (uint32_t)(count / size.rows)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (host->cell_capacity < count) {
        /* The window's cells and the scratch cells always have one capacity. */
        size_t wanted = host->cell_capacity ? host->cell_capacity : 256;
        while (wanted < count) wanted *= 2;
        GtkCell *a = argand_allocate(&host->allocator, wanted * sizeof(GtkCell), ARGAND_ALIGNMENT(GtkCell));
        GtkCell *b = argand_allocate(&host->allocator, wanted * sizeof(GtkCell), ARGAND_ALIGNMENT(GtkCell));
        if (!a || !b) {
            argand_release(&host->allocator, a, a ? wanted * sizeof(GtkCell) : 0, ARGAND_ALIGNMENT(GtkCell));
            argand_release(&host->allocator, b, b ? wanted * sizeof(GtkCell) : 0, ARGAND_ALIGNMENT(GtkCell));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        if (host->cells) memcpy(a, host->cells, (size_t)host->columns * host->rows * sizeof(GtkCell));
        argand_release(&host->allocator, host->cells, host->cell_capacity * sizeof(GtkCell), ARGAND_ALIGNMENT(GtkCell));
        argand_release(&host->allocator, host->scratch, host->cell_capacity * sizeof(GtkCell), ARGAND_ALIGNMENT(GtkCell));
        host->cells = a;
        host->scratch = b;
        host->cell_capacity = wanted;
    }
    ArgandRgba matte = host->options.matte;
    matte.alpha = 255;
    const uint32_t matte_rgb = rgb_of(matte);
    /* The tree's damage: a generation the window shows already needs no reading, and the next one only its rows. */
    ArgandDamageView damage = {0};
    const bool known = host->tree && argand_tree_damage(host->tree, &damage) == ARGAND_RESULT_OK && damage.generation;
    const bool same_shape = host->presented_once && !host->stale_all && size.columns == host->columns &&
                            size.rows == host->rows && host->matte == matte_rgb && host->generation;
    if (known && same_shape && damage.generation == host->generation) {
        ++host->stats.frames_unread;
        return ARGAND_RESULT_OK;
    }
    const bool keep = known && same_shape && damage.reason == ARGAND_DAMAGE_PARTIAL && damage.generation == host->generation + 1;
    size_t glyph_used = 0;
    for (uint32_t y = 0; y < size.rows; ++y) {
        bool untouched = keep;
        for (size_t r = 0; untouched && r < damage.count; ++r)
            untouched = !((int64_t)y >= damage.rects[r].origin.y &&
                          (int64_t)y < (int64_t)damage.rects[r].origin.y + damage.rects[r].size.rows && damage.rects[r].size.columns);
        if (untouched) {
            /* The row as the window has it, glyph bytes and all. */
            for (uint32_t x = 0; x < size.columns; ++x) {
                GtkCell cell = host->cells[(size_t)y * size.columns + x];
                if (cell.glyph_length) {
                    if (!grow(host, (void **)&host->scratch_glyphs, &host->scratch_glyph_capacity,
                              glyph_used + cell.glyph_length, 1, 1, glyph_used))
                        return ARGAND_RESULT_ALLOCATION_FAILED;
                    memcpy(host->scratch_glyphs + glyph_used, host->glyphs + cell.glyph_offset, cell.glyph_length);
                    cell.glyph_offset = (uint32_t)glyph_used;
                    glyph_used += cell.glyph_length;
                }
                host->scratch[(size_t)y * size.columns + x] = cell;
            }
            ++host->stats.rows_kept;
            continue;
        }
        for (uint32_t x = 0; x < size.columns; ++x) {
            GtkCell next = {.fg = matte_rgb, .bg = matte_rgb};
            ArgandCellView view;
            if (argand_frame_cell(frame, (ArgandCellPoint){(int32_t)x, (int32_t)y}, &view) == ARGAND_RESULT_OK) {
                next.lead = view.lead.x == (int32_t)x && view.lead.y == (int32_t)y;
                next.columns = view.glyph_columns;
                next.letters = (uint8_t)view.letters;
                if (!next.lead && view.lead.y == (int32_t)y && view.lead.x >= 0 && view.lead.x < (int32_t)x) {
                    /* A wide glyph's other cell: the terminal paints it with the lead's colours. */
                    const GtkCell *lead = &host->scratch[(size_t)y * size.columns + (uint32_t)view.lead.x];
                    next.bg = lead->bg;
                    next.fg = lead->fg;
                } else {
                    const ArgandRgba bg = flatten(matte, view.style.background);
                    next.bg = rgb_of(bg);
                    next.fg = rgb_of(flatten(bg, view.style.foreground));
                }
                if (view.glyph.count && view.style.foreground.alpha) {
                    if (!grow(host, (void **)&host->scratch_glyphs, &host->scratch_glyph_capacity,
                              glyph_used + view.glyph.count, 1, 1, glyph_used))
                        return ARGAND_RESULT_ALLOCATION_FAILED;
                    memcpy(host->scratch_glyphs + glyph_used, view.glyph.data, view.glyph.count);
                    next.glyph_offset = (uint32_t)glyph_used;
                    next.glyph_length = (uint32_t)view.glyph.count;
                    glyph_used += view.glyph.count;
                    size_t offset = 0;
                    (void)argand_utf8_decode(view.glyph, &offset, &next.scalar);
                    next.cluster = view.glyph.count > scalar_bytes((unsigned char)view.glyph.data[0]);
                }
            }
            host->scratch[(size_t)y * size.columns + x] = next;
        }
    }
    size_t changed = 0;
    if (!argand_gtk_host_reserve_rows(host, size.rows)) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (size.columns != host->columns || size.rows != host->rows || !host->presented_once) {
        changed = count;
        host->stale_all = true;
    } else {
        for (size_t i = 0; i < count; ++i) {
            const GtkCell *a = &host->cells[i], *b = &host->scratch[i];
            if (a->fg != b->fg || a->bg != b->bg || a->scalar != b->scalar || a->columns != b->columns || a->letters != b->letters ||
                a->lead != b->lead || a->cluster != b->cluster || a->glyph_length != b->glyph_length ||
                (a->glyph_length && memcmp(host->glyphs + a->glyph_offset, host->scratch_glyphs + b->glyph_offset, a->glyph_length))) {
                ++changed;
                host->dirty[i / size.columns] = true;
            }
        }
    }
    if (host->matte != matte_rgb) host->stale_all = true;
    host->matte = matte_rgb;
    host->generation = known ? damage.generation : 0;
    if (!changed) return ARGAND_RESULT_OK;
    /* The scratch cells become the window's; the old ones are next scratch. */
    GtkCell *cells = host->cells;
    host->cells = host->scratch;
    host->scratch = cells;
    char *glyphs = host->glyphs;
    host->glyphs = host->scratch_glyphs;
    host->scratch_glyphs = glyphs;
    const size_t glyph_capacity = host->glyph_capacity;
    host->glyph_capacity = host->scratch_glyph_capacity;
    host->scratch_glyph_capacity = glyph_capacity;
    host->glyph_count = glyph_used;
    host->columns = size.columns;
    host->rows = size.rows;
    host->presented_once = true;
    ++host->stats.presents;
    host->stats.cells_changed += changed;
    host->stats.last_cells_changed = changed;
    step->presented = true;
    if (host->area) gtk_widget_queue_draw(host->area);
    return ARGAND_RESULT_OK;
}

/* ---- delivery -------------------------------------------------------- */

static bool captured(const ArgandGtkHost *host, const ArgandHostPoint *point)
{
    return argand_tree_capture(host->tree, point->id).tree != NULL;
}

static void reconcile(ArgandGtkHost *host)
{
    for (size_t i = 0; i < ARGAND_HOST_POINTS; ++i)
        if (host->points.at[i].had_capture) argand_host_point_lost(&host->points.at[i], captured(host, &host->points.at[i]));
}

static void cancel_point(ArgandGtkHost *host, ArgandHostPoint *point, ArgandCancelReason reason)
{
    const ArgandEvent cancel = {.kind = ARGAND_EVENT_POINTER_CANCEL, .at = host->time, .data.pointer_cancel = {point->id, reason}};
    ArgandDispatchResult ignored;
    if (argand_host_point_cancel(&host->points, point)) (void)argand_tree_dispatch(host->tree, &cancel, (ArgandByteView){0}, NULL, &ignored);
}

/* All that is held. A finger whose press still waits in the queue is not, and stays. */
static void cancel_pointers(ArgandGtkHost *host, ArgandCancelReason reason)
{
    for (size_t i = 0; i < ARGAND_HOST_POINTS; ++i)
        if (argand_host_point_held(&host->points.at[i])) cancel_point(host, &host->points.at[i], reason);
}

/* Copied text goes on the desktop's clipboard, up to a NUL. */
static void share_copied(const ArgandGtkHost *host)
{
    const ArgandByteView text = argand_tree_copied(host->tree);
    char *copy = text.count ? g_strndup(text.data, text.count) : NULL;
    if (copy && host->area) gdk_clipboard_set_text(gdk_display_get_clipboard(gtk_widget_get_display(host->area)), copy);
    g_free(copy);
}

static void deliver_one(ArgandGtkHost *host, ArgandEvent *event, ArgandByteView text, const ArgandDispatchPolicy *policy, ArgandGtkStep *step)
{
    event->at = host->time;
    if (argand_event_validate(event) != ARGAND_RESULT_OK) {
        ++step->dropped_events;
        return;
    }
    ArgandHostPoint *point = event->kind >= ARGAND_EVENT_POINTER_DOWN && event->kind <= ARGAND_EVENT_POINTER_UP
                          ? argand_host_point_with(&host->points, event->data.pointer.id) : NULL;
    ArgandDispatchResult dispatch = {0};
    ArgandResult result = argand_tree_dispatch(host->tree, event, text, policy, &dispatch);
    if (result != ARGAND_RESULT_OK) {
        ++step->dropped_events;
        if (point) {
            point->had_capture = true;
            cancel_point(host, point, ARGAND_CANCEL_HOST);
        }
        return;
    }
    ++step->input_events;
    if (dispatch.copied) share_copied(host);
    if (point) argand_host_point_told(&host->points, point, event, captured(host, point));
    if (dispatch.reserved && host->options.reserved_key) {
        result = host->options.reserved_key(host->options.reserved_context, event, text);
        if (result != ARGAND_RESULT_OK) {
            ++step->dropped_events;
            return;
        }
    }
    if (host->options.after_input) {
        result = host->options.after_input(host->options.input_context, &dispatch);
        if (result != ARGAND_RESULT_OK) ++step->dropped_events;
    }
}

/* An event, and the key it pressed on the screen, as if it had been typed. */
static void deliver(ArgandGtkHost *host, ArgandEvent *event, ArgandByteView text, const ArgandDispatchPolicy *policy, ArgandGtkStep *step)
{
    deliver_one(host, event, text, policy, step);
    ArgandEvent key = {.kind = ARGAND_EVENT_KEY};
    while (argand_tree_take_pressed_key(host->tree, &key.data.key, &text)) deliver_one(host, &key, text, policy, step);
}

static void deliver_queue(ArgandGtkHost *host, const ArgandDispatchPolicy *policy, ArgandGtkStep *step)
{
    /* Events queued while a handler runs wait for the next step. */
    size_t count = host->queue_count;
    while (count--) {
        GtkQueued q = host->queue[host->queue_head];
        host->queue_head = (host->queue_head + 1) % host->queue_capacity;
        --host->queue_count;
        if (q.cancel_focus) {
            const ArgandPointerCancel asked = q.event.data.pointer_cancel;
            ArgandHostPoint *finger = argand_host_point_with(&host->points, asked.id);
            if (!asked.id) cancel_pointers(host, asked.reason);
            else if (finger) cancel_point(host, finger, asked.reason);
            continue;
        }
        ArgandEvent *event = &q.event;
        if (event->kind >= ARGAND_EVENT_POINTER_DOWN && event->kind <= ARGAND_EVENT_POINTER_UP) {
            reconcile(host);
            ArgandPointerInput *p = &event->data.pointer;
            ArgandHostPoint *point = argand_host_point_with(&host->points, p->id);
            if (!point) continue;
            const double finger = !q.finger ? 0 : host->options.finger_pixels ? host->options.finger_pixels : ARGAND_FINGER_PIXELS;
            (void)argand_tree_set_finger_size(host->tree, argand_finger_cells(finger, host->cell_w, host->cell_h));
            if (!argand_host_point_presses(&host->points, point, event->kind, p)) continue;
        }
        if (q.payload) event->data.text = (ArgandByteView){q.payload, q.payload_length};
        deliver(host, event, (ArgandByteView){q.text, q.length}, policy, step);
        drop_payload(host, &q);
    }
}

/* ---- DRIVE ----------------------------------------------------------- */

static ArgandCellSize drive_size(const ArgandGtkHost *host)
{
    const double cw = (host->options.cell_width ? host->options.cell_width : DEFAULT_CELL_W) *
                      (host->options.scale > 0 ? host->options.scale : 1);
    const double ch = (host->options.cell_height ? host->options.cell_height : DEFAULT_CELL_H) *
                      (host->options.scale > 0 ? host->options.scale : 1);
    const int w = host->area ? gtk_widget_get_width(host->area) : 0, h = host->area ? gtk_widget_get_height(host->area) : 0;
    if (w <= 0 || h <= 0)
        return (ArgandCellSize){host->options.size.columns ? host->options.size.columns : DEFAULT_COLUMNS,
                                host->options.size.rows ? host->options.size.rows : DEFAULT_ROWS};
    const double columns = floor(w / cw), rows = floor(h / ch);
    return (ArgandCellSize){columns < 1 ? 1u : (uint32_t)columns, rows < 1 ? 1u : (uint32_t)rows};
}

static ArgandResult drive_resize(ArgandGtkHost *host, ArgandGtkStep *step)
{
    const ArgandCellSize size = drive_size(host);
    if (host->sized && size.columns == host->size.columns && size.rows == host->size.rows) return ARGAND_RESULT_OK;
    ArgandResult result = argand_tree_publish(host->tree, size);
    if (result != ARGAND_RESULT_OK) return result;
    host->sized = true;
    host->size = size;
    step->resized = true;
    const ArgandEvent event = {.kind = ARGAND_EVENT_RESIZE, .at = host->time, .data.resize = size};
    ArgandDispatchResult ignored;
    return argand_tree_dispatch(host->tree, &event, (ArgandByteView){0}, NULL, &ignored);
}

/* Whether the window's frame clock has asked for a frame, or has been
 * silent for an idle interval (the window is hidden or not yet shown, or
 * nothing asked for a tick because nothing was due). */
static bool frame_due(const ArgandGtkHost *host, ArgandTimeUs now)
{
    if (!host->ticked_once) return true;
    const ArgandTimeUs since = now - host->last_tick_time;
    if (host->ticked) return since >= host->options.frame_interval_us;
    return since >= idle_us(host);
}

/* ---- GLib ------------------------------------------------------------ */

static void pump(ArgandGtkHost *host)
{
    /* Inside the application's own loop that loop is already running the
     * context. */
    if (g_main_context_is_owner(host->context)) return;
    const uint32_t limit = host->options.pump_limit ? host->options.pump_limit : DEFAULT_PUMP;
    for (uint32_t i = 0; i < limit && g_main_context_iteration(host->context, FALSE); ++i) {}
}

/* ---- open and close -------------------------------------------------- */

static void disconnect(ArgandGtkHost *host)
{
    GObject *objects[] = {G_OBJECT(host->window), G_OBJECT(host->area), G_OBJECT(host->key), G_OBJECT(host->legacy),
                          G_OBJECT(host->motion), G_OBJECT(host->scroll)};
    for (size_t i = 0; i < G_N_ELEMENTS(objects); ++i)
        if (objects[i]) g_signal_handlers_disconnect_by_data(objects[i], host);
}

/* Cancel one read of the clipboard. Its end can run inside the cancel and release the record: the caller has
 * taken the record off the host's list first, and does not touch it afterwards. */
static void paste_abandon(GtkPasteRef *ref)
{
    GCancellable *cancel = g_object_ref(ref->cancel);
    g_cancellable_cancel(cancel);
    g_object_unref(cancel);
}

/* A selection whose owner stops answering must not hold a read, and the loop's short wait for it, for good: a
 * read that has brought nothing for PASTE_STALL_US is given up, and counted as a paste that was dropped. */
static void paste_give_up_stalled(ArgandGtkHost *host, ArgandTimeUs now)
{
    for (GtkPasteRef **link = &host->pastes; *link;) {
        GtkPasteRef *ref = *link;
        if (now - ref->progress < PASTE_STALL_US) {
            link = &ref->next;
            continue;
        }
        *link = ref->next;
        ref->next = NULL;
        ref->host = NULL;
        ++host->dropped_events;
        paste_abandon(ref);
    }
}

static ArgandResult close_window(ArgandGtkHost *host)
{
    host->open = false;
    ArgandResult result = ARGAND_RESULT_OK;
    cancel_pointers(host, ARGAND_CANCEL_HOST);
    if (host->options.mode == ARGAND_HOST_MODE_DRIVE) {
        const ArgandEvent cancel = {.kind = ARGAND_EVENT_HOST_CANCEL, .at = host->time, .data.reason = ARGAND_CANCEL_HOST};
        ArgandDispatchResult ignored;
        result = argand_tree_dispatch(host->tree, &cancel, (ArgandByteView){0}, NULL, &ignored);
    }
    if (host->options.key_release && !host->options.view_only) (void)argand_tree_set_key_releases(host->tree, false);
    if (host->im) {
        g_signal_handlers_disconnect_by_data(host->im, host);
        gtk_im_context_set_client_widget(host->im, NULL);
        g_clear_object(&host->im);
    }
    /* Reads of the clipboard are cancelled before the window is taken down and the context run: their ends (a
     * cancelled read reports an error) run in that pass and release what they hold. */
    GtkPasteRef *pending = host->pastes;
    host->pastes = NULL;
    for (GtkPasteRef *ref = pending; ref; ref = ref->next) ref->host = NULL;
    while (pending) {
        GtkPasteRef *ref = pending;
        pending = ref->next;        /* read before the cancel: the read's end may release the record inside it */
        paste_abandon(ref);
    }
    if (host->window) {
        if (host->tick_id) gtk_widget_remove_tick_callback(host->area, host->tick_id);
        host->tick_id = 0;
        disconnect(host);
        gtk_window_destroy(GTK_WINDOW(host->window));
        host->window = host->area = NULL;
        host->key = host->legacy = host->motion = host->scroll = NULL;
        release_area(host);
        /* Let GTK finish taking the window down. */
        if (!g_main_context_is_owner(host->context)) {
            const uint32_t limit = host->options.pump_limit ? host->options.pump_limit : DEFAULT_PUMP;
            for (uint32_t i = 0; i < limit && g_main_context_iteration(host->context, FALSE); ++i) {}
        }
    }
    /* What was queued and never delivered owns memory. */
    for (size_t i = 0; i < host->queue_count; ++i)
        drop_payload(host, &host->queue[(host->queue_head + i) % host->queue_capacity]);
    host->queue_count = 0;
    argand_gtk_host_free(host, host->held, host->held_capacity * sizeof *host->held);
    host->held = NULL;
    host->held_count = host->held_capacity = 0;
    argand_gtk_host_paint_free(host);
    return result;
}

static void release_host(ArgandGtkHost *host)
{
    const ArgandAllocator allocator = host->allocator;
    argand_release(&allocator, host->cells, host->cell_capacity * sizeof(GtkCell), ARGAND_ALIGNMENT(GtkCell));
    argand_release(&allocator, host->scratch, host->cell_capacity * sizeof(GtkCell), ARGAND_ALIGNMENT(GtkCell));
    argand_release(&allocator, host->glyphs, host->glyph_capacity, 1);
    argand_release(&allocator, host->scratch_glyphs, host->scratch_glyph_capacity, 1);
    argand_release(&allocator, host->queue, host->queue_capacity * sizeof(GtkQueued), ARGAND_ALIGNMENT(GtkQueued));
    argand_release(&allocator, host->title, strlen(host->title) + 1, 1);
    argand_release(&allocator, host->font_family, strlen(host->font_family) + 1, 1);
    g_main_context_unref(host->context);
    argand_release(&allocator, host, sizeof *host, ARGAND_ALIGNMENT(ArgandGtkHost));
}

static char *copy_string(const ArgandAllocator *allocator, const char *text)
{
    const size_t count = strlen(text) + 1;
    char *copy = argand_allocate(allocator, count, 1);
    if (copy) memcpy(copy, text, count);
    return copy;
}

static bool positive_or_zero(double value) { return value == 0 || (isfinite(value) && value > 0); }

/* Intervals are added to times: leave room for that. */
#define INTERVAL_LIMIT ((ArgandTimeUs)1 << 60)

ArgandResult argand_gtk_host_open(ArgandTree *tree, ArgandTimeUs now, const ArgandAllocator *provided,
                                  const ArgandGtkHostOptions *options, ArgandGtkHost **out)
{
    ArgandAllocator allocator;
    if (!tree || !options || !out || !argand_allocator_get(provided, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    const ArgandGtkHostOptions *o = options;
    /* The refusals: an enumerator or number the host cannot act on. */
    if ((o->mode != ARGAND_HOST_MODE_DRIVE && o->mode != ARGAND_HOST_MODE_MIRROR) ||
        (o->close != ARGAND_GTK_CLOSE_REPORT && o->close != ARGAND_GTK_CLOSE_WINDOW) ||
        (o->motion != ARGAND_MOTION_FULL && o->motion != ARGAND_MOTION_REDUCED) ||
        !positive_or_zero(o->font_size) || !positive_or_zero(o->scale) || !isfinite(o->wheel_scale))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    /* Sizes the window cannot have: the pixels of the window, the pixel size of a glyph in Pango's units and
     * the intervals added to times must all be representable. */
    {
        const double scale_ = o->scale > 0 ? o->scale : 1;
        const double cw_ = (o->cell_width ? o->cell_width : ARGAND_GTK_DEFAULT_CELL_W) * scale_;
        const double ch_ = (o->cell_height ? o->cell_height : ARGAND_GTK_DEFAULT_CELL_H) * scale_;
        const double width_ = (o->size.columns ? o->size.columns : ARGAND_GTK_DEFAULT_COLUMNS) * cw_;
        const double height_ = (o->size.rows ? o->size.rows : ARGAND_GTK_DEFAULT_ROWS) * ch_;
        const double font_ = (o->font_size > 0 ? o->font_size : ARGAND_GTK_DEFAULT_FONT_PX) * scale_;
        const double cells_ = (double)(o->size.columns ? o->size.columns : ARGAND_GTK_DEFAULT_COLUMNS) *
                              (double)(o->size.rows ? o->size.rows : ARGAND_GTK_DEFAULT_ROWS);
        /* A cell is at least a pixel (a smaller one makes a window of billions of cells that no step can copy), and
         * the grid asked for is one a step can copy. */
        if (!(width_ < (double)(INT_MAX / 4) && height_ < (double)(INT_MAX / 4) && cw_ >= 1.0 && ch_ >= 1.0 &&
              cells_ <= (double)ARGAND_GTK_MAX_CELLS && font_ * PANGO_SCALE < (double)INT_MAX) ||
            fabs(o->wheel_scale) > ARGAND_GTK_MAX_WHEEL_SCALE || o->frame_interval_us > INTERVAL_LIMIT || o->idle_interval_us > INTERVAL_LIMIT)
            return ARGAND_RESULT_OUT_OF_RANGE;
    }
    const char *title = o->title ? o->title : "";
    const char *family = o->font_family ? o->font_family : "Monospace";
    if (argand_utf8_validate((ArgandByteView){title, strlen(title)}, NULL) != ARGAND_RESULT_OK ||
        argand_utf8_validate((ArgandByteView){family, strlen(family)}, NULL) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!gtk_init_check()) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;

    ArgandGtkHost *host = argand_allocate(&allocator, sizeof *host, ARGAND_ALIGNMENT(ArgandGtkHost));
    if (!host) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(host, 0, sizeof *host);
    host->allocator = allocator;
    host->options = *o;
    host->title = copy_string(&allocator, title);
    host->font_family = copy_string(&allocator, family);
    if (!host->title || !host->font_family) {
        argand_release(&allocator, host->title, host->title ? strlen(title) + 1 : 0, 1);
        argand_release(&allocator, host->font_family, host->font_family ? strlen(family) + 1 : 0, 1);
        argand_release(&allocator, host, sizeof *host, ARGAND_ALIGNMENT(ArgandGtkHost));
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    host->options.title = host->title;
    host->options.font_family = host->font_family;
    if (!host->options.pointer_id) host->options.pointer_id = DEFAULT_POINTER_ID;
    argand_host_points_start(&host->points, host->options.pointer_id);
    host->tree = tree;
    host->time = now;
    if (!host->options.paste_limit) host->options.paste_limit = ARGAND_GTK_DEFAULT_PASTE_LIMIT;
    if (host->options.paste_limit > ARGAND_GTK_MAX_PASTE_LIMIT) host->options.paste_limit = ARGAND_GTK_MAX_PASTE_LIMIT;
    host->context = g_main_context_ref(g_main_context_default());

    const double scale = o->scale > 0 ? o->scale : 1;
    const double cw = (o->cell_width ? o->cell_width : DEFAULT_CELL_W) * scale;
    const double ch = (o->cell_height ? o->cell_height : DEFAULT_CELL_H) * scale;
    const uint32_t columns = o->size.columns ? o->size.columns : DEFAULT_COLUMNS;
    const uint32_t rows = o->size.rows ? o->size.rows : DEFAULT_ROWS;
    host->window = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(host->window), title);
    gtk_window_set_default_size(GTK_WINDOW(host->window), (int)ceil(columns * cw), (int)ceil(rows * ch));
    host->area = argand_gtk_surface_new(host);
    gtk_widget_set_focusable(host->area, TRUE);
    gtk_window_set_child(GTK_WINDOW(host->window), host->area);

    GtkEventController *keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), host);
    g_signal_connect(keys, "key-released", G_CALLBACK(key_released), host);
    gtk_widget_add_controller(host->window, keys);
    host->key = keys;
    GtkEventController *legacy = gtk_event_controller_legacy_new();
    g_signal_connect(legacy, "event", G_CALLBACK(legacy_event), host);
    gtk_widget_add_controller(host->window, legacy);
    host->legacy = legacy;
    GtkEventController *motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "motion", G_CALLBACK(pointer_moved), host);
    g_signal_connect(motion, "enter", G_CALLBACK(pointer_entered), host);
    g_signal_connect(motion, "leave", G_CALLBACK(pointer_left), host);
    gtk_widget_add_controller(host->area, motion);
    host->motion = motion;
    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    g_signal_connect(scroll, "scroll", G_CALLBACK(scrolled), host);
    gtk_widget_add_controller(host->area, scroll);
    host->scroll = scroll;
    g_signal_connect(host->window, "close-request", G_CALLBACK(close_request), host);
    g_signal_connect(host->window, "notify::is-active", G_CALLBACK(active_changed), host);
    g_signal_connect(host->window, "destroy", G_CALLBACK(window_destroyed), host);
    host->held_area = g_object_ref(host->area);
    host->im = gtk_im_multicontext_new();
    gtk_im_context_set_client_widget(host->im, host->area);
    g_signal_connect(host->im, "commit", G_CALLBACK(im_commit), host);
    host->open = true;
    gtk_window_present(GTK_WINDOW(host->window));
    *out = host;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_gtk_host_close(ArgandGtkHost *host)
{
    if (!host) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (host->busy) {
        if (host->open) host->close_after = true;
        return ARGAND_RESULT_OK;
    }
    if (!host->open) return ARGAND_RESULT_OK;
    host->busy = true;
    const ArgandResult result = close_window(host);
    /* A handler close ran (the host cancel, for one) may have asked to destroy the host. */
    const bool destroy = host->destroy_after;
    host->busy = false;
    if (destroy) release_host(host);
    return result;
}

void argand_gtk_host_destroy(ArgandGtkHost *host)
{
    if (!host) return;
    if (host->busy) {
        host->destroy_after = true;
        return;
    }
    host->busy = true;
    if (host->open) (void)close_window(host);
    release_host(host);
}

/* ---- step ------------------------------------------------------------ */

ArgandResult argand_gtk_host_step(ArgandGtkHost *host, ArgandTimeUs now, const ArgandDispatchPolicy *policy, ArgandGtkStep *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || host->busy) return ARGAND_RESULT_WRONG_PHASE;
    if (now < host->time) return ARGAND_RESULT_OUT_OF_RANGE;
    host->busy = true;
    host->time = now;
    paste_give_up_stalled(host, now);
    ArgandGtkStep step = {0};
    const bool drive = host->options.mode == ARGAND_HOST_MODE_DRIVE;
    ArgandResult result = ARGAND_RESULT_OK;

    pump(host);
    if (host->gone) host->close_after = true;
    if (drive) {
        if (frame_due(host, now)) {
            result = argand_tree_tick(host->tree, now, host->options.motion);
            host->ticked = false;
            host->ticked_once = true;
            host->last_tick_time = now;
        }
        if (result == ARGAND_RESULT_OK) result = drive_resize(host, &step);
    }
    step.dropped_events += host->dropped_events;
    host->dropped_events = 0;
    if (host->options.key_release && !host->options.view_only) (void)argand_tree_set_key_releases(host->tree, true);
    deliver_queue(host, policy, &step);
    /* Copied by the program, outside a dispatch. */
    if (drive && policy && policy->clipboard && argand_tree_take_copied(host->tree)) share_copied(host);
    if (host->resync) {
        /* An event that ends something could not be kept: let go of what is held rather than hold it for good.
         * This is after the queue is delivered: the press or key it would have ended may still be in the queue,
         * and letting go first would find nothing held, and then hold it for good. */
        host->resync = false;
        cancel_pointers(host, ARGAND_CANCEL_HOST);
        for (size_t i = 0; i < host->held_count; ++i) {
            const ArgandEvent release = {.kind = ARGAND_EVENT_KEY, .at = host->time, .data.key = {.key = host->held[i].key, .state = ARGAND_KEY_RELEASE}};
            ArgandDispatchResult ignored;
            (void)argand_tree_dispatch(host->tree, &release, (ArgandByteView){0}, policy, &ignored);
        }
        host->held_count = 0;
    }
    if (drive && result == ARGAND_RESULT_OK &&
        (argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE || step.resized))
        result = argand_tree_publish(host->tree, host->size);
    if (result == ARGAND_RESULT_OK) {
        const ArgandFrame *frame = argand_tree_frame(host->tree);
        const bool paced = !drive && host->options.frame_interval_us && host->presented_once &&
                           now - host->last_present_time < host->options.frame_interval_us;
        host->mirror_skipped = paced;
        if (frame && !paced) {
            const gint64 begun = g_get_monotonic_time();
            const uint64_t cpu_begun = argand_gtk_host_cpu_us();
            result = present_frame(host, frame, &step);
            host->stats.present_us += (uint64_t)(g_get_monotonic_time() - begun);
            host->stats.present_cpu_us += argand_gtk_host_cpu_us() - cpu_begun;
            if (result == ARGAND_RESULT_OK) host->last_present_time = now;
        }
    }
    if (host->paint_failed) {
        host->paint_failed = false;
        if (host->area) gtk_widget_queue_draw(host->area);
        if (result == ARGAND_RESULT_OK) result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (drive && result == ARGAND_RESULT_OK) {
        /* A tick only for a frame to show: one pending, or an update due before the next frame could
         * be. A later one wakes the caller's loop through the deadline, and the window idles. */
        const ArgandDeadline next = argand_tree_next_update(host->tree);
        if (argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE || step.resized ||
            (next.scheduled && next.at <= now + idle_us(host)))
            request_tick(host);
    }
    {
        const ArgandFrame *frame = argand_tree_frame(host->tree);
        step.size = drive ? host->size : frame ? argand_frame_size(frame) : (ArgandCellSize){0, 0};
    }
    step.close_requested = host->close_requested;
    host->close_requested = false;
    if (host->options.close == ARGAND_GTK_CLOSE_WINDOW && step.close_requested) host->close_after = true;
    if (host->close_after && host->open) {
        host->close_after = false;
        const ArgandResult closed = close_window(host);
        step.closed = true;
        if (result == ARGAND_RESULT_OK) result = closed;
    }
    const bool destroy = host->destroy_after;
    host->busy = false;
    *out = step;
    if (destroy) {
        host->busy = true;
        if (host->open) (void)close_window(host);
        release_host(host);
    }
    return result;
}

/* ---- waiting --------------------------------------------------------- */

/* Prepare and query the default context for the descriptors and timeout
 * the window system needs. The context is only queried: nothing is
 * dispatched, and the next step runs what is ready. */
static gint query_context(ArgandGtkHost *host, GPollFD **fds, gint *timeout)
{
    *fds = NULL;
    *timeout = -1;
    GMainContext *context = host->context;
    if (!g_main_context_acquire(context)) return 0;
    gint priority = 0;
    (void)g_main_context_prepare(context, &priority);
    /* Every descriptor, whatever the priority of what is ready now: the
     * caller only waits, and the step runs the sources in their own order. */
    (void)priority;
    const gint count = g_main_context_query(context, G_MAXINT, timeout, NULL, 0);
    gint filled = 0;
    if (count > 0) {
        *fds = argand_gtk_host_alloc(host, (size_t)count * sizeof(GPollFD));
        if (*fds) {
            (void)g_main_context_query(context, G_MAXINT, timeout, *fds, count);
            filled = count;
        }
    }
    /* Whatever happened above, the context is given back: a thread that keeps it runs nothing in a later step. */
    g_main_context_release(context);
    return filled;
}

size_t argand_gtk_host_poll_fds(ArgandGtkHost *host, ArgandPollFd *fds, size_t capacity)
{
    if (!host || !host->open) return 0;
    GPollFD *polled;
    gint timeout;
    const gint count = query_context(host, &polled, &timeout);
    size_t n = 0;
    /* One record per descriptor, with the events of every source that waits on it. */
    for (gint i = 0; i < count; ++i) {
        bool first = true, read = false, write = false;
        for (gint j = 0; j < count; ++j) {
            if (polled[j].fd != polled[i].fd) continue;
            if (j < i) first = false;
            read = read || (polled[j].events & (G_IO_IN | G_IO_PRI)) != 0;
            write = write || (polled[j].events & G_IO_OUT) != 0;
        }
        if (!first) continue;
        if (n < capacity && fds) fds[n] = (ArgandPollFd){polled[i].fd, read, write};
        ++n;
    }
    argand_gtk_host_free(host, polled, (size_t)count * sizeof(GPollFD));
    return n;
}

bool argand_gtk_host_deadline(ArgandGtkHost *host, ArgandTimeUs now, ArgandTimeUs *out)
{
    if (!host || !host->open || !out) return false;
    bool any = false;
    ArgandTimeUs best = 0;
#define CONSIDER(at) do { const ArgandTimeUs t_ = (at); if (!any || t_ < best) { best = t_; any = true; } } while (0)
    const bool drive = host->options.mode == ARGAND_HOST_MODE_DRIVE;
    /* What a step has to do whatever the clock says: input to deliver, a close to report, events that were dropped,
     * a paint to retry, a held press or key to let go of, a window that something else destroyed. */
    if (host->queue_count || host->close_requested || host->dropped_events || host->paint_failed || host->resync || host->gone)
        CONSIDER(now);
    if (drive) {
        if (!host->sized) CONSIDER(now);
        else {
            const ArgandCellSize size = drive_size(host);
            if (size.columns != host->size.columns || size.rows != host->size.rows) CONSIDER(now);
        }
        /* The earliest a tick may run: when the frame clock has asked for
         * one, a minimum interval after the last; otherwise when the clock
         * has been silent long enough that the host goes on alone. */
        ArgandTimeUs floor_time = now;
        if (host->ticked_once)
            floor_time = host->ticked ? host->last_tick_time + host->options.frame_interval_us
                                      : host->last_tick_time + idle_us(host);
        if (floor_time < now) floor_time = now;
        const ArgandDeadline next = argand_tree_next_update(host->tree);
        if (argand_tree_pending(host->tree) != ARGAND_INVALIDATE_NONE) CONSIDER(floor_time);
        if (next.scheduled) CONSIDER(next.at > floor_time ? next.at : floor_time);
    } else if (host->mirror_skipped) {
        CONSIDER(host->last_present_time + host->options.frame_interval_us);
    }
    /* A read of the clipboard is finished by GDK on another thread (its pipe stream is not pollable), and a source
     * another thread attaches to a context nobody owns does not wake a loop that is waiting in poll: while a read is
     * pending the loop comes back soon on its own. */
    if (host->pastes) CONSIDER(now + PASTE_POLL_US);
    GPollFD *polled;
    gint timeout;
    const gint polled_count = query_context(host, &polled, &timeout);
    argand_gtk_host_free(host, polled, (size_t)polled_count * sizeof(GPollFD));
    if (timeout >= 0) CONSIDER(now + (ArgandTimeUs)timeout * 1000);
#undef CONSIDER
    if (any) *out = best;
    return any;
}

/* ---- paste ----------------------------------------------------------- */

/* A read of the clipboard that has not finished holds a GtkPasteRef. The read can outlive the host (a close
 * cancels it, and GTK reports that later), so the record holds a copy of the host's allocator and not the host:
 * the host clears `host` when it closes, and the read's end releases the record through the copy. */
ARGAND_DECLARE_ALIGNMENT(GtkPasteRef);

/* The read is over: whatever it was doing is let go of. */
static void paste_end(GtkPasteRef *ref)
{
    ArgandGtkHost *host = ref->host;
    if (host) {
        for (GtkPasteRef **link = &host->pastes; *link; link = &(*link)->next)
            if (*link == ref) {
                *link = ref->next;
                break;
            }
    }
    g_clear_object(&ref->stream);
    if (ref->bytes) g_byte_array_free(ref->bytes, TRUE);
    g_clear_object(&ref->cancel);
    const ArgandAllocator allocator = ref->allocator;
    argand_release(&allocator, ref, sizeof *ref, ARGAND_ALIGNMENT(GtkPasteRef));
}

/* The text is complete: queue it as a paste (the tree refuses it if it is not UTF-8, and counts that, as it
 * does for the decoder's). More than the limit is dropped and counted, as the decoder discards it. */
static void paste_deliver(ArgandGtkHost *host, const char *text, size_t length)
{
    if (length > host->options.paste_limit) {
        ++host->dropped_events;
        wake(host);
    } else if (length) {
        enqueue_text(host, ARGAND_EVENT_PASTE, text, length);
    }
}

/* The text, read a chunk at a time and no further than one byte past the limit: a clipboard with no end, or
 * one of many times the limit, costs no more than the limit. */
#define PASTE_CHUNK 65536

static void paste_read_more(GtkPasteRef *ref);

static void paste_chunk(GObject *source, GAsyncResult *result, gpointer data)
{
    GtkPasteRef *ref = data;
    GError *error = NULL;
    GBytes *chunk = g_input_stream_read_bytes_finish(G_INPUT_STREAM(source), result, &error);
    ArgandGtkHost *host = ref->host;
    if (!chunk || !host || !host->open) {
        if (error) g_error_free(error);
        if (chunk) g_bytes_unref(chunk);
        paste_end(ref);
        return;
    }
    gsize count = 0;
    const void *bytes = g_bytes_get_data(chunk, &count);
    if (!count) {                       /* the end of the text */
        paste_deliver(host, (const char *)ref->bytes->data, ref->bytes->len);
        g_bytes_unref(chunk);
        paste_end(ref);
        return;
    }
    g_byte_array_append(ref->bytes, bytes, (guint)count);
    g_bytes_unref(chunk);
    ref->progress = host->time;
    if (ref->bytes->len > host->options.paste_limit) {      /* more than will be delivered: stop reading */
        ++host->dropped_events;
        wake(host);
        paste_end(ref);
        return;
    }
    paste_read_more(ref);
}

static void paste_read_more(GtkPasteRef *ref)
{
    const size_t limit = ref->host->options.paste_limit, have = ref->bytes->len;
    const size_t room = limit - have;           /* at most the limit has been read: this is not negative */
    const gsize chunk = room >= PASTE_CHUNK ? PASTE_CHUNK : (gsize)room + 1;
    g_input_stream_read_bytes_async(ref->stream, chunk, G_PRIORITY_DEFAULT, ref->cancel, paste_chunk, ref);
}

static void paste_opened(GObject *source, GAsyncResult *result, gpointer data)
{
    GtkPasteRef *ref = data;
    GError *error = NULL;
    ref->stream = gdk_clipboard_read_finish(GDK_CLIPBOARD(source), result, NULL, &error);
    if (error) g_error_free(error);
    ArgandGtkHost *host = ref->host;
    if (!ref->stream || !host || !host->open) {
        paste_end(ref);
        return;
    }
    ref->bytes = g_byte_array_new();
    ref->progress = host->time;
    paste_read_more(ref);
}

ArgandResult argand_gtk_host_paste(ArgandGtkHost *host, ArgandGtkPasteSource source)
{
    if (!host || (source != ARGAND_GTK_PASTE_CLIPBOARD && source != ARGAND_GTK_PASTE_PRIMARY)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!host->open || !host->area) return ARGAND_RESULT_WRONG_PHASE;
    if (host->options.view_only) return ARGAND_RESULT_OK;
    GdkDisplay *display = gtk_widget_get_display(host->area);
    GdkClipboard *clipboard = source == ARGAND_GTK_PASTE_CLIPBOARD ? gdk_display_get_clipboard(display) : gdk_display_get_primary_clipboard(display);
    GtkPasteRef *ref = argand_allocate(&host->allocator, sizeof *ref, ARGAND_ALIGNMENT(GtkPasteRef));
    if (!ref) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(ref, 0, sizeof *ref);
    ref->host = host;
    ref->allocator = host->allocator;
    ref->next = host->pastes;
    host->pastes = ref;
    ref->cancel = g_cancellable_new();
    ref->progress = host->time;
    /* Text is what is offered as UTF-8, or as plain text that names no encoding (delivered as it is: the tree
     * refuses what is not UTF-8). Either is read as a stream, so the limit bounds what is read and a NUL is a
     * byte of the text whatever the selection's owner offers. UTF-8 is asked for when both are offered. */
    GdkContentFormats *formats = gdk_clipboard_get_formats(clipboard);
    const char *wanted[] = {NULL, NULL};
    if (gdk_content_formats_contain_mime_type(formats, "text/plain;charset=utf-8")) wanted[0] = "text/plain;charset=utf-8";
    else if (gdk_content_formats_contain_mime_type(formats, "text/plain")) wanted[0] = "text/plain";
    if (wanted[0]) gdk_clipboard_read_async(clipboard, wanted, G_PRIORITY_DEFAULT, ref->cancel, paste_opened, ref);
    else paste_end(ref);            /* not text: nothing is delivered */
    return ARGAND_RESULT_OK;
}

ArgandResult argand_gtk_host_present_stats(const ArgandGtkHost *host, ArgandGtkPresentStats *out)
{
    if (!host || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = host->stats;
    return ARGAND_RESULT_OK;
}
