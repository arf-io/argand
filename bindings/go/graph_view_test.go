//go:build argand_graph

package argand

import "testing"

func TestGraphSnapshotAndPublishedSelection(t *testing.T) {
	const left, right, edge uint64 = 1<<63 + 1, 1<<63 + 2, ^uint64(0)
	graph := Graph{
		Nodes: []GraphNode{{ID: right, Pinned: true, X: .75, Y: .5}, {ID: left, Pinned: true, X: .25, Y: .5}},
		Edges: []GraphEdge{{ID: edge, Source: left, Target: right, Directed: true}},
	}
	snapshot, err := graph.LayoutSnapshot()
	mustOK(t, err)
	if len(snapshot.Nodes) != 2 || snapshot.Nodes[0] != graph.Nodes[1] ||
		len(snapshot.Edges) != 1 || snapshot.Edges[0] != graph.Edges[0] {
		t.Fatalf("layout snapshot = %+v", snapshot)
	}

	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	view := GraphViewOptions{Graph: graph, Labels: []GraphLabel{{Node: left, Text: "北"}}}
	node, err := tree.MountGraphView(Node{}, MountOptions{Enabled: true, Focusable: true, HitTestable: true}, view)
	mustOK(t, err)
	size := Size{Columns: 21, Rows: 5}
	mustOK(t, tree.Publish(size))
	checkHit := func(at Point, want GraphHit) {
		t.Helper()
		hit, err := tree.GraphHitAt(node, at)
		mustOK(t, err)
		if hit != want {
			t.Fatalf("hit %+v = %+v, want %+v", at, hit, want)
		}
	}
	for _, x := range []int32{7, 8} {
		checkHit(Point{X: x, Y: 2}, GraphHit{Kind: GraphHitNode, ID: left})
	}
	at := Point{X: 10, Y: 2}
	wantEdge := GraphHit{Kind: GraphHitEdge, ID: edge}
	checkHit(at, wantEdge)
	dispatch, err := tree.Dispatch(1, Input{Kind: PointerDownEvent, Pointer: PointerInput{
		ID: 1, Position: at, HasPosition: true, Button: PrimaryButton, Pressed: PrimaryButton,
	}}, DispatchPolicy{})
	mustOK(t, err)
	if !dispatch.Consumed {
		t.Fatal("pointer did not select the edge")
	}
	intent, found, err := tree.PeekEventIntent()
	mustOK(t, err)
	if !found {
		t.Fatal("no graph selection intent")
	}
	selected, err := DecodeGraphIntent(intent)
	mustOK(t, err)
	if selected != wantEdge {
		t.Fatalf("edge intent = %+v", selected)
	}
	if err := tree.SelectGraph(node, GraphHit{Kind: GraphHitNode, ID: 99}); err != InvalidArgument {
		t.Fatalf("unknown node selection = %v", err)
	}
	selected, err = tree.GraphSelection(node)
	mustOK(t, err)
	if selected != wantEdge {
		t.Fatalf("rejected selection replaced %+v", selected)
	}
	invalid := view
	invalid.Labels = []GraphLabel{{Node: left, Text: "\xff"}}
	if err := tree.SetGraphView(node, invalid); err != InvalidArgument {
		t.Fatalf("invalid label replacement = %v", err)
	}
	checkHit(at, wantEdge)
	view.Graph.Edges = nil
	mustOK(t, tree.SetGraphView(node, view))
	selected, err = tree.GraphSelection(node)
	mustOK(t, err)
	if selected != (GraphHit{}) {
		t.Fatalf("removed edge stays selected: %+v", selected)
	}
	checkHit(at, wantEdge)
	mustOK(t, tree.Publish(size))
	checkHit(at, GraphHit{})
}

func TestGraphLimits(t *testing.T) {
	nodes := make([]GraphNode, 600)
	for index := range nodes {
		nodes[index] = GraphNode{ID: uint64(index + 1)}
	}
	if _, err := (Graph{Nodes: nodes}).LayoutSnapshot(); err != OutOfRange {
		t.Fatalf("600 nodes with the stock limit = %v", err)
	}
	snapshot, err := (Graph{Nodes: nodes, MaxNodes: 600}).LayoutSnapshot()
	mustOK(t, err)
	if len(snapshot.Nodes) != 600 {
		t.Fatalf("600 nodes laid out as %d", len(snapshot.Nodes))
	}
	if _, err := (Graph{Nodes: nodes[:3], MaxNodes: 2}).LayoutSnapshot(); err != OutOfRange {
		t.Fatalf("3 nodes past a limit of 2 = %v", err)
	}
	if _, err := (Graph{Nodes: nodes[:2], Layout: GraphForce, ForceIterations: 70}).LayoutSnapshot(); err != OutOfRange {
		t.Fatalf("70 iterations with the stock limit = %v", err)
	}
	if _, err := (Graph{Nodes: nodes[:2], Layout: GraphForce, ForceIterations: 70, MaxIterations: 70}).LayoutSnapshot(); err != nil {
		t.Fatalf("70 iterations with a limit of 70 = %v", err)
	}

	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	long := make([]byte, 300)
	for index := range long {
		long[index] = 'a'
	}
	view := GraphViewOptions{Graph: Graph{Nodes: nodes[:1]}, Labels: []GraphLabel{{Node: 1, Text: string(long)}}}
	if _, err := tree.MountGraphView(Node{}, MountOptions{Enabled: true}, view); err != OutOfRange {
		t.Fatalf("a label of 300 bytes with the stock limit = %v", err)
	}
	view.MaxLabelBytes, view.MaxLabelColumns = 300, 40
	if _, err := tree.MountGraphView(Node{}, MountOptions{Enabled: true}, view); err != nil {
		t.Fatalf("a label of 300 bytes with a limit of 300 = %v", err)
	}
}

func TestAnEdgeLooksItsOwnWay(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	red, white := Color{Red: 255, Alpha: 255}, Color{Red: 255, Green: 255, Blue: 255, Alpha: 255}
	view := GraphViewOptions{Graph: Graph{
		Nodes: []GraphNode{{ID: 1, Pinned: true, X: 0, Y: .5}, {ID: 2, Pinned: true, X: 1, Y: .5}},
		Edges: []GraphEdge{{ID: 7, Source: 1, Target: 2}},
	}, EdgeLooks: []GraphEdgeLook{{Edge: 7, Color: red, Weight: 2, Label: "calls", PulseUs: 1900000, PulseColor: white}}}
	node, err := tree.MountGraphView(Node{}, MountOptions{Enabled: true}, view)
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(Size{Columns: 21, Rows: 1}))
	frame, err := tree.Frame()
	mustOK(t, err)
	for _, want := range []struct {
		x     int32
		glyph string
		color Color
	}{{1, "*", white}, {3, "━", red}, {8, "c", red}} {
		cell, err := frame.Cell(Point{X: want.x})
		mustOK(t, err)
		if cell.Glyph != want.glyph || cell.Style.Foreground != want.color {
			t.Fatalf("cell %d = %+v", want.x, cell)
		}
	}
	view.EdgeLooks[0].Edge = 8
	if err := tree.SetGraphView(node, view); err != InvalidArgument {
		t.Fatalf("the look of an edge that is not there = %v", err)
	}
	view.EdgeLooks = append(view.EdgeLooks, GraphEdgeLook{Edge: 7})
	if err := tree.SetGraphView(node, view); err != InvalidArgument {
		t.Fatalf("more looks than edges = %v", err)
	}
}
