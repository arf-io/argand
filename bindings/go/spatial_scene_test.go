//go:build argand_spatial

package argand

import (
	"math"
	"testing"
)

var (
	modelWhite = Color{255, 255, 255, 255}
	modelView  = SpatialRasterOptions{Projection: SpatialProjection{Kind: SpatialPerspective, HalfWidth: 1,
		HalfHeight: 1, NearDepth: 1, FarDepth: 100}, Samples: Size{4, 4}, Background: Color{0, 0, 0, 255}}
)

// A screen-filling quad at view depth, as two triangles.
func modelWall(t *testing.T, depth float64, vertexColors, faceColors []Color) *SpatialMesh {
	t.Helper()
	mesh, err := NewSpatialMesh(SpatialMeshData{
		Vertices: []SpatialVertex{{Position: Vec3{-9, -9, -depth}}, {Position: Vec3{9, -9, -depth}},
			{Position: Vec3{9, 9, -depth}}, {Position: Vec3{-9, 9, -depth}}},
		Faces:        []SpatialFace{{Indices: [3]uint32{0, 1, 2}, PrimitiveID: 10}, {Indices: [3]uint32{0, 2, 3}, PrimitiveID: 11}},
		VertexColors: vertexColors, FaceColors: faceColors})
	return must(t, mesh, err)
}

func rasterAt(t *testing.T, raster *SpatialRaster, x, y int32) SpatialRasterSample {
	t.Helper()
	sample, err := raster.Sample(Point{x, y})
	return must(t, sample, err)
}

func rasterize(t *testing.T, options SpatialRasterOptions, instances ...SpatialMeshInstance) *SpatialRaster {
	t.Helper()
	raster, err := RasterizeSpatial(options, instances)
	return must(t, raster, err)
}

func TestSpatialMeshColorsAndOBJColors(t *testing.T) {
	mesh := modelWall(t, 2, nil, []Color{{200, 0, 0, 255}, {0, 0, 200, 255}})
	defer mesh.Close()
	data, err := mesh.Data()
	mustOK(t, err)
	if len(data.FaceColors) != 2 || data.FaceColors[1].Blue != 200 || data.VertexColors != nil {
		t.Fatalf("mesh colors = %+v %+v", data.FaceColors, data.VertexColors)
	}
	raster := rasterize(t, modelView, SpatialMeshInstance{Mesh: mesh, ObjectID: 1, Tint: modelWhite})
	defer raster.Close()
	if lower := rasterAt(t, raster, 3, 3); lower.Color.Red != 200 || lower.PrimitiveID != 10 {
		t.Fatalf("lower right = %+v", lower)
	}
	if upper := rasterAt(t, raster, 0, 0); upper.Color.Blue != 200 || upper.PrimitiveID != 11 {
		t.Fatalf("upper left = %+v", upper)
	}
	corners := []Color{{255, 0, 0, 255}, {0, 0, 255, 255}, {0, 0, 255, 255}, {255, 0, 0, 255}}
	interpolated := modelWall(t, 9, corners, nil)
	defer interpolated.Close()
	gradient := rasterize(t, modelView, SpatialMeshInstance{Mesh: interpolated, Tint: modelWhite})
	defer gradient.Close()
	left, right := rasterAt(t, gradient, 0, 2).Color, rasterAt(t, gradient, 3, 2).Color
	if left.Red <= right.Red || right.Blue <= left.Blue {
		t.Fatalf("vertex colors did not interpolate: %+v %+v", left, right)
	}

	obj, err := DecodeSpatialOBJ("v 0 0 0 1 0 0\nv 1 0 0\nv 0 1 0 0 0.5 1\nf 1 2 3\n")
	mustOK(t, err)
	defer obj.Close()
	data, err = obj.Data()
	mustOK(t, err)
	if data.VertexColors[0] != (Color{255, 0, 0, 255}) || data.VertexColors[2].Green != 128 || data.VertexColors[2].Blue != 255 {
		t.Fatalf("OBJ vertex colors = %+v", data.VertexColors)
	}
	if _, err := DecodeSpatialOBJ("v 0 0 0 1 0\n"); err != InvalidArgument {
		t.Fatalf("partial color = %v", err)
	}
	nonplanar := "v 0 0 0\nv 1 0 0\nv 1 1 1\nv 0 1 0\nf 1 2 3 4\n"
	loose, err := DecodeSpatialOBJ(nonplanar)
	mustOK(t, err)
	loose.Close()
	if _, err := DecodeSpatialOBJWith(nonplanar, SpatialOBJOptions{StrictPolygons: true}); err != InvalidArgument {
		t.Fatalf("strict nonplanar polygon = %v", err)
	}
	// The limits are settings: 1.25 is four bytes, and the quad has four corners.
	if _, err := DecodeSpatialOBJWith("v 1.25 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", SpatialOBJOptions{MaxNumberBytes: 3}); err != OutOfRange {
		t.Fatalf("a number past three bytes = %v", err)
	}
	if _, err := DecodeSpatialOBJWith(nonplanar, SpatialOBJOptions{MaxFaceVertices: 3}); err != OutOfRange {
		t.Fatalf("a face past three corners = %v", err)
	}
	four, err := DecodeSpatialOBJWith(nonplanar, SpatialOBJOptions{MaxFaceVertices: 4})
	mustOK(t, err)
	four.Close()
}

func TestSpatialTranslucentLayers(t *testing.T) {
	back, glass, veil := modelWall(t, 6, nil, nil), modelWall(t, 3, nil, nil), modelWall(t, 2, nil, nil)
	defer back.Close()
	defer glass.Close()
	defer veil.Close()
	draws := []SpatialMeshInstance{
		{Mesh: glass, ObjectID: 2, Owner: 22, Tint: Color{0, 0, 255, 128}},
		{Mesh: back, ObjectID: 1, Owner: 11, Tint: Color{255, 0, 0, 255}},
		{Mesh: veil, ObjectID: 3, Owner: 33, Tint: Color{0, 255, 0, 64}}}
	options := modelView
	options.Composite = &CompositeOptions{Space: ColorSRGB}
	near := func(got, want uint8) bool { return math.Abs(float64(got)-float64(want)) <= 2 }
	raster := rasterize(t, options, draws...)
	sample := rasterAt(t, raster, 1, 1)
	raster.Close()
	if sample.ObjectID != 3 || sample.Owner != 33 || sample.Depth != 2 ||
		!near(sample.Color.Red, 96) || !near(sample.Color.Blue, 96) || !near(sample.Color.Green, 64) {
		t.Fatalf("layered sample = %+v", sample)
	}
	options.Layers = 1
	raster = rasterize(t, options, draws...)
	sample = rasterAt(t, raster, 1, 1)
	raster.Close()
	if sample.ObjectID != 3 || !near(sample.Color.Red, 191) || sample.Color.Blue > 2 {
		t.Fatalf("one layer = %+v", sample)
	}
	options.Layers = 17
	if _, err := RasterizeSpatial(options, draws); err != InvalidArgument {
		t.Fatalf("17 layers = %v", err)
	}
}

func TestSpatialLinesPointsLightAndShade(t *testing.T) {
	back := modelWall(t, 6, nil, nil)
	defer back.Close()
	draw := SpatialMeshInstance{Mesh: back, ObjectID: 1, Tint: Color{40, 40, 40, 255}}
	options := modelView
	options.Samples = Size{8, 8}
	options.Lines = []SpatialLines{{Points: []Vec3{{-3, 2.25, -3}, {3, 2.25, -3}, {-8, -5.25, -7}, {8, -5.25, -7}},
		Colors: []Color{{255, 0, 0, 255}, {0, 0, 255, 255}, modelWhite, modelWhite}, ObjectID: 7, Owner: 70}}
	options.Points = []SpatialPoints{{Points: []Vec3{{0, 0, -2}, {0, 0, -9}}, Color: Color{0, 255, 0, 255}, ObjectID: 8, Owner: 80}}
	raster := rasterize(t, options, draw)
	if sample := rasterAt(t, raster, 0, 1); sample.ObjectID != 7 || sample.Owner != 70 || sample.Depth != 3 || sample.Color.Red <= 200 {
		t.Fatalf("near line = %+v", sample)
	}
	if far := rasterAt(t, raster, 3, 7); far.ObjectID != 1 {
		t.Fatal("the far line is not hidden")
	}
	lit := 0
	for y := int32(0); y < 8; y++ {
		for x := int32(0); x < 8; x++ {
			if rasterAt(t, raster, x, y).ObjectID == 8 {
				lit++
			}
		}
	}
	raster.Close()
	if lit != 1 {
		t.Fatalf("point lit %d samples", lit)
	}
	options.Points[0].Radius = 2
	raster = rasterize(t, options, draw)
	lit = 0
	for y := int32(0); y < 8; y++ {
		for x := int32(0); x < 8; x++ {
			if rasterAt(t, raster, x, y).ObjectID == 8 {
				lit++
			}
		}
	}
	raster.Close()
	if lit != 12 {
		t.Fatalf("disc lit %d samples", lit)
	}

	wall := modelWall(t, 4, nil, nil)
	defer wall.Close()
	plain := SpatialMeshInstance{Mesh: wall, ObjectID: 1, Tint: Color{200, 200, 200, 255}}
	lighting := modelView
	lighting.Light = SpatialLight{Direction: Vec3{1, 0, 0}, Ambient: .25}
	raster = rasterize(t, lighting, plain)
	dim := rasterAt(t, raster, 1, 1).Color.Red
	raster.Close()
	if dim <= 90 || dim >= 120 {
		t.Fatalf("grazing light = %d", dim)
	}
	calls := 0
	shaded := modelView
	shaded.Shade = func(fragment SpatialFragment) (Color, error) {
		calls++
		if fragment.Kind != SpatialTriangleFragment || fragment.Normal.Z <= .99 {
			return Color{}, InvalidArgument
		}
		if (fragment.Sample.X+fragment.Sample.Y)%2 != 0 {
			return Color{}, nil
		}
		return Color{9, 8, 7, 255}, nil
	}
	raster = rasterize(t, shaded, plain)
	defer raster.Close()
	if calls < 16 || rasterAt(t, raster, 0, 0).Color.Red != 9 || rasterAt(t, raster, 1, 0).Covered {
		t.Fatalf("Go shade: %d calls, %+v %+v", calls, rasterAt(t, raster, 0, 0), rasterAt(t, raster, 1, 0))
	}
	frame, err := raster.FrameWith(SampleOptions{Mode: GlyphsBraille, Average: AverageLast})
	mustOK(t, err)
	frame.Close()
}

const modelCube = "v -1 -1 -1 1 0 0\nv 1 -1 -1 1 0 0\nv 1 1 -1 0 1 0\nv -1 1 -1 0 1 0\n" +
	"v -1 -1 1 0 0 1\nv 1 -1 1 0 0 1\nv 1 1 1 1 1 0\nv -1 1 1 1 1 0\n" +
	"f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n"

func TestMountedModelView(t *testing.T) {
	mesh, err := DecodeSpatialOBJ(modelCube)
	mustOK(t, err)
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	size := Size{24, 12}
	ink := func() int {
		count := 0
		for y := int32(0); y < int32(size.Rows); y++ {
			for x := int32(0); x < int32(size.Columns); x++ {
				if len(publishedCell(t, tree, x, y).Glyph) > 1 {
					count++
				}
			}
		}
		return count
	}
	options := DefaultModelViewOptions(mesh)
	node, err := tree.MountModelView(Node{}, MountOptions{Enabled: true, HitTestable: true}, options)
	mustOK(t, err)
	// The tree keeps the mesh alive after the caller closes it.
	mesh.Close()
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(size))
	faces := ink()
	if faces <= 40 || faces >= 24*12 {
		t.Fatalf("faces ink = %d", faces)
	}
	hit, found, err := tree.ModelViewHit(node, Point{12, 6})
	if err != nil || !found || hit.Sample.ObjectID != 1 || hit.Sample.Depth <= 0 {
		t.Fatalf("centre hit = %+v %v %v", hit, found, err)
	}
	if _, found, err := tree.ModelViewHit(node, Point{0, 0}); err != nil || found {
		t.Fatal("corner hit")
	}
	if _, err := tree.MountModelView(Node{}, skinDisplay, options); err != StaleReference {
		t.Fatalf("mounting a closed mesh = %v", err)
	}

	again, err := DecodeSpatialOBJ(modelCube)
	mustOK(t, err)
	defer again.Close()
	options.Mesh, options.Draw = again, ModelWire
	mustOK(t, tree.SetModelView(node, options))
	mustOK(t, tree.Publish(size))
	wire := ink()
	if wire <= 10 || wire >= faces {
		t.Fatalf("wire ink = %d of %d", wire, faces)
	}
	if mesh.state.native != nil {
		t.Fatal("the replaced mesh was not released")
	}
	options.Draw = ModelPoints
	mustOK(t, tree.SetModelView(node, options))
	mustOK(t, tree.Publish(size))
	if dots := ink(); dots < 4 || dots >= wire {
		t.Fatalf("points ink = %d", dots)
	}

	options = DefaultModelViewOptions(again)
	options.TurnPerSecond = 1
	mustOK(t, tree.SetModelView(node, options))
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(size))
	if next, _ := tree.NextUpdate(); !next.Scheduled || next.At != 16666 {
		t.Fatalf("turn cadence = %+v", next)
	}
	before, _, _ := tree.ModelViewHit(node, Point{12, 6})
	mustOK(t, tree.Tick(700000, MotionFull))
	mustOK(t, tree.Publish(size))
	after, found, _ := tree.ModelViewHit(node, Point{12, 6})
	if !found || math.Abs(after.Sample.Depth-before.Sample.Depth) <= 1e-6 {
		t.Fatal("turning did not change the frame")
	}
	options.Draw = 9
	if err := tree.SetModelView(node, options); err != InvalidArgument {
		t.Fatalf("unknown draw = %v", err)
	}
	mustOK(t, tree.Remove(node))
	if len(tree.state.leases) != 0 {
		t.Fatal("removed model view kept its lease")
	}
}

func TestModelViewGestures(t *testing.T) {
	mesh, err := DecodeSpatialOBJ(modelCube)
	mustOK(t, err)
	defer mesh.Close()
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	options := DefaultModelViewOptions(mesh)
	node, err := tree.MountModelView(Node{}, MountOptions{Enabled: true, HitTestable: true}, options)
	mustOK(t, err)
	mustOK(t, tree.Publish(Size{40, 20}))
	touch := func(kind EventKind, x int32) {
		t.Helper()
		input := PointerInput{ID: 1, Position: Point{X: x, Y: 10}, HasPosition: true, Device: FingerPointer}
		if kind != PointerMoveEvent {
			input.Button = uint32(PrimaryButton)
		}
		if kind != PointerUpEvent {
			input.Pressed = uint32(PrimaryButton)
		}
		_, err := tree.Dispatch(1, Input{Kind: kind, Pointer: input}, DispatchPolicy{})
		mustOK(t, err)
		mustOK(t, tree.Publish(Size{40, 20}))
	}
	drag := func() ModelOrbit {
		t.Helper()
		touch(PointerDownEvent, 10)
		touch(PointerMoveEvent, 20)
		touch(PointerUpEvent, 20)
		orbit, err := tree.ModelViewOrbit(node)
		mustOK(t, err)
		return orbit
	}
	if orbit := drag(); orbit != (ModelOrbit{Zoom: 1}) {
		t.Fatalf("nothing was asked for, and the orbit is %+v", orbit)
	}
	options.Gestures = ModelGestureTurn | ModelGestureZoom | ModelGestureReturn | ModelGestureMouse
	mustOK(t, tree.SetModelView(node, options))
	if orbit := drag(); math.Abs(orbit.Azimuth+math.Pi/4) > 1e-9 || orbit.Elevation != 0 || orbit.Zoom != 1 {
		t.Fatalf("a quarter of the width turned it %+v", orbit)
	}
	mustOK(t, tree.SetModelViewOrbit(node, ModelOrbit{Elevation: .25, Zoom: 2}))
	if orbit, err := tree.ModelViewOrbit(node); err != nil || orbit != (ModelOrbit{Elevation: .25, Zoom: 2}) {
		t.Fatalf("the orbit put there is %+v %v", orbit, err)
	}
	if err := tree.SetModelViewOrbit(node, ModelOrbit{}); err != InvalidArgument {
		t.Fatalf("a zoom of nothing = %v", err)
	}
}

// A model that mirrors the nearest backdrop beneath it, one it names, or none.
func TestModelViewMirror(t *testing.T) {
	mesh, err := DecodeSpatialOBJ(modelCube)
	mustOK(t, err)
	defer mesh.Close()
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	mount := MountOptions{Enabled: true}
	stack, err := tree.MountBoxLayout(Node{}, mount, BoxLayout{Box: Box{Kind: BoxStack}, Fallback: BoxItem{
		Columns: Extent{Min: skySize.Columns, Max: skySize.Columns, Bounded: true}, Rows: Extent{Min: skySize.Rows, Max: skySize.Rows, Bounded: true}}})
	mustOK(t, err)
	stars, err := tree.MountBackdrop(stack, mount, starOptions(lattice(StarStyle{}), 0))
	mustOK(t, err)
	_, err = tree.MountBackdrop(stack, mount, BackdropOptions{View: skyView(0)})
	mustOK(t, err)
	options := DefaultModelViewOptions(mesh)
	if options.Mirror.Strength != 0 || !options.Mirror.Backdrop.IsZero() {
		t.Fatalf("a model mirrors unasked: %+v", options.Mirror)
	}
	node, err := tree.MountModelView(stack, mount, options)
	mustOK(t, err)
	mustOK(t, tree.Tick(0, MotionFull))
	look := func(mirror ModelMirror) skyShot {
		options.Mirror = mirror
		mustOK(t, tree.SetModelView(node, options))
		mustOK(t, tree.Publish(skySize))
		frame, err := tree.Frame()
		mustOK(t, err)
		return shotOf(t, frame.Cell)
	}
	plain, dark, starry := look(ModelMirror{}), look(ModelMirror{Strength: 1}), look(ModelMirror{1, stars})
	if sameShots(plain, dark) || sameShots(dark, starry) || sameShots(plain, starry) {
		t.Fatal("the mirror does not show what it is given")
	}
	if !sameShots(plain, look(ModelMirror{0, stars})) {
		t.Fatal("no strength is not no mirror")
	}
	other, err := NewTree()
	mustOK(t, err)
	defer other.Close()
	foreign, err := other.MountBackdrop(Node{}, mount, starOptions(lattice(StarStyle{}), 0))
	mustOK(t, err)
	for _, wrong := range []ModelMirror{{Strength: 1.5}, {Strength: -1}, {1, node}, {1, foreign}} {
		options.Mirror = wrong
		if err := tree.SetModelView(node, options); err != InvalidArgument {
			t.Fatalf("%+v = %v", wrong, err)
		}
	}
}
