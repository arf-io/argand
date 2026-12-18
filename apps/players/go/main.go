// argand-play-go: one exhibit, the whole window, in Go.
//
// This is the Go player. It loads the same documents as the reference player
// (apps/players/c), runs the exhibit's Go feed and must produce the same
// cells: --dump writes a frame to compare.
//
//	argand-play-go ID                         in a terminal
//	argand-play-go ID --size 120x36 --fps 60 --seconds 2 --dump out.cells
//	argand-play-go --list
//
// Headless time is exact: frame k is fed, advanced and rendered at
// k * 1000000 / fps microseconds, k = 0, 1, ... and the last frame is dumped.
package main

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"

	"github.com/arf-io/argand/apps/players/go/feed"
	argand "github.com/arf-io/argand/bindings/go"
)

const usage = `usage: argand-play-go ID [--exhibits DIR] [--size CxR --fps N --seconds S --dump PATH]
       argand-play-go --list [--exhibits DIR]
`

type options struct {
	id, exhibits, dump string
	size               argand.Size
	fps, seconds       float64
	headless, list     bool
}

func parse(args []string) (options, error) {
	o := options{exhibits: filepath.Join("apps", "exhibits"), fps: 60, seconds: 4}
	value := func(i *int, name, inline string, hasInline bool) (string, error) {
		if hasInline {
			return inline, nil
		}
		if *i+1 >= len(args) {
			return "", fmt.Errorf("%s needs a value", name)
		}
		*i++
		return args[*i], nil
	}
	for i := 0; i < len(args); i++ {
		name, inline, hasInline := strings.Cut(args[i], "=")
		var err error
		var text string
		switch name {
		case "--list":
			o.list = true
		case "--exhibits":
			o.exhibits, err = value(&i, name, inline, hasInline)
		case "--dump":
			if o.dump, err = value(&i, name, inline, hasInline); err == nil {
				o.headless = true
			}
		case "--size":
			if text, err = value(&i, name, inline, hasInline); err == nil {
				columns, rows, found := strings.Cut(text, "x")
				c, cerr := strconv.ParseUint(columns, 10, 32)
				r, rerr := strconv.ParseUint(rows, 10, 32)
				if !found || cerr != nil || rerr != nil || c == 0 || r == 0 {
					err = fmt.Errorf("--size CxR")
				}
				o.size = argand.Size{Columns: uint32(c), Rows: uint32(r)}
			}
		case "--fps":
			if text, err = value(&i, name, inline, hasInline); err == nil {
				if o.fps, err = strconv.ParseFloat(text, 64); err == nil && o.fps <= 0 {
					o.fps = 60
				}
			}
		case "--seconds":
			if text, err = value(&i, name, inline, hasInline); err == nil {
				o.headless = true
				o.seconds, err = strconv.ParseFloat(text, 64)
			}
		default:
			if strings.HasPrefix(name, "--") || o.id != "" {
				return o, fmt.Errorf("unknown argument %q", args[i])
			}
			o.id = args[i]
		}
		if err != nil {
			return o, err
		}
	}
	return o, nil
}

func main() { os.Exit(run()) }

func run() int {
	o, err := parse(os.Args[1:])
	if err == nil && !o.list && o.id == "" {
		err = fmt.Errorf("no exhibit")
	}
	if err != nil {
		fmt.Fprintf(os.Stderr, "argand-play-go: %v\n%s", err, usage)
		return 2
	}
	if o.list {
		return list(o.exhibits)
	}
	if o.headless && o.size.Columns == 0 {
		o.size = argand.Size{Columns: 120, Rows: 36}
	}
	e, err := openExhibit(o.exhibits, o.id)
	if err != nil {
		fmt.Fprintf(os.Stderr, "argand-play-go: %v\n", err)
		return 1
	}
	defer e.close()
	if o.headless {
		err = runHeadless(e, o.size, o.fps, o.seconds, o.dump)
	} else {
		err = runTerminal(e, o.size)
	}
	var interrupted signalExit
	if errors.As(err, &interrupted) {
		return 128 + int(interrupted)
	}
	if err != nil {
		fmt.Fprintf(os.Stderr, "argand-play-go: %v\n", err)
		return 1
	}
	return 0
}

// list prints the exhibits in dir, in the order of its ORDER file.
func list(dir string) int {
	order, err := os.ReadFile(filepath.Join(dir, "ORDER"))
	if err != nil {
		fmt.Fprintf(os.Stderr, "argand-play-go: %v\n", err)
		return 1
	}
	withFeed := map[string]bool{}
	for _, id := range feed.IDs() {
		withFeed[id] = true
	}
	for _, id := range strings.Fields(string(order)) {
		kind := "document only"
		if withFeed[id] {
			kind = "Go feed"
		}
		fmt.Printf("%-12s %s\n", id, kind)
	}
	return 0
}
