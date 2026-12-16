/* A person's own colours, between looks.c, which keeps them, and the sheet, where they are made. */
#ifndef ARGAND_GALLERY_LOOK_OWN_H
#define ARGAND_GALLERY_LOOK_OWN_H

#include <argand/page_palette.h>

enum { LOOK_OWN = 16 };
typedef struct LookStory { int number; ArgandRgba roles[ARGAND_PAGE_ROLES]; } LookStory;
typedef struct LookOwn { LookStory stories[LOOK_OWN]; int count; } LookOwn;
LookOwn *looks_own(void);

#endif
