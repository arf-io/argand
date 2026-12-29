package argand

import (
	"errors"
	"slices"
	"strings"
	"testing"
)

const projectDocument = `{"schema":"argand.screens.v1","size":{"columns":30,"rows":3},
"shared":[{"id":"wind","kind":"number","low":0,"high":60,"first":12,"by":"connection"},
	{"id":"boat","kind":"text","longest":20,"first":"none","by":"program"}],
"connections":[{"id":"weather","reads":"json","take":[{"from":"/wind","to":"wind"}]}],
"screens":[
	{"id":"menu","commands":[
		{"op":"box","id":"col","kind":"column"},
		{"op":"label","id":"wind","parent":"col","text":{"expression":{"concat":["Wind ",{"text":{"path":"/shared/wind"}}]}}},
		{"op":"label","id":"state","parent":"col","text":{"expression":{"path":"/source/weather/state"}}},
		{"op":"trigger","id":1,"event":"/key/m","whenExpression":true,
			"commands":[{"op":"emit-intent","event":"/project/go","payload":"to-map"}]}]},
	{"id":"map","commands":[
		{"op":"label","id":"here","text":{"expression":{"concat":["Boat ",{"path":"/shared/boat"}]}}}]}],
"rules":[{"op":"trigger","id":1,"event":"/host/call","whenExpression":true,
	"commands":[{"op":"emit-intent","event":"/out/called","value":3,"payload":"Tern"}]}],
"moves":[{"id":"to-map","from":"menu","to":"map"}]}`

func projectRow(t *testing.T, project *SceneProject, y int32) string {
	t.Helper()
	frame, _, err := project.Render()
	mustOK(t, err)
	defer frame.Close()
	var line strings.Builder
	for x := int32(0); x < int32(project.Size().Columns); x++ {
		cell, err := frame.Frame().Cell(Point{x, y})
		mustOK(t, err)
		if cell.Glyph == "" {
			line.WriteByte(' ')
		} else {
			line.WriteString(cell.Glyph)
		}
	}
	return strings.TrimRight(line.String(), " ")
}

func TestSceneProjectPlaysTwoScreens(t *testing.T) {
	project, err := NewSceneProject(projectDocument)
	mustOK(t, err)
	defer project.Close()
	if !slices.Equal(project.Screens(), []string{"menu", "map"}) || project.Screen() != "menu" || project.Size() != (Size{30, 3}) {
		t.Fatalf("screens %v, in view %q, size %v", project.Screens(), project.Screen(), project.Size())
	}
	now := uint64(0)
	step := func() {
		t.Helper()
		now += 16667
		mustOK(t, project.Advance(now, MotionFull))
	}
	step()
	if row := projectRow(t, project, 0); row != "Wind 12" {
		t.Fatalf("row 0 = %q", row)
	}
	first, err := project.Generation()
	mustOK(t, err)
	step()
	if again, err := project.Generation(); err != nil || again != first {
		t.Fatalf("a frame like the last one: %d after %d, %v", again, first, err)
	}
	mustOK(t, project.Deliver("weather", []byte(`{"wind":7}`)))
	mustOK(t, project.Set("boat", `"Tern"`))
	step()
	if row := projectRow(t, project, 0); row != "Wind 7" {
		t.Fatalf("row 0 = %q", row)
	}
	if row := projectRow(t, project, 1); row != "live" {
		t.Fatalf("row 1 = %q", row)
	}
	if later, _ := project.Generation(); later == first {
		t.Fatal("another frame has the old number")
	}
	mustOK(t, project.Fault("weather", "no answer"))
	step()
	if row := projectRow(t, project, 1); row != "failed" {
		t.Fatalf("row 1 = %q", row)
	}
	_, err = project.Dispatch(now, Input{Kind: KeyEvent, Key: KeyInput{Code: 'm'}, Text: "m"}, DispatchPolicy{})
	mustOK(t, err)
	step()
	if project.Screen() != "map" || project.Moving() || project.Time() != now {
		t.Fatalf("in view %q, moving %v, at %d", project.Screen(), project.Moving(), project.Time())
	}
	if row := projectRow(t, project, 0); row != "Boat Tern" {
		t.Fatalf("row 0 = %q", row)
	}
	mustOK(t, project.Raise("/host/call", 0, ""))
	mustOK(t, project.Go("back"))
	step()
	if project.Screen() != "menu" {
		t.Fatalf("in view %q", project.Screen())
	}
	var names []string
	for {
		event, there, err := project.NextEvent()
		mustOK(t, err)
		if !there {
			break
		}
		names = append(names, event.Name)
		if event.Name == "/out/called" && (event.Value != 3 || event.Payload != `"Tern"` || event.Screen != "") {
			t.Fatalf("%+v", event)
		}
	}
	if !slices.Equal(names, []string{"/key/m", "/project/moved", "/out/called", "/project/moved"}) {
		t.Fatalf("events %v", names)
	}
}

const projectLive = `{"schema":"argand.screens.v1","size":{"columns":30,"rows":3},"screens":[{"id":"one","commands":[
	{"op":"box","id":"col","kind":"column"},{"op":"label","id":"time","parent":"col"},{"op":"prompt","id":"name","parent":"col"},
	{"op":"focus","id":"name"}],"live":[{"op":"label","id":"time","field":"text","source":"clock"}]}]}`

func TestSceneProjectClockCopyAndCells(t *testing.T) {
	project, err := NewSceneProject(projectLive)
	mustOK(t, err)
	defer project.Close()
	mustOK(t, project.Advance(0, MotionFull))
	if row := projectRow(t, project, 0); row != "00:00:00" {
		t.Fatalf("row 0 = %q", row)
	}
	mustOK(t, project.SetClock(36000, -3600))
	mustOK(t, project.SetCellPixels(Size{9, 20}))
	mustOK(t, project.Advance(1_000_000, MotionFull))
	if row := projectRow(t, project, 0); row != "09:00:01" {
		t.Fatalf("row 0 = %q", row)
	}
	if text, err := project.Copied(); err != nil || text != "" {
		t.Fatalf("copied %q, %v", text, err)
	}
	copied := false
	for _, input := range []Input{{Kind: KeyEvent, Key: KeyInput{Code: 'x'}, Text: "x"}, controlKey('a'), controlKey('c')} {
		report, err := project.Dispatch(1_000_000, input, DispatchPolicy{Clipboard: true})
		mustOK(t, err)
		copied = report.Copied
	}
	if text, err := project.Copied(); err != nil || !copied || text != "x" {
		t.Fatalf("copied %q (%v), %v", text, copied, err)
	}
	if project.SetClock(0, 100000) == nil || project.SetCellPixels(Size{9, 0}) == nil {
		t.Fatal("an offset of more than a day, or a cell without a height, was taken")
	}
}

func TestSceneProjectHintPressesItsKey(t *testing.T) {
	project, err := NewSceneProject(`{"schema":"argand.screens.v1","size":{"columns":20,"rows":3},"rules":[{"op":"trigger","id":1,"event":"/key/n","whenExpression":true,"commands":[{"op":"emit-intent","event":"/project/go","payload":"b"}]}],"screens":[{"id":"a","commands":[{"op":"label","id":"keys","text":"n next","keys":true}]},{"id":"b","commands":[]}]}`)
	mustOK(t, err)
	defer project.Close()
	press := func(y int32) (Input, bool) {
		t.Helper()
		pointer := PointerInput{ID: 1, Position: Point{1, y}, Button: PrimaryButton, Pressed: PrimaryButton, HasPosition: true}
		_, err := project.Dispatch(0, Input{Kind: PointerDownEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		pointer.Pressed = 0
		_, err = project.Dispatch(0, Input{Kind: PointerUpEvent, Pointer: pointer}, DispatchPolicy{})
		mustOK(t, err)
		key, ok, err := project.TakePressedKey()
		mustOK(t, err)
		return key, ok
	}
	mustOK(t, project.Advance(0, MotionFull))
	_, _, err = project.Render()
	mustOK(t, err)
	if key, ok := press(1); ok {
		t.Fatalf("a press beside the hint is %v", key)
	}
	mustOK(t, project.SetFingerSize(Size{4, 3}))
	if _, ok := press(1); !ok {
		t.Fatal("a finger does not reach the hint")
	}
	mustOK(t, project.SetFingerSize(Size{}))
	key, ok := press(0)
	if !ok || key.Key.Code != 'n' || key.Text != "n" {
		t.Fatalf("the hint is %v, %v", key, ok)
	}
	_, err = project.Dispatch(0, key, DispatchPolicy{})
	mustOK(t, err)
	mustOK(t, project.Advance(20_000, MotionFull))
	if project.Screen() != "b" {
		t.Fatalf("on %q", project.Screen())
	}
}

func TestSceneProjectScript(t *testing.T) {
	project, err := NewSceneProject(projectLive)
	mustOK(t, err)
	defer project.Close()
	mustOK(t, project.Script("# Hello.\nat 0 text ahoy\nat 100 dump then.cells\nat 100 key x\n"))
	mustOK(t, project.Advance(0, MotionFull))
	mustOK(t, project.Advance(100_000, MotionFull))
	if row := projectRow(t, project, 1); !strings.Contains(row, "ahoy") || strings.Contains(row, "ahoyx") {
		t.Fatalf("row 1 = %q", row)
	}
	if path, wanted, err := project.ScriptDump(); err != nil || !wanted || path != "then.cells" {
		t.Fatalf("dump %q %v %v", path, wanted, err)
	}
	if path, wanted, err := project.ScriptDump(); err != nil || wanted || path != "" {
		t.Fatalf("a second dump %q %v %v", path, wanted, err)
	}
	if left, err := project.ScriptLeft(); err != nil || left != 1 {
		t.Fatalf("%d lines are left, %v", left, err)
	}
	mustOK(t, project.Advance(200_000, MotionFull))
	if row := projectRow(t, project, 1); !strings.Contains(row, "ahoyx") {
		t.Fatalf("row 1 = %q", row)
	}
	if err := project.Script("at 0 key b\nat 0 go nowhere"); err == nil || !strings.Contains(err.Error(), "line 2: ") {
		t.Fatalf("a script to nowhere: %v", err)
	}
}

func TestSceneProjectRefusals(t *testing.T) {
	var failure *SceneError
	_, err := NewSceneProject(strings.Replace(projectDocument, `"to":"map"}]`, `"to":"moon"}]`, 1))
	if !errors.As(err, &failure) || !strings.HasPrefix(failure.Message, "$.moves[0].to: ") {
		t.Fatalf("a move to nowhere: %v", err)
	}
	for _, bad := range []string{"", "{}", "[]"} {
		if _, err := NewSceneProject(bad); !errors.Is(err, InvalidArgument) {
			t.Fatalf("%q: %v", bad, err)
		}
	}
	project, err := NewSceneProject(projectDocument)
	mustOK(t, err)
	if err := project.Set("wind", "7"); !errors.As(err, &failure) || project.LastError() != failure.Message {
		t.Fatalf("a field of the connection: %v", err)
	}
	for _, err := range []error{project.Set("moon", "1"), project.Deliver("moon", nil), project.Fault("moon", "no"),
		project.Go("moon"), project.Raise("moon", 0, "")} {
		if err == nil {
			t.Fatal("a name that is not there was taken")
		}
	}
	project.Close()
	project.Close()
	if err := project.Advance(1, MotionFull); !errors.Is(err, StaleReference) {
		t.Fatalf("a closed project: %v", err)
	}
}

func TestSceneProjectMockDataIsTheSameInEveryLanguage(t *testing.T) {
	project, err := NewSceneProject(`{"schema": "argand.screens.v1", "size": {"columns": 30, "rows": 2},
 "shared": [{"id": "wind", "kind": "number", "low": 0, "high": 60, "first": 12, "by": "connection"},
            {"id": "note", "kind": "text", "by": "connection"},
            {"id": "state", "kind": "one-of", "choices": ["in", "out", "under way"], "by": "connection"},
            {"id": "tides", "kind": "numbers", "low": 0, "high": 5, "longest": 6, "by": "connection"},
            {"id": "swell", "kind": "number", "low": 0, "high": 100, "decimals": 2, "by": "connection"}],
 "connections": [{"id": "weather"}],
 "screens": [{"id": "sea", "commands": [
   {"op": "label", "id": "wind", "text": {"expression": {"concat": ["Wind ", {"text": {"path": "/shared/wind"}}]}}}]}],
 "mock": {"fields": {"swell": {"how": "waves", "wild": 1}}}}`)
	mustOK(t, err)
	defer project.Close()
	if name := project.Mocking(); name != "" {
		t.Fatalf("mock data is on by itself: %q", name)
	}
	mustOK(t, project.Mock("", 0))
	same := func(want map[string]string) {
		t.Helper()
		for path, json := range want {
			if is := project.Value(path); is != json {
				t.Errorf("%s is %s, not %s", path, is, json)
			}
		}
	}
	for _, at := range []struct {
		seconds                         uint64
		wind, note, state, tides, swell string
	}{
		{10, "6", `"Two came in and one went out"`, `"under way"`, "[0.4,0.2,0,0.2,0.4,0.6]", "41.79"},
		{3600, "8", `"One more is on its way"`, `"out"`, "[0.2,0.2,0.2,0.2,0.2,0.2]", "2.88"},
	} {
		mustOK(t, project.Advance(at.seconds*1000000, MotionFull))
		same(map[string]string{"/shared/wind": at.wind, "/shared/note": at.note, "/shared/state": at.state, "/shared/tides": at.tides, "/shared/swell": at.swell})
		if row := projectRow(t, project, 0); row != "Wind "+at.wind {
			t.Errorf("row 0 = %q", row)
		}
	}
	same(map[string]string{"/known/wind": "true", "/source/weather/state": `"mock"`, "/shared/none": ""})
	if project.Mocking() != "everyday" || project.Deliver("weather", []byte("{}")) == nil || project.Mock("sunny", 0) == nil {
		t.Fatal("an answer or a case that is not there was taken")
	}
	mustOK(t, project.Mock("error", 7))
	mustOK(t, project.Advance(3601000000, MotionFull))
	same(map[string]string{"/source/weather/why": `"the server answered 503"`})
	mustOK(t, project.EndMock())
	mustOK(t, project.Advance(3602000000, MotionFull))
	same(map[string]string{"/shared/wind": "12", "/known/wind": "false"})
	if project.Mocking() != "" {
		t.Fatal("mock data is still on")
	}
}
