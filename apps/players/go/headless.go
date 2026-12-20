package main

import (
	"bufio"
	"fmt"
	"io"
	"os"
	"unicode/utf8"

	argand "github.com/arf-io/argand/bindings/go"
)

// runHeadless plays the exhibit on an exact clock with no terminal. Frame k
// (k = 0, 1, ...) is fed, advanced and rendered at k * 1000000 / fps
// microseconds, rounded, while that time is within seconds; the last frame is
// written to dump when dump is not empty.
func runHeadless(e *exhibit, size argand.Size, fps, seconds float64, dump string) error {
	end := uint64(seconds*1e6 + 0.5)
	for k := 0; ; k++ {
		now := uint64(float64(k)*1e6/fps + 0.5)
		if now > end {
			break
		}
		if err := e.advance(now, size); err != nil {
			return err
		}
	}
	if dump == "" {
		return nil
	}
	return dumpFrame(e.frame, argand.Color{Alpha: 255}, dump)
}

// overChecked composites above onto below in linear light, as argand_rgba_composite and the terminal presenter do.
func overChecked(below, above argand.Color) (argand.Color, error) {
	// Linear-light source-over, as the terminal presenter flattens a cell.
	return argand.CompositeRGBA(below, above, nil)
}

// over is overChecked for painting, where a cell has nowhere to report an error:
// it keeps below, and with ARGAND_APP_CHECK set (the debug switch) it panics.
func over(below, above argand.Color) argand.Color {
	color, err := overChecked(below, above)
	if err != nil {
		if os.Getenv("ARGAND_APP_CHECK") != "" {
			panic("compositing a cell failed: " + err.Error())
		}
		return below
	}
	return color
}

func packRGB(c argand.Color) uint32 {
	return uint32(c.Red)<<16 | uint32(c.Green)<<8 | uint32(c.Blue)
}

// writeAtomically has write fill PATH.tmp and renames it over path when that
// succeeded, so a failure leaves no partial file and keeps the file that was there.
func writeAtomically(path string, write func(io.Writer) error) error {
	temporary := path + ".tmp"
	file, err := os.OpenFile(temporary, os.O_WRONLY|os.O_CREATE|os.O_TRUNC, 0o666)
	if err != nil {
		return err
	}
	out := bufio.NewWriter(file)
	err = write(out)
	if err == nil {
		err = out.Flush()
	}
	if err == nil {
		// The data reaches the disk before the name does.
		err = file.Sync()
	}
	if closed := file.Close(); err == nil {
		err = closed
	}
	if err == nil {
		err = os.Rename(temporary, path)
	}
	if err != nil {
		os.Remove(temporary)
	}
	return err
}

// dumpFrame writes one line per cell, "x y scalar fg bg lead", in decimal,
// the format of argand_kit_dump_frame: colours flattened over an opaque matte, a cell
// with no visible glyph is scalar 32, a continuation cell has lead 0.
func dumpFrame(frame argand.SceneFrame, matte argand.Color, path string) error {
	size, err := frame.Size()
	if err != nil {
		return err
	}
	matte.Alpha = 255
	return writeAtomically(path, func(out io.Writer) error {
		return writeCells(out, frame, size, matte)
	})
}

func writeCells(out io.Writer, frame argand.SceneFrame, size argand.Size, matte argand.Color) error {
	for y := uint32(0); y < size.Rows; y++ {
		for x := uint32(0); x < size.Columns; x++ {
			at := argand.Point{X: int32(x), Y: int32(y)}
			cell, err := frame.Cell(at)
			if err != nil {
				continue
			}
			bg, err := overChecked(matte, cell.Style.Background)
			if err != nil {
				return err
			}
			fg, err := overChecked(bg, cell.Style.Foreground)
			if err != nil {
				return err
			}
			scalar := rune(0x20)
			lead := cell.Lead == at
			if cell.Glyph != "" && cell.Style.Foreground.Alpha != 0 && lead {
				scalar, _ = utf8.DecodeRuneInString(cell.Glyph)
			}
			leadFlag := 0
			if lead {
				leadFlag = 1
			}
			fmt.Fprintf(out, "%d %d %d %d %d %d\n", x, y, scalar, packRGB(fg), packRGB(bg), leadFlag)
		}
	}
	return nil
}
