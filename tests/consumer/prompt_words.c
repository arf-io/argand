/* ARGAND_PROMPT_GROW_WORDS: a growing prompt that wraps between words. A row breaks after the last run of spaces
 * that fits, the spaces hang at the end of their row, a word longer than the row breaks at a cluster, and a hard
 * break ends its row. The caret, row steps, pointer, selection, input effects and the row count follow the same
 * layout, and ARGAND_PROMPT_GROW draws what it always drew. */
#include <argand/editor.h>
#include <argand/modal_edit.h>
#include <argand/prompt.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "prompt words line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

#define ROWS 6
typedef struct Fixture { ArgandTree *tree; ArgandEditor *editor; ArgandNodeId prompt; ArgandCellSize size; } Fixture;

static Fixture make(ArgandPromptFlow flow, uint32_t columns, ArgandPromptOptions options)
{
    Fixture f = {.size = {columns, ROWS}};
    OK(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &f.editor));
    OK(argand_tree_create(NULL, &f.tree));
    options.editor = f.editor;
    options.flow = flow;
    if (options.max_rows <= 1) options.min_rows = options.max_rows = ROWS;   /* the default is one row */
    OK(argand_prompt_mount(f.tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &options, &f.prompt));
    OK(argand_tree_tick(f.tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(f.tree, f.size));
    OK(argand_tree_set_focus(f.tree, f.prompt));
    return f;
}

static void show(Fixture *f, const char *text, size_t caret)
{
    OK(argand_prompt_draft(f->tree, f->prompt, (ArgandByteView){text, strlen(text)}, caret));
    OK(argand_tree_tick(f->tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(f->tree, f->size));
}

static void done(Fixture *f) { argand_tree_destroy(f->tree); argand_editor_destroy(f->editor); }

static ArgandCellView cell(const Fixture *f, int32_t x, int32_t y)
{
    ArgandCellView view;
    OK(argand_frame_cell(argand_tree_frame(f->tree), (ArgandCellPoint){x, y}, &view));
    return view;
}

/* Row y of the frame as ASCII, trailing blanks cut. */
static const char *row(const Fixture *f, int32_t y)
{
    static char line[ROWS][64];
    char *out = line[y];
    int n = 0;
    for (int32_t x = 0; x < (int32_t)f->size.columns; ++x) {
        const ArgandCellView c = cell(f, x, y);
        out[n++] = c.glyph.count == 1 ? (char)c.glyph.data[0] : ' ';
    }
    while (n && out[n - 1] == ' ') --n;
    out[n] = 0;
    return out;
}

static bool rows_are(const Fixture *f, const char *a, const char *b, const char *c, const char *d)
{
    const char *want[4] = {a, b, c, d};
    for (int y = 0; y < 4; ++y)
        if (strcmp(row(f, y), want[y])) {
            fprintf(stderr, "row %d is \"%s\", wanted \"%s\"\n", y, row(f, y), want[y]);
            return false;
        }
    return !row(f, 4)[0];
}

static bool at(const Fixture *f, size_t anchor, size_t active)
{
    const ArgandEditorSelection s = argand_editor_selection(f->editor);
    return s.anchor.offset == anchor && s.active.offset == active;
}

static void pointer(Fixture *f, ArgandEventKind kind, int32_t x, int32_t y)
{
    ArgandEvent event = {.kind = kind};
    event.data.pointer = (ArgandPointerInput){.id = 1, .position = {x, y}, .has_position = true,
                                              .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                              .pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY};
    ArgandDispatchResult routed;
    OK(argand_tree_dispatch(f->tree, &event, (ArgandByteView){0}, NULL, &routed));
    OK(argand_tree_publish(f->tree, f->size));
}

static ArgandPromptOptions plain(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.caret.shape = ARGAND_CARET_HIDDEN;
    return o;
}

/* The wrapping of ARGAND_PROMPT_GROW for ASCII, written out: a cluster that would pass the width starts a row. */
static void reference(const char *text, uint32_t columns, char grid[ROWS][64])
{
    for (int y = 0; y < ROWS; ++y) { memset(grid[y], ' ', 63); grid[y][63] = 0; }
    int y = 0;
    uint32_t x = 0;
    for (const char *p = text; *p; ++p) {
        if (x && x + 1 > columns) { ++y; x = 0; }
        if (*p == '\n') { ++y; x = 0; continue; }
        if (y < ROWS) grid[y][x] = *p;
        ++x;
    }
}

static void grow_is_unchanged(void)
{
    static const char *const texts[] = {
        "the quick brown fox", "abcdefghij", "abcde", "abcde   fg", "a b c d e f g h i j", "ab\ncd\n\nef gh ij kl", "   indented text here",
        "abcdefgh ijklmnopqrstuvwxyz 0123456789", "x", "", "long words stay long words in this prompt",
    };
    for (uint32_t columns = 3; columns <= 9; ++columns)
        for (size_t t = 0; t < sizeof texts / sizeof *texts; ++t) {
            Fixture f = make(ARGAND_PROMPT_GROW, columns, plain());
            show(&f, texts[t], 0);
            char grid[ROWS][64];
            reference(texts[t], columns, grid);
            for (int y = 0; y < ROWS; ++y)
                for (uint32_t x = 0; x < columns; ++x) {
                    const ArgandCellView c = cell(&f, (int32_t)x, y);
                    const char drawn = c.glyph.count == 1 ? (char)c.glyph.data[0] : ' ';
                    if (drawn != grid[y][x]) {
                        fprintf(stderr, "grow, %u columns, \"%s\": cell %u,%d is '%c', wanted '%c'\n", columns, texts[t], x, y, drawn, grid[y][x]);
                        exit(EXIT_FAILURE);
                    }
                }
            done(&f);
        }
}

static void wrapping(void)
{
    ArgandPromptOptions o = plain();
    Fixture g = make(ARGAND_PROMPT_GROW, 8, o);
    show(&g, "the quick brown fox", 0);
    CHECK(rows_are(&g, "the quic", "k brown", "fox", ""));
    done(&g);

    Fixture f = make(ARGAND_PROMPT_GROW_WORDS, 8, o);
    show(&f, "the quick brown fox", 0);
    CHECK(rows_are(&f, "the", "quick", "brown", "fox"));
    /* A row that ends in a space the row has room for keeps nothing of the next word. */
    show(&f, "ab cd ef gh", 0);
    CHECK(rows_are(&f, "ab cd ef", "gh", "", ""));
    show(&f, "ab cd efg", 0);
    CHECK(rows_are(&f, "ab cd", "efg", "", ""));
    /* Spaces hang at the end of a row: none starts the next row, and a long run is not drawn. */
    show(&f, "abcdefgh      ij", 0);
    CHECK(rows_are(&f, "abcdefgh", "ij", "", ""));
    /* A hard break ends its row even when the row is full, and after hanging spaces. */
    show(&f, "abcdefgh\nij  \nkl", 0);
    CHECK(rows_are(&f, "abcdefgh", "ij", "kl", ""));
    show(&f, "abcdefgh  \nij", 0);
    CHECK(rows_are(&f, "abcdefgh", "ij", "", ""));
    /* A word longer than the row breaks at a cluster, as it does without the words. */
    show(&f, "abcdefghij klm", 0);
    CHECK(rows_are(&f, "abcdefgh", "ij klm", "", ""));
    show(&f, "x abcdefghijklmnopq y", 0);
    CHECK(rows_are(&f, "x", "abcdefgh", "ijklmnop", "q y"));
    /* Spaces at the start of the text and of a row stay where they are typed. */
    show(&f, "  ab cd", 0);
    CHECK(rows_are(&f, "  ab cd", "", "", ""));
    done(&f);

    /* Wide clusters count their columns. */
    Fixture w = make(ARGAND_PROMPT_GROW_WORDS, 6, o);
    show(&w, "\xe4\xb8\x96\xe7\x95\x8c ab \xe4\xb8\x96\xe7\x95\x8c", 0);
    CHECK(cell(&w, 0, 0).glyph.count == 3 && cell(&w, 2, 0).glyph.count == 3);
    CHECK(cell(&w, 0, 1).glyph.count == 1 && cell(&w, 0, 1).glyph.data[0] == 'a' && cell(&w, 1, 1).glyph.data[0] == 'b');
    CHECK(cell(&w, 0, 2).glyph.count == 3 && cell(&w, 2, 2).glyph.count == 3);
    done(&w);
}

static void caret_and_pointer(void)
{
    ArgandPromptOptions o = argand_prompt_options_default();
    o.caret = (ArgandCaretOptions){.shape = ARGAND_CARET_GLYPH, .glyph = argand_glyph_text("|"), .color = {9, 9, 9, 255}};
    o.selection = (ArgandTint){.color = {250, 200, 40, 255}, .alpha = 1};
    Fixture f = make(ARGAND_PROMPT_GROW_WORDS, 8, o);
    const char *text = "the quick brown fox";
    /* The caret before "quick" is where "quick" starts, on the second row; before the hung space it is on the first. */
    show(&f, text, 4);
    CHECK(cell(&f, 0, 1).glyph.count == 1 && cell(&f, 0, 1).glyph.data[0] == '|');
    show(&f, text, 3);
    CHECK(cell(&f, 3, 0).glyph.count == 1 && cell(&f, 3, 0).glyph.data[0] == '|');
    show(&f, text, 11);                                   /* inside "brown": the o of brown is offset 12 */
    CHECK(cell(&f, 1, 2).glyph.data[0] == '|');
    show(&f, text, 19);                                   /* the end: after "fox" */
    CHECK(cell(&f, 3, 3).glyph.count == 1 && cell(&f, 3, 3).glyph.data[0] == '|');

    /* A press lands on the word drawn under it, and past a row's text at that row's end. */
    show(&f, text, 0);
    pointer(&f, ARGAND_EVENT_POINTER_DOWN, 2, 1);
    pointer(&f, ARGAND_EVENT_POINTER_UP, 2, 1);
    CHECK(at(&f, 6, 6));                                  /* 'i' of quick */
    pointer(&f, ARGAND_EVENT_POINTER_DOWN, 1, 2);
    pointer(&f, ARGAND_EVENT_POINTER_UP, 1, 2);
    CHECK(at(&f, 11, 11));                                /* 'r' of brown */
    pointer(&f, ARGAND_EVENT_POINTER_DOWN, 7, 3);
    pointer(&f, ARGAND_EVENT_POINTER_UP, 7, 3);
    CHECK(at(&f, 19, 19));                                /* past "fox": the end */

    /* A drag selects across the wrap, and the selected cells are the drawn ones. */
    pointer(&f, ARGAND_EVENT_POINTER_DOWN, 1, 0);
    pointer(&f, ARGAND_EVENT_POINTER_MOVE, 3, 1);
    pointer(&f, ARGAND_EVENT_POINTER_UP, 3, 1);
    CHECK(at(&f, 1, 7));
    CHECK(cell(&f, 1, 0).style.background.red > 200 && cell(&f, 2, 0).style.background.red > 200);
    CHECK(cell(&f, 0, 0).style.background.red < 200);
    CHECK(cell(&f, 0, 1).style.background.red > 200 && cell(&f, 2, 1).style.background.red > 200);
    CHECK(cell(&f, 3, 1).style.background.red < 200);
    done(&f);
}

static ArgandEvent press(uint32_t code)
{
    ArgandEvent event = {.kind = ARGAND_EVENT_KEY};
    event.data.key = (ArgandKeyInput){.key = code, .modifiers = 0, .state = ARGAND_KEY_PRESS};
    return event;
}

static void row_steps(void)
{
    static const ArgandModalBinding normal[] = {
        {.chord = {.key = 'j'}, .action = ARGAND_MODAL_MOVE, .value = ARGAND_TEXT_MOVE_ROW_DOWN},
        {.chord = {.key = 'k'}, .action = ARGAND_MODAL_MOVE, .value = ARGAND_TEXT_MOVE_ROW_UP},
    };
    const ArgandModalMode modes[] = {{.label = TEXT("N"), .bindings = normal, .count = 2, .counts = true}};
    ArgandPromptOptions o = plain();
    Fixture f = make(ARGAND_PROMPT_GROW_WORDS, 8, o);
    ArgandModalEditor *modal;
    const ArgandModalOptions options = {.modes = modes, .mode_count = 1, .unnamed_register = '"', .discard_register = '_', .search_prefix = '/'};
    OK(argand_modal_editor_create(NULL, f.editor, &options, &modal));
    o.editor = f.editor;
    o.modal = modal;
    o.flow = ARGAND_PROMPT_GROW_WORDS;
    o.min_rows = o.max_rows = ROWS;
    OK(argand_prompt_set(f.tree, f.prompt, &o));
    show(&f, "the quick brown fox", 1);                    /* the 'h', column 1 of row 0 */
    ArgandDispatchResult out;
    ArgandEvent j = press('j'), k = press('k');
    OK(argand_tree_dispatch(f.tree, &j, (ArgandByteView){0}, NULL, &out));
    CHECK(argand_editor_selection(f.editor).active.offset == 5);  /* 'u' of quick: column 1 of row 1 */
    OK(argand_tree_dispatch(f.tree, &j, (ArgandByteView){0}, NULL, &out));
    CHECK(argand_editor_selection(f.editor).active.offset == 11);  /* 'r' of brown */
    OK(argand_tree_dispatch(f.tree, &j, (ArgandByteView){0}, NULL, &out));
    CHECK(argand_editor_selection(f.editor).active.offset == 17);  /* 'o' of fox */
    OK(argand_tree_dispatch(f.tree, &k, (ArgandByteView){0}, NULL, &out));
    CHECK(argand_editor_selection(f.editor).active.offset == 11);
    OK(argand_tree_dispatch(f.tree, &k, (ArgandByteView){0}, NULL, &out));
    OK(argand_tree_dispatch(f.tree, &k, (ArgandByteView){0}, NULL, &out));
    CHECK(argand_editor_selection(f.editor).active.offset == 1);
    done(&f);
    argand_modal_editor_destroy(modal);
}

/* The rows a prompt of these limits is given in a box that measures it. */
static uint32_t sized(ArgandPromptFlow flow, uint32_t columns, uint32_t min_rows, uint32_t max_rows, const char *text, size_t caret)
{
    ArgandTree *tree;
    ArgandEditor *editor;
    ArgandNodeId box, prompt;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_editor_create(NULL, (ArgandByteView){0}, NULL, &editor));
    const ArgandMountOptions display = {.enabled = true};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .horizontal = ARGAND_ALIGN_START, .vertical = ARGAND_ALIGN_START,
                                   .fallback = {.columns = {.min = columns, .max = columns, .bounded = true}}};
    OK(argand_box_layout_mount(tree, (ArgandNodeId){0}, display, &stack, &box));
    ArgandPromptOptions o = plain();
    o.editor = editor;
    o.flow = flow;
    o.min_rows = min_rows;
    o.max_rows = max_rows;
    OK(argand_prompt_mount(tree, box, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &o, &prompt));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){columns, 12}));
    OK(argand_prompt_draft(tree, prompt, (ArgandByteView){text, strlen(text)}, caret));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, (ArgandCellSize){columns, 12}));
    ArgandNodeGeometry geometry;
    OK(argand_tree_geometry(tree, prompt, &geometry));
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    return geometry.bounds.size.rows;
}

static void effects_and_rows(void)
{
    ArgandPromptOptions o = plain();
    o.effects = (ArgandInputEffectOptions){.enabled = true};
    Fixture f = make(ARGAND_PROMPT_GROW_WORDS, 8, o);
    show(&f, "the quick ", 10);
    ArgandInputEffect drained[16];
    size_t count;
    OK(argand_prompt_input_effects(f.tree, f.prompt, drained, 16, &count));
    /* Typing a word that does not fit moves it to the next row: its effect cells are where it is drawn. */
    const ArgandEvent event = {.kind = ARGAND_EVENT_TEXT, .data.text = TEXT("brown")};
    ArgandDispatchResult routed;
    OK(argand_tree_dispatch(f.tree, &event, (ArgandByteView){0}, NULL, &routed));
    OK(argand_prompt_input_effects(f.tree, f.prompt, drained, 16, &count));
    CHECK(count == 5);
    for (size_t i = 0; i < count; ++i) CHECK(drained[i].cell.x == (int32_t)i && drained[i].cell.y == 2);
    done(&f);

    /* The row count sizes the prompt between its limits (in a box that gives it the rows it measures), and the
     * view scrolls to the caret's row. */
    CHECK(sized(ARGAND_PROMPT_GROW_WORDS, 8, 1, 5, "the quick brown fox", 19) == 4);
    CHECK(sized(ARGAND_PROMPT_GROW_WORDS, 8, 1, 2, "the quick brown fox", 19) == 2);
    CHECK(sized(ARGAND_PROMPT_GROW_WORDS, 8, 1, 5, "ab cd ef gh", 11) == 2);
    CHECK(sized(ARGAND_PROMPT_GROW, 8, 1, 5, "ab cd ef gh", 11) == 2);
    CHECK(sized(ARGAND_PROMPT_GROW_WORDS, 6, 1, 9, "abcdef", 6) == 2);   /* a full last row asks for the caret's row */
    CHECK(sized(ARGAND_PROMPT_GROW_WORDS, 6, 1, 9, "abcde  ", 7) == 2);  /* hung spaces push the caret to a new row */
    ArgandPromptOptions s = plain();
    s.min_rows = 1;
    s.max_rows = 2;
    Fixture h = make(ARGAND_PROMPT_GROW_WORDS, 8, s);
    show(&h, "the quick brown fox", 19);
    CHECK(!strcmp(row(&h, 0), "brown") && !strcmp(row(&h, 1), "fox"));
    done(&h);
}

/* The scene vocabulary: `flow` takes grow-words, and refuses a name it does not have. */
static void scene_choice(void)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    const char *words = "{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"the quick brown fox\",\"flow\":\"grow-words\",\"minRows\":4,\"maxRows\":4,"
                        "\"textInk\":{\"color\":\"#ffffff\",\"alpha\":1}}";
    OK(argand_scene_command(scene, (ArgandByteView){words, strlen(words)}));
    const ArgandFrame *frame;
    OK(argand_scene_render(scene, (ArgandCellSize){8, 4}, &frame));
    static const char *const want[4] = {"the", "quick", "brown", "fox"};
    for (int y = 0; y < 4; ++y) {
        char line[9] = "";
        for (int x = 0; x < 8; ++x) {
            ArgandCellView c;
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &c));
            line[x] = c.glyph.count == 1 ? (char)c.glyph.data[0] : ' ';
        }
        for (int n = 7; n >= 0 && line[n] == ' '; --n) line[n] = 0;
        CHECK(!strcmp(line, want[y]));
    }
    const char *wrong = "{\"op\":\"prompt\",\"id\":\"q\",\"flow\":\"grow-word\"}";
    CHECK(argand_scene_command(scene, (ArgandByteView){wrong, strlen(wrong)}) != ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
}

int main(void)
{
    grow_is_unchanged();
    wrapping();
    caret_and_pointer();
    row_steps();
    effects_and_rows();
    scene_choice();
    puts("prompt words: wraps between words, hangs spaces, breaks long words, and leaves grow as it was");
    return 0;
}
