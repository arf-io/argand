//go:build argand_spatial

package argand

import (
	"math"
	"strings"
	"testing"
)

// After tests/consumer/sky_motion.c: the stock star look as data, stock
// twinkling cells, a view that flies its plan, drift, a mounted backdrop that
// repaints itself and a scene document.

const skyW, skyH = 48, 16

var (
	skySize  = Size{skyW, skyH}
	skyColor = Color{4, 6, 14, 255}
	warm     = []Color{{255, 190, 120, 255}, {250, 120, 90, 255}, {255, 235, 170, 255}}
)

type skyShot []Cell

func shotOf(t *testing.T, read func(Point) (Cell, error)) skyShot {
	t.Helper()
	shot := make(skyShot, 0, skyW*skyH)
	for y := int32(0); y < skyH; y++ {
		for x := int32(0); x < skyW; x++ {
			cell, err := read(Point{x, y})
			mustOK(t, err)
			shot = append(shot, cell)
		}
	}
	return shot
}

// An empty sky cell is a space, or a block in the background's own color.
func drawn(cell Cell) bool {
	return cell.Glyph != "" && cell.Glyph != " " && cell.Style.Foreground != cell.Style.Background
}

func compareShots(a, b skyShot) (glyphs, inks, stars int) {
	for i := range a {
		if drawn(a[i]) {
			stars++
		}
		if a[i].Glyph != b[i].Glyph {
			glyphs++
		} else if drawn(a[i]) && a[i].Style.Foreground != b[i].Style.Foreground {
			inks++
		}
	}
	return
}

func sameShots(a, b skyShot) bool {
	glyphs, inks, _ := compareShots(a, b)
	return glyphs == 0 && inks == 0
}

func countDrawn(a skyShot) int {
	_, _, stars := compareShots(a, a)
	return stars
}

func skyView(time uint64) BackdropView {
	return BackdropView{Size: skySize, Time: time, Background: skyColor, FOVDegrees: 70}
}

func lattice(style StarStyle) *StarLayer {
	return &StarLayer{Source: StarsLattice, CellSize: 12, Radius: 80, PerCell: 2, Style: style}
}

func starOptions(layer *StarLayer, time uint64) BackdropOptions {
	return BackdropOptions{Layers: []BackdropLayer{{Stars: layer}}, View: skyView(time)}
}

func renderSky(t *testing.T, options BackdropOptions) skyShot {
	t.Helper()
	frame, err := NewOffscreenFrame(skySize)
	mustOK(t, err)
	defer frame.Close()
	mustOK(t, RenderBackdrop(options, frame))
	return shotOf(t, frame.Frame().Cell)
}

func refusedSky(t *testing.T, options BackdropOptions) bool {
	t.Helper()
	frame, err := NewOffscreenFrame(skySize)
	mustOK(t, err)
	defer frame.Close()
	return RenderBackdrop(options, frame) == InvalidArgument
}

func inPalette(c Color, palette []Color) bool {
	for _, p := range palette {
		alpha := (float64(c.Red) - float64(skyColor.Red)) / (float64(p.Red) - float64(skyColor.Red))
		at := func(sky, to, got uint8) bool {
			return math.Abs(float64(sky)+alpha*(float64(to)-float64(sky))-float64(got)) <= 2.5
		}
		if alpha > 0 && alpha <= 1.01 && at(skyColor.Green, p.Green, c.Green) && at(skyColor.Blue, p.Blue, c.Blue) {
			return true
		}
	}
	return false
}

func TestStockStarfieldIsStillWithoutAStyleAndChangesWithATwinkle(t *testing.T) {
	if BackdropAnimates(starOptions(lattice(StarStyle{}), 0)) {
		t.Fatal("an unstyled starfield animates")
	}
	still0 := renderSky(t, starOptions(lattice(StarStyle{}), 0))
	still1 := renderSky(t, starOptions(lattice(StarStyle{}), 3300000))
	if glyphs, inks, stars := compareShots(still0, still1); stars <= 20 || glyphs != 0 || inks != 0 {
		t.Fatalf("still sky changed: %d %d %d", glyphs, inks, stars)
	}
	lit := StarStyle{Twinkle: Twinkle{Shape: TwinkleSine, PeriodUs: 4000000, PeriodRangeUs: 5000000, Floor: .3, Peak: 1}}
	if !BackdropAnimates(starOptions(lattice(lit), 0)) {
		t.Fatal("a twinkling starfield does not animate")
	}
	lit0, lit1 := renderSky(t, starOptions(lattice(lit), 0)), renderSky(t, starOptions(lattice(lit), 1700000))
	if glyphs, inks, stars := compareShots(lit0, lit1); glyphs != 0 || inks <= stars/2 {
		t.Fatalf("twinkle: %d glyphs %d inks of %d", glyphs, inks, stars)
	}
	for i := range still0 {
		if drawn(still0[i]) && lit1[i].Style.Foreground.Red > still0[i].Style.Foreground.Red {
			t.Fatalf("cell %d brighter than steady", i)
		}
	}
	warmSky := renderSky(t, starOptions(lattice(StarStyle{Palette: warm, Glyph: '*'}), 0))
	for i, cell := range warmSky {
		if drawn(cell) != drawn(still0[i]) {
			t.Fatalf("cell %d drawn differently", i)
		}
		if drawn(cell) && (cell.Glyph != "*" || !inPalette(cell.Style.Foreground, warm)) {
			t.Fatalf("cell %d = %+v", i, cell)
		}
	}
	blue := renderSky(t, starOptions(lattice(StarStyle{Color: Color{90, 200, 255, 255}, Alpha: .5}), 0))
	for _, cell := range blue {
		if drawn(cell) && (cell.Style.Foreground.Blue <= cell.Style.Foreground.Red || cell.Style.Foreground.Blue > 14+(255-14)/2+1) {
			t.Fatalf("blue star = %+v", cell)
		}
	}
	peak := StarStyle{Color: Color{40, 40, 255, 255}, Peak: Color{255, 40, 40, 255},
		Twinkle: Twinkle{Shape: TwinkleSine, PeriodUs: 1000000, Floor: 1, Peak: 1}}
	reddish, bluish := 0, 0
	for _, cell := range renderSky(t, starOptions(lattice(peak), 250000)) {
		if drawn(cell) {
			if cell.Style.Foreground.Red > cell.Style.Foreground.Blue {
				reddish++
			} else {
				bluish++
			}
		}
	}
	if reddish <= 3 || bluish <= 3 {
		t.Fatalf("peak: %d reddish %d bluish", reddish, bluish)
	}
	for _, bad := range []StarStyle{{Alpha: 2}, {Glyph: 7}, {Twinkle: Twinkle{Shape: TwinkleSine, Floor: 3}}} {
		if !refusedSky(t, starOptions(&StarLayer{Style: bad}, 0)) {
			t.Fatalf("style %+v accepted", bad)
		}
	}
}

func TestCellLayerDrawsTheStockCellStarsItSamples(t *testing.T) {
	sky := CellStars{Seed: 7, Density: .1, Glyphs: []rune{0x2726, '+'}, Palette: warm,
		Twinkle: Twinkle{Shape: TwinklePulse, PeriodUs: 2600000, PeriodRangeUs: 5800000, Peak: .7}}
	options := func(time uint64) BackdropOptions {
		return BackdropOptions{Layers: []BackdropLayer{{Cells: &sky}}, View: skyView(time)}
	}
	if !BackdropAnimates(options(1300000)) {
		t.Fatal("twinkling cells do not animate")
	}
	a := renderSky(t, options(1300000))
	visibleNow, placed := 0, 0
	for y := int32(0); y < skyH; y++ {
		for x := int32(0); x < skyW; x++ {
			star, err := sky.Sample(1300000, x, y)
			mustOK(t, err)
			for time := uint64(0); time < 9000000; time += 200000 {
				ever, err := sky.Sample(time, x, y)
				mustOK(t, err)
				if ever.Visible {
					placed++
					break
				}
			}
			cell := a[y*skyW+x]
			if !drawn(cell) {
				continue
			}
			visibleNow++
			if !star.Visible || cell.Glyph != string(star.Glyph) {
				t.Fatalf("cell (%d, %d) = %+v, sampled %+v", x, y, cell, star)
			}
		}
	}
	if placed <= 45 || placed >= 115 || visibleNow == 0 || visibleNow >= placed {
		t.Fatalf("placed %d visible %d", placed, visibleNow)
	}
	if glyphs, inks, _ := compareShots(a, renderSky(t, options(2500000))); glyphs+inks == 0 {
		t.Fatal("cell stars did not change")
	}
	stock := func(time uint64) BackdropOptions {
		return BackdropOptions{Layers: []BackdropLayer{{Cells: &CellStars{}}}, View: skyView(time)}
	}
	if glyphs, inks, stars := compareShots(renderSky(t, stock(0)), renderSky(t, stock(5000000))); stars <= 5 || stars >= 60 ||
		glyphs != 0 || inks != 0 || BackdropAnimates(stock(0)) {
		t.Fatalf("stock cells: %d %d %d", glyphs, inks, stars)
	}
	if !refusedSky(t, BackdropOptions{Layers: []BackdropLayer{{Cells: &CellStars{Density: 1.5}}}, View: skyView(0)}) {
		t.Fatal("dense cell stars accepted")
	}
}

func flightSteps() []FlightStep {
	return []FlightStep{{Kind: FlightCruise, DurationUs: 2000000, Speed: 12},
		{Kind: FlightTurn, DurationUs: 2000000, Speed: 12, Degrees: 60, Bank: 20, Coordinated: true}}
}

func TestBackdropViewFliesItsPlanAndEqualsARenderAtTheComputedPose(t *testing.T) {
	plan := FlightPlan{Kind: FlightPlanSteps, Steps: flightSteps()}
	duration, err := plan.Duration()
	mustOK(t, err)
	if duration != 4000000 {
		t.Fatalf("duration %d", duration)
	}
	flying := func(time, exposure uint64, layer *StarLayer) BackdropOptions {
		options := starOptions(layer, time)
		options.View.Flight, options.View.FlightStartUs, options.View.ExposureUs = &plan, 500000, exposure
		options.View.Camera = CameraPose{Position: Vec3{500, 500, 500}} // not used: the plan flies
		return options
	}
	if !BackdropAnimates(flying(0, 0, lattice(StarStyle{}))) {
		t.Fatal("a flying view does not animate")
	}
	var frames []skyShot
	for _, time := range []uint64{0, 500000, 1500000, 3400000, 9000000} {
		flown := renderSky(t, flying(time, 0, lattice(StarStyle{})))
		elapsed := uint64(0)
		if time > 500000 {
			elapsed = time - 500000
		}
		pose, err := plan.Pose(elapsed)
		mustOK(t, err)
		manual := starOptions(lattice(StarStyle{}), time)
		manual.View.Camera = pose
		if !sameShots(flown, renderSky(t, manual)) {
			t.Fatalf("flown frame at %d differs from the computed pose", time)
		}
		frames = append(frames, flown)
	}
	if !sameShots(frames[0], frames[1]) {
		t.Fatal("the plan moved before its start")
	}
	for i := 1; i < 4; i++ {
		if sameShots(frames[i], frames[i+1]) {
			t.Fatalf("frames %d and %d equal", i, i+1)
		}
	}
	noTrail := renderSky(t, flying(1500000, 400000, lattice(StarStyle{})))
	trail := renderSky(t, flying(1500000, 400000, lattice(StarStyle{TrailAlpha: .6})))
	if !sameShots(noTrail, frames[2]) || countDrawn(trail) <= countDrawn(noTrail)+10 {
		t.Fatalf("trail %d vs %d", countDrawn(trail), countDrawn(noTrail))
	}
	broken := starOptions(lattice(StarStyle{}), 0)
	broken.View.Flight = &FlightPlan{Kind: 9}
	if !refusedSky(t, broken) {
		t.Fatal("a broken plan rendered")
	}
	cruise := FlightPlan{Kind: FlightPlanCruise, CruiseSpeed: 9}
	pose, err := cruise.Pose(2000000)
	mustOK(t, err)
	if math.Abs(pose.Position.Z+18) > 1e-9 {
		t.Fatalf("cruise pose %+v", pose)
	}
}

func TestFlightStepsCombineAnglesAndPlansRepeat(t *testing.T) {
	// Yaw at a fixed pitch is a helix: two turns come back above the start.
	spiral := FlightPlan{Kind: FlightPlanSteps, Origin: CameraPose{Position: Vec3{3, -1, 2}, Yaw: 25, Pitch: 20},
		Steps: []FlightStep{{Kind: FlightCruise, DurationUs: 8000000, Speed: 10, Yaw: 720, Roll: 720}}}
	end, err := spiral.Pose(8000000)
	mustOK(t, err)
	rise := 80 * math.Sin(20*math.Pi/180)
	if math.Abs(end.Position.X-3) > 1e-12 || math.Abs(end.Position.Y-(-1+rise)) > 1e-12 || math.Abs(end.Position.Z-2) > 1e-12 {
		t.Fatalf("helix end %+v", end)
	}
	quarter, err := spiral.Pose(1000000)
	mustOK(t, err)
	if math.Abs(quarter.Yaw-115) > 1e-9 || math.Abs(quarter.Pitch-20) > 1e-9 || math.Abs(quarter.Roll-90) > 1e-9 {
		t.Fatalf("helix quarter %+v", quarter)
	}
	// A repeating there-and-back: a thousand passes go a thousand times as far.
	origin := CameraPose{Position: Vec3{2, 3, -4}, Yaw: 15, Pitch: 5, Roll: -10}
	weave := FlightPlan{Kind: FlightPlanSteps, Origin: origin, Repeat: true, Steps: []FlightStep{
		{Kind: FlightCruise, DurationUs: 1000000, Speed: 3, Yaw: 40}, {Kind: FlightCruise, DurationUs: 1000000, Speed: 3, Yaw: -40}}}
	duration, err := weave.Duration()
	mustOK(t, err)
	one, err := weave.Pose(2000000)
	mustOK(t, err)
	many, err := weave.Pose(2000000000)
	mustOK(t, err)
	o := origin.Position
	if duration != 2000000 || math.Abs((many.Position.X-o.X)-1000*(one.Position.X-o.X)) > 1e-9 ||
		math.Abs((many.Position.Y-o.Y)-1000*(one.Position.Y-o.Y)) > 1e-9 || math.Abs((many.Position.Z-o.Z)-1000*(one.Position.Z-o.Z)) > 1e-9 {
		t.Fatalf("repeat: duration %d, one %+v, many %+v", duration, one, many)
	}
	// A pass that keeps climbing repeats too: 10 degrees a second at speed 3 is a vertical circle.
	climbing := FlightPlan{Kind: FlightPlanSteps, Origin: origin, Repeat: true,
		Steps: []FlightStep{{Kind: FlightCruise, DurationUs: 1000000, Speed: 3, Pitch: 10}}}
	there, err := climbing.Pose(100000000)
	mustOK(t, err)
	radius, turned, yaw := 3/(10*math.Pi/180), (5+10*100)*math.Pi/180, 15*math.Pi/180
	along, up := radius*(math.Sin(turned)-math.Sin(5*math.Pi/180)), radius*(math.Cos(5*math.Pi/180)-math.Cos(turned))
	if math.Abs(there.Position.X-(2+along*math.Sin(yaw))) > 1e-7 || math.Abs(there.Position.Y-(3+up)) > 1e-7 ||
		math.Abs(there.Position.Z-(-4-along*math.Cos(yaw))) > 1e-7 {
		t.Fatalf("climbing repeat %+v", there.Position)
	}
}

func TestBrighterStarsTakeTheirOwnGlyphsAndStreakByTheirLight(t *testing.T) {
	plain := renderSky(t, starOptions(lattice(StarStyle{}), 0))
	graded := renderSky(t, starOptions(lattice(StarStyle{Glyphs: [3]rune{'+', 'x', '#'}}), 0))
	if glyphs, _, stars := compareShots(plain, graded); glyphs == 0 || stars <= 20 {
		t.Fatalf("graded glyphs changed %d cells of %d", glyphs, stars)
	}
	streaks := func(byLight bool) skyShot {
		star := lattice(StarStyle{TrailAlpha: .6, TrailByLight: byLight})
		star.Cull, star.Drift = StarsCube, StarDrift{Velocity: Vec3{0, 0, -30}, TrailUs: 200000}
		return renderSky(t, starOptions(star, 2000000))
	}
	if sameShots(streaks(false), streaks(true)) {
		t.Fatal("trails scaled by light equal plain trails")
	}
}

func TestStarsDriftUnderAStillCameraAndWrap(t *testing.T) {
	layer := func(drift StarDrift, trail float64) *StarLayer {
		star := lattice(StarStyle{TrailAlpha: trail})
		star.Cull, star.Drift = StarsCube, drift
		return star
	}
	still := renderSky(t, starOptions(layer(StarDrift{}, 0), 2000000))
	zero := StarDrift{TrailUs: 200000}
	if BackdropAnimates(starOptions(layer(zero, 0), 2000000)) || !sameShots(still, renderSky(t, starOptions(layer(zero, 0), 2000000))) {
		t.Fatal("a zero velocity moved the stars")
	}
	drift := StarDrift{Velocity: Vec3{0, 0, -30}, TrailUs: 200000}
	if !BackdropAnimates(starOptions(layer(drift, 0), 2000000)) {
		t.Fatal("drift does not animate")
	}
	moved := renderSky(t, starOptions(layer(drift, 0), 2000000))
	later := renderSky(t, starOptions(layer(drift, 0), 2400000))
	if sameShots(still, moved) || sameShots(moved, later) || countDrawn(moved) <= 20 {
		t.Fatal("drift did not move the field")
	}
	if countDrawn(renderSky(t, starOptions(layer(drift, 0), 3600000000))) <= countDrawn(moved)/2 {
		t.Fatal("the drifting field ran out")
	}
	if countDrawn(renderSky(t, starOptions(layer(drift, .6), 2000000))) <= countDrawn(moved)+10 {
		t.Fatal("no streaks")
	}
	drift.Wrap = -1
	if !refusedSky(t, starOptions(layer(drift, 0), 2000000)) {
		t.Fatal("a negative wrap rendered")
	}
}

func TestMountedBackdropFliesTwinklesAndSchedulesItsOwnRepaint(t *testing.T) {
	plan := FlightPlan{Kind: FlightPlanSteps, Steps: flightSteps()}
	options := func(time uint64) BackdropOptions {
		layers := []BackdropLayer{
			{Stars: lattice(StarStyle{TrailAlpha: .5, Palette: []Color{warm[0], warm[1], warm[2]},
				Twinkle: Twinkle{Shape: TwinkleSine, PeriodUs: 9000000, Floor: .66}})},
			{Cells: &CellStars{Density: .04, Glyphs: []rune("+*"),
				Twinkle: Twinkle{Shape: TwinklePulse, PeriodUs: 2600000, PeriodRangeUs: 5800000, Peak: .7}}},
		}
		view := skyView(time)
		view.Flight, view.ExposureUs = &FlightPlan{Kind: plan.Kind, Steps: append([]FlightStep(nil), plan.Steps...)}, 120000
		return BackdropOptions{Layers: layers, View: view}
	}
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	// The mount copies the palette, glyphs and steps into storage the node keeps.
	node, err := tree.MountBackdrop(Node{}, MountOptions{Enabled: true}, options(0))
	mustOK(t, err)
	read := func() skyShot {
		frame, err := tree.Frame()
		mustOK(t, err)
		return shotOf(t, frame.Cell)
	}
	mustOK(t, tree.Tick(0, MotionFull))
	mustOK(t, tree.Publish(skySize))
	first := read()
	if !sameShots(first, renderSky(t, options(0))) {
		t.Fatal("the mounted sky differs from the render")
	}
	deadline, err := tree.NextUpdate()
	mustOK(t, err)
	if !deadline.Scheduled || deadline.At != 16666 {
		t.Fatalf("deadline %+v", deadline)
	}
	mustOK(t, tree.Tick(2000000, MotionFull))
	mustOK(t, tree.Publish(skySize))
	later := read()
	if !sameShots(later, renderSky(t, options(2000000))) || sameShots(later, first) {
		t.Fatal("the mounted sky did not fly")
	}
	mustOK(t, tree.Tick(2500000, MotionReduced))
	mustOK(t, tree.Publish(skySize))
	mustOK(t, tree.Tick(4000000, MotionReduced))
	mustOK(t, tree.Publish(skySize))
	if !sameShots(read(), renderSky(t, options(2500000))) {
		t.Fatal("reduced motion did not hold the sky")
	}
	mustOK(t, tree.SetBackdrop(node, starOptions(lattice(StarStyle{}), 0)))
	mustOK(t, tree.Tick(5000000, MotionFull))
	mustOK(t, tree.Publish(skySize))
	if deadline, err = tree.NextUpdate(); err != nil || deadline.Scheduled {
		t.Fatalf("a still sky asks for %+v", deadline)
	}
}

func sceneShot(t *testing.T, scene *Scene, time uint64) skyShot {
	t.Helper()
	mustOK(t, scene.Advance(time, MotionFull))
	frame, err := scene.Render(skySize)
	mustOK(t, err)
	return shotOf(t, frame.Cell)
}

func TestBackdropSceneDocumentFliesAndTwinklesFromFields(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(`{"op":"backdrop","id":"sky","layers":[{"kind":"stars","stars":{"source":"lattice","cellSize":12,"radius":80,"perCell":2,
		"style":{"trailAlpha":0.5}}}],
		"view":{"background":"#04060e","fovDegrees":70,"camera":{"flight":{"kind":"cruise","cruiseSpeed":9},"exposureUs":120000}}}`))
	a, b, c := sceneShot(t, scene, 0), sceneShot(t, scene, 1500000), sceneShot(t, scene, 3000000)
	if sameShots(a, b) || sameShots(b, c) || countDrawn(b) <= 10 {
		t.Fatal("the document's camera did not fly")
	}
	direct := starOptions(lattice(StarStyle{TrailAlpha: .5}), 1500000)
	direct.View.Flight, direct.View.ExposureUs = &FlightPlan{Kind: FlightPlanCruise, CruiseSpeed: 9}, 120000
	if !sameShots(b, renderSky(t, direct)) {
		t.Fatal("the document's frame is not the component's")
	}

	twinkling, err := NewScene(nil)
	mustOK(t, err)
	defer twinkling.Close()
	mustOK(t, twinkling.Command(`{"op":"backdrop","id":"sky","layers":[
		{"kind":"stars","stars":{"source":"lattice","cellSize":12,"radius":80,"perCell":2,"style":{"glyph":"*",
		"palette":["#ffbe78","#fa785a","#ffebaa"],"twinkle":{"shape":"sine","periodUs":4000000,"periodRangeUs":5000000,"floor":0.3}}}},
		{"kind":"cells","cells":{"stars":{"seed":7,"density":0.1,"glyphs":"+.","color":"#9fd8ff",
		"twinkle":{"shape":"pulse","periodUs":2600000,"periodRangeUs":5800000,"peak":0.7}}}}],
		"view":{"background":"#04060e","fovDegrees":70}}`))
	a, b = sceneShot(t, twinkling, 0), sceneShot(t, twinkling, 1700000)
	glyphs, inks, stars := compareShots(a, b)
	if stars <= 20 || glyphs+inks <= stars/3 {
		t.Fatalf("document twinkle: %d %d %d", glyphs, inks, stars)
	}
	asterisks := 0
	for _, cell := range b {
		if drawn(cell) {
			if !strings.Contains("*+.", cell.Glyph) || len(cell.Glyph) != 1 {
				t.Fatalf("glyph %q", cell.Glyph)
			}
			if cell.Glyph == "*" {
				asterisks++
			}
		}
	}
	if asterisks <= 10 {
		t.Fatalf("%d asterisks", asterisks)
	}

	refused, err := NewScene(nil)
	mustOK(t, err)
	defer refused.Close()
	err = refused.Command(`{"op":"backdrop","id":"sky","layers":[{"kind":"stars","stars":{"style":{"twinkle":{"shape":"sine","floor":4}}}}]}`)
	if err == nil || !strings.Contains(err.Error(), "floor") {
		t.Fatalf("out-of-range floor: %v", err)
	}
}
