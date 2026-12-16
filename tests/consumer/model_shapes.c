/* A model in the characters of ARGAND_GLYPHS_SHAPES: what the SDK's own painter draws, and what the view does with a painter
 * that works, refuses, is lost between two pictures, or is taken away. */
#include <argand/model_view.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "model shapes line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define BYTES(text) ((ArgandByteView){text, sizeof(text) - 1})

enum { COLUMNS = 24, ROWS = 10 };
static const ArgandCellSize screen = {COLUMNS, ROWS};
static const ArgandMountOptions plain = {.enabled = true, .hit_testable = true};
static const char cube[] = "v -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
    "f 1 3 2\nf 1 4 3\nf 5 6 7\nf 5 7 8\nf 1 2 6\nf 1 6 5\nf 4 7 3\nf 4 8 7\nf 1 5 8\nf 1 8 4\nf 2 3 7\nf 2 7 6\n";

/* The SDK's own painter, counted, and failing when it is told to. */
typedef struct Watched {
    ArgandShaderPainter own;
    int loads, draws, releases;
    bool refuse_load, refuse_draw;
    ArgandPaintedKind kind;
} Watched;

static ArgandResult watched_load(void *context, ArgandPaintedKind kind, const ArgandPaintedVertex *vertices, size_t count, void **model)
{
    Watched *w = context;
    if (w->refuse_load) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    ++w->loads;
    w->kind = kind;
    return w->own.load_model(w->own.context, kind, vertices, count, model);
}
static ArgandResult watched_draw(void *context, void *model, const ArgandPaintedView *view, ArgandRgba *pixels)
{
    Watched *w = context;
    if (w->refuse_draw) return ARGAND_RESULT_CALLBACK_FAILED;
    ++w->draws;
    return w->own.draw_model(w->own.context, model, view, pixels);
}
static void watched_release(void *context, void *model)
{
    Watched *w = context;
    ++w->releases;
    w->own.release_model(w->own.context, model);
}
static ArgandShaderPainter painter_of(Watched *w)
{
    return (ArgandShaderPainter){.context = w, .load_model = watched_load, .draw_model = watched_draw, .release_model = watched_release};
}

typedef struct Shown { char glyph[8]; ArgandCellStyle style; } Shown;

static void show(ArgandTree *tree, Shown out[COLUMNS * ROWS])
{
    OK(argand_tree_publish(tree, screen));
    memset(out, 0, COLUMNS * ROWS * sizeof *out);
    for (int k = 0; k < COLUMNS * ROWS; ++k) {
        ArgandCellView cell;
        OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){k % COLUMNS, k / COLUMNS}, &cell));
        CHECK(cell.glyph.count < sizeof out[k].glyph);
        if (cell.glyph.count) memcpy(out[k].glyph, cell.glyph.data, cell.glyph.count);
        out[k].style = cell.style;
    }
}
static bool same(const Shown *a, const Shown *b) { return !memcmp(a, b, COLUMNS * ROWS * sizeof *a); }
/* How many cells have a character, and are not only a ground. */
static int drawn(const Shown *shown)
{
    int count = 0;
    for (int k = 0; k < COLUMNS * ROWS; ++k) count += shown[k].glyph[0] && shown[k].glyph[0] != ' ';
    return count;
}

static ArgandModelViewOptions shaped(const ArgandSpatialMesh *mesh)
{
    ArgandModelViewOptions options = argand_model_view_options(mesh);
    options.sample.mode = ARGAND_SAMPLE_SHAPES;
    return options;
}

static void painters(const ArgandSpatialMesh *mesh)
{
    static Shown own[COLUMNS * ROWS], other[COLUMNS * ROWS], turned[COLUMNS * ROWS];
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    ArgandNodeId node;
    ArgandModelViewOptions options = shaped(mesh);
    OK(argand_model_view_mount(tree, (ArgandNodeId){0}, plain, &options, &node));
    show(tree, own);
    CHECK(drawn(own) > 20);

    /* The same cells from a painter that is given, which has the model once and draws what has changed. */
    Watched watched = {.own = argand_model_painter(NULL)};
    options.painter = painter_of(&watched);
    OK(argand_model_view_set(tree, node, &options));
    show(tree, other);
    CHECK(same(own, other) && watched.loads == 1 && watched.draws == 1 && watched.kind == ARGAND_PAINTED_TRIANGLES);
    options.azimuth += 0.4;
    OK(argand_model_view_set(tree, node, &options));
    show(tree, turned);
    CHECK(!same(own, turned) && watched.loads == 1 && watched.draws == 2);

    /* Lost: the picture is drawn all the same, in the same paint, and nobody asks it again. */
    options.azimuth -= 0.4;
    watched.refuse_draw = true;
    OK(argand_model_view_set(tree, node, &options));
    show(tree, other);
    CHECK(same(own, other) && watched.draws == 2 && watched.releases == 1);
    watched.refuse_draw = false;
    options.azimuth += 0.4;
    OK(argand_model_view_set(tree, node, &options));
    show(tree, other);
    CHECK(same(turned, other) && watched.draws == 2);
    argand_tree_destroy(tree);
    CHECK(watched.loads == watched.releases);

    /* One that refuses the model. */
    watched = (Watched){.own = argand_model_painter(NULL), .refuse_load = true};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_model_view_mount(tree, (ArgandNodeId){0}, plain, &options, &node));
    show(tree, other);
    CHECK(same(turned, other) && !watched.loads && !watched.draws && !watched.releases);
    argand_tree_destroy(tree);

    /* A record that has only part of a painter of models is refused. */
    OK(argand_tree_create(NULL, &tree));
    options.painter.draw_model = NULL;
    CHECK(argand_model_view_mount(tree, (ArgandNodeId){0}, plain, &options, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.painter = (ArgandShaderPainter){.release_model = watched_release};
    CHECK(argand_model_view_mount(tree, (ArgandNodeId){0}, plain, &options, &node) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
}

/* The style of a tree asks for the shapes as well; lines and points are handed over as such; a hit is found where the
 * model is; another model is loaded in the place of the first. */
static void styles(const ArgandSpatialMesh *mesh)
{
    static Shown faces[COLUMNS * ROWS], again[COLUMNS * ROWS];
    Watched watched = {.own = argand_model_painter(NULL)};
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    ArgandNodeId node;
    ArgandModelViewOptions options = argand_model_view_options(mesh);
    options.painter = painter_of(&watched);
    OK(argand_model_view_mount(tree, (ArgandNodeId){0}, plain, &options, &node));
    show(tree, faces);
    CHECK(!watched.loads);                      /* Braille, which the raster draws. */
    OK(argand_tree_set_glyph_style(tree, ARGAND_GLYPHS_SHAPES));
    show(tree, faces);
    CHECK(watched.loads == 1 && drawn(faces) > 20);
    bool found = false;
    ArgandSpatialCellHit hit;
    OK(argand_model_view_hit(tree, node, (ArgandCellPoint){COLUMNS / 2, ROWS / 2}, &found, &hit));
    CHECK(found);
    OK(argand_model_view_hit(tree, node, (ArgandCellPoint){0, 0}, &found, &hit));
    CHECK(!found);

    const struct { ArgandModelDraw draw; ArgandPaintedKind kind; } kinds[] = {{ARGAND_MODEL_WIRE, ARGAND_PAINTED_LINES}, {ARGAND_MODEL_POINTS, ARGAND_PAINTED_POINTS}};
    for (size_t i = 0; i < 2; ++i) {
        options.draw = kinds[i].draw;
        OK(argand_model_view_set(tree, node, &options));
        show(tree, again);
        CHECK(watched.kind == kinds[i].kind && watched.loads == 2 + (int)i && watched.releases == 1 + (int)i && drawn(again) && !same(faces, again));
    }
    /* Faces with their edges are the raster's, also in this style. */
    options.draw = ARGAND_MODEL_FACES_AND_WIRE;
    const int loads = watched.loads, draws = watched.draws;
    OK(argand_model_view_set(tree, node, &options));
    show(tree, again);
    CHECK(watched.loads == loads && watched.draws == draws && drawn(again) > 20);

    options.draw = ARGAND_MODEL_FACES;
    options.tint = (ArgandRgba){255, 0, 0, 255};
    OK(argand_model_view_set(tree, node, &options));
    show(tree, again);
    CHECK(!same(faces, again));
    for (int k = 0; k < COLUMNS * ROWS; ++k) if (again[k].glyph[0] && again[k].glyph[0] != ' ') CHECK(again[k].style.foreground.green < 8);
    argand_tree_destroy(tree);
    CHECK(watched.loads == watched.releases);
}

/* With any allocation refused the tree says so or draws, and gives back all it took. */
typedef struct Meter { size_t live; long left; } Meter;
static void *metered(void *context, size_t size, size_t alignment)
{
    Meter *m = context;
    (void)alignment;
    if (m->left == 0) return NULL;
    if (m->left > 0) --m->left;
    void *memory = malloc(size);
    if (memory) m->live += size;
    return memory;
}
static void unmetered(void *context, void *memory, size_t size, size_t alignment)
{
    Meter *m = context;
    (void)alignment;
    if (memory) m->live -= size;
    free(memory);
}

static void short_of_memory(const ArgandSpatialMesh *mesh)
{
    bool whole = false;
    for (long allowed = 0; allowed < 400 && !whole; ++allowed) {
        Meter meter = {.left = allowed};
        const ArgandAllocator allocator = {.context = &meter, .allocate = metered, .release = unmetered};
        ArgandTree *tree = NULL;
        ArgandResult result = argand_tree_create(&allocator, &tree);
        if (!result) {
            ArgandNodeId node;
            const ArgandModelViewOptions options = shaped(mesh);
            result = argand_model_view_mount(tree, (ArgandNodeId){0}, plain, &options, &node);
            if (!result) result = argand_tree_publish(tree, screen);
            whole = !result;
            argand_tree_destroy(tree);
        }
        CHECK(result == ARGAND_RESULT_OK || result == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!meter.live);
    }
    CHECK(whole);
}

int main(void)
{
    ArgandSpatialMesh *mesh;
    OK(argand_spatial_mesh_decode_obj(NULL, BYTES(cube), &mesh));
    painters(mesh);
    styles(mesh);
    short_of_memory(mesh);
    argand_spatial_mesh_destroy(mesh);
    return 0;
}
