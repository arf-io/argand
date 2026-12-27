/* The night collection's records are computed by index. The table asks
 * only for the rows it can show, in the order chosen at the header. */
#include "exhibit_embed.h"

#include <argand/table.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SHELVES = 100, PER_SHELF = 1000, RECORDS = SHELVES * PER_SHELF };
typedef struct Collection {
    char accession[12], shelf[12], object[40];
    bool connected;
} Collection;

static ArgandByteView word(const char *text)
{
    return (ArgandByteView){text, strlen(text)};
}

static ArgandResult read_row(void *user, uint32_t row, ArgandTableSort sort, ArgandByteView *cells, size_t columns)
{
    static const char *const textures[] = {"Brass", "Milk-glass", "Cedar", "Indigo", "Waxed", "Porcelain", "Copper"};
    static const char *const objects[] = {"compass", "lens", "reel", "seal", "atlas", "dial", "plate", "pattern card", "case"};
    static const char *const formats[] = {"Object", "Print", "Instrument", "Sample"};
    static const char *const states[] = {"Shelved", "In review", "On loan"};
    if (row >= RECORDS || columns != 5) return ARGAND_RESULT_OUT_OF_RANGE;
    Collection *collection = user;
    const uint32_t rank = sort.order == ARGAND_TABLE_DESCENDING ? RECORDS - row - 1 : row;
    const uint32_t id = sort.order && sort.column == 3 ? rank % PER_SHELF * SHELVES + rank / PER_SHELF : rank;
    (void)snprintf(collection->accession, sizeof collection->accession, "NC-%06u", (unsigned)(id + 1));
    (void)snprintf(collection->object, sizeof collection->object, "%s %s", textures[id % 7], objects[(id / 7 + id) % 9]);
    (void)snprintf(collection->shelf, sizeof collection->shelf, "S-%02u", (unsigned)(id % SHELVES));
    cells[0] = word(collection->accession);
    cells[1] = word(collection->object);
    cells[2] = word(formats[id % 4]);
    cells[3] = word(collection->shelf);
    cells[4] = word(states[(id / 8 + id / 17) % 3]);
    return ARGAND_RESULT_OK;
}

static void connect(Exhibit *exhibit)
{
    Collection *collection = calloc(1, sizeof(*collection));
    if (!collection) return;
    const ArgandSceneCallback callback = {.name="collection-row",.kind=ARGAND_SCENE_CALLBACK_FUNCTION,
        .function=(void (*)(void))read_row,.user=collection,.signature="table-row",
        .help="An accession record at the requested display index."};
    if (argand_scene_register_callback(exhibit->scene, &callback) == ARGAND_RESULT_OK) exhibit->data = collection;
    else free(collection);
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    (void)now;
    Collection *collection = exhibit->data;
    if (collection && !collection->connected)
        collection->connected = exhibit_command(exhibit, "{\"op\":\"table\",\"id\":\"ledger\","
            "\"rows\":[],\"rowCount\":%u,\"readRow\":\"collection-row\"}", (unsigned)RECORDS);
}

static void close_collection(Exhibit *exhibit) { free(exhibit->data); }

const ExhibitSpec exhibit_collection = {
    .id="collection", .title="THE NIGHT COLLECTION",
    .line="An after-hours register of borrowed lenses, shelved compasses and 100,000 accession records.",
    .medium="table \xc2\xb7 indexed rows \xc2\xb7 box \xc2\xb7 rule",
    .story=ARGAND_KIT_STORY_COPPER, .document=doc_collection, .open=connect, .feed=feed, .close=close_collection,
    .code=EXHIBIT_SOURCES_collection,
};
