// Signal Desk: the feed. A feed only ever sends scene commands, so it reads
// the same in every language: build some JSON, hand it to the scene.
package signal

import (
	"fmt"
	"strings"

	"github.com/arf-io/argand/apps/players/go/feed"
	"github.com/arf-io/argand/apps/players/go/kit"
	argand "github.com/arf-io/argand/bindings/go"
)

func init() { feed.Register("signal", func() feed.Feed { return &signal{} }) }

type signal struct {
	lastFeed uint64
}

func (*signal) Open(*argand.Scene) error { return nil }
func (*signal) Close()                     {}

var colors = [6]string{"#f0434f", "#c465f5", "#ff8b3d", "#ff5c9e", "#8a5be8", "#f0434f"}

func (s *signal) Feed(scene *argand.Scene, now uint64) error {
	if s.lastFeed != 0 && now-s.lastFeed < 16666 { // a frame at 60 a second
		return nil
	}
	s.lastFeed = now
	t := float64(now) / 1e6

	// A rolling window of throughput: 72 samples of layered noise.
	var wave strings.Builder
	for i := 0; i < 72; i++ {
		x := t*0.9 + float64(i)*0.11
		y := 6.0 + 3.2*kit.Noise(x, 0.0, 0.0) + 1.6*kit.Noise(x*3.1, 4.0, 0.0) + 0.5*kit.Sin(x*2.0)
		if i > 0 {
			wave.WriteString(",")
		}
		fmt.Fprintf(&wave, `{"x":%d,"y":%.3f}`, i, y)
	}

	var bars strings.Builder
	for i := 0; i < 6; i++ {
		if i > 0 {
			bars.WriteString(",")
		}
		fmt.Fprintf(&bars, `{"y":%.2f,"color":"%s"}`,
			2.0+7.0*kit.Noise(t*0.35+float64(i)*1.7, float64(i)*3.3, 0.0), colors[i])
	}

	latency := 96.0 + 60.0*kit.Noise(t*0.5, 9.0, 0.0)
	load := int(35.0 + 55.0*kit.Noise(t*0.2, 2.0, 0.0))
	return scene.Command(fmt.Sprintf(
		`[{"op":"plot","id":"wave","data":[%s]},`+
			`{"op":"plot","id":"bars","data":[%s]},`+
			`{"op":"digits","id":"lat","value":%d},`+
			`{"op":"progress","id":"load","value":%d},`+
			`{"op":"label","id":"hint","text":"capacity %d%%   ·   p50 %.1f ms"}]`,
		wave.String(), bars.String(), int(latency*10.0), load, load, latency))
}
