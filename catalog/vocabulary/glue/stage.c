/* Status areas, messages and indicators: the catalog area, status, ack-status,
 * dismiss, purge-status and indicator ops, drawn by the stock status area
 * and wait components with the prompt-catalog example's looks.
 *
 * The catalog message table is the element "old.status-state", folded over
 * every command, so ids, coalescing, queue state and the acknowledgement
 * rules mean what they meant. Each area is drawn at its resolved place and
 * clip in the shell's status layer, in slot
 * order; indicators after every area. The fallback area (id 0, the bottom
 * row) is drawn once a message names it. */
#include "screen.h"

#include <argand/layout.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_AREAS = 16, MAX_MESSAGES = 48, MAX_INDICATORS = 24, MAX_TEXT_POINTS = 2048 };

typedef struct Message {
    int used, id, area, mode, priority, x, y, important, acknowledged, state, coalesce, actions;
    double ready_us, start_us, duration_us, sequence, occurrences, list;
    char key[64];
} Message;

typedef struct StatusState {
    double next_id, next_sequence, next_list;
    double available[MAX_AREAS + 1];   /* Queue availability by area slot; [MAX_AREAS] is the fallback area. */
    Message messages[MAX_MESSAGES];
} StatusState;

/* The texts and actions of messages are kept in their own records. */

static double num(const ArgandJson *j, uint32_t at, const char *name, double fallback)
{
    const uint32_t f = at == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_field(j, at, name);
    return f != ARGAND_JSON_NONE && argand_json_token(j, f)->type == ARGAND_JSON_NUMBER ? argand_json_token(j, f)->number : fallback;
}

static void status_read(ArgandSceneContext *c, StatusState *s)
{
    memset(s, 0, sizeof *s);
    s->next_id = 1;
    const ArgandJson *r = catalog_record(c, "old.status-state");
    const uint32_t at = r ? argand_json_field(r, 0, "state") : ARGAND_JSON_NONE;
    if (at == ARGAND_JSON_NONE) return;
    s->next_id = num(r, at, "nextId", 1);
    s->next_sequence = num(r, at, "nextSequence", 0);
    s->next_list = num(r, at, "nextList", 0);
    const uint32_t av = argand_json_field(r, at, "available");
    uint32_t item = av == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(r, av);
    for (int k = 0; k <= MAX_AREAS && item != ARGAND_JSON_NONE; k++, item = argand_json_after(r, av, item)) s->available[k] = argand_json_token(r, item)->number;
    const uint32_t list = argand_json_field(r, at, "messages");
    item = list == ARGAND_JSON_NONE ? ARGAND_JSON_NONE : argand_json_first(r, list);
    for (int k = 0; k < MAX_MESSAGES && item != ARGAND_JSON_NONE; k++, item = argand_json_after(r, list, item)) {
        Message *m = &s->messages[k];
        m->used = (int)num(r, item, "used", 0);
        if (!m->used) continue;
        m->id = (int)num(r, item, "id", 0); m->area = (int)num(r, item, "area", 0); m->mode = (int)num(r, item, "mode", 0);
        m->priority = (int)num(r, item, "priority", 0); m->x = (int)num(r, item, "x", 0); m->y = (int)num(r, item, "y", 0);
        m->important = (int)num(r, item, "important", 0); m->acknowledged = (int)num(r, item, "acknowledged", 0);
        m->state = (int)num(r, item, "state", 0); m->coalesce = (int)num(r, item, "coalesce", 0); m->actions = (int)num(r, item, "actions", 0);
        m->ready_us = num(r, item, "readyUs", 0); m->start_us = num(r, item, "startUs", 0); m->duration_us = num(r, item, "durationUs", 0);
        m->sequence = num(r, item, "sequence", 0); m->occurrences = num(r, item, "occurrences", 1); m->list = num(r, item, "list", 0);
        const uint32_t key = argand_json_field(r, item, "key");
        if (key != ARGAND_JSON_NONE) argand_json_string(r, key, m->key, sizeof m->key, NULL);
    }
}

static void status_put(CatalogText *t, const StatusState *s)
{
    catalog_put(t, "{\"op\":\"catalog.status-state\",\"id\":\"old.status-state\",\"parent\":\"shell.records\",\"state\":{\"nextId\":%.0f,"
                   "\"nextSequence\":%.0f,\"nextList\":%.0f,\"available\":[", s->next_id, s->next_sequence, s->next_list);
    for (int k = 0; k <= MAX_AREAS; k++) catalog_put(t, "%s%.0f", k ? "," : "", s->available[k]);
    catalog_put(t, "],\"messages\":[");
    for (int k = 0; k < MAX_MESSAGES; k++) {
        const Message *m = &s->messages[k];
        if (k) catalog_put(t, ",");
        if (!m->used) { catalog_put(t, "{\"used\":0}"); continue; }
        catalog_put(t, "{\"used\":1,\"id\":%d,\"area\":%d,\"mode\":%d,\"priority\":%d,\"x\":%d,\"y\":%d,\"important\":%d,\"acknowledged\":%d,"
                       "\"state\":%d,\"coalesce\":%d,\"actions\":%d,\"readyUs\":%.0f,\"startUs\":%.0f,\"durationUs\":%.0f,\"sequence\":%.0f,"
                       "\"occurrences\":%.0f,\"list\":%.0f,\"key\":",
                    m->id, m->area, m->mode, m->priority, m->x, m->y, m->important, m->acknowledged, m->state, m->coalesce, m->actions,
                    m->ready_us, m->start_us, m->duration_us, m->sequence, m->occurrences, m->list);
        catalog_put_string(t, m->key, strlen(m->key));
        catalog_put(t, "}");
    }
    catalog_put(t, "]}}");
}

/* ---- areas ---- */

typedef struct Area {
    int used, id, parent, x, y, width, height, padding, margin, border, hide_empty, material, layout, slot;
    double alpha, speed_x, speed_y, fade_us, gap_us;
    char record[64];
} Area;

static void area_of(const ArgandJson *r, Area *a)
{
    char border[16], layout[16];
    catalog_text(r, "border", border, sizeof border, "rounded");
    catalog_text(r, "layout", layout, sizeof layout, "ordered");
    *a = (Area){.used = 1, .parent = (int)catalog_number(r, "old.parent", 0), .x = (int)catalog_number(r, "x", 0), .y = (int)catalog_number(r, "y", 0),
                .width = (int)catalog_number(r, "width", 80), .height = (int)catalog_number(r, "height", 4),
                .padding = (int)catalog_number(r, "padding", 1), .margin = (int)catalog_number(r, "margin", 0),
                .border = !strcmp(border, "none") ? 0 : !strcmp(border, "rounded") ? 1 : !strcmp(border, "square") ? 2 : !strcmp(border, "double") ? 3 : 4,
                .hide_empty = catalog_bool(r, "hideEmpty", false), .material = (int)catalog_number(r, "old.material", 2),
                .layout = !strcmp(layout, "queue") ? 1 : !strcmp(layout, "direct") ? 2 : 0, .alpha = catalog_number(r, "alpha", .4),
                .speed_x = catalog_number(r, "speedX", 8), .speed_y = catalog_number(r, "speedY", 1),
                .fade_us = catalog_number(r, "fadeMs", 500) * 1000, .gap_us = catalog_number(r, "gapMs", 300) * 1000};
}

/* The areas in slot order (creation order; areas are never removed). */
static int areas(ArgandSceneContext *c, Area out[MAX_AREAS])
{
    int n = 0;
    for (size_t i = 0; n < MAX_AREAS && i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *id = argand_scene_context_element_at(c, i, &op);
        if (strcmp(op, "catalog.area")) continue;
        area_of(catalog_record(c, id), &out[n]);
        out[n].id = atoi(id + strlen("old.area-"));
        out[n].slot = n;
        snprintf(out[n].record, sizeof out[n].record, "%s", id);
        n++;
    }
    return n;
}

static const Area *area_find(const Area *list, int n, int id)
{
    for (int k = 0; k < n; k++)
        if (list[k].id == id) return &list[k];
    return NULL;
}

/* An area's x, y, w, h and the clip of every ancestor; false without one. */
static int resolve(const Area *list, int n, int id, CatalogSize size, int64_t g[8])
{
    const Area *chain[MAX_AREAS];
    int count = 0;
    for (int at = id; at;) {
        const Area *a = area_find(list, n, at);
        if (!a || count >= MAX_AREAS) return 0;
        chain[count++] = a;
        at = a->parent;
    }
    if (!count) return 0;
    int64_t x = 0, y = 0, left = 0, top = 0, right = size.columns, bottom = size.rows;
    for (int i = count - 1; i >= 0; i--) {
        const Area *a = chain[i];
        x += a->x;
        y += a->y < 0 ? (int64_t)size.rows + a->y : a->y;
        if (x > left) left = x;
        if (y > top) top = y;
        if (x + a->width < right) right = x + a->width;
        if (y + a->height < bottom) bottom = y + a->height;
    }
    const int64_t cx = left < 0 ? 0 : left > size.columns ? size.columns : left, cy = top < 0 ? 0 : top > size.rows ? size.rows : top;
    const int64_t ex = right < 0 ? 0 : right > size.columns ? size.columns : right, ey = bottom < 0 ? 0 : bottom > size.rows ? size.rows : bottom;
    int64_t row[8] = {x, y, chain[0]->width, chain[0]->height, cx, cy, ex - cx > 0 ? ex - cx : 0, ey - cy > 0 ? ey - cy : 0};
    memcpy(g, row, sizeof row);
    return 1;
}

static void put_area_options(CatalogText *t, const Area *a, uint32_t ink, double ma)
{
    static const char *const borders[] = {"rounded", "rounded", "square", "double", "heavy"};
    catalog_put(t, "\"fill\":{\"color\":\"#122028\",\"alpha\":%.17g},\"fillMix\":{\"ink\":\"tinted\"},\"framed\":%s,\"border\":{\"style\":\"%s\"},"
                   "\"borderInk\":{\"color\":\"#%06x\",\"alpha\":%.17g},\"padding\":%d,\"margin\":%d,\"layout\":\"%s\",\"speedX\":%.17g,\"speedY\":%.17g,"
                   "\"fadeUs\":%.0f,\"gapUs\":%.0f,\"hideEmpty\":%s,\"text\":{\"color\":\"#%06x\",\"alpha\":%.17g},\"actionBorder\":{\"style\":\"rounded\"},"
                   "\"action\":{\"fill\":{\"color\":\"#27433d\",\"alpha\":0.78},\"border\":{\"color\":\"#%06x\",\"alpha\":0.9},\"label\":{\"color\":\"#%06x\",\"alpha\":1}},"
                   "\"actionUsed\":{\"fill\":{\"color\":\"#17262b\",\"alpha\":0.78},\"border\":{\"color\":\"#%06x\",\"alpha\":0.4},\"label\":{\"color\":\"#%06x\",\"alpha\":0.45}}",
                a->alpha, a->border ? "true" : "false", borders[a->border], ink, .7 * ma, a->padding, a->margin,
                a->layout == 1 ? "queue" : a->layout == 2 ? "direct" : "ordered", a->speed_x, a->speed_y, a->fade_us, a->gap_us,
                a->hide_empty ? "true" : "false", ink, ma, ink, ink, ink, ink);
}

static void put_messages(ArgandSceneContext *c, CatalogText *t, const StatusState *s, int area)
{
    catalog_put(t, ",\"messages\":[");
    int first = 1;
    for (int k = 0; k < MAX_MESSAGES; k++) {
        const Message *m = &s->messages[k];
        if (!m->used || m->area != area || m->state == 3) continue;
        char rid[64];
        snprintf(rid, sizeof rid, "old.status-text-%.0f", m->list);
        const ArgandJson *text = catalog_record(c, rid);
        const uint32_t tx = text ? argand_json_field(text, 0, "text") : ARGAND_JSON_NONE, ac = text ? argand_json_field(text, 0, "actions") : ARGAND_JSON_NONE;
        static const char *const modes[] = {"static", "horizontal", "vertical", "fade", "pop", "horizontal-fade", "vertical-fade"};
        catalog_put(t, "%s{\"id\":%.0f,\"text\":", first ? "" : ",", m->list + 1);
        if (tx != ARGAND_JSON_NONE) { const ArgandByteView v = argand_json_span(text, tx); catalog_put(t, "%.*s", (int)v.count, v.data); }
        else catalog_put(t, "\"\"");
        catalog_put(t, ",\"mode\":\"%s\",\"priority\":%d,\"readyUs\":%.0f,\"durationUs\":%.0f,\"position\":{\"x\":%d,\"y\":%d},\"important\":%s",
                    modes[m->mode], m->priority, m->ready_us, m->duration_us, m->x, m->y, m->important ? "true" : "false");
        if (ac != ARGAND_JSON_NONE) { const ArgandByteView v = argand_json_span(text, ac); catalog_put(t, ",\"actions\":%.*s", (int)v.count, v.data); }
        catalog_put(t, "}");
        first = 0;
    }
    catalog_put(t, "]");
}

/* Every area, the fallback area and every indicator, from the records. */
static ArgandResult status_emit(ArgandSceneContext *c)
{
    static Area list[MAX_AREAS];
    const int n = areas(c, list);
    static StatusState s;
    status_read(c, &s);
    const CatalogSize size = catalog_size(c);
    CatalogText t = {0};
    ArgandResult r = ARGAND_RESULT_OK;
    catalog_put(&t, "[");
    int any = 0;
    for (int k = -1; !r && k < n; k++) {
        Area fallback = {.used = 1, .id = 0, .x = 1, .y = (int)size.rows - 1, .width = (int)size.columns - 2, .height = 1, .material = 2,
                         .speed_x = 8, .speed_y = 1, .fade_us = 500000};
        const Area *a = k < 0 ? &fallback : &list[k];
        int64_t g[8] = {a->x, a->y, a->width, a->height, 0, 0, size.columns, size.rows};
        char base[64];
        snprintf(base, sizeof base, k < 0 ? "old.status-fallback" : "%s", k < 0 ? "" : a->record);
        int shown = 1;
        if (k < 0) {
            shown = 0;
            for (int m = 0; m < MAX_MESSAGES; m++) shown |= s.messages[m].used && !s.messages[m].area;
        } else shown = resolve(list, n, a->id, size, g) && g[6] && g[7];
        if (!shown) {
            char at[80];
            snprintf(at, sizeof at, "%s.at", base);
            if (catalog_record(c, at)) catalog_put(&t, "%s{\"op\":\"remove\",\"id\":\"%s\"}", any++ ? "," : "", at);
            continue;
        }
        uint32_t ink;
        double ma;
        if ((r = screen_material_static(c, a->material, "material", &ink, &ma))) break;
        catalog_put(&t, "%s{\"op\":\"box\",\"id\":\"%s.at\",\"parent\":\"shell.status-areas\",\"kind\":\"stack\",\"offset\":[%lld,%lld],"
                        "\"item\":{\"columns\":{\"min\":%lld,\"max\":%lld,\"bounded\":true},\"rows\":{\"min\":%lld,\"max\":%lld,\"bounded\":true}}},",
                    any++ ? "," : "", base, (long long)g[4], (long long)g[5], (long long)g[6], (long long)g[6], (long long)g[7], (long long)g[7]);
        catalog_put(&t, "{\"op\":\"box\",\"id\":\"%s.clip\",\"parent\":\"%s.at\",\"kind\":\"stack\",\"offset\":[%lld,%lld],"
                        "\"item\":{\"columns\":{\"min\":%d,\"max\":%d,\"bounded\":true},\"rows\":{\"min\":%d,\"max\":%d,\"bounded\":true}}},",
                    base, base, (long long)(g[0] - g[4]), (long long)(g[1] - g[5]), a->width, a->width, a->height, a->height);
        catalog_put(&t, "{\"op\":\"status-area\",\"id\":\"%s.view\",\"parent\":\"%s.clip\",", base, base);
        put_area_options(&t, a, ink, ma);
        put_messages(c, &t, &s, a->id);
        catalog_put(&t, "}");
    }
    /* Indicators, in slot order, after every area. */
    for (size_t i = 0, slot = 0; !r && i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL, *id = argand_scene_context_element_at(c, i, &op);
        if (strcmp(op, "catalog.indicator")) continue;
        const ArgandJson *q = catalog_record(c, id);
        int x = (int)catalog_number(q, "x", 0), y = (int)catalog_number(q, "y", 0);
        const int area = (int)catalog_number(q, "area", 0), material = (int)catalog_number(q, "old.material", 2);
        int shown = 1;
        if (area) {
            int64_t g[8];
            if (!resolve(list, n, area, size, g)) shown = 0;
            else {
                const int64_t ax = (int64_t)x + g[0], ay = (int64_t)y + g[1];
                shown = ax >= g[4] && ax < g[4] + g[6] && ay >= g[5] && ay < g[5] + g[7];
                x = (int)ax;
                y = (int)ay;
            }
        }
        slot++;
        if (!shown) {
            char at[80];
            snprintf(at, sizeof at, "%s.at", id);
            if (catalog_record(c, at)) catalog_put(&t, "%s{\"op\":\"remove\",\"id\":\"%s\"}", any++ ? "," : "", at);
            continue;
        }
        if (catalog_bool(q, "cursor", false)) {
            r = argand_scene_context_fail(c, "cursor", "the cursor indicator is not drawn by the catalog vocabulary so far");
            break;
        }
        uint32_t ink;
        double a;
        if ((r = screen_material_static(c, material, "material", &ink, &a))) break;
        char sequence[1024];
        catalog_text(q, "sequence", sequence, sizeof sequence, "/|\\-");
        catalog_put(&t, "%s{\"op\":\"box\",\"id\":\"%s.at\",\"parent\":\"shell.status-indicators\",\"kind\":\"stack\",\"offset\":[%d,%d],"
                        "\"item\":{\"columns\":{\"min\":1,\"max\":1,\"bounded\":true},\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}}},",
                    any++ ? "," : "", id, x, y);
        catalog_put(&t, "{\"op\":\"wait\",\"id\":\"%s.view\",\"parent\":\"%s.at\",\"phaseUs\":%.0f,\"sequence\":", id, id,
                    catalog_number(q, "stepMs", 120) * 1000);
        catalog_put_string(&t, sequence, strlen(sequence));
        catalog_put(&t, ",\"ink\":\"#%06x\",\"inkAlpha\":%.17g}", ink, a);
    }
    catalog_put(&t, "]");
    if (!r && any) r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r;
}

/* One status tick over the mirrored table. */
static void tick(StatusState *s, const Area *list, int n, double now)
{
    for (int k = -1; k < n; k++) {
        const int id = k < 0 ? 0 : list[k].id, layout = k < 0 ? 0 : list[k].layout;
        double *available = &s->available[k < 0 ? MAX_AREAS : list[k].slot];
        const double gap = k < 0 ? 0 : list[k].gap_us;
        if (layout != 1) {
            for (int i = 0; i < MAX_MESSAGES; i++) {
                Message *m = &s->messages[i];
                if (!m->used || m->area != id || m->state >= 2) continue;
                if (!m->state && m->ready_us <= now) { m->state = 1; m->start_us = m->ready_us; }
                if (m->state == 1 && m->duration_us && now - m->start_us >= m->duration_us) m->state = 2;
            }
            continue;
        }
        for (int pass = 0; pass < MAX_MESSAGES + 1; pass++) {
            int active = -1;
            for (int i = 0; i < MAX_MESSAGES; i++)
                if (s->messages[i].used && s->messages[i].area == id && s->messages[i].state == 1) { active = i; break; }
            if (active >= 0) {
                Message *m = &s->messages[active];
                if (!m->duration_us || now < m->start_us + m->duration_us) break;
                *available = m->start_us + m->duration_us + gap;
                m->state = 2;
            }
            double earliest = INFINITY;
            for (int i = 0; i < MAX_MESSAGES; i++) {
                const Message *m = &s->messages[i];
                if (m->used && m->area == id && m->state == 0 && m->ready_us < earliest) earliest = m->ready_us;
            }
            if (earliest == INFINITY) break;
            const double start = earliest > *available ? earliest : *available;
            if (start > now) break;
            int chosen = -1;
            for (int i = 0; i < MAX_MESSAGES; i++) {
                const Message *m = &s->messages[i];
                if (!m->used || m->area != id || m->state || m->ready_us > start) continue;
                if (chosen < 0 || m->priority > s->messages[chosen].priority ||
                    (m->priority == s->messages[chosen].priority && m->sequence < s->messages[chosen].sequence)) chosen = i;
            }
            if (chosen < 0) break;
            s->messages[chosen].state = 1;
            s->messages[chosen].start_us = start;
        }
    }
}

static ArgandResult commit(ArgandSceneContext *c, StatusState *s)
{
    static Area list[MAX_AREAS];
    tick(s, list, areas(c, list), (double)argand_scene_context_time(c));
    CatalogText t = {0};
    status_put(&t, s);
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    return r ? r : status_emit(c);
}

/* ---- status ---- */

static int key_of(const ArgandSceneArgs *a, char out[64])
{
    const ArgandSceneArg k = argand_scene_get(a, "key");
    out[0] = 0;
    if (!argand_scene_present(k)) return 1;
    const ArgandByteView v = argand_scene_text(k);
    if (v.count >= 64) return 0;
    memcpy(out, v.data, v.count);
    out[v.count] = 0;
    return 1;
}

static int event_path(const char *path)
{
    if (!path || path[0] != '/' || !path[1]) return 0;
    int start = 1;
    for (int i = 1;; i++) {
        const char ch = path[i];
        if (!ch || ch == '/') {
            if (i == start || (i - start == 1 && path[start] == '.') || (i - start == 2 && path[start] == '.' && path[start + 1] == '.')) return 0;
            if (!ch) return 1;
            start = i + 1;
        } else if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.')) return 0;
    }
}

static int points(ArgandByteView v)
{
    int n = 0;
    for (size_t i = 0; i < v.count; i++) n += ((unsigned char)v.data[i] & 0xc0) != 0x80;
    return n;
}

/* The message the command makes, or a coalesced count. */
static ArgandResult status_plan(ArgandSceneContext *c, const ArgandSceneArgs *a, StatusState *s, int *posted)
{
    static const char *const fail = "Notification bounds";
    *posted = 0;
    ArgandResult r;
    if ((r = screen_integer_in(c, a, "id", 1, 65535)) || (r = screen_integer_in(c, a, "area", 0, 65535)) ||
        (r = screen_integer_in(c, a, "priority", 0, 100)) || (r = screen_integer_in(c, a, "x", 0, 2147483647.0)) ||
        (r = screen_integer_in(c, a, "y", 0, 2147483647.0)))
        return argand_scene_context_fail(c, NULL, fail);
    const ArgandSceneArg text = argand_scene_get(a, "text");
    if (!argand_scene_present(text) || points(argand_scene_text(text)) > MAX_TEXT_POINTS)
        return argand_scene_context_fail(c, "text", "Notification text required, within capacity");
    Message m = {.used = 1, .id = (int)argand_scene_number(argand_scene_get(a, "id")), .area = (int)argand_scene_number(argand_scene_get(a, "area")),
                 .priority = (int)argand_scene_number(argand_scene_get(a, "priority")), .x = (int)argand_scene_number(argand_scene_get(a, "x")),
                 .y = (int)argand_scene_number(argand_scene_get(a, "y")), .important = argand_scene_bool(argand_scene_get(a, "important")),
                 .duration_us = 6000000, .occurrences = 1};
    m.ready_us = m.start_us = (double)argand_scene_context_time(c);
    static Area list[MAX_AREAS];
    const int n = areas(c, list);
    if (m.area && !area_find(list, n, m.area)) return argand_scene_context_fail(c, "area", "Status area not found");
    const ArgandSceneArg start = argand_scene_get(a, "startTimeUs");
    if (argand_scene_present(start)) {
        const double v = argand_scene_number(start);
        if (!(v >= 0 && v <= CATALOG_LAST_US) || v != floor(v)) return argand_scene_context_fail(c, "startTimeUs", "Notification start time");
        m.ready_us = m.start_us = v;
    }
    const ArgandSceneArg duration = argand_scene_get(a, "durationMs");
    if (argand_scene_present(duration)) {
        const double v = argand_scene_number(duration);
        if (!(v >= 0 && v <= 86400000) || v != floor(v)) return argand_scene_context_fail(c, "durationMs", "Notification duration or policy");
        m.duration_us = v * 1000;
    }
    if ((r = screen_choice_in(c, a, "mode", "static horizontal vertical fade pop horizontal-fade vertical-fade", &m.mode)) ||
        (r = screen_choice_in(c, a, "coalesce", "none count replace-queued", &m.coalesce)))
        return argand_scene_context_fail(c, NULL, "Notification duration or policy");
    if (!key_of(a, m.key)) return argand_scene_context_fail(c, "key", "Notification key capacity");
    if (m.coalesce && (!m.key[0] || m.important)) return argand_scene_context_fail(c, "coalesce", "Coalescing requires a key and is forbidden for important messages");
    uint32_t acts;
    const ArgandJson *aj = argand_scene_json(argand_scene_get(a, "actions"), &acts);
    if (aj) {
        if (argand_json_token(aj, acts)->type != ARGAND_JSON_ARRAY || argand_json_token(aj, acts)->count > 4)
            return argand_scene_context_fail(c, "actions", "Notification action configuration");
        double ids[4];
        int k = 0;
        for (uint32_t x = argand_json_first(aj, acts); x != ARGAND_JSON_NONE; x = argand_json_after(aj, acts, x), k++) {
            int ok = argand_json_token(aj, x)->type == ARGAND_JSON_OBJECT;
            for (uint32_t key = ok ? argand_json_first(aj, x) : ARGAND_JSON_NONE; ok && key != ARGAND_JSON_NONE; key = argand_json_after(aj, x, key)) {
                char name[16];
                argand_json_string(aj, key, name, sizeof name, NULL);
                ok = !strcmp(name, "id") || !strcmp(name, "label") || !strcmp(name, "event") || !strcmp(name, "value") || !strcmp(name, "dismiss");
            }
            const uint32_t label = ok ? argand_json_field(aj, x, "label") : ARGAND_JSON_NONE, event = ok ? argand_json_field(aj, x, "event") : ARGAND_JSON_NONE;
            const uint32_t dismiss = ok ? argand_json_field(aj, x, "dismiss") : ARGAND_JSON_NONE, value = ok ? argand_json_field(aj, x, "value") : ARGAND_JSON_NONE;
            const double iv = ok ? num(aj, x, "id", 0) : 0, vv = num(aj, x, "value", 0);
            char text[600] = "", path[128] = "";
            ok = ok && iv >= 1 && iv <= 65535 && iv == floor(iv) && label != ARGAND_JSON_NONE && !argand_json_string(aj, label, text, sizeof text, NULL) &&
                 points((ArgandByteView){text, strlen(text)}) > 0 && points((ArgandByteView){text, strlen(text)}) <= 64 && event != ARGAND_JSON_NONE &&
                 !argand_json_string(aj, event, path, sizeof path, NULL) && event_path(path) &&
                 (value == ARGAND_JSON_NONE || (argand_json_token(aj, value)->type == ARGAND_JSON_NUMBER && vv >= -1000000 && vv <= 1000000)) &&
                 (dismiss == ARGAND_JSON_NONE || argand_json_token(aj, dismiss)->type == ARGAND_JSON_TRUE || argand_json_token(aj, dismiss)->type == ARGAND_JSON_FALSE);
            for (int q = 0; ok && q < k; q++) ok = ids[q] != iv;
            if (!ok) return argand_scene_context_fail(c, "actions", "Notification action configuration");
            ids[k] = iv;
        }
        m.actions = k;
    }
    const ArgandSceneArg per = argand_scene_get(a, "dwellPerCharacterMs"), lo = argand_scene_get(a, "minDurationMs"), hi = argand_scene_get(a, "maxDurationMs");
    if (argand_scene_present(per)) {
        if (argand_scene_present(duration)) return argand_scene_context_fail(c, "dwellPerCharacterMs", "Choose fixed or derived duration, not both");
        const double p = argand_scene_number(per), low = argand_scene_present(lo) ? argand_scene_number(lo) : 1000, high = argand_scene_present(hi) ? argand_scene_number(hi) : 60000;
        if (!(p >= 0 && p <= 60000) || !(low >= 0 && low <= 86400000) || !(high >= 0 && high <= 86400000) || low > high || p != floor(p) ||
            low != floor(low) || high != floor(high))
            return argand_scene_context_fail(c, "dwellPerCharacterMs", "Derived dwell bounds");
        double d = p * points(argand_scene_text(text));
        d = d < low ? low : d > high ? high : d;
        m.duration_us = floor(d) * 1000;
    } else if (argand_scene_present(lo) || argand_scene_present(hi))
        return argand_scene_context_fail(c, "minDurationMs", "Derived dwell bounds need dwellPerCharacterMs");
    if (m.coalesce == 2) return argand_scene_context_fail(c, "coalesce", "replace-queued coalescing is not drawn by the catalog vocabulary so far");
    if (m.coalesce) {
        int chosen = -1;
        for (int i = 0; i < MAX_MESSAGES; i++) {
            const Message *old = &s->messages[i];
            if (!old->used || old->area != m.area || old->state >= 2 || strcmp(old->key, m.key)) continue;
            if (chosen < 0 || old->sequence < s->messages[chosen].sequence) chosen = i;
        }
        if (chosen >= 0) {
            Message *old = &s->messages[chosen];
            if (old->important || old->coalesce != m.coalesce) return argand_scene_context_fail(c, "key", "Existing key has incompatible notification policy");
            char rid[64];
            snprintf(rid, sizeof rid, "old.status-text-%.0f", old->list);
            const ArgandJson *record = catalog_record(c, rid);
            char before[4096];
            catalog_text(record, "text", before, sizeof before, "");
            const ArgandByteView now = argand_scene_text(text);
            const int same = strlen(before) == now.count && !memcmp(before, now.data, now.count) && old->mode == m.mode &&
                             old->priority == m.priority && old->important == m.important && old->duration_us == m.duration_us &&
                             old->x == m.x && old->y == m.y && old->actions == m.actions && !m.actions;
            if (!same || old->occurrences >= 4294967295.0)
                return argand_scene_context_fail(c, "text", "Count coalescing requires identical content and available counter");
            old->occurrences++;
            return ARGAND_RESULT_OK;
        }
    }
    if (!m.id) {
        for (;;) {
            if (s->next_id > 65535) return argand_scene_context_fail(c, "id", "Notification identity capacity exhausted");
            m.id = (int)s->next_id++;
            int found = 0;
            for (int i = 0; i < MAX_MESSAGES; i++) found |= s->messages[i].used && s->messages[i].id == m.id;
            if (!found) break;
        }
    }
    int slot = -1;
    for (int i = 0; i < MAX_MESSAGES; i++)
        if (s->messages[i].used && s->messages[i].id == m.id) { slot = i; break; }
    if (slot >= 0 && s->messages[slot].important && !s->messages[slot].acknowledged)
        return argand_scene_context_fail(c, "id", "Acknowledge important record before replacement");
    if (slot >= 0) return argand_scene_context_fail(c, "id", "replacing a message by id is not drawn by the catalog vocabulary so far");
    for (int i = 0; slot < 0 && i < MAX_MESSAGES; i++)
        if (!s->messages[i].used) slot = i;
    if (slot < 0) return argand_scene_context_fail(c, NULL, "Notification history full; explicitly acknowledge/dismiss/purge records");
    m.sequence = ++s->next_sequence;
    m.list = s->next_list++;
    s->messages[slot] = m;
    *posted = 1;
    return ARGAND_RESULT_OK;
}

static ArgandResult status_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    static StatusState s;
    status_read(c, &s);
    int posted;
    return status_plan(c, a, &s, &posted);
}

static ArgandResult status_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    static StatusState s;
    status_read(c, &s);
    static Area list[MAX_AREAS];
    tick(&s, list, areas(c, list), (double)argand_scene_context_time(c));
    int posted;
    ArgandResult r = status_plan(c, a, &s, &posted);
    if (r) return r;
    if (posted) {
        double list_id = s.next_list - 1;
        CatalogText t = {0};
        catalog_put(&t, "{\"op\":\"catalog.status-text\",\"id\":\"old.status-text-%.0f\",\"parent\":\"shell.records\",\"text\":", list_id);
        const ArgandByteView text = argand_scene_text(argand_scene_get(a, "text"));
        catalog_put_string(&t, text.data, text.count);
        uint32_t tok;
        const ArgandJson *j = argand_scene_json(argand_scene_get(a, "actions"), &tok);
        if (j) {
            /* The stock action takes the catalog id, label, value and dismiss. */
            catalog_put(&t, ",\"actions\":[");
            int k = 0;
            for (uint32_t x = argand_json_first(j, tok); x != ARGAND_JSON_NONE; x = argand_json_after(j, tok, x), k++) {
                char label[512] = "";
                argand_json_string(j, argand_json_field(j, x, "label"), label, sizeof label, NULL);
                const uint32_t dismiss = argand_json_field(j, x, "dismiss");
                catalog_put(&t, "%s{\"id\":%.0f,\"label\":", k ? "," : "", num(j, x, "id", 0));
                catalog_put_string(&t, label, strlen(label));
                catalog_put(&t, ",\"value\":%.17g,\"dismiss\":%s}", num(j, x, "value", 0),
                            dismiss != ARGAND_JSON_NONE && argand_json_token(j, dismiss)->type == ARGAND_JSON_TRUE ? "true" : "false");
            }
            catalog_put(&t, "]");
        }
        catalog_put(&t, "}");
        r = catalog_run(c, &t);
        catalog_text_free(&t);
    }
    return r ? r : commit(c, &s);
}

/* ---- ack-status, dismiss, purge-status ---- */

static int message_slot(const StatusState *s, int id)
{
    int found = -1;
    for (int i = 0; i < MAX_MESSAGES; i++)
        if (s->messages[i].used && s->messages[i].id == id) found = i;
    return found;
}

static ArgandResult record_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    const char *op = ((const CatalogOp *)user)->name;
    ArgandResult r = screen_integer_in(c, a, "id", 1, 65535);
    if (r || !argand_scene_present(argand_scene_get(a, "id"))) return r ? r : argand_scene_context_fail(c, "id", "Message id required");
    static StatusState s;
    status_read(c, &s);
    static Area list[MAX_AREAS];
    tick(&s, list, areas(c, list), (double)argand_scene_context_time(c));
    const int at = message_slot(&s, (int)argand_scene_number(argand_scene_get(a, "id")));
    if (at < 0) return argand_scene_context_fail(c, "id", "Message not found");
    if (!strcmp(op, "purge-status")) {
        if (s.messages[at].state < 2) return argand_scene_context_fail(c, "id", "Dismiss before purging a live message");
        if (s.messages[at].important && !s.messages[at].acknowledged) return argand_scene_context_fail(c, "id", "Acknowledge important record before purging");
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult record_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    const char *op = ((const CatalogOp *)user)->name;
    static StatusState s;
    status_read(c, &s);
    static Area list[MAX_AREAS];
    const int n = areas(c, list);
    tick(&s, list, n, (double)argand_scene_context_time(c));
    const int at = message_slot(&s, (int)argand_scene_number(argand_scene_get(a, "id")));
    Message *m = &s.messages[at];
    if (!strcmp(op, "ack-status")) { m->acknowledged = 1; return commit(c, &s); }
    if (!strcmp(op, "purge-status")) { memset(m, 0, sizeof *m); return commit(c, &s); }
    if (m->state == 1) {
        const Area *area = area_find(list, n, m->area);
        s.available[area ? area->slot : MAX_AREAS] = (double)argand_scene_context_time(c) + (area ? area->gap_us : 0);
    }
    m->state = 3;
    return commit(c, &s);
}

/* ---- area and indicator ---- */

static ArgandResult area_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = screen_integer_in(c, a, "id", 1, 65535);
    if (r) return r;
    if (!argand_scene_present(argand_scene_get(a, "id"))) return argand_scene_context_fail(c, "id", "Area id required");
    const int id = (int)argand_scene_number(argand_scene_get(a, "id"));
    static Area list[MAX_AREAS];
    const int n = areas(c, list);
    if (!area_find(list, n, id) && n >= MAX_AREAS) return argand_scene_context_fail(c, "id", "Component capacity reached");
    if ((r = screen_integer_in(c, a, "parent", 0, 65535))) return r;
    char rid[64];
    snprintf(rid, sizeof rid, "old.area-%d", id);
    const ArgandSceneArg pv = argand_scene_get(a, "parent");
    const int parent = argand_scene_present(pv) ? (int)argand_scene_number(pv) : (int)catalog_number(catalog_record(c, rid), "old.parent", 0);
    if (parent == id) return argand_scene_context_fail(c, "parent", "Area cannot parent itself");
    for (int p = parent, depth = 0; p; depth++) {
        if (depth >= MAX_AREAS || p == id) return argand_scene_context_fail(c, "parent", "Area cycle");
        const Area *found = area_find(list, n, p);
        if (!found) return argand_scene_context_fail(c, "parent", "Area parent missing");
        p = found->parent;
    }
    if ((r = screen_integer_in(c, a, "x", -2147483648.0, 2147483647.0)) || (r = screen_integer_in(c, a, "y", -2147483648.0, 2147483647.0)) ||
        (r = screen_integer_in(c, a, "width", 1, 2147483647.0)) || (r = screen_integer_in(c, a, "height", 1, 2147483647.0)) ||
        (r = screen_integer_in(c, a, "padding", 0, 8)) || (r = screen_integer_in(c, a, "margin", 0, 8)) ||
        (r = screen_number_in(c, a, "alpha", 0, 1)) || (r = screen_number_in(c, a, "speedX", -100, 100)) ||
        (r = screen_number_in(c, a, "speedY", -30, 30)) || (r = screen_choice_in(c, a, "border", "none rounded square double heavy", NULL)) ||
        (r = screen_integer_in(c, a, "material", 0, 15)) || (r = screen_duration_in(c, a, "fadeMs", 60000000)) ||
        (r = screen_duration_in(c, a, "gapMs", 60000000)) || (r = screen_choice_in(c, a, "layout", "ordered queue direct", NULL)))
        return r;
    return ARGAND_RESULT_OK;
}

static ArgandResult area_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    static StatusState s;
    status_read(c, &s);
    return commit(c, &s);
}

static ArgandResult indicator_check(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    ArgandResult r = screen_integer_in(c, a, "id", 1, 65535);
    if (r) return r;
    if (!argand_scene_present(argand_scene_get(a, "id"))) return argand_scene_context_fail(c, "id", "Indicator id");
    char rid[64];
    catalog_record_id("indicator", argand_scene_number(argand_scene_get(a, "id")), rid);
    size_t live = 0;
    for (size_t i = 0; i < argand_scene_context_element_count(c); i++) {
        const char *op = NULL;
        argand_scene_context_element_at(c, i, &op);
        live += !strcmp(op, "catalog.indicator");
    }
    if (!catalog_record(c, rid) && live >= MAX_INDICATORS) return argand_scene_context_fail(c, "id", "Component capacity reached");
    const ArgandSceneArg sequence = argand_scene_get(a, "sequence");
    if (argand_scene_present(sequence)) {
        const ArgandByteView v = argand_scene_text(sequence);
        const int n = points(v);
        for (size_t i = 0; i < v.count; i++)
            if ((unsigned char)v.data[i] < 32 && !strchr("\t\n\v\f\r", v.data[i])) return argand_scene_context_fail(c, "sequence", "Indicator sequence");
        if (n < 1 || n > 128) return argand_scene_context_fail(c, "sequence", "Indicator sequence");
    }
    if ((r = screen_integer_in(c, a, "area", 0, 65535)) || (r = screen_integer_in(c, a, "x", -2147483648.0, 2147483647.0)) ||
        (r = screen_integer_in(c, a, "y", -2147483648.0, 2147483647.0)) || (r = screen_integer_in(c, a, "material", 0, 15)) ||
        (r = screen_duration_in(c, a, "stepMs", 60000000)))
        return r;
    const ArgandSceneArg step = argand_scene_get(a, "stepMs");
    if (argand_scene_present(step) && !(argand_scene_number(step) > 0)) return argand_scene_context_fail(c, "stepMs", "Indicator step must be positive");
    return ARGAND_RESULT_OK;
}

static ArgandResult indicator_apply(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    return status_emit(c);
}

static ArgandResult empty_realize(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)a; (void)user;
    if (argand_scene_context_node(c).tree) return ARGAND_RESULT_OK;
    const ArgandBoxLayout box = {.kind = ARGAND_BOX_LAYOUT_STACK};
    ArgandNodeId out;
    const ArgandResult r = argand_box_layout_mount(argand_scene_context_tree(c), argand_scene_context_parent(c),
                                                   (ArgandMountOptions){.enabled = false, .focusable = false, .hit_testable = false}, &box, &out);
    return r ? r : argand_scene_context_bind(c, out);
}

/* Text runs, areas, indicators and the prompt view are laid out from the
 * screen: after a shell emission that changed its size, they are emitted again. */
static ArgandResult follow(ArgandSceneContext *c)
{
    const CatalogSize size = catalog_size(c);
    const ArgandJson *seen = catalog_record(c, "old.screen-followed");
    if (seen && (uint32_t)catalog_number(seen, "columns", 0) == size.columns && (uint32_t)catalog_number(seen, "rows", 0) == size.rows)
        return ARGAND_RESULT_OK;
    CatalogText t = {0};
    catalog_put(&t, "{\"op\":\"catalog.screen-followed\",\"id\":\"old.screen-followed\",\"parent\":\"shell.records\",\"columns\":%u,\"rows\":%u}",
                size.columns, size.rows);
    ArgandResult r = catalog_run(c, &t);
    catalog_text_free(&t);
    if (!seen || r) return r;
    if (!r) r = screen_text_material_changed(c, 0);
    if (!r) r = status_emit(c);
    return r ? r : screen_prompt_follow(c);
}

static const ArgandSceneField state_fields[] = {{.name = "state", .type = ARGAND_SCENE_JSON, .flags = 0, .help = "The catalog message table."}};
static const ArgandSceneField size_fields[] = {
    {.name = "columns", .type = ARGAND_SCENE_NUMBER, .flags = 0, .help = "The screen the screen-plane elements were laid out for."},
    {.name = "rows", .type = ARGAND_SCENE_NUMBER, .flags = 0, .help = NULL},
};
static const ArgandSceneField text_fields[] = {
    {.name = "text", .type = ARGAND_SCENE_STRING, .flags = 0, .help = "A message's text."},
    {.name = "actions", .type = ARGAND_SCENE_JSON, .flags = 0, .help = "A message's actions."},
};

ArgandResult catalog_register_stage(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        {.name = "catalog.status-state", .help = "The catalog message table.", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = state_fields, .field_count = 1,
         .apply = empty_realize},
        {.name = "catalog.status-text", .help = "A catalog message's text and actions.", .kind = ARGAND_SCENE_OP_ELEMENT, .fields = text_fields,
         .field_count = 2, .apply = empty_realize},
        {.name = "catalog.screen-followed", .help = "The screen size the screen plane was laid out for.", .kind = ARGAND_SCENE_OP_ELEMENT,
         .fields = size_fields, .field_count = 2, .apply = empty_realize},
    };
    ArgandResult r = ARGAND_RESULT_OK;
    for (size_t i = 0; !r && i < sizeof ops / sizeof *ops; i++) r = argand_scene_register(scene, &ops[i]);
    const CatalogOp catalog_ops[] = {
        {.name = "area", .supported = "id parent x y width height padding margin alpha border hideEmpty speedX speedY material fadeMs gapMs layout",
         .drives = "status-area (argand_status_area_mount) at the resolved place and clip; box offsets", .check = area_check, .apply = area_apply},
        {.name = "status", .supported = "id area text durationMs mode priority startTimeUs x y key coalesce important actions dwellPerCharacterMs "
                                        "minDurationMs maxDurationMs actions.*",
         .drives = "status-area messages (argand_status_post); the catalog message table", .check = status_check, .apply = status_apply,
         .flags = CATALOG_NO_RECORD},
        {.name = "ack-status", .supported = "id", .drives = "the catalog message table", .check = record_check, .apply = record_apply, .flags = CATALOG_NO_RECORD},
        {.name = "dismiss", .supported = "id", .drives = "status-area messages (argand_status_dismiss)", .check = record_check, .apply = record_apply,
         .flags = CATALOG_NO_RECORD},
        {.name = "purge-status", .supported = "id", .drives = "the catalog message table", .check = record_check, .apply = record_apply,
         .flags = CATALOG_NO_RECORD},
        {.name = "indicator", .supported = "id area x y sequence stepMs material cursor",
         .drives = "wait (argand_wait_mount: sequence, mixed ink) at the area-relative cell", .check = indicator_check, .apply = indicator_apply},
    };
    for (size_t i = 0; !r && i < sizeof catalog_ops / sizeof *catalog_ops; i++) r = catalog_implement(scene, &catalog_ops[i]);
    return r ? r : catalog_shell_follow(follow);
}
