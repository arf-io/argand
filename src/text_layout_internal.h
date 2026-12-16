#ifndef ARGAND_INTERNAL_TEXT_LAYOUT_H
#define ARGAND_INTERNAL_TEXT_LAYOUT_H

#include <argand/text_layout.h>

bool argand_text_layout_options_valid(const ArgandTextLayoutOptions *options);
ArgandWidthPolicy argand_text_layout_width_policy(const ArgandTextLayout *layout);

#endif
