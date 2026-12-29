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
// text, paste, the pointer and the wheel go to the scene. Ctrl+C copies what is
// selected in it; with nothing selected it leaves, and so does Ctrl+Q. In a
// terminal of a kind that knows more than the least, a copy goes to its
// clipboard and the document's links can be opened; one that answers that it has
// pixels gets the document's pictures with them. Headless:
//
//	program --seconds S [--fps N] [--dump PATH]
//
// runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while
// that is within S, the live data's clock showing midnight, 1 January 1970,
// plus the scene's time, and writes the last frame to PATH, one line per cell:
// x y scalar fg bg lead, colours flattened over black, and how its letters look
// where they are not plain. Every Argand Stage export, in
// every language, writes the same cells for the same screen.
//
// The terminal side follows the Go player (apps/players/go): termios raw mode,
// the SDK's input decoder and its differential presenter, one synchronized
// write per frame.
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

	clipboard bool // the terminal is of a kind whose clipboard a program may try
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

// over composites above onto below in linear light, as the terminal presenter flattens a cell.
func over(below, above argand.Color) (argand.Color, error) {
	return argand.CompositeRGBA(below, above, nil)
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
			bg, err := over(matte, cell.Style.Background)
			if err != nil {
				return err
			}
			fg, err := over(bg, cell.Style.Foreground)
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
			fmt.Fprintf(out, "%d %d %d %d %d %d", x, y, scalar, packRGB(fg), packRGB(bg), leadFlag)
			// How its letters look, only where they are not plain.
			if cell.Letters != 0 {
				fmt.Fprintf(out, " %d", uint32(cell.Letters))
			}
			fmt.Fprintln(out)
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
// Ctrl+C with nothing selected, a termination signal or the end of input. The terminal is put back
// on every way out, a panic included.
func (app *App) terminal() error {
	report, err := argand.ProbeTerminal(int32(os.Stdin.Fd()), int32(os.Stdout.Fd()))
	if err != nil || !report.HostAvailable {
		return errors.New("needs a terminal on stdin and stdout (or --dump PATH)")
	}
	capabilities := report.Capabilities()
	capabilities.Links, app.clipboard = report.Extensions, report.Extensions
	if report.Extensions {
		capabilities.Pictures.Way = argand.PicturesAsk
	}
	pres, err := newPresenter(os.Stdout, capabilities)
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
		pres.close()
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
	if err := pres.ask(decoder, clock()); err != nil {
		return err
	}
	for {
		now := clock()
		if due, err := decoder.Deadline(); err == nil && due.Scheduled && now >= due.At && app.read(decoder, nil, now, window) {
			return nil
		}
		if err := pres.settle(decoder, now); err != nil {
			return err
		}
		if err := app.scene.SetCellPixels(pres.cell()); err != nil {
			return err
		}
		if err := app.step(now, false); err != nil {
			return err
		}
		ox, oy := app.origin(window)
		if err := pres.show(app.frame.Frame(), app.Size, window, argand.Point{X: ox, Y: oy}); err != nil {
			return err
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
					_ = pres.diff.Invalidate()
					if err := pres.ask(decoder, clock()); err != nil {
						return err
					}
				}
			}
		}
	}
}

// read decodes terminal input and hands each event to the scene, the pointer
// moved into the frame's coordinates. It reports whether the person asked to
// quit. Empty bytes only let a pending Escape expire.
func (app *App) read(decoder *argand.InputDecoder, bytes []byte, now uint64, window argand.Size) (quit bool) {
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
		if app.give(result.Input, now, window) {
			return true
		}
	}
}

// give hands one event to the scene, and after it the key of each hint that
// it pressed, as "n next" is. It reports whether the person asked to quit.
func (app *App) give(input argand.Input, now uint64, window argand.Size) (quit bool) {
	ox, oy := app.origin(window)
	for more := true; more; input, more, _ = app.scene.TakePressedKey() {
		ends := input.Kind == argand.KeyEvent && input.Key.State != argand.KeyRelease &&
			input.Key.Modifiers&argand.ModControl != 0 && (input.Key.Code == 'q' || input.Key.Code == 'c')
		if ends && input.Key.Code == 'q' {
			return true
		}
		if ends { // Ctrl+C copies what is selected, and quits when nothing is
			input = argand.Input{Kind: argand.CopyEvent}
		}
		if input.Kind == argand.ResizeEvent { // SIGWINCH is followed instead
			continue
		}
		input.Pointer.Position.X -= ox
		input.Pointer.Position.Y -= oy
		input.Wheel.Position.X -= ox
		input.Wheel.Position.Y -= oy
		report, _ := app.scene.DispatchReport(now, input, argand.DispatchPolicy{TraverseFocus: true, Clipboard: true})
		if ends && !report.Consumed {
			return true
		}
		if report.Copied && app.clipboard {
			if text, err := app.scene.Copied(); err == nil {
				_, _ = argand.CopyToTerminal(os.Stdout, text, 0)
			}
		}
		if input.Kind == argand.KeyEvent && !report.Consumed {
			// A paste key the screen did not use pastes the program's own copy; the terminal pastes what others copied.
			if wanted, ok := argand.ClipboardKey(input.Key); ok && wanted == argand.PasteEvent {
				if text, err := app.scene.Copied(); err == nil && text != "" {
					_ = app.scene.Dispatch(now, argand.Input{Kind: argand.PasteEvent, Text: text},
						argand.DispatchPolicy{TraverseFocus: true})
				}
			}
		}
	}
	return false
}

// ---- the presenter ----------------------------------------------------------

// presenter shows the screen on a terminal with the SDK's differential
// presenter: the cells that changed and, where the terminal answers that it
// has them, the pixels of pictures.
type presenter struct {
	diff     *argand.ANSIDiff
	options  argand.ANSIOptions
	terminal io.Writer
	window   *argand.OffscreenFrame // the screen in the middle of a terminal of another size
	unmarked bool                   // frames are not wrapped in synchronized output (DEC 2026)

	asks          bool // the terminal may be asked how it shows pictures
	asking, again bool // it was, and has not answered; and is to be asked once more, for its font may be another
}

func newPresenter(terminal io.Writer, capabilities argand.TerminalCapabilities) (*presenter, error) {
	palette, err := argand.Xterm256Palette()
	if err != nil {
		return nil, err
	}
	diff, err := argand.NewANSIDiff()
	if err != nil {
		return nil, err
	}
	window, err := argand.NewOffscreenFrame(argand.Size{})
	if err != nil {
		diff.Close()
		return nil, err
	}
	// Pictures have numbers that all programs in a terminal share: begin somewhere of our own.
	capabilities.Pictures.FirstID = (uint32(os.Getpid())^uint32(time.Now().UnixNano()))*0x9e3779b1>>8 | 1
	return &presenter{diff: diff, terminal: terminal, window: window, asks: capabilities.Pictures.Way == argand.PicturesAsk,
		options: argand.ANSIOptions{Capabilities: capabilities, Matte: argand.Color{Alpha: 255}, Palette: palette[:]}}, nil
}

// show brings the terminal from what it shows to the frame at an origin, in one
// write, or in none when nothing changed. A large picture takes several frames.
func (p *presenter) show(frame argand.Frame, size, window argand.Size, origin argand.Point) error {
	if size != window {
		for _, extent := range []argand.Size{{}, window} { // emptied first: what was there would show through
			if err := p.window.Resize(extent); err != nil {
				return err
			}
		}
		surface, err := p.window.Surface()
		if err != nil {
			return err
		}
		seen := argand.Size{Columns: min(size.Columns, window.Columns), Rows: min(size.Rows, window.Rows)}
		if err := surface.Compose([]argand.SurfaceLayer{{Source: frame, Region: argand.Rect{Size: seen}, Position: origin, Opacity: 1}}); err != nil {
			return err
		}
		frame = p.window.Frame()
	}
	return p.diff.Present(frame, p.terminal, p.options, !p.unmarked)
}

// ask asks the terminal how it shows pictures. Its answer comes with the input.
func (p *presenter) ask(decoder *argand.InputDecoder, now uint64) error {
	if !p.asks || p.asking {
		p.again = p.asking
		return nil
	}
	p.asking, p.again = true, false
	return decoder.AskPictures(p.terminal, now)
}

// settle takes the answer once it is there. Until then pictures are characters.
func (p *presenter) settle(decoder *argand.InputDecoder, now uint64) error {
	if !p.asking {
		return nil
	}
	pictures := p.options.Capabilities.Pictures
	answer, err := decoder.PicturesAnswered(p.terminal, now, &pictures)
	if err != nil || answer == argand.TerminalWaiting {
		return err
	}
	p.asking = false
	if p.again {
		return p.ask(decoder, now)
	}
	// A terminal that once said how, and is too busy to say it again, still shows them that way.
	if known := &p.options.Capabilities.Pictures; answer == argand.TerminalAnswered || known.Way == argand.PicturesAsk {
		*known = pictures
	}
	return nil
}

// cell is the pixels of a cell, zero while they are unknown. Pictures keep their shape by it.
func (p *presenter) cell() argand.Size { return p.options.Capabilities.Pictures.Cell }

// close takes the pictures back. The terminal's modes are the caller's.
func (p *presenter) close() {
	_ = p.diff.DropPictures(p.terminal, p.options)
	p.diff.Close()
	_ = p.window.Close()
}
