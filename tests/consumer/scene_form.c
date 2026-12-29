/* A form in a scene document: its fields as data, what it draws, its five events with what they carry, what a later
 * command and a snapshot keep, and what is refused. */
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene form line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandCellSize size = {40, 20};
static ArgandScene *scene;

static ArgandResult send(const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

static void dispatch(ArgandEvent event)
{
    ArgandDispatchResult routed;
    CHECK(argand_scene_dispatch(scene, &event, (ArgandByteView){0}, NULL, &routed) == ARGAND_RESULT_OK);
}
static void key(uint32_t which, uint32_t modifiers)
{
    dispatch((ArgandEvent){.kind = ARGAND_EVENT_KEY, .data.key = {.key = which, .modifiers = modifiers, .state = ARGAND_KEY_PRESS}});
}
static void type(const char *text) { dispatch((ArgandEvent){.kind = ARGAND_EVENT_TEXT, .data.text = {text, strlen(text)}}); }

/* A row of a frame as text, an empty cell as a space. */
static const char *row(const ArgandFrame *frame, int32_t y)
{
    static char text[512];
    size_t at = 0;
    for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
        ArgandCellView view;
        CHECK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &view) == ARGAND_RESULT_OK);
        if (view.lead.x != x) continue;
        if (!view.glyph.count) { text[at++] = ' '; continue; }
        CHECK(at + view.glyph.count < sizeof text);
        memcpy(text + at, view.glyph.data, view.glyph.count);
        at += view.glyph.count;
    }
    text[at] = 0;
    return text;
}

static const ArgandFrame *render(void)
{
    const ArgandFrame *frame;
    CHECK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_scene_render(scene, size, &frame) == ARGAND_RESULT_OK);
    return frame;
}

/* What the scene says of itself, or one of its snapshots, as text. */
static const char *told(bool snapshot)
{
    static char text[1 << 16];
    ArgandJsonWriter *w;
    CHECK(argand_json_writer_create(NULL, 0, &w) == ARGAND_RESULT_OK);
    CHECK((snapshot ? argand_scene_snapshot(scene, w) : argand_scene_info(scene, w)) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    CHECK(view.count < sizeof text);
    memcpy(text, view.data, view.count);
    text[view.count] = 0;
    argand_json_writer_destroy(w);
    return text;
}

static const char document[] =
    "[{\"op\":\"form\",\"id\":\"f\",\"submit\":\"Join\",\"fields\":["
    "{\"name\":\"name\",\"label\":\"Name\",\"hint\":\"as on the door\",\"required\":true,\"minLength\":3},"
    "{\"name\":\"word\",\"label\":\"Password\",\"kind\":\"secret\",\"minLength\":4},"
    "{\"name\":\"again\",\"label\":\"Again\",\"kind\":\"secret\",\"sameAs\":\"word\"},"
    "{\"name\":\"age\",\"label\":\"Age\",\"kind\":\"number\",\"whole\":true,\"minimum\":0,\"maximum\":150},"
    "{\"name\":\"colour\",\"label\":\"Colour\",\"kind\":\"choice\",\"choices\":[\"Red\",\"Green\",\"Blue\"],\"selected\":1},"
    "{\"name\":\"news\",\"label\":\"News\",\"kind\":\"toggle\",\"on\":true}]},"
    "{\"op\":\"focus\",\"id\":\"f\"}]";

int main(void)
{
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send(document) == ARGAND_RESULT_OK);
    const ArgandFrame *frame = render();
    /* The labels, the hint, what the fields start with, and the button with its word. */
    CHECK(!strncmp(row(frame, 0), "Name", 4) && strstr(row(frame, 0), "as on the door") && !strncmp(row(frame, 2), "Password", 8));
    CHECK(strstr(row(frame, 8), "Green") && strstr(row(frame, 10), "\xe2\x94\x80\xe2\x94\x80\xe2\x97\x8f") && strstr(row(frame, 12), " Join "));

    /* Typing is form-changed with the field's number, its name and what it holds; a secret's text is not told. */
    type("Ada");
    CHECK(strstr(told(false), "\"event\":\"/element/f/form-changed\"") && strstr(told(false), "\"payload\":{\"field\":\"name\",\"text\":\"Ada\"}"));
    key(ARGAND_KEY_TAB, 0);
    type("pass");
    CHECK(strstr(told(false), "\"payload\":{\"field\":\"word\"}") && !strstr(told(false), "pass"));
    frame = render();
    CHECK(!strncmp(row(frame, 0) + 10, "Ada", 3) && !strstr(row(frame, 2), "pass"));

    /* Sent with the second secret missing: form-refused names the field and says why, and the message is drawn. */
    key(ARGAND_KEY_TAB, 0);
    key(ARGAND_KEY_TAB, 0);
    key(ARGAND_KEY_TAB, 0);
    key(ARGAND_KEY_TAB, 0);
    key(ARGAND_KEY_TAB, 0);
    key(ARGAND_KEY_ENTER, 0);
    CHECK(strstr(told(false), "\"event\":\"/element/f/form-refused\",\"value\":2") &&
          strstr(told(false), "\"payload\":{\"field\":\"again\",\"error\":\"Does not match\"}"));
    frame = render();
    CHECK(!strncmp(row(frame, 5) + 10, "Does not match", 14));
    /* Mended and sent: form-submitted carries every field by its name, a toggle as a truth. */
    type("pass");
    key(ARGAND_KEY_ENTER, 0);
    key(ARGAND_KEY_ENTER, 0);
    key(ARGAND_KEY_ENTER, 0);
    key(ARGAND_KEY_ENTER, 0);
    key(ARGAND_KEY_ENTER, 0);
    CHECK(strstr(told(false), "\"event\":\"/element/f/form-submitted\"") &&
          strstr(told(false), "\"payload\":{\"values\":{\"name\":\"Ada\",\"word\":\"pass\",\"again\":\"pass\",\"age\":\"\",\"colour\":\"Green\",\"news\":true}}"));
    key(ARGAND_KEY_ESCAPE, 0);
    CHECK(strstr(told(false), "\"event\":\"/element/f/form-cancelled\""));

    /* A later command for the same form keeps what its fields hold, whatever it says they start with; a field of a
     * new name starts as the command says. */
    CHECK(send("{\"op\":\"form\",\"id\":\"f\",\"submit\":\"Go\",\"fields\":["
               "{\"name\":\"name\",\"label\":\"Your name\",\"text\":\"Someone else\"},"
               "{\"name\":\"colour\",\"label\":\"Colour\",\"kind\":\"choice\",\"choices\":[\"Red\",\"Green\",\"Blue\"]},"
               "{\"name\":\"town\",\"label\":\"Town\",\"text\":\"Ys\"}]}") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(!strncmp(row(frame, 0), "Your name", 9) && strstr(row(frame, 0), "Ada") && !strstr(row(frame, 0), "Someone") && strstr(row(frame, 2), "Green") &&
          strstr(row(frame, 4), "Ys") && strstr(row(frame, 6), " Go "));

    /* A snapshot keeps what the fields hold and gives it back; a secret is not in it. */
    CHECK(send(document) == ARGAND_RESULT_OK);
    render();
    type("!");
    key(ARGAND_KEY_TAB, 0);
    type("hidden");
    static char kept[1 << 16];
    strcpy(kept, told(true));
    CHECK(strstr(kept, "Ada!") && !strstr(kept, "hidden"));
    key(ARGAND_KEY_TAB, ARGAND_MOD_SHIFT);
    type("?");
    frame = render();
    CHECK(strstr(row(frame, 0), "Ada!?"));
    CHECK(argand_scene_restore(scene, (ArgandByteView){kept, strlen(kept)}) == ARGAND_RESULT_OK);
    frame = render();
    CHECK(strstr(row(frame, 0), "Ada!") && !strstr(row(frame, 0), "?"));

    /* Steps: the heading, Next, and form-stepped with the step that is shown. */
    argand_scene_destroy(scene);
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    CHECK(send("[{\"op\":\"form\",\"id\":\"s\",\"steps\":[\"Who\",\"Where\"],\"fields\":["
               "{\"name\":\"first\",\"label\":\"First\",\"text\":\"Ada\"},{\"name\":\"street\",\"label\":\"Street\",\"step\":1}]},"
               "{\"op\":\"focus\",\"id\":\"s\"}]") == ARGAND_RESULT_OK);
    frame = render();
    CHECK(!strncmp(row(frame, 0), "1 / 2  Who", 10) && strstr(row(frame, 4), " Next "));
    key(ARGAND_KEY_ENTER, 0);
    CHECK(strstr(told(false), "\"event\":\"/element/s/form-stepped\",\"value\":1"));
    frame = render();
    CHECK(!strncmp(row(frame, 0), "2 / 2  Where", 12) && strstr(row(frame, 4), " Back "));

    /* What is refused, with its place: a field without a name, a kind nobody knows, a name twice, a choice without
     * entries, sameAs that names no field, a truth where a number is wanted, a field nobody knows. */
    static const char *const refused[] = {
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"label\":\"Nameless\"}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"kind\":\"date\"}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\"},{\"name\":\"a\"}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"kind\":\"choice\"}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"sameAs\":\"nobody\"}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"minLength\":true}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"colour\":1}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[]}",
        "{\"op\":\"form\",\"id\":\"x\"}",
        "{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"step\":1}]}",
        "{\"op\":\"form\",\"id\":\"x\",\"maxFields\":1,\"fields\":[{\"name\":\"a\"},{\"name\":\"b\"}]}",
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        const ArgandResult result = send(refused[i]);
        if (result == ARGAND_RESULT_OK) fprintf(stderr, "accepted: %s\n", refused[i]);
        CHECK(result != ARGAND_RESULT_OK && argand_scene_error(scene)[0]);
    }
    CHECK(send("{\"op\":\"form\",\"id\":\"x\",\"fields\":[{\"name\":\"a\",\"sameAs\":\"nobody\"}]}") != ARGAND_RESULT_OK &&
          strstr(argand_scene_error(scene), "sameAs"));
    argand_scene_destroy(scene);
    scene = NULL;
    printf("scene form: ok\n");
    return 0;
}
