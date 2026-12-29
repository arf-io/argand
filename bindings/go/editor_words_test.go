package argand

import "testing"

func TestEditorWords(t *testing.T) {
	editor, err := NewEditor("one two three", EditorOptions{})
	mustOK(t, err)
	defer editor.Close()
	keys := &EditorKeyMap{Bindings: []EditorBinding{
		{Chord: KeyChord{Code: 'b'}, Action: EditorMoveCaret, Move: WordPrevious},
		{Chord: KeyChord{Code: 'w'}, Action: EditorDeleteWordPrevious},
		{Chord: KeyChord{Code: 'd'}, Action: EditorDeleteWordNext},
	}}
	mustOK(t, editor.Move(DocumentEnd, false))
	for _, step := range []struct {
		key  uint32
		text string
	}{{'b', "one two three"}, {'w', "one three"}, {'d', "one "}} {
		handled, err := editor.HandleKey(KeyInput{Code: step.key}, keys)
		if !must(t, handled, err) {
			t.Fatalf("%c was not handled", step.key)
		}
		value, err := editor.Value()
		if must(t, value, err) != step.text {
			t.Fatalf("after %c the text is %q, not %q", step.key, value, step.text)
		}
	}
}
