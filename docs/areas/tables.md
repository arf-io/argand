# Tables

Click a heading to put the rows in order. The heading stays where it is
while you wheel through the records below it. A table can ask for today's
visible rows even when the collection itself has a hundred thousand.

## In a scene

```json
{"op":"table","id":"collection",
 "columns":[{"title":"Object"},{"title":"Shelf","width":10}],
 "rows":[{"cells":["Brass compass","S-04"]},{"cells":["Paper moon","S-01"]}]}
```

Give a column a fixed width in cells, or leave its width at zero to share
the room left by fixed columns. Each row carries one string per column.
Up, Down, Home, End, Page Up and Page Down choose a row. So does clicking
it. The wheel scrolls independently of the selection. Click a sortable
heading for ascending order, then click it again for descending order.
Enter toggles the current sort, starting at the first sortable column. A
small triangle beside the title says which way the rows run; `ascii: true`
draws `^` and `v` for a terminal that has no triangles.

A literal table sorts on UTF-8 bytes and keeps equal rows in their
original order. Put `unsortable: true` on a column to keep it out of the
sort. Use the `style` record to dress the header, normal and selected rows
in page colors. The selection marker also reads in monochrome.

## Numbers

```json
{"op":"table","id":"harbours","position":true,
 "columns":[{"title":"Harbour"},
            {"title":"Depth","width":10,"align":"end","decimals":2,"numeric":true}],
 "rows":[{"cells":["Lantern Bay","10.25"]},{"cells":["Foghorn Quay","9.5"]}]}
```

- `align` puts the title and the cells at the `start`, the `center` or the
  `end` of the column. Numbers belong at the end.
- `decimals` keeps that many cells after the decimal point of an `end`
  column, so 9.5 and 10.25 hang from the same point. A unit counts too: keep
  three for `7.5 m`.
- `numeric` sorts by value, 9 before 10. It reads a sign, a currency sign,
  commas between groups of three, a fraction, an exponent and a percent
  sign, and every digit counts, even the thirtieth. A cell that holds
  anything else, such as a dash or `12 kg`, waits after the numbers whichever
  way they run.
- An aligned or numeric cell too wide for its column ends in `…`, because half a number
  is a different number.

`position: true` keeps the last column of cells for a thin mark that says
which part of the rows is in view, to half a cell. It rests when everything
fits. A page or a `readRow` callback brings its rows in order, so `numeric`
leaves those alone.

## Kinds of columns

A column can say what its cells hold, and draws them so. A row still carries
text.

```json
{"op":"table","id":"watch","selectCells":true,"resizable":true,
 "states":[{"name":"awake","mark":"●","ink":"#7bd88f"},{"name":"asleep","mark":"○"}],
 "columns":[{"title":"Lighthouse","least":8},
            {"title":"Lit for","width":8,"kind":"time"},
            {"title":"Oil","width":10,"kind":"bar","maximum":100,"hide":1},
            {"title":"Ships","width":12,"kind":"sparkline","hide":2},
            {"title":"Keeper","width":9,"kind":"state"}],
 "rows":[{"cells":["Grumbling Point","8049","62","1 4 2 8 5","asleep"]},
         {"cells":["Little Wick","187","9","0 0 1 0 2","awake"]}]}
```

| `kind` | A cell holds | It shows |
| --- | --- | --- |
| `text` | anything | the text |
| `number` | a number | it at the end of the column, sorted by value |
| `time` | seconds | `3:07` or `2:14:09` |
| `bar` | a number from `minimum` to `maximum` | a bar, to an eighth of a cell |
| `sparkline` | numbers with spaces between | a small column for each, the newest at the end |
| `state` | one of the table's `states` | its mark, its name and its color, sorted in the order of `states` |

A cell that does not hold what its column asks for is shown as text. `ink`
colors a whole column, and the ink of a single cell comes before it.

## When there is little room

Give the columns you can do without a `hide` number. When the widths do not
fit, the column with the greatest number goes first and comes back when there
is room. `least` keeps a column that shares the room from getting too thin.

With `sideways` nothing is hidden: the columns keep their width and scroll with
Left, Right and a sideways wheel, and `pinned` keeps so many of the first ones
in place. With `resizable` a person drags the end of a heading.

`selectCells` selects one cell in place of a row. Left and Right go along it,
and Shift with either makes its column narrower or wider where that is allowed.

## Links

```json
{"op":"table","id":"harbours","linkForeground":"#8ab4f8",
 "columns":[{"title":"Harbour"},{"title":"Chart","width":10}],
 "rows":[{"cells":["Lantern Bay","chart 12"],"links":["","https://example.org/12"]}]}
```

A row takes `links` beside its `cells`: one address per column, empty for a
cell that leads nowhere. `linkForeground` colors the cells that lead somewhere,
outside the selected row. A click on a linked cell still chooses its row. A page
opens the address as well; a terminal does with its own key held, such as
Shift or Command.
[Links and copying](links-and-copy.md) says where links are shown.

## Rows that change

Give the rows a name of their own, and tables show them. The harbour log
below is one `rows` resource with one table looking at it.

```json
[{"op":"rows","id":"log","rows":[
   {"cells":["06:10","Lighthouse yawns"]},
   {"cells":["06:12","Fog, thick as soup"],"inks":["#8ab4f8","#ffffff"]}]},
 {"op":"table","id":"harbour","source":"log","follow":true,
  "columns":[{"title":"Time","width":8},{"title":"What happened"}]}]
```

`rows-write` puts more rows under the last one, or, with `first`, over the
ones that are there. Only the cells that differ are drawn again.

```json
{"op":"rows-write","id":"log","keep":500,
 "rows":[{"cells":["06:14","Gull steals sandwich"]}]}
```

- `keep` holds on to so many of the last rows and lets the oldest go.
- `follow` moves the table along while its last row is in view. Scroll up to
  read, and it stays with you; scroll back down, and it follows again.
- A row takes `links`, `inks` and `grounds` beside its `cells`, one per
  column: an address, the ink, and the color under it. An empty address leads
  nowhere, and a color with no alpha leaves the cell as its row is.
- `columns` says how many cells a row has when there is no row yet to tell.
- The selection stays with its row while others arrive or the order changes.

A list or a log is the same thing without headings. `bare` leaves them out:

```json
{"op":"table","id":"diary","source":"log","follow":true,"bare":true,
 "columns":[{"title":"Time","width":8},{"title":"What happened"}]}
```

An application with rows of its own registers a `row-source` callback, and the
resource names it in `source`. The table reads the rows on the screen and no
others. `rows-write` leaves such rows alone: the application has them.

## What it tells you

- `row-selected` carries the display index as its value. A table with a
  `source` adds a payload, `row`: which of the source's rows that is, however
  the table has sorted them. With `selectCells` the payload says `column` too.
  A rule that asks gets the row's words as well: `/text` is its first cell,
  `/cells/2` its third.
- `scroll-changed` carries the first display row.
- `sort-changed` carries the column index and a payload containing
  `order`, either `ascending` or `descending`.
- `column-resized` carries the column index and a payload with its `width`.
- `columns-scrolled` carries how many columns are scrolled off.

A paged document declares a total `rowCount` and supplies only its
current `rows`, starting at `pageStart`. Positions outside the page are
blank. A feed can handle the scroll, selection and sort events, then
send the requested page. Set `sort` alongside a page when giving it an
explicit order. A registered `table-row` callback in `readRow` supplies
the rows directly by display index and sort order. Set `rowCount` and
leave `rows` empty when using it. A `table-row` callback in `readLinks` gives
the addresses of those rows the same way.

## In an application

Include [`<argand/table.h>`](../../include/argand/table.h) and mount with
`argand_table_mount`. Literal cells are a flat row-major array of
`ArgandByteView` values. The table owns a copy of the array's text. A
row callback borrows its application context and supplies one view per
column for each visible row. Return an error to keep the previous
published frame.

`argand_table_set` updates state silently. To feed pages, publish a
frame and read the committed range with `argand_table_view`. Supply that
range in `argand_table_configure` and publish again. A configure keeps the
node and its focus. An absent state keeps the previous selection and sort
where they still fit. A sort initiated by the visitor clears the selected
display index and opens the first page. Read user intents with
`argand_tree_peek_event_intent` and `argand_table_event_decode`.

### One source of rows

[`<argand/rows.h>`](../../include/argand/rows.h) has the rows on their own:
`ArgandRowSource` is a count, a way to read, and a list of who is looking.
Put it in `ArgandTableOptions.source`.

```c
ArgandRowSource *rows;
argand_row_source_create(NULL, &(ArgandRowSourceOptions){.columns = 2, .rows = 1000000, .read = read_rows, .user = harbour}, &rows);
argand_table_mount(tree, parent, NULL, &(ArgandTableOptions){.columns = columns, .column_count = 2, .source = rows}, &table);
```

The `read` function is given an `ArgandRowRead`: which rows, which columns, and
the cells to fill. Say `argand_row_source_changed` when some of them are not
what they were and `argand_row_source_resize` when there are more or fewer.
Every table that shows the source draws those cells again and leaves the rest.
Without a `read` the source keeps the rows itself, written with
`argand_row_source_write`.

A source that can sort sets `sorts` and is given the order. For any other the
table reads the column and does it: up to 65,536 rows at once, more of them in
steps of `argand_tree_tick`, so a million rows never hold up a frame. They stand
as they were until it is done, and `ArgandTableView.sorting` says so meanwhile.
`argand_table_row` tells which row of the source a display index is.

Destroy the source when you like. Tables that showed it are then empty.

Use `MountTable` in Go, `mount_table` in Rust and Python, or `mountTable`
in TypeScript for literal data and pages. Each binding can also use the
same scene command.

| Setting | Stock value |
| --- | --- |
| Preferred body rows | 12 |
| Maximum columns | 64 |
| Maximum resident rows | 65,536 |
| Maximum bytes per cell or title | 1,024 |
| Position mark | off |
| Following new rows | off |
| Headings | shown |

The preferred height guides layout. The assigned viewport determines how
many rows are shown. The resident row limit applies to supplied text
arrays and can be raised independently of the total indexed row count.
