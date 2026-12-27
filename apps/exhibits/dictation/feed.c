/* Dictation: three letters arrive a few characters at a time, as an answer does that is still being thought of. On the
 * left what comes, marks and all; on the right the same text, read. Both get all of it so far, and read only what is
 * new. A letter may be cut anywhere, also within a mark, and is never seen half dressed. */
#include "exhibit_embed.h"

#include <stdlib.h>
#include <string.h>

static const char *const letters[] = {
    "# Soup for *nine*\n"
    "\n"
    "Dear neighbour, you asked for the recipe. It is **not** a secret, it is only `long`.\n"
    "\n"
    "1. Bring the water to the boil.\n"
    "2. Put in the stone. Any stone will do, but a round one is easier to eat around.\n"
    "3. Wait until somebody says that it lacks something, and let them bring it:\n"
    "   - [x] carrots, from the otter\n"
    "   - [x] salt, from the sea\n"
    "   - [ ] a bone, from the dog, who is still thinking about it\n"
    "\n"
    "> Take the stone out before you serve.\n"
    "> We only have the one.\n"
    "\n"
    "| Guest | Spoons | Will bring |\n"
    "|:------|-------:|:-----------|\n"
    "| Otter | 2 | carrots, and an opinion on carrots |\n"
    "| Heron | 1 | patience |\n"
    "| Moth | 0.5 | a lamp, and will not leave it |\n"
    "\n"
    "Come at seven. ~~Bring a chair.~~ Bring two chairs.\n",

    "## A bug report, from a duck\n"
    "\n"
    "The pond counts me **twice**. I have looked into it, by which I mean the pond.\n"
    "\n"
    "```c\n"
    "/* Counts what floats. */\n"
    "static int ducks(const Pond *pond)\n"
    "{\n"
    "    int seen = 0;\n"
    "    for (int i = 0; i < pond->floating; ++i)\n"
    "        seen += quacks(pond, i);   // who, me?\n"
    "    return seen;\n"
    "}\n"
    "```\n"
    "\n"
    "*To reproduce:*\n"
    "\n"
    "1. Be a duck.\n"
    "2. Land.\n"
    "3. Look down.\n"
    "\n"
    "Expected: `1`. Got: `2`, and company. I attach a patch in the language of the pond:\n"
    "\n"
    "```sh\n"
    "for d in pond/*; do\n"
    "    [ \"$d\" = \"$me\" ] || echo \"not a duck: $d\"   # sorry\n"
    "done\n"
    "```\n"
    "\n"
    "Please do not fix it before Sunday. It is nice to have somebody to talk to.\n",

    "Lighthouse, third night\n"
    "=======================\n"
    "\n"
    "The lamp is **well**. The keeper is *well enough*. The log says:\n"
    "\n"
    "| Hour | Sea | Light |\n"
    "|:----:|:----|------:|\n"
    "| 21 | flat | 12 turns |\n"
    "| 00 | **rude** | 12 turns |\n"
    "| 03 | sorry about before | 12 turns |\n"
    "\n"
    "Things that can be seen from up here, in the order of how often they wave back:\n"
    "\n"
    "- the ferry\n"
    "- the other lighthouse\n"
    "  - which is [on the map](https://www.openstreetmap.org/) and nowhere else, I begin to think\n"
    "- the moon\n"
    "\n"
    "---\n"
    "\n"
    "P.S. Somebody has written this with a machine that shows each word before it is finished. "
    "I find that rather brave. I always wait with a word until I am sure that it \xe2\x80\xa6\n",
};
enum { LETTERS = sizeof letters / sizeof *letters };

typedef struct Desk {
    int shown, wanted;
    size_t count, length;       /* of the letter that comes */
    ArgandTimeUs next;
    uint32_t dice;
    int64_t up;                 /* rows that the reader went up from the end */
    bool all, moved;
    uint32_t columns;
} Desk;

static void open(Exhibit *exhibit) { exhibit->data = calloc(1, sizeof(Desk)); if (exhibit->data) ((Desk *)exhibit->data)->shown = -1; }
static void close_desk(Exhibit *exhibit) { free(exhibit->data); exhibit->data = NULL; }

/* The text so far as a JSON string's inside. */
static void quote(const char *text, size_t count, char *out)
{
    for (size_t i = 0; i < count; ++i) {
        if (text[i] == '\n') *out++ = '\\', *out++ = 'n';
        else {
            if (text[i] == '"' || text[i] == '\\') *out++ = '\\';
            *out++ = text[i];
        }
    }
    *out = 0;
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    Desk *desk = exhibit->data;
    if (!desk) return;
    if (desk->columns != exhibit->size.columns) {
        /* Two fifths are for what comes. */
        const unsigned room = desk->columns = exhibit->size.columns, left = room > 172 ? 66 : (room - 4) * 2 / 5;
        exhibit_command(exhibit, "{\"op\":\"box\",\"id\":\"body\",\"items\":[{\"growRows\":true,\"columns\":{\"min\":%u,\"max\":%u,\"bounded\":true}},"
                        "{\"growColumns\":true,\"growRows\":true}]}", left, left);
    }
    if (desk->wanted != desk->shown) {
        desk->shown = desk->wanted;
        desk->count = 0;
        desk->length = strlen(letters[desk->shown]);
        desk->next = now + 300000;
        desk->dice = 7u + (uint32_t)desk->shown;
        desk->all = false;
        desk->moved = true;
        desk->up = 0;
        exhibit_command(exhibit, "{\"op\":\"label\",\"id\":\"which\",\"text\":\"letter %d/%d\"}", desk->shown + 1, (int)LETTERS);
    }
    const char *letter = letters[desk->shown];
    const size_t before = desk->count;
    /* A few characters, then a moment, and a longer one at the end of a line. */
    while (desk->count < desk->length && (desk->all || desk->next <= now)) {
        desk->dice = desk->dice * 1664525u + 1013904223u;
        for (uint32_t more = 1 + (desk->dice >> 16) % 6; more && desk->count < desk->length; --more) ++desk->count;
        while (desk->count < desk->length && ((unsigned char)letter[desk->count] & 0xc0) == 0x80) ++desk->count;
        desk->next += 16000 + (desk->dice >> 8) % 44000 + (letter[desk->count - 1] == '\n' ? 120000 : 0);
    }
    if (desk->count != before || desk->moved) {
        static char words[2][8192];
        quote(letter, desk->count, words[0]);
        exhibit_command(exhibit, "[{\"op\":\"label\",\"id\":\"comes\",\"text\":\"%s\"},{\"op\":\"markdown\",\"id\":\"reads\",\"text\":\"%s\",\"open\":%s}]",
                        words[0], words[0], desk->count < desk->length ? "true" : "false");
        /* Both follow their ends, until the reader goes up. */
        const unsigned end = 100000u;
        exhibit_command(exhibit, "[{\"op\":\"viewport\",\"id\":\"left\",\"requested\":{\"rows\":%u}},{\"op\":\"viewport\",\"id\":\"right\",\"requested\":{\"rows\":%u}}]",
                        end, desk->up ? (unsigned)(desk->up - 1) : end);
        desk->moved = false;
    }
}

static bool input(Exhibit *exhibit, const ArgandEvent *event)
{
    Desk *desk = exhibit->data;
    uint32_t key;
    if (!desk || desk->shown < 0) return false;
    if (event->kind == ARGAND_EVENT_POINTER_DOWN && event->data.pointer.button == ARGAND_BUTTON_PRIMARY) key = ' ';
    else if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE &&
             !(event->data.key.modifiers & ~(uint32_t)(ARGAND_MOD_CAPS_LOCK | ARGAND_MOD_NUM_LOCK))) key = event->data.key.key;
    else return false;
    if (key == ' ' && desk->count < desk->length) desk->all = true;
    else if (key == ' ' || key == ARGAND_KEY_RIGHT) desk->wanted = (desk->shown + 1) % LETTERS;
    else if (key == ARGAND_KEY_LEFT) desk->wanted = (desk->shown + LETTERS - 1) % LETTERS;
    else if (key == ARGAND_KEY_HOME) desk->up = 1, desk->moved = true;
    else if (key == ARGAND_KEY_END) desk->up = 0, desk->moved = true;
    else return false;
    return true;
}

const ExhibitSpec exhibit_dictation = {
    .id = "dictation", .title = "DICTATION",
    .line = "Three letters arrive a few characters at a time, marks and all, and look finished while they are still coming.",
    .medium = "markdown \xc2\xb7 viewport \xc2\xb7 label \xc2\xb7 box",
    .story = ARGAND_KIT_STORY_MOSS, .document = doc_dictation, .open = open, .feed = feed, .close = close_desk, .input = input,
    .code = EXHIBIT_SOURCES_dictation,
};
