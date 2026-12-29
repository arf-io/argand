/* Code and Markdown in a scene document: drawn as the C calls draw them, more text for the same element, and what is
 * refused, with the place in the document. */
#include <argand/markdown.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "scene markdown line %d: %s (%s)\n", __LINE__, #condition, scene ? argand_scene_error(scene) : ""); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(x) CHECK((x) == ARGAND_RESULT_OK)

static const ArgandCellSize size = {40, 12};
static ArgandScene *scene;

static size_t put_text(char *out, const char *text) { return strlen(strcpy(out, text)); }
static ArgandByteView view(const char *text) { return (ArgandByteView){text, strlen(text)}; }
static ArgandResult send(const char *json) { return argand_scene_command(scene, view(json)); }
static void refused(const char *json, const char *place)
{
    CHECK(send(json) != ARGAND_RESULT_OK);
    if (!strstr(argand_scene_error(scene), place)) {
        fprintf(stderr, "%s\n said %s\n not %s\n", json, argand_scene_error(scene), place);
        exit(EXIT_FAILURE);
    }
}

static void same_cells(ArgandTree *tree, int line)
{
    const ArgandFrame *a, *b;
    OK(argand_scene_render(scene, size, &a));
    OK(argand_tree_publish(tree, size));
    b = argand_tree_frame(tree);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView p, q;
            OK(argand_frame_cell(a, (ArgandCellPoint){x, y}, &p));
            OK(argand_frame_cell(b, (ArgandCellPoint){x, y}, &q));
            if (p.glyph.count == q.glyph.count && (!p.glyph.count || !memcmp(p.glyph.data, q.glyph.data, p.glyph.count)) && !memcmp(&p.style, &q.style, sizeof p.style)) continue;
            fprintf(stderr, "line %d: cell %d,%d is '%.*s' and '%.*s'\n", line, x, y, (int)p.glyph.count, p.glyph.data, (int)q.glyph.count, q.glyph.data);
            exit(EXIT_FAILURE);
        }
}
#define SAME(tree) same_cells(tree, __LINE__)

int main(void)
{
    const ArgandMountOptions still = {.enabled = true};
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_tree_create(NULL, &tree));

    const ArgandCodeLanguage pond = {.names = view("pond"), .keywords = view("duck")};
    const ArgandCodeStyle blocks = {.foreground = {[ARGAND_CODE_KEYWORD] = {1, 2, 3, 255}}, .background = {4, 5, 6, 255}};
    const ArgandMarkdownStyle style = {.text = {10, 0, 0, 255}, .marks = {11, 0, 0, 255}, .heading = {{12, 0, 0, 255}, {13, 0, 0, 255}}, .strong = {14, 0, 0, 255},
                                       .emphasis = {15, 0, 0, 255}, .strike = {16, 0, 0, 255}, .link = {17, 0, 0, 255}, .code = {18, 0, 0, 255},
                                       .code_background = {19, 0, 0, 255}, .background = {20, 0, 0, 255}, .blocks = &blocks};
    OK(argand_markdown_mount(tree, (ArgandNodeId){0}, still, &(ArgandMarkdownOptions){.text = view("# A\n- *b* **c** ~~d~~ `e` [f](g)\n\n```pond\n\tduck\n```\n**op"), .style = &style,
                             .languages = &pond, .language_count = 1, .ascii = true, .open = true, .tab_stop = 2}, &node));
#define MARKDOWN(text) "{\"op\":\"markdown\",\"id\":\"m\",\"text\":\"" text "\",\"open\":true,\"ascii\":true,\"tabStop\":2,\"languages\":[{\"names\":\"pond\",\"keywords\":\"duck\"}]," \
        "\"style\":{\"text\":\"#0a0000\",\"marks\":\"#0b0000\",\"headings\":[\"#0c0000\",\"#0d0000\"],\"strong\":\"#0e0000\",\"emphasis\":\"#0f0000\",\"strike\":\"#100000\",\"link\":\"#110000\"," \
        "\"code\":\"#120000\",\"codeBackground\":\"#130000\",\"background\":\"#140000\",\"blocks\":{\"keyword\":\"#010203\",\"background\":\"#040506\"}}}"
#define SO_FAR "# A\\n- *b* **c** ~~d~~ `e` [f](g)\\n\\n```pond\\n\\tduck\\n```\\n**op"
    OK(send(MARKDOWN(SO_FAR)));
    SAME(tree);
    /* The same element with more text, and only that is said. */
    OK(send("{\"op\":\"markdown\",\"id\":\"m\",\"text\":\"" SO_FAR "en**\\nend\"}"));
    OK(argand_markdown_append(tree, node, view("en**\nend"), true));
    SAME(tree);
    argand_tree_destroy(tree);
    OK(send("{\"op\":\"remove\",\"id\":\"m\"}"));

    OK(argand_tree_create(NULL, &tree));
    OK(argand_code_mount(tree, (ArgandNodeId){0}, still, &(ArgandCodeOptions){.text = view("int a;\n\treturn \"a long string that goes on\"; // 7"), .language = view("c"),
                         .style = &blocks, .wrap = true, .numbers = true, .first_number = 99, .tab_stop = 3}, &node));
    OK(send("{\"op\":\"code\",\"id\":\"c\",\"text\":\"int a;\\n\\treturn \\\"a long string that goes on\\\"; // 7\",\"language\":\"c\",\"wrap\":true,\"numbers\":true,"
            "\"firstNumber\":99,\"tabStop\":3,\"style\":{\"keyword\":\"#010203\",\"background\":\"#040506\"}}"));
    SAME(tree);
    /* What an update does not name stays. */
    OK(argand_code_configure(tree, node, &(ArgandCodeOptions){.text = view("true"), .language = view("c"), .style = &blocks, .wrap = true, .numbers = true,
                             .first_number = 99, .tab_stop = 3}));
    OK(send("{\"op\":\"code\",\"id\":\"c\",\"text\":\"true\"}"));
    SAME(tree);

    refused("{\"op\":\"code\",\"id\":\"c\",\"text\":\"x\",\"language\":\"klingon\"}", "language");
    refused("{\"op\":\"code\",\"id\":\"c\",\"text\":\"12345\",\"maxBytes\":4}", "text");
    refused("{\"op\":\"code\",\"id\":\"n\"}", "text");
    refused("{\"op\":\"code\",\"id\":\"c\",\"text\":\"x\",\"languages\":[{\"keywords\":\"a\"}]}", "names");
    refused("{\"op\":\"markdown\",\"id\":\"n\",\"text\":\"12345\",\"maxBytes\":4}", "text");
    refused("{\"op\":\"markdown\",\"id\":\"n\",\"text\":\"x\",\"maxDepth\":65}", "maxDepth");
    refused("{\"op\":\"markdown\",\"id\":\"n\",\"text\":\"x\",\"maxColumns\":257}", "maxColumns");
    refused("{\"op\":\"markdown\",\"id\":\"n\",\"text\":\"x\",\"style\":{\"headings\":[\"#010101\",\"#010101\",\"#010101\",\"#010101\",\"#010101\",\"#010101\",\"#010101\"]}}", "headings");
    /* What was refused changed nothing. */
    SAME(tree);

    /* A long text is scrolled to its end, wherever that is. */
    enum { LINES = 70000 };
    static char json[2 * LINES + 200];
    size_t at = put_text(json, "{\"op\":\"code\",\"id\":\"long\",\"parent\":\"v\",\"text\":\"");
    for (int i = 0; i < LINES; ++i) memcpy(json + at, "\\n", 2), at += 2;
    put_text(json + at, "end\"}");
    OK(send("{\"op\":\"remove\",\"id\":\"c\"}"));
    OK(send("{\"op\":\"viewport\",\"id\":\"v\",\"scrollRows\":true,\"requested\":{\"rows\":4000000000}}"));
    OK(send(json));
    const ArgandFrame *frame;
    ArgandCellView cell;
    OK(argand_scene_render(scene, size, &frame));
    OK(argand_frame_cell(frame, (ArgandCellPoint){0, (int32_t)size.rows - 1}, &cell));
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'e');
    argand_tree_destroy(tree);
    argand_scene_destroy(scene);
    puts("scene markdown: code and Markdown as the C calls draw them, more text, and refusals with their place");
    return 0;
}
