//go:build argand_spatial

package argand

/*
#include <argand/scene_spatial.h>
*/
import "C"

func init() {
	optionalSceneRegistrations = append(optionalSceneRegistrations,
		func(scene *C.ArgandScene) C.ArgandResult { return C.argand_scene_register_spatial(scene) })
}
