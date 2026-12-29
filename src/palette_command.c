#include <argand/editor.h>
#include <argand/palette_command.h>
#include <argand/skin.h>
#include <argand/text_layout.h>

#include <string.h>

#include "allocator.h"
#include "controls_internal.h"
#include "editor_internal.h"
#include "reading_internal.h"

#define NONE SIZE_MAX
/* A query character that cannot be matched there. */
#define NO_SCORE INT32_MIN
/* What a matched character adds: one, more at the start of a word, more again right after the one before it. */
#define WORD_START 8
#define ADJACENT 6
/* The query's first column: a space, the prompt glyph and a space before it. */
#define QUERY_X 3u

typedef struct Command {
    ArgandText *path, *shortcut;
    ArgandTextLayout *layout;      /* the path on one row, borrowing it */
    size_t item, clusters, hits;   /* hits: where its flags start in the model's */
    uint64_t id;
    uint32_t columns, shortcut_columns;
    bool disabled, checked;
} Command;

typedef struct PaletteModel {
    Command *commands;
    size_t count, longest, hit_count;  /* longest: the most clusters in one path */
    size_t *order, *spare;             /* count entries each: the matches, best first, and the sort's room */
    int32_t *scores;                   /* count entries */
    int32_t *table;                    /* longest rows of longest scores: the most a ranking needs */
    bool *hit;                         /* hit_count flags, one for each cluster of every path */
    ArgandText *placeholder;
    uint32_t placeholder_columns, widest, widest_shortcut, mark;
    ArgandControlStyle style;
    bool ascii;
} PaletteModel;

typedef struct Palette {
    ArgandAllocator allocator;
    ArgandNodeId node;
    PaletteModel model;
    ArgandEditor *editor;
    size_t matches, highlight, first; /* ranks; highlight is NONE when no match can be chosen */
} Palette;

ARGAND_DECLARE_ALIGNMENT(Command);
ARGAND_DECLARE_ALIGNMENT(Palette);
ARGAND_DECLARE_ALIGNMENT(size_t);
ARGAND_DECLARE_ALIGNMENT(int32_t);
ARGAND_DECLARE_ALIGNMENT(bool);
ARGAND_DECLARE_ALIGNMENT(char);

static const ArgandComponentOps palette_ops;

static void raise_to(ArgandEventReply *reply, ArgandInvalidation level)
{
    if (reply->invalidate < level) reply->invalidate = level;
}

/* ---- the model ---- */

static void release_array(const ArgandAllocator *allocator, void *array, size_t count, size_t size, size_t alignment)
{
    if (array) argand_release(allocator,array,count*size,alignment);
}

static void dispose_model(const ArgandAllocator *allocator, PaletteModel *model)
{
    for (size_t i = 0; model->commands && i < model->count; ++i) {
        if (model->commands[i].layout) argand_text_layout_destroy(model->commands[i].layout);
        argand_text_destroy(model->commands[i].path);
        argand_text_destroy(model->commands[i].shortcut);
    }
    release_array(allocator,model->commands,model->count,sizeof(Command),ARGAND_ALIGNMENT(Command));
    release_array(allocator,model->order,model->count,sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    release_array(allocator,model->spare,model->count,sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    release_array(allocator,model->scores,model->count,sizeof(int32_t),ARGAND_ALIGNMENT(int32_t));
    release_array(allocator,model->table,model->longest*model->longest,sizeof(int32_t),ARGAND_ALIGNMENT(int32_t));
    release_array(allocator,model->hit,model->hit_count,sizeof(bool),ARGAND_ALIGNMENT(bool));
    argand_text_destroy(model->placeholder);
    *model = (PaletteModel){0};
}

static ArgandConstraints one_row(void)
{
    return (ArgandConstraints){.rows={.min=0,.max=1,.bounded=true}};
}

static ArgandResult text_columns(const ArgandAllocator *allocator, ArgandByteView bytes, ArgandWidthPolicy width,
                                 ArgandText **text, uint32_t *columns)
{
    *text = NULL;
    *columns = 0;
    if (!bytes.count) return ARGAND_RESULT_OK;
    ArgandResult result = argand_text_create(argand_control_allocator(allocator),bytes,text);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandTextLayout *layout;
    result = argand_control_text_layout(allocator,*text,width,ARGAND_WRAP_NONE,one_row(),false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    *columns = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

/* The checks argand_menu_mount makes. */
static bool items_valid(const ArgandPaletteCommandOptions *options)
{
    const uint32_t known = ARGAND_MENU_SEPARATOR | ARGAND_MENU_DISABLED | ARGAND_MENU_CHECKED;
    for (size_t i = 0; i < options->count; ++i) {
        const ArgandMenuItem *item = &options->items[i];
        const uint32_t before = i ? options->items[i-1].depth : 0;
        if ((item->flags & ~known) || (item->label.count && !item->label.data) ||
            (item->shortcut.count && !item->shortcut.data) || item->depth > before + (i ? 1u : 0u) ||
            (!item->depth && (item->flags & ARGAND_MENU_SEPARATOR)) ||
            (i && item->depth == before + 1 && (options->items[i-1].flags & ARGAND_MENU_SEPARATOR)))
            return false;
    }
    return true;
}

static bool has_list(const ArgandPaletteCommandOptions *options, size_t i)
{
    return i + 1 < options->count && options->items[i+1].depth == options->items[i].depth + 1;
}

static ArgandByteView separator(bool ascii)
{
    return ascii ? (ArgandByteView){" > ",3} : (ArgandByteView){" \xe2\x80\xba ",5};
}

/* The path of item i: the labels from the bar down to it, joined. */
static ArgandResult make_path(const ArgandAllocator *allocator, const ArgandPaletteCommandOptions *options,
                              const size_t *parent, size_t i, ArgandText **out)
{
    const ArgandByteView joint = separator(options->ascii);
    size_t length = 0;
    for (size_t j = i; j != NONE; j = parent[j]) {
        const size_t more = options->items[j].label.count + (parent[j] != NONE ? joint.count : 0);
        if (more > SIZE_MAX - length) return ARGAND_RESULT_OUT_OF_RANGE;
        length += more;
    }
    if (!length) return argand_text_create(argand_control_allocator(allocator),(ArgandByteView){0},out);
    char *bytes = argand_allocate(allocator,length,ARGAND_ALIGNMENT(char));
    if (!bytes) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t end = length;
    for (size_t j = i; j != NONE; j = parent[j]) {
        const ArgandByteView label = options->items[j].label;
        end -= label.count;
        if (label.count) memcpy(bytes + end, label.data, label.count);
        if (parent[j] != NONE) {
            end -= joint.count;
            memcpy(bytes + end, joint.data, joint.count);
        }
    }
    const ArgandResult result = argand_text_create(argand_control_allocator(allocator),(ArgandByteView){bytes,length},out);
    argand_release(allocator,bytes,length,ARGAND_ALIGNMENT(char));
    return result;
}

static ArgandResult fill_commands(const ArgandAllocator *allocator, const ArgandPaletteCommandOptions *options,
                                  const size_t *parent, const bool *off, PaletteModel *model)
{
    size_t at = 0;
    for (size_t i = 0; i < options->count; ++i) {
        const ArgandMenuItem *item = &options->items[i];
        if ((item->flags & ARGAND_MENU_SEPARATOR) || has_list(options, i)) continue;
        Command *command = &model->commands[at++];
        command->item = i;
        command->id = item->id;
        command->disabled = off[i];
        command->checked = (item->flags & ARGAND_MENU_CHECKED) != 0;
        ArgandResult result = make_path(allocator,options,parent,i,&command->path);
        if (result == ARGAND_RESULT_OK)
            result = argand_control_text_layout(allocator,command->path,model->style.width,ARGAND_WRAP_NONE,one_row(),false,
                                                &command->layout);
        if (result == ARGAND_RESULT_OK)
            result = text_columns(allocator,item->shortcut,model->style.width,&command->shortcut,&command->shortcut_columns);
        if (result != ARGAND_RESULT_OK) return result;
        command->columns = argand_text_layout_size(command->layout).columns;
        command->clusters = argand_text_cluster_count(command->path);
        if (command->clusters > SIZE_MAX - model->hit_count) return ARGAND_RESULT_OUT_OF_RANGE;
        command->hits = model->hit_count;
        model->hit_count += command->clusters;
        if (command->clusters > model->longest) model->longest = command->clusters;
        if (command->columns > model->widest) model->widest = command->columns;
        if (command->shortcut_columns > model->widest_shortcut) model->widest_shortcut = command->shortcut_columns;
        if (command->checked) model->mark = argand_mark_columns(&argand_control_marks(&model->style)->checkbox_on) + 1;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult new_model(const ArgandAllocator *allocator, const ArgandPaletteCommandOptions *options,
                              PaletteModel *out)
{
    if (!options || (options->count && !options->items) || (options->placeholder.count && !options->placeholder.data))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style) || !items_valid(options)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > SIZE_MAX / sizeof(Command)) return ARGAND_RESULT_OUT_OF_RANGE;
    PaletteModel model = {.style=style,.ascii=options->ascii};
    for (size_t i = 0; i < options->count; ++i)
        if (!(options->items[i].flags & ARGAND_MENU_SEPARATOR) && !has_list(options, i)) ++model.count;
    /* Each item's parent, found with the latest item seen at each depth, and whether it or one above it is off. */
    size_t *parent = NULL, *latest = NULL;
    bool *off = NULL;
    ArgandResult result = ARGAND_RESULT_OK;
    if (options->count) {
        parent = argand_allocate(allocator,options->count*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        latest = argand_allocate(allocator,options->count*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        off = argand_allocate(allocator,options->count*sizeof(bool),ARGAND_ALIGNMENT(bool));
        if (!parent || !latest || !off) result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    for (size_t i = 0; i < options->count && result == ARGAND_RESULT_OK; ++i) {
        const uint32_t depth = options->items[i].depth;
        parent[i] = depth ? latest[depth-1] : NONE;
        latest[depth] = i;
        off[i] = (options->items[i].flags & ARGAND_MENU_DISABLED) || (parent[i] != NONE && off[parent[i]]);
    }
    if (result == ARGAND_RESULT_OK && model.count) {
        model.commands = argand_allocate(allocator,model.count*sizeof(Command),ARGAND_ALIGNMENT(Command));
        model.order = argand_allocate(allocator,model.count*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        model.spare = argand_allocate(allocator,model.count*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        model.scores = argand_allocate(allocator,model.count*sizeof(int32_t),ARGAND_ALIGNMENT(int32_t));
        if (model.commands) for (size_t i = 0; i < model.count; ++i) model.commands[i] = (Command){0};
        if (!model.commands || !model.order || !model.spare || !model.scores) result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (result == ARGAND_RESULT_OK) result = fill_commands(allocator,options,parent,off,&model);
    /* A score is at most 15 for each character of the longest path. The table is allocated here so that matching
     * after an edit cannot fail. */
    if (result == ARGAND_RESULT_OK && model.longest &&
        (model.longest > INT32_MAX / 16 || model.longest > SIZE_MAX / model.longest / sizeof(int32_t)))
        result = ARGAND_RESULT_OUT_OF_RANGE;
    if (result == ARGAND_RESULT_OK && model.longest) {
        model.table = argand_allocate(allocator,model.longest*model.longest*sizeof(int32_t),ARGAND_ALIGNMENT(int32_t));
        if (!model.table) result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (result == ARGAND_RESULT_OK && model.hit_count) {
        model.hit = argand_allocate(allocator,model.hit_count*sizeof(bool),ARGAND_ALIGNMENT(bool));
        if (!model.hit) result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (result == ARGAND_RESULT_OK)
        result = text_columns(allocator,options->placeholder,style.width,&model.placeholder,&model.placeholder_columns);
    release_array(allocator,parent,options->count,sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    release_array(allocator,latest,options->count,sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    release_array(allocator,off,options->count,sizeof(bool),ARGAND_ALIGNMENT(bool));
    if (result != ARGAND_RESULT_OK) {
        dispose_model(allocator,&model);
        return result;
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

/* ---- matching ---- */

static ArgandByteView cluster_bytes(const ArgandText *text, size_t index)
{
    ArgandTextCluster cluster;
    if (argand_text_cluster(text,index,&cluster) != ARGAND_RESULT_OK) return (ArgandByteView){0};
    const ArgandByteView all = argand_text_bytes(text);
    return (ArgandByteView){all.data + cluster.source.begin, cluster.source.end - cluster.source.begin};
}

static unsigned char lower(unsigned char c) { return c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : c; }

static bool alphanumeric(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

static bool same_cluster(ArgandByteView a, ArgandByteView b)
{
    if (a.count != b.count || !a.count) return false;
    if (a.count == 1) return lower((unsigned char)a.data[0]) == lower((unsigned char)b.data[0]);
    return memcmp(a.data, b.data, a.count) == 0;
}

/* A word starts at the first character, after one that is not a letter or a digit, and at a capital after a small
 * letter. Characters outside ASCII count as letters. */
static bool word_start(const ArgandText *text, size_t index)
{
    if (!index) return true;
    const ArgandByteView before = cluster_bytes(text, index - 1), here = cluster_bytes(text, index);
    if (before.count != 1) return false;
    const unsigned char b = (unsigned char)before.data[0];
    if (!alphanumeric(b)) return true;
    return here.count == 1 && b >= 'a' && b <= 'z' && here.data[0] >= 'A' && here.data[0] <= 'Z';
}

static int32_t worth(const ArgandText *text, size_t index)
{
    return 1 + (word_start(text, index) ? WORD_START : 0);
}

/* The best score of the query's q clusters in the command's path, NO_SCORE when they are not all in it in order,
 * and the clusters of one best match flagged. The table holds q rows of the path's clusters: a cell is the best
 * score of the query up to that row with its last character at that column. */
static int32_t rank_command(int32_t *table, const ArgandText *query, size_t q, const Command *command, bool *hit)
{
    const size_t n = command->clusters;
    if (q > n) return NO_SCORE;
    for (size_t i = 0; i < q; ++i) {
        const ArgandByteView wanted = cluster_bytes(query, i);
        int32_t *row = table + i*n;
        const int32_t *above = i ? table + (i-1)*n : NULL;
        int32_t apart = NO_SCORE;  /* the best of the row above two or more columns to the left */
        for (size_t j = 0; j < n; ++j) {
            if (above && j >= 2 && above[j-2] > apart) apart = above[j-2];
            row[j] = NO_SCORE;
            if (j < i || !same_cluster(wanted, cluster_bytes(command->path, j))) continue;
            int32_t from = 0;
            if (above) {
                from = apart;
                if (above[j-1] != NO_SCORE && above[j-1] + ADJACENT > from) from = above[j-1] + ADJACENT;
                if (from == NO_SCORE) continue;
            }
            row[j] = from + worth(command->path, j);
        }
    }
    const int32_t *last = table + (q-1)*n;
    size_t end = NONE;
    int32_t best = NO_SCORE;
    for (size_t j = 0; j < n; ++j)
        if (last[j] > best) { best = last[j]; end = j; }
    if (end == NONE) return NO_SCORE;
    /* Walk back through the table, the adjacent character first. */
    size_t j = end;
    for (size_t i = q; i-- > 0;) {
        hit[j] = true;
        if (!i) break;
        const int32_t *above = table + (i-1)*n;
        const int32_t from = table[i*n + j] - worth(command->path, j);
        if (above[j-1] != NO_SCORE && above[j-1] + ADJACENT == from) {
            j = j - 1;
            continue;
        }
        size_t k = NONE;
        for (size_t t = j - 1; t-- > 0;)
            if (above[t] == from) { k = t; break; }
        if (k == NONE) break;
        j = k;
    }
    return best;
}

/* The matches, best first and in the given order when equal: a merge sort that keeps that order. */
static void sort_matches(PaletteModel *model, size_t n)
{
    size_t *from = model->order, *to = model->spare;
    for (size_t width = 1; width < n; width = width > SIZE_MAX / 2 ? n : width * 2) {
        for (size_t low = 0; low < n; low += low > SIZE_MAX - 2*width ? n : 2*width) {
            const size_t middle = n - low > width ? low + width : n;
            const size_t high = n - middle > width ? middle + width : n;
            size_t a = low, b = middle, k = low;
            while (a < middle && b < high)
                to[k++] = model->scores[from[b]] > model->scores[from[a]] ? from[b++] : from[a++];
            while (a < middle) to[k++] = from[a++];
            while (b < high) to[k++] = from[b++];
            if (n - low <= 2*width) break;
        }
        size_t *swap = from;
        from = to;
        to = swap;
    }
    if (from != model->order) memcpy(model->order, from, n * sizeof *from);
}

/* Match the editor's query against a model's commands: how many match. It allocates nothing, so it cannot fail. */
static size_t match_into(const Palette *p, PaletteModel *model)
{
    const ArgandText *query = argand_editor_text(p->editor);
    const size_t q = argand_text_cluster_count(query);
    for (size_t h = 0; h < model->hit_count; ++h) model->hit[h] = false;
    if (!q) {
        for (size_t k = 0; k < model->count; ++k) model->order[k] = k;
        return model->count;
    }
    size_t found = 0;
    if (q > model->longest) return 0;
    for (size_t k = 0; k < model->count; ++k) {
        const Command *command = &model->commands[k];
        const int32_t score = rank_command(model->table,query,q,command,model->hit + command->hits);
        if (score == NO_SCORE) continue;
        model->scores[k] = score;
        model->order[found++] = k;
    }
    sort_matches(model, found);
    return found;
}

static size_t enabled_from(const Palette *p, size_t rank, bool forward)
{
    for (size_t r = rank; r < p->matches; r = forward ? r + 1 : r - 1)
        if (!p->model.commands[p->model.order[r]].disabled) return r;
    return NONE;
}

/* Take new matches: the highlight on the best one that can be chosen, the list at its top. */
static void settle(Palette *p, size_t found)
{
    p->matches = found;
    p->first = 0;
    p->highlight = enabled_from(p, 0, true);
}

/* ---- geometry ---- */

static uint32_t list_top(ArgandCellSize size) { return size.rows >= 3 ? 2 : 1; }

static size_t rows_shown(ArgandCellSize size) { return size.rows > list_top(size) ? size.rows - list_top(size) : 0; }

/* The first match shown: where the list was scrolled, moved as little as keeps the highlight in view. */
static size_t first_shown(const Palette *p, size_t shown)
{
    if (p->matches <= shown) return 0;
    size_t first = p->first;
    if (p->highlight != NONE && shown) {
        if (p->highlight < first) first = p->highlight;
        else if (p->highlight - first >= shown) first = p->highlight - shown + 1;
    }
    return first > p->matches - shown ? p->matches - shown : first;
}

/* The query laid out on one row, borrowing the editor's text: made where it is needed, so that an edit cannot
 * leave a stale one behind. */
static ArgandResult lay_out_query(const Palette *p, ArgandTextLayout **out)
{
    return argand_control_text_layout(&p->allocator,argand_editor_text(p->editor),p->model.style.width,ARGAND_WRAP_NONE,
                                      one_row(),false,out);
}

static uint32_t caret_column(const Palette *p, const ArgandTextLayout *query)
{
    ArgandCellPoint caret = {0,0};
    if (argand_editor_caret_position(p->editor,query,&caret) != ARGAND_RESULT_OK || caret.x < 0) return 0;
    return (uint32_t)caret.x;
}

/* The query's columns scrolled out on the left: as few as keep the caret in the columns there are. */
static uint32_t query_skip(uint32_t caret, uint32_t columns)
{
    return columns && caret >= columns ? caret - columns + 1 : 0;
}

static ArgandCellSize node_size(const Palette *p)
{
    const ArgandPlacement *placement = argand_tree_placement(p->node.tree, p->node);
    return placement ? placement->surface.bounds.size : (ArgandCellSize){0,0};
}

static ArgandResult measure_palette(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds,
                                    ArgandCellSize *out)
{
    (void)context;
    const Palette *p = value;
    const PaletteModel *model = &p->model;
    const uint64_t query = (uint64_t)QUERY_X + model->placeholder_columns + 1;
    const uint64_t row = 1u + (uint64_t)model->mark + model->widest +
                         (model->widest_shortcut ? 2u + (uint64_t)model->widest_shortcut : 0u) + 1u;
    const uint64_t columns = query > row ? query : row;
    const uint64_t rows = 2u + (uint64_t)model->count;
    const ArgandCellSize natural = {columns > UINT32_MAX ? UINT32_MAX : (uint32_t)columns,
                                    rows > UINT32_MAX ? UINT32_MAX : (uint32_t)rows};
    *out = argand_control_fit(natural, bounds);
    return ARGAND_RESULT_OK;
}

/* ---- paint ---- */

static ArgandCellStyle faded(ArgandCellStyle style)
{
    style.foreground = (ArgandRgba){(uint8_t)((style.foreground.red + style.background.red) / 2),
                                    (uint8_t)((style.foreground.green + style.background.green) / 2),
                                    (uint8_t)((style.foreground.blue + style.background.blue) / 2), style.foreground.alpha};
    return style;
}

/* The logical index of the cluster starting at a byte, NONE when none does. */
static size_t logical(const ArgandText *text, size_t begin)
{
    size_t low = 0, high = argand_text_cluster_count(text);
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        ArgandTextCluster cluster;
        if (argand_text_cluster(text,middle,&cluster) != ARGAND_RESULT_OK) return NONE;
        if (cluster.source.begin == begin) return middle;
        if (cluster.source.begin < begin) low = middle + 1;
        else high = middle;
    }
    return NONE;
}

typedef struct Line {
    const ArgandTextLayout *layout;
    const ArgandText *text;
    const bool *hit;          /* flags by logical cluster, or NULL */
    ArgandByteSpan selected;  /* bytes drawn as selected */
    uint32_t skip;            /* columns scrolled out on the left */
} Line;

/* One row of laid-out text from column x, whole clusters only, those flagged or selected in the marked colours. */
static ArgandResult paint_line(ArgandPaintContext *paint, const Line *line, uint32_t x, uint32_t y, uint32_t columns,
                               ArgandCellStyle colors, ArgandCellStyle marked)
{
    const size_t n = argand_text_layout_cluster_count(line->layout);
    for (size_t k = 0; k < n; ++k) {
        ArgandClusterView view;
        const ArgandResult result = argand_text_layout_cluster(line->layout,k,&view);
        if (result != ARGAND_RESULT_OK) return result;
        if (view.position.y != 0 || view.position.x < 0 || !view.glyph.count || view.columns > UINT8_MAX) continue;
        const uint32_t at = (uint32_t)view.position.x;
        if (at < line->skip || at - line->skip > columns || view.columns > columns - (at - line->skip)) continue;
        bool mark = view.source.begin >= line->selected.begin && view.source.begin < line->selected.end;
        if (!mark && line->hit) {
            const size_t index = logical(line->text, view.source.begin);
            mark = index != NONE && line->hit[index];
        }
        const ArgandResult drawn = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)(x + at - line->skip),(int32_t)y},
                                                      view.glyph,(uint8_t)view.columns,mark ? marked : colors);
        if (drawn != ARGAND_RESULT_OK) return drawn;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_caret(const Palette *p, ArgandPaintContext *paint, const ArgandTextLayout *query,
                                uint32_t caret, uint32_t skip, uint32_t columns)
{
    if (caret < skip || caret - skip >= columns) return ARGAND_RESULT_OK;
    const ArgandCellPoint at = {(int32_t)(QUERY_X + caret - skip), 0};
    const size_t n = argand_text_layout_cluster_count(query);
    for (size_t k = 0; k < n; ++k) {
        ArgandClusterView view;
        const ArgandResult result = argand_text_layout_cluster(query,k,&view);
        if (result != ARGAND_RESULT_OK) return result;
        if (view.position.y == 0 && view.position.x == (int32_t)caret && view.glyph.count && view.columns <= UINT8_MAX &&
            view.columns <= columns - (caret - skip))
            return argand_paint_glyph(paint,at,view.glyph,(uint8_t)view.columns,p->model.style.engaged);
    }
    return argand_paint_glyph(paint,at,(ArgandByteView){" ",1},1,p->model.style.engaged);
}

static ArgandResult paint_query(const Palette *p, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandControlStyle *style = &p->model.style;
    ArgandCellStyle prompt = style->normal;
    prompt.foreground = style->engaged.background;
    ArgandResult result = ARGAND_RESULT_OK;
    if (size.columns > 1)
        result = argand_paint_glyph(paint,(ArgandCellPoint){1,0},
                                    p->model.ascii ? (ArgandByteView){">",1} : (ArgandByteView){"\xe2\x80\xba",3},1,prompt);
    if (result != ARGAND_RESULT_OK || size.columns <= QUERY_X) return result;
    const uint32_t columns = size.columns - QUERY_X;
    const bool focused = argand_node_same(argand_tree_focus(p->node.tree), p->node);
    const ArgandByteView typed = argand_text_bytes(argand_editor_text(p->editor));
    if (!typed.count && p->model.placeholder) {
        const uint32_t room = focused ? columns - 1 : columns;
        if (room) result = argand_control_draw_label(&p->allocator,p->model.placeholder,style->width,paint,
                                                     QUERY_X + (focused ? 1u : 0u),0,room,faded(style->normal));
    }
    ArgandTextLayout *query;
    if (result != ARGAND_RESULT_OK || (result = lay_out_query(p, &query)) != ARGAND_RESULT_OK) return result;
    const uint32_t caret = caret_column(p, query), skip = query_skip(caret, columns);
    const ArgandEditorSelection selection = argand_editor_selection(p->editor);
    const size_t a = selection.anchor.offset, b = selection.active.offset;
    const Line line = {.layout=query,.text=argand_editor_text(p->editor),.hit=NULL,
                       .selected={a < b ? a : b, a < b ? b : a},.skip=skip};
    if (typed.count) result = paint_line(paint,&line,QUERY_X,0,columns,style->normal,style->focused);
    if (result == ARGAND_RESULT_OK && focused) result = paint_caret(p,paint,query,caret,skip,columns);
    argand_text_layout_destroy(query);
    return result;
}

static ArgandResult paint_command(const Palette *p, ArgandPaintContext *paint, size_t rank, uint32_t y, uint32_t columns,
                                  uint32_t mark)
{
    const PaletteModel *model = &p->model;
    const ArgandControlStyle *style = &model->style;
    const Command *command = &model->commands[model->order[rank]];
    ArgandCellStyle colors = rank == p->highlight ? style->focused : style->normal;
    ArgandCellStyle marked = colors;
    marked.foreground = style->engaged.background;
    if (command->disabled) {
        colors = faded(colors);
        marked = faded(marked);
    }
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,(int32_t)y},{columns,1}},colors.background);
    uint32_t at = 1;
    if (result == ARGAND_RESULT_OK && command->checked && at < columns)
        result = argand_mark_paint(paint,&argand_control_marks(style)->checkbox_on,at,y,columns - at,colors);
    at += mark;
    /* A space at each end, and the shortcut's two spaces and columns kept clear of the path. */
    const uint64_t tail = 1u + (command->shortcut ? 2u + (uint64_t)command->shortcut_columns : 0u);
    const Line line = {.layout=command->layout,.text=command->path,.hit=model->hit + command->hits,.selected={0,0},.skip=0};
    if (result == ARGAND_RESULT_OK && at < columns && columns - at > tail)
        result = paint_line(paint,&line,at,y,(uint32_t)(columns - at - tail),colors,marked);
    if (result == ARGAND_RESULT_OK && command->shortcut && (uint64_t)columns > at + tail)
        result = argand_control_draw_label(&p->allocator,command->shortcut,style->width,paint,
                                           columns - 1 - command->shortcut_columns,y,command->shortcut_columns,
                                           faded(colors));
    return result;
}

static ArgandResult paint_palette(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Palette *p = value;
    if (!size.columns || !size.rows) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &p->model.style;
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},size},style->normal.background);
    if (result == ARGAND_RESULT_OK) result = paint_query(p,paint,size);
    if (size.rows >= 3) {
        const ArgandBorderGlyphs g = argand_border_glyphs(p->model.ascii ? ARGAND_BORDER_ASCII : ARGAND_BORDER_SQUARE);
        for (uint32_t x = 0; x < size.columns && result == ARGAND_RESULT_OK; ++x)
            result = argand_paint_glyph(paint,(ArgandCellPoint){(int32_t)x,1},
                                        (ArgandByteView){.data=g.horizontal.utf8,.count=g.horizontal.length},1,
                                        faded(style->normal));
    }
    /* The mark's columns are kept only when a command shown carries it. */
    const size_t shown = rows_shown(size), first = first_shown(p, shown);
    uint32_t mark = 0;
    for (size_t y = 0; y < shown && first + y < p->matches; ++y)
        if (p->model.commands[p->model.order[first + y]].checked) mark = p->model.mark;
    for (size_t y = 0; y < shown && first + y < p->matches && result == ARGAND_RESULT_OK; ++y)
        result = paint_command(p,paint,first + y,list_top(size) + (uint32_t)y,size.columns,mark);
    return result;
}

/* ---- input ---- */

static void highlight_at(Palette *p, size_t rank, ArgandEventReply *reply)
{
    if (rank == p->highlight) return;
    p->highlight = rank;
    p->first = first_shown(p, rows_shown(node_size(p)));
    raise_to(reply, ARGAND_INVALIDATE_PAINT);
}

/* Move the highlight by some rows, over the commands that cannot be chosen. */
static void step(Palette *p, size_t by, bool forward, ArgandEventReply *reply)
{
    const size_t from = p->highlight;
    if (from == NONE) return;
    const size_t target = forward ? (by >= p->matches - from ? p->matches - 1 : from + by) : (by > from ? 0 : from - by);
    size_t rank = enabled_from(p, target, forward);
    if (rank == NONE) rank = enabled_from(p, target, !forward);
    if (rank != NONE) highlight_at(p, rank, reply);
}

static ArgandResult choose(Palette *p, size_t rank, ArgandEventContext *context)
{
    const Command *command = &p->model.commands[p->model.order[rank]];
    unsigned char payload[16];
    const uint64_t id = command->id, index = command->item;
    for (int i = 0; i < 8; ++i) {
        payload[i] = (unsigned char)(id >> (8*i));
        payload[8+i] = (unsigned char)(index >> (8*i));
    }
    return argand_event_emit(context,ARGAND_INTENT_MENU,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
}

/* Text, pastes and the editor's keys; a change to the query matches it again. */
static ArgandResult edit(Palette *p, const ArgandEvent *event, ArgandEventReply *reply)
{
    const uint64_t before = argand_editor_change_serial(p->editor);
    bool handled = false;
    const ArgandResult result = argand_editor_input(p->editor,event,argand_editor_stock_keys(),&handled);
    if (result == ARGAND_RESULT_UNSUPPORTED_CAPABILITY || result == ARGAND_RESULT_INVALID_ARGUMENT) return ARGAND_RESULT_OK;
    if (result != ARGAND_RESULT_OK || !handled) return result;
    reply->consume = true;
    if (before != argand_editor_change_serial(p->editor)) settle(p, match_into(p, &p->model));
    raise_to(reply, ARGAND_INVALIDATE_PAINT);
    return ARGAND_RESULT_OK;
}

static ArgandResult key_palette(Palette *p, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const size_t page = rows_shown(node_size(p));
    switch (argand_control_key(event, true)) {
    case ARGAND_KEY_UP: step(p, 1, false, reply); break;
    case ARGAND_KEY_DOWN: step(p, 1, true, reply); break;
    case ARGAND_KEY_PAGE_UP: step(p, page ? page : 1, false, reply); break;
    case ARGAND_KEY_PAGE_DOWN: step(p, page ? page : 1, true, reply); break;
    case ARGAND_KEY_ENTER:
        reply->consume = true;
        return argand_control_key(event, false) == ARGAND_KEY_ENTER && p->highlight != NONE ?
            choose(p, p->highlight, context) : ARGAND_RESULT_OK;
    case ARGAND_KEY_ESCAPE: return ARGAND_RESULT_OK;
    default: return edit(p, event, reply);
    }
    reply->consume = true;
    return ARGAND_RESULT_OK;
}

/* The rank of the match on a row of the node, NONE when the row holds none. */
static size_t rank_at(const Palette *p, ArgandCellSize size, ArgandCellPoint at)
{
    if (at.x < 0 || (uint32_t)at.x >= size.columns || at.y < (int32_t)list_top(size) || (uint32_t)at.y >= size.rows)
        return NONE;
    const size_t rank = first_shown(p, rows_shown(size)) + (size_t)((uint32_t)at.y - list_top(size));
    return rank < p->matches ? rank : NONE;
}

static ArgandResult pointer_palette(Palette *p, ArgandEventContext *context, const ArgandEvent *event,
                                    ArgandEventReply *reply)
{
    ArgandCellPoint at;
    if (!argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const ArgandCellSize size = node_size(p);
    const size_t rank = rank_at(p, size, at);
    const bool usable = rank != NONE && !p->model.commands[p->model.order[rank]].disabled;
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) {
        if (usable) highlight_at(p, rank, reply);
        return ARGAND_RESULT_OK;
    }
    if (!(event->data.pointer.button & ARGAND_BUTTON_PRIMARY) || at.x < 0 || at.y < 0 ||
        (uint32_t)at.x >= size.columns || (uint32_t)at.y >= size.rows)
        return ARGAND_RESULT_OK;
    reply->consume = true;
    if (p->node.tree->nodes[p->node.slot].options.focusable && !argand_node_same(argand_tree_focus(p->node.tree), p->node))
        reply->focus = true;
    if (at.y == 0) {
        if ((uint32_t)at.x < QUERY_X) return ARGAND_RESULT_OK;
        ArgandTextLayout *query;
        ArgandResult result = lay_out_query(p, &query);
        if (result != ARGAND_RESULT_OK) return result;
        const uint32_t skip = query_skip(caret_column(p, query), size.columns - QUERY_X);
        const ArgandCellPoint cell = {(int32_t)((uint32_t)at.x - QUERY_X + skip), 0};
        result = argand_editor_select_at(p->editor,query,cell,(event->data.pointer.modifiers & ARGAND_MOD_SHIFT) != 0);
        argand_text_layout_destroy(query);
        if (result == ARGAND_RESULT_OK) raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return result;
    }
    if (!usable) return ARGAND_RESULT_OK;
    highlight_at(p, rank, reply);
    return choose(p, rank, context);
}

static ArgandResult event_palette(void *value, ArgandEventContext *context, const ArgandEvent *event,
                                  ArgandEventReply *reply)
{
    Palette *p = value;
    if (argand_event_phase(context) != ARGAND_EVENT_TARGET) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_palette(p, context, event, reply);
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        return edit(p, event, reply);
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE:
        return pointer_palette(p, context, event, reply);
    case ARGAND_EVENT_FOCUS_GAIN: case ARGAND_EVENT_FOCUS_LOSS:
        raise_to(reply, ARGAND_INVALIDATE_PAINT);
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_palette(void *value)
{
    Palette *p = value;
    const ArgandAllocator allocator = p->allocator;
    dispose_model(&allocator, &p->model);
    if (p->editor) argand_editor_destroy(p->editor);
    argand_release(&allocator,p,sizeof(*p),ARGAND_ALIGNMENT(Palette));
}

static ArgandResult describe_palette(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Palette *p = value;
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_TEXT_FIELD,.name=argand_reading_of(p->model.placeholder),
        .value=argand_reading_of(argand_editor_text(p->editor)),.bounds={{0,0},{size.columns,1}}});
    argand_reading_in(context);
    const size_t shown = rows_shown(size), first = first_shown(p, shown);
    for (size_t y = 0; y < shown && first + y < p->matches && result == ARGAND_RESULT_OK; ++y) {
        const Command *command = &p->model.commands[p->model.order[first + y]];
        result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_LIST_ITEM,.name=argand_reading_of(command->path),
            .value=argand_reading_of(command->shortcut),.bounds={{0,(int32_t)(list_top(size) + y)},{size.columns,1}},
            .state=(first + y == p->highlight ? ARGAND_READING_HIGHLIGHTED : 0) | (command->disabled ? ARGAND_READING_DISABLED : 0) |
                   (command->checked ? ARGAND_READING_CHECKED : 0),
            .place=first + y + 1,.places=p->matches});
    }
    argand_reading_out(context);
    return result;
}

static const ArgandComponentOps palette_ops = {.measure=measure_palette,.layout=argand_control_leaf,.update=NULL,
                                               .paint=paint_palette,.event=event_palette,.dispose=dispose_palette};

ArgandResult argand_palette_command_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                          const ArgandPaletteCommandOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    if (!options) return ARGAND_RESULT_INVALID_ARGUMENT;
    /* Allocations made outside callbacks are marked busy, as the other stock parts do. */
    tree->busy = true;
    Palette *p = argand_allocate(&tree->allocator,sizeof(*p),ARGAND_ALIGNMENT(Palette));
    if (!p) {
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *p = (Palette){.allocator=tree->allocator,.highlight=NONE};
    result = new_model(&p->allocator, options, &p->model);
    if (result == ARGAND_RESULT_OK) {
        const ArgandEditorOptions one_line = {.lines=ARGAND_EDITOR_SINGLE_LINE,.read_only=false};
        result = argand_editor_create(argand_control_allocator(&p->allocator),(ArgandByteView){0},&one_line,&p->editor);
    }
    if (result == ARGAND_RESULT_OK) settle(p, match_into(p, &p->model));
    tree->busy = false;
    ArgandNodeId node;
    if (result == ARGAND_RESULT_OK) result = argand_tree_mount(tree,parent,&palette_ops,p,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_palette(p);
        tree->busy = false;
        return result;
    }
    p->node = node;
    argand_tree_describes(tree,node,describe_palette);
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_palette(const ArgandTree *tree, ArgandNodeId node, Palette **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&palette_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

static ArgandResult palette_for_change(ArgandTree *tree, ArgandNodeId node, Palette **out)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    return get_palette(tree, node, out);
}

ArgandResult argand_palette_command_configure(ArgandTree *tree, ArgandNodeId node, const ArgandPaletteCommandOptions *options)
{
    Palette *p;
    ArgandResult result = palette_for_change(tree, node, &p);
    if (result != ARGAND_RESULT_OK) return result;
    PaletteModel model;
    tree->busy = true;
    result = new_model(&p->allocator, options, &model);
    if (result == ARGAND_RESULT_OK) {
        const size_t found = match_into(p, &model);
        dispose_model(&p->allocator, &p->model);
        p->model = model;
        settle(p, found);
    }
    tree->busy = false;
    return result == ARGAND_RESULT_OK ? argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT) : result;
}

ArgandResult argand_palette_command_set_query(ArgandTree *tree, ArgandNodeId node, ArgandByteView query)
{
    Palette *p;
    ArgandResult result = palette_for_change(tree, node, &p);
    if (result != ARGAND_RESULT_OK) return result;
    if (query.count && !query.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    tree->busy = true;
    const ArgandEditorSelection held = argand_editor_selection(p->editor);
    const size_t length = argand_text_bytes(argand_editor_text(p->editor)).count;
    result = argand_editor_set_selection(p->editor,(ArgandEditorSelection){.anchor={.offset=0},.active={.offset=length}});
    if (result == ARGAND_RESULT_OK) result = argand_editor_replace_selection(p->editor, query);
    if (result == ARGAND_RESULT_OK) settle(p, match_into(p, &p->model));
    else (void)argand_editor_set_selection(p->editor, held);
    tree->busy = false;
    return result == ARGAND_RESULT_OK ? argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT) : result;
}

ArgandResult argand_palette_command_query(const ArgandTree *tree, ArgandNodeId node, ArgandByteView *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Palette *p;
    const ArgandResult result = get_palette(tree,node,&p);
    if (result == ARGAND_RESULT_OK) *out = argand_text_bytes(argand_editor_text(p->editor));
    return result;
}

ArgandResult argand_palette_command_get(const ArgandTree *tree, ArgandNodeId node, ArgandPaletteCommandState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Palette *p;
    const ArgandResult result = get_palette(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandPaletteCommandState){.commands=p->model.count,.matches=p->matches,
        .highlighted=p->highlight == NONE ? ARGAND_MENU_NONE : p->model.commands[p->model.order[p->highlight]].item};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_palette_command_match(const ArgandTree *tree, ArgandNodeId node, size_t rank, size_t *item)
{
    if (!tree || !item) return ARGAND_RESULT_INVALID_ARGUMENT;
    Palette *p;
    const ArgandResult result = get_palette(tree,node,&p);
    if (result != ARGAND_RESULT_OK) return result;
    if (rank >= p->matches) return ARGAND_RESULT_OUT_OF_RANGE;
    *item = p->model.commands[p->model.order[rank]].item;
    return ARGAND_RESULT_OK;
}
