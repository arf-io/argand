//go:build argand_posix_host

package argand

/*
#include <argand/posix_host.h>
*/
import "C"

func init() { linked.posixHost = true }

type TerminalReport struct {
	InputTTY, OutputTTY, HostAvailable                              bool
	Interactive, UTF8, HalfBlocks, Braille, Pointer, BracketedPaste bool
	ColorMode, AmbiguousWidth, EmojiWidth                           uint32
	// Extensions: the terminal is of a family that knows sequences beyond the basic ones, so a program may try links
	// and its clipboard.
	Extensions bool
	// ColorReason says in one word why ColorMode is what it is: "assumed" for every colour where nothing speaks
	// against it, "TERM", "NO_COLOR", "chosen" for ARGAND_COLORS, and so on (posix_host.h).
	ColorReason string
	// Letters are the marks this kind of terminal is known to show.
	Letters Letters
}

// Capabilities is the report for a presenter. The clipboard, links and pictures are left off: a program turns them on,
// where Extensions says that it may try.
func (report TerminalReport) Capabilities() TerminalCapabilities {
	return TerminalCapabilities{Color: TerminalColorMode(report.ColorMode), Interactive: report.Interactive, UTF8: report.UTF8,
		HalfBlocks: report.HalfBlocks, Braille: report.Braille, Pointer: report.Pointer, BracketedPaste: report.BracketedPaste,
		Width: WidthPolicy{Ambiguous: WidthChoice(report.AmbiguousWidth), Emoji: WidthChoice(report.EmojiWidth)},
		Letters: report.Letters}
}

// ProbeTerminal inspects the descriptors with the native POSIX capability probe.
func ProbeTerminal(inputFD, outputFD int32) (TerminalReport, error) {
	var out C.ArgandPosixTerminalReport
	err := check(C.argand_posix_terminal_probe(C.int(inputFD), C.int(outputFD), nil, &out))
	caps := out.capabilities
	return TerminalReport{
		InputTTY: bool(out.input_tty), OutputTTY: bool(out.output_tty), HostAvailable: bool(out.host_available),
		Interactive: bool(caps.interactive), UTF8: bool(caps.utf8), HalfBlocks: caps.glyphs&C.ARGAND_GLYPH_SET_HALF_BLOCKS != 0,
		Braille: caps.glyphs&C.ARGAND_GLYPH_SET_BRAILLE != 0, Pointer: bool(caps.pointer), BracketedPaste: bool(caps.bracketed_paste),
		ColorMode: uint32(caps.color), AmbiguousWidth: uint32(caps.width.ambiguous), EmojiWidth: uint32(caps.width.emoji),
		Extensions: bool(out.extensions), ColorReason: C.GoString(C.argand_color_reason_name(out.color_reason)), Letters: Letters(caps.letters),
	}, err
}
