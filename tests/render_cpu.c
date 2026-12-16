/* Exercise the same recorder, executor and snapshot transaction as the scene renderer. */
#include "../src/component_internal.h"
#include "../src/frame_internal.h"
#include <argand/scene.h>
#include "bench/counting_allocator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

int main(void)
{
    CountingHeap heap = {0};
    ArgandAllocator allocator = counting_allocator(&heap);
    ArgandScene *scene;
    CHECK(argand_scene_create(&allocator, NULL, &scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const char document[] = "[{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#123456\"},"
        "{\"op\":\"label\",\"id\":\"title\",\"parent\":\"root\",\"text\":\"AB\",\"foreground\":\"#ffffff\"}]";
    CHECK(argand_scene_command(scene, (ArgandByteView){document, sizeof document - 1}) == ARGAND_RESULT_OK);
    const ArgandCellSize size = {80, 24};
    const ArgandFrame *frame;
    CHECK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){1, 0}, &cell) == ARGAND_RESULT_OK);
    CHECK(cell.glyph.count == 1 && *cell.glyph.data == 'B');
    ArgandTree *tree = argand_scene_tree(scene);
    CHECK(tree->render.publishes == 1 && tree->render.nodes_painted == 2);

    /* Exercise a real frame stage before using its counters to prove absence. */
    ArgandFrame stage;
    const uint64_t copies = tree->render.full_frame_copies;
    CHECK(argand_frame_stage(frame, &stage) == ARGAND_RESULT_OK);
    CHECK(tree->render.full_frame_copies == copies + 1 && tree->render.cells_copied >= 80 * 24);
    argand_frame_discard(&stage);
    const ArgandRenderCounters before = tree->render;
    const size_t calls = heap.calls;
    for (unsigned i = 1; i <= 1000; ++i) {
        const ArgandFrame *again;
        CHECK(argand_scene_advance(scene, i * 16000u, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
        CHECK(argand_scene_render(scene, size, &again) == ARGAND_RESULT_OK && again == frame);
    }
    CHECK(heap.calls == calls && before.nodes_painted == tree->render.nodes_painted);
    CHECK(before.cells_copied == tree->render.cells_copied && before.publishes == tree->render.publishes);

    /* Test invalid lists against a candidate with the next generation. Mutate
     * both commands, including the last one; no paint callback may run. */
    ArgandSnapshot candidate = tree->committed;
    candidate.list = (ArgandRenderList){0};
    candidate.count = 0;
    CHECK(argand_render_record_cpu(tree, &candidate, size, NULL, 0) == ARGAND_RESULT_OK);
    unsigned char *list = candidate.list.bytes;
    const size_t length = candidate.list.length;
    CHECK(length == ARGAND_LIST_HEADER + 2 * ARGAND_LIST_NODE_BYTES && memcmp(list, "NTRL", 4) == 0);
    CHECK(list[4] == 1 && list[8] == 2 && list[16] == 80 && list[20] == 24 && list[28] == 2);
    for (size_t i = 0; i < length; ++i) {
        list[i] ^= 0x80;
        CHECK(argand_render_execute_cpu(tree, &candidate, list, length, NULL) != ARGAND_RESULT_OK);
        list[i] ^= 0x80;
    }
    for (size_t n = 0; n < length; ++n)
        CHECK(argand_render_execute_cpu(tree, &candidate, list, n, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_render_execute_cpu(tree, &candidate, NULL, length, NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(tree->render.nodes_painted == before.nodes_painted && !candidate.count);
    argand_release(&tree->allocator, list, candidate.list.capacity, 8);
    argand_scene_destroy(scene);

    /* A tree without a root has no node to paint: publishing it makes no list and paints nothing. */
    ArgandTree *bare;
    CHECK(argand_tree_create(&allocator, &bare) == ARGAND_RESULT_OK);
    for (unsigned i = 1; i <= 3; ++i) {
        CHECK(argand_tree_publish(bare, size) == ARGAND_RESULT_OK && bare->render.publishes == i);
        CHECK(!bare->committed.list.bytes && !bare->committed.list.capacity && !bare->render.nodes_painted);
    }
    argand_tree_destroy(bare);
    CHECK(!heap.live);
    puts("Two stock paints, malformed lists refused before paint, 1000 quiet scene frames without allocations or copies.");
    return 0;
}
