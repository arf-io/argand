package argand

/*
#include <argand/cell_blend.h>
#include <argand/glass.h>

static ArgandResult go_glass_panel_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               ArgandGlassPanelOptions panel, ArgandNodeId *out)
{
    return argand_glass_panel_mount(tree, parent, mount, &panel, out);
}

static ArgandResult go_glass_panel_set(ArgandTree *tree, ArgandNodeId node, ArgandGlassPanelOptions panel)
{
    return argand_glass_panel_set(tree, node, &panel);
}
*/
import "C"

import (
	"runtime"
	"unsafe"
)

// GlassFrostMax is the most frost that a Glass takes.
const GlassFrostMax = C.ARGAND_GLASS_FROST_MAX

// Glass is a pane over what is on the screen. Tint is its color, with the alpha it has. Frost blurs what is beneath, in
// columns; letters in it are no longer to be read. Refraction moves it by columns and rows, in parts of a cell too. A nil
// Composite mixes the tint inside the cells (CompositeSubcell), in OKLab, and brings colors into the gamut by their
// chroma; CompositeChannels keeps each character as it is.
type Glass struct {
	Tint       Color
	Frost      float64
	Refraction ContinuousPoint
	Composite  *CompositeOptions
}

func (glass Glass) native() C.ArgandGlass {
	out := C.ArgandGlass{tint: glass.Tint.native(), frost: C.double(glass.Frost),
		refraction: C.ArgandPoint{x: C.double(glass.Refraction.X), y: C.double(glass.Refraction.Y)}}
	if glass.Composite != nil {
		out.composite = glass.Composite.record()
		out.as_given = true
	}
	return out
}

// Glass lays a pane of glass over a rectangle of the surface. With the owner zero each cell keeps the one it has. What is
// refused changes nothing.
func (surface Surface) Glass(bounds Rect, glass Glass, owner uint64) error {
	return surface.withView(func(_ *RawArena, view *C.ArgandSurfaceView) error {
		native := glass.native()
		return check(C.argand_surface_glass(view, bounds.native(), &native, C.ArgandOwnerToken(owner)))
	})
}

// BlendFill lays one color over a rectangle as the options say; nil is normal, in linear light. CompositeSubcell keeps
// the shape of what is drawn in the cells.
func (surface Surface) BlendFill(bounds Rect, color Color, options *CompositeOptions, owner uint64) error {
	return surface.withView(func(_ *RawArena, view *C.ArgandSurfaceView) error {
		return check(C.argand_surface_blend_fill(view, bounds.native(), color.native(), options.native(), C.ArgandOwnerToken(owner)))
	})
}

// BlendCells lays cells, row by row, over a rectangle. The cell after a wide character gives only its background.
func (surface Surface) BlendCells(bounds Rect, cells []ShadeCell, options *CompositeOptions, owner uint64) error {
	if uint64(len(cells)) != uint64(bounds.Size.Columns)*uint64(bounds.Size.Rows) {
		return InvalidArgument
	}
	return surface.withView(func(arena *RawArena, view *C.ArgandSurfaceView) error {
		native, err := nativeSlice[C.ArgandShadeCell](arena, len(cells))
		if err != nil {
			return err
		}
		for index, cell := range cells {
			glyph, err := arenaByteView(arena, cell.Glyph)
			if err != nil {
				return err
			}
			native[index] = C.ArgandShadeCell{glyph: glyph, columns: C.uint8_t(cell.Columns), style: cell.Style.native()}
		}
		return check(C.argand_surface_blend_cells(view, bounds.native(), unsafe.SliceData(native), options.native(), C.ArgandOwnerToken(owner)))
	})
}

// MountGlassPanel mounts a panel of glass. A Fill of the panel lies on the glass. It has at most one direct child.
func (tree *Tree) MountGlassPanel(parent Node, options MountOptions, panel PanelOptions, glass Glass) (Node, error) {
	return tree.mountLeased(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := panel.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.go_glass_panel_mount(native, parent, options.native(), C.ArgandGlassPanelOptions{panel: record, glass: glass.native()}, out)
		runtime.KeepAlive(panel)
		return result
	})
}

// SetGlassPanel changes all of a mounted glass panel, the panel and its glass.
func (tree *Tree) SetGlassPanel(node Node, panel PanelOptions, glass Glass) error {
	return tree.setLeased(node, func(native *C.ArgandTree, id C.ArgandNodeId, held *lease) C.ArgandResult {
		record, err := panel.native(tree.state, held)
		if err != nil {
			return nativeStatus(err)
		}
		result := C.go_glass_panel_set(native, id, C.ArgandGlassPanelOptions{panel: record, glass: glass.native()})
		runtime.KeepAlive(panel)
		return result
	})
}
