/* The links of a frame as a page reads them (gallery/web/links.mjs): a count, then for each run its column, row, columns
 * and the address, after its length; 16 bit numbers, low byte first. */
#ifndef ARGAND_KIT_PAGE_LINKS_H
#define ARGAND_KIT_PAGE_LINKS_H

#include <argand/frame.h>

#include <stdlib.h>
#include <string.h>

typedef struct PageLinks { unsigned char *data[2]; size_t capacity[2], count; int shown; } PageLinks;

static inline void page_links_put(unsigned char *at, size_t value) { at[0] = (unsigned char)value; at[1] = (unsigned char)(value >> 8); }

/* True where they are others than the last time: list->data[list->shown] has them, in list->count bytes. */
static inline bool page_links_read(PageLinks *list, const ArgandFrame *frame)
{
    const int next = !list->shown;
    size_t count = 2, runs = 0;
    for (ArgandLinkRun run = {0};;) {
        const bool more = argand_frame_next_link(frame, &run) && runs < 0xffff;
        const size_t need = count + (more ? 8 + run.address.count : 0);
        if (need > list->capacity[next]) {
            unsigned char *grown = realloc(list->data[next], need * 2);
            if (!grown) return false;
            list->data[next] = grown;
            list->capacity[next] = need * 2;
        }
        if (!more) break;
        if (run.address.count > 0xffff) continue;
        unsigned char *at = list->data[next] + count;
        page_links_put(at, (size_t)run.at.x);
        page_links_put(at + 2, (size_t)run.at.y);
        page_links_put(at + 4, run.columns);
        page_links_put(at + 6, run.address.count);
        memcpy(at + 8, run.address.data, run.address.count);
        count = need;
        ++runs;
    }
    page_links_put(list->data[next], runs);
    if (list->count ? count == list->count && memcmp(list->data[next], list->data[list->shown], count) == 0 : !runs) return false;
    list->shown = next;
    list->count = count;
    return true;
}

#endif
