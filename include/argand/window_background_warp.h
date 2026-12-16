#ifndef ARGAND_WINDOW_BACKGROUND_WARP_H
#define ARGAND_WINDOW_BACKGROUND_WARP_H

#include <argand/backdrop.h>
#include <argand/window_background.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- The warp background's starfield (spatial library) -----------------
 *
 * Two backdrop layers: a paint layer drawing the window background through
 * argand_window_background_shade on the view's clock, then 420 seeded stars
 * flying toward the camera at 5 units a second in a 100-unit box that wraps
 * around it, each with a 65 ms trail, in the background palette's inks at
 * hues 170 to 330, brighter and larger ('*', U+2219, U+00B7) as they near.
 * The stars project with a radian-series basis and a horizontal field of
 * view, rows counted twice. Draw them with argand_backdrop_render under any
 * camera; the layers borrow the background, which must outlive them. With
 * the `warp` style the paint layer is the field without twinkling cells.
 *
 * A background of the observatory variant flies its own starfield instead:
 * 420 stars in an 80-unit box carried toward +Z at 5 units a second, hues
 * 190 to 320, fading from full to 0.15 over 55 units, each a trail toward
 * where it will be 65 ms on when that projects and a braille dot otherwise,
 * projected with the camera at the origin turned by -yaw, -pitch and -roll
 * (argand_sin, argand_cos, argand_tan), depths 0.2 to 150. */
enum { ARGAND_WINDOW_WARP_LAYERS = 2 };
ArgandResult argand_window_background_warp(ArgandWindowBackground *background, ArgandBackdropLayer layers[ARGAND_WINDOW_WARP_LAYERS]);

#ifdef __cplusplus
}
#endif
#endif
