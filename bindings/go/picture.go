package argand

/*
#include <argand/picture_view.h>
#include <argand/scene.h>
*/
import "C"

import (
	"math"
	"runtime"
	"sync"
	"unsafe"
)

// PictureFormat is the kind of file a picture was read from.
type PictureFormat uint32

const (
	PictureUnknown PictureFormat = C.ARGAND_PICTURE_UNKNOWN
	PicturePixels  PictureFormat = C.ARGAND_PICTURE_PIXELS
	PicturePNG     PictureFormat = C.ARGAND_PICTURE_PNG
	PictureJPEG    PictureFormat = C.ARGAND_PICTURE_JPEG
	PictureGIF     PictureFormat = C.ARGAND_PICTURE_GIF
	// PictureFrames is several still files played one after the other.
	PictureFrames PictureFormat = C.ARGAND_PICTURE_FRAMES
)

// PictureLimits bounds what a file may ask for. Zero members are stock: 16,384 pixels on a side, 40,000,000 in a frame,
// 10,000 frames, 1,000,000,000 pixels drawn by all frames and 64 MiB of decoded frames kept.
type PictureLimits struct {
	Side, Frames      uint32
	Pixels, AllPixels uint64
	CacheBytes        uint
}

// PictureReport is what a file says it is, filled in as far as it was read, also when it is refused. Reason says in one
// sentence why; after a success it is empty, or says what is missing from a damaged file that still shows.
type PictureReport struct {
	Format                PictureFormat
	Width, Height, Frames uint32
	Reason                string
}

// PictureFrame is one still file of a moving picture. A zero duration is 100 ms.
type PictureFrame struct {
	Bytes      []byte
	DurationUs uint64
}

// PictureInfo describes a picture that was read. Loops is zero for one that plays for ever.
type PictureInfo struct {
	ID                           uint64
	Format                       PictureFormat
	Width, Height, Frames, Loops uint32
	DurationUs                   uint64
	Transparent                  bool
}

// PictureFit says how a picture fills its box.
type PictureFit uint32

const (
	// PictureContain shows all of it, as large as fits.
	PictureContain PictureFit = C.ARGAND_PICTURE_CONTAIN
	// PictureCover fills the box and cuts what is over.
	PictureCover PictureFit = C.ARGAND_PICTURE_COVER
	// PictureStretch fills the box out of shape.
	PictureStretch PictureFit = C.ARGAND_PICTURE_STRETCH
	// PictureOwnSize has eight pixels to a column.
	PictureOwnSize PictureFit = C.ARGAND_PICTURE_NONE
)

// PictureCrop is a part of a picture in shares of its size. A zero width or height reaches the far edge.
type PictureCrop struct{ X, Y, Width, Height float64 }

// PictureLook is how a picture sits in its box; zero is whole, in the middle, opaque and smooth. AlignX and AlignY go
// from -1, left or top, to 1. Nearest keeps whole pixels when enlarged, for pixel art.
type PictureLook struct {
	Fit            PictureFit
	AlignX, AlignY float64
	Crop           PictureCrop
	Transparency   float64
	Nearest        bool
}

func (look PictureLook) native() C.ArgandPictureLook {
	return C.ArgandPictureLook{fit: C.ArgandPictureFit(look.Fit), align_x: C.double(look.AlignX), align_y: C.double(look.AlignY),
		crop: C.ArgandPictureCrop{x: C.double(look.Crop.X), y: C.double(look.Crop.Y), width: C.double(look.Crop.Width),
			height: C.double(look.Crop.Height)}, transparency: C.double(look.Transparency), nearest: C.bool(look.Nearest)}
}

func pictureLookFromNative(look C.ArgandPictureLook) PictureLook {
	return PictureLook{Fit: PictureFit(look.fit), AlignX: float64(look.align_x), AlignY: float64(look.align_y),
		Crop:         PictureCrop{float64(look.crop.x), float64(look.crop.y), float64(look.crop.width), float64(look.crop.height)},
		Transparency: float64(look.transparency), Nearest: bool(look.nearest)}
}

// Picture is a still or moving picture. Views and frames that show it hold it too, so it may be closed while it is on
// the screen. What shows the same picture shares it without a lock: use and close it, and run the trees that show it, from
// one goroutine at a time.
type Picture struct{ state *pictureState }

type pictureState struct {
	mu     sync.Mutex
	native *C.ArgandPicture
}

func pictureReport(report *C.ArgandPictureReport) PictureReport {
	return PictureReport{Format: PictureFormat(report.format), Width: uint32(report.width), Height: uint32(report.height),
		Frames: uint32(report.frames), Reason: C.GoString(&report.reason[0])}
}

func (limits *PictureLimits) native() *C.ArgandPictureLimits {
	if limits == nil {
		return nil
	}
	return &C.ArgandPictureLimits{side: C.uint32_t(limits.Side), frames: C.uint32_t(limits.Frames), pixels: C.uint64_t(limits.Pixels),
		all_pixels: C.uint64_t(limits.AllPixels), cache_bytes: C.size_t(limits.CacheBytes)}
}

func fileBytes(file []byte) C.ArgandByteView {
	return C.ArgandByteView{data: (*C.char)(unsafe.Pointer(unsafe.SliceData(file))), count: C.size_t(len(file))}
}

// SniffPicture names the kind of file that the first bytes are.
func SniffPicture(file []byte) PictureFormat {
	format := PictureFormat(C.argand_picture_sniff(fileBytes(file)))
	runtime.KeepAlive(file)
	return format
}

// DecodePicture reads a PNG, JPEG or GIF file. The report is there also when the file is refused. Nil limits are stock.
func DecodePicture(file []byte, limits *PictureLimits) (*Picture, PictureReport, error) {
	if err := ensureABI(); err != nil {
		return nil, PictureReport{}, err
	}
	var report C.ArgandPictureReport
	state := &pictureState{}
	err := check(C.argand_picture_decode(fileBytes(file), limits.native(), nil, &state.native, &report))
	runtime.KeepAlive(file)
	if err != nil {
		return nil, pictureReport(&report), err
	}
	return &Picture{state}, pictureReport(&report), nil
}

// DecodePictureFrames makes a moving picture of still files of one size. Zero loops play it for ever.
func DecodePictureFrames(frames []PictureFrame, loops uint32, limits *PictureLimits) (*Picture, PictureReport, error) {
	if err := ensureABI(); err != nil {
		return nil, PictureReport{}, err
	}
	var arena RawArena
	defer arena.close()
	native, err := nativeSlice[C.ArgandPictureFrame](&arena, len(frames))
	if err != nil {
		return nil, PictureReport{}, err
	}
	for index, frame := range frames {
		file, err := nativeSlice[byte](&arena, len(frame.Bytes))
		if err != nil {
			return nil, PictureReport{}, err
		}
		copy(file, frame.Bytes)
		native[index] = C.ArgandPictureFrame{bytes: fileBytes(file), duration_us: C.ArgandTimeUs(frame.DurationUs)}
	}
	var report C.ArgandPictureReport
	state := &pictureState{}
	if err := check(C.argand_picture_decode_frames(unsafe.SliceData(native), C.size_t(len(native)), C.uint32_t(loops), limits.native(),
		nil, &state.native, &report)); err != nil {
		return nil, pictureReport(&report), err
	}
	return &Picture{state}, pictureReport(&report), nil
}

// PictureFromPixels copies straight RGBA pixels into a still picture.
func PictureFromPixels(image ImageView) (*Picture, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var arena RawArena
	defer arena.close()
	native, err := image.native(&arena)
	if err != nil {
		return nil, err
	}
	state := &pictureState{}
	if err := check(C.argand_picture_from_pixels(&native, nil, &state.native)); err != nil {
		return nil, err
	}
	return &Picture{state}, nil
}

// lend gives the picture to a call. A nil picture is one that is closed.
func (picture *Picture) lend(call func(*C.ArgandPicture) C.ArgandResult) C.ArgandResult {
	if picture == nil || picture.state == nil {
		return C.ARGAND_RESULT_STALE_REFERENCE
	}
	picture.state.mu.Lock()
	defer picture.state.mu.Unlock()
	if picture.state.native == nil {
		return C.ARGAND_RESULT_STALE_REFERENCE
	}
	return call(picture.state.native)
}

func (picture *Picture) with(call func(*C.ArgandPicture) C.ArgandResult) error {
	return check(picture.lend(call))
}

// Close lets go of the picture. What shows it keeps it.
func (picture *Picture) Close() {
	if picture == nil || picture.state == nil {
		return
	}
	picture.state.mu.Lock()
	defer picture.state.mu.Unlock()
	C.argand_picture_release(picture.state.native)
	picture.state.native = nil
}

// Info describes the picture.
func (picture *Picture) Info() (PictureInfo, error) {
	var out PictureInfo
	err := picture.with(func(native *C.ArgandPicture) C.ArgandResult {
		info := C.argand_picture_info(native)
		out = PictureInfo{ID: uint64(info.id), Format: PictureFormat(info.format), Width: uint32(info.width), Height: uint32(info.height),
			Frames: uint32(info.frames), Loops: uint32(info.loops), DurationUs: uint64(info.duration_us), Transparent: bool(info.transparent)}
		return C.ARGAND_RESULT_OK
	})
	return out, err
}

// PlayAt is the frame shown elapsed after the start, played this way at speed (zero: 1), and how long until the next one;
// zero when none follows.
func (picture *Picture) PlayAt(play PicturePlay, speed float64, elapsed uint64) (frame uint32, remaining uint64, err error) {
	var shown C.uint32_t
	var left C.ArgandTimeUs
	err = picture.with(func(native *C.ArgandPicture) C.ArgandResult {
		return C.argand_picture_play(native, C.ArgandPicturePlay(play), C.double(speed), C.ArgandTimeUs(elapsed), &shown, &left)
	})
	return uint32(shown), uint64(left), err
}

// Pixels copies the straight RGBA pixels of one frame.
func (picture *Picture) Pixels(frame uint32) (ImageView, error) {
	var out ImageView
	err := picture.with(func(native *C.ArgandPicture) C.ArgandResult {
		var view C.ArgandImageView
		status := C.argand_picture_pixels(native, C.uint32_t(frame), &view)
		if status == C.ARGAND_RESULT_OK {
			out = ImageView{Pixels: colorsFrom(view.pixels, int(view.count)), Size: sizeFromNative(view.size), Stride: uint(view.stride)}
		}
		return status
	})
	return out, err
}

func colorsFrom(native *C.ArgandRgba, count int) []Color {
	colors := make([]Color, count)
	for index, color := range unsafe.Slice(native, count) {
		colors[index] = colorFromNative(color)
	}
	return colors
}

// PictureDraw asks for the pixels of Area, in output pixels from the top left of a box of Box cells, each of them Cell
// pixels large.
type PictureDraw struct {
	Frame     uint32
	Look      PictureLook
	Box, Cell Size
	Area      Rect
}

// Draw returns the pixels of a part of a box of cells, row by row. Where the picture does not reach they are clear.
func (picture *Picture) Draw(draw PictureDraw) (ImageView, error) {
	width, height := uint64(draw.Area.Size.Columns), uint64(draw.Area.Size.Rows)
	if height != 0 && width > math.MaxInt32/4/height {
		return ImageView{}, OutOfRange
	}
	out := make([]C.ArgandRgba, width*height)
	native := C.ArgandPictureDraw{frame: C.uint32_t(draw.Frame), look: draw.Look.native(), box: draw.Box.native(), cell: draw.Cell.native(),
		area: draw.Area.native()}
	err := picture.with(func(picture *C.ArgandPicture) C.ArgandResult {
		return C.argand_picture_draw(picture, &native, unsafe.SliceData(out), C.size_t(width), C.size_t(len(out)))
	})
	if err != nil {
		return ImageView{}, err
	}
	return ImageView{Pixels: colorsFrom(unsafe.SliceData(out), len(out)), Size: draw.Area.Size, Stride: uint(width)}, nil
}

// PictureCells is the size in cells of a picture at its own size or, with columns, the rows that keep its shape at that
// width. A zero cell is eight by sixteen pixels.
func PictureCells(width, height uint32, cell Size, columns uint32) Size {
	return sizeFromNative(C.argand_picture_cells(C.uint32_t(width), C.uint32_t(height), cell.native(), C.uint32_t(columns)))
}

// PicturePaint is what to paint of a picture and how. A zero Sampling is quadrants, and the tree's own glyph style comes
// first. Characters keeps it characters also where the terminal has pixels.
type PicturePaint struct {
	Frame      uint32
	Look       PictureLook
	Sampling   GlyphStyle
	Characters bool
}

func (paint PicturePaint) native() C.ArgandPicturePaint {
	return C.ArgandPicturePaint{frame: C.uint32_t(paint.Frame), look: paint.Look.native(), sampling: C.ArgandGlyphStyle(paint.Sampling),
		characters: C.bool(paint.Characters)}
}

// Picture paints a picture over bounds. Where it is clear, what is beneath stays.
func (context *Paint) Picture(bounds Rect, picture *Picture, options PicturePaint) error {
	if err := context.check(); err != nil {
		return err
	}
	native := options.native()
	return picture.with(func(picture *C.ArgandPicture) C.ArgandResult {
		return C.argand_paint_picture(context.native, bounds.native(), picture, &native)
	})
}

// Picture draws a picture over bounds.
func (surface Surface) Picture(bounds Rect, picture *Picture, options PicturePaint, owner uint64) error {
	return surface.withView(func(_ *RawArena, view *C.ArgandSurfaceView) error {
		native := options.native()
		return picture.with(func(picture *C.ArgandPicture) C.ArgandResult {
			return C.argand_surface_picture(view, bounds.native(), picture, &native, C.ArgandOwnerToken(owner))
		})
	})
}

// PicturePlay says how a moving picture plays.
type PicturePlay uint32

const (
	// PicturePlayAsFile plays as often as the file says.
	PicturePlayAsFile  PicturePlay = C.ARGAND_PICTURE_PLAY_AS_FILE
	PicturePlayForever PicturePlay = C.ARGAND_PICTURE_PLAY_FOREVER
	PicturePlayOnce    PicturePlay = C.ARGAND_PICTURE_PLAY_ONCE
	// PicturePlayStill shows Paint.Frame and does not move.
	PicturePlayStill PicturePlay = C.ARGAND_PICTURE_PLAY_STILL
)

// PictureViewOptions configures a mounted picture. A nil Picture shows nothing but the background. A zero Preferred is
// the picture's own size; with one side given, the other keeps its shape. A zero Speed is 1.
type PictureViewOptions struct {
	Picture    *Picture
	Paint      PicturePaint
	Background Color
	Play       PicturePlay
	Speed      float64
	StartUs    uint64
	Preferred  Size
}

func (options PictureViewOptions) with(call func(*C.ArgandPictureViewOptions) C.ArgandResult) C.ArgandResult {
	native := C.ArgandPictureViewOptions{paint: options.Paint.native(), background: options.Background.native(),
		play: C.ArgandPicturePlay(options.Play), speed: C.double(options.Speed), start_us: C.ArgandTimeUs(options.StartUs),
		preferred: options.Preferred.native()}
	if options.Picture == nil {
		return call(&native)
	}
	return options.Picture.lend(func(picture *C.ArgandPicture) C.ArgandResult {
		native.picture = picture
		return call(&native)
	})
}

// MountPicture mounts a picture as a component. It holds the picture, and wakes the tree when a moving one changes.
func (tree *Tree) MountPicture(parent Node, mount MountOptions, options PictureViewOptions) (Node, error) {
	return tree.mountNative(parent, func(native *C.ArgandTree, parent C.ArgandNodeId, out *C.ArgandNodeId) C.ArgandResult {
		return options.with(func(view *C.ArgandPictureViewOptions) C.ArgandResult {
			return C.argand_picture_view_mount(native, parent, mount.native(), view, out)
		})
	})
}

// SetPicture replaces the options of a mounted picture.
func (tree *Tree) SetPicture(node Node, options PictureViewOptions) error {
	return tree.callNode(node, func(native *C.ArgandTree, id C.ArgandNodeId) C.ArgandResult {
		return options.with(func(view *C.ArgandPictureViewOptions) C.ArgandResult {
			return C.argand_picture_view_set(native, id, view)
		})
	})
}

// SetCellPixels tells the tree how many pixels a cell has where it is shown, so that pictures keep their shape. Zero is
// unknown, which counts as eight by sixteen.
func (tree *Tree) SetCellPixels(cell Size) error {
	state, err := tree.acquire()
	if err != nil {
		return err
	}
	defer state.release()
	return state.finish(C.argand_tree_set_cell_pixels(state.native, cell.native()))
}

// CellPixels is what SetCellPixels said last.
func (tree *Tree) CellPixels() (Size, error) {
	state, err := tree.acquire()
	if err != nil {
		return Size{}, err
	}
	defer state.release()
	return sizeFromNative(C.argand_tree_cell_pixels(state.native)), nil
}

// SetCellPixels is Tree.SetCellPixels for the scene's tree.
func (scene *Scene) SetCellPixels(cell Size) error {
	return scene.call(func(native *C.ArgandScene) C.ArgandResult {
		return C.argand_tree_set_cell_pixels(C.argand_scene_tree(native), cell.native())
	})
}

// PicturePlace is the part of a picture that a cell shows. Ground is what is seen through it, clear where it is opaque.
// The caller owns Picture and closes it.
type PicturePlace struct {
	Picture   *Picture
	Frame     uint32
	Look      PictureLook
	Box, Cell Size
	Tile      Point
	Ground    Color
}

func pictureOf(frame *C.ArgandFrame, at Point) (PicturePlace, bool) {
	var out C.ArgandPicturePlace
	if !bool(C.argand_frame_picture(frame, at.native(), &out)) {
		return PicturePlace{}, false
	}
	return PicturePlace{Picture: &Picture{&pictureState{native: C.argand_picture_retain(out.picture)}}, Frame: uint32(out.frame),
		Look: pictureLookFromNative(out.look), Box: sizeFromNative(out.box), Cell: sizeFromNative(out.cell),
		Tile: pointFromNative(out.tile), Ground: colorFromNative(out.ground)}, true
}

// Picture is the picture a cell is a part of; false for a cell that shows none. A host of its own that has pixels puts
// them there in place of the character.
func (frame Frame) Picture(at Point) (PicturePlace, bool, error) {
	native, release, err := frame.borrow()
	if err != nil {
		return PicturePlace{}, false, err
	}
	defer release()
	place, shown := pictureOf(native, at)
	return place, shown, nil
}

// Copy is a frame of its own that stays when this one changes, with its links and its pictures.
func (frame Frame) Copy() (*OffscreenFrame, error) {
	native, release, err := frame.borrow()
	if err != nil {
		return nil, err
	}
	defer release()
	state := &offscreenState{}
	if err := check(C.argand_frame_copy(nil, native, &state.native)); err != nil {
		return nil, err
	}
	return &OffscreenFrame{state: state}, nil
}
