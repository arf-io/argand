#ifndef ARGAND_INTERNAL_PRESENT_PICTURES_H
#define ARGAND_INTERNAL_PRESENT_PICTURES_H

#include "frame_internal.h"
#include "picture_write.h"
#include "present_internal.h"

/* The pictures a terminal has or is about to get. They are known by what they are and not by the numbers of one frame's
 * table, so the same picture is sent once, whichever frame shows it. */
/* The most in one image drawn at the cursor. iTerm2 takes 1,048,576 bytes in one sequence: so many pixels fit in, however
 * badly they pack. */
enum { IMAGE_PIXELS = 1 << 17 };

typedef enum SentState { PICTURE_WANTED, PICTURE_SENDING, PICTURE_SENT } SentState;
typedef struct SentPicture {
    uint64_t picture;              /* ArgandPictureInfo.id. */
    ArgandPictureLook look;
    ArgandCellSize box, cell;
    uint32_t frame;
    uint32_t id;                   /* Its number in the terminal, once it is on its way. */
    SentState state;
    uint32_t bytes;                /* What it takes there. */
    uint64_t used, sent;           /* The present that last showed or wanted it, and the order in which they arrived. */
} SentPicture;

/* For one number of a frame's table: its entry and the one that stands in for it, plus one, zero for none. */
typedef struct SenderNumber { uint32_t wanted, stands; } SenderNumber;

typedef struct ArgandPictureSender {
    ArgandAllocator allocator;
    ArgandTerminalPictures how;
    SentPicture *entries;
    size_t count, capacity;
    SenderNumber *numbers;         /* For the frame at hand. */
    size_t number_count, number_capacity;
    uint64_t presents, arrivals;
    uint64_t held;                 /* Bytes in the terminal. */
    uint32_t last_id;
    bool lost;                     /* What the terminal has is not known: take all back and begin again. */
    bool open;                     /* It may be in the middle of a control string. */
    bool changed;                  /* Cells show something else than before although their frame did not change. */
    bool waiting;                  /* There is more to send. */
    /* The one on its way. */
    size_t current;                /* Its entry plus one. */
    ArgandPicture *picture;        /* Held for its pixels, or: */
    ArgandRgba *copy;              /* the pixels of one frame of a moving picture, which keeps few of them. */
    ArgandImageView pixels;
    ArgandCellSize size;           /* Of the raster. */
    uint32_t row;
    ArgandRgba *strip;
    PngWriter *writer;
    ArgandAnsiBuffer file;         /* Written, and not yet sent. */
    bool begun;                    /* The first piece went out. */
    uint64_t pictures, bytes;      /* For the statistics. */
} ArgandPictureSender;

/* What the settings come to, with the stock values in: a way that these capabilities cannot go is characters. */
ArgandTerminalPictures argand_pictures_settled(ArgandTerminalCapabilities capabilities);

void argand_sender_init(ArgandPictureSender *sender, const ArgandAllocator *allocator);
void argand_sender_release(ArgandPictureSender *sender);
/* For the kitty protocol: any other way counts as characters here. Look at what the frame shows, send the next piece and take back what is too much. `out` gets it, for the terminal to
 * read before the cells of the frame. */
ArgandResult argand_sender_step(ArgandPictureSender *sender, ArgandTerminalPictures how, const ArgandFrame *frame, ArgandAnsiBuffer *out);
/* What stands in the terminal for a number of the frame's table: this picture, the frame of it that came before, or NULL,
 * and then the cell is a character. */
const SentPicture *argand_sender_shown(const ArgandPictureSender *sender, uint16_t number);
/* Take back everything. */
ArgandResult argand_sender_drop(ArgandPictureSender *sender, ArgandAnsiBuffer *out);

/* The same picture in the same way, whichever frame of it. */
bool argand_same_place(const SentPicture *a, const SentPicture *b);
/* Write at `at`, and return where it ends: text, text and a number, and bytes in 64 characters. */
char *argand_put_text(char *at, const char *text);
char *argand_put_key(char *at, const char *key, uint32_t value);
char *argand_put_base64(char *at, const char *bytes, size_t count);

/* The placeholder for one cell of a picture: returns its bytes, at most PLACEHOLDER_BYTES. */
enum { PLACEHOLDER_BYTES = 12, PLACEHOLDER_CELLS = 297 };
size_t argand_placeholder(uint32_t column, uint32_t row, char *out);

#endif
