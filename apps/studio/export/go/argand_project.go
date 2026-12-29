// argand_app.go: run a project of several screens as a terminal application, in Go.
//
// On the Argand Go binding, with no other code behind it. Argand Stage's export
// of such a project puts it beside main.go (package main; in the SDK's sources
// it is apps/studio/export/go/argand_project.go, and a project of one screen
// gets the smaller argand_app.go beside it there):
//
//	app := &App{Title: "Harbour desk", Document: document, OnEvent: onEvent}
//	os.Exit(app.Main(os.Args[1:]))
//
//	func onEvent(app *App, event Event) {
//		if event.Name == "/out/silence" {
//			app.Set("alarm-is-off", true)
//		}
//	}
//
// Document is an argand.screens.v1 document (docs/PROJECTS.md): the screens,
// what they share and how one goes to another. OnEvent, if set, gets every
// Event once, in order: /out/... is what the document says to its program,
// /project/moved and /project/refused are the player's own. OnFrame, if set, is
// called before every frame with the project's time in microseconds: the place
// for data of your own that changes. Both may call Set, Raise, Go and Quit; it
// takes effect in the next frame. Project is the player itself.
//
// The screens are drawn at their designed size, centred in the terminal. Keys,
// text, paste, the pointer and the wheel go to the screen in view. Ctrl+C
// copies what is selected in it; with nothing selected it leaves, and so does
// Ctrl+Q. In a terminal of a kind that knows more than the least, a copy goes to
// its clipboard and the document's links can be opened; one that answers that it
// has pixels gets the document's pictures with them. Headless:
//
//	program [--events FILE] [--seconds S] [--fps N] [--dump PATH] [--mock] [--seed N] [--case NAME]
//
// runs frame k at round(k * 1e6 / N) microseconds (N defaults to 60) while that
// is within S. FILE says what happens at which time, a line each, such as
// "at 1200 key b" and "at 1400 dump in-the-move.cells" (docs/PROJECTS.md, "The
// same cells, twice"); without --seconds the run then ends with its last line.
// The clocks show midnight, 1 January 1970, plus the project's time, and the
// last frame is written to PATH, one line per cell: x y scalar fg bg lead,
// colours flattened over black, and how its letters look where they are not
// plain. Argand Stage and its exports in every language write the same cells for
// the same project and the same FILE.
//
// --mock makes up what the program's connections would bring: the same values
// for the same --seed, in every language. --case NAME shows them empty, missing,
// late, much too large and so on (docs/PROJECTS.md, "Mock data"). Either of
// the two turns it on. The window's title and a line after the end then say
// that it was mock data.
//
// The terminal side follows the Go player (apps/players/go): termios raw mode,
// the SDK's input decoder and its differential presenter, one synchronized
// write per frame that is another than the last.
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
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"os"
	"os/signal"
	"strings"
	"syscall"
	"time"
	"unicode"
	"unicode/utf8"

	argand "github.com/arf-io/argand/bindings/go"
)

// Event is something that happened in the project.
type Event = argand.SceneProjectEvent

// App is a document of several screens with its program, at its designed size.
type App struct {
	Title    string
	Document string
	OnEvent  func(app *App, event Event)
	OnFrame  func(app *App, now uint64)
	Project  *argand.SceneProject // The player itself, once Main runs.

	size       argand.Size
	frame      *argand.OffscreenFrame // the last one
	generation uint64                 // and which it is: only another one is taken and shown
	leave      bool

	clipboard bool // the terminal is of a kind whose clipboard a program may try
}

// Set gives a shared field that the program sets a value of its kind: a bool, a
// number, a string, or a slice or map as encoding/json writes it; nil: it has
// none now.
func (app *App) Set(field string, value any) error {
	text, err := json.Marshal(value)
	if err != nil {
		return err
	}
	return app.Project.Set(field, string(text))
}

// Raise is an event for the rules of the screen in view and of any screen. The
// payload may be nil.
func (app *App) Raise(event string, value float64, payload any) error {
	if payload == nil {
		return app.Project.Raise(event, value, "")
	}
	text, err := json.Marshal(payload)
	if err != nil {
		return err
	}
	return app.Project.Raise(event, value, string(text))
}

// Go asks for a move by its id, a screen by its id, or "back".
func (app *App) Go(moveOrScreen string) error { return app.Project.Go(moveOrScreen) }

// Quit ends the program after this frame.
func (app *App) Quit() { app.leave = true }

// Main runs the program with its command-line arguments and returns the
// process status.
func (app *App) Main(args []string) int {
	flags := flag.NewFlagSet(app.Title, flag.ContinueOnError)
	events := flags.String("events", "", "headless: a file of what happens at which time, a line each")
	seconds := flags.Float64("seconds", -1, "run headless this long (default 4, or as long as --events takes)")
	fps := flags.Float64("fps", 60, "headless frames per second")
	dump := flags.String("dump", "", "headless: write the last frame as cells to this path")
	mock := flags.Bool("mock", false, "make up what the connections would bring")
	seed := flags.Uint64("seed", 0, "with other made-up values, the same for the same number")
	which := flags.String("case", "", "make up an awkward case, such as empty, missing or late")
	if err := flags.Parse(args); err != nil || flags.NArg() != 0 {
		return 2
	}
	limited, seeded := false, false
	flags.Visit(func(given *flag.Flag) {
		limited, seeded = limited || given.Name == "seconds", seeded || given.Name == "seed"
	})
	if seeded && (*seed < 1 || *seed > 0xffffffff) {
		fmt.Fprintf(os.Stderr, "%s: --seed is 1 to 4294967295\n", app.Title)
		return 2
	}
	headless := *dump != "" || *events != "" || limited
	if headless && (limited && !(*seconds >= 0 && *seconds <= 3600) || !(*fps >= 1 && *fps <= 1000)) {
		fmt.Fprintf(os.Stderr, "%s: --seconds is 0 to 3600 and --fps 1 to 1000\n", app.Title)
		return 2
	}
	// As long as was asked for, or as the file of events takes, or four seconds.
	if headless && !limited && *events == "" {
		*seconds = 4
	}
	defer app.close()
	project, err := argand.NewSceneProject(app.Document)
	if err == nil {
		app.Project, app.size = project, project.Size()
		if *mock || seeded || *which != "" {
			if err := project.Mock(*which, uint32(*seed)); err != nil {
				fmt.Fprintf(os.Stderr, "%s: %v\n", app.Title, err)
				return 2
			}
		}
		err = app.open(headless, *events)
	}
	if err == nil && headless {
		err = app.headless(*seconds, *fps, *dump)
	} else if err == nil {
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

// open gives the project the clock of a run without a terminal or of this
// machine, reads the file of events, and draws the first screen once at time
// zero, as Argand Stage opens it.
func (app *App) open(headless bool, events string) error {
	project := app.Project
	if !headless {
		now := time.Now()
		_, offset := now.Zone()
		if err := project.SetClock(now.Unix(), int32(offset)); err != nil {
			return err
		}
	}
	if events != "" {
		text, err := readEvents(events)
		if err != nil {
			return err
		}
		if err := project.Script(text); err != nil {
			return fmt.Errorf("%s: %w", events, err)
		}
	}
	return app.step(0, headless)
}

// readEvents reads the file of events; the player says what is wrong in it.
func readEvents(path string) (string, error) {
	file, err := os.Open(path)
	if err != nil {
		return "", err
	}
	defer file.Close()
	text, err := io.ReadAll(io.LimitReader(file, 16<<20+1))
	return string(text), err
}

func (app *App) close() {
	if app.frame != nil {
		if app.Project.Mocking() != "" {
			fmt.Fprintf(os.Stderr, "%s: that was mock data, made up by the program\n", app.Title)
		}
		_ = app.frame.Close()
	}
	if app.Project != nil {
		app.Project.Close()
	}
}

// step runs one frame at now. A rule that is refused ends a headless run, and in
// a terminal stops nothing else.
func (app *App) step(now uint64, strict bool) error {
	if app.OnFrame != nil {
		app.OnFrame(app, now)
	}
	if err := app.Project.Advance(now, argand.MotionFull); err != nil && strict {
		return fmt.Errorf("at %.3f s: %w", float64(now)/1e6, err)
	}
	generation, err := app.Project.Generation()
	if err != nil {
		return err
	}
	if app.frame == nil || generation != app.generation {
		frame, generation, err := app.Project.Render()
		if err != nil {
			return err
		}
		if app.frame != nil {
			_ = app.frame.Close()
		}
		app.frame, app.generation = frame, generation
	}
	for { // the frames that the file of events asks for
		path, wanted, err := app.Project.ScriptDump()
		if err != nil {
			return err
		}
		if !wanted {
			break
		}
		if err := dumpFrame(app.frame.Frame(), path); err != nil {
			return err
		}
	}
	for {
		event, present, err := app.Project.NextEvent()
		if err != nil || !present {
			return err
		}
		if app.OnEvent != nil {
			app.OnEvent(app, event)
		}
	}
}

// headless runs the program without a terminal on an exact clock, up to seconds
// or, when that is negative, to the last line of the file of events.
func (app *App) headless(seconds, fps float64, dump string) error {
	limited := seconds >= 0
	end := uint64(max(seconds, 0)*1e6 + 0.5)
	for k := 0; !app.leave; k++ {
		now := uint64(float64(k)*1e6/fps + 0.5)
		if limited && now > end {
			break
		}
		if err := app.step(now, true); err != nil {
			return err
		}
		if left, err := app.Project.ScriptLeft(); err != nil || !limited && left == 0 {
			if err != nil {
				return err
			}
			break
		}
	}
	if dump == "" {
		return nil
	}
	return dumpFrame(app.frame.Frame(), dump)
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
func dumpFrame(frame argand.Frame, path string) error {
	size, err := frame.Size()
	if err != nil {
		return err
	}
	matte := argand.Color{Alpha: 255}
	return writeAtomically(path, func(out io.Writer) error {
		return writeCells(out, frame, size, matte)
	})
}

func writeCells(out io.Writer, frame argand.Frame, size argand.Size, matte argand.Color) error {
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
	if window.Columns > app.size.Columns {
		x = int32(window.Columns-app.size.Columns) / 2
	}
	if window.Rows > app.size.Rows {
		y = int32(window.Rows-app.size.Rows) / 2
	}
	return x, y
}

// terminal plays the project on the terminal of stdin and stdout until Ctrl+Q,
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
	titled := report.Extensions && app.Project.Mocking() != ""
	defer func() {
		pres.close()
		os.Stdout.WriteString(modesOff)
		if titled {
			os.Stdout.WriteString("\x1b[23;2t")
		}
		tty.restore()
	}()
	if titled { // The window's title says that the values are made up; its own comes back at the end.
		plain := strings.Map(func(letter rune) rune {
			if unicode.IsPrint(letter) {
				return letter
			}
			return -1
		}, app.Title)
		os.Stdout.WriteString("\x1b[22;2t\x1b]2;" + plain + ", mock data\x1b\\")
	}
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
	for !app.leave {
		now := clock()
		if due, err := decoder.Deadline(); err == nil && due.Scheduled && now >= due.At && app.read(decoder, nil, now, window) {
			return nil
		}
		if err := pres.settle(decoder, now); err != nil {
			return err
		}
		if err := app.Project.SetCellPixels(pres.cell()); err != nil {
			return err
		}
		if err := app.step(now, false); err != nil {
			return err
		}
		ox, oy := app.origin(window)
		if err := pres.show(app.frame.Frame(), app.generation, app.size, window, argand.Point{X: ox, Y: oy}); err != nil {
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
					pres.stale = true
					if err := pres.ask(decoder, clock()); err != nil {
						return err
					}
				}
			}
		}
	}
	return nil
}

// read decodes terminal input and hands each event to the screen in view, the pointer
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

// give hands one event to the project, and after it the key of each hint that
// it pressed, as "n next" is. It reports whether the person asked to quit.
func (app *App) give(input argand.Input, now uint64, window argand.Size) (quit bool) {
	ox, oy := app.origin(window)
	for more := true; more; input, more, _ = app.Project.TakePressedKey() {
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
		report, _ := app.Project.Dispatch(now, input, argand.DispatchPolicy{TraverseFocus: true, Clipboard: true})
		if ends && !report.Consumed {
			return true
		}
		if report.Copied && app.clipboard {
			if text, err := app.Project.Copied(); err == nil {
				_, _ = argand.CopyToTerminal(os.Stdout, text, 0)
			}
		}
		if input.Kind == argand.KeyEvent && !report.Consumed {
			// A paste key the screen did not use pastes the program's own copy; the terminal pastes what others copied.
			if wanted, ok := argand.ClipboardKey(input.Key); ok && wanted == argand.PasteEvent {
				if text, err := app.Project.Copied(); err == nil && text != "" {
					_, _ = app.Project.Dispatch(now, argand.Input{Kind: argand.PasteEvent, Text: text},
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

	shown uint64 // the generation of the frame that the terminal has
	stale bool   // and it is to be written again all the same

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
	return &presenter{diff: diff, stale: true, terminal: terminal, window: window, asks: capabilities.Pictures.Way == argand.PicturesAsk,
		options: argand.ANSIOptions{Capabilities: capabilities, Matte: argand.Color{Alpha: 255}, Palette: palette[:]}}, nil
}

// show brings the terminal from what it shows to the frame at an origin, in one
// write. Only another generation is shown, or the same one again while a large
// picture, which takes several frames, is on its way.
func (p *presenter) show(frame argand.Frame, generation uint64, size, window argand.Size, origin argand.Point) error {
	if !p.stale && generation == p.shown && !p.diff.Pending() {
		return nil
	}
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
	p.shown, p.stale = generation, false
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
		*known, p.stale = pictures, true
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
