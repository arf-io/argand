/* argand-play: one screen, the whole window: an exhibit of the Gallery, or a
 * scene document of your own.
 *
 * This is the reference player. The players in the other languages
 * (apps/players/<language>) load the same documents, run the same feeds and
 * must produce the same cells: `--dump` writes a frame to compare.
 *
 *   argand-play ID                         in a terminal
 *   argand-play ID --serve [PORT]          and in a browser
 *   argand-play ID --size 120x36 --fps 60 --seconds 2 --dump out.cells
 *   argand-play --list
 *   argand-play build-argand-now           a build that was recorded, on the
 *                                          screen that command shows it on
 *   argand-play FILE.json                  a scene document: an array of commands,
 *                                          or {"title", "size", "palette", "steps"}
 *   argand-play --expand PACK.json COMPONENT [ID [PALETTE]]
 *                                          the commands a pack's component is;
 *                                          for COMPONENT '*', of each of them
 *   argand-play --vocabulary               every command and its fields, as JSON
 *
 * F4 in a window, a terminal or a browser opens the sheet that changes how it
 * is shown: what its pictures are drawn with and its colours.
 *
 * Headless time is exact: frame k is fed, advanced and rendered at
 * k * 1000000 / fps microseconds, k = 0, 1, ... and the last frame is dumped. */
#include <argand/abi.h>

#include "exhibit.h"
#include "look.h"
#include "kit.h"

#include <argand/json.h>
#include <argand/scene_graph.h>
#include <argand/scene_simulation.h>
#include <argand/scene_spatial.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* apps/front/building.c: not in the Gallery. */
extern const ExhibitSpec exhibit_building;

typedef struct Player {
    ArgandTree *tree;
    ArgandNodeId shell, stage;
    Exhibit exhibit;
    LookSheet *sheet;
    bool looked;
    ArgandGlyphStyle asked;                 /* what the host last had it drawn with */
    ArgandTimeUs now;
} Player;

static void show(void *user, const Look *look)
{
    Player *player = user;
    LookColors colors;
    const bool other = look_find(look->colors, &colors, NULL);
    player->exhibit.look = *look;
    (void)exhibit_show(&player->exhibit, other ? &colors.page : NULL, look->style);
    if (other) argand_kit_story_show(&colors.page, player->now);
    else argand_kit_story_set(player->exhibit.spec->story, player->now);
}
static void shown(void *user) { (void)user; }

static ArgandResult stage_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *preferred)
{
    (void)state; (void)context;
    *preferred = (ArgandCellSize){constraints.columns.bounded ? constraints.columns.max : 120,
                                  constraints.rows.bounded ? constraints.rows.max : 36};
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state; (void)context; (void)assigned;
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    const Player *player = state;
    const ArgandKitInk ink = argand_kit_ink(paint, assigned);
    if (player->exhibit.failed) argand_kit_text(&ink, 2, 1, player->exhibit.error, argand_kit_now()->bad);
    else argand_kit_blit(&ink, 0, 0, argand_kit_w(&ink), argand_kit_h(&ink), player->exhibit.frame, 1.0);
    return ARGAND_RESULT_OK;
}

static ArgandResult stage_event(void *state, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Player *player = state;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    const ArgandKeyInput pressed = event->data.key;
    if (event->kind == ARGAND_EVENT_KEY && (pressed.modifiers & ARGAND_MOD_CONTROL) && (pressed.key == 'q' || pressed.key == 'c')) {
        argand_kit_app_quit();
        return ARGAND_RESULT_OK;
    }
    /* Between the key that opens the sheet and the next picture, the keys still come here. */
    if (look_sheet_is_open(player->sheet) || look_key(event)) {
        ArgandCellPoint at;
        if (look_sheet_is_open(player->sheet)) look_sheet_event(player->sheet, event, argand_event_local_position(context, &at) ? &at : NULL, reply);
        else look_sheet_open(player->sheet, player->exhibit.spec, &player->exhibit.look, player->now);
        reply->consume = true;
        return ARGAND_RESULT_OK;
    }
    const bool used = exhibit_dispatch(&player->exhibit, event);
    if (event->kind == ARGAND_EVENT_POINTER_DOWN) reply->capture = ARGAND_CAPTURE_TAKE;
    if (event->kind == ARGAND_EVENT_POINTER_UP) reply->capture = ARGAND_CAPTURE_RELEASE;
    /* A typing key the exhibit did not use stays unconsumed, so its text follows and reaches the exhibit. */
    reply->consume = used || !argand_kit_key_types(event);
    reply->invalidate = ARGAND_INVALIDATE_PAINT;
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps stage_ops = {.measure = stage_measure, .layout = stage_layout, .paint = stage_paint, .event = stage_event};

static void frame(void *user, ArgandTimeUs now, ArgandCellSize size)
{
    Player *player = user;
    const unsigned long renders = argand_kit_scene_renders(false), kept = argand_kit_scene_renders(true);
    const bool failed = player->exhibit.failed;
    player->now = now;
    if (!player->looked) {
        player->looked = true;
        looks_open();
        Look look = looks_of(player->exhibit.spec->id);
        /* A host may hang it in colours of its own, where nobody has chosen any. */
        const char *colors = getenv("ARGAND_KIT_COLORS");
        if (colors && !look.colors[0] && strlen(colors) < sizeof look.colors) strcpy(look.colors, colors);
        if (look.style || look.colors[0]) show(player, &look);
    }
    if (argand_kit_app_glyphs() != player->asked) {
        Look look = player->exhibit.look;
        look.style = player->asked = argand_kit_app_glyphs();
        show(player, &look);
    }
    argand_kit_story_tick(now);
    look_sheet_update(player->sheet, now, size);
    exhibit_advance(&player->exhibit, now, size);
    if (!argand_tree_focus(player->tree).tree) (void)argand_tree_set_focus(player->tree, player->stage);
    /* The exhibit's last frame stands where nothing in it asked to be drawn again. */
    if (argand_kit_scene_renders(false) - renders == argand_kit_scene_renders(true) - kept && renders &&
        failed == player->exhibit.failed && !argand_kit_app_every_frame()) return;
    (void)argand_tree_invalidate(player->tree, player->stage, ARGAND_INVALIDATE_PAINT);
}

/* ---- a document of one's own ------------------------------------------ */

enum { DOCUMENT_LIMIT = 16 << 20, VOCABULARY_LIMIT = 64 << 20 };

/* A screen that no exhibit is: what is in the file, and the words in it that say how it is shown. */
typedef struct Own { ExhibitSpec spec; ArgandCellSize size; char title[96]; char *text; } Own;

static bool own_open(Own *own, const char *path)
{
    size_t bytes = 0;
    bool there = false;
    char *text = argand_kit_file_read(path, DOCUMENT_LIMIT, &bytes, &there);
    if (!text) {
        fprintf(stderr, "argand-play: %s %s\n", path, there ? "cannot be read, or is larger than 16 MiB" : "is not there");
        return false;
    }
    const ArgandJsonLimits limits = {.bytes = DOCUMENT_LIMIT, .tokens = 1u << 21, .depth = 64};
    ArgandJson *json = NULL;
    ArgandJsonError error = {0};
    if (argand_json_parse(NULL, (ArgandByteView){text, bytes}, &limits, &json, &error) != ARGAND_RESULT_OK) {
        fprintf(stderr, "argand-play: %s: no JSON at byte %zu: %s\n", path, error.offset, error.message);
        free(text);
        return false;
    }
    const bool list = argand_json_token(json, 0)->type == ARGAND_JSON_ARRAY;
    const uint32_t steps = list ? 0 : argand_json_field(json, 0, "steps"), size = list ? ARGAND_JSON_NONE : argand_json_field(json, 0, "size"),
                   title = list ? ARGAND_JSON_NONE : argand_json_field(json, 0, "title"), palette = list ? ARGAND_JSON_NONE : argand_json_field(json, 0, "palette");
    const char *wrong = NULL;
    if (steps == ARGAND_JSON_NONE || argand_json_token(json, steps)->type != ARGAND_JSON_ARRAY) wrong = "it has no array of commands, nor one under \"steps\"";
    own->size = (ArgandCellSize){80, 24};
    if (!wrong && size != ARGAND_JSON_NONE) {
        const ArgandJsonToken *t = argand_json_token(json, size);
        double parts[2] = {0, 0};
        uint32_t at = t->type == ARGAND_JSON_ARRAY && t->count == 2 ? argand_json_first(json, size) : ARGAND_JSON_NONE;
        for (int i = 0; i < 2 && at != ARGAND_JSON_NONE; ++i, at = argand_json_after(json, size, at)) parts[i] = argand_json_token(json, at)->number;
        if (parts[0] >= 1 && parts[0] <= 512 && parts[1] >= 1 && parts[1] <= 256) own->size = (ArgandCellSize){(uint32_t)parts[0], (uint32_t)parts[1]};
        else wrong = "its \"size\" is not [columns, rows], to 512 by 256";
    }
    size_t story = 0;
    char name[64] = "";
    if (!wrong && palette != ARGAND_JSON_NONE &&
        (argand_json_token(json, palette)->type != ARGAND_JSON_STRING || argand_json_string(json, palette, name, sizeof name, NULL) != ARGAND_RESULT_OK ||
         argand_page_palette_find(name, &story) != ARGAND_RESULT_OK))
        wrong = "its \"palette\" is not one of the page palettes";
    if (title == ARGAND_JSON_NONE || argand_json_token(json, title)->type != ARGAND_JSON_STRING ||
        argand_json_string(json, title, own->title, sizeof own->title, NULL) != ARGAND_RESULT_OK)
        snprintf(own->title, sizeof own->title, "%s", path);
    /* The exhibit's way in looks for the commands under "steps". */
    const ArgandByteView commands = wrong ? (ArgandByteView){0} : argand_json_span(json, steps);
    own->text = wrong ? NULL : malloc(commands.count + 16);
    if (own->text) snprintf(own->text, commands.count + 16, "{\"steps\":%.*s}", (int)commands.count, commands.data);
    argand_json_destroy(json);
    free(text);
    if (!own->text) { fprintf(stderr, "argand-play: %s: %s\n", path, wrong ? wrong : "there is not the memory for it"); return false; }
    own->spec = (ExhibitSpec){.id = own->title, .title = own->title, .line = "", .medium = "", .story = (int)story, .document = own->text};
    return true;
}

static bool scene_with_everything(ArgandScene **scene)
{
    return argand_scene_create(NULL, NULL, scene) == ARGAND_RESULT_OK && argand_scene_register_stock(*scene) == ARGAND_RESULT_OK &&
           argand_scene_register_graph(*scene) == ARGAND_RESULT_OK && argand_scene_register_spatial(*scene) == ARGAND_RESULT_OK &&
           argand_scene_register_simulation(*scene) == ARGAND_RESULT_OK;
}

static void print_view(ArgandByteView text, const char *after) { printf("%.*s%s", (int)text.count, text.data, after); }

/* One component of a registered pack as the commands it is, with this id. */
static ArgandResult expand(ArgandScene *scene, const char *pack, const char *component, const char *id, const char *palette, ArgandJsonWriter *out)
{
    ArgandJsonWriter *request = NULL;
    ArgandResult made = argand_json_writer_create(NULL, 0, &request);
    if (made != ARGAND_RESULT_OK) return made;
    argand_json_write_begin(request, '{');
    argand_json_write_key(request, "pack"); argand_json_write_text(request, pack);
    argand_json_write_key(request, "component"); argand_json_write_text(request, component);
    argand_json_write_key(request, "id"); argand_json_write_text(request, id);
    if (palette) { argand_json_write_key(request, "palette"); argand_json_write_text(request, palette); }
    argand_json_write_end(request);
    made = argand_scene_expand(scene, argand_json_writer_view(request), out);
    argand_json_writer_destroy(request);
    return made;
}

/* Every component of a pack, or one, printed; the status to leave with. */
static int say_pack(const char *path, const char *wanted, const char *id, const char *palette)
{
    const bool all = !strcmp(wanted, "*");
    const ArgandJsonLimits limits = {.bytes = DOCUMENT_LIMIT, .tokens = 1u << 21, .depth = 64};
    size_t bytes = 0;
    bool there = false;
    char *text = argand_kit_file_read(path, DOCUMENT_LIMIT, &bytes, &there), name[96] = "";
    if (!text) { fprintf(stderr, "argand-play: %s %s\n", path, there ? "cannot be read, or is larger than 16 MiB" : "is not there"); return 1; }
    ArgandScene *scene = NULL;
    ArgandJson *json = NULL;
    ArgandJsonWriter *out = NULL;
    bool ok = scene_with_everything(&scene) && argand_json_writer_create(NULL, VOCABULARY_LIMIT, &out) == ARGAND_RESULT_OK &&
              argand_scene_register_pack(scene, (ArgandByteView){text, bytes}) == ARGAND_RESULT_OK &&
              argand_json_parse(NULL, (ArgandByteView){text, bytes}, &limits, &json, NULL) == ARGAND_RESULT_OK &&
              argand_json_string(json, argand_json_field(json, 0, "name"), name, sizeof name, NULL) == ARGAND_RESULT_OK;
    const uint32_t components = ok ? argand_json_field(json, 0, "components") : ARGAND_JSON_NONE;
    if (ok && all) printf("[\n");
    for (uint32_t at = ok && all ? argand_json_first(json, components) : ARGAND_JSON_NONE; ok && at != ARGAND_JSON_NONE;) {
        char component[96] = "";
        argand_json_writer_reset(out);
        ok = argand_json_string(json, argand_json_field(json, at, "name"), component, sizeof component, NULL) == ARGAND_RESULT_OK &&
             expand(scene, name, component, id ? id : component, palette, out) == ARGAND_RESULT_OK;
        at = argand_json_after(json, components, at);
        if (ok) print_view(argand_json_writer_view(out), at == ARGAND_JSON_NONE ? "\n]\n" : ",\n");
    }
    if (ok && !all) {
        ok = expand(scene, name, wanted, id ? id : wanted, palette, out) == ARGAND_RESULT_OK;
        if (ok) print_view(argand_json_writer_view(out), "\n");
    }
    if (!ok) fprintf(stderr, "argand-play: %s: %s\n", path, scene && argand_scene_error(scene)[0] ? argand_scene_error(scene) : "there is not the memory for it");
    argand_json_writer_destroy(out);
    argand_json_destroy(json);
    if (scene) argand_scene_destroy(scene);
    free(text);
    return !ok;
}

/* Every command and its fields, as the SDK describes them itself. */
static int say_vocabulary(void)
{
    ArgandScene *scene = NULL;
    ArgandJsonWriter *out = NULL;
    const bool ok = scene_with_everything(&scene) && argand_json_writer_create(NULL, VOCABULARY_LIMIT, &out) == ARGAND_RESULT_OK &&
                    argand_scene_help(scene, out) == ARGAND_RESULT_OK;
    if (ok) print_view(argand_json_writer_view(out), "\n");
    else fprintf(stderr, "argand-play: there is not the memory for it\n");
    argand_json_writer_destroy(out);
    if (scene) argand_scene_destroy(scene);
    return !ok;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--vocabulary")) return say_vocabulary();
    if (argc > 3 && !strcmp(argv[1], "--expand")) return say_pack(argv[2], argv[3], argc > 4 ? argv[4] : NULL, argc > 5 ? argv[5] : NULL);
    const ExhibitSpec *spec = NULL;
    Own own = {0};
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--list")) {
            for (size_t k = 0; k < exhibit_count(); ++k) printf("%-12s %s\n", exhibit_spec(k)->id, exhibit_spec(k)->line);
            return 0;
        }
        for (size_t k = 0; k < exhibit_count() && !spec; ++k)
            if (!strcmp(argv[i], exhibit_spec(k)->id)) spec = exhibit_spec(k);
        if (!strcmp(argv[i], exhibit_building.id)) spec = &exhibit_building;
    }
    for (int i = 1; i < argc && !spec; ++i) {
        const size_t n = strlen(argv[i]);
        if (n < 6 || strcmp(argv[i] + n - 5, ".json")) continue;
        if (!own_open(&own, argv[i])) return 1;
        spec = &own.spec;
    }
    if (!spec) {
        fprintf(stderr, "usage: argand-play ID|FILE.json [--serve [PORT]] [--size CxR --fps N --seconds S --dump PATH]\n       argand-play --list\n");
        return 2;
    }
    Player player = {0};
    ArgandResult made = argand_tree_create(NULL, &player.tree);
    if (made == ARGAND_RESULT_OK) made = argand_kit_shell_mount(player.tree, &player.shell);
    if (made == ARGAND_RESULT_OK)
        made = argand_tree_mount(player.tree, player.shell, &stage_ops, &player, (ArgandMountOptions){true, true, true}, &player.stage);
    if (made == ARGAND_RESULT_OK && !(player.sheet = look_sheet_mount(player.tree, player.shell, &(LookHost){show, shown, &player})))
        made = ARGAND_RESULT_ALLOCATION_FAILED;
    if (made != ARGAND_RESULT_OK) {
        fprintf(stderr, "%s could not be set up: %s\n", spec->id, argand_result_name(made));
        return 1;
    }
    if (!exhibit_open(&player.exhibit, spec)) {
        fprintf(stderr, "%s: %s\n", spec->id, player.exhibit.error);
        return 1;
    }
    argand_kit_story_set(spec->story, 0);
    const ArgandKitAppOptions options = {.name = spec->title, .tree = player.tree, .matte = {0, 0, 0, 255}, .frame = frame,
                                         .user = &player, .size = own.text ? own.size : (ArgandCellSize){120, 36}};
    const int status = argand_kit_app_run(&options, &argc, argv);
    const bool failed = player.exhibit.failed;
    if (failed) fprintf(stderr, "%s: %s\n", spec->id, player.exhibit.error);
    exhibit_close(&player.exhibit);
    argand_tree_destroy(player.tree);
    look_sheet_free(player.sheet);
    free(own.text);
    return status || failed;
}
