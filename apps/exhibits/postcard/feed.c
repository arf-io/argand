/* Wish You Were Here: three postcards. A photograph, a film and some pixel art are image files that lie in the document;
 * a key turns to the next card, which is one command to the picture and one to each line that is written beside it. */
#include "exhibit_embed.h"

#include <stdlib.h>

typedef struct Card { const char *kind, *view, *greeting, *message, *yours; } Card;

static const Card cards[] = {
    {"a photograph", "\"image\":\"harbour\",\"fit\":\"cover\",\"nearest\":false", "Dear terminal,",
     "The harbour is just as the brochure said, down to the last pixel. This time they let me bring a camera.",
     "Yours, a cell"},
    {"a film", "\"image\":\"lighthouse\",\"fit\":\"cover\",\"nearest\":false", "Dear terminal,",
     "The lamp goes round all night. It is twelve photographs in a row, and nobody has to turn a crank.",
     "Yours, wide awake"},
    {"pixel art", "\"image\":\"stamp\",\"fit\":\"contain\",\"nearest\":true", "Dear terminal,",
     "A stamp of 22 by 26 pixels, and each one is proud of its corners. Between its teeth you see the card.",
     "Yours, unsmoothed"},
};
enum { CARDS = sizeof cards / sizeof *cards };

typedef struct Post { int shown, wanted; uint32_t columns; } Post;

static void open(Exhibit *exhibit) { exhibit->data = calloc(1, sizeof(Post)); if (exhibit->data) ((Post *)exhibit->data)->shown = -1; }
static void close_post(Exhibit *exhibit) { free(exhibit->data); exhibit->data = NULL; }

/* A quarter of the card is for writing, and the stamp leaves room for the greeting's longest word. */
static void lay(Exhibit *exhibit, uint32_t columns)
{
    enum { LEAST = 16, MOST = 28, STAMP = 11, WORD = 9 };
    const unsigned quarter = (columns - 8) / 4 + 3, writing = quarter < LEAST ? LEAST : quarter > MOST ? MOST : quarter;
    const unsigned beside = writing - 1 - STAMP, greeting = beside < WORD ? WORD : beside, stamp = writing - 1 - greeting;
    exhibit_command(exhibit, "[{\"op\":\"box\",\"id\":\"sides\",\"items\":[{\"growColumns\":true,\"growRows\":true},"
                    "{\"growRows\":true,\"columns\":{\"min\":%u,\"max\":%u,\"bounded\":true}}]},"
                    "{\"op\":\"box\",\"id\":\"top\",\"items\":[{\"growColumns\":true,\"growRows\":true},"
                    "{\"growRows\":true,\"columns\":{\"min\":%u,\"max\":%u,\"bounded\":true}}]},"
                    "{\"op\":\"text-effect\",\"id\":\"greeting\",\"layout\":{\"wrap\":\"word\",\"columns\":{\"max\":%u,\"bounded\":true}}},"
                    "{\"op\":\"text-effect\",\"id\":\"message\",\"layout\":{\"wrap\":\"word\",\"columns\":{\"max\":%u,\"bounded\":true}}}]",
                    writing, writing, stamp, stamp, greeting, writing);
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Post *post = exhibit->data;
    if (!post) return;
    if (post->columns != exhibit->size.columns) lay(exhibit, post->columns = exhibit->size.columns);
    if (post->wanted == post->shown) return;
    const Card *card = &cards[post->wanted];
    /* The first card is written while the piece opens; the others as soon as they are turned to. */
    const unsigned long long at = post->shown < 0 ? 400000 : now;
    post->shown = post->wanted;
    exhibit_command(exhibit, "[{\"op\":\"image-view\",\"id\":\"view\",%s,\"startUs\":%llu},"
                    "{\"op\":\"label\",\"id\":\"which\",\"text\":\"%s  %d/%d\"},"
                    "{\"op\":\"text-effect\",\"id\":\"greeting\",\"text\":\"%s\",\"startUs\":%llu},"
                    "{\"op\":\"text-effect\",\"id\":\"message\",\"text\":\"%s\",\"startUs\":%llu},"
                    "{\"op\":\"text-effect\",\"id\":\"yours\",\"text\":\"%s\",\"startUs\":%llu}]",
                    card->view, (unsigned long long)now, card->kind, post->shown + 1, (int)CARDS, card->greeting, at, card->message, at + 350000,
                    card->yours, at + 3400000);
}

static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Post *post = exhibit->data;
    uint32_t key;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && event->data.pointer.button == ARGAND_BUTTON_PRIMARY) key = ' ';
    else if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE &&
             !(event->data.key.modifiers & ~(uint32_t)(ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK))) key = event->data.key.key;
    else return false;
    if (!post) return false;
    if (key == ' ' || key == ARGAND_KEY_ENTER || key == ARGAND_KEY_RIGHT) post->wanted = (post->wanted + 1) % CARDS;
    else if (key == ARGAND_KEY_LEFT) post->wanted = (post->wanted + CARDS - 1) % CARDS;
    else return false;
    return true;
}

const ExhibitSpec exhibit_postcard = {
    .id = "postcard", .title = "WISH YOU WERE HERE",
    .line = "A photograph, a film and a stamp, straight from their files. Where your terminal shows pixels they are pixels.",
    .medium = "image-view \xc2\xb7 image \xc2\xb7 text-effect \xc2\xb7 box",
    .story = ARGAND_KIT_STORY_DUSK, .document = doc_postcard, .open = open, .feed = feed, .close = close_post, .input = input,
    .code = EXHIBIT_SOURCES_postcard,
};
