/* The catalog vocabulary's ops whose art is the float family's: the
 * simulation ops (glue/simulation.c), drawn by the simulation view with the
 * surface-flow-float example's formulas, compiled here where they are. */
#include "vocabulary.h"

#include "../../../examples/surface-flow-float/scene.h"

#include "simulation.c"

/* A catalog material's ink at rest: l 0.76,
 * c 0.08 and hue 55 (material 1), 190 (2) or 290 (0 and 3). */
static uint32_t material_ink(int material)
{
    return material_color(.76, .08, material == 1 ? 55 : material == 2 ? 190 : 290);
}

ArgandResult catalog_register_float(ArgandScene *scene, CatalogMaterialStatic material_static)
{
    return register_simulation(scene, &flow_math, material_static);
}
