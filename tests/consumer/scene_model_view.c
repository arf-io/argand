/* The model-view op's camera fields are in radians and bounded the way the
 * component validates them, so a document in degrees is refused with the
 * field named, and the vocabulary says so. */
#include <argand/scene.h>
#include <argand/scene_spatial.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene model view line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const char mesh[] =
    "{\"op\":\"mesh\",\"id\":\"m\",\"obj\":\"v 0 1 0\\nv 1 0 1\\nv 1 0 -1\\nv -1 0 0\\nf 1 2 3\\nf 1 3 4\\nf 1 4 2\\nf 2 4 3\\n\"}";

static ArgandScene *scene_with_mesh(void)
{
    ArgandScene *scene = NULL;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_spatial(scene));
    OK(argand_scene_command(scene, (ArgandByteView){mesh, strlen(mesh)}));
    return scene;
}

static ArgandResult view(ArgandScene *scene, const char *fields)
{
    char command[512];
    snprintf(command, sizeof command, "{\"op\":\"model-view\",\"id\":\"v\",\"mesh\":\"m\",%s}", fields);
    return argand_scene_command(scene, (ArgandByteView){command, strlen(command)});
}

static bool drawn(ArgandScene *scene, const char *command, ArgandCellStyle out[200])
{
    if (argand_scene_command(scene, (ArgandByteView){command, strlen(command)}) != ARGAND_RESULT_OK) return false;
    const ArgandFrame *frame = NULL;
    OK(argand_scene_render(scene, (ArgandCellSize){20, 10}, &frame));
    for (int32_t i = 0; i < 200; ++i) {
        ArgandCellView cell;
        OK(argand_frame_cell(frame, (ArgandCellPoint){i % 20, i / 20}, &cell));
        out[i] = cell.style;
    }
    return true;
}

static bool like(const ArgandCellStyle a[200], const ArgandCellStyle b[200])
{
    for (int i = 0; i < 200; ++i)
        if (memcmp(&a[i].background, &b[i].background, sizeof a[i].background) || memcmp(&a[i].foreground, &b[i].foreground, sizeof a[i].foreground)) return false;
    return true;
}

/* A model reflects the backdrop beneath it, or the one that it names. */
static void mirrors(void)
{
    ArgandScene *scene = scene_with_mesh();
    ArgandCellStyle plain[200], own[200], named[200], bare[200], other[200], off[200];
    CHECK(drawn(scene, "[{\"op\":\"box\",\"id\":\"page\",\"kind\":\"stack\"},"
                "{\"op\":\"backdrop\",\"id\":\"sky\",\"parent\":\"page\",\"preferred\":{\"columns\":20,\"rows\":10},\"layers\":[{\"kind\":\"stars\",\"stars\":{\"source\":\"list\",\"count\":4000,\"output\":\"dots\"}}]},"
                "{\"op\":\"backdrop\",\"id\":\"void\",\"parent\":\"page\",\"preferred\":{\"columns\":20,\"rows\":10},\"layers\":[]},"
                "{\"op\":\"model-view\",\"id\":\"v\",\"parent\":\"page\",\"mesh\":\"m\",\"elevation\":0.3,\"azimuth\":0.6,\"tint\":\"#c8c8c8\",\"background\":\"#000000\"}]", plain));
    /* The nearest one is empty: the model is black. */
    CHECK(drawn(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"mirror\":{\"strength\":1}}", bare) && !like(plain, bare));
    CHECK(drawn(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"mirror\":{\"strength\":1,\"of\":\"sky\"}}", named) && !like(bare, named) && !like(plain, named));
    CHECK(drawn(scene, "{\"op\":\"remove\",\"id\":\"void\"}", other) && drawn(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"mirror\":{\"strength\":1,\"of\":null}}", own) && like(own, named));
    CHECK(drawn(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"mirror\":{\"strength\":0}}", off) && like(plain, off));
    /* Refused with the field named, and nothing changes. */
    static const struct { const char *mirror, *says; } wrong[] = {
        {"{\"strength\":1.5}", "strength"}, {"{\"strength\":-1}", "strength"}, {"{\"strength\":1,\"of\":\"nobody\"}", "of"}, {"{\"strength\":1,\"of\":\"page\"}", ""}};
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; ++i) {
        char command[200];
        snprintf(command, sizeof command, "{\"op\":\"model-view\",\"id\":\"v\",\"mirror\":%s}", wrong[i].mirror);
        CHECK(!drawn(scene, command, other));
        CHECK(strstr(argand_scene_error(scene), wrong[i].says));
    }
    CHECK(drawn(scene, "{\"op\":\"model-view\",\"id\":\"v\",\"azimuth\":0.6}", other) && like(plain, other));
    argand_scene_destroy(scene);
}

int main(void)
{
    mirrors();
    ArgandScene *scene = scene_with_mesh();
    /* Degrees where radians belong: refused, and the error names the field. */
    CHECK(view(scene, "\"elevation\":18") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "elevation") != NULL);
    CHECK(view(scene, "\"light\":{\"ambient\":35}") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "ambient") != NULL);
    CHECK(view(scene, "\"fieldOfView\":3") != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "fieldOfView") != NULL);
    CHECK(view(scene, "\"distance\":-1") != ARGAND_RESULT_OK);
    /* The same view in radians is accepted and draws. */
    OK(view(scene, "\"elevation\":0.32,\"azimuth\":0.6,\"distance\":4.4,\"fieldOfView\":0.9,\"light\":{\"direction\":[0.4,0.8,0.5],\"ambient\":0.35},"
                   "\"tint\":\"#69a9a5\",\"draw\":\"faces-and-wire\",\"wire\":\"#eeedf8\""));
    /* A moving elevation is checked where it resolves: an expression of time
     * that leaves the range is refused when it does. */
    OK(view(scene, "\"elevation\":{\"expression\":{\"multiply\":[{\"time\":\"s\"},0.5]}}"));
    OK(argand_scene_advance(scene, 1000000, ARGAND_MOTION_FULL));
    CHECK(argand_scene_advance(scene, 4000000, ARGAND_MOTION_FULL) != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);

    /* A file that does not read says which line and why. */
    scene = scene_with_mesh();
    static const struct { const char *command, *says; } refused[] = {
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 0 0 0\\nv 1 0 0\\nv 0 1 0\\nf 1 2 4\\n\"}", "OBJ line 4: a face names a vertex"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"# a comment\\r\\nv 0 0 zero\\r\\n\"}", "OBJ line 2: a coordinate is missing or is not a number"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 0 0 0\\nv 1 0 0\\ncurv 1 2\\n\"}", "OBJ line 3: a statement this reader does not take"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 0 0 0\\nv 1 0 0\\nf 1 2\\n\"}", "OBJ line 3: a face has fewer than three corners"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 0 0 0 0.5 0.5\\n\"}", "OBJ line 1: a vertex colour needs three channels"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"vt 0 0 0 7\\n\"}", "OBJ line 1: the line has more values than it takes"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 0 0 0\\nv 1 0 0\\nv 1 1 1\\nv 0 1 0\\nf 1 2 3 4\\n\",\"strictPolygons\":true}",
         "OBJ line 5: a polygon is not flat or crosses itself"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 1.25 0 0\\n\",\"maxNumberBytes\":3}", "OBJ line 1: a number is longer than maxNumberBytes"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"obj\":\"v 0 0 0\\nv 1 0 0\\nv 1 1 0\\nv 0 1 0\\nf 1 2 3 4\\n\",\"maxFaceVertices\":3}",
         "OBJ line 5: a face has more corners than maxFaceVertices"},
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"objBase64\":\"not base64!\"}", "objBase64: Not base64"},
        /* "v 0 0 0\nf 1 1 9\n" */
        {"{\"op\":\"mesh\",\"id\":\"bad\",\"objBase64\":\"diAwIDAgMApmIDEgMSA5Cg==\"}", "OBJ line 2: a face names a vertex"},
    };
    for (size_t i = 0; i < sizeof refused / sizeof refused[0]; ++i) {
        CHECK(argand_scene_command(scene, (ArgandByteView){refused[i].command, strlen(refused[i].command)}) != ARGAND_RESULT_OK);
        if (!strstr(argand_scene_error(scene), refused[i].says)) fprintf(stderr, "got: %s\n", argand_scene_error(scene));
        CHECK(strstr(argand_scene_error(scene), refused[i].says) != NULL);
    }
    /* What a real exporter writes reads: CRLF, groups, materials, vt and vn, negative indices, quads. */
    static const char real[] =
        "{\"op\":\"mesh\",\"id\":\"real\",\"obj\":\"# exported\\r\\nmtllib scene.mtl\\r\\no Box\\r\\nv 1 1 -1\\r\\nv 1 -1 -1\\r\\nv 1 1 1\\r\\nv 1 -1 1\\r\\n"
        "vt 0 0\\r\\nvt 1 0\\r\\nvt 1 1\\r\\nvt 0 1\\r\\nvn 1 0 0\\r\\nusemtl Material\\r\\ns off\\r\\nf -4/-4/-1 -2/-3/-1 -1/-2/-1 -3/-1/-1\\r\\n\"}";
    OK(argand_scene_command(scene, (ArgandByteView){real, strlen(real)}));
    argand_scene_destroy(scene);

    /* distance zero fits the mesh, wherever it sits and however large it is: a box far from the origin, 500 units
     * across, fills the view about as a unit box at the origin does. */
    int filled[2];
    for (int pass = 0; pass < 2; ++pass) {
        const double scale = pass ? 500.0 : 1.0, shift = pass ? 1000.0 : 0.0;
        char obj[600];
        int n = 0;
        for (int k = 0; k < 8; ++k)
            n += snprintf(obj + n, sizeof obj - (size_t)n, "v %g %g %g\\n", shift + scale * (k & 1 ? 1 : -1),
                          shift + scale * (k & 2 ? 1 : -1), shift + scale * (k & 4 ? 1 : -1));
        snprintf(obj + n, sizeof obj - (size_t)n, "f 1 2 4 3\\nf 5 7 8 6\\nf 1 5 6 2\\nf 3 4 8 7\\nf 1 3 7 5\\nf 2 6 8 4\\n");
        char command[1200];
        snprintf(command, sizeof command, "[{\"op\":\"mesh\",\"id\":\"box\",\"obj\":\"%s\"},{\"op\":\"model-view\",\"id\":\"v\",\"mesh\":\"box\","
                 "\"distance\":0,\"azimuth\":0.6,\"elevation\":0.3,\"draw\":\"faces\",\"tint\":\"#ffffff\"}]", obj);
        OK(argand_scene_create(NULL, NULL, &scene));
        OK(argand_scene_register_stock(scene));
        OK(argand_scene_register_spatial(scene));
        OK(argand_scene_command(scene, (ArgandByteView){command, strlen(command)}));
        OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
        const ArgandFrame *frame = NULL;
        OK(argand_scene_render(scene, (ArgandCellSize){40, 20}, &frame));
        filled[pass] = 0;
        for (int y = 0; y < 20; ++y)
            for (int x = 0; x < 40; ++x) {
                ArgandCellView cell;
                if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK && (cell.glyph.count || cell.style.background.alpha)) ++filled[pass];
            }
        argand_scene_destroy(scene);
    }
    if (getenv("MODEL_FIT_DEBUG")) fprintf(stderr, "fit: %d %d\n", filled[0], filled[1]);
    CHECK(filled[0] > 80 && filled[1] > 80);
    CHECK(filled[1] * 10 > filled[0] * 8 && filled[1] * 8 < filled[0] * 10);

    /* The vocabulary carries the range and the unit. */
    scene = scene_with_mesh();
    ArgandJsonWriter *writer = NULL;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_help(scene, writer));
    const ArgandByteView help = argand_json_writer_view(writer);
    char *text = malloc(help.count + 1);
    CHECK(text);
    memcpy(text, help.data, help.count);
    text[help.count] = 0;
    const char *op = strstr(text, "\"op\":\"model-view\"");
    CHECK(op);
    const char *elevation = strstr(op, "\"name\":\"elevation\"");
    CHECK(elevation);
    const char *end = strchr(elevation, '}');
    CHECK(end);
    char record[400] = "";
    const size_t n = (size_t)(end - elevation) < sizeof record - 1 ? (size_t)(end - elevation) : sizeof record - 1;
    memcpy(record, elevation, n);
    CHECK(strstr(record, "\"minimum\":-1.57") != NULL);
    CHECK(strstr(record, "\"maximum\":1.57") != NULL);
    CHECK(strstr(record, "radians") != NULL);
    free(text);
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
    puts("scene model view: ok");
    return 0;
}
