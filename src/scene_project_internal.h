#ifndef ARGAND_INTERNAL_SCENE_PROJECT_H
#define ARGAND_INTERNAL_SCENE_PROJECT_H

#include <argand/scene_project.h>

#include "heap_internal.h"
#include "scene_internal.h"

/* The most that one project may have (docs/PROJECTS.md). */
enum {
    PROJECT_SCREENS = 24, PROJECT_FIELDS = 256, PROJECT_MOVES = 128, PROJECT_SOURCES = 16, PROJECT_RULES = 128,
    PROJECT_TEXT = 4093, PROJECT_ROWS = 1000, PROJECT_COLUMNS = 32, PROJECT_TABLE = 256 * 1024, PROJECT_NUMBERS = 4096,
    PROJECT_VALUE_NUMBERS = 120,   /* A longer list is no value of a scene (ARGAND_DATA_PAYLOAD_TOKENS), but goes to parts as a table does. */
    PROJECT_CHOICES = 256, PROJECT_TAKES = 256, PROJECT_BACK = 32, PROJECT_GIVEN = 4096, PROJECT_ANSWER = 1024 * 1024, PROJECT_RECORDING = 256 * 1024,
    PROJECT_ID = 64, PROJECT_PATH = 96, PROJECT_NONE = -1, PROJECT_ANY = -2
};

typedef enum FieldKind { FIELD_NUMBER, FIELD_TEXT, FIELD_YES_NO, FIELD_ONE_OF, FIELD_NUMBERS, FIELD_TABLE } FieldKind;
/* How mock data moves a field (section 11 of the design), and the awkward cases, in the order of their names. */
typedef enum MockMoves { MOVES_STEADY, MOVES_WANDERS, MOVES_WAVES, MOVES_STEPS, MOVES_RECORDED, MOVES_LIKE_RECORDED } MockMoves;
typedef enum MockCase {
    CASE_EVERYDAY, CASE_EMPTY, CASE_ONE, CASE_LONG, CASE_WIDE, CASE_MISSING, CASE_LATE, CASE_HUGE, CASE_BELOW_ZERO, CASE_ERROR,
    CASE_BURST, CASE_COUNT
} MockCase;
extern const char *const scene_project_cases[CASE_COUNT];
typedef struct MockTake { ArgandTimeUs at; char *text; } MockTake; /* One value of a recording, as JSON. */
typedef struct Mock {
    bool covers;                   /* Mock data sets the field while it is on. */
    MockMoves moves;
    double wild, low, high;        /* From calm to wild, 0 to 1; and between what a number stays. */
    uint64_t every, length;        /* Between two values; and of the recording. */
    MockTake *takes;
    size_t take_count;
    int64_t step;                  /* The last that was put in, -1 for none, */
    int known;                     /* and whether it was said to be known, -1 for neither. */
    char *under;                   /* What the program set, there again when mock data goes off, NULL for the first value; */
    int under_known;               /* and whether that was known. */
} Mock;

typedef enum FieldBy { BY_CONNECTION, BY_SCREENS, BY_PROGRAM, BY_WORKED_OUT } FieldBy;

/* A shared field. Its value lives in the store's scene, but for one that is big, which is only here. */
typedef struct Field {
    char id[PROJECT_ID];
    FieldKind kind;
    FieldBy by;
    bool big;                      /* A table, or a long list of numbers. */
    double low, high;
    bool beyond;                   /* What a source sends may lie beyond them. */
    int decimals;                  /* -1 when the document does not say. */
    uint32_t longest;              /* Bytes of a text, numbers of a list, rows of a table. */
    char **choices;
    size_t choice_count;
    char **columns;                /* Their names, and what is in them. */
    FieldKind *column_kinds;
    size_t column_count;
    char *first;                   /* What it starts from, as JSON, */
    char *text;                    /* and its value, as the store writes it. */
    bool known;
    uint64_t turn, known_turn;     /* Of the project, when text and known last changed; never zero. */
    char *next;                    /* The value that waits to be put in: JSON, NULL for none. */
    int next_known;                /* Known (1) or missing (0) is what waits to be said of it; -1 for nothing. */
    char *is_text;                 /* Worked out by this, as the document has it, */
    ArgandExpression *is;          /* and compiled against the store. */
    uint64_t needs[PROJECT_FIELDS / 64]; /* The fields it is worked out from. */
    uint64_t after[PROJECT_FIELDS / 64]; /* Those it only asks after: whether they are known. */
    Mock mock;
} Field;

/* Something of the shared data on a screen. */
typedef enum UseWhat { USE_VALUE, USE_KNOWN, USE_STATE, USE_AGE, USE_WHY } UseWhat;
typedef struct Use {
    char path[PROJECT_PATH];
    UseWhat what;
    int of;                        /* The field, or for the last three the source. */
    uint64_t turn;                 /* Of what the screen has. */
    char *had;                     /* What it has, as JSON. */
} Use;
/* A big field that a part shows: one of the part's fields takes it, or one column of it. */
typedef enum ShowsAs { SHOWS_ROWS, SHOWS_TEXTS, SHOWS_NUMBERS, SHOWS_POINTS } ShowsAs;
typedef struct Shows { int field, column; ShowsAs as; char *part, *into; uint64_t turn; } Shows;

typedef struct Screen {
    char id[PROJECT_ID];
    ArgandScene *scene;
    char *commands, *live;         /* As the document has them, for a screen that starts anew; live NULL for none. */
    ArgandSceneFeeds *feeds;       /* What runs its live data. */
    bool anew, visited;
    Use *uses;
    size_t use_count;
    Shows *shows;
    size_t show_count;
    uint64_t commits;              /* The scene's, when its values were last read. */
    ArgandTimeUs clock;            /* How long it was in view. */
} Screen;

typedef struct Way { bool reversed, given; ArgandMoveLook look; } Way; /* Neither, or a length of zero: at once. */
typedef struct Move {
    char id[PROJECT_ID];
    int from, to;                  /* PROJECT_ANY from any screen; PROJECT_NONE to go back. */
    ArgandMoveLook look;
    Way back;
    int anew;                      /* Whether the screen it goes to starts anew: yes, no, or -1 as the screen says. */
} Move;

typedef enum SourceState { SOURCE_WAITING, SOURCE_LIVE, SOURCE_LATE, SOURCE_FAILED, SOURCE_MOCK } SourceState;
typedef enum SourceReads { READS_JSON, READS_LINES, READS_TEXT, READS_CSV } SourceReads;
typedef struct Take { char *from; int to; char **each; size_t each_count; } Take; /* each: where in an item its columns are. */
typedef struct Source {
    char id[PROJECT_ID];
    SourceReads reads;
    bool header;                   /* The first row of a CSV names the columns. */
    bool webhook;                  /* Others call this one: rules hear of that too. */
    uint64_t every;                /* How often it should come, 0 when that is not known. */
    Take *takes;
    size_t take_count;
    SourceState state;
    bool arrived;                  /* Ever. */
    ArgandTimeUs last;             /* When it last did. */
    int64_t mock_step;             /* Of mock data, -1 for none. */
    char *said[3];                 /* Its state, age and why, as JSON, */
    uint64_t turns[3];             /* and when each last changed. */
    bool changed;                  /* The store has not heard of it. */
} Source;

typedef struct Said { char *name, *payload; int screen; double value; ArgandTimeUs at; } Said;
typedef struct Given { char *name, *payload; double value; } Given;
typedef struct ScriptLine ScriptLine;
typedef struct Step { int screen, move; } Step; /* Where the person came from, and by which move: PROJECT_NONE for none. */

struct ArgandSceneProject {
    ArgandAllocator allocator;
    ArgandSceneProjectOptions options;
    char error[SCENE_ERROR_BYTES];
    ArgandCellSize size, cell;     /* cell: the pixels of one, as the host said. */
    ArgandSceneFeedOptions wall;   /* What a clock shows at time zero. */
    ArgandScene *store;
    uint64_t store_commits;
    bool waits;                    /* Something is to be put into the store, */
    bool starting;                 /* and is how things stand, so that no rule fires for it. */
    Screen screens[PROJECT_SCREENS];
    size_t screen_count;
    Field *fields;                 /* PROJECT_FIELDS of them. */
    size_t field_count;
    int order[PROJECT_FIELDS];     /* The worked-out ones, each after those it needs. */
    size_t order_count;
    Move *moves;
    size_t move_count;
    Source sources[PROJECT_SOURCES];
    size_t source_count;
    int opens, screen;
    uint32_t pressed;              /* The buttons that the screen in view knows to be held, */
    uint32_t astray;               /* and those it does not know of: held since another screen, or since a transition. */
    ArgandPointerId pointer;       /* They are of this pointer. */
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    uint64_t turn;
    bool mock_on;                  /* Mock data sets the fields, and nothing from outside does. */
    MockCase mock_case, mock_said_case; /* The case, and the one the document says. */
    uint32_t mock_seed, mock_said_seed;
    uint64_t mock_every;
    ArgandJsonWriter *out, *value; /* What is sent or worked out, and one value. */

    Given *given;                  /* From the host, waiting for the next frame. */
    size_t given_count, given_capacity;
    char asked[3][PROJECT_ID];     /* The first move asked for by the screen, by the rules for any screen, by the host. */
    Said *said;                    /* A ring of options.events. */
    size_t said_first, said_count;
    uint64_t dropped;
    Said told;                     /* The event the host holds. */
    Step back[PROJECT_BACK];
    size_t back_count;

    ScriptLine *script;            /* The events file, */
    char *script_text;             /* what its lines point into, */
    size_t script_count, script_next; /* and the first of them that is still to come. */
    uint32_t script_buttons;       /* What it holds down. */
    bool begun;                    /* There was a frame. */

    bool moving, falling;          /* falling: the screen that left is on top, and goes. */
    int by;                        /* The move under way. */
    ArgandMoveLook look;
    ArgandTimeUs since;
    double from;                   /* Its share of the way then. */
    ArgandFrame *held, *canvas;    /* The screen that left, and what is shown on the way. */
    double drawn;                  /* The share canvas shows, negative for none. */
    const ArgandFrame *shown;      /* What the host was last given, */
    uint64_t shown_damage;         /* which generation of its tree that was, */
    uint64_t generation;           /* and the count of frames that differ. */
    int shown_screen;              /* PROJECT_NONE for canvas, PROJECT_ANY for one that is gone. */
};

/* scene_project.c */
ArgandResult scene_project_fail(ArgandSceneProject *p, ArgandResult r, const char *where, const char *why);
void scene_project_note(ArgandSceneProject *p, const char *where, const char *why);
int scene_project_find_screen(const ArgandSceneProject *p, const char *id);
int scene_project_find_field(const ArgandSceneProject *p, const char *id);
/* With the fewest digits that say it. */
void scene_project_put_number(ArgandJsonWriter *w, double value);
/* What of the shared data a path names; false when it names nothing. */
bool scene_project_use_of(const ArgandSceneProject *p, const char *path, Use *u);
int scene_project_find_source(const ArgandSceneProject *p, const char *id);
/* An event for the rules, in the next frame. */
ArgandResult scene_project_give(ArgandSceneProject *p, const char *name, double value, ArgandByteView payload);
char *scene_project_copy(const ArgandSceneProject *p, ArgandByteView text);
/* The screen's scene, made from its commands; the one before is destroyed when that succeeds. */
ArgandResult scene_project_build(ArgandSceneProject *p, Screen *screen);

/* The store: made, given the shared data, and set going once it has the rules for any screen. */
ArgandResult scene_project_store_make(ArgandSceneProject *p);
ArgandResult scene_project_store_begin(ArgandSceneProject *p);
ArgandResult scene_project_store_start(ArgandSceneProject *p);

/* scene_project_read.c: the document. */
ArgandResult scene_project_read(ArgandSceneProject *p, ArgandByteView document);

/* scene_project_data.c: the shared fields. */
/* A value of a document as the field may hold it, as JSON on the project's allocator. fit: what is too long is cut and what
 * is beyond the limits is brought to them, and a text that is a number is one, as for what a source sent; else refused. */
ArgandResult scene_project_value(ArgandSceneProject *p, const Field *f, const ArgandJson *j, uint32_t at, bool fit, char **out, const char **why);
/* Put what waits into the store, work out what follows from it, and read back what changed. */
ArgandResult scene_project_store_put(ArgandSceneProject *p);
ArgandResult scene_project_store_read(ArgandSceneProject *p);
/* Events for the rules of a scene, those that no rule waits for passed over. One that is refused is noted. */
ArgandResult scene_project_events(ArgandSceneProject *p, ArgandScene *scene, const SceneGiven *events, size_t count);
/* Give a screen what it uses and does not have, and then events; arriving: what is written is what it starts from. */
ArgandResult scene_project_screen_put(ArgandSceneProject *p, Screen *screen, bool arriving, const SceneGiven *events, size_t count);
/* Take what a screen wrote; it is put into the store with the rest that waits. */
ArgandResult scene_project_screen_take(ArgandSceneProject *p, Screen *screen);
/* The commands that define what a screen uses, or all of the shared data for the store (screen NULL), as an array. */
ArgandResult scene_project_define(ArgandSceneProject *p, const Screen *screen, ArgandJsonWriter *out);
/* Compile what is worked out, and put it in order. */
ArgandResult scene_project_work_out(ArgandSceneProject *p);
void scene_project_field_clear(ArgandSceneProject *p, Field *f);

/* scene_project_source.c */
/* Whether a source is live, and why not (NULL for no reason). */
ArgandResult scene_project_source_say(ArgandSceneProject *p, Source *s, SourceState state, const char *why);
/* Which of them are late, and how old what they sent is. */
ArgandResult scene_project_sources_age(ArgandSceneProject *p);
void scene_project_source_clear(ArgandSceneProject *p, Source *s);

/* As if nothing had come from it. */
ArgandResult scene_project_source_forget(ArgandSceneProject *p, Source *s);
ArgandResult scene_project_source_arrived(ArgandSceneProject *p, const Source *s);
ArgandResult scene_project_source_fault(ArgandSceneProject *p, Source *s, const char *why);

/* scene_project_mock.c: what mock data has to say in this frame; nothing while it is off. */
ArgandResult scene_project_mock_run(ArgandSceneProject *p);
void scene_project_mock_anew(ArgandSceneProject *p);
bool scene_project_mock_covers(const ArgandSceneProject *p);     /* There is something to make up. */

/* scene_project_script.c: what the events file has up to now, as far as a dump that nobody took. */
ArgandResult scene_project_script_run(ArgandSceneProject *p, ArgandTimeUs now);
void scene_project_script_clear(ArgandSceneProject *p);

#endif
