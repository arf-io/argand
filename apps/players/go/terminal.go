package main

import (
	"errors"
	"fmt"
	"os"
	"os/signal"
	"syscall"
	"time"

	argand "github.com/arf-io/argand/bindings/go"
)

const (
	// Alternate screen, hidden cursor, focus reports, bracketed paste and
	// SGR mouse reporting with motion (1003 any-motion, 1006 SGR).
	modesOn = "\x1b[?1049h\x1b[?25l\x1b[?1004h\x1b[?2004h\x1b[?1003h\x1b[?1006h"
	// The same in reverse, after closing any synchronized-output bracket and
	// resetting attributes.
	modesOff = "\x1b[?2026l\x1b[0m\x1b[?1006l\x1b[?1003l\x1b[?2004l\x1b[?1004l\x1b[?25h\x1b[?1049l"

	framePeriod = time.Second / 60
)

// signalExit is the error of a run ended by a signal; the terminal has been
// restored by then.
type signalExit syscall.Signal

func (s signalExit) Error() string { return "interrupted by " + syscall.Signal(s).String() }

// player is the terminal side of one exhibit.
type player struct {
	exhibit *exhibit
	decoder *argand.InputDecoder
}

// runTerminal plays the exhibit on the terminal of stdin and stdout until
// Ctrl+Q, Ctrl+C, a termination signal or the end of input. The terminal is
// put back on every way out, a panic included.
func runTerminal(e *exhibit, _ argand.Size) error {
	report, err := argand.ProbeTerminal(int32(os.Stdin.Fd()), int32(os.Stdout.Fd()))
	if err != nil || !report.HostAvailable {
		return errors.New("needs a terminal on stdin and stdout (or --dump PATH)")
	}
	pres, err := newPresenter(argand.TerminalColorMode(report.ColorMode), argand.Color{Alpha: 255})
	if err != nil {
		return err
	}
	// At the end of a synchronized frame tmux paints its whole pane again: it gets the changes alone.
	pres.unmarked = os.Getenv("TMUX") != ""
	size, err := ttySize(int(os.Stdout.Fd()))
	if err != nil {
		return err
	}
	options := argand.DefaultInputDecoderOptions()
	decoder, err := argand.NewInputDecoder(&options)
	if err != nil {
		return err
	}
	defer decoder.Close()
	p := &player{exhibit: e, decoder: decoder}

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
		if due, err := decoder.Deadline(); err == nil && due.Scheduled && now >= due.At && p.read(nil, now) {
			return nil
		}
		if err := e.advance(now, size); err != nil {
			return err
		}
		frame, err := pres.frame(e.frame, e.size)
		if err != nil {
			return err
		}
		if frame != nil {
			if _, err := os.Stdout.Write(frame); err != nil {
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
				if !open || p.read(chunk, clock()) {
					timer.Stop()
					return nil
				}
			case sig := <-signals:
				if sig != syscall.SIGWINCH {
					timer.Stop()
					return signalExit(sig.(syscall.Signal))
				}
				if resized, err := ttySize(int(os.Stdout.Fd())); err == nil && resized != size {
					size = resized
					pres.invalidate()
					e.dispatch(clock(), argand.Input{Kind: argand.ResizeEvent, Size: size})
				}
			}
		}
	}
}

// read decodes terminal input and hands each event to the scene. It reports
// whether the user asked to quit. Empty bytes only let a pending Escape
// expire.
func (p *player) read(bytes []byte, now uint64) (quit bool) {
	for offset := 0; ; {
		result, err := p.decoder.Read(bytes[offset:], now)
		if err != nil {
			fmt.Fprintf(os.Stderr, "argand-play-go: input: %v\n", err)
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
		if isQuit(input) {
			return true
		}
		if input.Kind != argand.ResizeEvent { // the player follows SIGWINCH instead
			p.exhibit.dispatch(now, input)
		}
	}
}

// isQuit is Ctrl+Q or Ctrl+C.
func isQuit(input argand.Input) bool {
	return input.Kind == argand.KeyEvent && input.Key.State != argand.KeyRelease &&
		input.Key.Modifiers&argand.ModControl != 0 && (input.Key.Code == 'q' || input.Key.Code == 'c')
}
