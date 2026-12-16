#ifndef ARGAND_GRAPHEME_INTERNAL_H
#define ARGAND_GRAPHEME_INTERNAL_H

#include <argand/base.h>

/* Both slices contain valid UTF-8. The left slice is a single grapheme
 * or an ASCII cell fallback. Only the first scalar of the right is read. */
bool argand_grapheme_separates(ArgandByteView left, ArgandByteView right);

#endif
