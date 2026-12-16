//go:build argand_simulation && argand_spatial

package argand

/*
#include <argand/scene_simulation.h>
*/
import "C"

func init() {
	optionalSceneRegistrations = append(optionalSceneRegistrations,
		func(scene *C.ArgandScene) C.ArgandResult { return C.argand_scene_register_simulation(scene) })
}
