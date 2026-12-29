package argand

import (
	"bytes"
	"encoding/base64"
	"errors"
	"fmt"
	"image"
	"image/color"
	"image/gif"
	"image/jpeg"
	"image/png"
	"io"
	"strings"
	"testing"
)

// After tests/consumer/picture.c, picture_view.c and present_pictures.c. The files are written by Go's own encoders.

var (
	pictureRed   = Color{Red: 255, Alpha: 255}
	pictureBlue  = Color{Blue: 255, Alpha: 255}
	pictureGreen = Color{Green: 255, Alpha: 255}
)

func pngFile(t *testing.T, width, height int, at func(x, y int) Color) []byte {
	t.Helper()
	pixels := image.NewNRGBA(image.Rect(0, 0, width, height))
	for y := range height {
		for x := range width {
			c := at(x, y)
			pixels.SetNRGBA(x, y, color.NRGBA{R: c.Red, G: c.Green, B: c.Blue, A: c.Alpha})
		}
	}
	var file bytes.Buffer
	mustOK(t, png.Encode(&file, pixels))
	return file.Bytes()
}

func plainPNG(t *testing.T, width, height int, c Color) []byte {
	return pngFile(t, width, height, func(int, int) Color { return c })
}

func decoded(t *testing.T, file []byte) *Picture {
	t.Helper()
	picture, report, err := DecodePicture(file, nil)
	if err != nil {
		t.Fatalf("%v: %s", err, report.Reason)
	}
	t.Cleanup(picture.Close)
	return picture
}

func TestPictureFiles(t *testing.T) {
	file := pngFile(t, 3, 2, func(x, y int) Color {
		return Color{Red: uint8(x * 100), Green: uint8(y * 200), Blue: 7, Alpha: uint8(255 - x)}
	})
	if kind := SniffPicture(file); kind != PicturePNG {
		t.Fatalf("sniffed %d", kind)
	}
	picture, report, err := DecodePicture(file, nil)
	mustOK(t, err)
	defer picture.Close()
	if report != (PictureReport{Format: PicturePNG, Width: 3, Height: 2, Frames: 1}) {
		t.Fatalf("report = %+v", report)
	}
	info, err := picture.Info()
	if info = must(t, info, err); info.ID == 0 || info.Width != 3 || info.Height != 2 || info.Frames != 1 || !info.Transparent || info.DurationUs != 0 {
		t.Fatalf("info = %+v", info)
	}
	pixels, err := picture.Pixels(0)
	pixels = must(t, pixels, err)
	if pixels.Size != (Size{Columns: 3, Rows: 2}) || pixels.Pixels[pixels.Stride+2] != (Color{Red: 200, Green: 200, Blue: 7, Alpha: 253}) {
		t.Fatalf("pixels = %+v", pixels)
	}
	if _, err := picture.Pixels(1); !errors.Is(err, OutOfRange) && !errors.Is(err, InvalidArgument) {
		t.Fatalf("a frame that is not there = %v", err)
	}

	var photo bytes.Buffer
	gray := image.NewGray(image.Rect(0, 0, 40, 24))
	for index := range gray.Pix {
		gray.Pix[index] = 128
	}
	mustOK(t, jpeg.Encode(&photo, gray, nil))
	shot, err := decoded(t, photo.Bytes()).Info()
	if shot = must(t, shot, err); shot.Format != PictureJPEG || shot.Width != 40 || shot.Height != 24 || shot.Transparent {
		t.Fatalf("photo = %+v", shot)
	}
}

func TestPictureRefusals(t *testing.T) {
	file := plainPNG(t, 30, 20, pictureRed)
	for name, check := range map[string]struct {
		file   []byte
		limits *PictureLimits
		want   error
	}{
		"nothing":     {nil, nil, InvalidArgument},
		"text":        {[]byte("not a picture at all"), nil, InvalidArgument},
		"cut":         {file[:20], nil, InvalidArgument},
		"too wide":    {file, &PictureLimits{Side: 29}, OutOfRange},
		"too many px": {file, &PictureLimits{Pixels: 599}, OutOfRange},
	} {
		picture, report, err := DecodePicture(check.file, check.limits)
		if picture != nil || !errors.Is(err, check.want) || report.Reason == "" {
			t.Fatalf("%s: %v %v %+v", name, picture, err, report)
		}
	}
	if picture, _, err := DecodePictureFrames(nil, 0, nil); picture != nil || err == nil {
		t.Fatal("a film of nothing")
	}
	if picture, report, err := DecodePictureFrames([]PictureFrame{{Bytes: file}, {Bytes: plainPNG(t, 30, 21, pictureRed)}}, 0, nil); picture != nil ||
		err == nil || report.Reason == "" {
		t.Fatalf("frames of two sizes: %v %+v", err, report)
	}
	if picture, err := PictureFromPixels(ImageView{Pixels: make([]Color, 3), Size: Size{Columns: 2, Rows: 2}, Stride: 2}); picture != nil || err == nil {
		t.Fatal("too few pixels")
	}
	for _, closed := range []*Picture{nil, {}, func() *Picture { p := decoded(t, file); p.Close(); p.Close(); return p }()} {
		if _, err := closed.Info(); !errors.Is(err, StaleReference) {
			t.Fatalf("closed = %v", err)
		}
		if _, err := closed.Draw(PictureDraw{Box: Size{1, 1}, Cell: Size{1, 1}, Area: Rect{Size: Size{1, 1}}}); !errors.Is(err, StaleReference) {
			t.Fatalf("closed drawn = %v", err)
		}
	}
	picture := decoded(t, file)
	for _, look := range []PictureLook{{Fit: 9}, {AlignX: 1.5}, {Transparency: 2}, {Crop: PictureCrop{X: 1}}} {
		if _, err := picture.Draw(PictureDraw{Look: look, Box: Size{2, 1}, Cell: Size{8, 16}, Area: Rect{Size: Size{16, 16}}}); err == nil {
			t.Fatalf("taken: %+v", look)
		}
	}
	if nothing, err := picture.Draw(PictureDraw{Box: Size{2, 1}, Cell: Size{8, 16}}); err != nil || len(nothing.Pixels) != 0 {
		t.Fatalf("no area is no pixels: %v %v", nothing, err)
	}
	if _, err := picture.Draw(PictureDraw{Box: Size{2, 1}, Cell: Size{8, 16}, Area: Rect{Size: Size{1 << 31, 1 << 31}}}); !errors.Is(err, OutOfRange) {
		t.Fatal("an area without end")
	}
}

func TestPictureDrawnAndPlayed(t *testing.T) {
	picture := decoded(t, pngFile(t, 2, 1, func(x, _ int) Color { return []Color{pictureRed, pictureBlue}[x] }))
	drawn, err := picture.Draw(PictureDraw{Look: PictureLook{Fit: PictureStretch, Nearest: true}, Box: Size{2, 1}, Cell: Size{4, 8},
		Area: Rect{Origin: Point{X: 3}, Size: Size{2, 8}}})
	drawn = must(t, drawn, err)
	if len(drawn.Pixels) != 16 || drawn.Pixels[14] != pictureRed || drawn.Pixels[15] != pictureBlue {
		t.Fatalf("drawn = %+v", drawn)
	}
	if size := PictureCells(160, 160, Size{}, 0); size != (Size{Columns: 20, Rows: 10}) {
		t.Fatalf("cells = %+v", size)
	}
	if size := PictureCells(160, 160, Size{Columns: 10, Rows: 10}, 6); size != (Size{Columns: 6, Rows: 6}) {
		t.Fatalf("square cells = %+v", size)
	}

	var file bytes.Buffer
	palette := color.Palette{color.NRGBA{R: 255, A: 255}, color.NRGBA{B: 255, A: 255}}
	still := func(index uint8) *image.Paletted {
		out := image.NewPaletted(image.Rect(0, 0, 4, 4), palette)
		for at := range out.Pix {
			out.Pix[at] = index
		}
		return out
	}
	mustOK(t, gif.EncodeAll(&file, &gif.GIF{Image: []*image.Paletted{still(0), still(1)}, Delay: []int{20, 30}, LoopCount: -1}))
	film := decoded(t, file.Bytes())
	info, err := film.Info()
	if info = must(t, info, err); info.Format != PictureGIF || info.Frames != 2 || info.Loops != 1 || info.DurationUs != 500000 {
		t.Fatalf("film = %+v", info)
	}
	for _, check := range []struct {
		play      PicturePlay
		speed     float64
		at        uint64
		frame     uint32
		remaining uint64
	}{{PicturePlayAsFile, 0, 50000, 0, 150000}, {PicturePlayAsFile, 0, 900000, 1, 0}, {PicturePlayForever, 0, 600000, 0, 100000}, {PicturePlayForever, 2, 100000, 1, 150000}} {
		frame, remaining, err := film.PlayAt(check.play, check.speed, check.at)
		if err != nil || frame != check.frame || remaining != check.remaining {
			t.Fatalf("%+v = %d %d %v", check, frame, remaining, err)
		}
	}
	if _, _, err := film.PlayAt(99, 0, 0); err == nil {
		t.Fatal("a way to play that there is not")
	}
	frames, report, err := DecodePictureFrames([]PictureFrame{{Bytes: plainPNG(t, 4, 4, pictureRed)}, {plainPNG(t, 4, 4, pictureGreen), 40000}}, 3, nil)
	if err != nil {
		t.Fatalf("%v: %s", err, report.Reason)
	}
	defer frames.Close()
	info, err = frames.Info()
	if info = must(t, info, err); info.Format != PictureFrames || info.Loops != 3 || info.DurationUs != 140000 {
		t.Fatalf("frames = %+v", info)
	}
	second, err := frames.Pixels(1)
	if second = must(t, second, err); second.Pixels[0] != pictureGreen {
		t.Fatalf("second = %+v", second.Pixels[0])
	}
}

// poster paints a picture that it was given.
type poster struct {
	ComponentBase
	picture *Picture
	paint   PicturePaint
	err     error
}

func (p *poster) Paint(paint *Paint, size Size) error {
	p.err = paint.Picture(Rect{Size: size}, p.picture, p.paint)
	return nil
}

func TestPicturesOnTheScreen(t *testing.T) {
	picture := decoded(t, pngFile(t, 32, 32, func(x, _ int) Color {
		if x < 16 {
			return pictureRed
		}
		return pictureBlue
	}))
	tree, err := NewTree()
	mustOK(t, err)
	t.Cleanup(func() { _ = tree.Close() })
	mustOK(t, tree.SetCellPixels(Size{Columns: 10, Rows: 20}))
	cell, err := tree.CellPixels()
	if cell = must(t, cell, err); cell != (Size{Columns: 10, Rows: 20}) {
		t.Fatalf("cell = %+v", cell)
	}
	if err := tree.SetCellPixels(Size{Columns: 10}); err == nil {
		t.Fatal("half a cell")
	}
	options := PictureViewOptions{Picture: picture, Preferred: Size{Columns: 8}}
	node, err := tree.MountPicture(Node{}, MountOptions{Enabled: true}, options)
	mustOK(t, err)
	picture.Close() // The tree holds it.
	mustOK(t, tree.Tick(1, MotionFull))
	mustOK(t, tree.Publish(Size{Columns: 8, Rows: 4}))
	frame, err := tree.Frame()
	mustOK(t, err)
	place, shown, err := frame.Picture(Point{X: 6, Y: 2})
	if err != nil || !shown || place.Tile != (Point{X: 6, Y: 2}) || place.Box != (Size{Columns: 8, Rows: 4}) || place.Cell != cell || place.Ground.Alpha != 0 {
		t.Fatalf("place = %+v %v %v", place, shown, err)
	}
	pixels, err := place.Picture.Draw(PictureDraw{Frame: place.Frame, Look: place.Look, Box: place.Box, Cell: place.Cell,
		Area: Rect{Origin: Point{X: 60, Y: 40}, Size: cell}})
	place.Picture.Close()
	if pixels = must(t, pixels, err); pixels.Pixels[0] != pictureBlue {
		t.Fatalf("pixel = %+v", pixels.Pixels[0])
	}
	copied, err := frame.Copy()
	mustOK(t, err)
	defer copied.Close()

	if err := tree.SetPicture(node, options); !errors.Is(err, StaleReference) {
		t.Fatalf("a closed picture = %v", err)
	}
	if err := tree.SetPicture(node, PictureViewOptions{Speed: -1}); err == nil {
		t.Fatal("backwards")
	}
	mustOK(t, tree.SetPicture(node, PictureViewOptions{Background: pictureGreen}))
	mustOK(t, tree.Tick(2, MotionFull))
	mustOK(t, tree.Publish(Size{Columns: 8, Rows: 4}))
	frame, err = tree.Frame()
	mustOK(t, err)
	if _, shown, err := frame.Picture(Point{X: 6, Y: 2}); err != nil || shown {
		t.Fatalf("still there: %v %v", shown, err)
	}
	green, err := frame.Cell(Point{X: 6, Y: 2})
	if green = must(t, green, err); green.Style.Background != pictureGreen {
		t.Fatalf("background = %+v", green.Style)
	}
	if place, shown, err = copied.Frame().Picture(Point{X: 1}); err != nil || !shown {
		t.Fatalf("the copy lost it: %v %v", shown, err)
	}
	place.Picture.Close()
}

func TestPicturePaintedByAComponent(t *testing.T) {
	picture := decoded(t, plainPNG(t, 16, 16, pictureBlue))
	tree, err := NewTree()
	mustOK(t, err)
	t.Cleanup(func() { _ = tree.Close() })
	painter := &poster{picture: picture}
	_, err = tree.Mount(Node{}, MountOptions{Enabled: true}, painter)
	mustOK(t, err)
	size := Size{Columns: 4, Rows: 2}
	publish := func() Frame {
		t.Helper()
		mustOK(t, tree.Publish(size))
		frame, err := tree.Frame()
		return must(t, frame, err)
	}
	place, shown, err := publish().Picture(Point{X: 3, Y: 1})
	if err != nil || painter.err != nil || !shown {
		t.Fatalf("painted: %v %v %v", err, painter.err, shown)
	}
	place.Picture.Close()

	canvas, err := NewOffscreenFrame(size)
	mustOK(t, err)
	defer canvas.Close()
	surface, err := canvas.Surface()
	mustOK(t, err)
	mustOK(t, surface.Picture(Rect{Size: size}, picture, PicturePaint{Characters: true, Sampling: GlyphsHalfBlock}, 7))
	drawn, err := canvas.Frame().Cell(Point{X: 1, Y: 1})
	if drawn = must(t, drawn, err); drawn.Owner != 7 || drawn.Style.Background != pictureBlue && drawn.Style.Foreground != pictureBlue {
		t.Fatalf("drawn = %+v", drawn)
	}
	if _, shown, _ := canvas.Frame().Picture(Point{X: 1, Y: 1}); shown {
		t.Fatal("characters were asked for")
	}
	if err := surface.Picture(Rect{Size: size}, picture, PicturePaint{Frame: 4}, 7); err == nil {
		t.Fatal("a frame that is not there")
	}
	if err := surface.Picture(Rect{Size: size}, nil, PicturePaint{}, 7); !errors.Is(err, StaleReference) {
		t.Fatalf("no picture = %v", err)
	}
}

func TestPictureWays(t *testing.T) {
	for way, name := range map[PictureWay]string{PicturesCharacters: "characters", PicturesAsk: "ask", PicturesKitty: "kitty", PicturesITerm: "iterm", PicturesSixel: "sixel"} {
		if found, err := ParsePictureWay(name); err != nil || found != way || way.String() != name {
			t.Fatalf("%s = %d %v, %s", name, found, err, way)
		}
	}
	for _, name := range []string{"", "Kitty", "crayons", "kitty\x00x"} {
		if _, err := ParsePictureWay(name); err == nil {
			t.Fatalf("taken: %q", name)
		}
	}
	if PictureWay(77).String() != "unknown" {
		t.Fatal("a way without a name has one")
	}
}

func TestANSIDiffSendsPictures(t *testing.T) {
	picture := decoded(t, plainPNG(t, 32, 32, pictureRed))
	canvas, err := NewOffscreenFrame(Size{Columns: 6, Rows: 4})
	mustOK(t, err)
	defer canvas.Close()
	surface, err := canvas.Surface()
	mustOK(t, err)
	mustOK(t, surface.Picture(Rect{Size: Size{Columns: 4, Rows: 2}}, picture, PicturePaint{}, 0))
	cell := Size{Columns: 8, Rows: 16}
	for way, start := range map[PictureWay]string{PicturesKitty: "\x1b_G", PicturesITerm: "\x1b]1337;", PicturesSixel: "\x1bP", PicturesCharacters: ""} {
		options := ANSIOptions{Matte: Color{Alpha: 255}, Capabilities: TerminalCapabilities{Color: TerminalTruecolor, Interactive: true, UTF8: true,
			HalfBlocks: true, Pictures: TerminalPictures{Way: way, Cell: cell}}}
		diff, err := NewANSIDiff()
		mustOK(t, err)
		var sent bytes.Buffer
		mustOK(t, diff.Present(canvas.Frame(), &sent, options, true))
		for turn := 0; diff.Pending(); turn++ {
			if turn == 100 {
				t.Fatalf("%v never ends", way)
			}
			mustOK(t, diff.Present(canvas.Frame(), &sent, options, true))
		}
		stats := diff.Stats()
		if stats.PictureWay != way || strings.Contains(sent.String(), "\x1b_G") != (way == PicturesKitty) || !strings.Contains(sent.String(), start) ||
			(way == PicturesCharacters) != (stats.Pictures == 0) || stats.Bytes != uint64(sent.Len()) {
			t.Fatalf("%v: %+v, %q", way, stats, sent.String()[:min(sent.Len(), 200)])
		}
		sent.Reset()
		mustOK(t, diff.Present(canvas.Frame(), &sent, options, true))
		if sent.Len() != 0 {
			t.Fatalf("%v: an unchanged frame wrote %q", way, sent.String())
		}
		mustOK(t, diff.DropPictures(&sent, options))
		if strings.Contains(sent.String(), "a=d") != (way == PicturesKitty) {
			t.Fatalf("%v: taken back with %q", way, sent.String())
		}
		mustOK(t, diff.Invalidate())
		if err := diff.Present(canvas.Frame(), brokenWriter{io.ErrClosedPipe}, options, false); !errors.Is(err, io.ErrClosedPipe) {
			t.Fatalf("a broken line = %v", err)
		}
		if err := diff.Present(canvas.Frame(), nil, options, false); !errors.Is(err, InvalidArgument) {
			t.Fatalf("no writer = %v", err)
		}
		if err := diff.SetTolerance(200); err == nil {
			t.Fatal("any color at all")
		}
		mustOK(t, diff.SetTolerance(1))
		diff.Close()
		diff.Close()
		if err := diff.Present(canvas.Frame(), &sent, options, true); !errors.Is(err, StaleReference) || diff.Pending() || diff.Stats() != (ANSIDiffStats{}) {
			t.Fatalf("closed = %v", err)
		}
	}
	diff, err := NewANSIDiff()
	mustOK(t, err)
	defer diff.Close()
	bad := ANSIOptions{Matte: Color{Alpha: 255}, Capabilities: TerminalCapabilities{Color: TerminalTruecolor, Interactive: true, UTF8: true,
		Pictures: TerminalPictures{Way: 77}}}
	if err := diff.Present(canvas.Frame(), io.Discard, bad, true); err == nil {
		t.Fatal("a way that there is not")
	}
}

func TestSceneFramesCarryPictures(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.SetCellPixels(Size{Columns: 8, Rows: 16}))
	mustOK(t, scene.Command(`{"op":"image","id":"blue","base64":"`+base64.StdEncoding.EncodeToString(plainPNG(t, 16, 16, pictureBlue))+`"}`))
	mustOK(t, scene.Command(`{"op":"image-view","id":"view","image":"blue"}`))
	mustOK(t, scene.Advance(1000, MotionFull))
	frame, err := scene.Render(Size{Columns: 4, Rows: 2})
	mustOK(t, err)
	place, shown, err := frame.Frame().Picture(Point{X: 1})
	if err != nil || !shown {
		t.Fatalf("scene: %v %v", shown, err)
	}
	place.Picture.Close()
	// Laid into a larger frame, it brings its pictures along.
	screen, err := NewOffscreenFrame(Size{Columns: 10, Rows: 6})
	mustOK(t, err)
	defer screen.Close()
	surface, err := screen.Surface()
	mustOK(t, err)
	mustOK(t, surface.Compose([]SurfaceLayer{{Source: frame.Frame(), Region: Rect{Size: Size{Columns: 4, Rows: 2}}, Position: Point{X: 3, Y: 2}, Opacity: 1}}))
	place, shown, err = screen.Frame().Picture(Point{X: 4, Y: 2})
	if err != nil || !shown || place.Tile != (Point{X: 1}) {
		t.Fatalf("composed: %+v %v %v", place, shown, err)
	}
	place.Picture.Close()
	diff, err := NewANSIDiff()
	mustOK(t, err)
	defer diff.Close()
	var sent bytes.Buffer
	options := ANSIOptions{Matte: Color{Alpha: 255}, Capabilities: TerminalCapabilities{Color: TerminalTruecolor, Interactive: true, UTF8: true,
		Pictures: TerminalPictures{Way: PicturesKitty}}}
	mustOK(t, diff.Present(frame.Frame(), &sent, options, true))
	if diff.Stats().PictureWay != PicturesKitty || !strings.Contains(sent.String(), "\x1b_G") {
		t.Fatalf("sent %q", sent.String())
	}
	_, err = scene.Render(Size{Columns: 4, Rows: 2})
	mustOK(t, err)
	if err := diff.Present(frame.Frame(), &sent, options, true); !errors.Is(err, StaleReference) {
		t.Fatalf("an old frame = %v", err)
	}
	if _, _, err := frame.Frame().Picture(Point{}); !errors.Is(err, StaleReference) {
		t.Fatalf("an old frame's picture = %v", err)
	}
	if err := surface.Compose([]SurfaceLayer{{Source: frame.Frame(), Region: Rect{Size: Size{Columns: 4, Rows: 2}}, Opacity: 1}}); !errors.Is(err, StaleReference) {
		t.Fatalf("an old frame composed = %v", err)
	}
	mustOK(t, scene.Advance(2000, MotionFull)) // Nothing above keeps hold of the scene.
}

func TestTerminalIsAskedAboutPictures(t *testing.T) {
	decoder, err := NewInputDecoder(nil)
	mustOK(t, err)
	defer decoder.Close()
	var asked bytes.Buffer
	pictures := TerminalPictures{StepPixels: 1234}
	if answer, err := decoder.PicturesAnswered(&asked, 0, &pictures); err != nil || answer != TerminalUnasked {
		t.Fatalf("unasked = %v %v", answer, err)
	}
	mustOK(t, decoder.AskPictures(&asked, 0))
	if !strings.Contains(asked.String(), "\x1b[c") {
		t.Fatalf("asked %q", asked.String())
	}
	say := func(bytes string) {
		t.Helper()
		for rest := []byte(bytes); len(rest) > 0; {
			read, err := decoder.Read(rest, 1000)
			mustOK(t, err)
			if read.Status == InputReady {
				t.Fatalf("an answer became an event: %+v", read.Input)
			}
			rest = rest[read.Consumed:]
		}
	}
	say("\x1b[6;20;10t\x1b[?62;4c")
	answer, err := decoder.PicturesAnswered(&asked, 1000, &pictures)
	for turn := 0; err == nil && answer == TerminalWaiting && turn < 4; turn++ {
		say("\x1b[?62;4c")
		answer, err = decoder.PicturesAnswered(&asked, 2000, &pictures)
	}
	if err != nil || answer != TerminalAnswered || pictures.Way != PicturesSixel || pictures.Cell != (Size{Columns: 10, Rows: 20}) || pictures.StepPixels != 1234 {
		t.Fatalf("answer = %v %v %+v", answer, err, pictures)
	}
	if err := decoder.AskPictures(nil, 0); !errors.Is(err, InvalidArgument) {
		t.Fatalf("nowhere to ask = %v", err)
	}
	if err := decoder.AskPictures(brokenWriter{io.ErrClosedPipe}, 0); !errors.Is(err, io.ErrClosedPipe) {
		t.Fatalf("a broken line = %v", err)
	}
	if _, err := decoder.PicturesAnswered(&asked, 0, nil); !errors.Is(err, InvalidArgument) {
		t.Fatal("nowhere to answer")
	}
}

func ExampleDecodePicture() {
	var file bytes.Buffer
	_ = png.Encode(&file, image.NewNRGBA(image.Rect(0, 0, 160, 80)))
	picture, _, err := DecodePicture(file.Bytes(), nil)
	if err != nil {
		return
	}
	defer picture.Close()
	info, _ := picture.Info()
	fmt.Println(PictureCells(info.Width, info.Height, Size{}, 0))
	// Output: {20 5}
}
