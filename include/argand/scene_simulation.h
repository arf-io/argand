#ifndef ARGAND_SCENE_SIMULATION_H
#define ARGAND_SCENE_SIMULATION_H

#include <argand/scene.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The simulation library's scene vocabulary, registered through the public
 * scene API: the "simulation-view" element, whose fields mirror
 * ArgandSimulationViewOptions (<argand/simulation_view.h>) so that a document
 * holds a whole simulation scene as data. Formulas are named callbacks:
 * "camera-math" providers for math and waveMath, a "particle-random"
 * function for random, a "simulation-painters" provider for the scene's
 * painters and a "simulation-emitter" provider per emitter (filling its
 * paint, paint_deposit and user). "environment" holds backdrop layers as the
 * backdrop and layer-view ops take them (backdrop-field, -stars, -cells and
 * -paint providers), "resolve" a "layer-resolve" cell rule. A later command for the same element
 * redefines the running simulation from the command's scene time
 * (argand_simulation_view_set_at), keeping what persists by id; snapshots carry
 * its whole running state. See docs/SCENE.md. */
ArgandResult argand_scene_register_simulation(ArgandScene *scene);

#ifdef __cplusplus
}
#endif
#endif
