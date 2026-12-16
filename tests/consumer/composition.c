#include "indicator.h"

#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Installed composition line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct Heap { size_t attempts, fail_at, live; } Heap;

static void *allocate(void *value, size_t bytes, size_t alignment)
{
    (void)alignment;
    Heap *heap = value;
    if (++heap->attempts == heap->fail_at) return NULL;
    void *block = malloc(bytes);
    if (block) ++heap->live;
    return block;
}

static void release(void *value, void *block, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    Heap *heap = value;
    CHECK(heap->live);
    --heap->live;
    free(block);
}

static const ArgandNodeId none = {0};
static const ArgandMountOptions visible = {.enabled=true,.focusable=false,.hit_testable=true};
static const ArgandCellStyle ink = {.foreground={210,225,250,255},.background={0,0,0,0}};

static ArgandLabelOptions label(ArgandByteView text)
{
    return (ArgandLabelOptions){.text=text,.style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.wrap=ARGAND_WRAP_WORD,.align=ARGAND_TEXT_ALIGN_START,
        .direction=ARGAND_DIRECTION_AUTO,.tab_stop=4,.ellipsis=true,.color=ink}};
}

static void glyph(const ArgandTree *tree, int32_t x, int32_t y, const char *expected, ArgandNodeId owner)
{
    ArgandCellView cell;
    CHECK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&cell) == ARGAND_RESULT_OK);
    const size_t count = strlen(expected);
    if (cell.glyph.count != count || cell.owner != argand_node_owner(owner))
        fprintf(stderr,"Cell (%d,%d): expected %s at slot %u, got %zu glyph bytes and owner %llu\n",
                (int)x,(int)y,expected,(unsigned)owner.slot,cell.glyph.count,
                (unsigned long long)cell.owner);
    CHECK(cell.glyph.count == count && cell.owner == argand_node_owner(owner));
    CHECK(!count || memcmp(expected,cell.glyph.data,count) == 0);
}

static void region(const ArgandTree *tree, ArgandNodeId node, ArgandNodeId parent, int32_t x, int32_t y)
{
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree,node,&geometry) == ARGAND_RESULT_OK && geometry.placed);
    CHECK(geometry.parent.slot == parent.slot && geometry.parent.tree == parent.tree &&
          geometry.parent.generation == parent.generation);
    CHECK(geometry.bounds.origin.x == x && geometry.bounds.origin.y == y);
}

static void two_compositions_and_lifetimes(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator,&tree) == ARGAND_RESULT_OK);
    ArgandNodeId root, panel, well, list, stack, text, rule, meter;
    const ArgandBoxItem rows[] = {{.rows={.min=5,.max=5,.bounded=true},.grow_columns=true},
                             {.rows={.min=3,.max=3,.bounded=true},.grow_columns=true}};
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.gap=1,.items=rows,.item_count=2};
    CHECK(argand_box_layout_mount(tree,none,visible,&column,&root) == ARGAND_RESULT_OK);

    char heading[] = "Lab";
    ArgandRowSpan spans[] = {{.first={0,0},.columns=4},{.first={0,1},.columns=12},{.first={0,2},.columns=1}};
    const ArgandClipMask mask = {.spans=spans,.count=3};
    const ArgandPanelOptions framed = {.fill={12,25,38,255},.framed=true,.border=ink,
        .title=label((ArgandByteView){heading,3}),.body_mask=&mask};
    const ArgandPanelOptions box = {.fill={65,33,48,255}};
    CHECK(argand_panel_mount(tree,root,visible,&framed,&panel) == ARGAND_RESULT_OK);
    CHECK(argand_panel_mount(tree,root,visible,&box,&well) == ARGAND_RESULT_OK);
    heading[0] = 'X';
    spans[0].columns = 1;

    const ArgandBoxLayout body = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.fallback={.grow_columns=true}};
    const ArgandBoxLayout center = {.kind=ARGAND_BOX_LAYOUT_STACK,.horizontal=ARGAND_BOX_CENTER,.vertical=ARGAND_BOX_CENTER};
    CHECK(argand_box_layout_mount(tree,panel,visible,&body,&list) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree,well,visible,&center,&stack) == ARGAND_RESULT_OK);

    char words[] = "café";
    const ArgandLabelOptions initial = label((ArgandByteView){words,sizeof(words)-1});
    CHECK(argand_label_mount(tree,list,visible,&initial,&text) == ARGAND_RESULT_OK);
    words[0] = 'z';
    CHECK(argand_rule_mount(tree,list,visible,(ArgandRuleOptions){.color=ink},&rule) == ARGAND_RESULT_OK);
    IndicatorStats meter_stats = {0}, replacement_stats = {0};
    CHECK(indicator_mount(tree,list,&meter_stats,&meter) == ARGAND_RESULT_OK);

    CHECK(argand_tree_tick(tree,100,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){14,10}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"┌",panel);
    glyph(tree,1,0,"L",panel);
    glyph(tree,1,1,"c",text);
    glyph(tree,4,1,"é",text);
    glyph(tree,1,2,"─",rule);
    glyph(tree,1,3,"-",meter);
    region(tree,meter,list,1,3);
    ArgandCellBackground cell;
    CHECK(argand_frame_background(argand_tree_frame(tree),(ArgandCellPoint){1,6},&cell) == ARGAND_RESULT_OK);
    CHECK(cell.color.red == 65 && cell.owner == argand_node_owner(well));

    const ArgandFrame *old_frame = argand_tree_frame(tree);
    const size_t mounted_blocks = heap.live;
    const ArgandLabelOptions revised = label((ArgandByteView){"Done",4});
    const ArgandLabelOptions invalid = label((ArgandByteView){"\xff",1});
    CHECK(argand_label_set(tree,text,&invalid) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(heap.live == mounted_blocks && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    heap.fail_at = heap.attempts + 2;
    CHECK(argand_panel_set(tree,panel,&framed) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(heap.live == mounted_blocks && argand_tree_frame(tree) == old_frame);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    CHECK(argand_label_set(tree,text,&revised) == ARGAND_RESULT_OK);
    CHECK(argand_tree_frame(tree) == old_frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    glyph(tree,1,1,"c",text);

    const ArgandBoxLayout row = {.kind=ARGAND_BOX_LAYOUT_ROW,.gap=1,
        .fallback={.columns={.min=6,.max=6,.bounded=true},.grow_rows=true}};
    CHECK(argand_box_layout_set(tree,root,&row) == ARGAND_RESULT_OK);
    CHECK(argand_tree_move(tree,meter,stack) == ARGAND_RESULT_OK);
    CHECK(argand_rule_set(tree,rule,(ArgandRuleOptions){.ascii=true,.color=ink}) == ARGAND_RESULT_OK);
    region(tree,meter,list,1,3);
    CHECK(argand_tree_tick(tree,110,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){14,6}) == ARGAND_RESULT_OK);
    region(tree,meter,stack,9,2);
    region(tree,text,list,1,1);
    glyph(tree,9,2,"+",meter);
    glyph(tree,1,1,"D",text);
    glyph(tree,1,2,"-",rule);

    CHECK(argand_tree_set_focus(tree,meter) == ARGAND_RESULT_OK && meter_stats.focus_gains == 1);
    CHECK(argand_tree_remove(tree,meter) == ARGAND_RESULT_OK && meter_stats.disposed == 1);
    CHECK(meter_stats.focus_losses == 1);
    CHECK(argand_tree_set_focus(tree,meter) == ARGAND_RESULT_STALE_REFERENCE);
    ArgandNodeId replacement;
    CHECK(indicator_mount(tree,stack,&replacement_stats,&replacement) == ARGAND_RESULT_OK);
    CHECK(replacement.slot == meter.slot && replacement.generation != meter.generation);
    CHECK(argand_tree_tick(tree,120,ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    CHECK(meter_stats.updates == 2 && replacement_stats.updates == 1);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){14,6}) == ARGAND_RESULT_OK);
    glyph(tree,9,2,"-",replacement);
    argand_tree_destroy(tree);
    CHECK(!heap.live && meter_stats.disposed == 1 && replacement_stats.disposed == 1);
}

static void stock_resize_and_style_changes(void)
{
    ArgandTree *tree;
    ArgandNodeId node;
    CHECK(argand_tree_create(NULL,&tree) == ARGAND_RESULT_OK);
    ArgandLabelOptions wrapped = label((ArgandByteView){"abcd",4});
    wrapped.style.wrap = ARGAND_WRAP_CLUSTER;
    CHECK(argand_label_mount(tree,none,visible,&wrapped,&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){2,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"a",node);
    glyph(tree,0,1,"c",node);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){4,1}) == ARGAND_RESULT_OK);
    glyph(tree,3,0,"d",node);
    CHECK(argand_tree_remove(tree,node) == ARGAND_RESULT_OK);

    ArgandPanelOptions panel = {.framed=true,.ascii=true,.border=ink};
    CHECK(argand_panel_mount(tree,none,visible,&panel,&node) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,2}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"+",node);
    glyph(tree,2,0,"-",node);
    panel.title = label((ArgandByteView){"B",1});
    panel.title.style.align = ARGAND_TEXT_ALIGN_CENTER;
    CHECK(argand_panel_set(tree,node,&panel) == ARGAND_RESULT_OK);
    glyph(tree,2,0,"-",node);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){5,2}) == ARGAND_RESULT_OK);
    glyph(tree,2,0,"B",node);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){1,1}) == ARGAND_RESULT_OK);
    glyph(tree,0,0,"+",node);
    CHECK(argand_tree_remove(tree,node) == ARGAND_RESULT_OK);

    CHECK(argand_rule_mount(tree,none,visible,(ArgandRuleOptions){.vertical=true,.color=ink},&node)
          == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree,(ArgandCellSize){3,4}) == ARGAND_RESULT_OK);
    glyph(tree,0,3,"│",node);
    glyph(tree,1,3,"",none);
    argand_tree_destroy(tree);
}

int main(void)
{
    two_compositions_and_lifetimes();
    stock_resize_and_style_changes();
    puts("Separately compiled custom indicator, stock components, two compositions and disposal passed.");
    return EXIT_SUCCESS;
}
