// argand_app.go: run a scene document as a terminal application, in Go.
//
// The Go twin of the C export's argand_app.h, on the Argand Go binding.
// An Argand Stage export puts it beside main.go (package main):
//
//	app := &App{Title: "Title", Steps: steps, Live: live, Size: argand.Size{Columns: 96, Rows: 28}, Feed: feed}
//	os.Exit(app.Main(os.Args[1:]))
//
// Steps is the document's array of commands (JSON text); Live is its live data
// (a JSON array, see <argand/scene_feed.h>) or ""; Feed, if set, is called
// before every frame with the scene and its time in microseconds.
//
// The document is drawn at its designed size, centred in the terminal. Keys,
// text, paste, the pointer and the wheel go to the scene; Ctrl+Q and Ctrl+C
// leave. Headless:
//
//	program --seconds S [--fps N] [--dump PATH]
//
// runs frame k at round(k * 1e6 / N) microseconds (N defaults to 30) while
// that is within S, the live data's clock showing midnight, 1 January 1970,
// plus the scene's time, and writes the last frame to PATH, one line per cell:
// x y scalar fg bg lead, colours flattened over black. Every Argand Stage export, in
// every language, writes the same cells for the same screen.
//
// The terminal side follows the Go player (apps/players/go): termios raw mode,
// the SDK's input decoder, and a differential presenter over the cells the
// scene publishes, one synchronized write per frame.
package main

/*
#include <errno.h>
#include <sys/ioctl.h>
#include <termios.h>

static int argand_tty_size(int fd, unsigned *columns, unsigned *rows)
{
    struct winsize size;
    if (ioctl(fd, TIOCGWINSZ, &size) < 0 || !size.ws_col || !size.ws_row) return -1;
    *columns = size.ws_col;
    *rows = size.ws_row;
    return 0;
}

static int argand_tty_set(int fd, const struct termios *settings)
{
    int result;
    do result = tcsetattr(fd, TCSAFLUSH, settings); while (result < 0 && errno == EINTR);
    return result;
}

// No echo, no line editing, no signals from the keyboard, eight bits, and a
// read that waits for a byte.
static int argand_tty_raw(int fd, struct termios *prior)
{
    if (tcgetattr(fd, prior) < 0) return -1;
    struct termios raw = *prior;
    raw.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | INPCK);
    raw.c_oflag &= ~OPOST;
    raw.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    raw.c_cflag = (raw.c_cflag & ~(CSIZE | PARENB)) | CS8;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    return argand_tty_set(fd, &raw);
}
*/
import "C"

import (
	"bufio"
	"errors"
	"flag"
	"fmt"
	"io"
	"os"
	"os/signal"
	"strconv"
	"syscall"
	"time"
	"unicode/utf8"

	argand "github.com/arf-io/argand/bindings/go"
)

// App is a scene document with its live data, at its designed size.
type App struct {
	Title string
	Steps string
	Live  string
	Size  argand.Size
	Feed  func(scene *argand.Scene, now uint64)

	scene *argand.Scene
	live  *argand.SceneFeeds
	frame argand.SceneFrame
}

// Main runs the program with its command-line arguments and returns the
// process status.
func (app *App) Main(args []string) int {
	flags := flag.NewFlagSet(app.Title, flag.ContinueOnError)
	seconds := flags.Float64("seconds", -1, "run headless this long (default 4 with --dump)")
	fps := flags.Float64("fps", 60, "headless frames per second")
	dump := flags.String("dump", "", "headless: write the last frame as cells to this path")
	if err := flags.Parse(args); err != nil || flags.NArg() != 0 {
		return 2
	}
	headless := *dump != "" || *seconds >= 0
	if headless && *seconds < 0 {
		*seconds = 4
	}
	if headless && (*seconds > 3600 || *fps < 1 || *fps > 1000) {
		fmt.Fprintf(os.Stderr, "%s: --seconds is 0 to 3600 and --fps 1 to 1000\n", app.Title)
		return 2
	}
	defer app.close()
	if err := app.open(headless); err != nil {
		fmt.Fprintf(os.Stderr, "%s: %v\n", app.Title, err)
		return 1
	}
	var err error
	if headless {
		err = app.headless(*seconds, *fps, *dump)
	} else {
		err = app.terminal()
	}
	if err != nil {
		var sig signalExit
		if errors.As(err, &sig) {
			return 128 + int(sig)
		}
		fmt.Fprintf(os.Stderr, "%s: %v\n", app.Title, err)
		return 1
	}
	return 0
}

// open makes the scene with every linked vocabulary and the live data, then
// sends the document and draws the scene once at time zero, as Argand Stage's
// stage opens it.
func (app *App) open(headless bool) error {
	scene, err := argand.NewScene(nil)
	if err != nil {
		return err
	}
	app.scene = scene
	if app.Live != "" {
		options := &argand.SceneFeedOptions{}
		if !headless {
			now := time.Now()
			_, offset := now.Zone()
			options = &argand.SceneFeedOptions{WallSeconds: now.Unix(), UTCOffsetSeconds: int32(offset)}
		}
		if app.live, err = argand.NewSceneFeeds(app.Live, options); err != nil {
			return fmt.Errorf("the live data is not valid: %w", err)
		}
	}
	if err := scene.Command(app.Steps); err != nil {
		return err
	}
	if err := scene.Advance(0, argand.MotionFull); err != nil {
		return err
	}
	app.frame, err = scene.Render(app.Size)
	return err
}

func (app *App) close() {
	if app.live != nil {
		app.live.Close()
	}
	if app.scene != nil {
		_ = app.scene.Close()
	}
}

// step runs one frame at now: the live data, the feed, the clock and the frame.
func (app *App) step(now uint64, strict bool) error {
	if app.live != nil {
		if err := app.live.Run(app.scene, now); err != nil && strict {
			return fmt.Errorf("live data refused at %.3f s: %w", float64(now)/1e6, err)
		}
	}
	if app.Feed != nil {
		app.Feed(app.scene, now)
	}
	if err := app.scene.Advance(now, argand.MotionFull); err != nil {
		return err
	}
	var err error
	app.frame, err = app.scene.Render(app.Size)
	return err
}

func (app *App) headless(seconds, fps float64, dump string) error {
	end := uint64(seconds*1e6 + 0.5)
	for k := 0; ; k++ {
		now := uint64(float64(k)*1e6/fps + 0.5)
		if now > end {
			break
		}
		if err := app.step(now, true); err != nil {
			return err
		}
	}
	if dump == "" {
		return nil
	}
	return dumpFrame(app.frame, dump)
}

// ---- the dump -------------------------------------------------------------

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

// dumpFrame writes one line per cell, "x y scalar fg bg lead": colours
// flattened over black, scalar 32 for a cell with no visible glyph, lead 0 for
// the continuation of a wide glyph.
func dumpFrame(frame argand.SceneFrame, path string) error {
	size, err := frame.Size()
	if err != nil {
		return err
	}
	matte := argand.Color{Alpha: 255}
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

// ---- the terminal ---------------------------------------------------------

const (
	// Alternate screen, hidden cursor, focus reports, bracketed paste and SGR
	// mouse reporting with motion (1003 any-motion, 1006 SGR).
	modesOn = "\x1b[?1049h\x1b[?25l\x1b[?1004h\x1b[?2004h\x1b[?1003h\x1b[?1006h"
	// The same in reverse, after closing any synchronized-output bracket and
	// resetting attributes.
	modesOff    = "\x1b[?2026l\x1b[0m\x1b[?1006l\x1b[?1003l\x1b[?2004l\x1b[?1004l\x1b[?25h\x1b[?1049l"
	framePeriod = time.Second / 60
)

// signalExit is the error of a run ended by a signal; the terminal has been
// restored by then.
type signalExit syscall.Signal

func (s signalExit) Error() string { return "interrupted by " + syscall.Signal(s).String() }

func ttySize(fd int) (argand.Size, error) {
	var columns, rows C.uint
	if C.argand_tty_size(C.int(fd), &columns, &rows) < 0 {
		return argand.Size{}, errors.New("cannot read the terminal size")
	}
	return argand.Size{Columns: uint32(columns), Rows: uint32(rows)}, nil
}

type rawTTY struct {
	fd    C.int
	prior C.struct_termios
}

func enterRaw(fd int) (*rawTTY, error) {
	t := &rawTTY{fd: C.int(fd)}
	if C.argand_tty_raw(t.fd, &t.prior) < 0 {
		return nil, errors.New("cannot switch the terminal to raw mode")
	}
	return t, nil
}

func (t *rawTTY) restore() { C.argand_tty_set(t.fd, &t.prior) }

// origin is where the frame sits in a window of this size: centred.
func (app *App) origin(window argand.Size) (int32, int32) {
	x, y := int32(0), int32(0)
	if window.Columns > app.Size.Columns {
		x = int32(window.Columns-app.Size.Columns) / 2
	}
	if window.Rows > app.Size.Rows {
		y = int32(window.Rows-app.Size.Rows) / 2
	}
	return x, y
}

// terminal plays the scene on the terminal of stdin and stdout until Ctrl+Q,
// Ctrl+C, a termination signal or the end of input. The terminal is put back
// on every way out, a panic included.
func (app *App) terminal() error {
	report, err := argand.ProbeTerminal(int32(os.Stdin.Fd()), int32(os.Stdout.Fd()))
	if err != nil || !report.HostAvailable {
		return errors.New("needs a terminal on stdin and stdout (or --dump PATH)")
	}
	pres, err := newPresenter(argand.TerminalColorMode(report.ColorMode))
	if err != nil {
		return err
	}
	// At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone.
	pres.unmarked = os.Getenv("TMUX") != ""
	window, err := ttySize(int(os.Stdout.Fd()))
	if err != nil {
		return err
	}
	options := argand.DefaultInputDecoderOptions()
	decoder, err := argand.NewInputDecoder(&options)
	if err != nil {
		return err
	}
	defer decoder.Close()

	signals := make(chan os.Signal, 8)
	signal.Notify(signals, syscall.SIGWINCH, syscall.SIGINT, syscall.SIGTERM, syscall.SIGHUP, syscall.SIGQUIT)
	defer signal.Stop(signals)

	tty, err := enterRaw(int(os.Stdin.Fd()))
	if err != nil {
		return err
	}
	defer func() {
		os.Stdout.WriteString(modesOff)
		tty.restore()
	}()
	if _, err := os.Stdout.WriteString(modesOn); err != nil {
		return err
	}

	chunks := make(chan []byte, 16)
	go func() {
		buffer := make([]byte, 4096)
		for {
			n, err := os.Stdin.Read(buffer)
			if n > 0 {
				chunks <- append([]byte(nil), buffer[:n]...)
			}
			if err != nil {
				close(chunks)
				return
			}
		}
	}()

	epoch := time.Now()
	clock := func() uint64 { return uint64(time.Since(epoch) / time.Microsecond) }
	next := time.Now()
	for {
		now := clock()
		if due, err := decoder.Deadline(); err == nil && due.Scheduled && now >= due.At && app.read(decoder, nil, now, window) {
			return nil
		}
		if err := app.step(now, false); err != nil {
			return err
		}
		ox, oy := app.origin(window)
		bytes, err := pres.frame(app.frame, app.Size, ox, oy)
		if err != nil {
			return err
		}
		if bytes != nil {
			if _, err := os.Stdout.Write(bytes); err != nil {
				return err
			}
		}

		next = next.Add(framePeriod)
		if late := time.Now(); next.Before(late) {
			next = late
		}
		timer := time.NewTimer(time.Until(next))
	wait:
		for {
			select {
			case <-timer.C:
				break wait
			case chunk, open := <-chunks:
				if !open || app.read(decoder, chunk, clock(), window) {
					timer.Stop()
					return nil
				}
			case sig := <-signals:
				if sig != syscall.SIGWINCH {
					timer.Stop()
					return signalExit(sig.(syscall.Signal))
				}
				if resized, err := ttySize(int(os.Stdout.Fd())); err == nil && resized != window {
					window = resized
					pres.invalidate()
				}
			}
		}
	}
}

// read decodes terminal input and hands each event to the scene, the pointer
// moved into the frame's coordinates. It reports whether the person asked to
// quit. Empty bytes only let a pending Escape expire.
func (app *App) read(decoder *argand.InputDecoder, bytes []byte, now uint64, window argand.Size) (quit bool) {
	ox, oy := app.origin(window)
	for offset := 0; ; {
		result, err := decoder.Read(bytes[offset:], now)
		if err != nil {
			return false
		}
		offset += result.Consumed
		if result.Status != argand.InputReady {
			if offset >= len(bytes) || result.Consumed == 0 {
				return false
			}
			continue
		}
		input := result.Input
		if input.Kind == argand.KeyEvent && input.Key.State != argand.KeyRelease &&
			input.Key.Modifiers&argand.ModControl != 0 && (input.Key.Code == 'q' || input.Key.Code == 'c') {
			return true
		}
		if input.Kind == argand.ResizeEvent { // SIGWINCH is followed instead
			continue
		}
		input.Pointer.Position.X -= ox
		input.Pointer.Position.Y -= oy
		input.Wheel.Position.X -= ox
		input.Wheel.Position.Y -= oy
		_ = app.scene.Dispatch(now, input, argand.DispatchPolicy{TraverseFocus: true})
	}
}

// ---- the presenter ----------------------------------------------------------

// shown is one terminal cell as the presenter draws it: what to print and the
// colours to print it in, already flattened to opaque RGB.
type shown struct {
	glyph  string // empty for a continuation cell, which the wide glyph before it draws
	fg, bg uint32
	wide   bool
}

// presenter writes frames to a terminal at an origin. It keeps what the
// terminal shows and emits only the cells that changed, as cursor-addressed
// runs, in one buffer per frame wrapped in synchronized output (DEC 2026).
type presenter struct {
	color   argand.TerminalColorMode
	palette []argand.Color // xterm 256, for indexed terminals
	indexed map[uint32]uint8

	unmarked bool // frames are not wrapped in synchronized output

	size    argand.Size
	ox, oy  int32
	prev    []shown
	known   bool // prev describes the terminal
	out     []byte
	x, y    int    // cursor, -1 when unknown
	fg, bg  uint32 // colours set on the terminal
	colored bool   // fg and bg describe the terminal
	cleared bool
}

func newPresenter(color argand.TerminalColorMode) (*presenter, error) {
	p := &presenter{color: color, indexed: map[uint32]uint8{}}
	if color == argand.TerminalIndexed {
		colors, err := argand.Xterm256Palette()
		if err != nil {
			return nil, err
		}
		p.palette = colors[:]
	}
	return p, nil
}

// invalidate forgets what the terminal shows: the next frame clears the
// screen and repaints every cell.
func (p *presenter) invalidate() { p.known, p.cleared = false, false }

// blank reports whether a glyph draws nothing visible in a cell.
func blank(glyph string) bool {
	if glyph == "" {
		return true
	}
	for i := 0; i < len(glyph); i++ {
		if glyph[i] < 0x20 || glyph[i] == 0x7f {
			return true
		}
	}
	return false
}

func (p *presenter) read(frame argand.SceneFrame, size argand.Size) ([]shown, error) {
	cells := make([]shown, int(size.Columns)*int(size.Rows))
	matte := argand.Color{Alpha: 255}
	for y := uint32(0); y < size.Rows; y++ {
		for x := uint32(0); x < size.Columns; x++ {
			at := argand.Point{X: int32(x), Y: int32(y)}
			cell, err := frame.Cell(at)
			if err != nil {
				return nil, err
			}
			if cell.Lead != at {
				continue // a continuation: the wide glyph before it draws it
			}
			bg := over(matte, cell.Style.Background)
			drawn := shown{glyph: " ", bg: packRGB(bg)}
			if !blank(cell.Glyph) && cell.Style.Foreground.Alpha != 0 {
				drawn.glyph = cell.Glyph
				drawn.fg = packRGB(over(bg, cell.Style.Foreground))
				drawn.wide = cell.Columns == 2
			}
			cells[int(y)*int(size.Columns)+int(x)] = drawn
		}
	}
	return cells, nil
}

// frame returns the bytes that bring the terminal from what it shows to the
// frame placed at (ox, oy), or nil when nothing changed.
func (p *presenter) frame(frame argand.SceneFrame, size argand.Size, ox, oy int32) ([]byte, error) {
	cells, err := p.read(frame, size)
	if err != nil {
		return nil, err
	}
	columns, rows := int(size.Columns), int(size.Rows)
	if size != p.size || ox != p.ox || oy != p.oy {
		p.size, p.ox, p.oy, p.known, p.cleared = size, ox, oy, false, false
	}
	p.out = p.out[:0]
	if !p.unmarked {
		p.out = append(p.out, "\x1b[?2026h"...)
	}
	header := len(p.out)
	if !p.known {
		p.out = append(p.out, "\x1b[0m"...)
		if !p.cleared {
			p.out = append(p.out, "\x1b[2J"...)
			p.cleared = true
		}
		p.colored = false
	}
	p.x, p.y = -1, -1
	for y := 0; y < rows; y++ {
		for x := 0; x < columns; x++ {
			cell := cells[y*columns+x]
			if cell.glyph == "" || p.known && cell == p.prev[y*columns+x] {
				continue
			}
			if p.y != y || p.x != x {
				p.out = strconv.AppendInt(append(p.out, "\x1b["...), int64(y+1)+int64(oy), 10)
				p.out = strconv.AppendInt(append(p.out, ';'), int64(x+1)+int64(ox), 10)
				p.out = append(p.out, 'H')
			}
			p.write(cell)
			p.x, p.y = x+1, y
			if cell.wide {
				p.x++
			}
			if p.x >= columns {
				p.x = -1 // the cursor waits at the margin: address it again
			}
		}
	}
	p.prev, p.known = cells, true
	if len(p.out) == header {
		return nil, nil
	}
	if p.unmarked {
		return p.out, nil
	}
	return append(p.out, "\x1b[?2026l"...), nil
}

// write appends one cell: colours that differ from what is set, then the glyph.
func (p *presenter) write(cell shown) {
	if p.color != argand.TerminalMono {
		if !p.colored || (cell.fg != p.fg && cell.glyph != " ") {
			p.out = p.appendColor(p.out, 38, cell.fg)
			p.fg = cell.fg
		}
		if !p.colored || cell.bg != p.bg {
			p.out = p.appendColor(p.out, 48, cell.bg)
			p.bg = cell.bg
		}
		p.colored = true
	}
	p.out = append(p.out, cell.glyph...)
}

// appendColor appends the SGR that sets a foreground (38) or background (48).
func (p *presenter) appendColor(out []byte, plane int, rgb uint32) []byte {
	out = strconv.AppendInt(append(out, "\x1b["...), int64(plane), 10)
	if p.color == argand.TerminalTruecolor {
		out = append(out, ";2;"...)
		out = strconv.AppendUint(out, uint64(rgb>>16&255), 10)
		out = append(out, ';')
		out = strconv.AppendUint(out, uint64(rgb>>8&255), 10)
		out = append(out, ';')
		out = strconv.AppendUint(out, uint64(rgb&255), 10)
	} else {
		out = append(out, ";5;"...)
		out = strconv.AppendUint(out, uint64(p.nearest(rgb)), 10)
	}
	return append(out, 'm')
}

// nearest is the xterm-256 index closest to rgb. The first sixteen entries are
// whatever the terminal's theme says, so they are not candidates.
func (p *presenter) nearest(rgb uint32) uint8 {
	if index, ok := p.indexed[rgb]; ok {
		return index
	}
	r, g, b := int(rgb>>16&255), int(rgb>>8&255), int(rgb&255)
	best, distance := 16, 1<<30
	for index := 16; index < len(p.palette); index++ {
		c := p.palette[index]
		dr, dg, db := r-int(c.Red), g-int(c.Green), b-int(c.Blue)
		if d := dr*dr + dg*dg + db*db; d < distance {
			best, distance = index, d
		}
	}
	p.indexed[rgb] = uint8(best)
	return uint8(best)
}
