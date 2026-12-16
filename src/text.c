#include <argand/text.h>

#include "allocator.h"
#include <string.h>

struct ArgandText {
    ArgandAllocator allocator;
    char *bytes;
    size_t byte_count;
    ArgandTextCluster *clusters;
    size_t cluster_count;
    ArgandClusterId last_id;
};

ARGAND_DECLARE_ALIGNMENT(ArgandText);
ARGAND_DECLARE_ALIGNMENT(ArgandTextCluster);

static void release_contents(ArgandText *text)
{
    argand_release(&text->allocator, text->bytes, text->byte_count, 1);
    argand_release(&text->allocator, text->clusters, text->cluster_count * sizeof(*text->clusters),
                   ARGAND_ALIGNMENT(ArgandTextCluster));
}

static ArgandResult allocate_clusters(ArgandText *text)
{
    ArgandGraphemeIterator iterator = { .input = argand_text_bytes(text), .offset = 0 };
    ArgandByteSpan span;
    bool available;
    size_t count = 0;
    ArgandResult result;
    while ((result = argand_grapheme_iterator_next(&iterator, &span, &available)) == ARGAND_RESULT_OK &&
           available)
        ++count;
    if (result != ARGAND_RESULT_OK || count == 0) return result;
    if (count > SIZE_MAX / sizeof(*text->clusters)) return ARGAND_RESULT_OUT_OF_RANGE;

    text->clusters = argand_allocate(&text->allocator, count * sizeof(*text->clusters),
                                     ARGAND_ALIGNMENT(ArgandTextCluster));
    if (!text->clusters) return ARGAND_RESULT_ALLOCATION_FAILED;
    text->cluster_count = count;
    return ARGAND_RESULT_OK;
}

/* Map a new, untouched span back to its original coordinates. Replaced
 * bytes never inherit an identity from another occurrence of equal text. */
static ArgandClusterId original_id(const ArgandText *old, ArgandByteSpan source, size_t suffix_begin,
                                   ArgandByteSpan candidate, size_t *next)
{
    if (candidate.begin >= suffix_begin) {
        candidate.begin = source.end + (candidate.begin - suffix_begin);
        candidate.end = source.end + (candidate.end - suffix_begin);
    } else if (candidate.end > source.begin) {
        return 0;
    }
    while (*next < old->cluster_count && old->clusters[*next].source.end <= candidate.begin)
        ++*next;
    if (*next == old->cluster_count) return 0;
    const ArgandTextCluster cluster = old->clusters[*next];
    return cluster.source.begin == candidate.begin && cluster.source.end == candidate.end
           ? cluster.id : 0;
}

static ArgandResult index_clusters(ArgandText *text, const ArgandText *old, ArgandByteSpan source,
                                   size_t suffix_begin)
{
    ArgandResult result = allocate_clusters(text);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandGraphemeIterator iterator = { .input = argand_text_bytes(text), .offset = 0 };
    size_t next = 0;
    for (size_t i = 0; i < text->cluster_count; ++i) {
        ArgandByteSpan span;
        bool available;
        result = argand_grapheme_iterator_next(&iterator, &span, &available);
        if (result != ARGAND_RESULT_OK) return result;
        if (!available) return ARGAND_RESULT_INVALID_ARGUMENT;
        ArgandClusterId id = old ? original_id(old, source, suffix_begin, span, &next) : 0;
        if (!id) {
            if (text->last_id == UINT64_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
            id = ++text->last_id;
        }
        text->clusters[i] = (ArgandTextCluster){ .id = id, .source = span };
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_text_create(const ArgandAllocator *allocator, ArgandByteView input, ArgandText **out)
{
    ArgandText initial = {0};
    if (!out || !argand_allocator_get(allocator, &initial.allocator))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult result = argand_utf8_validate(input, NULL);
    if (result != ARGAND_RESULT_OK) return result;

    ArgandText *text = argand_allocate(&initial.allocator, sizeof(*text), ARGAND_ALIGNMENT(ArgandText));
    if (!text) return ARGAND_RESULT_ALLOCATION_FAILED;
    *text = initial;
    if (input.count) {
        text->bytes = argand_allocate(&text->allocator, input.count, 1);
        if (!text->bytes) {
            argand_text_destroy(text);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memcpy(text->bytes, input.data, input.count);
        text->byte_count = input.count;
    }
    result = index_clusters(text, NULL, (ArgandByteSpan){0}, 0);
    if (result != ARGAND_RESULT_OK) {
        argand_text_destroy(text);
        return result;
    }
    *out = text;
    return ARGAND_RESULT_OK;
}

void argand_text_destroy(ArgandText *text)
{
    if (!text) return;
    const ArgandAllocator allocator = text->allocator;
    release_contents(text);
    argand_release(&allocator, text, sizeof(*text), ARGAND_ALIGNMENT(ArgandText));
}

ArgandByteView argand_text_bytes(const ArgandText *text)
{
    return text ? (ArgandByteView){ text->bytes, text->byte_count } : (ArgandByteView){0};
}

size_t argand_text_cluster_count(const ArgandText *text)
{
    return text ? text->cluster_count : 0;
}

ArgandResult argand_text_cluster(const ArgandText *text, size_t index, ArgandTextCluster *out)
{
    if (!text || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= text->cluster_count) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = text->clusters[index];
    return ARGAND_RESULT_OK;
}

static bool scalar_boundary(const ArgandText *text, size_t offset)
{
    return offset == text->byte_count || ((unsigned char)text->bytes[offset] & 0xc0) != 0x80;
}

ArgandResult argand_text_replace(ArgandText *text, ArgandByteSpan source, ArgandByteView replacement)
{
    if (!text) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (source.begin > source.end || source.end > text->byte_count)
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (!scalar_boundary(text, source.begin) || !scalar_boundary(text, source.end))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t removed = source.end - source.begin;
    const size_t retained = text->byte_count - removed;
    if (replacement.count > SIZE_MAX - retained) return ARGAND_RESULT_OUT_OF_RANGE;

    ArgandResult result = argand_utf8_validate(replacement, NULL);
    if (result != ARGAND_RESULT_OK) return result;
    if (removed == replacement.count &&
        (!removed || memcmp(text->bytes + source.begin, replacement.data, removed) == 0))
        return ARGAND_RESULT_OK;

    ArgandText candidate = {0};
    candidate.allocator = text->allocator;
    candidate.last_id = text->last_id;
    candidate.byte_count = retained + replacement.count;
    const size_t suffix_begin = source.begin + replacement.count;
    if (candidate.byte_count) {
        candidate.bytes = argand_allocate(&candidate.allocator, candidate.byte_count, 1);
        if (!candidate.bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (source.begin) memcpy(candidate.bytes, text->bytes, source.begin);
        if (replacement.count)
            memcpy(candidate.bytes + source.begin, replacement.data, replacement.count);
        if (source.end < text->byte_count)
            memcpy(candidate.bytes + suffix_begin, text->bytes + source.end,
                   text->byte_count - source.end);
    }
    result = index_clusters(&candidate, text, source, suffix_begin);
    if (result != ARGAND_RESULT_OK) {
        release_contents(&candidate);
        return result;
    }
    release_contents(text);
    *text = candidate;
    return ARGAND_RESULT_OK;
}
