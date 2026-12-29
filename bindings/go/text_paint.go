package argand

/*
#include <argand/style.h>
*/
import "C"

import "unsafe"

// TextPaintStyle supplies cell colors and optional text-local paint overrides.
type TextPaintStyle struct {
	Color                  Style
	Owner                  uint64
	Foreground, Background *PaintSource
	Link                   string  // Where the text leads; "" leads where the view's writing does.
	Letters                Letters // Beside those of the view's writing.
}

func (style TextPaintStyle) native(arena *RawArena) (C.ArgandTextPaintStyle, error) {
	foreground, err := style.Foreground.native(arena)
	if err != nil {
		return C.ArgandTextPaintStyle{}, err
	}
	background, err := style.Background.native(arena)
	if err != nil {
		return C.ArgandTextPaintStyle{}, err
	}
	link, err := arenaByteView(arena, style.Link)
	if err != nil {
		return C.ArgandTextPaintStyle{}, err
	}
	return C.ArgandTextPaintStyle{color: style.Color.native(), owner: C.ArgandOwnerToken(style.Owner),
		foreground: foreground, background: background, link: link, letters: C.uint32_t(style.Letters)}, nil
}

// TextPaintSpan matches the first source byte of a cluster.
type TextPaintSpan struct {
	Begin, End uint
	Style      TextPaintStyle
}

type TextPaintOptions struct {
	Base      TextPaintStyle
	Spans     []TextPaintSpan
	ElapsedUs uint64
	Motion    Motion
	Gamut     GamutPolicy
}

func (options TextPaintOptions) native(arena *RawArena) (C.ArgandTextPaintOptions, error) {
	base, err := options.Base.native(arena)
	if err != nil {
		return C.ArgandTextPaintOptions{}, err
	}
	spans, err := nativeSlice[C.ArgandTextPaintSpan](arena, len(options.Spans))
	if err != nil {
		return C.ArgandTextPaintOptions{}, err
	}
	for i, span := range options.Spans {
		style, err := span.Style.native(arena)
		if err != nil {
			return C.ArgandTextPaintOptions{}, err
		}
		spans[i] = C.ArgandTextPaintSpan{source: C.ArgandByteSpan{begin: C.size_t(span.Begin), end: C.size_t(span.End)},
			style: style}
	}
	return C.ArgandTextPaintOptions{base: base, spans: unsafe.SliceData(spans), count: C.size_t(len(spans)),
		elapsed_us: C.ArgandTimeUs(options.ElapsedUs), motion: C.ArgandMotionPolicy(options.Motion),
		gamut: C.ArgandGamutPolicy(options.Gamut)}, nil
}

// PaintText draws a layout at a surface-local position. The last matching
// span wins. A failed sample or range validation preserves the frame.
func (surface Surface) PaintText(at Point, layout *TextLayout, options TextPaintOptions) error {
	return surface.withView(func(arena *RawArena, view *C.ArgandSurfaceView) error {
		text, release, err := layout.borrow()
		if err != nil {
			return err
		}
		defer release()
		native, err := options.native(arena)
		if err != nil {
			return err
		}
		return check(C.argand_text_paint(view, at.native(), text, &native))
	})
}

// PaintText draws a layout in the active paint clip. The mounted component
// owns the contributions. A failed draw preserves the paint candidate.
func (context *Paint) PaintText(at Point, layout *TextLayout, options TextPaintOptions) error {
	if err := context.check(); err != nil {
		return err
	}
	text, release, err := layout.borrow()
	if err != nil {
		return err
	}
	defer release()
	var arena RawArena
	defer arena.close()
	native, err := options.native(&arena)
	if err != nil {
		return err
	}
	styles := C.ArgandTextStyles{}
	return check(C.argand_paint_styled_text(context.native, at.native(), text, &native, &styles))
}
