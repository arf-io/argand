package argand

import (
	"strings"
	"testing"
)

// A pack of one component: a label in the palette's bright role with a word
// as a parameter (docs/PACKS.md).
const testPack = `{"format": "argand.pack.v1", "name": "binding-test", "title": "Binding test", "version": "1",
 "description": "One label.", "components": [
  {"name": "word", "title": "Word", "description": "A word.", "size": [10, 1],
   "params": {"text": {"default": "night"}},
   "commands": [{"op": "label", "id": "$id", "text": "$(text)", "foreground": "$bright"}]}]}`

func TestScenePackMadeFromAnotherAndLimits(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.RegisterPack(testPack))
	mustOK(t, scene.RegisterPack(`{"format": "argand.pack.v2", "name": "binding-made", "title": "Made", "version": "1", "description": "From the word.", "components": [{"name": "loud", "title": "Loud", "description": "The word, in capitals.", "base": {"pack": "binding-test", "component": "word"}, "params": {"text": {"default": "NIGHT"}}}]}`))
	mustOK(t, scene.Command(`{"op": "place", "pack": "binding-made", "component": "loud", "id": "w", "parts": {"$id": {"text": "DAWN"}}}`))
	if row := strings.TrimRight(sceneRow(t, scene, 0), " "); row != "DAWN" {
		t.Fatalf("placed row reads %q", row)
	}
	mustOK(t, scene.PackPut("mine", `{"name": "quiet", "title": "Quiet", "description": "The word, low.", "base": {"pack": "binding-test", "component": "word"}, "params": {"text": {"default": "hush"}}}`))
	written, err := scene.PackWrite("mine")
	mustOK(t, err)
	if !strings.Contains(written, `"name": "quiet"`) {
		t.Fatalf("the pack written is %s", written)
	}
	mustOK(t, scene.Command(`[{"op": "reset"}, {"op": "place", "pack": "mine", "component": "quiet", "id": "q"}]`))
	_, err = scene.Render(sceneSize)
	mustOK(t, err)
	made, err := scene.MakeComponent(`{"element": "q", "name": "copy"}`)
	mustOK(t, err)
	if !strings.Contains(made, `"text":"hush"`) {
		t.Fatalf("made %s", made)
	}
	mustOK(t, scene.PackRemove("mine", "quiet"))
	if _, err := scene.PackWrite("mine"); err == nil {
		t.Fatal("a pack left with no component is still there")
	}
	ids, err := NewScene(&SceneOptions{IDBytes: 4})
	mustOK(t, err)
	defer ids.Close()
	mustOK(t, ids.Command(`{"op": "label", "id": "abc", "text": "x"}`))
	if err := ids.Command(`{"op": "label", "id": "abcd", "text": "x"}`); err == nil {
		t.Fatal("an id past the scene's length was taken")
	}
	short, err := NewScene(&SceneOptions{StorePathBytes: 5})
	mustOK(t, err)
	defer short.Close()
	mustOK(t, short.Command(`{"op": "define", "path": "/abc", "value": 1}`))
	if err := short.Command(`{"op": "define", "path": "/abcd", "value": 1}`); err == nil {
		t.Fatal("a path past the store's length was taken")
	}
	small, err := NewScene(&SceneOptions{Packs: PackLimits{Size: 5}})
	mustOK(t, err)
	defer small.Close()
	if err := small.RegisterPack(testPack); err == nil || !strings.Contains(small.LastError(), "from 1 to 5") {
		t.Fatalf("a component wider than the scene's limit was taken: %v %q", err, small.LastError())
	}
}

func TestScenePacks(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	if err := scene.RegisterPack(`{"format": "argand.pack.v0"}`); err == nil || !strings.Contains(scene.LastError(), "$.format") {
		t.Fatalf("a pack of another format was taken: %v %q", err, scene.LastError())
	}
	mustOK(t, scene.RegisterPack(testPack))
	help, err := scene.Help()
	mustOK(t, err)
	if !strings.Contains(help, `"packs":[{"name":"binding-test"`) {
		t.Fatal("help does not list the pack")
	}
	expanded, err := scene.Expand(`{"pack": "binding-test", "component": "word", "id": "w", "palette": "ember"}`)
	mustOK(t, err)
	if !strings.Contains(expanded, `"text":"night"`) || !strings.Contains(expanded, `"root":"w"`) {
		t.Fatalf("expand wrote %s", expanded)
	}
	mustOK(t, scene.Command(`{"op": "place", "pack": "binding-test", "component": "word", "id": "w", "palette": "ember", "params": {"text": "dawn"}}`))
	if row := strings.TrimRight(sceneRow(t, scene, 0), " "); row != "dawn" {
		t.Fatalf("placed row reads %q", row)
	}
	frame, err := scene.Render(sceneSize)
	mustOK(t, err)
	cell, err := frame.Cell(Point{0, 0})
	mustOK(t, err)
	if cell.Style.Foreground == (Color{}) {
		t.Fatal("the word has no colour")
	}
	mustOK(t, scene.UnregisterPack("binding-test"))
	if err := scene.UnregisterPack("binding-test"); err == nil {
		t.Fatal("an unknown pack was forgotten")
	}
	if err := scene.Command(`{"op": "place", "pack": "binding-test", "component": "word", "id": "v"}`); err == nil {
		t.Fatal("a forgotten pack placed")
	}
}

// Import reads a program's scene commands without running it, and refuses a file of no language it reads.
func TestSceneImport(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	source := "package main\n\nconst title = \"Harbour\"\n\nfunc main() {\n\t_ = fmt.Sprintf(`{\"op\":\"label\",\"id\":\"t\",\"text\":%q,\"value\":%d}`, title, n)\n}\n"
	read, err := scene.Import("main.go", source)
	mustOK(t, err)
	for _, want := range []string{`"language":"go"`, `"line":6,"command":{"op":"label","id":"t","text":"Harbour"}`, `is set once, on line 3`, `is computed (from`} {
		if !strings.Contains(read, want) {
			t.Fatalf("import wrote %s, without %s", read, want)
		}
	}
	if _, err := scene.Import("notes.txt", source); err == nil || !strings.Contains(scene.LastError(), "not a C, Rust, Go, Python or TypeScript source") {
		t.Fatalf("a text file was read: %v %q", err, scene.LastError())
	}
	if _, err := scene.Import("bad.go", "const s = `{\"op\":\"label\",}`\n"); err == nil || !strings.Contains(scene.LastError(), "line 1: a scene command that is not valid JSON") {
		t.Fatalf("invalid JSON was read: %v %q", err, scene.LastError())
	}
}
