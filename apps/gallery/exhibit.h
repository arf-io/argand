#ifndef ARGAND_GALLERY_EXHIBIT_H
#define ARGAND_GALLERY_EXHIBIT_H

#include "kit.h"

#include <argand/color_map.h>
#include <argand/scene.h>

/* An exhibit is a scene document: plain JSON commands over the SDK's stock
 * components, plus an optional feed that keeps it supplied with live data.
 * The same document plays in every language binding; only the feed is
 * rewritten (see apps/exhibits/<id>/). */
typedef struct Exhibit Exhibit;

/* How it is shown (look.h): what its pictures are drawn with, and the key of its colours, empty for as it was made. */
enum { LOOK_KEY = 32 };
typedef struct Look { ArgandGlyphStyle style; char colors[LOOK_KEY]; } Look;

enum { LANG_C, LANG_RUST, LANG_GO, LANG_PYTHON, LANG_TYPESCRIPT, LANG_WASM, LANG_COUNT };
extern const char *const language_names[LANG_COUNT];

typedef struct ExhibitSpec {
    const char *id, *title, *line, *medium;
    int story;
    const char *document;                       /* {"size", "timeUs", "steps": [...]} */
    void (*open)(Exhibit *exhibit);             /* register callbacks, allocate data */
    void (*feed)(Exhibit *exhibit, ArgandTimeUs now);
    void (*close)(Exhibit *exhibit);
    /* Optional: sees every event before the scene does (pointer positions
     * in the exhibit's cells); true keeps it from the scene. For the keys a
     * screen binds whatever element has the focus. */
    bool (*input)(Exhibit *exhibit, const ArgandEvent *event);
    /* Optional: Escape, which leaves the piece, is asked for here first;
     * true when the screen had something of its own to close. */
    bool (*back)(Exhibit *exhibit);
    const char *code[LANG_COUNT];               /* the feed in each language, for the sheet of source code */
    /* Featured exhibits are the ones the website's front page shows. Ours all
     * are, unless one says it is not. */
    bool not_featured;
} ExhibitSpec;

struct Exhibit {
    const ExhibitSpec *spec;
    ArgandScene *scene;
    const ArgandFrame *frame;
    ArgandCellSize size;
    ArgandTimeUs born, last_feed, moved;        /* moved: when the hall last advanced it */
    bool started, failed;
    char error[240];
    Look look;                                  /* for whoever hangs it; exhibit_show is what makes it so */
    ArgandColorMap *colors;                     /* what the scene is shown through, or NULL for as it was made */
    bool card;                                  /* the hall shows it as a small card and nobody has stepped in; a room that holds private
                                                   writing keeps it covered. Zero where no hall hangs it. */
    bool visited;                               /* somebody has stepped into it in a hall and is there */
    bool away;                                  /* another thread advances it (side.h); still is its last picture meanwhile */
    bool pictures;                              /* it has shown one, and those are for one thread (argand/picture.h): it is not given away */
    bool still_fresh;                           /* still shows what frame does */
    ArgandFrame *still;
    char *words;                                /* room for a command */
    double spent[3];                            /* milliseconds in the feed, the advance and the render, and how often */
    unsigned long advances;
    void *data;
};

size_t exhibit_count(void);
const ExhibitSpec *exhibit_spec(size_t index);

bool exhibit_open(Exhibit *exhibit, const ExhibitSpec *spec);
void exhibit_close(Exhibit *exhibit);
/* Run the feed, advance the scene's clock and render it at size. */
void exhibit_advance(Exhibit *exhibit, ArgandTimeUs now, ArgandCellSize size);
/* What to show of it: its frame, or its last picture while it is away. NULL before the first. */
const ArgandFrame *exhibit_shown(const Exhibit *exhibit);
/* A copy of its frame that outlives the next advance; NULL without one. The caller destroys it. */
ArgandFrame *exhibit_picture(const Exhibit *exhibit);
/* An event for the exhibit a component shows: true when it was used. Ctrl+C copies what is selected in the exhibit; with
 * nothing selected, and with Ctrl+Q, the program ends. */
bool exhibit_dispatch(Exhibit *exhibit, ArgandEventContext *context, const ArgandEvent *event);
/* Show the exhibit in other colours and characters. Every colour of the story it was made in becomes the same role of
 * the palette, and what lies between two of them follows both (argand_color_map_story); NULL is as it was made. Nothing in
 * the exhibit changes or knows. False, with everything as it was, without memory for it. */
bool exhibit_show(Exhibit *exhibit, const ArgandPagePalette *palette, ArgandGlyphStyle style);
/* One scene command, printf-style. False (and exhibit->error) when the scene refuses it. */
bool exhibit_command(Exhibit *exhibit, const char *format, ...);

/* Print what the exhibits closed so far have cost. */
void exhibit_profile(void);

#endif
