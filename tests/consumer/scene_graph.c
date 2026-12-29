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

    /* The limits are fields of the element, and a list past one is refused there by name. */
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"small\",\"parent\":\"root\",\"layout\":{\"maxNodes\":2},"
                    "\"nodes\":[{\"id\":1},{\"id\":2},{\"id\":3}]}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene),"nodes") && strstr(argand_scene_error(scene),"3 nodes: at most 2 (layout.maxNodes)"));
    static char doc[65536];
    size_t at = (size_t)snprintf(doc,sizeof doc,"{\"op\":\"graph\",\"id\":\"big\",\"parent\":\"root\",%s\"nodes\":[","");
    for (int i = 1; i <= 600; i++) at += (size_t)snprintf(doc + at,sizeof doc - at,"%s{\"id\":%d}",i > 1 ? "," : "",i);
    snprintf(doc + at,sizeof doc - at,"]}");
    CHECK(run(scene,doc) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene),"600 nodes: at most 512 (layout.maxNodes)"));
    char *nodes = strstr(doc,"\"nodes\"");
    memmove(nodes + 26,nodes,strlen(nodes) + 1);
    memcpy(nodes,"\"layout\":{\"maxNodes\":600},",26);
    CHECK(run(scene,doc) == ARGAND_RESULT_OK);
    char label[400];
    snprintf(label,sizeof label,"{\"op\":\"graph\",\"id\":\"named\",\"parent\":\"root\",\"nodes\":[{\"id\":1}],\"labels\":[{\"node\":1,\"text\":\"%0257d\"}]}",0);
    CHECK(run(scene,label) != ARGAND_RESULT_OK && strstr(argand_scene_error(scene),"257 bytes in a label: at most 256 (maxLabelBytes)"));
    snprintf(label,sizeof label,"{\"op\":\"graph\",\"id\":\"named\",\"parent\":\"root\",\"maxLabelBytes\":300,\"maxLabelColumns\":40,"
                                "\"nodes\":[{\"id\":1}],\"labels\":[{\"node\":1,\"text\":\"%0257d\"}]}",0);
    CHECK(run(scene,label) == ARGAND_RESULT_OK);
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"spring\",\"parent\":\"root\",\"layout\":{\"kind\":\"force\",\"forceIterations\":70},"
                    "\"nodes\":[{\"id\":1},{\"id\":2}]}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene),"70 force iterations: at most 64 (layout.maxIterations)"));
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"spring\",\"parent\":\"root\",\"layout\":{\"kind\":\"force\",\"forceIterations\":70,"
                    "\"maxIterations\":70},\"nodes\":[{\"id\":1},{\"id\":2}]}") == ARGAND_RESULT_OK);

    /* An edge says how it looks, what it is called and how its light travels; one that says nothing is as before. */
    CHECK(run(scene,"[{\"op\":\"remove\",\"id\":\"big\"},{\"op\":\"remove\",\"id\":\"named\"},{\"op\":\"remove\",\"id\":\"spring\"},"
                    "{\"op\":\"graph\",\"id\":\"g\",\"layout\":{\"kind\":\"layered\"},\"labels\":[],\"edge\":\"#4a6a70\",\"selected\":\"#ffffff\","
                    "\"nodes\":[{\"id\":1,\"pinned\":true,\"x\":0,\"y\":0},{\"id\":2,\"pinned\":true,\"x\":1,\"y\":0},{\"id\":3,\"pinned\":true,\"x\":0,\"y\":1}],"
                    "\"edges\":[{\"id\":1,\"source\":1,\"target\":2,\"color\":\"#ff0000\",\"weight\":2,\"label\":\"ab\",\"pulseUs\":3800000},"
                    "{\"id\":2,\"source\":1,\"target\":3}]}]") == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    ArgandCellView c;
    CHECK(argand_scene_advance(scene,0,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene,(ArgandCellSize){40,12},&frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){1,0},&c) == ARGAND_RESULT_OK && c.glyph.data[0] == '*' && c.style.foreground.green == 255);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){5,0},&c) == ARGAND_RESULT_OK && c.glyph.count == 3 && c.style.foreground.red == 255);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){19,0},&c) == ARGAND_RESULT_OK && c.glyph.data[0] == 'a' && c.style.foreground.red == 255);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){0,5},&c) == ARGAND_RESULT_OK && c.glyph.data[0] == '|' && c.style.foreground.red == 0x4a);
    CHECK(argand_scene_advance(scene,1000000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene,(ArgandCellSize){40,12},&frame) == ARGAND_RESULT_OK);
    CHECK(argand_frame_cell(frame,(ArgandCellPoint){11,0},&c) == ARGAND_RESULT_OK && c.glyph.data[0] == '*');
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\",\"edges\":[{\"id\":1,\"source\":1,\"target\":2,\"weight\":-1}]}") != ARGAND_RESULT_OK);
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\",\"edges\":[{\"id\":1,\"source\":1,\"target\":2,\"pulsePhase\":2}]}") != ARGAND_RESULT_OK);
    CHECK(run(scene,"{\"op\":\"graph\",\"id\":\"g\",\"maxLabelBytes\":2,\"edges\":[{\"id\":1,\"source\":1,\"target\":2,\"label\":\"abc\"}]}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene),"3 bytes in a label: at most 2 (maxLabelBytes)"));
    argand_scene_destroy(scene);
    puts("scene graph ok");
    return 0;
}
