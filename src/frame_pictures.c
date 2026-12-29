#include "frame_pictures.h"

#include "allocator.h"
#include "picture_internal.h"

#include <string.h>

ARGAND_DECLARE_ALIGNMENT(FramePicture);

enum { FIRST_CAPACITY = 8, SWEEP_LEAST = 8 };

void argand_pictures_init(ArgandPictureTable *table, const ArgandAllocator *allocator)
{
    *table = (ArgandPictureTable){.allocator = *allocator, .sweep_at = SWEEP_LEAST};
}

void argand_pictures_release(ArgandPictureTable *table)
{
    for (uint32_t i = 0; i < table->count; ++i) argand_picture_release(table->entries[i].picture);
    argand_release(&table->allocator, table->entries, table->capacity * sizeof *table->entries, ARGAND_ALIGNMENT(FramePicture));
    const ArgandAllocator allocator = table->allocator;
    argand_pictures_init(table, &allocator);
}

static bool same_picture(const FramePicture *a, const FramePicture *b)
{
    return a->picture == b->picture && a->frame == b->frame && a->box.columns == b->box.columns && a->box.rows == b->box.rows &&
           a->cell.columns == b->cell.columns && a->cell.rows == b->cell.rows && argand_picture_look_equal(&a->look, &b->look);
}

static ArgandResult grow(ArgandPictureTable *table)
{
    const uint32_t capacity = !table->capacity ? FIRST_CAPACITY : table->capacity > UINT16_MAX / 2 ? UINT16_MAX : table->capacity * 2;
    FramePicture *entries = argand_allocate(&table->allocator, capacity * sizeof *entries, ARGAND_ALIGNMENT(FramePicture));
    if (!entries) return ARGAND_RESULT_ALLOCATION_FAILED;
    if (table->count) memcpy(entries, table->entries, table->count * sizeof *entries);
    argand_release(&table->allocator, table->entries, table->capacity * sizeof *table->entries, ARGAND_ALIGNMENT(FramePicture));
    table->entries = entries;
    table->capacity = capacity;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pictures_number(ArgandPictureTable *table, const FramePicture *shown, uint16_t *out)
{
    uint32_t vacant = table->count;
    for (uint32_t i = 0; i < table->count; ++i) {
        const uint32_t at = (table->next + i) % table->count;
        if (!table->entries[at].picture) vacant = at;
        else if (same_picture(&table->entries[at], shown)) {
            table->next = at + 1;
            *out = (uint16_t)(at + 1);
            return ARGAND_RESULT_OK;
        }
    }
    *out = 0;
    if (vacant == UINT16_MAX) return ARGAND_RESULT_OK;
    if (vacant == table->capacity) {
        const ArgandResult result = grow(table);
        if (result != ARGAND_RESULT_OK) return result;
    }
    table->entries[vacant] = *shown;
    table->entries[vacant].kept = false;
    argand_picture_retain(shown->picture);
    ++table->used;
    if (vacant == table->count) ++table->count;
    table->next = vacant + 1;
    *out = (uint16_t)(vacant + 1);
    return ARGAND_RESULT_OK;
}

void argand_pictures_sweep(ArgandPictureTable *table)
{
    uint32_t end = 0;
    table->used = 0;
    for (uint32_t i = 0; i < table->count; ++i) {
        FramePicture *entry = &table->entries[i];
        if (!entry->kept) {
            argand_picture_release(entry->picture);
            *entry = (FramePicture){0};
        } else {
            end = i + 1;
            ++table->used;
        }
        entry->kept = false;
    }
    table->count = end;
    table->sweep_at = table->used > SWEEP_LEAST / 2 ? table->used * 2 : SWEEP_LEAST;
}
