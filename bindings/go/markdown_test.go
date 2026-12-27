package argand

import (
	"strings"
	"testing"
)

// The rows of a frame without the spaces behind them, and for each cell its foreground's red as a letter.
func markdownRows(t *testing.T, tree *Tree, size Size) (string, string) {
	t.Helper()
	mustOK(t, tree.Publish(size))
	frame, err := tree.Frame()
	mustOK(t, err)
	var seen, inks []string
	for y := int32(0); y < int32(size.Rows); y++ {
		row, ink := "", ""
		for x := int32(0); x < int32(size.Columns); x++ {
			cell, _ := frame.Cell(Point{X: x, Y: y})
			if cell.Glyph == "" || cell.Glyph == " " {
				row, ink = row+" ", ink+" "
			} else {
				row, ink = row+cell.Glyph, ink+string(rune(cell.Style.Foreground.Red))
			}
		}
		seen, inks = append(seen, strings.TrimRight(row, " ")), append(inks, strings.TrimRight(ink, " "))
	}
	return strings.TrimRight(strings.Join(seen, "/"), "/"), strings.TrimRight(strings.Join(inks, "/"), "/")
}

func ink(letter byte) Color { return Color{Red: letter, Alpha: 255} }

func TestCodeInColor(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	style := &CodeStyle{Plain: ink('.'), Comment: ink('c'), Keyword: ink('k'), Type: ink('t'), Constant: ink('n'), String: ink('s'), Number: ink('0'), Name: ink('a'), Function: ink('f'), Numbers: ink('N')}
	options := CodeOptions{Text: "int a; // b\n\tf(7)", Language: "C", Style: style, Numbers: true, FirstNumber: 9, TabStop: 2}
	node, err := tree.MountCode(Node{}, MountOptions{Enabled: true}, options)
	mustOK(t, err)
	seen, inks := markdownRows(t, tree, Size{Columns: 20, Rows: 3})
	if seen != " 9  int a; // b/10    f(7)" || inks != " N  ttt .. cc c/NN    f.0." {
		t.Fatalf("code = %q, %q", seen, inks)
	}
	options.Languages = []CodeLanguage{{Names: "pond", Keywords: "a"}}
	options.Language = "pond"
	mustOK(t, tree.ConfigureCode(node, options))
	if _, inks = markdownRows(t, tree, Size{Columns: 20, Rows: 3}); !strings.HasPrefix(inks, " N  ... k. ") {
		t.Fatalf("a language of one's own = %q", inks)
	}
	options.Language = "klingon"
	if err := tree.ConfigureCode(node, options); err != InvalidArgument {
		t.Fatalf("an unknown language = %v", err)
	}
}

func TestMarkdownArrives(t *testing.T) {
	tree, err := NewTree()
	mustOK(t, err)
	defer tree.Close()
	style := &MarkdownStyle{Text: ink('.'), Marks: ink('m'), Heading: [6]Color{ink('1')}, Strong: ink('S'), Emphasis: ink('E'), Link: ink('L'), Code: ink('C')}
	node, err := tree.MountMarkdown(Node{}, MountOptions{Enabled: true}, MarkdownOptions{Text: "# A\n- *b* **c", Open: true, Style: style, ASCII: true})
	mustOK(t, err)
	size := Size{Columns: 12, Rows: 6}
	if seen, inks := markdownRows(t, tree, size); seen != "A/============//- b c" || inks != "1/mmmmmmmmmmmm//m E S" {
		t.Fatalf("markdown = %q, %q", seen, inks)
	}
	// The two bytes of one letter come one after the other.
	mustOK(t, tree.AppendMarkdown(node, []byte("\xc3"), true))
	mustOK(t, tree.AppendMarkdown(node, []byte("\xa9** [d](e)"), false))
	if seen, inks := markdownRows(t, tree, size); seen != "A/============//- b c\u00e9 d" || inks != "1/mmmmmmmmmmmm//m E SS L" {
		t.Fatalf("markdown after more = %q, %q", seen, inks)
	}
	view, err := tree.Markdown(node)
	mustOK(t, err)
	if view != (MarkdownView{Bytes: 24, Blocks: 2}) {
		t.Fatalf("view = %+v", view)
	}
	if err := tree.AppendMarkdown(node, []byte("\xff"), true); err != InvalidArgument {
		t.Fatalf("bytes that are no text = %v", err)
	}
	mustOK(t, tree.SetMarkdown(node, "`x`", false))
	if seen, inks := markdownRows(t, tree, size); seen != "x" || inks != "C" {
		t.Fatalf("another text = %q, %q", seen, inks)
	}
	mustOK(t, tree.ConfigureMarkdown(node, MarkdownOptions{Text: "a|b\n-|-\n", Style: style, ASCII: true}))
	if seen, _ := markdownRows(t, tree, size); seen != "a | b/--+--" {
		t.Fatalf("a table = %q", seen)
	}
}
