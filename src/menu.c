#include <argand/menu.h>
#include <argand/placement.h>
#include <argand/skin.h>

#include "allocator.h"
#include "controls_internal.h"
#include "reading_internal.h"

/* The parent of an item on the bar. */
#define MENU_TOP SIZE_MAX

typedef struct MenuItem {
    ArgandText *label, *shortcut;
    size_t parent, children;
    uint64_t id;
    uint32_t flags, label_columns, shortcut_columns, letter;
} MenuItem;

typedef struct MenuModel {
    MenuItem *items;
    size_t count, levels, top;  /* levels: the most lists open at once; top: items on the bar */
    ArgandControlStyle style;
    bool hide_bar, ascii;
} MenuModel;

typedef struct Menu {
    ArgandAllocator allocator;
    ArgandNodeId node;
    MenuModel model;
    ArgandNodeId *lists;  /* model.levels list nodes, one per depth */
    size_t *path;         /* model.levels entries: the highlighted item of each open list */
    size_t open, bar;     /* lists open; the bar item whose list is first, or that is highlighted */
    bool active, at_pointer;
    ArgandCellPoint point;
} Menu;

typedef struct MenuList {
    ArgandAllocator allocator;
    ArgandNodeId menu;
    size_t level;
} MenuList;

ARGAND_DECLARE_ALIGNMENT(MenuItem);
ARGAND_DECLARE_ALIGNMENT(Menu);
ARGAND_DECLARE_ALIGNMENT(MenuList);
ARGAND_DECLARE_ALIGNMENT(ArgandNodeId);
ARGAND_DECLARE_ALIGNMENT(size_t);

static const ArgandComponentOps menu_ops, list_ops;

/* ---- the model ---- */

static void dispose_model(const ArgandAllocator *allocator, MenuModel model)
{
    if (!model.items) return;
    for (size_t i = 0; i < model.count; ++i) {
        argand_text_destroy(model.items[i].label);
        argand_text_destroy(model.items[i].shortcut);
    }
    argand_release(allocator,model.items,model.count*sizeof(MenuItem),ARGAND_ALIGNMENT(MenuItem));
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
    result = argand_control_text_layout(allocator,*text,width,ARGAND_WRAP_NONE,
                                        (ArgandConstraints){.rows={.min=0,.max=1,.bounded=true}},false,&layout);
    if (result != ARGAND_RESULT_OK) return result;
    *columns = argand_text_layout_size(layout).columns;
    argand_text_layout_destroy(layout);
    return ARGAND_RESULT_OK;
}

static ArgandResult copy_model(const ArgandAllocator *allocator, const ArgandMenuOptions *options, MenuModel *out)
{
    if (!options || (options->count && !options->items)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandControlStyle style = options->style ? *options->style : argand_control_style_default();
    if (!argand_control_style_valid(style)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (options->count > INT32_MAX || options->count > SIZE_MAX / sizeof(MenuItem)) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t known = ARGAND_MENU_SEPARATOR | ARGAND_MENU_DISABLED | ARGAND_MENU_CHECKED;
    for (size_t i = 0; i < options->count; ++i) {
        const ArgandMenuItem *item = &options->items[i];
        const uint32_t before = i ? options->items[i-1].depth : 0;
        if ((item->flags & ~known) || (item->label.count && !item->label.data) ||
            (item->shortcut.count && !item->shortcut.data) || item->depth > before + (i ? 1u : 0u) ||
            (!item->depth && (item->flags & ARGAND_MENU_SEPARATOR)) ||
            (i && item->depth == before + 1 && (options->items[i-1].flags & ARGAND_MENU_SEPARATOR)))
            return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    MenuModel model = {.count=options->count,.style=style,.hide_bar=options->hide_bar,.ascii=options->ascii};
    if (!model.count) {
        *out = model;
        return ARGAND_RESULT_OK;
    }
    model.items = argand_allocate(allocator,model.count*sizeof(MenuItem),ARGAND_ALIGNMENT(MenuItem));
    if (!model.items) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (size_t i = 0; i < model.count; ++i) model.items[i] = (MenuItem){0};
    size_t *depth = NULL;
    ArgandResult result = ARGAND_RESULT_OK;
    for (size_t i = 0; i < model.count && result == ARGAND_RESULT_OK; ++i) {
        const ArgandMenuItem *from = &options->items[i];
        MenuItem *item = &model.items[i];
        size_t parent = MENU_TOP;
        for (size_t j = i; from->depth && j-- > 0;)
            if (options->items[j].depth == from->depth - 1) { parent = j; break; }
        item->parent = parent;
        item->id = from->id;
        item->flags = from->flags;
        const unsigned char first = from->label.count ? (unsigned char)from->label.data[0] : 0;
        item->letter = first >= 'A' && first <= 'Z' ? first + 32u : first < 0x80 ? first : 0;
        result = text_columns(allocator,from->label,style.width,&item->label,&item->label_columns);
        if (result == ARGAND_RESULT_OK)
            result = text_columns(allocator,from->shortcut,style.width,&item->shortcut,&item->shortcut_columns);
    }
    /* Depth of each item: the bar's are 0. The most lists open at once is the deepest plus one. */
    if (result == ARGAND_RESULT_OK) {
        depth = argand_allocate(allocator,model.count*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        if (!depth) result = ARGAND_RESULT_ALLOCATION_FAILED;
    }
    if (result == ARGAND_RESULT_OK) {
        for (size_t i = 0; i < model.count; ++i) {
            const size_t parent = model.items[i].parent;
            if (parent == MENU_TOP) ++model.top;
            else ++model.items[parent].children;
            depth[i] = parent == MENU_TOP ? 0 : depth[parent] + 1;
            if (depth[i] + 1 > model.levels) model.levels = depth[i] + 1;
        }
        argand_release(allocator,depth,model.count*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    }
    if (result != ARGAND_RESULT_OK) {
        dispose_model(allocator,model);
        return result;
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

/* ---- lists ---- */

static bool choosable(const MenuItem *item)
{
    return !(item->flags & (ARGAND_MENU_SEPARATOR | ARGAND_MENU_DISABLED));
}

static size_t list_parent(const Menu *menu, size_t level)
{
    return level ? menu->path[level-1] : menu->at_pointer ? MENU_TOP : menu->bar;
}

static size_t list_rows(const Menu *menu, size_t parent)
{
    return parent == MENU_TOP ? menu->model.top : menu->model.items[parent].children;
}

/* The row of an item in its list. */
static size_t row_of(const Menu *menu, size_t item)
{
    size_t row = 0;
    for (size_t i = 0; i < item; ++i) row += menu->model.items[i].parent == menu->model.items[item].parent;
    return row;
}

static size_t nth_child(const Menu *menu, size_t parent, size_t row)
{
    for (size_t i = 0; i < menu->model.count; ++i)
        if (menu->model.items[i].parent == parent && !row--) return i;
    return ARGAND_MENU_NONE;
}

/* The next choosable item of a list after `from` (NONE: from the start), or before it backwards; wraps once. */
static size_t step(const Menu *menu, size_t parent, size_t from, bool backwards, uint32_t letter)
{
    const size_t count = menu->model.count;
    size_t i = from;
    for (size_t n = 0; n < count; ++n) {
        if (backwards) i = i == ARGAND_MENU_NONE || i == 0 ? count - 1 : i - 1;
        else i = i == ARGAND_MENU_NONE || i + 1 >= count ? 0 : i + 1;
        const MenuItem *item = &menu->model.items[i];
        if (item->parent == parent && choosable(item) && (!letter || item->letter == letter)) return i;
    }
    return ARGAND_MENU_NONE;
}

typedef struct ListLook { uint32_t mark, label, shortcut, columns; } ListLook;

static ListLook list_look(const Menu *menu, size_t parent)
{
    const ArgandControlMarks *marks = argand_control_marks(&menu->model.style);
    ListLook look = {0};
    bool checks = false;
    for (size_t i = 0; i < menu->model.count; ++i) {
        const MenuItem *item = &menu->model.items[i];
        if (item->parent != parent) continue;
        checks = checks || (item->flags & ARGAND_MENU_CHECKED);
        if (item->label_columns > look.label) look.label = item->label_columns;
        if (item->shortcut_columns > look.shortcut) look.shortcut = item->shortcut_columns;
    }
    look.mark = checks ? argand_mark_columns(&marks->checkbox_on) + 1 : 0;
    /* frame, a space, the mark, the label, two spaces and the shortcut, the arrow, a space, frame */
    look.columns = 2 + 1 + look.mark + look.label + (look.shortcut ? 2 + look.shortcut : 0) + 2;
    return look;
}

static bool framed(ArgandCellRect rect) { return rect.size.columns >= 3 && rect.size.rows >= 3; }

/* The first row shown when a list has fewer rows than items: the highlight stays in view. */
static size_t first_row(const Menu *menu, size_t level, ArgandCellRect rect)
{
    const size_t shown = rect.size.rows - (framed(rect) ? 2 : 0);
    const size_t item = menu->path[level];
    const size_t row = item == ARGAND_MENU_NONE ? 0 : row_of(menu, item);
    return shown && row >= shown ? row - shown + 1 : 0;
}

static uint32_t bar_x(const Menu *menu, size_t item)
{
    uint32_t x = 0;
    for (size_t i = 0; i < item; ++i)
        if (menu->model.items[i].parent == MENU_TOP) x += menu->model.items[i].label_columns + 2;
    return x;
}

/* Where the open list of a level goes in a menu of `size`. */
static ArgandCellRect list_rect(const Menu *menu, ArgandCellSize size, size_t level)
{
    const ArgandCellRect area = {{0,0},size};
    ArgandCellRect anchor;
    ArgandPlaceSide side = ARGAND_PLACE_BELOW;
    if (level) {
        const ArgandCellRect above = list_rect(menu, size, level - 1);
        const size_t item = menu->path[level-1];
        const int64_t y = (int64_t)above.origin.y + (framed(above) ? 1 : 0) +
                          (int64_t)row_of(menu, item) - (int64_t)first_row(menu, level - 1, above);
        anchor = (ArgandCellRect){{above.origin.x, (int32_t)(y - 1)}, {above.size.columns, 1}};
        side = ARGAND_PLACE_RIGHT;
    } else if (menu->at_pointer) {
        anchor = (ArgandCellRect){menu->point, {0,0}};
    } else {
        anchor = (ArgandCellRect){{(int32_t)bar_x(menu, menu->bar), 0}, {menu->model.items[menu->bar].label_columns + 2, 1}};
    }
    const size_t parent = list_parent(menu, level);
    const size_t rows = list_rows(menu, parent);
    const ArgandCellSize want = {list_look(menu, parent).columns, rows > UINT32_MAX - 2 ? UINT32_MAX : (uint32_t)rows + 2};
    ArgandPlaced placed;
    if (!size.columns || !size.rows || argand_place(anchor, want, area, side, ARGAND_ALIGN_START, &placed) != ARGAND_RESULT_OK)
        return (ArgandCellRect){{0,0},{0,0}};
    return placed.rect;
}

/* ---- measure, layout, paint ---- */

static bool is_list(const ArgandTree *tree, ArgandNodeId node)
{
    return tree->nodes[node.slot].ops.measure == list_ops.measure;
}

static ArgandResult measure_menu(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_measure_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        ArgandCellSize ignored;
        result = argand_measure_child(context,child,(ArgandConstraints){0},&ignored);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = (ArgandCellSize){bounds.columns.bounded ? bounds.columns.max : bounds.columns.min,
                            bounds.rows.bounded ? bounds.rows.max : bounds.rows.min};
    return ARGAND_RESULT_OK;
}

static uint32_t bar_rows(const Menu *menu, ArgandCellSize size)
{
    return menu->model.hide_bar || !size.rows ? 0 : 1;
}

static ArgandResult arrange_menu(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    const Menu *menu = value;
    const uint32_t bar = bar_rows(menu, size);
    ArgandNodeId child = {0};
    for (;;) {
        ArgandResult result = argand_layout_child_after(context,child,&child);
        if (result != ARGAND_RESULT_OK) return result;
        if (!child.tree) break;
        if (!is_list(child.tree,child)) {
            result = argand_layout_place(context,child,(ArgandCellRect){{0,(int32_t)bar},{size.columns,size.rows-bar}},0,NULL);
        } else {
            const size_t level = ((const MenuList *)child.tree->nodes[child.slot].state)->level;
            if (level >= menu->open) continue;
            const ArgandCellRect rect = list_rect(menu, size, level);
            if (!rect.size.columns) continue;
            result = argand_layout_place(context,child,rect,(int32_t)level + 1,NULL);
        }
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandCellStyle faded(ArgandCellStyle style)
{
    style.foreground = (ArgandRgba){(uint8_t)((style.foreground.red + style.background.red) / 2),
                                    (uint8_t)((style.foreground.green + style.background.green) / 2),
                                    (uint8_t)((style.foreground.blue + style.background.blue) / 2), style.foreground.alpha};
    return style;
}

static ArgandResult paint_text(const Menu *menu, ArgandPaintContext *paint, const ArgandText *text, uint32_t x, uint32_t y,
                               uint32_t columns, ArgandCellStyle colors)
{
    if (!text || !columns) return ARGAND_RESULT_OK;
    return argand_control_draw_label(&menu->allocator,text,menu->model.style.width,paint,x,y,columns,colors);
}

static ArgandResult paint_menu(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const Menu *menu = value;
    if (!bar_rows(menu, size) || !size.columns) return ARGAND_RESULT_OK;
    const ArgandControlStyle *style = &menu->model.style;
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{0,0},{size.columns,1}},style->normal.background);
    uint32_t x = 0;
    const bool lit = menu->active || (menu->open && !menu->at_pointer);
    for (size_t i = 0; i < menu->model.count && result == ARGAND_RESULT_OK && x < size.columns; ++i) {
        const MenuItem *item = &menu->model.items[i];
        if (item->parent != MENU_TOP) continue;
        const uint32_t width = item->label_columns + 2;
        ArgandCellStyle colors = lit && i == menu->bar ? style->engaged : style->normal;
        if (item->flags & ARGAND_MENU_DISABLED) colors = faded(colors);
        const uint32_t room = size.columns - x < width ? size.columns - x : width;
        result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,0},{room,1}},colors.background);
        if (result == ARGAND_RESULT_OK && room > 1) result = paint_text(menu,paint,item->label,x+1,0,room-1,colors);
        x += width;
    }
    return result;
}

static const Menu *menu_of(const MenuList *list)
{
    const ArgandTree *tree = list->menu.tree;
    return tree && argand_node_live(tree,list->menu) ? tree->nodes[list->menu.slot].state : NULL;
}

static ArgandResult paint_glyph(ArgandPaintContext *paint, int32_t x, int32_t y, const ArgandGlyph *glyph, ArgandCellStyle colors)
{
    return argand_paint_glyph(paint,(ArgandCellPoint){x,y},(ArgandByteView){.data=glyph->utf8,.count=glyph->length},1,colors);
}

static ArgandResult paint_frame(const Menu *menu, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandBorderGlyphs g = argand_border_glyphs(menu->model.ascii ? ARGAND_BORDER_ASCII : ARGAND_BORDER_SQUARE);
    const ArgandCellStyle colors = menu->model.style.normal;
    const int32_t right = (int32_t)size.columns - 1, bottom = (int32_t)size.rows - 1;
    ArgandResult result = ARGAND_RESULT_OK;
    for (int32_t x = 1; x < right && result == ARGAND_RESULT_OK; ++x) {
        result = paint_glyph(paint,x,0,&g.horizontal,colors);
        if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,x,bottom,&g.horizontal,colors);
    }
    for (int32_t y = 1; y < bottom && result == ARGAND_RESULT_OK; ++y) {
        result = paint_glyph(paint,0,y,&g.vertical,colors);
        if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,right,y,&g.vertical,colors);
    }
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,0,0,&g.top_left,colors);
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,right,0,&g.top_right,colors);
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,0,bottom,&g.bottom_left,colors);
    if (result == ARGAND_RESULT_OK) result = paint_glyph(paint,right,bottom,&g.bottom_right,colors);
    return result;
}

static ArgandResult paint_row(const Menu *menu, ArgandPaintContext *paint, const ListLook *look, size_t index,
                              bool lit, uint32_t x, uint32_t y, uint32_t columns)
{
    const MenuItem *item = &menu->model.items[index];
    const ArgandControlStyle *style = &menu->model.style;
    if (item->flags & ARGAND_MENU_SEPARATOR) {
        const ArgandBorderGlyphs g = argand_border_glyphs(menu->model.ascii ? ARGAND_BORDER_ASCII : ARGAND_BORDER_SQUARE);
        ArgandResult result = ARGAND_RESULT_OK;
        for (uint32_t i = 0; i < columns && result == ARGAND_RESULT_OK; ++i)
            result = paint_glyph(paint,(int32_t)(x+i),(int32_t)y,&g.horizontal,faded(style->normal));
        return result;
    }
    ArgandCellStyle colors = lit ? style->engaged : style->normal;
    if (item->flags & ARGAND_MENU_DISABLED) colors = faded(colors);
    ArgandResult result = argand_paint_fill(paint,(ArgandCellRect){{(int32_t)x,(int32_t)y},{columns,1}},colors.background);
    const uint32_t end = x + columns;
    uint32_t at = x + 1;
    if (result == ARGAND_RESULT_OK && look->mark && (item->flags & ARGAND_MENU_CHECKED) && at < end)
        result = argand_mark_paint(paint,&argand_control_marks(style)->checkbox_on,at,y,end-at,colors);
    at += look->mark;
    /* The arrow's two columns and the shortcut's are kept clear of the label. */
    const uint32_t tail = 2 + (look->shortcut ? 2 + look->shortcut : 0);
    if (result == ARGAND_RESULT_OK && at < end)
        result = paint_text(menu,paint,item->label,at,y,end - at > tail ? end - at - tail : 0,colors);
    if (result == ARGAND_RESULT_OK && item->shortcut && end > at + 2 + item->shortcut_columns)
        result = paint_text(menu,paint,item->shortcut,end - 2 - item->shortcut_columns,y,item->shortcut_columns,faded(colors));
    if (result == ARGAND_RESULT_OK && item->children && end > at + 1) {
        const ArgandGlyph arrow = argand_glyph_text(menu->model.ascii ? ">" : "\xe2\x96\xb8");
        result = paint_glyph(paint,(int32_t)end - 2,(int32_t)y,&arrow,colors);
    }
    return result;
}

static ArgandResult paint_list(const void *value, ArgandPaintContext *paint, ArgandCellSize size)
{
    const MenuList *list = value;
    const Menu *menu = menu_of(list);
    if (!menu || list->level >= menu->open || !size.columns || !size.rows) return ARGAND_RESULT_OK;
    const size_t parent = list_parent(menu, list->level);
    const ListLook look = list_look(menu, parent);
    const ArgandCellRect rect = {{0,0},size};
    const uint32_t edge = framed(rect) ? 1 : 0;
    ArgandResult result = argand_paint_fill(paint,rect,menu->model.style.normal.background);
    if (result == ARGAND_RESULT_OK && edge) result = paint_frame(menu,paint,size);
    const size_t first = first_row(menu, list->level, rect);
    const size_t rows = list_rows(menu, parent);
    for (uint32_t y = 0; y + 2*edge < size.rows && first + y < rows && result == ARGAND_RESULT_OK; ++y) {
        const size_t item = nth_child(menu, parent, first + y);
        result = paint_row(menu,paint,&look,item,item == menu->path[list->level],edge,y+edge,size.columns-2*edge);
    }
    return result;
}

/* ---- what is read ---- */

static ArgandResult describe_item(const Menu *menu, ReadingContext *context, size_t i, uint32_t state, ArgandCellRect bounds)
{
    const MenuItem *item = &menu->model.items[i];
    if (item->flags & ARGAND_MENU_DISABLED) state |= ARGAND_READING_DISABLED;
    if (item->flags & ARGAND_MENU_CHECKED) state |= ARGAND_READING_CHECKED;
    return argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_MENU_ITEM,.state=state,.bounds=bounds,
                                                     .name=argand_reading_of(item->label),.value=argand_reading_of(item->shortcut)});
}

/* The bar, each open list in the item it belongs to, and then what the menu is around. */
static ArgandResult describe_menu(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const Menu *menu = value;
    const bool bar = bar_rows(menu, size) != 0, lit = menu->active || (menu->open && !menu->at_pointer);
    if (!bar && !menu->open) return ARGAND_RESULT_OK;
    ArgandResult result = ARGAND_RESULT_OK;
    if (bar) result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_MENU_BAR,.bounds={{0,0},{size.columns,1}}});
    argand_reading_in(context);
    uint64_t x = 0;
    for (size_t i = 0; bar && i < menu->model.count && x < size.columns && result == ARGAND_RESULT_OK; ++i) {
        const MenuItem *item = &menu->model.items[i];
        if (item->parent != MENU_TOP) continue;
        const bool open = lit && menu->open && i == menu->bar;
        const uint32_t state = (lit && i == menu->bar ? ARGAND_READING_HIGHLIGHTED : 0) |
                               (!item->children ? 0 : open ? ARGAND_READING_EXPANDED : ARGAND_READING_COLLAPSED);
        result = describe_item(menu,context,i,state,(ArgandCellRect){{(int32_t)x,0},{item->label_columns+2,1}});
        argand_reading_in(context);
        if (open && result == ARGAND_RESULT_OK) result = argand_reading_child(context,menu->lists[0]);
        argand_reading_out(context);
        x += item->label_columns + 2;
    }
    if (menu->open && result == ARGAND_RESULT_OK) result = argand_reading_child(context,menu->lists[0]);
    argand_reading_out(context);
    return result;
}

static ArgandResult describe_list(const void *value, ReadingContext *context, ArgandCellSize size)
{
    const MenuList *list = value;
    const Menu *menu = menu_of(list);
    if (!menu || list->level >= menu->open) return ARGAND_RESULT_OK;
    const size_t parent = list_parent(menu, list->level), rows = list_rows(menu, parent);
    const ArgandCellRect rect = {{0,0},size};
    const uint32_t edge = framed(rect) ? 1 : 0;
    const size_t first = first_row(menu, list->level, rect);
    ArgandResult result = argand_reading_say(context,&(ReadingPart){.role=ARGAND_ROLE_MENU});
    argand_reading_in(context);
    for (uint32_t y = 0; y + 2*edge < size.rows && first + y < rows && result == ARGAND_RESULT_OK; ++y) {
        const size_t i = nth_child(menu, parent, first + y);
        const MenuItem *item = &menu->model.items[i];
        if (item->flags & ARGAND_MENU_SEPARATOR) continue;
        const bool lit = i == menu->path[list->level], open = lit && list->level + 1 < menu->open;
        const uint32_t state = (lit ? ARGAND_READING_HIGHLIGHTED : 0) |
                               (!item->children ? 0 : open ? ARGAND_READING_EXPANDED : ARGAND_READING_COLLAPSED);
        result = describe_item(menu,context,i,state,(ArgandCellRect){{(int32_t)edge,(int32_t)(y+edge)},{size.columns-2*edge,1}});
        argand_reading_in(context);
        if (open && result == ARGAND_RESULT_OK) result = argand_reading_child(context,menu->lists[list->level+1]);
        argand_reading_out(context);
    }
    return result;
}

/* ---- input ---- */

static void close_all(Menu *menu, ArgandEventReply *reply)
{
    if (!menu->open && !menu->active) return;
    menu->open = 0;
    menu->active = false;
    menu->at_pointer = false;
    if (reply) reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
}

static ArgandResult choose(Menu *menu, size_t index, ArgandEventContext *context, ArgandEventReply *reply)
{
    unsigned char payload[16];
    const uint64_t id = menu->model.items[index].id, at = index;
    for (int i = 0; i < 8; ++i) {
        payload[i] = (unsigned char)(id >> (8*i));
        payload[8+i] = (unsigned char)(at >> (8*i));
    }
    const ArgandResult result = argand_event_emit(context,ARGAND_INTENT_MENU,(ArgandByteView){.data=(const char *)payload,.count=sizeof payload});
    if (result == ARGAND_RESULT_OK) close_all(menu, reply);
    return result;
}

/* Open the list of `item` at `level`, its highlight on its first choosable row when asked. */
static void open_list(Menu *menu, size_t level, size_t item, bool highlight, ArgandEventReply *reply)
{
    if (level) menu->path[level-1] = item;
    else if (!menu->at_pointer) menu->bar = item;
    menu->open = level + 1;
    menu->path[level] = highlight ? step(menu, item, ARGAND_MENU_NONE, false, 0) : ARGAND_MENU_NONE;
    menu->active = true;
    reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
}

static bool has_list(const Menu *menu, size_t item)
{
    return item != ARGAND_MENU_NONE && list_rows(menu, item) && choosable(&menu->model.items[item]);
}

/* Choose the item, or open its list; a bar item without a list is chosen too. */
static ArgandResult act(Menu *menu, size_t level, size_t item, bool highlight, ArgandEventContext *context, ArgandEventReply *reply)
{
    if (item == ARGAND_MENU_NONE || !choosable(&menu->model.items[item])) return ARGAND_RESULT_OK;
    if (has_list(menu, item)) {
        open_list(menu, level, item, highlight, reply);
        return ARGAND_RESULT_OK;
    }
    return choose(menu, item, context, reply);
}

/* Move along the bar and keep a list open there when one was. */
static void walk_bar(Menu *menu, bool backwards, ArgandEventReply *reply)
{
    const size_t next = step(menu, MENU_TOP, menu->bar, backwards, 0);
    if (next == ARGAND_MENU_NONE) return;
    const bool was_open = menu->open > 0;
    menu->bar = next;
    menu->open = 0;
    if (was_open && has_list(menu, next)) open_list(menu, 0, next, true, reply);
    reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
}

static ArgandResult key_menu(Menu *menu, ArgandEventContext *context, const ArgandKeyInput *key, ArgandEventReply *reply)
{
    const bool bar = !menu->model.hide_bar && menu->model.top;
    if (!menu->active) {
        if (key->state != ARGAND_KEY_PRESS || key->key != ARGAND_KEY_F10 || !bar) return ARGAND_RESULT_OK;
        const size_t first = step(menu, MENU_TOP, ARGAND_MENU_NONE, false, 0);
        if (first == ARGAND_MENU_NONE) return ARGAND_RESULT_OK;
        menu->active = true;
        menu->at_pointer = false;
        menu->bar = first;
        reply->consume = true;
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    }
    reply->consume = true;
    if (key->state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    const size_t open = menu->open;
    const size_t parent = open ? list_parent(menu, open - 1) : MENU_TOP;
    const size_t here = open ? menu->path[open-1] : menu->bar;
    const bool on_bar = !open;
    switch (key->key) {
    case ARGAND_KEY_ESCAPE:
        if (open && (open > 1 || !menu->at_pointer)) menu->open = open - 1;
        else close_all(menu, NULL);
        reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        return ARGAND_RESULT_OK;
    case ARGAND_KEY_F10:
        close_all(menu, reply);
        return ARGAND_RESULT_OK;
    case ARGAND_KEY_UP: case ARGAND_KEY_DOWN: case ARGAND_KEY_HOME: case ARGAND_KEY_END:
        if (on_bar) {
            if (key->key == ARGAND_KEY_DOWN && has_list(menu, here)) open_list(menu, 0, here, true, reply);
            return ARGAND_RESULT_OK;
        } else {
            const bool back = key->key == ARGAND_KEY_UP || key->key == ARGAND_KEY_END;
            const bool ends = key->key == ARGAND_KEY_HOME || key->key == ARGAND_KEY_END;
            const size_t next = step(menu, parent, ends ? ARGAND_MENU_NONE : here, back, 0);
            if (next != ARGAND_MENU_NONE && next != here) {
                menu->path[open-1] = next;
                reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
            }
            return ARGAND_RESULT_OK;
        }
    case ARGAND_KEY_RIGHT:
        if (!on_bar && has_list(menu, here)) open_list(menu, open, here, true, reply);
        else if (!menu->at_pointer && bar) walk_bar(menu, false, reply);
        return ARGAND_RESULT_OK;
    case ARGAND_KEY_LEFT:
        if (open > 1) {
            menu->open = open - 1;
            reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        } else if (!menu->at_pointer && bar) {
            walk_bar(menu, true, reply);
        }
        return ARGAND_RESULT_OK;
    case ARGAND_KEY_ENTER: case ' ':
        return act(menu, open, here, true, context, reply);
    default:
        break;
    }
    if (key->key < 0x80 && !(key->modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_SUPER | ARGAND_MOD_META))) {
        const uint32_t letter = key->key >= 'A' && key->key <= 'Z' ? key->key + 32u : key->key;
        const size_t next = step(menu, parent, here, false, letter);
        if (next != ARGAND_MENU_NONE && next != here) {
            if (on_bar) menu->bar = next;
            else menu->path[open-1] = next;
            reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        }
    }
    return ARGAND_RESULT_OK;
}

typedef struct Hit { enum { HIT_NONE, HIT_BAR, HIT_LIST } kind; size_t level, item; } Hit;

static bool inside(ArgandCellRect rect, ArgandCellPoint at)
{
    return at.x >= rect.origin.x && at.y >= rect.origin.y &&
           (int64_t)at.x < (int64_t)rect.origin.x + rect.size.columns && (int64_t)at.y < (int64_t)rect.origin.y + rect.size.rows;
}

static Hit hit(const Menu *menu, ArgandCellSize size, ArgandCellPoint at)
{
    for (size_t level = menu->open; level-- > 0;) {
        const ArgandCellRect rect = list_rect(menu, size, level);
        if (!inside(rect, at)) continue;
        const int64_t edge = framed(rect) ? 1 : 0;
        const int64_t row = (int64_t)at.y - rect.origin.y - edge;
        const int64_t column = (int64_t)at.x - rect.origin.x;
        Hit h = {HIT_LIST, level, ARGAND_MENU_NONE};
        if (row >= 0 && row < (int64_t)rect.size.rows - 2*edge && column >= edge && column < (int64_t)rect.size.columns - edge)
            h.item = nth_child(menu, list_parent(menu, level), first_row(menu, level, rect) + (size_t)row);
        return h;
    }
    if (bar_rows(menu, size) && at.y == 0 && at.x >= 0)
        for (size_t i = 0; i < menu->model.count; ++i) {
            const MenuItem *item = &menu->model.items[i];
            if (item->parent != MENU_TOP) continue;
            const uint32_t x = bar_x(menu, i);
            if ((uint32_t)at.x >= x && (uint32_t)at.x < x + item->label_columns + 2) return (Hit){HIT_BAR, 0, i};
        }
    return (Hit){HIT_NONE, 0, ARGAND_MENU_NONE};
}

static bool focus_inside(const Menu *menu)
{
    const ArgandTree *tree = menu->node.tree;
    const ArgandNodeId focus = argand_tree_focus(tree);
    if (argand_node_null(focus) || !argand_node_live(tree, focus)) return false;
    for (uint32_t slot = focus.slot; slot != ARGAND_NO_SLOT; slot = tree->nodes[slot].parent)
        if (slot == menu->node.slot) return true;
    return false;
}

static ArgandResult pointer_menu(Menu *menu, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    const ArgandPlacement *placement = argand_tree_placement(menu->node.tree, menu->node);
    ArgandCellPoint at;
    if (!placement || !argand_event_local_position(context, &at)) return ARGAND_RESULT_OK;
    const Hit h = hit(menu, placement->surface.bounds.size, at);
    if (event->kind == ARGAND_EVENT_POINTER_MOVE) {
        if (h.kind == HIT_LIST && h.item != ARGAND_MENU_NONE && choosable(&menu->model.items[h.item])) {
            const bool deeper = has_list(menu, h.item);
            if (menu->path[h.level] != h.item || menu->open != h.level + 1 + deeper) {
                menu->path[h.level] = h.item;
                menu->open = h.level + 1;
                if (deeper) open_list(menu, h.level + 1, h.item, false, reply);
                reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
            }
        } else if (h.kind == HIT_BAR && menu->open && !menu->at_pointer && h.item != menu->bar &&
                   choosable(&menu->model.items[h.item])) {
            menu->open = 0;
            menu->bar = h.item;
            if (has_list(menu, h.item)) open_list(menu, 0, h.item, false, reply);
            reply->invalidate = ARGAND_INVALIDATE_LAYOUT;
        }
        if (h.kind == HIT_LIST) reply->consume = true;
        return ARGAND_RESULT_OK;
    }
    if (event->kind != ARGAND_EVENT_POINTER_DOWN) {
        if (h.kind == HIT_LIST) reply->consume = true;
        return ARGAND_RESULT_OK;
    }
    if (h.kind == HIT_LIST) {
        reply->consume = true;
        return act(menu, h.level + 1, h.item, false, context, reply);
    }
    if (h.kind == HIT_BAR) {
        reply->consume = true;
        if (menu->open && !menu->at_pointer && h.item == menu->bar) {
            close_all(menu, reply);
            return ARGAND_RESULT_OK;
        }
        if (!choosable(&menu->model.items[h.item])) return ARGAND_RESULT_OK;
        /* A bar name without a list is chosen at once, and nothing changes unless the intent is staged. */
        if (!has_list(menu, h.item)) return choose(menu, h.item, context, reply);
        menu->at_pointer = false;
        if (argand_event_phase(context) == ARGAND_EVENT_TARGET && !focus_inside(menu) &&
            menu->node.tree->nodes[menu->node.slot].options.focusable) reply->focus = true;
        open_list(menu, 0, h.item, false, reply);
        return ARGAND_RESULT_OK;
    }
    if (menu->open || menu->active) {
        reply->consume = true;
        close_all(menu, reply);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult event_menu(void *value, ArgandEventContext *context, const ArgandEvent *event, ArgandEventReply *reply)
{
    Menu *menu = value;
    const ArgandEventPhase phase = argand_event_phase(context);
    if (phase == ARGAND_EVENT_BUBBLE) return ARGAND_RESULT_OK;
    switch (event->kind) {
    case ARGAND_EVENT_KEY:
        return key_menu(menu, context, &event->data.key, reply);
    case ARGAND_EVENT_TEXT: case ARGAND_EVENT_PASTE:
        if (menu->active) reply->consume = true;
        return ARGAND_RESULT_OK;
    case ARGAND_EVENT_POINTER_DOWN: case ARGAND_EVENT_POINTER_MOVE: case ARGAND_EVENT_POINTER_UP:
        return pointer_menu(menu, context, event, reply);
    case ARGAND_EVENT_FOCUS_LOSS:
        if (phase == ARGAND_EVENT_TARGET) close_all(menu, reply);
        return ARGAND_RESULT_OK;
    default:
        return ARGAND_RESULT_OK;
    }
}

/* ---- lifetime ---- */

static void dispose_menu(void *value)
{
    Menu *menu = value;
    const ArgandAllocator allocator = menu->allocator;
    dispose_model(&allocator,menu->model);
    if (menu->lists) argand_release(&allocator,menu->lists,menu->model.levels*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    if (menu->path) argand_release(&allocator,menu->path,menu->model.levels*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    argand_release(&allocator,menu,sizeof(*menu),ARGAND_ALIGNMENT(Menu));
}

static ArgandResult measure_list(const void *value, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    (void)value;
    if (argand_measure_child_count(context)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = argand_control_fit((ArgandCellSize){0,0},bounds);
    return ARGAND_RESULT_OK;
}

static void dispose_list(void *value)
{
    MenuList *list = value;
    const ArgandAllocator allocator = list->allocator;
    argand_release(&allocator,list,sizeof(*list),ARGAND_ALIGNMENT(MenuList));
}

static const ArgandComponentOps menu_ops = {.measure=measure_menu,.layout=arrange_menu,.update=NULL,.paint=paint_menu,.event=event_menu,.dispose=dispose_menu};
static const ArgandComponentOps list_ops = {.measure=measure_list,.layout=argand_control_leaf,.update=NULL,.paint=paint_list,.event=NULL,.dispose=dispose_list};

/* Allocations made outside callbacks are marked busy, as the other stock parts do. */
static void *take(ArgandTree *tree, const ArgandAllocator *allocator, size_t size, size_t alignment)
{
    tree->busy = true;
    void *memory = argand_allocate(allocator,size,alignment);
    tree->busy = false;
    return memory;
}

/* The list nodes and the path for a model: the nodes are mounted under the menu, the arrays made. On failure
 * nothing mounted stays. */
static ArgandResult make_lists(ArgandTree *tree, Menu *menu, size_t levels, ArgandNodeId **lists, size_t **path)
{
    *lists = NULL;
    *path = NULL;
    if (!levels) return ARGAND_RESULT_OK;
    if (levels > SIZE_MAX / sizeof(ArgandNodeId)) return ARGAND_RESULT_OUT_OF_RANGE;
    *lists = take(tree,&menu->allocator,levels*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    *path = take(tree,&menu->allocator,levels*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    ArgandResult result = *lists && *path ? ARGAND_RESULT_OK : ARGAND_RESULT_ALLOCATION_FAILED;
    size_t made = 0;
    for (size_t i = 0; i < levels && result == ARGAND_RESULT_OK; ++i) {
        (*path)[i] = ARGAND_MENU_NONE;
        if (i < menu->model.levels && menu->lists) {
            (*lists)[i] = menu->lists[i];
            continue;
        }
        MenuList *list = take(tree,&menu->allocator,sizeof(*list),ARGAND_ALIGNMENT(MenuList));
        if (!list) {
            result = ARGAND_RESULT_ALLOCATION_FAILED;
            break;
        }
        *list = (MenuList){.allocator=menu->allocator,.menu=menu->node,.level=i};
        result = argand_tree_mount(tree,menu->node,&list_ops,list,(ArgandMountOptions){.enabled=true,.hit_testable=true},&(*lists)[i]);
        if (result != ARGAND_RESULT_OK) {
            tree->busy = true;
            dispose_list(list);
            tree->busy = false;
        } else {
            made = i + 1;
            argand_tree_describes(tree,(*lists)[i],describe_list);
        }
    }
    if (result == ARGAND_RESULT_OK) return ARGAND_RESULT_OK;
    const size_t kept = menu->lists ? menu->model.levels : 0;
    for (size_t i = kept; i < made; ++i) (void)argand_tree_remove(tree,(*lists)[i]);
    tree->busy = true;
    if (*lists) argand_release(&menu->allocator,*lists,levels*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    if (*path) argand_release(&menu->allocator,*path,levels*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    tree->busy = false;
    *lists = NULL;
    *path = NULL;
    return result;
}

/* Take a new model: lists are added or removed to match, every list is closed. */
static ArgandResult take_model(ArgandTree *tree, Menu *menu, MenuModel model)
{
    ArgandNodeId *lists;
    size_t *path;
    ArgandResult result = make_lists(tree,menu,model.levels,&lists,&path);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_model(&menu->allocator,model);
        tree->busy = false;
        return result;
    }
    for (size_t i = model.levels; i < menu->model.levels; ++i) (void)argand_tree_remove(tree,menu->lists[i]);
    tree->busy = true;
    if (menu->lists) argand_release(&menu->allocator,menu->lists,menu->model.levels*sizeof(ArgandNodeId),ARGAND_ALIGNMENT(ArgandNodeId));
    if (menu->path) argand_release(&menu->allocator,menu->path,menu->model.levels*sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    dispose_model(&menu->allocator,menu->model);
    tree->busy = false;
    menu->model = model;
    menu->lists = lists;
    menu->path = path;
    menu->open = 0;
    menu->bar = 0;
    menu->active = menu->at_pointer = false;
    return ARGAND_RESULT_OK;
}

static ArgandResult new_model(ArgandTree *tree, const ArgandAllocator *allocator, const ArgandMenuOptions *options, MenuModel *out)
{
    tree->busy = true;
    const ArgandResult result = copy_model(allocator,options,out);
    tree->busy = false;
    return result;
}

ArgandResult argand_menu_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandMenuOptions *options, ArgandNodeId *out)
{
    ArgandResult result = argand_control_validate_mount(tree,parent,out);
    if (result != ARGAND_RESULT_OK) return result;
    MenuModel model;
    if ((result = new_model(tree,&tree->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    Menu *menu = take(tree,&tree->allocator,sizeof(*menu),ARGAND_ALIGNMENT(Menu));
    if (!menu) {
        tree->busy = true;
        dispose_model(&tree->allocator,model);
        tree->busy = false;
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    *menu = (Menu){.allocator=tree->allocator};
    ArgandNodeId node;
    result = argand_tree_mount(tree,parent,&menu_ops,menu,mount,&node);
    if (result != ARGAND_RESULT_OK) {
        tree->busy = true;
        dispose_model(&tree->allocator,model);
        dispose_menu(menu);
        tree->busy = false;
        return result;
    }
    menu->node = node;
    argand_tree_describes(tree,node,describe_menu);
    if ((result = take_model(tree,menu,model)) != ARGAND_RESULT_OK) {
        (void)argand_tree_remove(tree,node);
        return result;
    }
    *out = node;
    return ARGAND_RESULT_OK;
}

static ArgandResult get_menu(const ArgandTree *tree, ArgandNodeId node, Menu **out)
{
    void *state;
    const ArgandResult result = argand_control_lookup(tree,node,&menu_ops,&state);
    if (result == ARGAND_RESULT_OK) *out = state;
    return result;
}

ArgandResult argand_menu_configure(ArgandTree *tree, ArgandNodeId node, const ArgandMenuOptions *options)
{
    if (!tree || !options) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Menu *menu;
    ArgandResult result = get_menu(tree,node,&menu);
    if (result != ARGAND_RESULT_OK) return result;
    MenuModel model;
    if ((result = new_model(tree,&menu->allocator,options,&model)) != ARGAND_RESULT_OK) return result;
    if ((result = take_model(tree,menu,model)) != ARGAND_RESULT_OK) return result;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_menu_open_at(ArgandTree *tree, ArgandNodeId node, ArgandCellPoint point)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Menu *menu;
    const ArgandResult result = get_menu(tree,node,&menu);
    if (result != ARGAND_RESULT_OK) return result;
    if (!menu->model.top) return ARGAND_RESULT_OUT_OF_RANGE;
    menu->at_pointer = true;
    menu->point = point;
    menu->open = 1;
    menu->path[0] = ARGAND_MENU_NONE;
    menu->active = true;
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_menu_close(ArgandTree *tree, ArgandNodeId node)
{
    if (!tree) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (tree->busy) return ARGAND_RESULT_WRONG_PHASE;
    Menu *menu;
    const ArgandResult result = get_menu(tree,node,&menu);
    if (result != ARGAND_RESULT_OK) return result;
    if (!menu->open && !menu->active) return ARGAND_RESULT_OK;
    close_all(menu, NULL);
    return argand_tree_invalidate(tree,node,ARGAND_INVALIDATE_LAYOUT);
}

ArgandResult argand_menu_get(const ArgandTree *tree, ArgandNodeId node, ArgandMenuState *out)
{
    if (!tree || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    Menu *menu;
    const ArgandResult result = get_menu(tree,node,&menu);
    if (result != ARGAND_RESULT_OK) return result;
    *out = (ArgandMenuState){.open=menu->open,.active=menu->active,
        .highlighted=menu->open ? menu->path[menu->open-1] : menu->active ? menu->bar : ARGAND_MENU_NONE};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_menu_chosen_decode(ArgandIntentView intent, ArgandMenuChosen *out)
{
    if (!out || intent.kind != ARGAND_INTENT_MENU || intent.payload.count != 16 || !intent.payload.data)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned char *bytes = (const unsigned char *)intent.payload.data;
    uint64_t id = 0, index = 0;
    for (int i = 7; i >= 0; --i) {
        id = id << 8 | bytes[i];
        index = index << 8 | bytes[8+i];
    }
    if (index > SIZE_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandMenuChosen){id, (size_t)index};
    return ARGAND_RESULT_OK;
}
