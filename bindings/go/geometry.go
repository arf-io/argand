package argand

/*
#include <argand/component.h>
*/
import "C"

// Point is a cell coordinate. Size measures terminal columns and rows.
type Point struct{ X, Y int32 }
type Size struct{ Columns, Rows uint32 }

// ContinuousPoint uses fractional coordinates in caller-defined units.
type ContinuousPoint = PlotPoint

type Rect struct {
	Origin Point
	Size   Size
}

// Color holds encoded sRGB channels and straight alpha.
type Color struct{ Red, Green, Blue, Alpha uint8 }
type Style struct{ Foreground, Background Color }

func (point Point) native() C.ArgandCellPoint {
	return C.ArgandCellPoint{x: C.int32_t(point.X), y: C.int32_t(point.Y)}
}

func pointFromNative(point C.ArgandCellPoint) Point {
	return Point{X: int32(point.x), Y: int32(point.y)}
}

func (size Size) native() C.ArgandCellSize {
	return C.ArgandCellSize{columns: C.uint32_t(size.Columns), rows: C.uint32_t(size.Rows)}
}

func sizeFromNative(size C.ArgandCellSize) Size {
	return Size{Columns: uint32(size.columns), Rows: uint32(size.rows)}
}

func (rect Rect) native() C.ArgandCellRect {
	return C.ArgandCellRect{origin: rect.Origin.native(), size: rect.Size.native()}
}

func rectFromNative(rect C.ArgandCellRect) Rect {
	return Rect{Origin: pointFromNative(rect.origin), Size: sizeFromNative(rect.size)}
}

func (color Color) native() C.ArgandRgba {
	return C.ArgandRgba{red: C.uint8_t(color.Red), green: C.uint8_t(color.Green),
		blue: C.uint8_t(color.Blue), alpha: C.uint8_t(color.Alpha)}
}

func colorFromNative(color C.ArgandRgba) Color {
	return Color{Red: uint8(color.red), Green: uint8(color.green), Blue: uint8(color.blue), Alpha: uint8(color.alpha)}
}

func (style Style) native() C.ArgandCellStyle {
	return C.ArgandCellStyle{foreground: style.Foreground.native(), background: style.Background.native()}
}

func styleFromNative(style C.ArgandCellStyle) Style {
	return Style{Foreground: colorFromNative(style.foreground), Background: colorFromNative(style.background)}
}
