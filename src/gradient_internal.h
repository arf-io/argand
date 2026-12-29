#ifndef ARGAND_INTERNAL_GRADIENT_H
#define ARGAND_INTERNAL_GRADIENT_H

#include <argand/gradient_fill.h>

/* What argand_surface_fill_gradient refuses of a fill, whatever the rectangle. */
ArgandResult argand_gradient_fill_check(const ArgandGradientFill *fill);
/* The same fill, and FOREGROUND colors only the characters of one owner; zero is everybody's. */
ArgandResult argand_gradient_fill_owned(const ArgandSurfaceView *view, ArgandCellRect rect, const ArgandGradientFill *fill, ArgandOwnerToken inks);

#endif
