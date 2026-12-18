package argand

/*
#include <argand/color_map.h>
#include <argand/palette.h>
#include <stdlib.h>
*/
import "C"

import (
	"runtime"
	"sync"
	"unsafe"
)

// GlyphStyle is what pictures are drawn with: 3D views, simulations, plots,
// big digits, layers, skies and backgrounds. GlyphsAsDrawn leaves each its own
// sampling; any other takes the place of all of them. A part takes the styles it
// draws: a canvas takes GlyphsCell to GlyphsHybrid, a backdrop's grid GlyphsSamples,
// GlyphsHalfBlock, GlyphsHalfColumns, GlyphsCell and GlyphsDither, and a tree
// GlyphsAsDrawn to GlyphsShapesSextants.
type GlyphStyle uint32

const (
	GlyphsAsDrawn        GlyphStyle = C.ARGAND_GLYPHS_AS_DRAWN
	GlyphsCell           GlyphStyle = C.ARGAND_GLYPHS_CELL
	GlyphsHalfBlock      GlyphStyle = C.ARGAND_GLYPHS_HALF_BLOCK
	GlyphsQuadrant       GlyphStyle = C.ARGAND_GLYPHS_QUADRANT
	GlyphsSextant        GlyphStyle = C.ARGAND_GLYPHS_SEXTANT
	GlyphsOctant         GlyphStyle = C.ARGAND_GLYPHS_OCTANT
	GlyphsWedge          GlyphStyle = C.ARGAND_GLYPHS_WEDGE
	GlyphsBraille        GlyphStyle = C.ARGAND_GLYPHS_BRAILLE
	GlyphsFinest         GlyphStyle = C.ARGAND_GLYPHS_FINEST
	GlyphsShapes         GlyphStyle = C.ARGAND_GLYPHS_SHAPES
	GlyphsGlow           GlyphStyle = C.ARGAND_GLYPHS_GLOW
	GlyphsShades         GlyphStyle = C.ARGAND_GLYPHS_SHADES
	GlyphsShapesSextants GlyphStyle = C.ARGAND_GLYPHS_SHAPES_SEXTANTS
	GlyphsHybrid         GlyphStyle = C.ARGAND_GLYPHS_HYBRID
	GlyphsHalfColumns    GlyphStyle = C.ARGAND_GLYPHS_HALF_COLUMNS
	GlyphsSamples        GlyphStyle = C.ARGAND_GLYPHS_SAMPLES
	GlyphsDither         GlyphStyle = C.ARGAND_GLYPHS_DITHER
)

// SetGlyphStyle draws every picture of the tree in one style. The next
// publish paints every node once.
func (tree *Tree) SetGlyphStyle(style GlyphStyle) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_set_glyph_style(state.native, C.ArgandGlyphStyle(style)))
}

func (tree *Tree) GlyphStyle() (GlyphStyle, error) {
	state, err := tree.acquire()
	if err != nil {
		return GlyphsAsDrawn, err
	}
	defer state.release()
	return GlyphStyle(C.argand_tree_glyph_style(state.native)), nil
}

// PageRole is the part a color plays on a page: grounds from the darkest,
// hairlines, four weights of type, five accents, and good, warn and bad.
type PageRole uint32

const (
	PageInk    PageRole = C.ARGAND_PAGE_INK
	PageDeep   PageRole = C.ARGAND_PAGE_DEEP
	PageRaised PageRole = C.ARGAND_PAGE_RAISED
	PageLine   PageRole = C.ARGAND_PAGE_LINE
	PageFaint  PageRole = C.ARGAND_PAGE_FAINT
	PageDim    PageRole = C.ARGAND_PAGE_DIM
	PageText   PageRole = C.ARGAND_PAGE_TEXT
	PageBright PageRole = C.ARGAND_PAGE_BRIGHT
	PageA      PageRole = C.ARGAND_PAGE_A
	PageB      PageRole = C.ARGAND_PAGE_B
	PageC      PageRole = C.ARGAND_PAGE_C
	PageD      PageRole = C.ARGAND_PAGE_D
	PageE      PageRole = C.ARGAND_PAGE_E
	PageGood   PageRole = C.ARGAND_PAGE_GOOD
	PageWarn   PageRole = C.ARGAND_PAGE_WARN
	PageBad    PageRole = C.ARGAND_PAGE_BAD
	PageRoles           = C.ARGAND_PAGE_ROLES
)

// String is the role's name, "ink" to "bad", and empty for no role.
func (role PageRole) String() string { return C.GoString(C.argand_page_role_name(C.ArgandPageRole(role))) }

// PagePalette is sixteen colors by PageRole. The names are empty for one of
// your own.
type PagePalette struct {
	Name, Title, Subtitle string
	Roles                 [PageRoles]Color
}

func pagePaletteFromNative(page *C.ArgandPagePalette) PagePalette {
	palette := PagePalette{Name: C.GoString(page.name), Title: C.GoString(page.title), Subtitle: C.GoString(page.subtitle)}
	for role, color := range page.roles {
		palette.Roles[role] = colorFromNative(color)
	}
	return palette
}

// native has the roles alone, so it points at nothing.
func (palette *PagePalette) native() C.ArgandPagePalette {
	var page C.ArgandPagePalette
	for role, color := range palette.Roles {
		page.roles[role] = color.native()
	}
	return page
}

// PagePalettes are the SDK's own pages, velvet first.
func PagePalettes() []PagePalette {
	palettes := make([]PagePalette, 0, int(C.argand_page_palette_count()))
	var page C.ArgandPagePalette
	for index := C.size_t(0); C.argand_page_palette_get(index, &page) == C.ARGAND_RESULT_OK; index++ {
		palettes = append(palettes, pagePaletteFromNative(&page))
	}
	return palettes
}

// FindPagePalette returns one of them by name: "tidal".
func FindPagePalette(name string) (PagePalette, error) {
	for _, palette := range PagePalettes() {
		if palette.Name == name {
			return palette, nil
		}
	}
	return PagePalette{}, InvalidArgument
}

// MakePagePalette makes a page of any list of colors. A ground or an ink with
// alpha zero is chosen from the list; with both given the list may be empty.
func MakePagePalette(colors Palette, ground, ink Color) (PagePalette, error) {
	if err := ensureABI(); err != nil {
		return PagePalette{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := colors.native(&arena)
	if err != nil {
		return PagePalette{}, err
	}
	var page C.ArgandPagePalette
	if err := check(C.argand_page_palette_make(native, ground.native(), ink.native(), &page)); err != nil {
		return PagePalette{}, err
	}
	return pagePaletteFromNative(&page), nil
}

// ShippedPalettes are the named palettes that come with the SDK.
// MakePagePalette(p.Colors, p.Background, p.Ink) makes a page of one.
func ShippedPalettes() ([]NamedPalette, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	palettes := make([]NamedPalette, int(C.argand_shipped_palette_count()))
	for index := range palettes {
		palette, err := shippedPalette(C.size_t(index))
		if err != nil {
			return nil, err
		}
		palettes[index] = palette
	}
	return palettes, nil
}

func shippedPalette(index C.size_t) (NamedPalette, error) {
	var entry C.ArgandNamedPalette
	if err := check(C.argand_shipped_palette_get(index, &entry)); err != nil {
		return NamedPalette{}, err
	}
	return namedPaletteFromNative(&entry)
}

// FindShippedPalette returns one of them by its id.
func FindShippedPalette(id string) (NamedPalette, error) {
	if err := ensureABI(); err != nil {
		return NamedPalette{}, err
	}
	var index C.size_t
	status := C.argand_shipped_palette_find(nativeBytes(id), &index)
	runtime.KeepAlive(id)
	if err := check(status); err != nil {
		return NamedPalette{}, err
	}
	return shippedPalette(index)
}

// ColorPair says that one color becomes another.
type ColorPair struct{ From, To Color }

// ColorMap takes colors to colors. A pair's own color goes exactly to its
// partner and every other follows the pairs around it, so gradients and shaded
// pictures keep their shape. It keeps the colors it has worked out: one
// goroutine at a time uses a map and the trees that show through it. Copies
// share one owner.
type ColorMap struct{ state *colorMapState }

type colorMapState struct {
	mu     sync.Mutex
	native *C.ArgandColorMap
	trees  int // That show through it.
}

// NewColorMap makes a map of 1 to 256 pairs.
func NewColorMap(pairs []ColorPair) (*ColorMap, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var arena RawArena
	defer arena.close()
	native, err := nativeSlice[C.ArgandColorPair](&arena, len(pairs))
	if err != nil {
		return nil, err
	}
	for i, pair := range pairs {
		native[i] = C.ArgandColorPair{from: pair.From.native(), to: pair.To.native()}
	}
	state := &colorMapState{}
	if err := check(C.argand_color_map_create(nil, unsafe.SliceData(native), C.size_t(len(native)), &state.native)); err != nil {
		return nil, err
	}
	return &ColorMap{state}, nil
}

// NewColorStory maps every role of one page palette to the same role of
// another.
func NewColorStory(from, to PagePalette) (*ColorMap, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	before, after := from.native(), to.native()
	state := &colorMapState{}
	if err := check(C.argand_color_map_story(nil, &before, &after, &state.native)); err != nil {
		return nil, err
	}
	return &ColorMap{state}, nil
}

func (colors *ColorMap) borrow() (*colorMapState, error) {
	if colors == nil || colors.state == nil {
		return nil, StaleReference
	}
	if !colors.state.mu.TryLock() {
		return nil, WrongPhase
	}
	if colors.state.native == nil {
		colors.state.mu.Unlock()
		return nil, StaleReference
	}
	return colors.state, nil
}

// Apply is the color a color becomes.
func (colors *ColorMap) Apply(color Color) (Color, error) {
	state, err := colors.borrow()
	if err != nil {
		return Color{}, err
	}
	defer state.mu.Unlock()
	return colorFromNative(C.argand_color_map_apply(state.native, color.native())), nil
}

// Close returns WrongPhase while a tree shows through the map.
func (colors *ColorMap) Close() error {
	state, err := colors.borrow()
	if err == StaleReference {
		return nil
	}
	if err != nil {
		return err
	}
	defer state.mu.Unlock()
	if state.trees != 0 {
		return WrongPhase
	}
	C.argand_color_map_destroy(state.native)
	state.native = nil
	return nil
}

// SetColorMap shows the whole tree through a map, or with nil as it is drawn.
// Tree.Frame has the colors the map gives, from the next publish.
func (tree *Tree) SetColorMap(colors *ColorMap) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	if colors == nil {
		status := C.argand_tree_set_color_map(state.native, nil)
		if status == C.ARGAND_RESULT_OK {
			state.showThrough(nil)
		}
		return state.finish(status)
	}
	lent, err := colors.borrow()
	if err != nil {
		return err
	}
	status := C.argand_tree_set_color_map(state.native, lent.native)
	lent.mu.Unlock()
	if status == C.ARGAND_RESULT_OK {
		state.showThrough(lent)
	}
	return state.finish(status)
}

// SetOwnColors has a node keep its colors under a map, with all that is
// mounted in it: a swatch, whose color is what it is there to show.
func (tree *Tree) SetOwnColors(node Node, own bool) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_tree_set_own_colors(native, id, C.bool(own))
	})
}

func (state *treeState) showThrough(colors *colorMapState) {
	if colors != nil {
		colors.mu.Lock()
		colors.trees++
		colors.mu.Unlock()
	}
	if state.colorMap != nil {
		state.colorMap.mu.Lock()
		state.colorMap.trees--
		state.colorMap.mu.Unlock()
	}
	state.colorMap = colors
}
