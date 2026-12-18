//go:build argand_graph

package argand

/*
#include <argand/graph.h>

*/
import "C"

import "unsafe"

func init() { linked.graph = true }

type GraphLayout uint32

const (
	GraphLayered GraphLayout = C.ARGAND_GRAPH_LAYERED
	GraphRadial  GraphLayout = C.ARGAND_GRAPH_RADIAL
	GraphForce   GraphLayout = C.ARGAND_GRAPH_FORCE
)

type GraphNode struct {
	ID     uint64
	Pinned bool
	X, Y   float64
}

type GraphEdge struct {
	ID, Source, Target uint64
	Directed           bool
}

// Graph is a graph and how it is laid out. MaxNodes, MaxEdges and
// MaxIterations are the most it takes; zero is the stock 512, 4096 and 64.
type Graph struct {
	Nodes           []GraphNode
	Edges           []GraphEdge
	Layout          GraphLayout
	ForceIterations uint32
	Preferred       Size
	MaxNodes        uint32
	MaxEdges        uint32
	MaxIterations   uint32
}

func orStock(value uint32, stock uint32) int {
	if value == 0 {
		return int(stock)
	}
	return int(value)
}

func (graph Graph) native(arena *RawArena) (C.ArgandGraphData, C.ArgandGraphLayoutOptions, error) {
	if len(graph.Nodes) > orStock(graph.MaxNodes, C.ARGAND_GRAPH_MAX_NODES) || len(graph.Edges) > orStock(graph.MaxEdges, C.ARGAND_GRAPH_MAX_EDGES) {
		return C.ArgandGraphData{}, C.ArgandGraphLayoutOptions{}, OutOfRange
	}
	nodes, err := nativeSlice[C.ArgandGraphNode](arena, len(graph.Nodes))
	if err != nil {
		return C.ArgandGraphData{}, C.ArgandGraphLayoutOptions{}, err
	}
	for index, node := range graph.Nodes {
		nodes[index] = C.ArgandGraphNode{id: C.ArgandGraphId(node.ID), pinned: C.bool(node.Pinned),
			position: C.ArgandPoint{x: C.double(node.X), y: C.double(node.Y)}}
	}
	edges, err := nativeSlice[C.ArgandGraphEdge](arena, len(graph.Edges))
	if err != nil {
		return C.ArgandGraphData{}, C.ArgandGraphLayoutOptions{}, err
	}
	for index, edge := range graph.Edges {
		edges[index] = C.ArgandGraphEdge{id: C.ArgandGraphId(edge.ID), source: C.ArgandGraphId(edge.Source),
			target: C.ArgandGraphId(edge.Target), directed: C.bool(edge.Directed)}
	}
	data := C.ArgandGraphData{nodes: unsafe.SliceData(nodes), node_count: C.size_t(len(nodes)),
		edges: unsafe.SliceData(edges), edge_count: C.size_t(len(edges))}
	layout := C.ArgandGraphLayoutOptions{kind: C.ArgandGraphLayoutKind(graph.Layout),
		force_iterations: C.uint32_t(graph.ForceIterations), max_nodes: C.uint32_t(graph.MaxNodes),
		max_edges: C.uint32_t(graph.MaxEdges), max_iterations: C.uint32_t(graph.MaxIterations)}
	return data, layout, nil
}

// MountGraph mounts an optional graph leaf with default view styling.
func (tree *Tree) MountGraph(parent Node, mount MountOptions, graph Graph) (Node, error) {
	return tree.MountGraphView(parent, mount, GraphViewOptions{Graph: graph})
}

// SetGraph replaces the graph data and layout with default view styling.
func (tree *Tree) SetGraph(node Node, graph Graph) error {
	return tree.SetGraphView(node, GraphViewOptions{Graph: graph})
}
