#ifndef ARGAND_EDITOR_INTERNAL_H
#define ARGAND_EDITOR_INTERNAL_H

#include <argand/editor.h>

bool argand_editor_is_read_only(const ArgandEditor *editor);
bool argand_editor_is_single_line(const ArgandEditor *editor);
uint64_t argand_editor_change_serial(const ArgandEditor *editor);
const ArgandEditorBinding *argand_editor_match_key(const ArgandEditorKeyMap *map, ArgandKeyInput key);

#endif
