//go:build argand_graph

package argand

/*
#include <argand/scene_graph.h>
*/
import "C"

func init() {
	optionalSceneRegistrations = append(optionalSceneRegistrations,
		func(scene *C.ArgandScene) C.ArgandResult { return C.argand_scene_register_graph(scene) })
}
