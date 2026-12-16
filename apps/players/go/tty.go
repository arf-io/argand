package main

/*
#include <errno.h>
#include <sys/ioctl.h>
#include <termios.h>

static int tty_size(int fd, unsigned *columns, unsigned *rows)
{
    struct winsize size;
    if (ioctl(fd, TIOCGWINSZ, &size) < 0 || !size.ws_col || !size.ws_row) return -1;
    *columns = size.ws_col;
    *rows = size.ws_row;
    return 0;
}

static int tty_set(int fd, const struct termios *settings)
{
    int result;
    do result = tcsetattr(fd, TCSAFLUSH, settings); while (result < 0 && errno == EINTR);
    return result;
}

// The settings of argand_posix_host_open: no echo, no line editing, no signals
// from the keyboard, eight bits, and a read that waits for a byte.
static int tty_raw(int fd, struct termios *prior)
{
    if (tcgetattr(fd, prior) < 0) return -1;
    struct termios raw = *prior;
    raw.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | INPCK);
    raw.c_oflag &= ~OPOST;
    raw.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    raw.c_cflag = (raw.c_cflag & ~(CSIZE | PARENB)) | CS8;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    return tty_set(fd, &raw);
}
*/
import "C"

import (
	"errors"

	argand "github.com/arf-io/argand/bindings/go"
)

// ttySize reads the window size of the terminal on fd.
func ttySize(fd int) (argand.Size, error) {
	var columns, rows C.uint
	if C.tty_size(C.int(fd), &columns, &rows) < 0 {
		return argand.Size{}, errors.New("cannot read the terminal size")
	}
	return argand.Size{Columns: uint32(columns), Rows: uint32(rows)}, nil
}

// rawTTY is a terminal switched to raw mode that remembers how to switch back.
type rawTTY struct {
	fd    C.int
	prior C.struct_termios
}

func enterRaw(fd int) (*rawTTY, error) {
	t := &rawTTY{fd: C.int(fd)}
	if C.tty_raw(t.fd, &t.prior) < 0 {
		return nil, errors.New("cannot switch the terminal to raw mode")
	}
	return t, nil
}

func (t *rawTTY) restore() { C.tty_set(t.fd, &t.prior) }
