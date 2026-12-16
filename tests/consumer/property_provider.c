#include <argand/property.h>
#include <argand/state.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr,"property provider line %d: %s\n",__LINE__,#e); exit(1); } } while (0)
#define OK(e) CHECK((e) == ARGAND_RESULT_OK)

enum { TITLE = 100, AMOUNT, READ_ONLY };
typedef struct Model {
    ArgandTree *tree;
    ArgandNodeId node;
    char title[32], order[16];
    size_t extent, transactions;
    uint64_t amount;
    unsigned released, disposed;
    bool write_twice;
} Model;

static ArgandResult measure(const void *s, ArgandMeasureContext *ctx, ArgandConstraints limits, ArgandCellSize *out)
{
    (void)s; (void)ctx; (void)limits;
    *out = (ArgandCellSize){1,1};
    return ARGAND_RESULT_OK;
}
static ArgandResult layout(const void *s, ArgandLayoutContext *ctx, ArgandCellSize size)
{
    (void)s; (void)ctx; (void)size;
    return ARGAND_RESULT_OK;
}
static ArgandResult paint(const void *s, ArgandPaintContext *ctx, ArgandCellSize size)
{
    (void)s; (void)ctx; (void)size;
    return ARGAND_RESULT_OK;
}
static void dispose(void *state)
{
    Model *m = state;
    CHECK(m->released == 1);
    ++m->disposed;
}
static void release(void *context)
{
    Model *m = context;
    CHECK(!m->disposed);
    ++m->released;
}
static ArgandResult read(void *context, ArgandPropertyId id, ArgandPropertyOutput *out)
{
    Model *m = context;
    ArgandValue nested;
    CHECK(argand_tree_property_get(m->tree,(ArgandPropertyRef){.node=m->node,.id=id},&nested) == ARGAND_RESULT_WRONG_PHASE);
    if (id != TITLE) return argand_property_output_set(out,(ArgandValue){.kind=ARGAND_VALUE_U64,.as.u64=m->amount});
    char copied[sizeof(m->title)];
    memcpy(copied,m->title,m->extent);
    const ArgandValue value = {.kind=ARGAND_VALUE_TEXT,.as.text={copied,m->extent}};
    const ArgandResult result = argand_property_output_set(out,value);
    if (result != ARGAND_RESULT_OK) return result;
    if (m->write_twice) CHECK(argand_property_output_set(out,value) == ARGAND_RESULT_INVALID_ARGUMENT);
    memset(copied,0,sizeof(copied));
    return ARGAND_RESULT_OK;
}
static ArgandResult prepare(void *context, ArgandPropertyId id, ArgandValue value, void **prepared)
{
    Model *m = context;
    m->order[m->transactions++] = id == TITLE ? 'T' : 'A';
    CHECK(argand_tree_properties_apply(m->tree,NULL,0) == ARGAND_RESULT_WRONG_PHASE);
    if ((id == AMOUNT && value.as.u64 > 100) || (id == TITLE && value.as.text.count > sizeof(m->title)))
        return ARGAND_RESULT_OUT_OF_RANGE;
    *prepared = m;
    return ARGAND_RESULT_OK;
}
static void finish(void *context, ArgandPropertyId id, ArgandValue value, void *prepared, bool commit)
{
    Model *m = context;
    CHECK(prepared == m);
    m->order[m->transactions++] = commit ? (id == TITLE ? 't' : 'a') : 'd';
    if (!commit) return;
    if (id == TITLE) {
        m->extent = value.as.text.count;
        if (m->extent) memcpy(m->title,value.as.text.data,m->extent);
    } else m->amount = value.as.u64;
}

int main(void)
{
    Model m = {.title="start",.extent=5,.amount=7};
    OK(argand_tree_create(NULL,&m.tree));
    const ArgandComponentOps ops = {.measure=measure,.layout=layout,.paint=paint,.dispose=dispose};
    OK(argand_tree_mount(m.tree,(ArgandNodeId){0},&ops,&m,(ArgandMountOptions){.enabled=true},&m.node));
    ArgandPropertyProvider provider = {.context=&m,.read=read,.prepare=prepare,.finish=finish,.release=release};
    ArgandPropertyInfo declarations[] = {{.id=TITLE,.kind=ARGAND_VALUE_TEXT,.writable=true,.invalidation=ARGAND_INVALIDATE_LAYOUT},
        {.id=AMOUNT,.kind=ARGAND_VALUE_U64,.writable=true,.invalidation=ARGAND_INVALIDATE_PAINT},{.id=READ_ONLY,.kind=ARGAND_VALUE_U64,.writable=false,.invalidation=ARGAND_INVALIDATE_NONE}};
    const ArgandPropertyInfo duplicate[] = {declarations[0],declarations[0]};
    CHECK(argand_tree_define_property_provider(m.tree,m.node,duplicate,2,&provider) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!m.released);
    OK(argand_tree_define_property_provider(m.tree,m.node,declarations,3,&provider));
    CHECK(argand_tree_define_property_provider(m.tree,m.node,declarations,3,&provider) == ARGAND_RESULT_INVALID_ARGUMENT);
    provider.read = NULL;
    declarations[0].id = 1;
    const ArgandPropertyRef title = {.node=m.node,.id=TITLE}, amount = {.node=m.node,.id=AMOUNT};
    ArgandPropertyInfo info;
    OK(argand_tree_property_at(m.tree,m.node,0,&info));
    CHECK(info.id == TITLE && info.kind == ARGAND_VALUE_TEXT && info.writable && info.invalidation == ARGAND_INVALIDATE_LAYOUT);
    ArgandValue first, again;
    OK(argand_tree_property_get(m.tree,title,&first));
    OK(argand_tree_property_get(m.tree,title,&again));
    CHECK(first.as.text.data == again.as.text.data && !memcmp(first.as.text.data,"start",5));
    m.write_twice = true;
    CHECK(argand_tree_property_get(m.tree,title,&again) == ARGAND_RESULT_INVALID_ARGUMENT);
    m.write_twice = false;
    const ArgandByteView replacement = {"e\xcc\x81\0",4};
    ArgandPropertyAssignment changes[] = {{.property=title,.value={.kind=ARGAND_VALUE_TEXT,.as.text=replacement}},
        {.property=amount,.value={.kind=ARGAND_VALUE_U64,.as.u64=101}}};
    CHECK(argand_tree_properties_apply(m.tree,changes,2) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(m.transactions == 3 && !memcmp(m.order,"TAd",3) && m.amount == 7);
    CHECK(m.extent == 5 && !memcmp(m.title,"start",5));
    changes[1].value.as.u64 = 10;
    OK(argand_tree_properties_apply(m.tree,changes,2));
    CHECK(m.transactions == 7 && !memcmp(m.order+3,"TAta",4) && m.amount == 10);
    OK(argand_tree_property_get(m.tree,title,&again));
    CHECK(again.as.text.count == 4 && !memcmp(again.as.text.data,replacement.data,4));
    CHECK(argand_tree_property_set(m.tree,(ArgandPropertyRef){.node=m.node,.id=READ_ONLY},changes[1].value) ==
          ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    const ArgandPropertyRef refs[] = {title,amount};
    ArgandStateSnapshot *snapshot;
    OK(argand_tree_state_capture(m.tree,refs,2,NULL,&snapshot));
    OK(argand_tree_state_restore(m.tree,refs,2,snapshot));
    argand_state_snapshot_destroy(snapshot);
    OK(argand_tree_remove(m.tree,m.node));
    CHECK(m.disposed == 1 && m.released == 1);
    argand_tree_destroy(m.tree);
    puts("property provider order TAdTAta, stable text, snapshot restore, released before dispose");
}
