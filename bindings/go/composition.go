package argand

/*
#include <argand/viewport.h>
#include <argand/widgets.h>

static ArgandResult go_panel_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               ArgandPanelOptions panel, ArgandNodeId *out)
{
    return argand_panel_mount(tree, parent, mount, &panel, out);
}

static ArgandResult go_panel_set(ArgandTree *tree, ArgandNodeId node, ArgandPanelOptions panel)
{
    return argand_panel_set(tree, node, &panel);
}
*/
import "C"

import "runtime"

// PanelOptions frame a single child. The strokes default to light square
// corners, or ASCII with ASCII; Glyphs replaces any of them (see
// StockBorder). Background shades every cell already drawn under the panel,
// over the fill and beneath the frame; animate it with a paint hook's
// RepaintUs. TitleInset is the title's column from the frame's left edge
// (zero is one).
type PanelOptions struct {
	Fill          Color
	Padding       Insets
	Framed, ASCII bool
	Border        Style
	Title         string
	TitleStyle    Style
	Glyphs        BorderGlyphs
	Background    CellShade
	TitleInset    uint32
}

func (panel PanelOptions) native(state *treeState, held *lease) (C.ArgandPanelOptions, error) {
	glyphs, err := panel.Glyphs.native()
	return C.ArgandPanelOptions{fill: panel.Fill.native(), framed: C.bool(panel.Framed), ascii: C.bool(panel.ASCII),
		border: panel.Border.native(), title: labelOptions(panel.Title, panel.TitleStyle),
		padding: C.ArgandBoxInsets{left: C.uint32_t(panel.Padding.Left), top: C.uint32_t(panel.Padding.Top),
			right: C.uint32_t(panel.Padding.Right), bottom: C.uint32_t(panel.Padding.Bottom)},
		glyphs: glyphs, background: panelBackground(state, held, panel.Background),
		title_inset: C.uint32_t(panel.TitleInset)}, err
}

// MountPanel copies the panel options and title. A panel has at most one
// direct child, which can be a layout or another container. The tree keeps
// the background shade until the panel is set again or removed.
func (tree *Tree) MountPanel(parent Node, options MountOptions, panel PanelOptions) (Node, error) {
	return tree.mountLeased(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := panel.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.go_panel_mount(native, parent, options.native(), record, out)
		runtime.KeepAlive(panel)
		return result
	})
}

func (tree *Tree) SetPanel(node Node, panel PanelOptions) error {
	return tree.setLeased(node, func(native *C.ArgandTree, id C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := panel.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.go_panel_set(native, id, record)
		runtime.KeepAlive(panel)
		return result
	})
}

type ViewportOptions struct {
	ScrollColumns, ScrollRows bool
	Requested                 Size
}

type ViewportState struct {
	Placed                       bool
	Child                        Node
	Viewport, Content, Effective Size
}

func (options ViewportOptions) native() C.ArgandViewportOptions {
	return C.ArgandViewportOptions{scroll_columns: C.bool(options.ScrollColumns), scroll_rows: C.bool(options.ScrollRows),
		requested: options.Requested.native()}
}

// ResolveScroll clamps each requested offset to the available distance.
func ResolveScroll(options ViewportOptions, viewport, content Size) (Size, error) {
	if err := ensureABI(); err != nil {
		return Size{}, err
	}
	return sizeFromNative(C.argand_scroll_resolve(options.native(), viewport.native(), content.native())), nil
}

// AnchorRect positions the child in parent coordinates and translates it by offset.
func AnchorRect(parent, child Size, horizontal, vertical BoxAlign, offset Point) (Rect, error) {
	if err := ensureABI(); err != nil {
		return Rect{}, err
	}
	var out C.ArgandCellRect
	if err := check(C.argand_anchor_rect(parent.native(), child.native(), C.ArgandBoxAlign(horizontal),
		C.ArgandBoxAlign(vertical), offset.native(), &out)); err != nil {
		return Rect{}, err
	}
	return rectFromNative(out), nil
}

func (tree *Tree) MountViewport(parent Node, options MountOptions, viewport ViewportOptions) (Node, error) {
	return tree.mountNative(parent, func(tree *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_viewport_mount(tree, parent, options.native(), viewport.native(), out)
	})
}

func (tree *Tree) SetViewport(node Node, viewport ViewportOptions) error {
	return tree.callNode(node, func(tree *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_viewport_set(tree, id, viewport.native())
	})
}

// Viewport returns the scroll and placement from the last published frame.
func (tree *Tree) Viewport(node Node) (ViewportState, error) {
	state, err := tree.acquire()
	if err != nil {
		return ViewportState{}, err
	}
	defer state.release()
	id, err := state.reference(node)
	if err != nil {
		return ViewportState{}, err
	}
	var out C.ArgandViewportView
	if err := check(C.argand_viewport_view(state.native, id, &out)); err != nil {
		return ViewportState{}, err
	}
	return ViewportState{Placed: bool(out.placed), Child: state.node(out.child),
		Viewport: sizeFromNative(out.viewport), Content: sizeFromNative(out.content),
		Effective: sizeFromNative(out.effective)}, nil
}
