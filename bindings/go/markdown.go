package argand

/*
#include <argand/markdown.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

// CodeLanguage is a language as far as its colors go: lists of words and marks with spaces between, and pairs of what
// opens and what closes. Names are what it is called, in any case: "c h".
type CodeLanguage struct {
	Names, Keywords, Types, Constants string
	Comments                          string // What begins a comment that ends with its line: "//".
	CommentPairs                      string
	Strings                           string // Pairs around a string of one line, in which a backslash takes the next character with it.
	LongStrings                       string // The same over many lines.
	RawStrings                        string // Over many lines, and a backslash is only itself.
	Characters                        string // Marks around one character.
	Marks                             string // A word right after one of these is a name: "@" or "$".
	NestedComments, CapitalTypes      bool
	Keys                              bool // A string before a colon is a name.
	AnyCase                           bool
}

// CodeStyle holds the colors of code. A zero color is the stock one.
type CodeStyle struct {
	Plain, Comment, Keyword, Type, Constant, String, Number, Name, Function Color
	Background, Numbers                                                     Color
	Width                                                                   WidthPolicy
}

// CodeOptions are the text of a program and how it is shown. An empty Language is plain text, and a name that nobody
// has is refused. Languages of your own are asked before the stock ones.
type CodeOptions struct {
	Text        string
	Language    string
	Languages   []CodeLanguage
	Style       *CodeStyle
	Wrap        bool // A line that is too long goes on in the next row. Otherwise it ends in an ellipsis.
	Numbers     bool
	FirstNumber uint32 // Zero is 1.
	TabStop     uint32 // Zero is 4.
	MaxBytes    uint   // Zero allows 1 MiB.
}

// MarkdownStyle holds the colors of Markdown. A zero color is the stock one, and a zero Background leaves what is there.
type MarkdownStyle struct {
	Text, Marks                    Color
	Heading                        [6]Color // From the largest down.
	Strong, Emphasis, Strike, Link Color
	Code, CodeBackground           Color // In a line of text.
	Background                     Color
	Blocks                         *CodeStyle
	Width                          WidthPolicy
}

// MarkdownOptions are a text in Markdown and how it is shown. With Open more of it is on its way: what is begun at its
// end is shown as if it were finished.
type MarkdownOptions struct {
	Text                 string
	Open                 bool
	Style                *MarkdownStyle
	Languages            []CodeLanguage
	ASCII                bool // - + | in place of bullets, lines and bars.
	TabStop              uint32
	MaxBytes             uint
	MaxDepth, MaxColumns uint32
	Plain                bool // Emphasis as colors alone: nothing bold, slanted, underlined or struck.
}

// MarkdownView is how much text has come, in how many blocks.
type MarkdownView struct {
	Bytes, Blocks uint
	Open          bool
}

func nativeLanguages(languages []CodeLanguage, pins *runtime.Pinner) *C.ArgandCodeLanguage {
	if len(languages) == 0 {
		return nil
	}
	out := make([]C.ArgandCodeLanguage, len(languages))
	for index, own := range languages {
		out[index] = C.ArgandCodeLanguage{names: tableText(own.Names, pins), keywords: tableText(own.Keywords, pins), types: tableText(own.Types, pins),
			constants: tableText(own.Constants, pins), comments: tableText(own.Comments, pins), comment_pairs: tableText(own.CommentPairs, pins),
			strings: tableText(own.Strings, pins), long_strings: tableText(own.LongStrings, pins), raw_strings: tableText(own.RawStrings, pins),
			characters: tableText(own.Characters, pins), marks: tableText(own.Marks, pins), nested_comments: C.bool(own.NestedComments),
			capital_types: C.bool(own.CapitalTypes), keys: C.bool(own.Keys), any_case: C.bool(own.AnyCase)}
	}
	pins.Pin(&out[0])
	return &out[0]
}

func (style *CodeStyle) native(pins *runtime.Pinner) *C.ArgandCodeStyle {
	if style == nil {
		return nil
	}
	out := &C.ArgandCodeStyle{background: style.Background.native(), numbers: style.Numbers.native(), width: style.Width.native()}
	for index, color := range [...]Color{style.Plain, style.Comment, style.Keyword, style.Type, style.Constant, style.String, style.Number, style.Name, style.Function} {
		out.foreground[index] = color.native()
	}
	pins.Pin(out)
	return out
}

func (options CodeOptions) native(pins *runtime.Pinner) C.ArgandCodeOptions {
	return C.ArgandCodeOptions{text: tableText(options.Text, pins), language: tableText(options.Language, pins), languages: nativeLanguages(options.Languages, pins),
		language_count: C.size_t(len(options.Languages)), style: options.Style.native(pins), wrap: C.bool(options.Wrap), numbers: C.bool(options.Numbers),
		first_number: C.uint32_t(options.FirstNumber), tab_stop: C.uint32_t(options.TabStop), max_bytes: C.size_t(options.MaxBytes)}
}

func (style *MarkdownStyle) native(pins *runtime.Pinner) *C.ArgandMarkdownStyle {
	if style == nil {
		return nil
	}
	out := &C.ArgandMarkdownStyle{text: style.Text.native(), marks: style.Marks.native(), strong: style.Strong.native(), emphasis: style.Emphasis.native(),
		strike: style.Strike.native(), link: style.Link.native(), code: style.Code.native(), code_background: style.CodeBackground.native(),
		background: style.Background.native(), blocks: style.Blocks.native(pins), width: style.Width.native()}
	for index, color := range style.Heading {
		out.heading[index] = color.native()
	}
	pins.Pin(out)
	return out
}

func (options MarkdownOptions) native(pins *runtime.Pinner) C.ArgandMarkdownOptions {
	return C.ArgandMarkdownOptions{text: tableText(options.Text, pins), open: C.bool(options.Open), style: options.Style.native(pins),
		languages: nativeLanguages(options.Languages, pins), language_count: C.size_t(len(options.Languages)), ascii: C.bool(options.ASCII),
		tab_stop: C.uint32_t(options.TabStop), max_bytes: C.size_t(options.MaxBytes), max_depth: C.uint32_t(options.MaxDepth), max_columns: C.uint32_t(options.MaxColumns),
		plain: C.bool(options.Plain)}
}

// MountCode mounts the text of a program, in color. Put it into a viewport to scroll it.
func (tree *Tree) MountCode(parent Node, mount MountOptions, options CodeOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_code_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureCode replaces the text and how it is shown.
func (tree *Tree) ConfigureCode(node Node, options CodeOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_code_configure(tree, id, &native)
	})
}

// MountMarkdown mounts Markdown, laid out for the width there is. Put it into a viewport to scroll it.
func (tree *Tree) MountMarkdown(parent Node, mount MountOptions, options MarkdownOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_markdown_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureMarkdown replaces everything.
func (tree *Tree) ConfigureMarkdown(node Node, options MarkdownOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_markdown_configure(tree, id, &native)
	})
}

// SetMarkdown replaces the text. When it begins with the text that is there, only what is new is read.
func (tree *Tree) SetMarkdown(node Node, text string, open bool) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		result := C.argand_markdown_set(tree, id, nativeBytes(text), C.bool(open))
		runtime.KeepAlive(text)
		return result
	})
}

// AppendMarkdown adds to the text as it arrives. While it is open it may end within a character.
func (tree *Tree) AppendMarkdown(node Node, more []byte, open bool) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		result := C.argand_markdown_append(tree, id, C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.SliceData(more))), count: C.size_t(len(more))}, C.bool(open))
		runtime.KeepAlive(more)
		return result
	})
}

// Markdown reads how much text has come.
func (tree *Tree) Markdown(node Node) (MarkdownView, error) {
	var out C.ArgandMarkdownView
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_markdown_view(tree, id, &out)
	})
	return MarkdownView{Bytes: uint(out.bytes), Blocks: uint(out.blocks), Open: bool(out.open)}, err
}
