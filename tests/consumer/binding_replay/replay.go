package main

import (
	"errors"
	"fmt"

	"github.com/arf-io/argand/bindings/go"
)

var ink = argand.Style{
	Foreground: argand.Color{Red: 230, Green: 240, Blue: 255, Alpha: 255},
	Background: argand.Color{Red: 16, Green: 24, Blue: 32, Alpha: 255},
}

const payload = "x\x00é"

var paintRefusal = errors.New("fixture paint refusal")

type meter struct {
	argand.ComponentBase
	level, keys, updates, disposals int
	elapsed                         uint64
	failPaint                       bool
}

func (*meter) Measure(*argand.Measure, argand.Constraints) (argand.Size, error) {
	return argand.Size{Columns: 5, Rows: 1}, nil
}

func (m *meter) Update(info argand.UpdateInfo) (argand.UpdateReply, error) {
	m.updates++
	m.elapsed = info.Elapsed
	return argand.UpdateReply{
		Invalidate: argand.InvalidatePaint,
		Next:       argand.Deadline{Scheduled: m.updates == 1, At: info.Now + 250},
	}, nil
}

func (m *meter) Paint(paint *argand.Paint, _ argand.Size) error {
	if m.failPaint {
		return paintRefusal
	}
	if err := paint.Glyph(argand.Point{}, fmt.Sprint(m.level), 1, ink); err != nil {
		return err
	}
	return paint.Glyph(argand.Point{X: 1}, "界", 2, ink)
}

func (m *meter) Event(event *argand.Event) error {
	if event.Kind() != argand.KeyEvent {
		return nil
	}
	key, err := event.Key()
	if err != nil || key.Code != '+' {
		return err
	}
	m.keys++
	m.level++
	mustOK(event.Consume())
	mustOK(event.Invalidate(argand.InvalidatePaint))
	return event.Emit(41, payload)
}

func (m *meter) Dispose() error {
	m.disposals++
	return nil
}

func mustOK(err error) {
	if err != nil {
		panic(err)
	}
}

func must[T any](value T, err error) T {
	mustOK(err)
	return value
}

func require(test bool, reason string) {
	if !test {
		panic(reason)
	}
}

func bit(test bool) int {
	if test {
		return 1
	}
	return 0
}

func recordFrame(tree *argand.Tree, stage string) {
	frame := must(tree.Frame())
	size := must(frame.Size())
	label := must(frame.Cell(argand.Point{X: 2}))
	meter := must(frame.Cell(argand.Point{X: 2, Y: 1}))
	level := must(frame.Cell(argand.Point{Y: 1}))
	fmt.Println(stage, size.Columns, size.Rows, label.Lead.X, label.Lead.Y, label.Columns, label.Glyph,
		meter.Lead.X, meter.Lead.Y, meter.Columns, meter.Glyph, level.Glyph)
}

func replay(tree *argand.Tree, m *meter) {
	passive := argand.MountOptions{Enabled: true}
	options := argand.MountOptions{Enabled: true, Focusable: true, HitTestable: true}
	parent := must(tree.MountBox(argand.Node{}, passive, argand.Box{Kind: argand.BoxColumn}))
	must(tree.MountLabel(parent, passive, "A👩‍💻", ink))
	node := must(tree.Mount(parent, options, m))
	mustOK(tree.Tick(1000, argand.MotionFull))
	mustOK(tree.Publish(argand.Size{Columns: 7, Rows: 3}))
	recordFrame(tree, "initial")
	deadline := must(tree.NextUpdate())
	require(deadline.Scheduled, "expected first deadline")
	mustOK(tree.SetFocus(node))

	key := argand.KeyInput{Code: '+', State: argand.KeyPress}
	input := argand.Input{Kind: argand.KeyEvent, Key: key, Text: "!"}
	policy := argand.DispatchPolicy{Reserved: []argand.KeyChord{{Code: '+'}}}
	reserved := must(tree.Dispatch(1000, input, policy))
	_, queued, err := tree.PeekIntent()
	mustOK(err)
	require(m.keys == 0 && !queued, "reserved key reached callback")
	input.Text = ""
	delivery := must(tree.Dispatch(1000, input, argand.DispatchPolicy{}))
	intent, queued, err := tree.PeekIntent()
	mustOK(err)
	require(queued && intent.Source == node && intent.Payload == payload, "wrong intent")
	fmt.Println("event", bit(reserved.Reserved), bit(reserved.Consumed), bit(reserved.TextDelivered),
		bit(delivery.Target == node), bit(delivery.Consumed), bit(delivery.TextDelivered),
		m.keys, intent.Kind, len(intent.Payload))
	mustOK(tree.PopIntent())
	_, queued, err = tree.PeekIntent()
	mustOK(err)
	require(!queued, "intent pop did not empty the queue")

	mustOK(tree.Tick(1250, argand.MotionFull))
	fmt.Println("clock", deadline.At, m.updates, m.elapsed)
	m.failPaint = true
	size := argand.Size{Columns: 5, Rows: 2}
	failure := tree.Publish(size)
	var call *argand.CallError
	require(errors.As(failure, &call), "failed paint did not report a callback error")
	require(len(call.Callbacks) == 1 && errors.Is(call.Callbacks[0].Cause, paintRefusal), "paint cause lost")
	code, ok := call.Native.(argand.Result)
	require(ok, "paint result lost")
	fmt.Println("failure", int32(code))
	recordFrame(tree, "held")
	m.failPaint = false
	mustOK(tree.Publish(size))
	recordFrame(tree, "updated")
	mustOK(tree.Remove(node))
	for range 512 {
		next := must(tree.Mount(parent, options, m))
		require(next != node, "stale node identity reused")
		mustOK(tree.Remove(next))
	}
	must(tree.Mount(parent, options, m))
}

func sampleAnimation() {
	tween := argand.Tween{
		From: -3.25, To: 8.5, DurationUs: 1000, DelayUs: 100,
		Easing: argand.Sine, Repeat: argand.PingPong,
	}
	for _, elapsed := range []uint64{0, 100, 433, 1100, 1433, 2100} {
		sample := must(argand.SampleTween(tween, elapsed))
		fmt.Printf("sample %d %.17g %.17g %d %d %d\n", elapsed, sample.Value, sample.Progress,
			sample.Iteration, sample.Phase, sample.Direction)
	}
	loop := argand.Tween{From: 0, To: 1, DurationUs: 1, Repeat: argand.Loop}
	fmt.Println("iteration", must(argand.SampleTween(loop, ^uint64(0))).Iteration)
	loop.DurationUs = 0
	_, err := argand.SampleTween(loop, 0)
	code, ok := err.(argand.Result)
	require(ok, "zero-duration loop returned no native error")
	fmt.Println("invalid", int32(code))
}

func main() {
	tree := must(argand.NewTree())
	defer tree.Close()
	m := &meter{level: 4}
	replay(tree, m)
	mustOK(tree.Close())
	fmt.Println("dispose", m.disposals)
	sampleAnimation()
}
