#include <argand/graph.h>
#include <argand/widgets.h>

#include <stdio.h>

#define TEXT(s) (ArgandByteView){s, sizeof(s)-1}
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "workflow graph line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static ArgandResult dispatch_key(ArgandTree *tree, ArgandTimeUs now, uint32_t key)
{
    const ArgandEvent event = {.kind=ARGAND_EVENT_KEY,.at=now,.data.key={.key=key,.modifiers=0,.state=ARGAND_KEY_PRESS}};
    ArgandDispatchResult result;
    return argand_tree_dispatch(tree,&event,(ArgandByteView){0},NULL,&result);
}

int main(void)
{
    enum { DRAFT=1, REVIEW=2, PACK=3, SIGNOFF=4 };
    const ArgandGraphNode tasks[] = {{.id=PACK},{.id=DRAFT},{.id=REVIEW},{.id=SIGNOFF}};
    const ArgandGraphEdge dependencies[] = {{.id=1,.source=DRAFT,.target=REVIEW,.directed=true},{.id=2,.source=REVIEW,.target=PACK,.directed=true},
                                       {.id=3,.source=DRAFT,.target=SIGNOFF,.directed=true},{.id=4,.source=SIGNOFF,.target=PACK,.directed=true}};
    const ArgandGraphLabel labels[] = {{.node=DRAFT,.text=TEXT("Draft")},{.node=REVIEW,.text=TEXT("Review")},
                                       {.node=PACK,.text=TEXT("Pack")},{.node=SIGNOFF,.text=TEXT("Sign off")}};
    ArgandGraphViewOptions view = argand_graph_view_options_default();
    view.data = (ArgandGraphData){.nodes=tasks,.node_count=4,.edges=dependencies,.edge_count=4};
    view.labels = labels;
    view.label_count = 4;

    ArgandTree *tree;
    ArgandNodeId panel, graph;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandPanelOptions shell = {.framed=true,.border={.foreground={185,200,228,255}},
        .fill={18,30,48,255}};
    shell.title.text = TEXT("Publication workflow");
    shell.title.style = (ArgandLabelStyle){.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,
                                      .color=shell.border};
    CHECK(argand_panel_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true,.focusable=false,.hit_testable=true},&shell,&panel) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_mount(tree,panel,(ArgandMountOptions){.enabled=true,.focusable=true,.hit_testable=true},&view,&graph) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){31,9}) == ARGAND_RESULT_OK);
    ArgandGraphHit position;
    CHECK(argand_graph_view_hit(tree,graph,(ArgandCellPoint){1,4},&position) == ARGAND_RESULT_OK &&
          position.kind == ARGAND_GRAPH_HIT_NODE && position.id == DRAFT);
    CHECK(argand_graph_view_hit(tree,graph,(ArgandCellPoint){0,4},&position) == ARGAND_RESULT_OK && !position.id);
    CHECK(argand_graph_view_hit(tree,graph,(ArgandCellPoint){15,1},&position) == ARGAND_RESULT_OK &&
          position.kind == ARGAND_GRAPH_HIT_NODE && position.id == REVIEW);
    CHECK(argand_tree_set_focus(tree,graph) == ARGAND_RESULT_OK);
    CHECK(dispatch_key(tree,1,ARGAND_KEY_RIGHT) == ARGAND_RESULT_OK);
    CHECK(dispatch_key(tree,2,ARGAND_KEY_RIGHT) == ARGAND_RESULT_OK);
    ArgandEventIntentView intent;
    for (ArgandGraphId expect = DRAFT; expect <= REVIEW; ++expect) {
        CHECK(argand_tree_peek_event_intent(tree,&intent));
        CHECK(argand_graph_event_decode(intent,&position) == ARGAND_RESULT_OK && position.id == expect);
        argand_tree_pop_intent(tree);
    }
    CHECK(!argand_tree_peek_event_intent(tree,&intent));
    CHECK(argand_graph_view_selection(tree,graph,&position) == ARGAND_RESULT_OK && position.id == REVIEW);

    /* Simulate a desktop pane narrowing while leaving the selected task intact. */
    CHECK(argand_tree_publish(tree,(ArgandCellSize){19,7}) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_hit(tree,graph,(ArgandCellPoint){9,1},&position) == ARGAND_RESULT_OK &&
          position.kind == ARGAND_GRAPH_HIT_NODE && position.id == REVIEW);
    ArgandCellView selected;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){9,1},&selected) == ARGAND_RESULT_OK);
    CHECK(selected.style.foreground.red == view.selected.red);
    CHECK(dispatch_key(tree,3,ARGAND_KEY_LEFT) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_selection(tree,graph,&position) == ARGAND_RESULT_OK && position.id == DRAFT);
    CHECK(argand_graph_view_select(tree,graph,(ArgandGraphHit){.kind=ARGAND_GRAPH_HIT_NODE,.id=PACK}) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_selection(tree,graph,&position) == ARGAND_RESULT_OK && position.id == PACK);
    CHECK(argand_tree_remove(tree,panel) == ARGAND_RESULT_OK);
    CHECK(argand_graph_view_hit(tree,graph,(ArgandCellPoint){9,1},&position) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    return 0;
}
