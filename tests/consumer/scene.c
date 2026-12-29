#include <argand/scene.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"scene consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {40, 8};

static ArgandResult run(ArgandScene *scene, const char *json)
{
    return argand_scene_command(scene,(ArgandByteView){json,strlen(json)});
}

static void ok(ArgandScene *scene, const char *json)
{
    if (run(scene,json) != ARGAND_RESULT_OK) {
        fprintf(stderr,"command failed: %s\n  %s\n",argand_scene_error(scene),json);
        exit(EXIT_FAILURE);
    }
}

static void bad(ArgandScene *scene, const char *json, const char *where)
{
    if (run(scene,json) == ARGAND_RESULT_OK) { fprintf(stderr,"accepted: %s\n",json); exit(EXIT_FAILURE); }
    if (where && strncmp(argand_scene_error(scene),where,strlen(where))) {
        fprintf(stderr,"expected error at %s, got %s\n",where,argand_scene_error(scene));
        exit(EXIT_FAILURE);
    }
}

/* The whole observable state: info, snapshot and every frame cell. */
static char *observe(ArgandScene *scene)
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL,0,&w) == ARGAND_RESULT_OK);
    CHECK(argand_scene_info(scene,w) == ARGAND_RESULT_OK);
    ArgandByteView info = argand_json_writer_view(w);
    size_t cap = info.count + (1 << 16), n = 0;
    char *out = malloc(cap);
    memcpy(out,info.data,info.count); n = info.count;
    CHECK(argand_scene_snapshot(scene,w) == ARGAND_RESULT_OK);
    info = argand_json_writer_view(w);
    out = realloc(out,cap += info.count);
    memcpy(out + n,info.data,info.count); n += info.count;
    const ArgandFrame *frame;
    if (argand_scene_render(scene,size,&frame) == ARGAND_RESULT_OK) {
        for (int32_t y = 0; y < (int32_t)size.rows; y++)
            for (int32_t x = 0; x < (int32_t)size.columns; x++) {
                ArgandCellView c;
                CHECK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&c) == ARGAND_RESULT_OK);
                if (n + 64 > cap) out = realloc(out,cap *= 2);
                n += (size_t)snprintf(out + n,cap - n,"|%.*s%02x%02x%02x%02x%02x%02x",(int)c.glyph.count,
                                      c.glyph.count ? c.glyph.data : "",c.style.foreground.red,c.style.foreground.green,
                                      c.style.foreground.blue,c.style.background.red,c.style.background.green,
                                      c.style.background.blue);
            }
    }
    out = realloc(out,n + 1);
    out[n] = 0;
    argand_json_writer_destroy(w);
    return out;
}

static int row_has(ArgandScene *scene, int32_t y, const char *text)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene,size,&frame) == ARGAND_RESULT_OK);
    char line[256] = "";
    size_t n = 0;
    for (int32_t x = 0; x < (int32_t)size.columns; x++) {
        ArgandCellView c;
        CHECK(argand_frame_cell(frame,(ArgandCellPoint){x,y},&c) == ARGAND_RESULT_OK);
        if (c.glyph.count && n + c.glyph.count < sizeof line) { memcpy(line + n,c.glyph.data,c.glyph.count); n += c.glyph.count; }
        else if (!c.glyph.count) line[n++] = ' ';
    }
    line[n] = 0;
    return strstr(line,text) != NULL;
}

static int any_row(ArgandScene *scene, const char *text)
{
    for (int32_t y = 0; y < (int32_t)size.rows; y++) if (row_has(scene,y,text)) return 1;
    return 0;
}

static double value_of(ArgandScene *scene, const char *path)
{
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL,0,&w) == ARGAND_RESULT_OK && argand_scene_info(scene,w) == ARGAND_RESULT_OK);
    ArgandJson *json;
    CHECK(argand_json_parse(NULL,argand_json_writer_view(w),NULL,&json,NULL) == ARGAND_RESULT_OK);
    const uint32_t at = argand_json_field(json,argand_json_field(json,0,"values"),path);
    CHECK(at != ARGAND_JSON_NONE);
    const double v = argand_json_token(json,at)->number;
    argand_json_destroy(json);
    argand_json_writer_destroy(w);
    return v;
}

static ArgandScene *fresh(void)
{
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL,NULL,&scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    return scene;
}

/* A custom element op that fails on demand, to fail a transaction late. */
static const ArgandSceneField flaky_fields[] = {
    {.name = "fail", .type = ARGAND_SCENE_BOOLEAN, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = "Reject this realization.", .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "text", .type = ARGAND_SCENE_STRING, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
};
static int flaky_calls;
static ArgandResult flaky(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    (void)user;
    flaky_calls++;
    if (argand_scene_bool(argand_scene_get(args,"fail"))) return argand_scene_context_fail(context,"fail","Asked to fail");
    const ArgandLabelOptions label = {.text=argand_scene_text(argand_scene_get(args,"text")),.style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.wrap=ARGAND_WRAP_NONE,
                                      .align=ARGAND_ALIGN_START,.direction=ARGAND_DIRECTION_AUTO,.tab_stop=4,.ellipsis=false,.color={.foreground={200,200,200,255},.background={0,0,0,255}}}};
    const ArgandNodeId node = argand_scene_context_node(context);
    if (node.tree) return argand_label_set(argand_scene_context_tree(context),node,&label);
    ArgandNodeId out;
    const ArgandResult r = argand_label_mount(argand_scene_context_tree(context),argand_scene_context_parent(context),
                                              argand_scene_context_mount(context),&label,&out);
    return r ? r : argand_scene_context_bind(context,out);
}

/* A command op defined through other ops. */
static const ArgandSceneField counter_fields[] = {
    {.name = "path", .type = ARGAND_SCENE_PATH, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
    {.name = "by", .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_DYNAMIC, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = "1", .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0},
};
static ArgandResult bump(ArgandSceneContext *context, const ArgandSceneArgs *args, void *user)
{
    (void)user;
    char command[256];
    const ArgandByteView path = argand_scene_text(argand_scene_get(args,"path"));
    snprintf(command,sizeof command,"{\"op\":\"set\",\"path\":\"%.*s\",\"expression\":{\"add\":[{\"path\":\"%.*s\"},%g]}}",
             (int)path.count,path.data,(int)path.count,path.data,argand_scene_number(argand_scene_get(args,"by")));
    return argand_scene_context_command(context,(ArgandByteView){command,strlen(command)});
}

#include <argand/window.h>

static ArgandResult stripes_paint(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    (void)context;
    for (uint32_t x = 0; x < assigned.columns && x < 4; x++)
        argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,0},(ArgandByteView){"#",1},1,(ArgandCellStyle){.foreground={255,255,255,255},.background={0,0,0,255}});
    return ARGAND_RESULT_OK;
}
static const ArgandPanelContentProvider stripes_provider = {.context=NULL,.preferred={4,1},.paint=stripes_paint,.update=NULL,.event=NULL,.dispose=NULL};
static const ArgandPanelContentProvider *stripes(void *user, const char *element)
{
    (void)user; (void)element;
    return &stripes_provider;
}

static const char *const build =
    "[{\"op\":\"define\",\"path\":\"/n\",\"value\":3},"
    "{\"op\":\"define\",\"path\":\"/name\",\"value\":\"lamp\"},"
    "{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#101319\"},"
    "{\"op\":\"box\",\"id\":\"col\",\"parent\":\"root\",\"kind\":\"column\"},"
    "{\"op\":\"label\",\"id\":\"title\",\"parent\":\"col\",\"text\":{\"expression\":{\"concat\":[\"name=\",{\"path\":\"/name\"}]}},"
    "\"foreground\":\"#71c2bc\"},"
    "{\"op\":\"progress\",\"id\":\"bar\",\"parent\":\"col\",\"value\":{\"expression\":{\"multiply\":[{\"path\":\"/n\"},10]}},"
    "\"maximum\":100,\"filled\":{\"foreground\":\"#ffffff\"}},"
    "{\"op\":\"checkbox\",\"id\":\"check\",\"parent\":\"col\",\"label\":\"go\",\"checked\":false},"
    "{\"op\":\"define\",\"path\":\"/clicks\"},"
    "{\"op\":\"trigger\",\"id\":1,\"source\":\"/n\",\"threshold\":0,\"event\":\"/element/check/checkbox-changed\","
    "\"target\":\"/clicks\",\"action\":\"increment\",\"value\":1}]";

static ArgandRgba behind(ArgandScene *scene, int32_t x, int32_t y)
{
    const ArgandFrame *frame;
    ArgandCellView c;
    CHECK(argand_scene_render(scene,size,&frame) == ARGAND_RESULT_OK && argand_frame_cell(frame,(ArgandCellPoint){x,y},&c) == ARGAND_RESULT_OK);
    return c.style.background;
}

static int is(ArgandRgba color, unsigned rgb)
{
    return color.red == rgb >> 16 && color.green == (rgb >> 8 & 255) && color.blue == (rgb & 255);
}

/* A panel shows what it was given last, its own fill or a material that
 * fills; a material without a fill leaves the panel's own. */
static void panel_fill(void)
{
    ArgandScene *scene = fresh();
    ok(scene,"[{\"op\":\"paint\",\"id\":\"red\",\"kind\":\"solid\",\"solid\":{\"space\":\"srgb\",\"channels\":[1,0,0]}},"
             "{\"op\":\"paint\",\"id\":\"blue\",\"kind\":\"solid\",\"solid\":{\"space\":\"srgb\",\"channels\":[0,0,1]}},"
             "{\"op\":\"material\",\"id\":\"warm\",\"fill\":\"red\"},{\"op\":\"material\",\"id\":\"cool\",\"fill\":\"blue\"},"
             "{\"op\":\"material\",\"id\":\"inked\",\"ink\":\"blue\"},"
             "{\"op\":\"panel\",\"id\":\"p\",\"material\":\"warm\"}]");
    CHECK(is(behind(scene,3,3),0xff0000));
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"fill\":\"#205020\"}");
    CHECK(is(behind(scene,3,3),0x205020));
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"padding\":{\"left\":1}}");
    CHECK(is(behind(scene,3,3),0x205020));
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"material\":\"inked\"}");
    CHECK(is(behind(scene,3,3),0x205020));
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"material\":\"cool\"}");
    CHECK(is(behind(scene,3,3),0x0000ff));
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"material\":\"warm\",\"fill\":\"#205020\"}");
    CHECK(is(behind(scene,3,3),0x205020));   /* Both at once: the panel's own lies over the material's. */
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"fill\":null}");
    CHECK(is(behind(scene,3,3),0xff0000));
    ok(scene,"{\"op\":\"panel\",\"id\":\"p\",\"fill\":\"#205020\"}");
    bad(scene,"[{\"op\":\"panel\",\"id\":\"p\",\"material\":\"cool\"},{\"op\":\"panel\",\"id\":\"p\",\"title\":3}]","$[1].title");
    CHECK(is(behind(scene,3,3),0x205020));   /* A refused transaction keeps the fill. */
    bad(scene,"{\"op\":\"panel\",\"id\":\"p\",\"material\":\"none\"}",NULL);
    argand_scene_destroy(scene);
    puts("panel fill: the later of a fill and a material that fills is shown");
}

/* Edges take their points in pairs; a point left over is named, not drawn. */
static void plot_edges(void)
{
    ArgandScene *scene = fresh();
    ok(scene,"{\"op\":\"plot\",\"id\":\"e\",\"kind\":\"edges\",\"data\":[{\"x\":0,\"y\":0},{\"x\":1,\"y\":1}]}");
    bad(scene,"{\"op\":\"plot\",\"id\":\"e\",\"data\":[{\"x\":0,\"y\":0},{\"x\":1,\"y\":1},{\"x\":2,\"y\":0}]}",NULL);
    CHECK(strstr(argand_scene_error(scene),"data") && strstr(argand_scene_error(scene),"two points"));
    ok(scene,"{\"op\":\"plot\",\"id\":\"e\",\"kind\":\"line\",\"data\":[{\"x\":0,\"y\":0},{\"x\":1,\"y\":1},{\"x\":2,\"y\":0}]}");
    argand_scene_destroy(scene);
    puts("plot edges: an odd number of points is refused at data");
}

/* The tree's root holds one element: a second with no parent is refused in those words, not as rejected options. */
static void second_root(void)
{
    ArgandScene *scene = fresh();
    ok(scene,"{\"op\":\"panel\",\"id\":\"first\"}");
    bad(scene,"{\"op\":\"label\",\"id\":\"second\",\"text\":\"hello\"}",NULL);
    CHECK(strstr(argand_scene_error(scene),"element second") && strstr(argand_scene_error(scene),"root holds one element"));
    ok(scene,"{\"op\":\"label\",\"id\":\"second\",\"parent\":\"first\",\"text\":\"hello\"}");
    argand_scene_destroy(scene);
    puts("second root: a second element with no parent is told the root holds one");
}

/* A JSON list of count objects, each the pattern with its number, in a buffer of the caller's. */
static const char *list_of(char *out, size_t room, int count, const char *pattern)
{
    size_t at = (size_t)snprintf(out,room,"[");
    for (int i = 1; i <= count && at < room; ++i) {
        if (i > 1) at += (size_t)snprintf(out + at,room - at,",");
        at += (size_t)snprintf(out + at,room - at,pattern,i);
    }
    snprintf(out + at,room - at,"]");
    return out;
}

static void refused_with(ArgandScene *scene, const char *json, const char *words)
{
    bad(scene,json,NULL);
    if (!strstr(argand_scene_error(scene),words)) {
        fprintf(stderr,"expected \"%s\" in: %s\n",words,argand_scene_error(scene));
        exit(EXIT_FAILURE);
    }
}

/* The limits of a notification, a status area and a modal stack are settings, and a list past one is refused with
 * the setting's name. */
static void limits_by_name(void)
{
    static char list[8192], json[12288];
    ArgandScene *scene = fresh();
    ok(scene,"{\"op\":\"panel\",\"id\":\"root\"}");
    list_of(list,sizeof list,9,"{\"id\":%d,\"label\":\"go\"}");
    snprintf(json,sizeof json,"{\"op\":\"notification\",\"id\":\"card\",\"parent\":\"root\",\"notification\":1,\"actions\":%s}",list);
    refused_with(scene,json,"9 actions: at most 8 (maxActions)");
    snprintf(json,sizeof json,"{\"op\":\"notification\",\"id\":\"card\",\"parent\":\"root\",\"notification\":1,\"maxActions\":9,\"actions\":%s}",list);
    ok(scene,json);

    list_of(list,sizeof list,5,"{\"id\":%d,\"label\":\"go\"}");
    snprintf(json,sizeof json,"{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"messages\":[{\"id\":1,\"text\":\"pick\",\"actions\":%s}]}",list);
    refused_with(scene,json,"5 actions: at most 4 (maxActions)");
    snprintf(json,sizeof json,"{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"maxActions\":5,\"messages\":[{\"id\":1,\"text\":\"pick\",\"actions\":%s}]}",list);
    ok(scene,json);
    char key[65];
    memset(key,'k',64);
    key[64] = 0;
    snprintf(json,sizeof json,"{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"messages\":[{\"id\":1,\"text\":\"keyed\",\"key\":\"%s\"}]}",key);
    refused_with(scene,json,"64 bytes in a key: at most 63 (maxKeyBytes)");
    snprintf(json,sizeof json,"{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"maxKeyBytes\":64,\"messages\":[{\"id\":1,\"text\":\"keyed\",\"key\":\"%s\"}]}",key);
    ok(scene,json);
    list_of(list,sizeof list,49,"{\"id\":%d,\"text\":\"note\"}");
    snprintf(json,sizeof json,"{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"messages\":%s}",list);
    refused_with(scene,json,"49 messages: at most 48 (maxMessages)");
    snprintf(json,sizeof json,"{\"op\":\"status-area\",\"id\":\"notes\",\"parent\":\"root\",\"maxMessages\":49,\"messages\":%s}",list);
    ok(scene,json);

    ok(scene,"[{\"op\":\"modal-stack\",\"id\":\"stack\",\"parent\":\"root\",\"maxLayers\":2},"
             "{\"op\":\"modal-layer\",\"id\":\"one\",\"parent\":\"stack\"},{\"op\":\"modal-layer\",\"id\":\"two\",\"parent\":\"stack\"}]");
    refused_with(scene,"{\"op\":\"modal-layer\",\"id\":\"three\",\"parent\":\"stack\"}","The stack holds 2 layers, its most");
    /* Not settling: nothing is published yet, so the top layer cannot take focus. */
    ok(scene,"[{\"op\":\"modal-stack\",\"id\":\"stack\",\"parent\":\"root\",\"maxLayers\":3,\"settle\":false},"
             "{\"op\":\"modal-layer\",\"id\":\"three\",\"parent\":\"stack\"}]");

    refused_with(scene,"{\"op\":\"particle-view\",\"id\":\"sparks\",\"parent\":\"root\",\"emitter\":{\"birthsPerTick\":1,\"lifetimeMinUs\":1000,\"lifetimeMaxUs\":1000,\"capacity\":5000}}",
                 "A capacity of 5000: at most 4096 (maxCapacity)");
    ok(scene,"{\"op\":\"particle-view\",\"id\":\"sparks\",\"parent\":\"root\",\"emitter\":{\"birthsPerTick\":1,\"lifetimeMinUs\":1000,\"lifetimeMaxUs\":1000,\"capacity\":5000,\"maxCapacity\":5000}}");
    refused_with(scene,"{\"op\":\"particle-view\",\"id\":\"sparks\",\"parent\":\"root\",\"emitter\":{\"birthsPerTick\":1,\"lifetimeMinUs\":1000,\"lifetimeMaxUs\":1000,\"capacity\":8},"
                       "\"paint\":{\"trail\":{\"spacingUs\":1000,\"samples\":17}}}",
                 "17 trail samples: at most 16 (maxSamples)");
    argand_scene_destroy(scene);
    puts("limits by name: a notification, a status area and a modal stack say which setting a list passed");
}

static void press(ArgandScene *scene, uint32_t which)
{
    ArgandDispatchResult routed;
    const ArgandEvent event = {.kind = ARGAND_EVENT_KEY,.data.key = {.key = which,.state = ARGAND_KEY_PRESS}};
    CHECK(argand_scene_dispatch(scene,&event,(ArgandByteView){0},NULL,&routed) == ARGAND_RESULT_OK);
}

/* What a person chose or scrolled to goes with its row: a document that sends fewer of them is taken. What the document
 * itself names has to be there. */
static void fewer_rows(void)
{
    static const char one[] = "{\"op\":\"table\",\"id\":\"t\",\"rows\":[{\"cells\":[\"zebra\"]}]}";
    ArgandScene *scene = fresh();
    ok(scene,"[{\"op\":\"table\",\"id\":\"t\",\"columns\":[{\"title\":\"a\"}],\"rows\":["
             "{\"cells\":[\"1\"]},{\"cells\":[\"2\"]},{\"cells\":[\"3\"]},{\"cells\":[\"4\"]},{\"cells\":[\"5\"]},{\"cells\":[\"6\"]},"
             "{\"cells\":[\"7\"]},{\"cells\":[\"8\"]},{\"cells\":[\"9\"]},{\"cells\":[\"10\"]},{\"cells\":[\"11\"]},{\"cells\":[\"last\"]}]},"
             "{\"op\":\"focus\",\"id\":\"t\"}]");
    CHECK(row_has(scene,1,"1"));
    press(scene,ARGAND_KEY_END);
    CHECK(row_has(scene,7,"last"));
    ok(scene,one);
    CHECK(row_has(scene,1,"zebra"));
    refused_with(scene,"{\"op\":\"table\",\"id\":\"t\",\"selected\":1}","rejected");
    refused_with(scene,"{\"op\":\"table\",\"id\":\"t\",\"offset\":2}","rejected");
    ok(scene,"{\"op\":\"table\",\"id\":\"t\",\"selected\":1,\"rows\":[{\"cells\":[\"a\"]},{\"cells\":[\"b\"]}]}");
    refused_with(scene,one,"rejected");
    argand_scene_destroy(scene);

    scene = fresh();
    ok(scene,"[{\"op\":\"choice\",\"id\":\"c\",\"entries\":[{\"label\":\"tea\"},{\"label\":\"soup\"},{\"label\":\"cake\"}]},{\"op\":\"focus\",\"id\":\"c\"}]");
    CHECK(row_has(scene,2,"cake"));
    press(scene,ARGAND_KEY_END);
    ok(scene,"{\"op\":\"choice\",\"id\":\"c\",\"entries\":[{\"label\":\"tea\"},{\"label\":\"soup\"}]}");
    CHECK(row_has(scene,1,"soup") && !row_has(scene,2,"cake"));
    press(scene,ARGAND_KEY_END);
    ok(scene,"{\"op\":\"choice\",\"id\":\"c\",\"entries\":[{\"label\":\"tea\"},{\"label\":\"soup\",\"disabled\":true}]}");
    refused_with(scene,"{\"op\":\"choice\",\"id\":\"c\",\"selected\":2}","rejected");
    argand_scene_destroy(scene);
    puts("fewer rows: a choice or a place that a person made goes with its row, one the document names is refused");
}

/* A material is a field that every element has, and a resource like the others: what is drawn with it is drawn with the
 * new one, and it stays while something uses it. */
static void material_in_use(void)
{
    ArgandScene *scene = fresh();
    ok(scene,"[{\"op\":\"material\",\"id\":\"m\",\"stock\":\"pattern-plasma\"},{\"op\":\"choice\",\"id\":\"c\",\"selected\":0,\"material\":\"m\","
             "\"entries\":[{\"label\":\"tea\"},{\"label\":\"soup\"},{\"label\":\"cake\"}]},{\"op\":\"focus\",\"id\":\"c\"}]");
    free(observe(scene));
    press(scene,ARGAND_KEY_END);
    char *before = observe(scene);
    CHECK(strstr(before,"\"c\":{\"selected\":2"));
    refused_with(scene,"{\"op\":\"remove-resource\",\"id\":\"m\"}","Elements use it");
    ok(scene,"{\"op\":\"material\",\"id\":\"m\",\"stock\":\"pattern-plasma\",\"origin\":{\"x\":9,\"y\":3}}");
    char *after = observe(scene);
    const char *was = strstr(before,"\"styleRules\""), *is = strstr(after,"\"styleRules\"");
    CHECK(was && is && strcmp(was,is));      /* From there on: what a person did, and the cells. */
    /* The document says where the choice began; the one a person made stays when it is drawn anew. */
    CHECK(strstr(after,"\"c\":{\"selected\":2"));
    free(before);
    free(after);
    ok(scene,"[{\"op\":\"remove\",\"id\":\"c\"},{\"op\":\"remove-resource\",\"id\":\"m\"}]");
    argand_scene_destroy(scene);
    puts("material in use: it is not removed, and a new one of its name is drawn with and leaves a choice alone");
}

/* A host may sleep until the scene says it has something to do. */
static void next_update(void)
{
    CHECK(!argand_scene_next_update(NULL).scheduled);
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL,&(ArgandSceneOptions){0},&scene) == ARGAND_RESULT_OK);
    CHECK(argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    ok(scene,"[{\"op\":\"define\",\"path\":\"/n\",\"value\":1},{\"op\":\"box\",\"id\":\"page\",\"kind\":\"stack\"},"
             "{\"op\":\"label\",\"id\":\"a\",\"parent\":\"page\",\"text\":\"still\"}]");
    CHECK(argand_scene_advance(scene,1000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene,(ArgandCellSize){20,3},&frame) == ARGAND_RESULT_OK);
    CHECK(!argand_scene_next_update(scene).scheduled);
    ok(scene,"[{\"op\":\"schedule\",\"id\":1,\"atUs\":900000,\"command\":{\"op\":\"set\",\"path\":\"/n\",\"value\":3}},"
             "{\"op\":\"schedule\",\"id\":2,\"atUs\":500000,\"command\":{\"op\":\"set\",\"path\":\"/n\",\"value\":2}}]");
    ArgandDeadline next = argand_scene_next_update(scene);
    CHECK(next.scheduled && next.at == 500000);
    CHECK(argand_scene_advance(scene,next.at,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    next = argand_scene_next_update(scene);
    CHECK(next.scheduled && next.at == 900000);
    CHECK(argand_scene_advance(scene,next.at,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(!argand_scene_next_update(scene).scheduled);
    /* What moves by itself is due when it comes, and after that at the next frame. */
    ok(scene,"{\"op\":\"shade\",\"id\":\"sky\",\"parent\":\"page\",\"background\":\"aurora\"}");
    CHECK(argand_scene_render(scene,(ArgandCellSize){20,3},&frame) == ARGAND_RESULT_OK);
    next = argand_scene_next_update(scene);
    CHECK(next.scheduled && next.at == 900000);
    CHECK(argand_scene_advance(scene,next.at,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene,(ArgandCellSize){20,3},&frame) == ARGAND_RESULT_OK);
    next = argand_scene_next_update(scene);
    CHECK(next.scheduled && next.at == 900000 + ARGAND_FRAME_US);
    argand_scene_destroy(scene);
}

int main(void)
{
    panel_fill();
    next_update();
    plot_edges();
    second_root();
    limits_by_name();
    fewer_rows();
    material_in_use();
    ArgandScene *scene = fresh();
    ok(scene,build);
    CHECK(row_has(scene,0,"name=lamp"));
    ok(scene,"{\"op\":\"set\",\"path\":\"/name\",\"value\":\"moth\"}");
    CHECK(row_has(scene,0,"name=moth"));

    /* Atomicity: a failing command, batch or late realization changes nothing. */
    char *before = observe(scene);
    bad(scene,"[{\"op\":\"label\",\"id\":\"title\",\"text\":\"replaced\"},{\"op\":\"remove\",\"id\":\"bar\"},"
              "{\"op\":\"label\",\"id\":\"extra\",\"parent\":\"col\",\"text\":\"new\"},{\"op\":\"set\",\"path\":\"/missing\",\"value\":1}]",
        "$[3].path");
    char *after = observe(scene);
    CHECK(!strcmp(before,after));
    free(after);
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="flaky",.help="A label that can refuse.",.kind=ARGAND_SCENE_OP_ELEMENT,.fields=flaky_fields,.field_count=2,.check=NULL,.apply=flaky,
                                              .user=NULL,.flags=0}) == ARGAND_RESULT_OK);
    ok(scene,"{\"op\":\"flaky\",\"id\":\"f\",\"parent\":\"col\",\"text\":\"steady\"}");
    free(before);
    before = observe(scene);
    /* The title and the bar realize first, then the flaky element rejects: the
     * tree, info and snapshot return to the committed state. */
    bad(scene,"[{\"op\":\"set\",\"path\":\"/n\",\"value\":9},{\"op\":\"label\",\"id\":\"title\",\"text\":\"gone\"},"
              "{\"op\":\"label\",\"id\":\"late\",\"parent\":\"col\",\"text\":\"late\"},"
              "{\"op\":\"flaky\",\"id\":\"f\",\"fail\":true}]","element f.fail");
    after = observe(scene);
    CHECK(!strcmp(before,after));
    free(after);
    CHECK(row_has(scene,0,"name=moth") && row_has(scene,3,"steady"));

    /* Hostile and malformed input. */
    static const char *const hostile[] = {
        "", "[", "{\"op\":\"set\",\"op\":\"set\"}", "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"text\":\"\xff\"}",
        "{\"op\":\"label\",\"id\":\"bad id!\",\"parent\":\"col\"}", "{\"op\":\"nope\"}", "{\"id\":\"x\"}", "[1]",
        "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"text\":3}", "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"nowhere\"}",
        "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"bogus\":1}", "{\"op\":\"panel\",\"id\":\"title\"}",
        "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"foreground\":\"#12345\"}",
        "{\"op\":\"plot\",\"id\":\"x\",\"parent\":\"col\",\"kind\":\"radar\"}",
        "{\"op\":\"define\",\"path\":\"/big\",\"value\":1e400}",
        "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"text\":{\"expression\":{\"path\":\"/missing\"}}}",
        "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"text\":{\"expression\":{\"add\":[1,2]}}}",
        "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"paintHook\":\"unregistered\"}",
        "{\"op\":\"batch\",\"commands\":[{\"op\":\"schedule\",\"id\":1,\"atUs\":1,\"command\":{\"op\":\"reset\"}}]}",
        "[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]",
        "{\"op\":\"label\",\"id\":\"col\",\"parent\":\"col\"}", "{\"op\":\"label\",\"id\":\"x\",\"parent\":\"col\",\"text\":\"a\0b\"}",
    };
    free(before);
    before = observe(scene);
    for (size_t i = 0; i < sizeof hostile / sizeof *hostile; i++) {
        if (run(scene,hostile[i]) == ARGAND_RESULT_OK || !argand_scene_error(scene)[0]) {
            fprintf(stderr,"hostile %zu accepted or unlocated: %s\n",i,argand_scene_error(scene));
            return EXIT_FAILURE;
        }
    }
    static const char nul[] = "{\"op\":\"set\",\"path\":\"/n\",\"value\":1}\0";
    CHECK(argand_scene_command(scene,(ArgandByteView){nul,sizeof nul - 1}) != ARGAND_RESULT_OK);
    after = observe(scene);
    CHECK(!strcmp(before,after));
    free(after);
    free(before);

    /* Op override and removal. */
    CHECK(argand_scene_unregister(scene,"flaky") == ARGAND_RESULT_WRONG_PHASE);
    ok(scene,"{\"op\":\"remove\",\"id\":\"f\"}");
    CHECK(argand_scene_unregister(scene,"flaky") == ARGAND_RESULT_OK && run(scene,"{\"op\":\"flaky\",\"id\":\"g\"}") != ARGAND_RESULT_OK);
    static const ArgandSceneField with_id[] = {{.name = "id", .type = ARGAND_SCENE_STRING, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}};
    static const ArgandSceneField with_op[] = {{.name = "op", .type = ARGAND_SCENE_STRING, .flags = 0, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}};
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="x",.help=NULL,.kind=ARGAND_SCENE_OP_ELEMENT,.fields=with_id,.field_count=1,.check=NULL,.apply=flaky,.user=NULL,.flags=0}) != ARGAND_RESULT_OK);
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="x",.help=NULL,.kind=ARGAND_SCENE_OP_COMMAND,.fields=with_op,.field_count=1,.check=NULL,.apply=bump,.user=NULL,.flags=0}) != ARGAND_RESULT_OK);
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="bump",.help="Add to a value.",.kind=ARGAND_SCENE_OP_COMMAND,.fields=counter_fields,.field_count=2,.check=NULL,.apply=bump,.user=NULL,.flags=0}) == ARGAND_RESULT_OK);
    ok(scene,"{\"op\":\"bump\",\"path\":\"/n\"}");
    CHECK(value_of(scene,"/n") == 4);
    ok(scene,"{\"op\":\"bump\",\"path\":\"/n\",\"by\":{\"expression\":{\"subtract\":[{\"path\":\"/n\"},1]}}}");
    CHECK(value_of(scene,"/n") == 7);
    /* The bar would exceed its maximum: the whole command is refused. */
    bad(scene,"{\"op\":\"bump\",\"path\":\"/n\",\"by\":5}","element bar");
    CHECK(value_of(scene,"/n") == 7);
    /* An open-keyed map validates every member against one field. */
    static const ArgandSceneField level[] = {{.name = "level", .type = ARGAND_SCENE_NUMBER, .flags = ARGAND_SCENE_BOUNDED, .minimum = 0, .maximum = 1, .choices = NULL, .fallback = NULL, .help = NULL, .fields = NULL, .field_count = 0, .min_items = 0, .max_items = 0, .property = 0}};
    static const ArgandSceneField mapped[] = {{.name = "styles", .type = ARGAND_SCENE_MAP, .flags = ARGAND_SCENE_REQUIRED, .minimum = 0, .maximum = 0, .choices = NULL, .fallback = NULL, .help = NULL, .fields = level, .field_count = 1, .min_items = 0, .max_items = 4, .property = 0}};
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="levels",.help=NULL,.kind=ARGAND_SCENE_OP_COMMAND,.fields=mapped,.field_count=1,.check=NULL,.apply=bump,.user=NULL,.flags=0}) == ARGAND_RESULT_OK);
    bad(scene,"{\"op\":\"levels\",\"styles\":{\"a\":0.5,\"b\":2}}","$.styles.b");
    bad(scene,"{\"op\":\"levels\",\"styles\":[0.5]}","$.styles");
    bad(scene,"{\"op\":\"levels\",\"styles\":{\"a\":0,\"b\":0,\"c\":0,\"d\":0,\"e\":0}}","$.styles");
    /* Replacing a stock op changes what later commands do. */
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="set",.help="Overridden.",.kind=ARGAND_SCENE_OP_COMMAND,.fields=counter_fields,.field_count=2,.check=NULL,.apply=bump,.user=NULL,.flags=0}) == ARGAND_RESULT_OK);
    CHECK(argand_scene_find_op(scene,"set")->apply == bump);
    argand_scene_destroy(scene);

    /* Bindings write a value into an element field; trigger commands run ops. */
    scene = fresh();
    ok(scene,build);
    ok(scene,"[{\"op\":\"define\",\"path\":\"/caption\",\"value\":\"bound\",\"binding\":{\"element\":\"title\",\"field\":\"text\"}},"
             "{\"op\":\"define\",\"path\":\"/level\",\"value\":20,\"binding\":{\"element\":\"bar\",\"field\":\"value\"}}]");
    CHECK(any_row(scene,"bound"));
    ok(scene,"{\"op\":\"set\",\"path\":\"/caption\",\"value\":\"rebound\"}");
    CHECK(any_row(scene,"rebound"));
    bad(scene,"{\"op\":\"set\",\"path\":\"/caption\",\"value\":4}",NULL);
    bad(scene,"{\"op\":\"set\",\"path\":\"/level\",\"value\":-1}",NULL);
    bad(scene,"{\"op\":\"define\",\"path\":\"/x\",\"value\":1,\"binding\":{\"element\":\"title\",\"field\":\"nope\"}}",NULL);
    ok(scene,"{\"op\":\"bind\",\"path\":\"/caption\",\"binding\":null}");
    ok(scene,"{\"op\":\"set\",\"path\":\"/caption\",\"value\":\"free\"}");
    CHECK(any_row(scene,"rebound") && !any_row(scene,"free"));
    ok(scene,"{\"op\":\"trigger\",\"id\":3,\"source\":\"/n\",\"comparison\":\"above\",\"threshold\":5,"
             "\"commands\":[{\"op\":\"label\",\"id\":\"title\",\"text\":\"fired\"},{\"op\":\"set\",\"path\":\"/level\",\"value\":90}]}");
    CHECK(!any_row(scene,"fired"));
    ok(scene,"{\"op\":\"set\",\"path\":\"/n\",\"value\":6}");
    CHECK(any_row(scene,"fired") && value_of(scene,"/level") == 90);
    bad(scene,"{\"op\":\"remove-value\",\"path\":\"/level\"}",NULL);   /* referenced by trigger commands */
    bad(scene,"{\"op\":\"remove-value\",\"path\":\"/n\"}",NULL);       /* referenced by the bar expression */
    ok(scene,"{\"op\":\"remove-value\",\"path\":\"/name\"}");          /* the title no longer reads it */
    argand_scene_destroy(scene);

    /* A component without a setter mounts again but keeps its place among
     * siblings, and a failed transaction that remounted it rolls back exactly. */
    scene = fresh();
    ok(scene,"[{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#101319\"},{\"op\":\"box\",\"id\":\"col\",\"parent\":\"root\",\"kind\":\"column\"},"
             "{\"op\":\"label\",\"id\":\"top\",\"parent\":\"col\",\"text\":\"top\",\"foreground\":\"#ffffff\"},"
             "{\"op\":\"button\",\"id\":\"press\",\"parent\":\"col\",\"label\":\"press\"},"
             "{\"op\":\"label\",\"id\":\"below\",\"parent\":\"col\",\"text\":\"below\",\"foreground\":\"#ffffff\"},"
             "{\"op\":\"checkbox\",\"id\":\"tick\",\"parent\":\"col\",\"label\":\"tick\"}]");
    CHECK(row_has(scene,1,"[press]") && row_has(scene,2,"below") && row_has(scene,3,"tick"));
    ok(scene,"{\"op\":\"button\",\"id\":\"press\",\"label\":\"pressed\"}");
    CHECK(row_has(scene,0,"top") && row_has(scene,1,"[pressed]") && row_has(scene,2,"below") && row_has(scene,3,"tick"));
    before = observe(scene);
    bad(scene,"[{\"op\":\"button\",\"id\":\"press\",\"label\":\"again\"},{\"op\":\"checkbox\",\"id\":\"tick\",\"label\":\"other\"},"
              "{\"op\":\"label\",\"id\":\"below\",\"text\":3}]","$[2].text");
    after = observe(scene);
    CHECK(!strcmp(before,after));
    free(after);
    /* A late failure, after both remounts were realized in the tree. */
    CHECK(argand_scene_register(scene,&(ArgandSceneOp){.name="flaky",.help="",.kind=ARGAND_SCENE_OP_ELEMENT,.fields=flaky_fields,.field_count=2,.check=NULL,.apply=flaky,.user=NULL,.flags=0}) == ARGAND_RESULT_OK);
    ok(scene,"{\"op\":\"flaky\",\"id\":\"f\",\"parent\":\"col\",\"text\":\"last\"}");
    free(before);
    before = observe(scene);
    bad(scene,"[{\"op\":\"button\",\"id\":\"press\",\"label\":\"again\"},{\"op\":\"checkbox\",\"id\":\"tick\",\"label\":\"other\"},"
              "{\"op\":\"flaky\",\"id\":\"f\",\"fail\":true}]","element f.fail");
    after = observe(scene);
    CHECK(!strcmp(before,after) && row_has(scene,1,"[pressed]") && row_has(scene,3,"tick") && row_has(scene,4,"last"));
    free(after);
    free(before);
    argand_scene_destroy(scene);

    /* Viewport, editor and caller content. The editor's document belongs to
     * the element and survives realizations; content comes from a provider. */
    scene = fresh();
    {
        static const ArgandSceneCallback provider = {.name = "stripes", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .paint = {0}, .ink = {0},
                                                     .function = (void (*)(void))stripes, .user = NULL, .signature = "panel-content", .help = "Draws one row of '#'."};
        CHECK(argand_scene_register_callback(scene,&provider) == ARGAND_RESULT_OK);
    }
    ok(scene,"[{\"op\":\"panel\",\"id\":\"root\",\"fill\":\"#101319\"},{\"op\":\"box\",\"id\":\"col\",\"parent\":\"root\",\"kind\":\"column\"},"
             "{\"op\":\"viewport\",\"id\":\"view\",\"parent\":\"col\",\"scrollColumns\":true,\"requested\":{\"columns\":2}},"
             "{\"op\":\"label\",\"id\":\"wide\",\"parent\":\"view\",\"text\":\"abcdefgh------------------------------------------------\",\"foreground\":\"#ffffff\"},"
             "{\"op\":\"editor\",\"id\":\"ed\",\"parent\":\"col\",\"text\":\"draft\",\"lines\":\"single-line\"},"
             "{\"op\":\"content\",\"id\":\"art\",\"parent\":\"col\",\"provider\":\"stripes\"}]");
    (void)any_row(scene,"");   /* A viewport applies its requested scroll on the next publication. */
    CHECK(any_row(scene,"cdefgh") && !any_row(scene,"ab") && any_row(scene,"draft") && any_row(scene,"####"));
    ok(scene,"{\"op\":\"editor\",\"id\":\"ed\",\"text\":\"ignored\",\"wrap\":\"word\"}");
    CHECK(any_row(scene,"draft") && !any_row(scene,"ignored"));
    bad(scene,"{\"op\":\"content\",\"id\":\"x\",\"parent\":\"col\",\"provider\":\"rule-hue\"}","$.provider");
    ok(scene,"{\"op\":\"remove\",\"id\":\"ed\"}");
    CHECK(!any_row(scene,"draft"));
    argand_scene_destroy(scene);

    /* Style rules override element fields by selector, guard and priority. */
    scene = fresh();
    ok(scene,build);
    ok(scene,"[{\"op\":\"label\",\"id\":\"title\",\"role\":\"heading\"},"
             "{\"op\":\"style-rule\",\"id\":1,\"selector\":{\"op\":\"label\",\"role\":\"heading\"},\"style\":{\"text\":\"loud\"},"
             "\"when\":{\"path\":\"/n\",\"comparison\":\"above\",\"value\":5}},"
             "{\"op\":\"style-rule\",\"id\":2,\"priority\":3,\"selector\":{\"op\":\"label\",\"id\":\"title\"},\"style\":{\"text\":\"louder\"},"
             "\"whenExpression\":{\"greaterThan\":[{\"path\":\"/n\"},8]}},"
             "{\"op\":\"style-rule\",\"id\":3,\"selector\":{\"op\":\"progress\"},\"style\":{\"value\":{\"path\":\"/n\",\"inputMin\":0,"
             "\"inputMax\":10,\"outputMin\":0,\"outputMax\":100}}},"
             "{\"op\":\"style-rule\",\"id\":4,\"selector\":{\"op\":\"checkbox\",\"states\":{\"checked\":true}},\"style\":{\"label\":\"on\"}}]");
    CHECK(any_row(scene,"name=lamp") && !any_row(scene,"loud"));
    ok(scene,"{\"op\":\"set\",\"path\":\"/n\",\"value\":6}");
    CHECK(any_row(scene,"loud") && !any_row(scene,"louder"));
    ok(scene,"{\"op\":\"set\",\"path\":\"/n\",\"value\":9}");
    CHECK(any_row(scene,"louder"));
    ok(scene,"{\"op\":\"checkbox\",\"id\":\"check\",\"checked\":true}");
    CHECK(any_row(scene,"[x] on"));
    bad(scene,"{\"op\":\"style-rule\",\"id\":5,\"selector\":{\"op\":\"label\"},\"style\":{\"nope\":1}}","$.style.nope");
    bad(scene,"{\"op\":\"style-rule\",\"id\":5,\"selector\":{\"op\":\"label\"},\"style\":{\"text\":4}}","$.style.text");
    bad(scene,"{\"op\":\"style-rule\",\"id\":5,\"selector\":{\"op\":\"label\"},\"style\":{\"text\":{\"path\":\"/n\",\"inputMin\":0,"
              "\"inputMax\":1,\"outputMin\":0,\"outputMax\":1}}}",NULL);
    ok(scene,"{\"op\":\"remove-style-rule\",\"id\":2}");
    CHECK(any_row(scene,"loud") && !any_row(scene,"louder"));
    {
        /* Rules and their guard truth survive a snapshot. */
        ArgandJsonWriter *w;
        CHECK(argand_json_writer_create(NULL,0,&w) == ARGAND_RESULT_OK && argand_scene_snapshot(scene,w) == ARGAND_RESULT_OK);
        ArgandScene *copy = fresh();
        CHECK(argand_scene_restore(copy,argand_json_writer_view(w)) == ARGAND_RESULT_OK);
        char *a = observe(scene), *b = observe(copy);
        CHECK(!strcmp(a,b) && any_row(copy,"loud"));
        free(a); free(b);
        argand_scene_destroy(copy);
        argand_json_writer_destroy(w);
    }
    argand_scene_destroy(scene);

    /* A list with nothing picked survives a snapshot, and stays as it is when something else in it changes. */
    scene = fresh();
    ok(scene,"{\"op\":\"choice\",\"id\":\"list\",\"kind\":\"list\",\"selected\":-1,\"entries\":[{\"label\":\"one\"},{\"label\":\"two\"}]}");
    ok(scene,"{\"op\":\"choice\",\"id\":\"list\",\"entries\":[{\"label\":\"three\"},{\"label\":\"four\"}]}");
    {
        ArgandJsonWriter *w;
        CHECK(argand_json_writer_create(NULL,0,&w) == ARGAND_RESULT_OK && argand_scene_snapshot(scene,w) == ARGAND_RESULT_OK);
        ArgandScene *copy = fresh();
        const ArgandResult back = argand_scene_restore(copy,argand_json_writer_view(w));
        if (back) fprintf(stderr,"a list with nothing picked: %s\n",argand_scene_error(copy));
        CHECK(back == ARGAND_RESULT_OK);
        char *a = observe(scene), *b = observe(copy);
        CHECK(!strcmp(a,b) && any_row(copy,"three"));
        free(a); free(b);
        /* An older snapshot holds "none" as the number it is in memory. */
        const ArgandByteView now = argand_json_writer_view(w);
        char *old = malloc(now.count + 32);
        const char *none = old ? strstr(now.data,"\"selected\":-1") : NULL, *live = strstr(now.data,"\"live\"");
        while (none && live && none < live) none = strstr(none + 1,"\"selected\":-1");
        CHECK(none && live);
        if (none && live) {
            const size_t before = (size_t)(none - now.data) + 11;
            memcpy(old,now.data,before);
            const size_t count = before + (size_t)snprintf(old + before,now.count + 32 - before,"18446744073709551616%.*s",(int)(now.count - before - 2),none + 13);
            CHECK(argand_scene_restore(copy,(ArgandByteView){old,count}) == ARGAND_RESULT_OK && any_row(copy,"three"));
        }
        free(old);
        argand_scene_destroy(copy);
        argand_json_writer_destroy(w);
    }
    argand_scene_destroy(scene);

    /* Dispatch: a click becomes an element event that fires a trigger. */
    scene = fresh();
    ok(scene,build);
    CHECK(argand_scene_advance(scene,1000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene,size,&frame) == ARGAND_RESULT_OK);
    const ArgandEvent down = {.kind=ARGAND_EVENT_POINTER_DOWN,.at=2000,.data={.pointer = {.id=1,.position={1,2},.button=ARGAND_BUTTON_PRIMARY,.pressed=ARGAND_BUTTON_PRIMARY,.has_position=true,.modifiers=0}}};
    const ArgandEvent up = {.kind=ARGAND_EVENT_POINTER_UP,.at=2100,.data={.pointer = {.id=1,.position={1,2},.button=ARGAND_BUTTON_PRIMARY,.pressed=0,.has_position=true,.modifiers=0}}};
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene,&down,(ArgandByteView){0},NULL,&routed) == ARGAND_RESULT_OK);
    CHECK(argand_scene_dispatch(scene,&up,(ArgandByteView){0},NULL,&routed) == ARGAND_RESULT_OK);
    CHECK(value_of(scene,"/clicks") == 1);
    CHECK(any_row(scene,"[x] go"));

    /* Snapshot mid-run, then restore into a fresh scene and continue: both
     * runs end in the same info, snapshot and frame. */
    ok(scene,"[{\"op\":\"define\",\"path\":\"/t\"},{\"op\":\"trigger\",\"id\":2,\"source\":\"/t\",\"comparison\":\"below\","
             "\"threshold\":100,\"edge\":\"level\",\"cooldownMs\":50,\"target\":\"/t\",\"action\":\"increment\",\"value\":7},"
             "{\"op\":\"schedule\",\"id\":5,\"atUs\":300000,\"command\":{\"op\":\"set\",\"path\":\"/name\",\"value\":\"late\"}},"
             "{\"op\":\"label\",\"id\":\"clock\",\"parent\":\"col\",\"text\":{\"expression\":{\"concat\":[\"t\",{\"if\":{\"condition\":"
             "{\"greaterThan\":[{\"time\":\"ms\"},250]},\"then\":\"+\",\"else\":\"-\"}}]}},\"foreground\":\"#ffffff\"},"
             "{\"op\":\"emit-intent\",\"event\":\"/host/ping\",\"value\":2,\"payload\":{\"k\":[1,2]}}]");
    CHECK(argand_scene_advance(scene,120000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    ArgandJsonWriter *snap;
    CHECK(argand_json_writer_create(NULL,0,&snap) == ARGAND_RESULT_OK && argand_scene_snapshot(scene,snap) == ARGAND_RESULT_OK);
    CHECK(argand_scene_advance(scene,400000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    char *uninterrupted = observe(scene);
    CHECK(any_row(scene,"name=late") && any_row(scene,"t+") && !any_row(scene,"t-") && value_of(scene,"/t") > 7);
    ArgandScene *resumed = fresh();
    if (argand_scene_restore(resumed,argand_json_writer_view(snap))) { fprintf(stderr,"restore: %s\n",argand_scene_error(resumed)); return EXIT_FAILURE; }
    CHECK(argand_scene_advance(resumed,400000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    char *continued = observe(resumed);
    if (strcmp(uninterrupted,continued)) {
        size_t k = 0;
        while (uninterrupted[k] == continued[k]) k++;
        fprintf(stderr,"resumed run differs at %zu\n%.300s\n%.300s\n",k,uninterrupted + (k > 150 ? k - 150 : 0),
                continued + (k > 150 ? k - 150 : 0));
        return EXIT_FAILURE;
    }
    /* A restore that fails leaves the scene as it was. */
    before = observe(resumed);
    static const char *const broken[] = {
        "{}", "[]", "{\"format\":\"argand-scene-snapshot\",\"version\":2}",
        "{\"format\":\"argand-scene-snapshot\",\"version\":1,\"timeUs\":0,\"step\":0,\"nextIntent\":1,\"nextSequence\":0,"
        "\"nextOrder\":1,\"values\":[],\"elements\":[{\"op\":\"label\",\"order\":0,\"args\":{\"id\":\"a\",\"text\":5}}],"
        "\"triggers\":[],\"pending\":[],\"intents\":[]}",
    };
    for (size_t i = 0; i < sizeof broken / sizeof *broken; i++)
        CHECK(argand_scene_restore(resumed,(ArgandByteView){broken[i],strlen(broken[i])}) != ARGAND_RESULT_OK);
    after = observe(resumed);
    CHECK(!strcmp(before,after));
    free(before); free(after); free(uninterrupted); free(continued);
    /* Time is monotonic; a snapshot seeks back. */
    CHECK(argand_scene_advance(resumed,1000,ARGAND_MOTION_FULL) == ARGAND_RESULT_OUT_OF_RANGE);
    if (argand_scene_restore(resumed,argand_json_writer_view(snap))) { fprintf(stderr,"seek: %s\n",argand_scene_error(resumed)); return EXIT_FAILURE; }
    CHECK(argand_scene_time(resumed) == 120000);

    /* The help document describes every op and the callbacks. */
    CHECK(argand_scene_help(resumed,snap) == ARGAND_RESULT_OK);
    ArgandJson *help;
    const ArgandJsonLimits large = {.bytes = 0, .tokens = 1u << 22, .depth = 0};  /* The whole vocabulary is beyond the stock token limit. */
    CHECK(argand_json_parse(NULL,argand_json_writer_view(snap),&large,&help,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_json_token(help,argand_json_field(help,0,"operations"))->count >= 30);
    argand_json_destroy(help);
    argand_json_writer_destroy(snap);
    argand_scene_destroy(resumed);
    argand_scene_destroy(scene);
    puts("scene ok");
    return 0;
}
