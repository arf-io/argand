// A hand-written screen in Go: back-quoted strings, + joins and fmt.Sprintf,
// read without compiling it.
package main

import (
	"fmt"

	argand "github.com/arf-io/argand/bindings/go"
)

const title = "Harbour"

/* `{"op":"label"}` in a comment is not a command. */
const page = `{"op":"box","id":"page","kind":"column"}`

func main() {
	scene, _ := argand.NewScene()
	quote := '"'
	_ = scene.Command(page)
	_ = scene.Command(`{"op":"label","id":"caption",` +
		`"parent":"page","foreground":"#e8e0d0","text":"tide · 12 m"}`)
	_ = scene.Command(fmt.Sprintf(`{"op":"label","id":"title","parent":"page","foreground":"#e8e0d0","text":%q}`, title))
	level := len(fmt.Sprint(quote))
	_ = scene.Command(fmt.Sprintf("{\"op\":\"label\",\"id\":\"level\",\"parent\":\"page\",\"foreground\":\"#e8e0d0\",\"tabStop\":%d,\"text\":\"at %d%%\"}", level, level))
	_ = scene.Command(`{"op":"label","id":"spliced","parent":"page","foreground":"#e8e0d0","text":"` + "one two" + `"}`)
}
