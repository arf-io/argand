#include <argand/style.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "style line %d: %s\n", __LINE__, #e); exit(EXIT_FAILURE); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)
#define VIEW(s) ((ArgandByteView){(s), sizeof(s)-1})
#define REF(n,p) ((ArgandPropertyRef){.node=(n),.id=(p)})
#define TEXT(s) ((ArgandValue){.kind=ARGAND_VALUE_TEXT,.as.text=VIEW(s)})
#define NUM(n) ((ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=(n)})
#define RED(n) ((ArgandValue){.kind=ARGAND_VALUE_RGBA,.as.rgba={(n),0,0,255}})
#define LIST(a) ((ArgandStyleSheets){.items=(a),.count=sizeof(a)/sizeof(*(a))})

enum { ROOT = 1, SIDEBAR, CONTENT, CARD, LABEL, OTHER };
enum { ACTIVE = 1, MUTED = 2, ALERT = 4 };
enum { DETAIL = 40, TEXT_NOTE, TEXT_OVERLAP, TEXT_INTERIOR };
enum { AMOUNT = 100, UNRELATED = 101 };

static ArgandStyleSheet *sheet(const ArgandStyleRule *rules, size_t count)
{
    ArgandStyleSheet *made = NULL;
    OK(argand_style_sheet_create(NULL, rules, count, &made));
    return made;
}

static ArgandNodeId box(ArgandTree *tree, ArgandNodeId parent, ArgandBoxLayoutKind orientation)
{
    ArgandNodeId node;
    const ArgandBoxLayout layout = {.kind=orientation};
    OK(argand_box_layout_mount(tree, parent, (ArgandMountOptions){.enabled=true}, &layout, &node));
    return node;
}

static ArgandNodeId label(ArgandTree *tree, ArgandNodeId parent, ArgandByteView text)
{
    const ArgandLabelOptions options = {.text=text,
        .style={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,
                .color={.foreground={255,255,255,255},.background={0,0,0,0}}}};
    ArgandNodeId node;
    OK(argand_label_mount(tree,parent,(ArgandMountOptions){.enabled=true},&options,&node));
    return node;
}

static void expect_label(ArgandTree *tree, ArgandNodeId node, const char *text)
{
    ArgandValue actual;
    OK(argand_tree_property_get(tree, REF(node,ARGAND_PROPERTY_TEXT), &actual));
    CHECK(actual.kind == ARGAND_VALUE_TEXT && actual.as.text.count == strlen(text));
    CHECK(!memcmp(actual.as.text.data, text, actual.as.text.count));
}

typedef struct Model {
    ArgandTree *tree;
    ArgandNodeId node;
    uint64_t amount, unrelated;
    unsigned committed, prepared;
} Model;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bound, ArgandCellSize *out)
{
    (void)state;
    (void)context;
    const uint32_t cols = bound.columns.min ? bound.columns.min :
        (!bound.columns.bounded || bound.columns.max != 0);
    const uint32_t rows = bound.rows.min ? bound.rows.min :
        (!bound.rows.bounded || bound.rows.max != 0);
    *out = (ArgandCellSize){cols, rows};
    return ARGAND_RESULT_OK;
}

static ArgandResult no_layout(const void *state, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    (void)state; (void)ctx; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult no_paint(const void *state, ArgandPaintContext *ctx, ArgandCellSize size)
{
    (void)state; (void)ctx; (void)size;
    return ARGAND_RESULT_OK;
}

static ArgandResult read_amount(const void *value, ArgandValue *out)
{
    *out = NUM(((const Model *)value)->amount);
    return ARGAND_RESULT_OK;
}

static ArgandResult prepare_amount(const void *value, ArgandValue number, void **prepared)
{
    (void)prepared;
    Model *model = (Model *)value;
    CHECK(argand_tree_apply_styles(model->tree, (ArgandStyleSheets){0}, NULL, 0, NULL, 0) == ARGAND_RESULT_WRONG_PHASE);
    ++model->prepared;
    return number.as.u64 <= 100 ? ARGAND_RESULT_OK : ARGAND_RESULT_OUT_OF_RANGE;
}

static void write_amount(void *value, ArgandValue number, void *prepared, bool commit)
{
    (void)prepared;
    Model *model = value;
    if (commit) {
        model->amount = number.as.u64;
        ++model->committed;
    }
}

static ArgandResult read_unrelated(const void *value, ArgandValue *out)
{
    *out = NUM(((const Model *)value)->unrelated);
    return ARGAND_RESULT_OK;
}

static void write_unrelated(void *value, ArgandValue number, void *prepared, bool commit)
{
    (void)prepared;
    if (commit) ((Model *)value)->unrelated = number.as.u64;
}

typedef struct Allocation { size_t attempts, refuse, live; } Allocation;
static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Allocation *count = context;
    CHECK(bytes && alignment);
    if (++count->attempts == count->refuse) return NULL;
    void *memory = malloc(bytes);
    CHECK(memory && (uintptr_t)memory % alignment == 0);
    ++count->live;
    return memory;
}

static void release(void *context, void *memory, size_t bytes, size_t alignment)
{
    Allocation *count = context;
    CHECK(memory && bytes && alignment && count->live);
    --count->live;
    free(memory);
}

static void mounted_styles(void)
{
    Allocation allocation = {0};
    const ArgandAllocator allocator = {.context=&allocation,.allocate=allocate,.release=release};
    ArgandTree *tree;
    OK(argand_tree_create(&allocator, &tree));
    const ArgandNodeId root = box(tree, (ArgandNodeId){0}, ARGAND_BOX_LAYOUT_ROW);
    const ArgandNodeId left = box(tree, root, ARGAND_BOX_LAYOUT_COLUMN);
    const ArgandNodeId right = box(tree, root, ARGAND_BOX_LAYOUT_COLUMN);
    const ArgandNodeId header = label(tree, left, VIEW("old"));
    const ArgandNodeId other = label(tree, right, VIEW("untouched"));
    Model model = {.tree=tree,.amount=2,.unrelated=99};
    const ArgandComponentOps custom = {.measure=measure,.layout=no_layout,.paint=no_paint};
    OK(argand_tree_mount(tree,left,&custom,&model,(ArgandMountOptions){.enabled=true},&model.node));
    const ArgandPropertyDescriptor descriptors[] = {
        {.id=AMOUNT,.kind=ARGAND_VALUE_U64,.invalidation=ARGAND_INVALIDATE_PAINT,.read=read_amount,.prepare=prepare_amount,.finish=write_amount},
        {.id=UNRELATED,.kind=ARGAND_VALUE_U64,.invalidation=ARGAND_INVALIDATE_NONE,.read=read_unrelated,.prepare=NULL,.finish=write_unrelated}
    };
    OK(argand_tree_define_properties(tree, model.node, descriptors, 2));
    OK(argand_tree_publish(tree, (ArgandCellSize){25,4}));

    char title[] = "styled";
    ArgandStyleRule base[] = {
        {.property=AMOUNT,.value=NUM(10)},
        {.selector={.relation=ARGAND_STYLE_ANCESTOR,.ancestor={.role=ROOT}},.property=AMOUNT,.value=NUM(20)},
        {.selector={.relation=ARGAND_STYLE_PARENT,.ancestor={.role=SIDEBAR}},.property=AMOUNT,.value=NUM(30)},
        {.selector={.relation=ARGAND_STYLE_PARENT,.ancestor={.role=CONTENT}},.property=AMOUNT,.value=NUM(45)},
        {.selector={.subject={.role=CARD,.region=DETAIL,.require=ACTIVE,.forbid=MUTED},
                    .relation=ARGAND_STYLE_PARENT,.ancestor={.role=SIDEBAR}},.property=AMOUNT,.value=NUM(55)},
        {.selector={.subject={.role=LABEL}},.property=ARGAND_PROPERTY_TEXT,.value=TEXT(title)},
        {.selector={.subject={.role=LABEL}},.property=ARGAND_PROPERTY_FOREGROUND,.value=RED(82)},
        {.property=UNRELATED,.value=NUM(7)}
    };
    ArgandStyleSheet *first = NULL;
    for (size_t attempt = 1; attempt <= 3; ++attempt) {
        const size_t live = allocation.live;
        allocation.refuse = allocation.attempts + attempt;
        CHECK(argand_style_sheet_create(&allocator, base, sizeof(base)/sizeof(*base), &first) ==
              ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(!first && allocation.live == live);
    }
    allocation.refuse = 0;
    OK(argand_style_sheet_create(&allocator, base, sizeof(base)/sizeof(*base), &first));
    title[0] = 'X';
    base[5].selector.subject.role = OTHER;
    const ArgandStyleRule late_rules[] = {
        {.selector={.subject={.role=LABEL}},.property=ARGAND_PROPERTY_FOREGROUND,.value=RED(91)},
        {.selector={.subject={.role=CARD,.region=DETAIL,.require=ACTIVE,.forbid=MUTED},
                    .relation=ARGAND_STYLE_PARENT,.ancestor={.role=SIDEBAR}},.property=AMOUNT,.value=NUM(56)},
        {.property=AMOUNT,.value=NUM(1)}
    };
    ArgandStyleSheet *late = sheet(late_rules, sizeof(late_rules)/sizeof(*late_rules));
    const ArgandStyleSheet *ordinary[] = {first,late};
    const ArgandStyleRule override_rules[] = {
        {.selector={.subject={.require=ALERT}},.property=AMOUNT,.value=NUM(70),.override=true}
    };
    ArgandStyleSheet *override_sheet = sheet(override_rules, 1);
    const ArgandStyleSheet *full[] = {first,late,override_sheet};
    ArgandStyleMount mounts[] = {{.node=root,.element={.role=ROOT}}, {.node=left,.element={.role=SIDEBAR}}, {.node=right,.element={.role=CONTENT}},
        {.node=header,.element={.role=LABEL}}, {.node=other,.element={.role=OTHER}}, {.node=model.node,.element={.role=CARD,.region=DETAIL,.states=ACTIVE}}};
    const ArgandPropertyRef targets[] = {REF(header,ARGAND_PROPERTY_TEXT), REF(header,ARGAND_PROPERTY_FOREGROUND),
        REF(model.node,AMOUNT), REF(other,ARGAND_PROPERTY_FOREGROUND)};
    for (size_t offset = 1; offset <= 2; ++offset) {
        const size_t live = allocation.live;
        allocation.refuse = allocation.attempts + offset;
        CHECK(argand_tree_apply_styles(tree, LIST(ordinary), mounts, 6, targets, 4) == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(model.amount == 2 && allocation.live == live && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
        expect_label(tree,header,"old");
    }
    allocation.refuse = 0;
    OK(argand_tree_apply_styles(tree, LIST(ordinary), mounts, 6, targets, 4));
    CHECK(model.amount == 56 && model.unrelated == 99);
    expect_label(tree,header,"styled");
    expect_label(tree,other,"untouched");
    ArgandValue color;
    OK(argand_tree_property_get(tree, REF(other,ARGAND_PROPERTY_FOREGROUND), &color));
    CHECK(color.as.rgba.red == 255);
    OK(argand_tree_publish(tree,(ArgandCellSize){25,4}));
    ArgandCellView cell;
    OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){0,0},&cell));
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 's' && cell.style.foreground.red == 91);
    mounts[5].element.states = ACTIVE|MUTED;
    OK(argand_tree_apply_styles(tree, LIST(full), mounts, 6, &targets[2], 1));
    CHECK(model.amount == 30);
    mounts[5].element.states = ACTIVE|ALERT;
    OK(argand_tree_apply_styles(tree, LIST(full), mounts, 6, &targets[2], 1));
    CHECK(model.amount == 70);

    OK(argand_tree_publish(tree, (ArgandCellSize){25,4}));
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandStyleRule bad_rules[] = {
        {.property=ARGAND_PROPERTY_TEXT,.value=TEXT("discard"),.override=true},
        {.property=AMOUNT,.value=NUM(101),.override=true}
    };
    ArgandStyleSheet *bad = sheet(bad_rules, 2);
    const ArgandStyleSheet *bad_layers[] = {bad};
    const size_t live = allocation.live;
    CHECK(argand_tree_apply_styles(tree, LIST(bad_layers), mounts, 6, targets, 4) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(allocation.live == live && model.amount == 70 && model.unrelated == 99);
    CHECK(argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    expect_label(tree,header,"styled");

    OK(argand_tree_move(tree,model.node,right));
    ArgandNodeGeometry committed;
    OK(argand_tree_geometry(tree,model.node,&committed));
    CHECK(committed.parent.slot == left.slot);
    OK(argand_tree_apply_styles(tree, LIST(ordinary), mounts, 6, &targets[2], 1));
    CHECK(model.amount == 45 && model.unrelated == 99);
    OK(argand_tree_remove(tree, model.node));
    CHECK(argand_tree_apply_styles(tree, LIST(ordinary), mounts, 6, targets, 4) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
    argand_style_sheet_destroy(first);
    argand_style_sheet_destroy(late);
    argand_style_sheet_destroy(override_sheet);
    argand_style_sheet_destroy(bad);
    CHECK(allocation.live == 0);
    puts("nested styles, override and declaration order, domain rollback, live reparenting and unlisted data passed");
}

typedef struct MountedText {
    const ArgandTextLayout *layout;
    const ArgandTextPaintOptions *options;
    const ArgandTextStyles *styles;
} MountedText;

static ArgandResult paint_mount(const void *value, ArgandPaintContext *ctx, ArgandCellSize size)
{
    (void)size;
    const MountedText *mounted = value;
    return argand_paint_styled_text(ctx, (ArgandCellPoint){0}, mounted->layout, mounted->options, mounted->styles);
}

static void check_span(const ArgandFrame *frame, const ArgandTextLayout *layout, size_t start,
                        unsigned red, unsigned back, ArgandOwnerToken owner, uint8_t width)
{
    for (size_t i = 0; i < argand_text_layout_cluster_count(layout); ++i) {
        ArgandClusterView cluster;
        OK(argand_text_layout_cluster(layout,i,&cluster));
        if (cluster.source.begin != start) continue;
        ArgandCellView cell;
        OK(argand_frame_cell(frame, cluster.position, &cell));
        CHECK(cell.owner == owner && cell.glyph_columns == width && cell.style.foreground.red == red);
        CHECK(cell.glyph.count == cluster.glyph.count && !memcmp(cell.glyph.data,cluster.glyph.data,cell.glyph.count));
        ArgandCellBackground background;
        OK(argand_frame_background(frame, cluster.position, &background));
        CHECK(background.color.red == back);
        if (width == 2) {
            ++cluster.position.x;
            ArgandCellView tail;
            OK(argand_frame_cell(frame, cluster.position,&tail));
            CHECK(tail.glyph_columns == 2 && tail.lead.x == cluster.position.x - 1 && tail.owner == owner);
        }
        return;
    }
    CHECK(false);
}

static void text_styles(void)
{
    const char logical[] = "Ae\xcc\x81\xe7\x95\x8c" "B \xd7\x90";
    ArgandText *text;
    OK(argand_text_create(NULL, VIEW(logical), &text));
    ArgandTextCluster b;
    OK(argand_text_cluster(text,3,&b));
    CHECK(b.source.begin == 7);
    ArgandTextLayout *layout;
    const ArgandTextLayoutOptions layout_options = {.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4,
                                               .base_direction=ARGAND_DIRECTION_RTL};
    OK(argand_text_layout_create(NULL,text,&layout_options,&layout));
    argand_text_destroy(text);
    const ArgandStyleRule text_rules[] = {
        {.selector={.subject={.role=LABEL,.require=ACTIVE}},.property=ARGAND_PROPERTY_FOREGROUND,.value=RED(40)},
        {.selector={.text_region=TEXT_NOTE},.property=ARGAND_PROPERTY_FOREGROUND,.value=RED(60)},
        {.selector={.text_region=TEXT_NOTE,.match_characters=true,.first_scalar=0x0301,.last_scalar=0x0301},
         .property=ARGAND_PROPERTY_FOREGROUND,.value=RED(100)},
        {.selector={.text_region=TEXT_OVERLAP},.property=ARGAND_PROPERTY_BACKGROUND,.value=RED(30)},
        {.selector={.text_region=TEXT_INTERIOR},.property=ARGAND_PROPERTY_BACKGROUND,.value=RED(240),.override=true},
        {.selector={.match_bytes=true,.bytes={4,7}},.property=ARGAND_PROPERTY_FOREGROUND,.value=RED(140),.override=true},
        {.selector={.cluster_id=b.id},.property=ARGAND_PROPERTY_FOREGROUND,.value=RED(180),.override=true},
        {.selector={.match_characters=true,.first_scalar=0x05d0,.last_scalar=0x05d0},
         .property=ARGAND_PROPERTY_BACKGROUND,.value=RED(65),.override=true}
    };
    ArgandStyleSheet *rules = sheet(text_rules, sizeof(text_rules)/sizeof(*text_rules));
    const ArgandStyleSheet *layers[] = {rules};
    const ArgandStyleRegion regions[] = {{.tag=TEXT_NOTE,.bytes={1,7}}, {.tag=TEXT_OVERLAP,.bytes={1,2}}, {.tag=TEXT_INTERIOR,.bytes={2,4}}};
    const ArgandTextStyles styles = {.sheets=LIST(layers), .path.element={.role=LABEL,.region=0,.states=ACTIVE},
                                     .regions=regions,.region_count=3};
    const ArgandTextPaintSpan span = {.source={1,7},.style={.color={.foreground={255,255,255,255},.background={8,0,0,255}},.owner=53}};
    const ArgandPaint procedural = {.kind=ARGAND_PAINT_SOLID,.content.solid={.space=ARGAND_COLOR_SRGB,
        .channel={1,0,0},.alpha=1},.opacity=.25};
    const ArgandTextPaintOptions options = {.base={.color={.foreground={255,255,255,255},.background={5,0,0,255}},
        .owner=17,.foreground=&procedural},.spans=&span,.count=1};
    const ArgandCellSize size = argand_text_layout_size(layout);
    ArgandFrame *frame;
    OK(argand_frame_create(NULL,size,&frame));
    ArgandSurfaceView view;
    OK(argand_surface_root(frame,&view));
    OK(argand_style_text_paint(&view,(ArgandCellPoint){0},layout,&options,&styles));
    check_span(frame,layout,0,40,5,17,1);
    check_span(frame,layout,1,100,30,53,1);
    check_span(frame,layout,4,140,8,53,2);
    check_span(frame,layout,7,180,5,17,1);
    check_span(frame,layout,9,40,65,17,1);

    const ArgandStyleRule invalid_rule = {.selector={.match_bytes=true,.bytes={4,7}},
        .property=ARGAND_PROPERTY_FOREGROUND,.value=NUM(1),.override=true};
    ArgandStyleSheet *invalid = sheet(&invalid_rule,1);
    const ArgandStyleSheet *bad[] = {rules,invalid};
    ArgandTextStyles failed = styles;
    failed.sheets = LIST(bad);
    CHECK(argand_style_text_paint(&view,(ArgandCellPoint){0},layout,&options,&failed) == ARGAND_RESULT_INVALID_ARGUMENT);
    check_span(frame,layout,1,100,30,53,1);
    check_span(frame,layout,4,140,8,53,2);

    const ArgandStyleSubject text_subject = {.path=styles.path,.source=VIEW(logical),.text={1,4},
        .regions=regions,.region_count=3};
    bool matched = false;
    ArgandValue resolved;
    OK(argand_style_resolve(LIST(layers), &text_subject, ARGAND_PROPERTY_FOREGROUND, &matched, &resolved));
    CHECK(matched && resolved.as.rgba.red == 100);
    resolved = NUM(20);
    OK(argand_style_resolve(LIST(layers), &text_subject, AMOUNT, &matched, &resolved));
    CHECK(!matched && resolved.as.u64 == 20);

    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    const ArgandComponentOps ops = {.measure=measure,.layout=no_layout,.paint=paint_mount};
    MountedText mounted = {layout,&options,&styles};
    OK(argand_tree_mount(tree,(ArgandNodeId){0},&ops,&mounted,(ArgandMountOptions){.enabled=true},&node));
    OK(argand_tree_publish(tree,size));
    check_span(argand_tree_frame(tree),layout,1,100,30,argand_node_owner(node),1);
    check_span(argand_tree_frame(tree),layout,4,140,8,argand_node_owner(node),2);
    const ArgandFrame *previous = argand_tree_frame(tree);
    mounted.styles = &failed;
    OK(argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT));
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_INVALID_ARGUMENT && argand_tree_frame(tree) == previous);
    check_span(previous,layout,4,140,8,argand_node_owner(node),2);
    argand_tree_destroy(tree);
    argand_frame_destroy(frame);
    argand_text_layout_destroy(layout);
    argand_style_sheet_destroy(invalid);
    argand_style_sheet_destroy(rules);
    puts("logical UTF-8 regions, scalar and cluster selectors, bidi, whole wide glyphs and paint ownership passed");
}

static void invalid_inputs(void)
{
    ArgandStyleRule rule = {.selector.subject={.require=ACTIVE,.forbid=ACTIVE},
                            .property=ARGAND_PROPERTY_FOREGROUND,.value=RED(45)};
    ArgandStyleSheet *sentinel = NULL;
    CHECK(argand_style_sheet_create(NULL, &rule, 1, &sentinel) == ARGAND_RESULT_INVALID_ARGUMENT && !sentinel);
    rule.selector.subject = (ArgandStyleCondition){0};
    rule.selector.match_characters = true;
    rule.selector.first_scalar = 0xd800;
    rule.selector.last_scalar = 0xdfff;
    CHECK(argand_style_sheet_create(NULL, &rule, 1, &sentinel) == ARGAND_RESULT_INVALID_ARGUMENT && !sentinel);
    rule.selector.first_scalar = rule.selector.last_scalar = 0x0301;
    ArgandStyleSheet *valid = sheet(&rule, 1);
    const ArgandStyleSheet *layers[] = {valid};
    const ArgandStyleSubject malformed = {.source=VIEW("e\xcc\x81"),.text={2,3}};
    ArgandValue unchanged = NUM(55);
    bool matched = true;
    CHECK(argand_style_resolve(LIST(layers), &malformed, ARGAND_PROPERTY_FOREGROUND, &matched, &unchanged) ==
          ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(matched && unchanged.kind == ARGAND_VALUE_U64 && unchanged.as.u64 == 55);
    argand_style_sheet_destroy(valid);
}

int main(void)
{
    mounted_styles();
    text_styles();
    invalid_inputs();
    return EXIT_SUCCESS;
}
