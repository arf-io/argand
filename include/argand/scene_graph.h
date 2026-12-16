#ifndef ARGAND_SCENE_GRAPH_H
#define ARGAND_SCENE_GRAPH_H

#include <argand/graph.h>
#include <argand/scene.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register the "graph" element op (a graph view) with a scene. It lives in
 * the graph library and uses only the public scene API. */
ArgandResult argand_scene_register_graph(ArgandScene *scene);

#ifdef __cplusplus
}
#endif
#endif
