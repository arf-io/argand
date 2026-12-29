#ifndef ARGAND_GTK_HOST_INTERNAL_H
#define ARGAND_GTK_HOST_INTERNAL_H

#include <argand/gtk_host.h>

#include <gtk/gtk.h>

#include "allocator.h"
#include "host_points.h"

/* The defaults a zero option stands for: one place, so the header, the code
 * that sizes the window and the code that draws it cannot disagree. */
#define ARGAND_GTK_DEFAULT_COLUMNS 80
#define ARGAND_GTK_DEFAULT_ROWS 24
#define ARGAND_GTK_DEFAULT_CELL_W 9
#define ARGAND_GTK_DEFAULT_CELL_H 19
#define ARGAND_GTK_DEFAULT_FONT_PX 14
#define ARGAND_GTK_DEFAULT_PASTE_LIMIT ((size_t)1 << 20)
/* The largest paste_limit: a larger one is taken as this. What is read is held in one array before it is
 * delivered, and the array counts its bytes in 32 bits. */
#define ARGAND_GTK_MAX_PASTE_LIMIT ((size_t)1 << 30)
/* The largest grid asked for at open (a window of any size can still be resized larger by the user), and the
 * largest wheel_scale in magnitude. */
#define ARGAND_GTK_MAX_CELLS ((size_t)1 << 24)
#define ARGAND_GTK_MAX_WHEEL_SCALE 1e6

/* One cell as the window shows it: colours already flattened over the
 * matte, the glyph as a slice of the host's glyph storage. */
typedef struct GtkCell {
    uint32_t fg, bg;            /* 0xRRGGBB */
    uint32_t scalar;            /* the glyph's first scalar */
    uint32_t glyph_offset, glyph_length;
    uint8_t columns;            /* the glyph's footprint on its lead */
    uint8_t letters;            /* how it looks, ARGAND_LETTERS_ bits */
    bool lead, cluster;         /* cluster: more than one scalar */
} GtkCell;

/* A read of the clipboard that has not finished. It can outlive the host, so it holds a copy of the host's
 * allocator and not the host: the host clears `host` when it closes, and the read's end releases the record. */
typedef struct GtkPasteRef GtkPasteRef;
struct GtkPasteRef {
    struct ArgandGtkHost *host;
    GtkPasteRef *next;
    ArgandAllocator allocator;
    GCancellable *cancel;       /* this read's own: a read that stalls is given up alone */
    GInputStream *stream;       /* the text, read a chunk at a time */
    GByteArray *bytes;          /* what has been read */
    ArgandTimeUs progress;      /* the host's time when the read last brought something */
};

/* A key the tree has seen pressed, while key releases are wanted: the hardware keycode that identifies it and the
 * key that was delivered. */
typedef struct GtkHeldKey {
    uint32_t code, key;
} GtkHeldKey;

/* What the window system says of a pointer or a touch, in the drawing's coordinates. */
typedef struct GtkSeen {
    double x, y, pressure;
    GdkInputSource source;
    GdkModifierType state;
    bool touch;                 /* a touch, also where it stands for the mouse */
} GtkSeen;

typedef struct GtkQueued {
    ArgandEvent event;
    char text[8];
    uint8_t length;
    bool finger;                /* of a touch, not of a mouse */
    bool cancel_focus;          /* an internal request: cancel the held pointers, or the finger the event names */
    char *payload;              /* text or paste too long for text[]: the host's allocation, freed when the event is */
    size_t payload_length;
} GtkQueued;

struct ArgandGtkHost {
    ArgandAllocator allocator;
    ArgandTree *tree;
    ArgandGtkHostOptions options;  /* strings are owned copies */
    char *title, *font_family;
    GMainContext *context;
    GtkWidget *window, *area;
    GtkWidget *held_area;       /* the host's own reference on `area`, kept until the window is gone */
    GtkEventController *key, *click, *motion, *scroll;
    guint tick_id;
    bool open, busy, close_after, destroy_after;
    bool ticked, ticked_once, shown, mirror_skipped;
    ArgandTimeUs last_tick_time;
    bool sized;
    ArgandCellSize size;        /* DRIVE: the size published */
    ArgandTimeUs time, last_present_time;
    bool presented_once;
    uint64_t generation;        /* the tree generation the window's cells show; 0 unknown */

    /* The cells the window draws, and the glyph bytes they point into. */
    GtkCell *cells, *scratch;
    char *glyphs, *scratch_glyphs;
    size_t cell_capacity, glyph_capacity, scratch_glyph_capacity, glyph_count;
    uint32_t columns, rows;
    uint32_t matte;

    GtkQueued *queue;
    size_t queue_capacity, queue_head, queue_count;
    size_t dropped_events;      /* queue overflow since the last step */
    bool close_requested;

    GtkIMContext *im;           /* dead keys, compose sequences, other scripts */
    bool in_filter, commit_matched;
    char filter_text[8];        /* what the key being filtered would type by itself */
    uint8_t filter_length;
    GtkHeldKey *held;           /* keys delivered as pressed, while key releases are wanted */
    size_t held_count, held_capacity;
    guint paste_sym;            /* the key of a paste chord whose release the application never sees */
    bool swallow_middle;
    GtkPasteRef *pastes;        /* reads of the clipboard that have not finished */
    GtkEventController *legacy;
    bool gone;                  /* something else destroyed the window */
    bool paint_failed;          /* a paint could not allocate */
    bool resync;                /* an ending event could not be kept: cancel what is held */

    ArgandHostPoints points;    /* the window's pointer, and the fingers that are down (options.fingers) */
    double px, py;              /* where the pointer was last seen, for the wheel */
    bool pointer_seen;
    double wheel_x, wheel_y;    /* smooth scroll not yet a whole step */

    /* The drawing's geometry as of the last draw, for mapping the pointer. */
    int width, height;
    double scale, origin_x, origin_y, cell_w, cell_h;

    /* The picture of the frame: a texture for each row of cells, drawn again only when the
     * row changed (or the window did), and shown unchanged by every other paint. */
    GdkTexture **bands;
    uint32_t band_count;
    int texture_width, texture_height, texture_scale;
    bool *dirty;                /* per row of cells, since its band was drawn */
    size_t dirty_capacity;
    bool stale_all;

    GHashTable *layouts;
    int layout_units;           /* the pixel size of the cached layouts, in Pango units */
    double layout_device_scale; /* and the device scale they were made at */

    ArgandGtkPresentStats stats;
};

/* Memory the host owns, from the caller's allocator (zeroed). */
void *argand_gtk_host_alloc(ArgandGtkHost *host, size_t bytes);
void argand_gtk_host_free(ArgandGtkHost *host, void *memory, size_t bytes);
/* Processor time of the calling thread in microseconds; monotonic wall time where the platform has none. */
uint64_t argand_gtk_host_cpu_us(void);
/* Room for this many rows of dirty flags. */
bool argand_gtk_host_reserve_rows(ArgandGtkHost *host, size_t rows);

/* The drawing of a frame (gtk_host_paint.c): a widget that shows the host's
 * frame as a texture, and the host's cleanup of what it drew. */
GtkWidget *argand_gtk_surface_new(ArgandGtkHost *host);
void argand_gtk_surface_detach(GtkWidget *surface);
void argand_gtk_host_paint_free(ArgandGtkHost *host);
void argand_gtk_host_resized(ArgandGtkHost *host);
/* A paint could not allocate: the next step reports it and the window is asked to draw again. Wakes the caller's loop. */
void argand_gtk_host_paint_failed(ArgandGtkHost *host);

/* A finger did something on the window. False: it is nobody's. Here for the tests, which have no touch screen. */
bool argand_gtk_host_touch(ArgandGtkHost *host, const ArgandHostTouch *touch, GtkSeen seen);

#endif
