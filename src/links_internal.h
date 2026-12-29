#ifndef ARGAND_LINKS_INTERNAL_H
#define ARGAND_LINKS_INTERNAL_H

#include <argand/base.h>

/* The addresses a frame's cells link to. A cell holds a number, so that it stays a plain value that is copied, set
 * aside and put back; the table holds the address once. A tree has one table for all its frames and their stages,
 * a frame outside a tree has its own, a presenter has one for what the terminal shows. A number is never used for
 * another address. */
typedef struct ArgandLinkEntry {
    char *address;
    size_t bytes;
    uint32_t hash, number;
    uint32_t next;          /* The next entry with the same bucket, plus one. */
    bool kept;              /* Found in a cell since the last sweep began. */
} ArgandLinkEntry;

typedef struct ArgandLinkTable {
    ArgandAllocator allocator;
    ArgandLinkEntry *entries;       /* In the order of their numbers. */
    uint32_t *buckets;              /* In the same block, twice as many. */
    size_t count, capacity, sweep_at;
    uint32_t last;                  /* The last number given out. */
} ArgandLinkTable;

void argand_links_init(ArgandLinkTable *table, const ArgandAllocator *allocator);
void argand_links_release(ArgandLinkTable *table);
/* An address may be linked to: it is printable ASCII without spaces, and not empty. */
bool argand_link_valid(ArgandByteView address);
/* The number of an address, a new one or the one it has. INVALID_ARGUMENT for an address that is empty or holds
 * anything but printable ASCII without spaces. */
ArgandResult argand_links_number(ArgandLinkTable *table, ArgandByteView address, uint32_t *out);
/* NULL for zero and for a number the table does not know. */
const ArgandLinkEntry *argand_links_find(const ArgandLinkTable *table, uint32_t number);
/* Dropping what no cell uses: when enough was added since the last time, mark every number in use, then sweep. */
static inline bool argand_links_due(const ArgandLinkTable *table) { return table->count > table->sweep_at; }
void argand_links_keep(ArgandLinkTable *table, uint32_t number);
void argand_links_sweep(ArgandLinkTable *table);

#endif
