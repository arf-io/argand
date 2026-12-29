package argand

import (
	"encoding/json"
	"errors"
	"strconv"
	"strings"
	"testing"
)

var sceneSize = Size{Columns: 40, Rows: 8}

const sceneBuild = `[{"op":"define","path":"/n","value":3},
{"op":"define","path":"/name","value":"lamp"},
{"op":"panel","id":"root","fill":"#101319"},
{"op":"box","id":"col","parent":"root","kind":"column"},
{"op":"label","id":"title","parent":"col","text":{"expression":{"concat":["name=",{"path":"/name"}]}},"foreground":"#71c2bc"},
{"op":"progress","id":"bar","parent":"col","value":{"expression":{"multiply":[{"path":"/n"},10]}},"maximum":100,"filled":{"foreground":"#ffffff"}}]`

func sceneRow(t *testing.T, scene *Scene, y int32) string {
	t.Helper()
	frame, err := scene.Render(sceneSize)
	mustOK(t, err)
	var line strings.Builder
	for x := int32(0); x < int32(sceneSize.Columns); x++ {
		cell, err := frame.Cell(Point{x, y})
		mustOK(t, err)
		if cell.Glyph == "" {
			line.WriteByte(' ')
		} else {
			line.WriteString(cell.Glyph)
		}
	}
	return line.String()
}

func sceneValue(t *testing.T, scene *Scene, path string) float64 {
	t.Helper()
	info, err := scene.Info()
	mustOK(t, err)
	var decoded struct{ Values map[string]any }
	mustOK(t, json.Unmarshal([]byte(info), &decoded))
	value, _ := decoded.Values[path].(float64)
	return value
}

func TestSceneCommandsAndRollback(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(sceneBuild))
	if row := sceneRow(t, scene, 0); !strings.Contains(row, "name=lamp") {
		t.Fatalf("title row = %q", row)
	}
	mustOK(t, scene.Command(`{"op":"set","path":"/name","value":"moth"}`))
	if row := sceneRow(t, scene, 0); !strings.Contains(row, "name=moth") {
		t.Fatalf("title after set = %q", row)
	}
	before, err := scene.Snapshot()
	mustOK(t, err)

	err = scene.Command(`[{"op":"label","id":"title","text":"replaced"},{"op":"set","path":"/missing","value":1}]`)
	var refused *SceneError
	if !errors.As(err, &refused) || !strings.HasPrefix(refused.Message, "$[1].path") ||
		!strings.HasPrefix(scene.LastError(), "$[1].path") {
		t.Fatalf("refused command = %v", err)
	}
	after, err := scene.Snapshot()
	mustOK(t, err)
	if before != after || !strings.Contains(sceneRow(t, scene, 0), "name=moth") {
		t.Fatal("a refused transaction changed the scene")
	}
	if !strings.Contains(sceneRow(t, scene, 1), "█") {
		t.Fatalf("progress row = %q", sceneRow(t, scene, 1))
	}
	help, err := scene.Help()
	mustOK(t, err)
	if !strings.Contains(help, `"label"`) || !strings.Contains(help, `"progress"`) {
		t.Fatal("help omits the stock ops")
	}

	// Advancing runs the clock; restoring a snapshot goes back.
	mustOK(t, scene.Advance(5000, MotionFull))
	if now, err := scene.Time(); err != nil || now != 5000 {
		t.Fatalf("scene time = %d, %v", now, err)
	}
	frame, err := scene.Render(sceneSize)
	mustOK(t, err)
	mustOK(t, scene.Command(`{"op":"set","path":"/name","value":"wasp"}`))
	mustOK(t, scene.Restore(before))
	if _, err := frame.Cell(Point{}); err != StaleReference {
		t.Fatalf("a frame from before the restore = %v", err)
	}
	if row := sceneRow(t, scene, 0); !strings.Contains(row, "name=moth") {
		t.Fatalf("restored title = %q", row)
	}
	if err := scene.Restore("{"); err == nil {
		t.Fatal("a malformed snapshot was restored")
	}
}

func TestSceneGoOpsAndCallbacks(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(sceneBuild))

	// A Go element op: a label that can refuse its realization.
	realized := 0
	mustOK(t, scene.Register(SceneOp{Name: "flaky", Help: "A label that can refuse.", Kind: SceneOpElement,
		Fields: []SceneField{{Name: "fail", Type: SceneBoolean, Help: "Reject this realization."}, {Name: "text", Type: SceneString}},
		Apply: func(context *SceneContext, args SceneArgs) error {
			realized++
			if args.Get("fail").Bool() {
				return context.Fail("fail", "Asked to fail")
			}
			tree, text := context.Tree(), args.Get("text").Text()
			if node := context.Node(); !node.IsZero() {
				return tree.SetLabel(node, text, Style{Foreground: Color{200, 200, 200, 255}})
			}
			node, err := tree.MountLabel(context.Parent(), context.Mount(), text, Style{Foreground: Color{200, 200, 200, 255}})
			if err != nil {
				return err
			}
			return context.Bind(node)
		}}))
	mustOK(t, scene.Command(`{"op":"flaky","id":"f","parent":"col","text":"steady"}`))
	if row := sceneRow(t, scene, 2); !strings.Contains(row, "steady") {
		t.Fatalf("Go element row = %q", row)
	}
	before, _ := scene.Snapshot()
	err = scene.Command(`[{"op":"label","id":"title","text":"gone"},{"op":"flaky","id":"f","fail":true}]`)
	var refused *SceneError
	if !errors.As(err, &refused) || !strings.HasPrefix(refused.Message, "element f.fail") {
		t.Fatalf("late refusal = %v", err)
	}
	if after, _ := scene.Snapshot(); after != before {
		t.Fatal("the refused Go realization changed the scene")
	}
	if err := scene.Unregister("flaky"); !errors.Is(err, WrongPhase) {
		t.Fatalf("unregister in use = %v", err)
	}

	// A Go command op defined through other ops, with a dynamic field.
	mustOK(t, scene.Register(SceneOp{Name: "bump", Kind: SceneOpCommand,
		Fields: []SceneField{{Name: "path", Type: ScenePath, Flags: SceneRequired},
			{Name: "by", Type: SceneNumber, Flags: SceneDynamic, Fallback: "1"}},
		Apply: func(context *SceneContext, args SceneArgs) error {
			path := args.Get("path").Text()
			return context.Command(`{"op":"set","path":"` + path + `","expression":{"add":[{"path":"` + path + `"},` +
				strconv.FormatFloat(args.Get("by").Number(), 'g', -1, 64) + `]}}`)
		}}))
	mustOK(t, scene.Command(`{"op":"bump","path":"/n"}`))
	if got := sceneValue(t, scene, "/n"); got != 4 {
		t.Fatalf("bumped /n = %v", got)
	}
	mustOK(t, scene.Command(`{"op":"bump","path":"/n","by":{"expression":{"subtract":[{"path":"/n"},1]}}}`))
	if got := sceneValue(t, scene, "/n"); got != 7 {
		t.Fatalf("bumped by an expression = %v", got)
	}
	if err := scene.Command(`{"op":"bump","path":"/n","by":5}`); err == nil || sceneValue(t, scene, "/n") != 7 {
		t.Fatal("a bump past the bar's maximum was committed")
	}

	// A named paint hook and digits ink implemented in Go.
	hooked := 0
	mustOK(t, scene.RegisterPaintHook("shout", "Upper-case text.", PaintHook{Glyph: func(cell *PaintCell) (bool, error) {
		hooked++
		cell.Glyph = strings.ToUpper(cell.Glyph)
		return true, nil
	}}))
	inked := 0
	mustOK(t, scene.RegisterDigitsInk("slots", "Red, then blue.", func(segment DigitsSegment, _ Color) (Color, error) {
		inked++
		if segment.Slot == 0 {
			return Color{255, 0, 0, 255}, nil
		}
		return Color{0, 0, 255, 255}, nil
	}, 0))
	mustOK(t, scene.Command(`[{"op":"label","id":"title","paintHook":"shout"},
		{"op":"digits","id":"num","parent":"col","value":47,"face":"segments","sampling":"braille","ink":"slots","foreground":"#ffffff"}]`))
	if row := sceneRow(t, scene, 0); !strings.Contains(row, "NAME=LAMP") || hooked == 0 {
		t.Fatalf("hooked title = %q after %d calls", row, hooked)
	}
	if inked == 0 {
		t.Fatal("the digits ink never ran")
	}
	if err := scene.Command(`{"op":"label","id":"title","paintHook":"unregistered"}`); err == nil {
		t.Fatal("an unregistered hook was accepted")
	}
	help, _ := scene.Help()
	if !strings.Contains(help, `"shout"`) || !strings.Contains(help, `"bump"`) {
		t.Fatal("help omits the Go registrations")
	}

	// A failing Go op reports its cause with the scene's message.
	mustOK(t, scene.Register(SceneOp{Name: "broken", Kind: SceneOpCommand,
		Apply: func(*SceneContext, SceneArgs) error { return errors.New("no") }}))
	err = scene.Command(`{"op":"broken"}`)
	var failure *CallError
	if !errors.As(err, &failure) || !errors.As(err, &refused) || failure.Callbacks[0].Phase != "scene op broken" {
		t.Fatalf("failing op = %v", err)
	}
	mustOK(t, scene.Command(`{"op":"remove","id":"f"}`))
	mustOK(t, scene.Unregister("flaky"))
	if err := scene.Command(`{"op":"flaky","id":"g"}`); err == nil {
		t.Fatal("an unregistered op ran")
	}
	if err := (&Tree{state: scene.tree}).Close(); err != WrongPhase {
		t.Fatalf("closing the scene's tree = %v", err)
	}
}

func TestSceneNamesWhatNobodySees(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(`[{"op":"box","id":"page","kind":"column"},{"op":"label","id":"ghost","parent":"page","text":"boo","foreground":"#00000000"},{"op":"label","id":"seen","parent":"page","text":"here","foreground":"#ffffff"}]`))
	_, err = scene.Render(Size{40, 8})
	mustOK(t, err)
	blank, err := scene.Blank()
	mustOK(t, err)
	if blank != `[{"id":"ghost","op":"label","why":"nothing-drawn","bounds":[0,0,3,1]}]` {
		t.Fatalf("blank = %s", blank)
	}
	mustOK(t, scene.Command(`{"op":"label","id":"ghost","foreground":"#ffffff"}`))
	_, err = scene.Render(Size{40, 8})
	mustOK(t, err)
	if blank, err = scene.Blank(); err != nil || blank != "[]" {
		t.Fatalf("blank = %s, %v", blank, err)
	}
}

func TestSceneNextUpdate(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(`[{"op":"define","path":"/n","value":1},{"op":"label","id":"a","text":"still"},
		{"op":"schedule","id":1,"atUs":500000,"command":{"op":"set","path":"/n","value":2}}]`))
	if next, err := scene.NextUpdate(); err != nil || !next.Scheduled || next.At != 500000 {
		t.Fatalf("next = %+v, %v", next, err)
	}
}
