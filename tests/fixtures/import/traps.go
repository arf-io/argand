// Literals a reader can get wrong, in Go.
package main

import "fmt"

const (
	who  = "first"
	rune = '`'
)

func main() {
	var b []byte
	b = fmt.Appendf(b, "{\"op\":\"label\",\"id\":\"%[1]s\",\"text\":\"%[1]s %v\"}", who, 2)
	s := "{\"op\":\"label\",\"id\":\"esc\",\"text\":\"\101\x41\u00e9\U0001F319\"}"
	r := `{"op":"label","id":"raw","text":"\n stays"}`
	e := fmt.Errorf("{\"op\":\"label\",\"id\":\"error\"}")
	fmt.Println(b, s, r, e, rune)
}
