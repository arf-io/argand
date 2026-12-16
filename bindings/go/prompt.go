package argand

/*
#include <argand/prompt.h>
*/
import "C"

// PromptFlow is how a prompt sizes and scrolls its text.
type PromptFlow uint32

const (
	// PromptMarquee is one row that scrolls to keep the caret visible.
	PromptMarquee PromptFlow = C.ARGAND_PROMPT_MARQUEE
	// PromptGrow wraps and grows between MinRows and MaxRows.
	PromptGrow PromptFlow = C.ARGAND_PROMPT_GROW
	// PromptGrowWords grows like PromptGrow and wraps between words.
	PromptGrowWords PromptFlow = C.ARGAND_PROMPT_GROW_WORDS
)

// PromptOptions configures a prompt over an editor, starting from the stock
// options (stock text and caret colors, one marquee row, no chrome): a zero
// member keeps the stock value and a nil tint the stock tint. Labels, chrome,
// key maps, the caret and input effects are in the raw layer.
//
// The prompt can be a material with no callback. FillPaint, SelectionPaint and
// InkPaint are sampled at PaintOrigin plus the cell, in place of the fill,
// selection and text colors. With FillIndexRows the fill's sample index is
// each row's distance from the caret's row; the ink's cluster n samples at
// InkIndex + InkIndexStep*n. Stars draws stock twinkling cells over the fill
// and beneath the text. With any of these and no RepaintUs the prompt
// repaints 30 times a second. The mount keeps the editor, paints and stars.
type PromptOptions struct {
	Editor                    *Editor
	Flow                      PromptFlow
	MinRows, MaxRows          uint32
	Insets                    Insets
	Fill, Text, Selection     *Tint
	SubmitOnEnter, BareMarks  bool
	RepaintUs                 uint64
	FillPaint, SelectionPaint *PaintSource
	InkPaint                  *PaintSource
	FillIndexRows             bool
	InkIndex, InkIndexStep    float64
	Stars                     *CellStars
	PaintOrigin               Point
}

func (options PromptOptions) native(arena *RawArena, editor *C.ArgandEditor) (*C.ArgandPromptOptions, error) {
	records, err := nativeSlice[C.ArgandPromptOptions](arena, 1)
	if err != nil {
		return nil, err
	}
	native := &records[0]
	*native = C.argand_prompt_options_default()
	native.editor = editor
	if options.Flow != 0 {
		native.flow = C.ArgandPromptFlow(options.Flow)
	}
	if options.MinRows != 0 {
		native.min_rows = C.uint32_t(options.MinRows)
	}
	if options.MaxRows != 0 {
		native.max_rows = C.uint32_t(options.MaxRows)
	}
	if options.Insets != (Insets{}) {
		native.insets = options.Insets.native()
	}
	for _, tint := range []struct {
		value *Tint
		out   *C.ArgandTint
	}{{options.Fill, &native.fill}, {options.Text, &native.text}, {options.Selection, &native.selection}} {
		if tint.value != nil {
			*tint.out = tint.value.native()
		}
	}
	if options.SubmitOnEnter {
		native.submit_on_enter = true
	}
	native.bare_marks = C.bool(options.BareMarks)
	if options.RepaintUs != 0 {
		native.repaint_us = C.ArgandTimeUs(options.RepaintUs)
	}
	if native.fill_paint, err = options.FillPaint.native(arena); err != nil {
		return nil, err
	}
	if native.selection_paint, err = options.SelectionPaint.native(arena); err != nil {
		return nil, err
	}
	if native.ink_paint, err = options.InkPaint.native(arena); err != nil {
		return nil, err
	}
	native.fill_index_rows = C.bool(options.FillIndexRows)
	native.ink_index, native.ink_index_step = C.double(options.InkIndex), C.double(options.InkIndexStep)
	if options.Stars != nil {
		stars, err := nativeSlice[C.ArgandCellStars](arena, 1)
		if err != nil {
			return nil, err
		}
		if stars[0], err = options.Stars.native(arena); err != nil {
			return nil, err
		}
		native.stars = &stars[0]
	}
	native.paint_origin = options.PaintOrigin.native()
	return native, nil
}

// promptLease builds the options in a lease that also retains the editor for
// as long as the node keeps the lease.
func (tree *Tree) promptLease(options PromptOptions) (*lease, *C.ArgandPromptOptions, error) {
	if options.Editor == nil {
		return nil, nil, InvalidArgument
	}
	editor := options.Editor.state
	if editor == nil {
		return nil, nil, StaleReference
	}
	state := tree.state
	held := &lease{}
	native, err := options.native(held.storage(state), editor.native)
	if err == nil {
		err = state.retainEditorView(editorViewLease{editor})
	}
	if err != nil {
		held.release()
		return nil, nil, err
	}
	held.releases = append(held.releases, func() { state.dropEditorResource(editor) })
	return held, native, nil
}

// MountPrompt mounts a prompt that draws options.Editor.
func (tree *Tree) MountPrompt(parent Node, mount MountOptions, options PromptOptions) (Node, error) {
	var held *lease
	kept := false
	node, err := tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var record *C.ArgandPromptOptions
		var err error
		if held, record, err = tree.promptLease(options); err != nil {
			return nativeStatus(err)
		}
		status := C.argand_prompt_mount(native, parent, mount.native(), record, out)
		if status == C.ARGAND_RESULT_OK {
			kept = true
			tree.state.keep(*out, leaseOptions, held)
		}
		return status
	})
	if !kept {
		held.release()
	}
	return node, err
}

// SetPrompt replaces every option of a mounted prompt.
func (tree *Tree) SetPrompt(node Node, options PromptOptions) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		held, record, err := tree.promptLease(options)
		if err != nil {
			return nativeStatus(err)
		}
		status := C.argand_prompt_set(native, id, record)
		if status == C.ARGAND_RESULT_OK {
			tree.state.keep(id, leaseOptions, held)
		} else {
			held.release()
		}
		return status
	})
}
