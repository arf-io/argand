package argand

/*
#include <argand/color_picker.h>
*/
import "C"

import (
	"runtime"
	"unsafe"
)

// String is the space's name as scene documents have it, "oklch", and empty
// for no space.
func (space ColorSpace) String() string {
	return C.GoString(C.argand_color_space_name(C.ArgandColorSpace(space)))
}

// ParseColorSpace reads such a name.
func ParseColorSpace(name string) (ColorSpace, error) {
	for space := ColorSRGB; space <= ColorCMYK; space++ {
		if space.String() == name {
			return space, nil
		}
	}
	return 0, InvalidArgument
}

// ColorChannel is a channel as a person sets it: what may be typed, what a
// control slides over, and whether it goes round.
type ColorChannel struct {
	Name             string
	Minimum, Maximum float64
	Low, High        float64
	Turns            bool
}

// Channels are the space's channels in their order.
func (space ColorSpace) Channels() []ColorChannel {
	channels := make([]ColorChannel, 0, 4)
	var out C.ArgandColorChannel
	for index := C.uint32_t(0); index < C.argand_color_channel_count(C.ArgandColorSpace(space)); index++ {
		if C.argand_color_channel(C.ArgandColorSpace(space), index, &out) == C.ARGAND_RESULT_OK {
			channels = append(channels, ColorChannel{Name: C.GoString(out.name), Minimum: float64(out.minimum),
				Maximum: float64(out.maximum), Low: float64(out.low), High: float64(out.high), Turns: bool(out.turns)})
		}
	}
	return channels
}

// Text writes "oklch 0.72 0.11 250", with the alpha last when it is not 1.
func (color PaintColor) Text() (string, error) {
	if err := ensureABI(); err != nil {
		return "", err
	}
	var out [C.ARGAND_COLOR_TEXT_BYTES]C.char
	if err := check(C.argand_color_format(color.native(), &out[0], C.ARGAND_COLOR_TEXT_BYTES, nil)); err != nil {
		return "", err
	}
	return C.GoString(&out[0]), nil
}

// ParseColor reads what a person types: "#rrggbb", "#rrggbbaa", "#rgb", or a
// space and its channels, "oklch 0.72 0.11 250" or "hsl(200, 0.5, 0.6 / 0.8)".
func ParseColor(text string) (PaintColor, error) {
	if err := ensureABI(); err != nil {
		return PaintColor{}, err
	}
	var out C.ArgandColor
	status := C.argand_color_parse(nativeBytes(text), &out)
	runtime.KeepAlive(text)
	return paintColorFromNative(out, status)
}

// ColorPickerForm is all of the picker in two columns, the same with a hue
// wheel, one column, a row for each channel, or one piece alone.
type ColorPickerForm uint32

const (
	ColorPickerSheet        ColorPickerForm = C.ARGAND_COLOR_PICKER_SHEET
	ColorPickerWheel        ColorPickerForm = C.ARGAND_COLOR_PICKER_WHEEL
	ColorPickerColumn       ColorPickerForm = C.ARGAND_COLOR_PICKER_COLUMN
	ColorPickerStrip        ColorPickerForm = C.ARGAND_COLOR_PICKER_STRIP
	ColorPickerFieldOnly    ColorPickerForm = C.ARGAND_COLOR_PICKER_FIELD_ONLY
	ColorPickerWheelOnly    ColorPickerForm = C.ARGAND_COLOR_PICKER_WHEEL_ONLY
	ColorPickerTrackOnly    ColorPickerForm = C.ARGAND_COLOR_PICKER_TRACK_ONLY
	ColorPickerSwatchesOnly ColorPickerForm = C.ARGAND_COLOR_PICKER_SWATCHES_ONLY
)

// ColorPickerPart is what a sheet, wheel or column has, combined with |.
type ColorPickerPart uint32

const (
	ColorPickerSpaces   ColorPickerPart = C.ARGAND_COLOR_PICKER_SPACES
	ColorPickerCompare  ColorPickerPart = C.ARGAND_COLOR_PICKER_COMPARE
	ColorPickerField    ColorPickerPart = C.ARGAND_COLOR_PICKER_FIELD
	ColorPickerTracks   ColorPickerPart = C.ARGAND_COLOR_PICKER_TRACKS
	ColorPickerAlpha    ColorPickerPart = C.ARGAND_COLOR_PICKER_ALPHA
	ColorPickerEntry    ColorPickerPart = C.ARGAND_COLOR_PICKER_ENTRY
	ColorPickerMatches  ColorPickerPart = C.ARGAND_COLOR_PICKER_MATCHES
	ColorPickerPalettes ColorPickerPart = C.ARGAND_COLOR_PICKER_PALETTES
	ColorPickerHints    ColorPickerPart = C.ARGAND_COLOR_PICKER_HINTS
)

// PaletteSets is which palettes are offered, combined with |, in this order.
type PaletteSets uint32

const (
	OwnPalettes        PaletteSets = C.ARGAND_COLOR_PICKER_OWN
	PagePaletteSet     PaletteSets = C.ARGAND_COLOR_PICKER_PAGES
	ShippedPaletteSet  PaletteSets = C.ARGAND_COLOR_PICKER_SHIPPED
	ColorPickerAlphaOf uint32      = C.ARGAND_COLOR_PICKER_ALPHA_CHANNEL // The alpha as ColorPickerOptions.Channel.
)

// ColorPickerWord is a word the picker writes: any but the names of the
// spaces and their channels.
type ColorPickerWord uint32

const (
	ColorWordTitle          ColorPickerWord = C.ARGAND_COLOR_WORD_TITLE
	ColorWordKeep           ColorPickerWord = C.ARGAND_COLOR_WORD_KEEP
	ColorWordBack           ColorPickerWord = C.ARGAND_COLOR_WORD_BACK
	ColorWordNow            ColorPickerWord = C.ARGAND_COLOR_WORD_NOW
	ColorWordWas            ColorPickerWord = C.ARGAND_COLOR_WORD_WAS
	ColorWordNotSet         ColorPickerWord = C.ARGAND_COLOR_WORD_NOT_SET
	ColorWordHex            ColorPickerWord = C.ARGAND_COLOR_WORD_HEX
	ColorWordAlpha          ColorPickerWord = C.ARGAND_COLOR_WORD_ALPHA
	ColorWordSolid          ColorPickerWord = C.ARGAND_COLOR_WORD_SOLID
	ColorWordOutside        ColorPickerWord = C.ARGAND_COLOR_WORD_OUTSIDE
	ColorWordNearest        ColorPickerWord = C.ARGAND_COLOR_WORD_NEAREST
	ColorWordOutsideNearest ColorPickerWord = C.ARGAND_COLOR_WORD_OUTSIDE_NEAREST
	ColorWordFewer          ColorPickerWord = C.ARGAND_COLOR_WORD_FEWER
	ColorWordPalettes       ColorPickerWord = C.ARGAND_COLOR_WORD_PALETTES
	ColorWordColorsOf       ColorPickerWord = C.ARGAND_COLOR_WORD_COLORS_OF
	ColorWordTake           ColorPickerWord = C.ARGAND_COLOR_WORD_TAKE
	ColorWordGive           ColorPickerWord = C.ARGAND_COLOR_WORD_GIVE
	ColorWordGiven          ColorPickerWord = C.ARGAND_COLOR_WORD_GIVEN
	ColorWordCannotGive     ColorPickerWord = C.ARGAND_COLOR_WORD_CANNOT_GIVE
	ColorWordComplement     ColorPickerWord = C.ARGAND_COLOR_WORD_COMPLEMENT
	ColorWordSplit          ColorPickerWord = C.ARGAND_COLOR_WORD_SPLIT
	ColorWordTriad          ColorPickerWord = C.ARGAND_COLOR_WORD_TRIAD
	ColorWordNeighbors      ColorPickerWord = C.ARGAND_COLOR_WORD_NEIGHBORS
	ColorWordLighter        ColorPickerWord = C.ARGAND_COLOR_WORD_LIGHTER
	ColorWordDarker         ColorPickerWord = C.ARGAND_COLOR_WORD_DARKER
	ColorWordText           ColorPickerWord = C.ARGAND_COLOR_WORD_TEXT
	ColorWordMatches        ColorPickerWord = C.ARGAND_COLOR_WORD_MATCHES
	ColorWordGrey           ColorPickerWord = C.ARGAND_COLOR_WORD_GREY
	ColorWordAcross         ColorPickerWord = C.ARGAND_COLOR_WORD_ACROSS
	ColorWordUp             ColorPickerWord = C.ARGAND_COLOR_WORD_UP
	ColorWordRound          ColorPickerWord = C.ARGAND_COLOR_WORD_ROUND
	ColorWordOutward        ColorPickerWord = C.ARGAND_COLOR_WORD_OUTWARD
	ColorWordBadColor       ColorPickerWord = C.ARGAND_COLOR_WORD_BAD_COLOR
	ColorWordBadNumber      ColorPickerWord = C.ARGAND_COLOR_WORD_BAD_NUMBER
	ColorWordCopied         ColorPickerWord = C.ARGAND_COLOR_WORD_COPIED
	ColorWordHint           ColorPickerWord = C.ARGAND_COLOR_WORD_HINT
	ColorWordHintMatches    ColorPickerWord = C.ARGAND_COLOR_WORD_HINT_MATCHES
	ColorWordHintPalettes   ColorPickerWord = C.ARGAND_COLOR_WORD_HINT_PALETTES
	ColorWordHintSwatches   ColorPickerWord = C.ARGAND_COLOR_WORD_HINT_SWATCHES
)

// String is the stock word, with its shorter forms after line breaks, and
// empty for no word.
func (word ColorPickerWord) String() string {
	return C.GoString(C.argand_color_picker_word(C.ArgandColorPickerWord(word)))
}

// ColorPickerOptions are the whole picker in velvet when zero. Page colors
// the picker itself. Palettes are your own; with Give a palette shown can be
// given to the program, and Given is one more than the index of the palette
// in use. Words puts your own in place of the stock words; those not in it
// stay. Gamut is GamutClip or GamutReduceChroma.
type ColorPickerOptions struct {
	Form                      ColorPickerForm
	Parts                     ColorPickerPart // Zero is everything.
	Spaces                    []ColorSpace    // None is all seven.
	Channel                   uint32          // ColorPickerTrackOnly
	Glyphs                    GlyphStyle      // Zero is the finest.
	Page                      *PagePalette
	PaletteSets               PaletteSets // Zero is all of them.
	Palettes                  []NamedPalette
	Palette                   uint // ColorPickerSwatchesOnly: which of those offered.
	Give                      bool
	Given                     uint
	GiveSets                  PaletteSets // Zero is all of them.
	Gamut                     GamutPolicy
	Dialog, Opaque, FewColors bool
	Title                     string
	Words                     map[ColorPickerWord]string
}

func arenaText(arena *RawArena, text string) (*C.char, error) {
	bytes, err := nativeSlice[byte](arena, len(text)+1)
	if err != nil {
		return nil, err
	}
	for i := 0; i < len(text); i++ {
		if text[i] == 0 {
			return nil, InvalidArgument
		}
	}
	copy(bytes, text)
	return (*C.char)(unsafe.Pointer(unsafe.SliceData(bytes))), nil
}

func (picker *ColorPickerOptions) native(arena *RawArena) (C.ArgandColorPickerOptions, error) {
	none := C.ArgandColorPickerOptions{}
	options := C.ArgandColorPickerOptions{form: C.ArgandColorPickerForm(picker.Form), parts: C.uint32_t(picker.Parts),
		channel: C.uint32_t(picker.Channel), glyphs: C.ArgandGlyphStyle(picker.Glyphs),
		palette_sets: C.uint32_t(picker.PaletteSets), palette_count: C.size_t(len(picker.Palettes)),
		palette: C.size_t(picker.Palette), give: C.bool(picker.Give), given: C.size_t(picker.Given),
		give_sets: C.uint32_t(picker.GiveSets), gamut: C.ArgandGamutPolicy(picker.Gamut), dialog: C.bool(picker.Dialog),
		opaque: C.bool(picker.Opaque), few_colors: C.bool(picker.FewColors)}
	for _, space := range picker.Spaces {
		if space > ColorCMYK {
			return none, InvalidArgument
		}
		options.spaces |= 1 << space
	}
	if picker.Page != nil {
		page, err := nativeSlice[C.ArgandPagePalette](arena, 1)
		if err != nil {
			return none, err
		}
		page[0] = picker.Page.native()
		options.page = &page[0]
	}
	palettes, err := nativeSlice[C.ArgandNamedPalette](arena, len(picker.Palettes))
	if err != nil {
		return none, err
	}
	for i, palette := range picker.Palettes {
		entry := &palettes[i]
		entry.background, entry.ink = palette.Background.native(), palette.Ink.native()
		if entry.id, err = arenaByteView(arena, palette.ID); err != nil {
			return none, err
		}
		if entry.name, err = arenaByteView(arena, palette.Name); err != nil {
			return none, err
		}
		if entry.colors, err = palette.Colors.native(arena); err != nil {
			return none, err
		}
	}
	options.palettes = unsafe.SliceData(palettes)
	if picker.Title != "" {
		if options.title, err = arenaText(arena, picker.Title); err != nil {
			return none, err
		}
	}
	if len(picker.Words) != 0 {
		words, err := nativeSlice[*C.char](arena, C.ARGAND_COLOR_WORDS)
		if err != nil {
			return none, err
		}
		for word, text := range picker.Words {
			if word >= C.ARGAND_COLOR_WORDS {
				return none, InvalidArgument
			}
			if words[word], err = arenaText(arena, text); err != nil {
				return none, err
			}
		}
		options.words = unsafe.SliceData(words)
	}
	return options, nil
}

// MountColorPicker mounts a color picker. A person's change is an intent of
// the kind ColorPickerIntentKind.
func (tree *Tree) MountColorPicker(parent Node, options MountOptions, picker ColorPickerOptions, color PaintColor) (Node, error) {
	var arena RawArena
	defer arena.close()
	record, err := picker.native(&arena)
	if err != nil {
		return Node{}, err
	}
	return tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return C.argand_color_picker_view_mount(native, parent, options.native(), &record, color.native(), out)
	})
}

// ConfigureColorPicker sets other options and keeps the color and what the
// person is doing.
func (tree *Tree) ConfigureColorPicker(node Node, picker ColorPickerOptions) error {
	var arena RawArena
	defer arena.close()
	record, err := picker.native(&arena)
	if err != nil {
		return err
	}
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_color_picker_view_configure(native, id, &record)
	})
}

// PickedColor is the picker's color in the space it is chosen in.
func (tree *Tree) PickedColor(node Node) (PaintColor, error) {
	var out C.ArgandColor
	err := tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_color_picker_view_get(native, id, &out)
	})
	if err != nil {
		return PaintColor{}, err
	}
	return paintColorFromNative(out, C.ARGAND_RESULT_OK)
}

// SetPickedColor sets another color. No intent follows.
func (tree *Tree) SetPickedColor(node Node, color PaintColor) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return C.argand_color_picker_view_set(native, id, color.native())
	})
}

const ColorPickerIntentKind uint32 = C.ARGAND_INTENT_COLOR

// ColorPickerChange is what an event came to, combined with |.
type ColorPickerChange uint32

const (
	ColorPickerChanged ColorPickerChange = C.ARGAND_COLOR_PICKER_CHANGED
	ColorPickerKept    ColorPickerChange = C.ARGAND_COLOR_PICKER_KEPT
	ColorPickerLeft    ColorPickerChange = C.ARGAND_COLOR_PICKER_LEFT
	ColorPickerCopied  ColorPickerChange = C.ARGAND_COLOR_PICKER_COPIED // Text is for the host's clipboard.
	ColorPickerGiven   ColorPickerChange = C.ARGAND_COLOR_PICKER_GIVEN  // Palette is for the program.
)

type ColorPickerEvent struct {
	Changes ColorPickerChange
	Color   PaintColor
	Palette uint32
	Text    string
}

// DecodeColorPickerIntent checks the kind and payload of a queued picker
// intent.
func DecodeColorPickerIntent(intent Intent) (ColorPickerEvent, error) {
	if err := ensureABI(); err != nil {
		return ColorPickerEvent{}, err
	}
	native := C.ArgandIntentView{kind: C.uint32_t(intent.Kind), payload: nativeBytes(intent.Payload)}
	var out C.ArgandColorPickerEvent
	status := C.argand_color_picker_event_decode(native, &out)
	runtime.KeepAlive(intent.Payload)
	color, err := paintColorFromNative(out.color, status)
	if err != nil {
		return ColorPickerEvent{}, err
	}
	return ColorPickerEvent{Changes: ColorPickerChange(out.changes), Color: color, Palette: uint32(out.palette),
		Text: C.GoString(&out.text[0])}, nil
}
