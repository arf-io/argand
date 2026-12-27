#include "carry.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NONE ARGAND_JSON_NONE

/* A place in one of the three snapshots. An absent one has the token NONE. */
typedef struct At { const ArgandJson *json; uint32_t token; } At;
typedef struct Three { At old, plain, now; } Three;

static bool there(At a) { return a.token != NONE; }
static ArgandJsonType type(At a) { return there(a) ? argand_json_token(a.json, a.token)->type : ARGAND_JSON_NULL; }
static At field(At a, const char *name) { return (At){a.json, there(a) ? argand_json_field(a.json, a.token, name) : NONE}; }
static bool equal(At a, At b) { return there(a) == there(b) && (!there(a) || argand_json_equal(a.json, a.token, b.json, b.token)); }
static double number(At a) { return type(a) == ARGAND_JSON_NUMBER ? argand_json_token(a.json, a.token)->number : 0; }
static double larger(At a, At b) { return number(a) > number(b) ? number(a) : number(b); }
static Three three(Three t, const char *name) { return (Three){field(t.old, name), field(t.plain, name), field(t.now, name)}; }

/* The field of an object whose name is the text of another token. */
static At like(At object, At name)
{
    for (uint32_t key = there(object) ? argand_json_first(object.json, object.token) : NONE; key != NONE; key = argand_json_after(object.json, object.token, key))
        if (argand_json_equal(object.json, key, name.json, name.token)) return (At){object.json, key + 1};
    return (At){object.json, NONE};
}

/* The person's, and the file says nothing new about it. */
static bool theirs(Three t) { return equal(t.plain, t.now) && !equal(t.old, t.plain); }

static void raw(ArgandJsonWriter *w, At a) { argand_json_write_raw(w, argand_json_span(a.json, a.token)); }

/* A key that is there already as JSON. */
static ArgandResult key_of(ArgandJsonWriter *w, At key)
{
    char small[256];
    const size_t bytes = argand_json_span(key.json, key.token).count + 1;
    char *name = bytes <= sizeof small ? small : malloc(bytes);
    if (!name) return ARGAND_RESULT_ALLOCATION_FAILED;
    ArgandResult r = argand_json_string(key.json, key.token, name, bytes, NULL);
    if (!r) r = argand_json_write_key(w, name);
    if (name != small) free(name);
    return r;
}

/* ---- names ---- */

/* Where the names of a list or an object are, for a scene can have thousands of parts. A snapshot writes the same name
 * with the same bytes each time. */
typedef struct Name { At name, record; } Name;
typedef struct Index { Name *slots; size_t mask; bool failed; } Index;

static size_t hash_of(At name)
{
    const ArgandByteView text = argand_json_span(name.json, name.token);
    uint64_t hash = 14695981039346656037u;
    for (size_t i = 0; i < text.count; i++) hash = (hash ^ (unsigned char)((const char *)text.data)[i]) * 1099511628211u;
    return (size_t)(hash ^ hash >> 32);
}

static Index index_for(size_t count)
{
    Index out = {.mask = 15};
    while (out.mask < count * 2) out.mask = out.mask * 2 + 1;
    out.slots = calloc(out.mask + 1, sizeof *out.slots);
    out.failed = !out.slots;
    return out;
}

static void enter(Index *index, At name, At record)
{
    if (index->failed || !there(name)) return;
    size_t at = hash_of(name) & index->mask;
    while (index->slots[at].name.json && !equal(index->slots[at].name, name)) at = (at + 1) & index->mask;
    if (!index->slots[at].name.json) index->slots[at] = (Name){name, record};       /* the first of a name counts */
}

static At found(const Index *index, At name)
{
    if (index->failed || !there(name)) return (At){name.json, NONE};
    size_t at = hash_of(name) & index->mask;
    while (index->slots[at].name.json && !equal(index->slots[at].name, name)) at = (at + 1) & index->mask;
    return index->slots[at].name.json ? index->slots[at].record : (At){name.json, NONE};
}

/* The members of an object by their keys. */
static Index members_of(At object)
{
    const bool good = type(object) == ARGAND_JSON_OBJECT;
    Index out = index_for(good ? argand_json_token(object.json, object.token)->count : 0);
    for (uint32_t key = good ? argand_json_first(object.json, object.token) : NONE; key != NONE; key = argand_json_after(object.json, object.token, key))
        enter(&out, (At){object.json, key}, (At){object.json, key + 1});
    return out;
}

/* ---- records of a list ---- */

/* How a list names its records. Rules have their id in the command that made them. */
static At name_of(At record, const char *name)
{
    return strcmp(name, "command.id") ? field(record, name) : field(field(record, "command"), "id");
}

static Index records_by(At list, const char *name)
{
    const bool good = type(list) == ARGAND_JSON_ARRAY;
    Index out = index_for(good ? argand_json_token(list.json, list.token)->count : 0);
    for (uint32_t item = good ? argand_json_first(list.json, list.token) : NONE; item != NONE; item = argand_json_after(list.json, list.token, item))
        enter(&out, name_of((At){list.json, item}, name), (At){list.json, item});
    return out;
}

typedef struct Records { Three *at; size_t count, capacity; bool failed; } Records;

static void add(Records *r, Three t)
{
    if (r->count == r->capacity) {
        const size_t capacity = r->capacity ? r->capacity * 2 : 64;
        Three *grown = realloc(r->at, capacity * sizeof *grown);
        if (!grown) { r->failed = true; return; }
        r->at = grown;
        r->capacity = capacity;
    }
    r->at[r->count++] = t;
}

/* Every record of now with its likes in the other two, then those that only old has: a press made them. */
static Records records_of(Three lists, const char *name)
{
    Index old = records_by(lists.old, name), plain = records_by(lists.plain, name), now = records_by(lists.now, name);
    Records out = {.failed = old.failed || plain.failed || now.failed};
    if (type(lists.now) == ARGAND_JSON_ARRAY)
        for (uint32_t item = argand_json_first(lists.now.json, lists.now.token); item != NONE; item = argand_json_after(lists.now.json, lists.now.token, item)) {
            const At record = {lists.now.json, item}, wanted = name_of(record, name);
            add(&out, (Three){found(&old, wanted), found(&plain, wanted), record});
        }
    if (type(lists.old) == ARGAND_JSON_ARRAY)
        for (uint32_t item = argand_json_first(lists.old.json, lists.old.token); item != NONE; item = argand_json_after(lists.old.json, lists.old.token, item)) {
            const At record = {lists.old.json, item}, wanted = name_of(record, name);
            if (!there(found(&plain, wanted)) && !there(found(&now, wanted))) add(&out, (Three){record, {lists.plain.json, NONE}, {lists.now.json, NONE}});
        }
    free(old.slots);
    free(plain.slots);
    free(now.slots);
    return out;
}

/* A record as it is, but for one field. */
static ArgandResult with(ArgandJsonWriter *w, At record, const char *name, double value)
{
    ArgandResult r = argand_json_write_begin(w, '{');
    argand_json_write_key(w, name);
    argand_json_write_number(w, value);
    for (uint32_t key = argand_json_first(record.json, record.token); key != NONE && !r; key = argand_json_after(record.json, record.token, key)) {
        if (argand_json_string_equal(record.json, key, name)) continue;
        r = key_of(w, (At){record.json, key});
        raw(w, (At){record.json, key + 1});
    }
    argand_json_write_end(w);
    return r;
}

/* ---- the parts of a snapshot ---- */

typedef struct Merge {
    Three root;
    ArgandJsonWriter *w;
    Records elements;           /* those that stay, in their order; one that only old has comes last */
    Index ids;                  /* and their ids */
    Records rules;              /* the style rules that stay */
    bool any;
    bool other_values;          /* the file gives a value both documents have another content */
    ArgandResult result;
} Merge;

static void keep(Merge *m, ArgandResult r) { if (r && !m->result) m->result = r; }

/* Values keep their place in the list of now. */
static void values(Merge *m)
{
    Records list = records_of(three(m->root, "values"), "path");
    keep(m, list.failed ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK);
    argand_json_write_begin(m->w, '[');
    for (size_t i = 0; i < list.count && !m->result; i++) {
        const Three t = list.at[i], value = three(t, "value");
        const At record = there(t.now) ? t.now : t.old;
        if (type(field(record, "used")) != ARGAND_JSON_TRUE) continue;
        const bool take = there(t.now) && there(t.old) && theirs(value) && equal(field(t.old, "type"), field(t.now, "type"));
        m->any |= take || !there(t.now);
        m->other_values |= there(t.now) && there(t.plain) && !equal(value.plain, value.now);
        argand_json_write_begin(m->w, '{');
        for (uint32_t key = argand_json_first(record.json, record.token); key != NONE; key = argand_json_after(record.json, record.token, key)) {
            keep(m, key_of(m->w, (At){record.json, key}));
            raw(m->w, take && argand_json_string_equal(record.json, key, "value") ? value.old : (At){record.json, key + 1});
        }
        argand_json_write_end(m->w);
    }
    argand_json_write_end(m->w);
    free(list.at);
}

/* The rules of a list: a rule belongs with what it remembers, so one is taken whole. A rule the file changed starts
 * with the events that are over: a press of before does not make it fire. */
static Records rules_of(Merge *m, const char *name)
{
    Records list = records_of(three(m->root, name), "command.id"), out = {0};
    for (size_t i = 0; i < list.count; i++) {
        Three t = list.at[i];
        const Three command = three(t, "command");
        const bool unchanged = there(t.now) && equal(command.plain, command.now);
        if (!there(t.now)) m->any = true;
        else if (unchanged && !there(t.old)) { m->any = true; continue; }       /* a press removed it */
        else if (unchanged) { m->any |= !equal(t.old, t.plain); t.now.token = NONE; }
        add(&out, t);
    }
    out.failed |= list.failed;
    free(list.at);
    keep(m, out.failed ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK);
    return out;
}

static void triggers(Merge *m, double next_intent)
{
    Records list = rules_of(m, "triggers");
    argand_json_write_begin(m->w, '[');
    for (size_t i = 0; i < list.count && !m->result; i++) {
        const At record = there(list.at[i].now) ? list.at[i].now : list.at[i].old;
        argand_json_write_begin(m->w, '{');
        for (uint32_t key = argand_json_first(record.json, record.token); key != NONE; key = argand_json_after(record.json, record.token, key)) {
            keep(m, key_of(m->w, (At){record.json, key}));
            if (argand_json_string_equal(record.json, key, "slot")) argand_json_write_integer(m->w, (int64_t)i);
            else if (there(list.at[i].now) && argand_json_string_equal(record.json, key, "lastIntent")) argand_json_write_number(m->w, next_intent - 1);
            else raw(m->w, (At){record.json, key + 1});
        }
        argand_json_write_end(m->w);
    }
    argand_json_write_end(m->w);
    free(list.at);
}

/* Commands that are due later. One that a press took back or gave stays so. */
static void pending(Merge *m)
{
    Records list = records_of(three(m->root, "pending"), "id");
    keep(m, list.failed ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK);
    int64_t slot = 0;
    argand_json_write_begin(m->w, '[');
    for (size_t i = 0; i < list.count && !m->result; i++) {
        const Three t = list.at[i], command = three(t, "command"), due = three(t, "atUs");
        const bool unchanged = there(t.now) && there(t.plain) && equal(command.plain, command.now) && equal(due.plain, due.now);
        const bool take = !there(t.now) || (unchanged && (!equal(command.old, command.plain) || !equal(due.old, due.plain)));
        m->any |= take;
        if (take && !there(t.old)) continue;
        keep(m, with(m->w, take ? t.old : t.now, "slot", (double)slot++));
    }
    argand_json_write_end(m->w);
    free(list.at);
}

/* Resources are only added: something may name one. */
static double resources(Merge *m, double order)
{
    Records list = records_of(three(m->root, "resources"), "id");
    keep(m, list.failed ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK);
    argand_json_write_begin(m->w, '[');
    for (size_t i = 0; i < list.count && !m->result; i++) {
        const Three t = list.at[i], args = three(t, "args"), op = three(t, "op");
        const bool take = !there(t.now) || (there(t.old) && there(t.plain) && equal(op.old, op.now) && theirs(args));
        m->any |= take;
        keep(m, with(m->w, take ? t.old : t.now, "order", there(t.now) ? number(field(t.now, "order")) : order++));
    }
    argand_json_write_end(m->w);
    free(list.at);
    return order;
}

/* An element that is the same part in all three: only then can its fields be told apart one by one. */
static bool one_part(Three t)
{
    const Three op = three(t, "op");
    return there(t.old) && there(t.plain) && there(t.now) && equal(op.old, op.now) && equal(op.plain, op.now);
}

static At argument(Three t, const char *name)
{
    const Three a = three(three(t, "args"), name);
    if (!there(t.now)) return a.old;
    return one_part(t) && theirs(a) ? a.old : a.now;
}

static At id_of(Three t) { return field(there(t.now) ? t.now : t.old, "id"); }

/* Which elements there are: those of now, without what a press took away, and what a press made. None stays without its
 * parent. */
static void choose_elements(Merge *m)
{
    Records list = records_of(three(m->root, "elements"), "id"), out = {0};
    for (size_t i = 0; i < list.count; i++) {
        const Three t = list.at[i], args = three(t, "args");
        if (!there(t.now)) m->any = true;
        else if (there(t.plain) && !there(t.old) && equal(args.plain, args.now)) { m->any = true; continue; }
        add(&out, t);
    }
    out.failed |= list.failed;
    free(list.at);
    for (bool again = !out.failed; again;) {
        Index ids = index_for(out.count);
        size_t n = 0;
        for (size_t i = 0; i < out.count; i++) enter(&ids, id_of(out.at[i]), id_of(out.at[i]));
        for (size_t i = 0; i < out.count; i++) {
            const At parent = argument(out.at[i], "parent");
            if (type(parent) != ARGAND_JSON_STRING || there(found(&ids, parent))) out.at[n++] = out.at[i];
        }
        /* A part whose parent went in this round goes in the next. */
        again = n < out.count && !ids.failed;
        out.failed |= ids.failed;
        out.count = n;
        free(again || out.failed ? ids.slots : NULL);
        if (!again && !out.failed) m->ids = ids;
    }
    keep(m, out.failed ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK);
    m->elements = out;
}

static double elements(Merge *m, double order)
{
    argand_json_write_begin(m->w, '[');
    for (size_t i = 0; i < m->elements.count && !m->result; i++) {
        const Three t = m->elements.at[i], args = three(t, "args");
        const bool parts = one_part(t);
        const At record = there(t.now) ? t.now : t.old, base = there(t.now) ? args.now : args.old;
        argand_json_write_begin(m->w, '{');
        argand_json_write_key(m->w, "id");
        raw(m->w, field(record, "id"));
        argand_json_write_key(m->w, "op");
        raw(m->w, field(record, "op"));
        argand_json_write_key(m->w, "args");
        argand_json_write_begin(m->w, '{');
        for (uint32_t key = argand_json_first(base.json, base.token); key != NONE; key = argand_json_after(base.json, base.token, key)) {
            const At name = {base.json, key};
            const Three value = {like(args.old, name), like(args.plain, name), {base.json, key + 1}};
            const bool take = parts && theirs(value);
            m->any |= take;
            if (take && !there(value.old)) continue;
            keep(m, key_of(m->w, name));
            raw(m->w, take ? value.old : value.now);
        }
        for (uint32_t key = parts ? argand_json_first(args.old.json, args.old.token) : NONE; key != NONE; key = argand_json_after(args.old.json, args.old.token, key)) {
            const At name = {args.old.json, key};
            if (there(like(args.plain, name)) || there(like(args.now, name))) continue;
            m->any = true;
            keep(m, key_of(m->w, name));
            raw(m->w, (At){args.old.json, key + 1});
        }
        argand_json_write_end(m->w);
        argand_json_write_key(m->w, "order");
        argand_json_write_number(m->w, there(t.now) ? number(field(t.now, "order")) : order++);
        argand_json_write_end(m->w);
    }
    argand_json_write_end(m->w);
    return order;
}

static bool stands(const Merge *m, At id) { return m->ids.slots && there(found(&m->ids, id)); }

/* What rules said of parts that are not there. A part that is there again has no use for it. */
static void hidden(Merge *m)
{
    const Three all = three(m->root, "hidden");
    const bool take = theirs(all);
    m->any |= take;
    const At list = take ? all.old : all.now;
    argand_json_write_key(m->w, "hidden");
    argand_json_write_begin(m->w, '[');
    for (uint32_t item = there(list) ? argand_json_first(list.json, list.token) : NONE; item != NONE; item = argand_json_after(list.json, list.token, item)) {
        const At id = field((At){list.json, item}, "id"), parent = field((At){list.json, item}, "parent");
        if (!stands(m, id) && !(there(parent) && stands(m, parent))) raw(m->w, (At){list.json, item});
    }
    argand_json_write_end(m->w);
}

static void style_rules(Merge *m)
{
    m->rules = rules_of(m, "styleRules");
    argand_json_write_begin(m->w, '[');
    for (size_t i = 0; i < m->rules.count && !m->result; i++) keep(m, with(m->w, there(m->rules.at[i].now) ? m->rules.at[i].now : m->rules.at[i].old, "slot", (double)i));
    argand_json_write_end(m->w);
}

static bool formula(At a) { return type(a) == ARGAND_JSON_OBJECT && there(field(a, "expression")); }

/* What a style rule puts on for as long as it holds is not what the part is. */
static bool styled(const Merge *m, At name)
{
    for (size_t i = 0; i < m->rules.count; i++)
        if (there(like(field(field(there(m->rules.at[i].now) ? m->rules.at[i].now : m->rules.at[i].old, "command"), "style"), name))) return true;
    return false;
}

static void live(Merge *m)
{
    const Three all = three(m->root, "live"), parts = three(all, "elements"), saved = three(all, "saved"), focus = three(all, "focus");
    Index by[] = {members_of(parts.old), members_of(parts.plain), members_of(parts.now), members_of(saved.old), members_of(saved.plain), members_of(saved.now)};
    for (int i = 0; i < 6; i++) keep(m, by[i].failed ? ARGAND_RESULT_ALLOCATION_FAILED : ARGAND_RESULT_OK);
    argand_json_write_begin(m->w, '{');
    argand_json_write_key(m->w, "elements");
    argand_json_write_begin(m->w, '{');
    for (size_t i = 0; i < m->elements.count && !m->result; i++) {
        const Three t = m->elements.at[i], args = three(t, "args");
        const At id = id_of(t);
        const Three fields = {found(&by[0], id), found(&by[1], id), found(&by[2], id)};
        const At base = there(t.now) ? fields.now : fields.old;
        bool open = false;
        for (uint32_t key = there(base) ? argand_json_first(base.json, base.token) : NONE; key != NONE; key = argand_json_after(base.json, base.token, key)) {
            const At name = {base.json, key};
            const Three value = {like(fields.old, name), like(fields.plain, name), {base.json, key + 1}}, said = {like(args.old, name), like(args.plain, name), like(args.now, name)};
            const bool parted = one_part(t), take = parted && equal(said.plain, said.now) && there(value.old) && theirs(value) && !styled(m, name);
            const At merged = there(t.now) ? (parted && theirs(said) ? said.old : said.now) : said.old;
            /* A formula says what the field is, over the values as they are now; only where all it reads is as before, a
             * choice made by hand stands over it. A field that came with the element is said there. */
            if ((formula(merged) && (!take || m->other_values)) || (!take && parted && theirs(said))) continue;
            m->any |= take;
            if (!open) { keep(m, key_of(m->w, id)); argand_json_write_begin(m->w, '{'); open = true; }
            keep(m, key_of(m->w, name));
            raw(m->w, take ? value.old : (At){base.json, key + 1});
        }
        if (open) argand_json_write_end(m->w);
    }
    argand_json_write_end(m->w);
    argand_json_write_key(m->w, "saved");
    argand_json_write_begin(m->w, '{');
    for (size_t i = 0; i < m->elements.count && !m->result; i++) {
        const Three t = m->elements.at[i];
        const At id = id_of(t);
        const Three state = {found(&by[3], id), found(&by[4], id), found(&by[5], id)};
        const bool take = !there(t.now) || (one_part(t) && there(state.old) && theirs(state));
        const At chosen = take ? state.old : state.now;
        m->any |= take;
        if (!there(chosen)) continue;
        keep(m, key_of(m->w, id));
        raw(m->w, chosen);
    }
    argand_json_write_end(m->w);
    for (int i = 0; i < 6; i++) free(by[i].slots);
    argand_json_write_key(m->w, "focus");
    const bool take = theirs(focus);
    const At on = take ? focus.old : focus.now;
    m->any |= take;
    if (type(on) == ARGAND_JSON_STRING && stands(m, on)) raw(m->w, on);
    else argand_json_write_null(m->w);
    argand_json_write_end(m->w);
}

static void merge(Merge *m)
{
    const Three intent = three(m->root, "nextIntent"), sequence = three(m->root, "nextSequence"), next = three(m->root, "nextOrder"), look = three(m->root, "look");
    ArgandJsonWriter *w = m->w;
    static const char *const same[] = {"format", "version", "timeUs", "step"};
    double order = larger(next.old, next.now);
    choose_elements(m);
    argand_json_writer_reset(w);
    argand_json_write_begin(w, '{');
    for (size_t i = 0; i < sizeof same / sizeof *same; i++) { argand_json_write_key(w, same[i]); raw(w, field(m->root.now, same[i])); }
    argand_json_write_key(w, "nextIntent");
    argand_json_write_number(w, larger(intent.old, intent.now));
    argand_json_write_key(w, "nextSequence");
    argand_json_write_number(w, larger(sequence.old, sequence.now));
    const At chosen = theirs(look) ? look.old : look.now;
    m->any |= theirs(look);
    if (there(chosen)) { argand_json_write_key(w, "look"); raw(w, chosen); }
    argand_json_write_key(w, "values");
    values(m);
    argand_json_write_key(w, "triggers");
    triggers(m, larger(intent.old, intent.now));
    argand_json_write_key(w, "pending");
    pending(m);
    hidden(m);
    /* What was pressed is remembered as it was: a rule may still wait for its moment. */
    argand_json_write_key(w, "intents");
    raw(w, field(number(intent.old) >= number(intent.now) ? m->root.old : m->root.now, "intents"));
    argand_json_write_key(w, "resources");
    order = resources(m, order);
    argand_json_write_key(w, "elements");
    order = elements(m, order);
    argand_json_write_key(w, "nextOrder");
    argand_json_write_number(w, order);
    argand_json_write_key(w, "styleRules");
    style_rules(m);
    argand_json_write_key(w, "live");
    live(m);
    argand_json_write_end(w);
    keep(m, argand_json_writer_status(w));
}

static ArgandResult read_snapshot(ArgandByteView text, ArgandJson **out)
{
    const ArgandJsonLimits limits = {.bytes = 0, .tokens = 1u << 22, .depth = 64};
    const ArgandResult r = argand_json_parse(NULL, text, &limits, out, NULL);
    if (r) return r;
    static const char *const lists[] = {"values", "triggers", "pending", "intents", "resources", "elements", "styleRules"};
    const At root = {*out, 0};
    bool good = argand_json_string_equal(*out, argand_json_field(*out, 0, "format"), "argand-scene-snapshot") && type(field(root, "live")) == ARGAND_JSON_OBJECT;
    for (size_t i = 0; good && i < sizeof lists / sizeof *lists; i++) good = type(field(root, lists[i])) == ARGAND_JSON_ARRAY;
    static const char *const singles[] = {"version", "timeUs", "step"};
    for (size_t i = 0; good && i < sizeof singles / sizeof *singles; i++) good = there(field(root, singles[i]));
    if (good) return ARGAND_RESULT_OK;
    argand_json_destroy(*out);
    *out = NULL;
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

ArgandResult scene_merge(ArgandByteView old, ArgandByteView plain, ArgandByteView now, ArgandJsonWriter *out, bool *any)
{
    ArgandJson *a = NULL, *b = NULL, *c = NULL;
    ArgandResult r = read_snapshot(old, &a);
    *any = false;
    if (!r) r = read_snapshot(plain, &b);
    if (!r) r = read_snapshot(now, &c);
    if (!r) {
        Merge m = {.root = {{a, 0}, {b, 0}, {c, 0}}, .w = out};
        merge(&m);
        r = m.result;
        *any = m.any;
        free(m.elements.at);
        free(m.ids.slots);
        free(m.rules.at);
        if (!r && !m.any) {
            argand_json_writer_reset(out);
            r = argand_json_write_raw(out, now);
        }
    }
    argand_json_destroy(a);
    argand_json_destroy(b);
    argand_json_destroy(c);
    return r;
}

SceneCarried scene_carry(ArgandScene *old, ArgandScene *plain, ArgandScene *now, ArgandCellSize size, bool anew, char *why, size_t capacity)
{
    ArgandScene *const scenes[] = {old, plain, now};
    ArgandJsonWriter *w[4] = {0};
    SceneCarried out = SCENE_CARRIED_REFUSED;
    bool good = true, any = false;
    snprintf(why, capacity, "what was done by hand is lost: no memory for it");
    for (int i = 0; i < 4; i++) good = good && !argand_json_writer_create(NULL, 0, &w[i]);
    for (int i = 0; i < 3 && good; i++) {
        const ArgandFrame *frame;
        good = !argand_scene_render(scenes[i], size, &frame) && !argand_scene_snapshot(scenes[i], w[i]);
    }
    if (good) {
        const ArgandByteView a = argand_json_writer_view(w[0]), b = argand_json_writer_view(w[1]), c = argand_json_writer_view(w[2]);
        if (!anew && b.count == c.count && !memcmp(b.data, c.data, b.count)) out = SCENE_CARRIED_SAME;
        else if (scene_merge(a, b, c, w[3], &any)) snprintf(why, capacity, "what was done by hand is lost: it cannot be told apart");
        else if (!any) out = SCENE_CARRIED_NOTHING;
        else {
            const ArgandFrame *frame;
            const ArgandResult r = argand_scene_restore(now, argand_json_writer_view(w[3])), drawn = r ? r : argand_scene_render(now, size, &frame);
            if (!drawn) out = SCENE_CARRIED_MERGED;
            else snprintf(why, capacity, "what was done by hand does not fit the changed file: %s", argand_scene_error(now)[0] ? argand_scene_error(now) : "it cannot be drawn");
            if (!r && drawn && (argand_scene_restore(now, c) || argand_scene_render(now, size, &frame))) snprintf(why, capacity, "the changed file cannot be drawn: %s", argand_scene_error(now));
        }
    }
    if (out != SCENE_CARRIED_REFUSED) why[0] = 0;
    for (int i = 0; i < 4; i++) argand_json_writer_destroy(w[i]);
    return out;
}
