/* The pointer in a prompt: a press places the caret, Shift+press and a
 * drag extend the selection, and a press past the text lands at the end
 * of its row or of the document. */
#include <argand/editor.h>
#include <argand/prompt.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "prompt pointer consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize SIZE = {20, 3};

static void send(ArgandTree *tree, ArgandEventKind kind, int32_t x, int32_t y, uint32_t modifiers)
{
    ArgandEvent event = {.kind = kind};
    event.data.pointer = (ArgandPointerInput){.id = 1, .position = {x, y}, .has_position = true,
                                              .button = kind == ARGAND_EVENT_POINTER_MOVE ? 0 : ARGAND_BUTTON_PRIMARY,
                                              .pressed = kind == ARGAND_EVENT_POINTER_UP ? 0 : ARGAND_BUTTON_PRIMARY, .modifiers = modifiers};
    ArgandDispatchResult routed;
    OK(argand_tree_dispatch(tree, &event, (ArgandByteView){0}, NULL, &routed));
    OK(argand_tree_publish(tree, SIZE));
}

static void click(ArgandTree *tree, int32_t x, int32_t y, uint32_t modifiers)
{
    send(tree, ARGAND_EVENT_POINTER_DOWN, x, y, modifiers);
    send(tree, ARGAND_EVENT_POINTER_UP, x, y, modifiers);
}

static bool at(ArgandEditor *editor, size_t anchor, size_t active)
{
    const ArgandEditorSelection s = argand_editor_selection(editor);
    return s.anchor.offset == anchor && s.active.offset == active;
}

int main(void)
{
    ArgandEditor *editor;
    ArgandTree *tree;
    ArgandNodeId prompt;
    /* Two rows: "hello" and "world!", offsets 0..5 and 6..12. */
    OK(argand_editor_create(NULL, (ArgandByteView){"hello\nworld!", 12}, NULL, &editor));
    OK(argand_tree_create(NULL, &tree));
    ArgandPromptOptions options = argand_prompt_options_default();
    options.editor = editor;
    options.flow = ARGAND_PROMPT_GROW;
    options.min_rows = options.max_rows = 3;
    options.text.color = (ArgandRgba){220, 220, 220, 255};
    OK(argand_prompt_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = true, .hit_testable = true}, &options, &prompt));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(at(editor, 0, 0));

    click(tree, 2, 0, 0);
    CHECK(at(editor, 2, 2));
    click(tree, 3, 1, 0);
    CHECK(at(editor, 9, 9));                    /* row 1, column 3: 'l' of world */
    click(tree, 15, 0, 0);
    CHECK(at(editor, 5, 5));                    /* past the row: its end, before the break */
    click(tree, 15, 1, 0);
    CHECK(at(editor, 12, 12));
    click(tree, 4, 2, 0);
    CHECK(at(editor, 12, 12));                  /* below the text: the document's end */

    /* Shift+press extends from the caret. */
    click(tree, 1, 0, 0);
    click(tree, 2, 1, ARGAND_MOD_SHIFT);
    CHECK(at(editor, 1, 8));

    /* A drag selects from the press to the pointer, across rows and back. */
    send(tree, ARGAND_EVENT_POINTER_DOWN, 0, 0, 0);
    CHECK(at(editor, 0, 0));
    send(tree, ARGAND_EVENT_POINTER_MOVE, 3, 0, 0);
    CHECK(at(editor, 0, 3));
    send(tree, ARGAND_EVENT_POINTER_MOVE, 2, 1, 0);
    CHECK(at(editor, 0, 8));
    send(tree, ARGAND_EVENT_POINTER_MOVE, 1, 0, 0);
    CHECK(at(editor, 0, 1));
    send(tree, ARGAND_EVENT_POINTER_UP, 1, 0, 0);
    CHECK(at(editor, 0, 1));
    /* A move with no button held changes nothing. */
    ArgandEvent hover = {.kind = ARGAND_EVENT_POINTER_MOVE};
    hover.data.pointer = (ArgandPointerInput){.id = 1, .position = {4, 1}, .has_position = true};
    ArgandDispatchResult routed;
    OK(argand_tree_dispatch(tree, &hover, (ArgandByteView){0}, NULL, &routed));
    CHECK(at(editor, 0, 1));

    /* Without a color of its own the selection is a third of the text's ink, and nothing selected draws nothing. */
    ArgandCellView chosen, plain;
    options.text.color = (ArgandRgba){240, 60, 60, 255};
    OK(argand_prompt_set(tree, prompt, &options));
    click(tree, 1, 1, 0);
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){2, 1}, &plain));
    click(tree, 4, 1, ARGAND_MOD_SHIFT);
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){2, 1}, &chosen));
    CHECK(chosen.style.background.red > plain.style.background.red + 60);
    CHECK(chosen.style.background.green < 60 && chosen.style.background.alpha >= plain.style.background.alpha);
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){5, 1}, &chosen));
    CHECK(!memcmp(&chosen.style.background, &plain.style.background, sizeof plain.style.background));

    /* The selection is drawn where the pointer put it. */
    options.selection = (ArgandTint){.color = {250, 200, 40, 255}, .alpha = 1};
    OK(argand_prompt_set(tree, prompt, &options));
    send(tree, ARGAND_EVENT_POINTER_DOWN, 1, 1, 0);
    send(tree, ARGAND_EVENT_POINTER_MOVE, 4, 1, 0);
    send(tree, ARGAND_EVENT_POINTER_UP, 4, 1, 0);
    CHECK(at(editor, 7, 10));
    ArgandCellView in, out;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){2, 1}, &in));
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){5, 1}, &out));
    CHECK(in.style.background.red > 200 && in.style.background.blue < 100 && out.style.background.red < 200);

    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    puts("prompt pointer: press places the caret, shift and drag select, ends clamp");
    return 0;
}
