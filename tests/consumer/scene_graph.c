#include <argand/scene_graph.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"scene graph consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandResult run(ArgandScene *scene, const char *json) { return argand_scene_command(scene,(ArgandByteView){json,strlen(json)}); }

static size_t inked(ArgandScene *scene)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene,(ArgandCellSize){40,12},&frame) == ARGAND_RESULT_OK);
    size_t n = 0;
    for (int32_t y = 0; y < 12; y++)
        for (int32_t x = 0; x < 40; x++) {
            ArgandCellView c;
            CHECK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&c) == ARGAND_RESULT_OK);
            n += c.glyph.count && c.glyph.data[0] != ' ';
        }
    return n;
}

int main(void)
{
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL,NULL,&scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\"}") != ARGAND_RESULT_OK);  /* not registered yet */
    CHECK(argand_scene_register_graph(scene) == ARGAND_RESULT_OK);
    CHECK(run(scene,"[{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#101319\"},"
                    "{\"op\":\"graph\",\"id\":\"g\",\"parent\":\"root\",\"node\":\"#71c2bc\",\"edge\":\"#4a6a70\","
                    "\"background\":\"#101319\",\"layout\":{\"kind\":\"layered\"},"
                    "\"nodes\":[{\"id\":1},{\"id\":2},{\"id\":3}],"
                    "\"edges\":[{\"id\":1,\"source\":1,\"target\":2,\"directed\":true},{\"id\":2,\"source\":1,\"target\":3}],"
                    "\"labels\":[{\"node\":1,\"text\":\"root\"}]}]") == ARGAND_RESULT_OK);
    const size_t before = inked(scene);
    CHECK(before > 0);
    /* Data changes update the same view; an edge to a missing node is refused. */
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\",\"layout\":{\"kind\":\"radial\"}}") == ARGAND_RESULT_OK);
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\",\"edges\":[{\"id\":9,\"source\":1,\"target\":42}]}") != ARGAND_RESULT_OK);
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\",\"nodes\":[{\"id\":0}]}") != ARGAND_RESULT_OK);
    CHECK(inked(scene) > 0);
    argand_scene_destroy(scene);
    puts("scene graph ok");
    return 0;
}
