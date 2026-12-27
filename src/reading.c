#include "reading_internal.h"

#include "heap_internal.h"

#include <stdint.h>
#include <string.h>

/* An item and where its strings lie in the reading's text. */
typedef struct Told {
    ArgandReadingItem item;    /* name.data and value.data are not set: the text still moves. */
    size_t name_at, value_at;
} Told;

struct ArgandReading {
    ArgandAllocator allocator;
    Told *items;
    size_t count, capacity;
    char *text;
    size_t text_count, text_capacity;
};

typedef struct Reader {
    const ArgandTree *tree;
    const ArgandSnapshot *snapshot;
    ArgandReading *reading;
    ArgandReadingOptions options;
    ArgandNodeId front;
    uint32_t *order;           /* When a slot is painted, counted from 1; 0 for one that is not. */
    bool *told;                /* The slots that have had their turn. */
    char *shown;               /* The answer of argand_reading_shown. */
    size_t shown_capacity;
} Reader;

struct ReadingContext {
    Reader *reader;
    uint32_t slot, level;
    uint32_t inside;           /* How many argand_reading_in are open, */
    uint64_t counted;          /* and which of them stand in an item that is in the list. */
    size_t parts;
    bool listed;               /* The last part is in the list. */
    bool whole, behind;
};

static ArgandResult tell(Reader *reader, uint32_t slot, uint32_t level);

/* ---- what is on the screen ---- */

static const ArgandPlacement *placement(const Reader *reader, uint32_t slot)
{
    return &reader->snapshot->placements[slot];
}

static bool within(const ArgandTree *tree, uint32_t slot, uint32_t root)
{
    for (; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        if (slot == root) return true;
    return false;
}

/* Whether something painted after the node, that is not a part of it, has this cell. */
static bool covered(const Reader *reader, uint32_t slot, ArgandCellPoint at)
{
    ArgandCellView cell;
    if (argand_frame_cell(reader->snapshot->frame, at, &cell) != ARGAND_RESULT_OK || !cell.owner) return false;
    const uint32_t owner = (uint32_t)cell.owner;
    if (owner == slot || owner >= reader->snapshot->slots || reader->order[owner] <= reader->order[slot]) return false;
    return !within(reader->tree, owner, slot);
}

/* What can be seen of a part of a node, in cells of the screen: without columns when nothing can. */
static ArgandCellRect seen(const Reader *reader, uint32_t slot, ArgandCellRect local)
{
    const ArgandSurfaceView *surface = &placement(reader, slot)->surface;
    const ArgandCellRect clip = surface->clip;
    const ArgandCellSize frame = argand_frame_size(reader->snapshot->frame);
    int64_t left = clip.origin.x, top = clip.origin.y;
    int64_t right = left + clip.size.columns, bottom = top + clip.size.rows;
    if (local.size.columns && local.size.rows) {
        const int64_t x = (int64_t)surface->bounds.origin.x + local.origin.x, y = (int64_t)surface->bounds.origin.y + local.origin.y;
        if (x > left) left = x;
        if (y > top) top = y;
        if (x + local.size.columns < right) right = x + local.size.columns;
        if (y + local.size.rows < bottom) bottom = y + local.size.rows;
    }
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > frame.columns) right = frame.columns;
    if (bottom > frame.rows) bottom = frame.rows;
    if (left >= right || top >= bottom) return (ArgandCellRect){0};
    for (int64_t y = top; y < bottom; ++y)
        for (int64_t x = left; x < right; ++x)
            if (!covered(reader, slot, (ArgandCellPoint){(int32_t)x, (int32_t)y}))
                return (ArgandCellRect){{(int32_t)left, (int32_t)top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
    return (ArgandCellRect){0};
}

/* ---- what a component tells ---- */

static bool room(const ArgandAllocator *allocator, void **block, size_t *capacity, size_t needed, size_t each)
{
    if (needed <= *capacity) return true;
    size_t next = *capacity ? *capacity : 16;
    while (next < needed) {
        if (next > SIZE_MAX / 2) return false;
        next *= 2;
    }
    if (next > SIZE_MAX / each) return false;
    void *moved = argand_heap_resize(allocator, *block, next * each);
    if (!moved) return false;
    *block = moved;
    *capacity = next;
    return true;
}

static bool keep(ArgandReading *reading, ArgandByteView words, size_t *at)
{
    *at = reading->text_count;
    if (!words.count) return true;
    if (words.count > SIZE_MAX - reading->text_count) return false;
    void *text = reading->text;
    if (!room(&reading->allocator, &text, &reading->text_capacity, reading->text_count + words.count, 1)) return false;
    reading->text = text;
    memcpy(reading->text + reading->text_count, words.data, words.count);
    reading->text_count += words.count;
    return true;
}

static ArgandByteView trimmed(ArgandByteView words)
{
    while (words.count && *words.data == ' ') ++words.data, --words.count;
    while (words.count && words.data[words.count - 1] == ' ') --words.count;
    return words;
}

ArgandResult argand_reading_say(ReadingContext *context, const ReadingPart *part)
{
    Reader *reader = context->reader;
    ArgandReading *reading = reader->reading;
    const ArgandNode *node = &reader->tree->nodes[context->slot];
    const bool first = !context->parts++;
    context->listed = false;
    if (context->behind && reader->options.front_only) return ARGAND_RESULT_OK;
    const ArgandCellRect bounds = seen(reader, context->slot, part->bounds);
    if (!bounds.size.columns) return ARGAND_RESULT_OK;
    Told told = {.item = {.node = argand_node_ref(reader->tree, context->slot), .role = part->role, .state = part->state,
                          .level = context->level, .bounds = bounds, .place = part->place, .places = part->places}};
    if (first && argand_node_same(told.item.node, reader->tree->focus)) told.item.state |= ARGAND_READING_FOCUSED;
    if (!placement(reader, context->slot)->enabled) told.item.state |= ARGAND_READING_DISABLED;
    if (context->behind) told.item.state |= ARGAND_READING_BEHIND;
    told.item.name = first && node->name ? (ArgandByteView){node->name, argand_heap_size(node->name)} : part->name;
    told.item.value = part->value;
    if (part->role != ARGAND_ROLE_TEXT) told.item.name = trimmed(told.item.name);   /* " NOTES " in a frame is a title with air. */
    void *items = reading->items;
    if (!room(&reading->allocator, &items, &reading->capacity, reading->count + 1, sizeof *reading->items))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    reading->items = items;
    if (!keep(reading, told.item.name, &told.name_at) || !keep(reading, told.item.value, &told.value_at))
        return ARGAND_RESULT_ALLOCATION_FAILED;
    reading->items[reading->count++] = told;
    context->listed = true;
    return ARGAND_RESULT_OK;
}

void argand_reading_in(ReadingContext *context)
{
    context->counted = context->counted << 1 | context->listed;
    context->level += context->listed;
    ++context->inside;
}

void argand_reading_out(ReadingContext *context)
{
    if (!context->inside) return;
    context->level -= (uint32_t)(context->counted & 1);
    context->counted >>= 1;
    --context->inside;
}

ArgandResult argand_reading_child(ReadingContext *context, ArgandNodeId child)
{
    return tell(context->reader, child.slot, context->level);
}

ArgandNodeId argand_reading_next(const ReadingContext *context, ArgandNodeId previous)
{
    const ArgandTree *tree = context->reader->tree;
    return argand_node_ref(tree, argand_node_null(previous) ? tree->nodes[context->slot].first : tree->nodes[previous.slot].next);
}

void argand_reading_whole(ReadingContext *context) { context->whole = true; }

const void *argand_reading_paint_data(const ReadingContext *context)
{
    return placement(context->reader, context->slot)->paint_data;
}

/* What draws a line, a bar, a picture or a mark, and says nothing when it is read. */
static bool drawn(uint32_t scalar)
{
    return (scalar >= 0x2500 && scalar <= 0x25FF) || (scalar >= 0x2800 && scalar <= 0x28FF) ||   /* Lines, blocks, shapes; braille. */
           (scalar >= 0x239B && scalar <= 0x23BD) ||                                             /* Pieces of brackets, scan lines. */
           (scalar >= 0xE000 && scalar <= 0xF8FF) || (scalar >= 0x1CC00 && scalar <= 0x1CEBF) ||
           (scalar >= 0x1FB00 && scalar <= 0x1FBFF);
}

/* A line of nothing but the characters that lines are drawn with where there are no others. */
static bool ruled(ArgandByteView line)
{
    for (size_t i = 0; i < line.count; ++i)
        if (!strchr("+-=|_ ", line.data[i])) return false;
    return true;
}

ArgandResult argand_reading_shown(ReadingContext *context, ArgandCellRect bounds, ArgandByteView *out)
{
    Reader *reader = context->reader;
    const ArgandCellRect rect = seen(reader, context->slot, bounds);
    const ArgandOwnerToken owner = argand_node_owner(argand_node_ref(reader->tree, context->slot));
    size_t count = 0;
    void *shown = reader->shown;
    for (uint32_t row = 0; row < rect.size.rows; ++row) {
        const size_t line = count;
        bool gap = false;
        for (uint32_t column = 0; column < rect.size.columns; ++column) {
            const ArgandCellPoint at = {rect.origin.x + (int32_t)column, rect.origin.y + (int32_t)row};
            ArgandCellView cell;
            const ArgandResult result = argand_frame_cell(reader->snapshot->frame, at, &cell);
            if (result != ARGAND_RESULT_OK) return result;
            size_t offset = 0;
            uint32_t scalar = ' ';
            if (cell.owner == owner && cell.glyph.count && argand_utf8_decode(cell.glyph, &offset, &scalar) != ARGAND_RESULT_OK)
                scalar = ' ';
            if (scalar == ' ' || drawn(scalar)) {
                gap = true;
                continue;
            }
            if (cell.lead.x != at.x) continue;
            if (!room(&reader->reading->allocator, &shown, &reader->shown_capacity, count + cell.glyph.count + 2, 1))
                return ARGAND_RESULT_ALLOCATION_FAILED;
            reader->shown = shown;
            if (gap && count > line) reader->shown[count++] = ' ';
            gap = false;
            memcpy(reader->shown + count, cell.glyph.data, cell.glyph.count);
            count += cell.glyph.count;
        }
        if (count == line) continue;
        if (ruled((ArgandByteView){reader->shown + line, count - line})) count = line;
        else reader->shown[count++] = '\n';
    }
    *out = (ArgandByteView){reader->shown, count ? count - 1 : 0};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_reading_words(ReadingContext *context, ArgandRole role, uint32_t state, const ArgandText *text)
{
    const ArgandSurfaceView *surface = &placement(context->reader, context->slot)->surface;
    ReadingPart part = {.role = role, .state = state, .name = argand_reading_of(text)};
    if (surface->clip.size.rows < surface->bounds.size.rows) {
        const ArgandResult result = argand_reading_shown(context, (ArgandCellRect){0}, &part.name);
        if (result != ARGAND_RESULT_OK) return result;
    }
    if (!part.name.count) return ARGAND_RESULT_OK;
    return argand_reading_say(context, &part);
}

ReadingPart argand_reading_document(const ArgandEditor *editor)
{
    if (argand_editor_private(editor)) return (ReadingPart){.role = ARGAND_ROLE_TEXT_FIELD, .state = ARGAND_READING_SECRET};
    return (ReadingPart){.role = ARGAND_ROLE_TEXT_FIELD, .value = argand_reading_of(argand_editor_text(editor))};
}

ArgandByteView argand_reading_number(uint64_t number, char out[20])
{
    size_t count = 1;
    for (uint64_t rest = number; rest /= 10;) ++count;
    for (size_t at = count; at; number /= 10) out[--at] = (char)('0' + number % 10);
    return (ArgandByteView){out, count};
}

ArgandByteView argand_reading_percent(uint64_t value, uint64_t total, char out[8])
{
    if (value > total) value = total;
    while (total > UINT64_MAX / 100) {
        total >>= 1;
        value >>= 1;
    }
    char digits[20];
    size_t written = argand_reading_number(total ? value * 100 / total : 0, digits).count;
    memcpy(out, digits, written);
    out[written++] = ' ';
    out[written++] = '%';
    return (ArgandByteView){out, written};
}

ArgandResult argand_reading_drawing(const void *state, ReadingContext *context, ArgandCellSize assigned)
{
    (void)state, (void)assigned;
    return argand_reading_say(context, &(ReadingPart){.role = ARGAND_ROLE_IMAGE});
}

ArgandResult argand_reading_holder(const void *state, ReadingContext *context, ArgandCellSize assigned)
{
    (void)state, (void)context, (void)assigned;
    return ARGAND_RESULT_OK;
}

/* A component that does not tell: the words it painted. */
static ArgandResult painted(ReadingContext *context)
{
    if (context->reader->tree->nodes[context->slot].name) return ARGAND_RESULT_OK;
    ReadingPart part = {.role = ARGAND_ROLE_TEXT};
    const ArgandResult result = argand_reading_shown(context, (ArgandCellRect){0}, &part.name);
    return result == ARGAND_RESULT_OK && part.name.count ? argand_reading_say(context, &part) : result;
}

/* ---- the walk ---- */

static ArgandResult tell(Reader *reader, uint32_t slot, uint32_t level)
{
    const ArgandTree *tree = reader->tree;
    if (slot >= reader->snapshot->slots || reader->told[slot]) return ARGAND_RESULT_OK;
    reader->told[slot] = true;
    const ArgandNodeId id = argand_node_ref(tree, slot);
    if (!argand_tree_placement(tree, id)) return ARGAND_RESULT_OK;   /* Mounted since, or not placed; so is what is in it. */
    const ArgandNode *node = &tree->nodes[slot];
    const bool front = argand_node_null(reader->front) || within(tree, slot, reader->front.slot) ||
                       within(tree, reader->front.slot, slot);
    ReadingContext context = {.reader = reader, .slot = slot, .level = level, .behind = !front};
    ArgandResult result = node->describe ? node->describe(node->state, &context, placement(reader, slot)->surface.bounds.size) :
                                           painted(&context);
    if (result == ARGAND_RESULT_OK && !context.parts && node->name) {
        result = argand_reading_say(&context, &(ReadingPart){.role = node->first == ARGAND_NO_SLOT ? ARGAND_ROLE_IMAGE : ARGAND_ROLE_GROUP});
        argand_reading_in(&context);
    }
    if (context.whole) return result;
    for (uint32_t child = node->first; result == ARGAND_RESULT_OK && child != ARGAND_NO_SLOT; child = tree->nodes[child].next)
        result = tell(reader, child, context.level);
    return result;
}

ArgandResult argand_tree_read(const ArgandTree *tree, const ArgandReadingOptions *options, ArgandReading **out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandSnapshot *snapshot = &tree->committed;
    if (tree->busy || !snapshot->frame) return ARGAND_RESULT_WRONG_PHASE;
    ArgandReading *reading = argand_heap_zalloc(&tree->allocator, sizeof *reading);
    if (!reading) return ARGAND_RESULT_ALLOCATION_FAILED;
    reading->allocator = tree->allocator;
    Reader reader = {.tree = tree, .snapshot = snapshot, .reading = reading, .front = argand_tree_front(tree)};
    if (options) reader.options = *options;
    ArgandResult result = ARGAND_RESULT_OK;
    if (snapshot->count && tree->root != ARGAND_NO_SLOT) {
        reader.order = snapshot->slots > SIZE_MAX / sizeof *reader.order ? NULL :
                       argand_heap_zalloc(&tree->allocator, snapshot->slots * sizeof *reader.order);
        reader.told = argand_heap_zalloc(&tree->allocator, snapshot->slots * sizeof *reader.told);
        if (reader.order && reader.told) {
            for (size_t i = 0; i < snapshot->count; ++i) reader.order[snapshot->order[i].slot] = (uint32_t)i + 1;
            result = tell(&reader, tree->root, 0);
        } else result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    argand_heap_free(&tree->allocator, reader.order);
    argand_heap_free(&tree->allocator, reader.told);
    argand_heap_free(&tree->allocator, reader.shown);
    if (result == ARGAND_RESULT_OK) *out = reading;
    else argand_reading_destroy(reading);
    return result;
}

/* ---- the reading ---- */

size_t argand_reading_count(const ArgandReading *reading) { return reading ? reading->count : 0; }

ArgandResult argand_reading_item(const ArgandReading *reading, size_t index, ArgandReadingItem *out)
{
    if (!reading || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (index >= reading->count) return ARGAND_RESULT_OUT_OF_RANGE;
    const Told *told = &reading->items[index];
    *out = told->item;
    out->name.data = out->name.count ? reading->text + told->name_at : NULL;
    out->value.data = out->value.count ? reading->text + told->value_at : NULL;
    return ARGAND_RESULT_OK;
}

void argand_reading_destroy(ArgandReading *reading)
{
    if (!reading) return;
    const ArgandAllocator allocator = reading->allocator;
    argand_heap_free(&allocator, reading->items);
    argand_heap_free(&allocator, reading->text);
    argand_heap_free(&allocator, reading);
}

static const char *const role_names[] = {
    [ARGAND_ROLE_TEXT] = "text", [ARGAND_ROLE_GROUP] = "group", [ARGAND_ROLE_IMAGE] = "image", [ARGAND_ROLE_LINK] = "link",
    [ARGAND_ROLE_BUTTON] = "button", [ARGAND_ROLE_CHECKBOX] = "checkbox", [ARGAND_ROLE_LIST] = "list",
    [ARGAND_ROLE_LIST_ITEM] = "list item", [ARGAND_ROLE_RADIO_GROUP] = "radio group", [ARGAND_ROLE_RADIO] = "radio",
    [ARGAND_ROLE_SELECT] = "select", [ARGAND_ROLE_TAB_LIST] = "tab list", [ARGAND_ROLE_TAB] = "tab",
    [ARGAND_ROLE_MENU_BAR] = "menu bar", [ARGAND_ROLE_MENU] = "menu", [ARGAND_ROLE_MENU_ITEM] = "menu item",
    [ARGAND_ROLE_SLIDER] = "slider", [ARGAND_ROLE_PROGRESS] = "progress", [ARGAND_ROLE_SCROLLBAR] = "scrollbar",
    [ARGAND_ROLE_TEXT_FIELD] = "text field", [ARGAND_ROLE_TABLE] = "table", [ARGAND_ROLE_COLUMN_HEADER] = "column header",
    [ARGAND_ROLE_ROW] = "row", [ARGAND_ROLE_CELL] = "cell", [ARGAND_ROLE_FORM] = "form", [ARGAND_ROLE_DIALOG] = "dialog",
    [ARGAND_ROLE_WINDOW] = "window", [ARGAND_ROLE_ALERT] = "alert", [ARGAND_ROLE_STATUS] = "status",
    [ARGAND_ROLE_TOOLTIP] = "tooltip", [ARGAND_ROLE_SECTION] = "section", [ARGAND_ROLE_TERMINAL] = "terminal", [ARGAND_ROLE_HEADING] = "heading",
};

const char *argand_role_name(ArgandRole role)
{
    return (size_t)role < sizeof role_names / sizeof *role_names ? role_names[role] : NULL;
}

/* Text that is counted, and written as far as there is room. */
typedef struct Writer { char *out; size_t capacity, count; } Writer;

static void put(Writer *writer, const char *bytes, size_t count)
{
    for (size_t i = 0; i < count; ++i, ++writer->count)
        if (writer->count < writer->capacity) writer->out[writer->count] = bytes[i];
}

static void put_text(Writer *writer, const char *text) { put(writer, text, strlen(text)); }

static void put_number(Writer *writer, size_t number)
{
    char digits[20];
    put(writer, digits, argand_reading_number(number, digits).count);
}

static void put_quoted(Writer *writer, ArgandByteView words)
{
    static const char hex[] = "0123456789abcdef";
    put(writer, "\"", 1);
    for (size_t i = 0; i < words.count; ++i) {
        const unsigned char byte = (unsigned char)words.data[i];
        if (byte == '\n') put(writer, "\\n", 2);
        else if (byte == '\t') put(writer, "\\t", 2);
        else if (byte < 0x20 || byte == 0x7F) put(writer, (const char[]){'\\', 'u', '0', '0', hex[byte >> 4], hex[byte & 15]}, 6);
        else {
            if (byte == '"' || byte == '\\') put(writer, "\\", 1);
            put(writer, words.data + i, 1);
        }
    }
    put(writer, "\"", 1);
}

ArgandResult argand_reading_text(const ArgandReading *reading, char *out, size_t capacity, size_t *required)
{
    static const char *const states[] = {"focused", "disabled", "selected", "checked", "expanded", "collapsed", "highlighted",
                                         "secret", "invalid", "busy", "behind", "ascending", "descending"};
    if (!reading || (capacity && !out)) return ARGAND_RESULT_INVALID_ARGUMENT;
    Writer writer = {0};
    for (int pass = 0; pass < 2; ++pass) {   /* The first one only counts. */
        writer.count = 0;
        for (size_t i = 0; i < reading->count; ++i) {
            ArgandReadingItem item;
            const ArgandResult result = argand_reading_item(reading, i, &item);
            if (result != ARGAND_RESULT_OK) return result;
            for (uint32_t level = 0; level < item.level; ++level) put(&writer, "  ", 2);
            put_text(&writer, role_names[item.role]);
            if (item.name.count) {
                put(&writer, " ", 1);
                put_quoted(&writer, item.name);
            }
            if (item.value.count) {
                put(&writer, " = ", 3);
                put_quoted(&writer, item.value);
            }
            for (size_t bit = 0; bit < sizeof states / sizeof *states; ++bit) {
                if (!(item.state & 1u << bit)) continue;
                put(&writer, ", ", 2);
                put_text(&writer, states[bit]);
            }
            if (item.places) {
                put(&writer, ", ", 2);
                put_number(&writer, item.place);
                put(&writer, " of ", 4);
                put_number(&writer, item.places);
            }
            put(&writer, "\n", 1);
        }
        if (required) *required = writer.count;
        if (writer.count > capacity) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
        writer.out = out;
        writer.capacity = capacity;
    }
    return ARGAND_RESULT_OK;
}

/* ---- names that a program gives ---- */

ArgandResult argand_tree_set_name(ArgandTree *tree, ArgandNodeId id, ArgandByteView name)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    size_t scalars;
    if ((name.count && !name.data) || argand_utf8_validate(name, &scalars) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    char *copy = NULL;
    if (name.count) {
        copy = argand_heap_alloc(&tree->allocator, name.count);
        if (!copy) return ARGAND_RESULT_ALLOCATION_FAILED;
        memcpy(copy, name.data, name.count);
    }
    argand_heap_free(&tree->allocator, tree->nodes[id.slot].name);
    tree->nodes[id.slot].name = copy;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_tree_name(const ArgandTree *tree, ArgandNodeId id, ArgandByteView *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandResult result = argand_node_validate(tree, id);
    if (result != ARGAND_RESULT_OK) return result;
    const char *name = tree->nodes[id.slot].name;
    *out = name ? (ArgandByteView){name, argand_heap_size(name)} : (ArgandByteView){0};
    return ARGAND_RESULT_OK;
}
