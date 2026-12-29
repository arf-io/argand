/* Tables and long lists in the parts that show them (docs/PROJECTS.md). No value of a scene
 * holds one, so in a project the option that takes the rows says where they come from,
 *   {"table": ID}, {"table": ID, "column": COLUMN} or with "as": "points",
 * and the screen gets them written: by the player, and on the stage by flow.c. */
#ifndef ARGAND_STUDIO_TABLES_H
#define ARGAND_STUDIO_TABLES_H

#include <stdbool.h>

/* What a list of a part is made of: rows of cells, texts, numbers or points. */
typedef enum TableAs { TABLE_ROWS, TABLE_TEXTS, TABLE_NUMBERS, TABLE_POINTS } TableAs;

/* The steps of a screen with every such option as the rows it starts with, and tables (may be NULL): one entry for each,
 * {"table","part","field","column","as"} for the player, with the "op" of the part besides. steps is taken and freed. */
char *tables_split(char *steps, const char *shared, char **tables);
/* What a part takes, of the value of the field: rows as [{"cells": [...]}], or a column. NULL: it is no list. */
char *tables_shown(const char *value, int column, TableAs as);
/* The same for an entry of tables, and the entry's field. */
char *tables_entry_shown(const char *entry, const char *shared, const char *value);

#endif
