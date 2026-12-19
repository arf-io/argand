package argand

/*
#include <argand/controls.h>

*/
import "C"

import (
	"runtime"
	"unsafe"
)

const ControlIntentKind uint32 = C.ARGAND_INTENT_CONTROL

type ControlEventKind uint32

const (
	ControlActivated       ControlEventKind = C.ARGAND_CONTROL_ACTIVATED
	ControlItemChanged     ControlEventKind = C.ARGAND_CONTROL_ITEM_CHANGED
	ControlCheckboxChanged ControlEventKind = C.ARGAND_CONTROL_CHECKBOX_CHANGED
	ControlChoiceChanged   ControlEventKind = C.ARGAND_CONTROL_CHOICE_CHANGED
	ControlScrollChanged   ControlEventKind = C.ARGAND_CONTROL_SCROLL_CHANGED
	ControlEditorChanged   ControlEventKind = C.ARGAND_CONTROL_EDITOR_CHANGED
	ControlEditorSubmitted ControlEventKind = C.ARGAND_CONTROL_EDITOR_SUBMITTED
)

type ControlEvent struct {
	Kind  ControlEventKind
	Value uint64
}

// DecodeControlIntent checks the kind and payload of a queued stock-control intent.
func DecodeControlIntent(intent Intent) (ControlEvent, error) {
	if err := ensureABI(); err != nil {
		return ControlEvent{}, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.ArgandControlEvent
	err := check(C.argand_control_event_decode(native, &out))
	runtime.KeepAlive(intent.Payload)
	return ControlEvent{Kind: ControlEventKind(out.kind), Value: uint64(out.value)}, err
}

// ControlStyle sets the three stock interaction palettes. Zero widths
// select one column for ambiguous text and two for emoji. Set CustomMarks to
// draw Marks exactly as given; otherwise the stock marks are drawn. Wrap lets
// button, item and checkbox labels wrap over the assigned rows.
type ControlStyle struct {
	Normal, Focused, Engaged Style
	AmbiguousWidth           uint8
	EmojiWidth               uint8
	CustomMarks              bool
	Marks                    ControlMarks
	Wrap                     WrapMode
}

// DefaultControlStyle returns the stock palettes and marks.
func DefaultControlStyle() ControlStyle {
	native := C.argand_control_style_default()
	return ControlStyle{Normal: styleFromNative(native.normal), Focused: styleFromNative(native.focused),
		Engaged: styleFromNative(native.engaged), AmbiguousWidth: uint8(native.width.ambiguous),
		EmojiWidth: uint8(native.width.emoji), CustomMarks: bool(native.custom_marks),
		Marks: controlMarksFrom(&native.marks), Wrap: WrapMode(native.wrap)}
}

func (style *ControlStyle) native() *C.ArgandControlStyle {
	if style == nil {
		return nil
	}
	ambiguous, emoji := style.AmbiguousWidth, style.EmojiWidth
	if ambiguous == 0 {
		ambiguous = 1
	}
	if emoji == 0 {
		emoji = 2
	}
	return &C.ArgandControlStyle{
		normal: style.Normal.native(), focused: style.Focused.native(), engaged: style.Engaged.native(),
		width:        C.ArgandWidthPolicy{ambiguous: C.ArgandWidthChoice(ambiguous), emoji: C.ArgandWidthChoice(emoji)},
		custom_marks: C.bool(style.CustomMarks), marks: style.Marks.native(), wrap: C.ArgandWrapMode(style.Wrap),
	}
}

// ConfigureButton replaces a button's label and style, keeping its focus and
// any press in progress. A nil style selects the stock palette.
func (tree *Tree) ConfigureButton(node Node, label string, style *ControlStyle) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		result := C.argand_button_configure(native, id, nativeBytes(label), style.native())
		runtime.KeepAlive(label)
		return result
	})
}

// ConfigureItem replaces an item's label and style, keeping its selection.
func (tree *Tree) ConfigureItem(node Node, label string, style *ControlStyle) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		result := C.argand_item_configure(native, id, nativeBytes(label), style.native())
		runtime.KeepAlive(label)
		return result
	})
}

// ConfigureCheckbox replaces a checkbox's label and style, keeping its state.
func (tree *Tree) ConfigureCheckbox(node Node, label string, style *ControlStyle) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		result := C.argand_checkbox_configure(native, id, nativeBytes(label), style.native())
		runtime.KeepAlive(label)
		return result
	})
}

// MountButton copies the label and optional style into a stock button.
func (tree *Tree) MountButton(parent Node, options MountOptions, label string, style *ControlStyle) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		result := C.argand_button_mount(tree, parent, options.native(), nativeBytes(label), style.native(), out)
		runtime.KeepAlive(label)
		return result
	})
}

func (tree *Tree) ButtonPressed(node Node) (bool, error) {
	var pressed C.bool
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_button_pressed(native, id, &pressed)
	})
	return bool(pressed), err
}

// MountItem copies the label and style into a selectable item.
func (tree *Tree) MountItem(parent Node, options MountOptions, label string, selected bool, style *ControlStyle) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		result := C.argand_item_mount(tree, parent, options.native(), nativeBytes(label), style.native(), C.bool(selected), out)
		runtime.KeepAlive(label)
		return result
	})
}

func (tree *Tree) Item(node Node) (bool, error) {
	var selected C.bool
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_item_get(native, id, &selected)
	})
	return bool(selected), err
}

func (tree *Tree) SetItem(node Node, selected bool) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_item_set(native, id, C.bool(selected))
	})
}

// MountCheckbox copies the label and optional style into a stock checkbox.
func (tree *Tree) MountCheckbox(parent Node, options MountOptions, label string, checked bool, style *ControlStyle) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		result := C.argand_checkbox_mount(tree, parent, options.native(), nativeBytes(label), style.native(), C.bool(checked), out)
		runtime.KeepAlive(label)
		return result
	})
}

// Checkbox reads the current checkbox state.
func (tree *Tree) Checkbox(node Node) (bool, error) {
	var checked C.bool
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_checkbox_get(native, id, &checked)
	})
	return bool(checked), err
}

func (tree *Tree) SetCheckbox(node Node, checked bool) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_checkbox_set(native, id, C.bool(checked))
	})
}

type ChoiceKind uint32

const (
	ChoiceList   ChoiceKind = C.ARGAND_CHOICE_LIST
	ChoiceRadio  ChoiceKind = C.ARGAND_CHOICE_RADIO
	ChoiceSelect ChoiceKind = C.ARGAND_CHOICE_SELECT
	ChoiceNone   uint       = ^uint(0)
)

type ChoiceEntry struct {
	Label    string
	Disabled bool
}

type ChoiceOptions struct {
	Kind        ChoiceKind
	Entries     []ChoiceEntry
	Selected    uint
	VisibleRows uint32
	Style       *ControlStyle
}

type ChoiceState struct {
	Selected uint
	Expanded bool
}

func (options ChoiceOptions) native(pins *runtime.Pinner) C.ArgandChoiceOptions {
	entries := make([]C.ArgandChoiceEntry, len(options.Entries))
	for index, entry := range options.Entries {
		entries[index].disabled = C.bool(entry.Disabled)
		if entry.Label != "" {
			pins.Pin(unsafe.StringData(entry.Label))
			entries[index].label = nativeBytes(entry.Label)
		}
	}
	var first *C.ArgandChoiceEntry
	if len(entries) != 0 {
		first = &entries[0]
		pins.Pin(first)
	}
	style := options.Style.native()
	if style != nil {
		pins.Pin(style)
	}
	return C.ArgandChoiceOptions{kind: C.ArgandChoiceKind(options.Kind), entries: first, count: C.size_t(len(entries)),
		selected: C.size_t(options.Selected), visible_rows: C.uint32_t(options.VisibleRows), style: style}
}

// MountChoice copies the entries, labels and style. Supply ChoiceNone for no selection.
func (tree *Tree) MountChoice(parent Node, mount MountOptions, options ChoiceOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_choice_mount(tree, parent, mount.native(), &native, out)
	})
}

// ConfigureChoice atomically replaces the choice options and entries.
func (tree *Tree) ConfigureChoice(node Node, options ChoiceOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var pins runtime.Pinner
		defer pins.Unpin()
		native := options.native(&pins)
		return C.argand_choice_configure(tree, id, &native)
	})
}

func (tree *Tree) Choice(node Node) (ChoiceState, error) {
	var out C.ArgandChoiceState
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_choice_get(tree, id, &out)
	})
	return ChoiceState{Selected: uint(out.selected), Expanded: bool(out.expanded)}, err
}

// SetChoice selects an entry or clears the current selection with ChoiceNone.
func (tree *Tree) SetChoice(node Node, selected uint) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_choice_set(tree, id, C.size_t(selected))
	})
}

// Progress fills from the left or the top, or from the far end when
// Reversed. The ramp resolves the boundary cell; a zero ramp selects eighth
// blocks for a horizontal bar, bottom-anchored eighths for a reversed vertical
// bar and a solid block otherwise. Set ASCII for '-' and '#'.
type Progress struct {
	Value, Maximum    uint32
	Filled, Remaining Style
	Vertical          bool
	Reversed, ASCII   bool
	Ramp              GlyphRamp
}

func (progress Progress) native(arena *RawArena) (C.ArgandProgressOptions, error) {
	ramp, err := progress.Ramp.native(arena)
	return C.ArgandProgressOptions{value: C.uint32_t(progress.Value), maximum: C.uint32_t(progress.Maximum),
		filled: progress.Filled.native(), remaining: progress.Remaining.native(), vertical: C.bool(progress.Vertical),
		reversed: C.bool(progress.Reversed), ascii: C.bool(progress.ASCII), ramp: ramp}, err
}

// nativeStatus turns a conversion error into the status a native call reports.
func nativeStatus(err error) C.ArgandResult {
	if native, ok := err.(Result); ok {
		return C.ArgandResult(native)
	}
	return C.ARGAND_RESULT_INVALID_ARGUMENT
}

func (tree *Tree) MountProgress(parent Node, options MountOptions, progress Progress) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var arena RawArena
		defer arena.close()
		native, err := progress.native(&arena)
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_progress_mount(tree, parent, options.native(), native, out)
	})
}

func (tree *Tree) SetProgress(node Node, progress Progress) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var arena RawArena
		defer arena.close()
		options, err := progress.native(&arena)
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_progress_set(native, id, options)
	})
}

func (tree *Tree) Progress(node Node) (Progress, error) {
	var out C.ArgandProgressOptions
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_progress_get(tree, id, &out)
	})
	return Progress{Value: uint32(out.value), Maximum: uint32(out.maximum),
		Filled: styleFromNative(out.filled), Remaining: styleFromNative(out.remaining), Vertical: bool(out.vertical),
		Reversed: bool(out.reversed), ASCII: bool(out.ascii), Ramp: rampFromNative(out.ramp)}, err
}

// CursorOptions uses an explicit phase duration. Zero leaves the cursor
// steady. An empty glyph selects a full block.
type CursorOptions struct {
	Style   Style
	PhaseUs uint64
	Visible bool
	Glyph   Glyph
}

func (cursor CursorOptions) native() (C.ArgandCursorOptions, error) {
	glyph, err := cursor.Glyph.native()
	return C.ArgandCursorOptions{style: cursor.Style.native(), phase_us: C.ArgandTimeUs(cursor.PhaseUs),
		visible: C.bool(cursor.Visible), glyph: glyph}, err
}

func (tree *Tree) MountCursor(parent Node, options MountOptions, cursor CursorOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		native, err := cursor.native()
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_cursor_mount(tree, parent, options.native(), native, out)
	})
}

func (tree *Tree) SetCursor(node Node, cursor CursorOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		native, err := cursor.native()
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_cursor_set(tree, id, native)
	})
}

// WaitOptions default to a four-step braille spinner, or the ASCII bar with
// ASCII. Frames supplies one glyph per phase. A nonempty Sequence, one
// grapheme cluster per frame, takes precedence and is copied. A positive
// InkAlpha mixes the frame's Ink over the cell beneath in place of Style.
type WaitOptions struct {
	Style    Style
	PhaseUs  uint64
	ASCII    bool
	Frames   GlyphPattern
	Sequence string
	Ink      Color
	InkAlpha float64
}

func (wait WaitOptions) native(arena *RawArena) (C.ArgandWaitOptions, error) {
	frames, err := wait.Frames.native(arena)
	return C.ArgandWaitOptions{style: wait.Style.native(), phase_us: C.ArgandTimeUs(wait.PhaseUs), ascii: C.bool(wait.ASCII),
		frames: frames, sequence: nativeBytes(wait.Sequence), ink: wait.Ink.native(),
		ink_alpha: C.double(wait.InkAlpha)}, err
}

func (tree *Tree) MountWait(parent Node, options MountOptions, wait WaitOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		var arena RawArena
		defer arena.close()
		native, err := wait.native(&arena)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.argand_wait_mount(tree, parent, options.native(), native, out)
		runtime.KeepAlive(wait.Sequence)
		return result
	})
}

func (tree *Tree) SetWait(node Node, wait WaitOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		var arena RawArena
		defer arena.close()
		native, err := wait.native(&arena)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.argand_wait_set(tree, id, native)
		runtime.KeepAlive(wait.Sequence)
		return result
	})
}

// Scrollbar offsets are clamped to the available content range on set and
// mount. The stock track is a light line that turns heavy under focus and the
// stock thumb a full block; ASCII selects '.', '#' and a focused '@'. Empty
// glyphs select the stock ones.
type Scrollbar struct {
	Content, Viewport, Offset uint32
	Thumb, Track              Style
	Vertical                  bool
	ASCII                     bool
	ThumbGlyph, TrackGlyph    Glyph
	FocusedThumbGlyph         Glyph
	FocusedTrackGlyph         Glyph
}

func (bar Scrollbar) native() (C.ArgandScrollBarOptions, error) {
	out := C.ArgandScrollBarOptions{content: C.uint32_t(bar.Content), viewport: C.uint32_t(bar.Viewport),
		offset: C.uint32_t(bar.Offset), thumb: bar.Thumb.native(), track: bar.Track.native(), vertical: C.bool(bar.Vertical),
		ascii: C.bool(bar.ASCII)}
	for _, glyph := range []struct {
		glyph Glyph
		out   *C.ArgandGlyph
	}{{bar.ThumbGlyph, &out.thumb_glyph}, {bar.TrackGlyph, &out.track_glyph},
		{bar.FocusedThumbGlyph, &out.focused_thumb_glyph}, {bar.FocusedTrackGlyph, &out.focused_track_glyph}} {
		native, err := glyph.glyph.native()
		if err != nil {
			return out, err
		}
		*glyph.out = native
	}
	return out, nil
}

func (tree *Tree) MountScrollbar(parent Node, options MountOptions, bar Scrollbar) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		native, err := bar.native()
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_scrollbar_mount(tree, parent, options.native(), native, out)
	})
}

func (tree *Tree) SetScrollbar(node Node, bar Scrollbar) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		native, err := bar.native()
		if err != nil {
			return nativeStatus(err)
		}
		return C.argand_scrollbar_set(tree, id, native)
	})
}

func (tree *Tree) Scrollbar(node Node) (Scrollbar, error) {
	var out C.ArgandScrollBarOptions
	err := tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_scrollbar_get(tree, id, &out)
	})
	return Scrollbar{Content: uint32(out.content), Viewport: uint32(out.viewport), Offset: uint32(out.offset),
		Thumb: styleFromNative(out.thumb), Track: styleFromNative(out.track), Vertical: bool(out.vertical),
		ASCII: bool(out.ascii), ThumbGlyph: glyphFromNative(out.thumb_glyph), TrackGlyph: glyphFromNative(out.track_glyph),
		FocusedThumbGlyph: glyphFromNative(out.focused_thumb_glyph),
		FocusedTrackGlyph: glyphFromNative(out.focused_track_glyph)}, err
}
