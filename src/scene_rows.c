/* Rows as a resource of a scene: held by it, or an application's own source by name, and the command that writes some of
 * them. Tables name the resource and read what is on the screen. */
#include "links_internal.h"
#include "scene_fields.h"
#include "scene_internal.h"

#include <argand/rows.h>

static void rows_destroy(void *object) { argand_row_source_destroy(object); }

static const ArgandSceneField row_fields[] = {
    {.name="cells", .type=ARGAND_SCENE_STRING, .flags=ARGAND_SCENE_LIST | ARGAND_SCENE_REQUIRED, .max_items=UINT32_MAX, .help="One text per column."},
    {.name="links", .type=ARGAND_SCENE_STRING, .flags=ARGAND_SCENE_LIST, .max_items=UINT32_MAX,
     .help="Where each cell leads, one address per column, empty for nowhere."},
    {.name="inks", .type=ARGAND_SCENE_COLOR, .flags=ARGAND_SCENE_LIST, .max_items=UINT32_MAX,
     .help="The color of each cell's text, one per column. A transparent one is as its row."},
    {.name="grounds", .type=ARGAND_SCENE_COLOR, .flags=ARGAND_SCENE_LIST, .max_items=UINT32_MAX,
     .help="The color under each cell, one per column. A transparent one is as its row."},
};
static const ArgandSceneField rows_fields[] = {
    FLD("columns", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 1, 65536, NULL, NULL, "How many cells a row has. Without it as many as the first row."),
    LST("rows", row_fields, 0, UINT32_MAX, "The rows, from the first on. rows-write changes some of them, or adds more."),
    CBK("source", "row-source", 0, "Registered row-source callback: the application's own rows, as many as it likes, of which only those on the screen are read. Takes the place of rows and columns."),
    FLD("maxCellBytes", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 0, UINT32_MAX - 1, NULL, NULL, "UTF-8 bytes per cell. Zero allows 1024 bytes."),
};

static ArgandResult cell_of(ArgandSceneContext *c, ArgandSceneArg row, size_t column, size_t columns, ArgandRowCell *out)
{
    static const char *const lists[] = {"links", "inks", "grounds"};
    for (size_t i = 0; !column && i < COUNT(lists); i++) {
        const size_t n = argand_scene_items(argand_scene_member(row, lists[i]));
        if (n && n != columns) return argand_scene_context_fail(c, "rows", "A row's links, inks and grounds are one per column each, or left out");
    }
    const ArgandSceneArg links = argand_scene_member(row, "links"), inks = argand_scene_member(row, "inks"), grounds = argand_scene_member(row, "grounds");
    out->text = argand_scene_text(argand_scene_item(argand_scene_member(row, "cells"), column));
    if (argand_scene_items(inks)) out->foreground = argand_scene_color(argand_scene_item(inks, column));
    if (argand_scene_items(grounds)) out->background = argand_scene_color(argand_scene_item(grounds, column));
    return argand_scene_items(links) ? scene_link_of(c, "rows", argand_scene_item(links, column), &out->link) : ARGAND_RESULT_OK;
}

static ArgandResult op_rows(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    const ArgandSceneArg named = argand_scene_get(a, "source"), list = argand_scene_get(a, "rows"), wide = argand_scene_get(a, "columns");
    const size_t rows = argand_scene_items(list);
    if (argand_scene_present(named)) {
        if (rows || argand_scene_present(wide)) return argand_scene_context_fail(c, "source", "It has the rows and the columns: leave those out");
        const ArgandSceneCallback *callback = scene_known_callback(c, named);
        if (!callback) return argand_scene_context_fail(c, "source", "Unknown callback");
        ArgandRowSource *source = ((ArgandSceneRowSource)callback->function)(callback->user);
        return source ? argand_scene_context_provide(c, source, NULL) : argand_scene_context_fail(c, "source", "The callback gave no rows");
    }
    size_t columns = argand_scene_present(wide) ? (size_t)argand_scene_integer(wide) : 0;
    if (!columns && rows) columns = argand_scene_items(argand_scene_member(argand_scene_item(list, 0), "cells"));
    if (!columns) return argand_scene_context_fail(c, "columns", "Say how many cells a row has, or give a row");
    if (rows > SIZE_MAX / sizeof(ArgandRowCell) / columns) return argand_scene_context_fail(c, "rows", "Too many rows");
    ArgandRowSource *source;
    ArgandResult r = argand_row_source_create(argand_allocator_arg(&c->scene->allocator), &(ArgandRowSourceOptions){
        .columns=(uint32_t)columns, .max_cell_bytes=(size_t)argand_scene_integer(argand_scene_get(a, "maxCellBytes"))}, &source);
    if (r) return r;
    ArgandRowCell *cells = argand_heap_zalloc(&c->scene->allocator, columns * sizeof *cells);
    if (!cells) r = ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < rows && !r; i++) {
        const ArgandSceneArg row = argand_scene_item(list, i);
        if (argand_scene_items(argand_scene_member(row, "cells")) != columns) r = argand_scene_context_fail(c, "rows", "Every row needs one cell per column");
        for (size_t k = 0; k < columns && !r; k++) r = cell_of(c, row, k, columns, &cells[k]);
        if (r) break;
        r = argand_row_source_write(source, i, cells, columns);
        if (r == ARGAND_RESULT_OUT_OF_RANGE) r = argand_scene_context_fail(c, "rows", "A cell is longer than maxCellBytes");
        memset(cells, 0, columns * sizeof *cells);
    }
    argand_heap_free(&c->scene->allocator, cells);
    if (!r) return argand_scene_context_provide(c, source, rows_destroy);
    argand_row_source_destroy(source);
    return r;
}

static const ArgandSceneField write_fields[] = {
    FLD("id", ARGAND_SCENE_STRING, ARGAND_SCENE_REQUIRED, 0, 0, NULL, NULL, "A rows resource that holds its rows."),
    FLD("first", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 0, UINT32_MAX, NULL, NULL, "Where the first of them goes, at most the count there is. Without it they are added after the last."),
    LST("rows", row_fields, 0, UINT32_MAX, "The rows to put there. What is left out of a row is empty again."),
    FLD("keep", ARGAND_SCENE_INTEGER, ARGAND_SCENE_BOUNDED, 0, UINT32_MAX, NULL, NULL, "Then keep only so many of the last rows, as a log does. Without it all stay."),
};

/* The rows it had, some of them replaced or more added, as the resource's own command: what a snapshot holds is then the
 * same as if it had been given so. */
static ArgandResult op_rows_write(ArgandSceneContext *c, const ArgandSceneArgs *a, void *user)
{
    (void)user;
    uint32_t id_at, new_at;
    const ArgandJson *ij = argand_scene_json(argand_scene_get(a, "id"), &id_at);
    const Resource *resource = ij ? scene_resource_at(c->model, ij, id_at) : NULL;
    if (!resource || strcmp(resource->op, "rows")) return argand_scene_context_fail(c, "id", "No rows resource has this id");
    const ArgandJson *old = resource->args;
    if (argand_json_field(old, 0, "source") != ARGAND_JSON_NONE) return argand_scene_context_fail(c, "id", "The application holds these rows");
    const uint32_t list = argand_json_field(old, 0, "rows");
    const size_t there = list == ARGAND_JSON_NONE ? 0 : argand_json_token(old, list)->count;
    const ArgandSceneArg given = argand_scene_get(a, "rows"), first_arg = argand_scene_get(a, "first"), keep = argand_scene_get(a, "keep");
    const size_t count = argand_scene_items(given), first = argand_scene_present(first_arg) ? (size_t)argand_scene_integer(first_arg) : there;
    if (first > there) return argand_scene_context_fail(c, "first", "Rows follow each other: it is at most the count there is");
    const size_t rows = first + count > there ? first + count : there;
    const size_t kept = argand_scene_present(keep) ? (size_t)argand_scene_integer(keep) : rows, skip = rows > kept ? rows - kept : 0;
    ArgandJsonWriter *w;
    ArgandResult r = argand_json_writer_create(argand_allocator_arg(&c->scene->allocator), 0, &w);
    if (r) return r;
    argand_json_write_begin(w, '{');
    argand_json_write_key(w, "op");
    argand_json_write_text(w, "rows");
    argand_json_write_key(w, "id");
    argand_json_write_text(w, resource->id);
    /* The width stays, also when no row is left to tell it. */
    ArgandRowSourceView view = {0};
    (void)argand_row_source_view(resource->object->data, &view);
    argand_json_write_key(w, "columns");
    argand_json_write_integer(w, view.columns);
    const uint32_t most = argand_json_field(old, 0, "maxCellBytes");
    if (most != ARGAND_JSON_NONE) {
        argand_json_write_key(w, "maxCellBytes");
        argand_json_write_raw(w, argand_json_span(old, most));
    }
    argand_json_write_key(w, "rows");
    argand_json_write_begin(w, '[');
    uint32_t row = there ? argand_json_first(old, list) : ARGAND_JSON_NONE;
    for (size_t i = 0; i < rows; i++) {
        if (i >= skip) {
            if (i >= first && i - first < count) {
                const ArgandJson *nj = argand_scene_json(argand_scene_item(given, i - first), &new_at);
                argand_json_write_raw(w, nj ? argand_json_span(nj, new_at) : (ArgandByteView){0});
            } else argand_json_write_raw(w, argand_json_span(old, row));
        }
        if (row != ARGAND_JSON_NONE) row = argand_json_after(old, list, row);
    }
    argand_json_write_end(w);
    argand_json_write_end(w);
    r = argand_json_writer_status(w);
    if (!r) r = scene_run_text(c->scene, c->model, argand_json_writer_view(w), c->at);
    argand_json_writer_destroy(w);
    return r;
}

ArgandResult scene_register_rows(ArgandScene *scene)
{
    const ArgandSceneOp ops[] = {
        {.name="rows", .help="Rows of text for the components that show many, from the document or from the application.", .kind=ARGAND_SCENE_OP_RESOURCE,
         .fields=rows_fields, .field_count=COUNT(rows_fields), .apply=op_rows, .realizes="argand_row_source_create"},
        {.name="rows-write", .help="Write some rows of a rows resource, or add more. Only the cells that differ are drawn again.", .kind=ARGAND_SCENE_OP_COMMAND,
         .fields=write_fields, .field_count=COUNT(write_fields), .apply=op_rows_write, .realizes="argand_row_source_write"},
    };
    for (size_t i = 0; i < COUNT(ops); i++) {
        const ArgandResult r = argand_scene_register(scene, &ops[i]);
        if (r) return r;
    }
    return ARGAND_RESULT_OK;
}
