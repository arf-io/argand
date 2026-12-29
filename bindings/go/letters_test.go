package argand

import (
	"errors"
	"reflect"
	"strings"
	"testing"
)

// After tests/consumer/letters.c.

var lettersInk = Style{Foreground: Color{Red: 235, Green: 240, Blue: 250, Alpha: 255}}

// marks writes a letter for each entry, looking as the entry says.
type marks struct {
	ComponentBase
	looks []Letters
}

func (letters marks) Measure(*Measure, Constraints) (Size, error) {
	return Size{Columns: uint32(len(letters.looks)), Rows: 1}, nil
}

func (letters marks) Paint(paint *Paint, _ Size) error {
	for x, look := range letters.looks {
		if err := errors.Join(paint.Letters(look), paint.Glyph(Point{X: int32(x)}, string(rune('a'+x)), 1, lettersInk)); err != nil {
			return err
		}
	}
	return nil
}

func lettersFrame(t *testing.T, tree *Tree, size Size) Frame {
	t.Helper()
	mustOK(t, tree.Publish(size))
	frame, err := tree.Frame()
	return must(t, frame, err)
}

// lettersAt is how the first letter of a word on the screen looks.
func lettersAt(t *testing.T, frame Frame, size Size, word string) Letters {
	t.Helper()
	for y := range int32(size.Rows) {
		line, at := "", []int32{}
		for x := range int32(size.Columns) {
			cell, err := frame.Cell(Point{X: x, Y: y})
			glyph := must(t, cell, err).Glyph
			if glyph == "" {
				glyph = " "
			}
			for range glyph {
				at = append(at, x)
			}
			line += glyph
		}
		if index := strings.Index(line, word); index >= 0 {
			cell, err := frame.Cell(Point{X: at[len([]rune(line[:index]))], Y: y})
			return must(t, cell, err).Letters
		}
	}
	t.Fatalf("%q is not on the screen", word)
	return 0
}

func TestLettersOfAComponent(t *testing.T) {
	if LettersBold|LettersItalic|LettersUnderline|LettersStrike != LettersAll {
		t.Error("the four marks are not all")
	}
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	want := []Letters{LettersBold, 0, LettersItalic | LettersStrike, LettersAll}
	_, err = tree.Mount(Node{}, MountOptions{Enabled: true}, marks{looks: want})
	mustOK(t, err)
	frame := lettersFrame(t, tree, Size{Columns: 6, Rows: 1})
	var got []Letters
	for x := range int32(6) {
		cell, cellErr := frame.Cell(Point{X: x})
		got = append(got, must(t, cell, cellErr).Letters)
	}
	if !reflect.DeepEqual(got, append(want, 0, 0)) {
		t.Errorf("letters = %v", got)
	}
}

func TestLettersOfLabelsTablesAndMarkdown(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	size, shown := Size{Columns: 24, Rows: 6}, MountOptions{Enabled: true}
	root, err := tree.MountBox(Node{}, shown, Box{Kind: BoxColumn})
	mustOK(t, err)
	label, err := tree.MountLabelWith(root, shown, Label{Text: "up", Style: lettersInk, Link: linkOne, Letters: LettersBold | LettersUnderline})
	mustOK(t, err)
	_, err = tree.MountTable(root, shown, TableOptions{Columns: []TableColumn{{Title: "Name"}}, Rows: [][]string{{"ant"}}, HeaderLetters: LettersBold})
	mustOK(t, err)
	_, err = tree.MountMarkdown(root, shown, MarkdownOptions{Text: "**strong** *slant* ~~struck~~"})
	mustOK(t, err)
	_, err = tree.MountMarkdown(root, shown, MarkdownOptions{Text: "**alone**", Plain: true})
	mustOK(t, err)
	frame := lettersFrame(t, tree, size)
	for word, want := range map[string]Letters{"up": LettersBold | LettersUnderline, "Name": LettersBold, "ant": 0, "strong": LettersBold, "slant": LettersItalic, "struck": LettersStrike, "alone": 0} {
		if got := lettersAt(t, frame, size, word); got != want {
			t.Errorf("%s looks %v, not %v", word, got, want)
		}
	}
	if links := treeLinks(t, tree); len(links) != 1 || links[0].Address != linkOne {
		t.Errorf("a label with letters lost its link: %+v", links)
	}
	mustOK(t, tree.SetLabelWith(label, Label{Text: "up", Style: lettersInk}))
	if got := lettersAt(t, lettersFrame(t, tree, size), size, "up"); got != 0 {
		t.Errorf("a label that was set again looks %v", got)
	}
}

func TestAMarkThatIsNoneIsRefused(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	for _, unknown := range []Letters{16, LettersBold | 256, ^Letters(0)} {
		if _, err := tree.MountLabelWith(Node{}, MountOptions{Enabled: true}, Label{Text: "x", Letters: unknown}); !errors.Is(err, InvalidArgument) {
			t.Errorf("a label took %v: %v", unknown, err)
		}
		if _, err := tree.MountTable(Node{}, MountOptions{Enabled: true}, TableOptions{Columns: []TableColumn{{Title: "Name"}}, HeaderLetters: unknown}); !errors.Is(err, InvalidArgument) {
			t.Errorf("a table took %v: %v", unknown, err)
		}
	}
}

func TestLettersGoToATerminalThatKnowsThem(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	_, err = tree.MountLabelWith(Node{}, MountOptions{Enabled: true}, Label{Text: "up", Style: lettersInk, Letters: LettersBold | LettersStrike})
	mustOK(t, err)
	frame := lettersFrame(t, tree, Size{Columns: 4, Rows: 1})
	for known, want := range map[Letters][2]bool{0: {false, false}, LettersBold: {true, false}, LettersAll: {true, true}} {
		var out strings.Builder
		mustOK(t, frame.WriteANSI(&out, ANSIOptions{Capabilities: TerminalCapabilities{Color: TerminalTruecolor, Interactive: true, UTF8: true, Letters: known}}, 0))
		has := func(code string) bool {
			for _, part := range strings.Split(out.String(), "\x1b[") {
				if end := strings.IndexByte(part, 'm'); end >= 0 {
					for _, number := range strings.Split(part[:end], ";") {
						if number == code && !strings.HasPrefix(part, "38") && !strings.HasPrefix(part, "48") {
							return true
						}
					}
				}
			}
			return false
		}
		if got := [2]bool{has("1"), has("9")}; got != want {
			t.Errorf("a terminal that knows %v gets %v: %q", known, got, out.String())
		}
	}
}
