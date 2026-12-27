package argand

/*
#include <argand/gradient_fill.h>
#include <argand/scene.h>
*/
import "C"

import "unsafe"

// ColorDepth is how many colors a terminal shows.
type ColorDepth uint32

const (
	DepthTruecolor ColorDepth = C.ARGAND_DEPTH_TRUECOLOR
	// DepthPalette has the colors of a palette and no others.
	DepthPalette ColorDepth = C.ARGAND_DEPTH_PALETTE
	// DepthMono has none: a character on the ground, taken as white on black.
	DepthMono ColorDepth = C.ARGAND_DEPTH_MONO
)

// TerminalColors are what a terminal shows. The zero value is a terminal of true color. An empty Palette with DepthPalette
// is the reference palette of xterm, with 256 colors. Matte lies beneath what is translucent. Lacks may name
// CellGlyphsHalfBlocks and CellGlyphsBraille.
type TerminalColors struct {
	Depth   ColorDepth
	Palette Palette
	Matte   Color
	ASCII   bool
	Width   WidthPolicy
	Lacks   CellGlyphs
}

func (colors TerminalColors) native(arena *RawArena) (C.ArgandTerminalColors, error) {
	palette, err := colors.Palette.native(arena)
	return C.ArgandTerminalColors{depth: C.ArgandColorDepth(colors.Depth), palette: palette, matte: colors.Matte.native(),
		ascii: C.bool(colors.ASCII), width: colors.Width.native(), lacks: C.uint32_t(colors.Lacks)}, err
}

func terminalColorsFromNative(native C.ArgandTerminalColors) TerminalColors {
	colors := TerminalColors{Depth: ColorDepth(native.depth), Matte: colorFromNative(native.matte), ASCII: bool(native.ascii),
		Width: WidthPolicy{Ambiguous: WidthChoice(native.width.ambiguous), Emoji: WidthChoice(native.width.emoji)},
		Lacks: CellGlyphs(native.lacks)}
	for _, color := range unsafe.Slice(native.palette.colors, int(native.palette.count)) {
		colors.Palette = append(colors.Palette, colorFromNative(color))
	}
	return colors
}

func setTerminalColors(native *C.ArgandTree, colors TerminalColors) C.ArgandResult {
	var arena RawArena
	defer arena.close()
	record, err := colors.native(&arena)
	if err != nil {
		return C.ARGAND_RESULT_ALLOCATION_FAILED
	}
	return C.argand_tree_set_terminal_colors(native, &record)
}

// SetTerminalColors says what the terminal shows. GradientCell chooses its characters and colors by it; everything else is
// drawn as in true color, and the presenter reduces it. A terminal host sets it as it opens.
func (tree *Tree) SetTerminalColors(colors TerminalColors) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(setTerminalColors(state.native, colors))
}

// TerminalColors returns what was set, the palette without the entries that repeat.
func (tree *Tree) TerminalColors() (TerminalColors, error) {
	state, err := tree.acquire()
	if err != nil {
		return TerminalColors{}, err
	}
	defer state.release()
	var out C.ArgandTerminalColors
	if err := state.finish(C.argand_tree_terminal_colors(state.native, &out)); err != nil {
		return TerminalColors{}, err
	}
	return terminalColorsFromNative(out), nil
}

// SetTerminalColors says what the terminal shows, as Tree.SetTerminalColors does.
func (scene *Scene) SetTerminalColors(colors TerminalColors) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		return setTerminalColors(C.argand_scene_tree(native), colors)
	})
}

// GradientShape is the way a gradient runs. Rows count for the height they have, so that circles are round.
type GradientShape uint32

const (
	// GradientLinear runs along the line from From to To.
	GradientLinear GradientShape = C.ARGAND_GRADIENT_LINEAR
	// GradientRadial runs out from From in circles, the last through To.
	GradientRadial GradientShape = C.ARGAND_GRADIENT_RADIAL
	// GradientConic turns around From, beginning at To.
	GradientConic GradientShape = C.ARGAND_GRADIENT_CONIC
	// GradientDiamond is GradientRadial with diamonds for circles.
	GradientDiamond GradientShape = C.ARGAND_GRADIENT_DIAMOND
)

// GradientTarget is what takes the color of a gradient.
type GradientTarget uint32

const (
	// GradientBackground colors the ground of each cell.
	GradientBackground GradientTarget = C.ARGAND_GRADIENT_BACKGROUND
	// GradientForeground colors the letters that are there.
	GradientForeground GradientTarget = C.ARGAND_GRADIENT_FOREGROUND
	GradientBoth       GradientTarget = C.ARGAND_GRADIENT_BOTH
	// GradientCell draws finer than a cell, with the characters of Glyphs. Letters that are there stay.
	GradientCell GradientTarget = C.ARGAND_GRADIENT_CELL
)

// GradientFill is a sweep of color over a rectangle of cells. From and To are in cells from its upper left; both zero run
// from the left edge to the right, or from the center to the middle of the right edge. A nil Interpolation mixes in OKLab
// and brings colors into the gamut by their chroma, and a nil Composite lays the gradient over what is there the same way.
type GradientFill struct {
	Gradient      Gradient
	Shape         GradientShape
	From, To      ContinuousPoint
	Interpolation *ColorInterpolation
	Target        GradientTarget
	Glyphs        CellGlyphs // GradientCell: zero is the glyph style of the tree, or CellGlyphsFinest.
	Composite     *CompositeOptions
	Background    *Gradient       // GradientBoth: another gradient for the ground.
	Offset        float64         // GradientBoth: how far the ground is ahead of the letters.
	Aspect        float64         // The height of a cell over its width; zero is what the host told, or 2.
	Owner         uint64          // Surface.FillGradient: of what is written; zero leaves each cell the owner it has.
	Terminal      *TerminalColors // GradientCell: nil is what the tree was told.
}

func (fill GradientFill) native(arena *RawArena) (C.ArgandGradientFill, error) {
	gradient, err := fill.Gradient.native(arena)
	if err != nil {
		return C.ArgandGradientFill{}, err
	}
	out := C.ArgandGradientFill{gradient: gradient, shape: C.ArgandGradientShape(fill.Shape),
		from: C.ArgandPoint{x: C.double(fill.From.X), y: C.double(fill.From.Y)},
		to:   C.ArgandPoint{x: C.double(fill.To.X), y: C.double(fill.To.Y)}, target: C.ArgandGradientTarget(fill.Target),
		glyphs: C.uint32_t(fill.Glyphs), offset: C.double(fill.Offset), aspect: C.double(fill.Aspect),
		owner: C.ArgandOwnerToken(fill.Owner)}
	if fill.Interpolation != nil {
		out.interpolation = fill.Interpolation.native()
		out.set |= C.ARGAND_GRADIENT_SET_INTERPOLATION
	}
	if fill.Composite != nil {
		out.composite = fill.Composite.record()
		out.set |= C.ARGAND_GRADIENT_SET_COMPOSITE
	}
	if fill.Background != nil {
		background, err := nativeSlice[C.ArgandGradient](arena, 1)
		if err != nil {
			return C.ArgandGradientFill{}, err
		}
		if background[0], err = fill.Background.native(arena); err != nil {
			return C.ArgandGradientFill{}, err
		}
		out.background = &background[0]
	}
	if fill.Terminal != nil {
		terminal, err := nativeSlice[C.ArgandTerminalColors](arena, 1)
		if err != nil {
			return C.ArgandGradientFill{}, err
		}
		if terminal[0], err = fill.Terminal.native(arena); err != nil {
			return C.ArgandGradientFill{}, err
		}
		out.terminal = &terminal[0]
	}
	return out, nil
}

// FillGradient colors a rectangle of the surface. What is refused changes nothing.
func (surface Surface) FillGradient(bounds Rect, fill GradientFill) error {
	return surface.withView(func(arena *RawArena, view *C.ArgandSurfaceView) error {
		native, err := fill.native(arena)
		if err != nil {
			return err
		}
		return check(C.argand_surface_fill_gradient(view, bounds.native(), &native))
	})
}

// MountGradientFill mounts a gradient that colors all of its rectangle over what lies beneath. The stops are copied.
func (tree *Tree) MountGradientFill(parent Node, mount MountOptions, fill GradientFill) (Node, error) {
	var arena RawArena
	defer arena.close()
	record, err := fill.native(&arena)
	if err != nil {
		return Node{}, err
	}
	return tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_gradient_fill_mount(native, parent, mount.native(), &record, out)
	})
}

// SetGradientFill replaces a mounted gradient.
func (tree *Tree) SetGradientFill(node Node, fill GradientFill) error {
	var arena RawArena
	defer arena.close()
	record, err := fill.native(&arena)
	if err != nil {
		return err
	}
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_gradient_fill_set(native, id, &record)
	})
}

// GradientText is a label whose letters take a gradient. The Target of Ink is GradientForeground or zero, and its line runs
// over the text as it is laid out. Under is the ground of the whole component, with GradientBackground or GradientCell.
type GradientText struct {
	Label Label
	Ink   GradientFill
	Under *GradientFill
}

func (text GradientText) native(arena *RawArena) (C.ArgandGradientTextOptions, error) {
	out := C.ArgandGradientTextOptions{label: labelOptions("", text.Label.Style)}
	out.label.letters = C.uint32_t(text.Label.Letters)
	var err error
	if out.label.text, err = arenaByteView(arena, text.Label.Text); err != nil {
		return out, err
	}
	if out.label.link, err = arenaByteView(arena, text.Label.Link); err != nil {
		return out, err
	}
	if out.ink, err = text.Ink.native(arena); err != nil || text.Under == nil {
		return out, err
	}
	under, err := nativeSlice[C.ArgandGradientFill](arena, 1)
	if err != nil {
		return out, err
	}
	under[0], err = text.Under.native(arena)
	out.under = &under[0]
	return out, err
}

// MountGradientText mounts a label whose letters take a gradient.
func (tree *Tree) MountGradientText(parent Node, mount MountOptions, text GradientText) (Node, error) {
	var arena RawArena
	defer arena.close()
	record, err := text.native(&arena)
	if err != nil {
		return Node{}, err
	}
	return tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_gradient_text_mount(native, parent, mount.native(), &record, out)
	})
}

// SetGradientText changes all of a mounted gradient text.
func (tree *Tree) SetGradientText(node Node, text GradientText) error {
	var arena RawArena
	defer arena.close()
	record, err := text.native(&arena)
	if err != nil {
		return err
	}
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_gradient_text_set(native, id, &record)
	})
}
