// The standalone Go program uses the published v2 binding and the stock scene.
export function generateGo({name}) {
    const main = String.raw`package main

${''}import (
	"bufio"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"math"
	"os"
	"strconv"
	"unicode/utf8"

	argand "github.com/arf-io/argand/bindings/go"
)

type document struct {
	Size   []int32
	TimeUs *uint64
	Steps  []json.RawMessage
}

func readDocument(path string) (document, error) {
	var doc document
	data, err := os.ReadFile(path)
	if err != nil {
		return doc, err
	}
	if !utf8.Valid(data) {
		return doc, fmt.Errorf("%s contains invalid UTF-8", path)
	}
	if err := json.Unmarshal(data, &doc); err != nil {
		return doc, fmt.Errorf("%s: %w", path, err)
	}
	if len(doc.Size) != 2 || doc.Size[0] <= 0 || doc.Size[1] <= 0 {
		return doc, errors.New("scene size must contain positive columns and rows")
	}
	if doc.TimeUs == nil || doc.Steps == nil {
		return doc, errors.New("scene requires integer timeUs and a steps array")
	}
	return doc, nil
}

func play(scene *argand.Scene, steps []json.RawMessage, target uint64) error {
	for i, step := range steps {
		if len(step) > 0 && step[0] == '{' {
			var fields map[string]json.RawMessage
			if err := json.Unmarshal(step, &fields); err != nil {
				return fmt.Errorf("step %d: %w", i, err)
			}
			if clock, ok := fields["advance"]; ok && fields["op"] == nil {
				var at *uint64
				if err := json.Unmarshal(clock, &at); err != nil || at == nil {
					return fmt.Errorf("step %d: advance must be an unsigned integer", i)
				}
				if *at > target {
					break
				}
				if err := scene.Advance(*at, argand.MotionFull); err != nil {
					return fmt.Errorf("step %d advance: %w", i, err)
				}
				continue
			}
		}
		if err := scene.Command(string(step)); err != nil {
			return fmt.Errorf("step %d: %w", i, err)
		}
	}
	if err := scene.Advance(target, argand.MotionFull); err != nil {
		return fmt.Errorf("final advance: %w", err)
	}
	return nil
}

func packed(color argand.Color) uint32 {
	return uint32(color.Red)<<16 | uint32(color.Green)<<8 | uint32(color.Blue)
}

func scalar(glyph string) rune {
	if glyph == "" {
		return ' '
	}
	first, size := utf8.DecodeRuneInString(glyph)
	if size != len(glyph) {
		return utf8.RuneError
	}
	return first
}

func writeFrame(dst io.Writer, frame argand.SceneFrame, dump bool) error {
	out := bufio.NewWriter(dst)
	size, err := frame.Size()
	if err != nil {
		return err
	}
	for y := int32(0); y < int32(size.Rows); y++ {
		for x := int32(0); x < int32(size.Columns); x++ {
			at := argand.Point{X: x, Y: y}
			cell, err := frame.Cell(at)
			if err != nil {
				return err
			}
			fg, bg := cell.Style.Foreground, cell.Style.Background
			if dump {
				letters := ""
				if cell.Letters != 0 {
					lead := 0
					if cell.Lead == at {
						lead = 1
					}
					letters = fmt.Sprintf("\t%d\t%d", lead, uint32(cell.Letters))
				}
				_, err = fmt.Fprintf(out, "%d\t%d\t%d\t%d\t%d%s\n", x, y, scalar(cell.Glyph), packed(fg), packed(bg), letters)
			} else if cell.Glyph == "" || cell.Lead == at {
				glyph := cell.Glyph
				if glyph == "" {
					glyph = " "
				}
				_, err = fmt.Fprintf(out, "\x1b[38;2;%d;%d;%d;48;2;%d;%d;%dm%s",
					fg.Red, fg.Green, fg.Blue, bg.Red, bg.Green, bg.Blue, glyph)
			}
			if err != nil {
				return err
			}
		}
		if !dump {
			if _, err := out.WriteString("\x1b[0m\n"); err != nil {
				return err
			}
		}
	}
	return out.Flush()
}

func run(args []string) error {
	flags := flag.NewFlagSet("scene", flag.ContinueOnError)
	scenePath := flags.String("scene", "scene.json", "scene document")
	dumpPath := flags.String("dump", "", "write a TSV frame to this path")
	var timeOverride *uint64
	flags.Func("time", "render time in whole milliseconds", func(value string) error {
		ms, err := strconv.ParseUint(value, 10, 64)
		if err != nil || ms > math.MaxUint64/1000 {
			return errors.New("time must be a nonnegative integer in milliseconds")
		}
		us := ms * 1000
		timeOverride = &us
		return nil
	})
	if err := flags.Parse(args); err != nil {
		return err
	}
	if flags.NArg() != 0 {
		return fmt.Errorf("unexpected argument %q", flags.Arg(0))
	}
	doc, err := readDocument(*scenePath)
	if err != nil {
		return err
	}
	target := *doc.TimeUs
	if timeOverride != nil {
		target = *timeOverride
	}
	scene, err := argand.NewScene(nil)
	if err != nil {
		return fmt.Errorf("create scene: %w", err)
	}
	defer scene.Close()
	if err := play(scene, doc.Steps, target); err != nil {
		return err
	}
	frame, err := scene.Render(argand.Size{Columns: uint32(doc.Size[0]), Rows: uint32(doc.Size[1])})
	if err != nil {
		return fmt.Errorf("render: %w", err)
	}
	if *dumpPath == "" {
		return writeFrame(os.Stdout, frame, false)
	}
	file, err := os.Create(*dumpPath)
	if err != nil {
		return err
	}
	return errors.Join(writeFrame(file, frame, true), file.Close())
}

func main() {
	if err := run(os.Args[1:]); err != nil && !errors.Is(err, flag.ErrHelp) {
		fmt.Fprintln(os.Stderr, "scene:", err)
		os.Exit(1)
	}
}
`;
    const module = `module example.org/argand-workshop/${name}

go 1.23

require github.com/arf-io/argand/bindings/go v0.5.1
`;
    const readme = `# Argand Workshop scene for Go

Use Go 1.23 or newer, cgo and an installed complete Argand 3 SDK. Run from
this directory in a POSIX shell. For a local release, point GOPROXY at the
verified offline proxy and set GOSUMDB=off to use that proxy without a
network checksum lookup.

    go mod download github.com/arf-io/argand/bindings/go
    go run github.com/arf-io/argand/bindings/go/cmd/argand-config@v0.5.1 \\
      -prefix /path/to/argand -components graph,spatial,simulation > cgo.env
    . ./cgo.env
    go run -tags "$ARGAND_GO_TAGS" .
    go run -tags "$ARGAND_GO_TAGS" . --time 500 --dump cells.tsv

The program opens scene.json from the current directory by default. Use
--scene PATH to point it at another compiled scene. It writes an ANSI frame
to stdout or a TSV frame with physical x, y, glyph scalar, foreground RGB,
and background RGB columns. Time is in milliseconds. Import project.json
in the Workshop to edit and re-export the project.
`;
    return {'main.go': main, 'go.mod': module, 'README.md': readme};
}
