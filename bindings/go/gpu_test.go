//go:build argand_gpu

package argand

import (
	"errors"
	"strings"
	"testing"
)

const shaderPage = `[{"op":"panel","id":"base","fill":"#010203"},{"op":"box","id":"page","parent":"base","kind":"stack","item":{"growColumns":true,"growRows":true}},{"op":"shade","id":"s","parent":"page","shader":{"source":"void mainImage(out vec4 c, in vec2 at) { c = vec4(1.0, 0.0, 0.2, 1.0); }"},"recolor":{"pairs":[{"from":"#010203","to":"#405060"}]}}]`

func sceneGround(t *testing.T, scene *Scene) Color {
	t.Helper()
	frame, err := scene.Render(Size{Columns: 12, Rows: 4})
	mustOK(t, err)
	cell, err := frame.Cell(Point{X: 5, Y: 2})
	mustOK(t, err)
	return cell.Style.Background
}

// A scene shows what is beside its shader until it has a graphics processor,
// draws with that one, and keeps it open when it is let go of.
func TestGPU(t *testing.T) {
	red, beside := Color{255, 0, 51, 255}, Color{0x40, 0x50, 0x60, 255}
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(shaderPage))
	mustOK(t, scene.SetShaderPainter(nil))
	if got := sceneGround(t, scene); got != beside {
		t.Fatalf("without one: %v", got)
	}
	gpu, err := OpenGPU(GPUOptions{})
	if errors.Is(err, UnsupportedCapability) {
		t.Skip("no graphics processor")
	}
	mustOK(t, err)
	if gpu.Renderer == "" || gpu.Version == "" {
		t.Fatal("it does not say what it is")
	}
	mustOK(t, scene.SetShaderPainter(gpu))
	mustOK(t, scene.SetShaderPainter(gpu))
	if got := sceneGround(t, scene); got != red {
		t.Fatalf("with one: %v", got)
	}
	gpu.Close()
	gpu.Close()
	if err := scene.SetShaderPainter(gpu); !errors.Is(err, StaleReference) {
		t.Fatalf("one that was let go of was taken: %v", err)
	}
	err = scene.Command(`{"op":"shade","id":"t","parent":"page","shader":{"source":"void mainImage(out vec4 c, in vec2 at) { c = nothing; }"}}`)
	if err == nil || !strings.Contains(err.Error(), "nothing") {
		t.Fatalf("the compiler's words: %v", err)
	}
	if got := sceneGround(t, scene); got != red {
		t.Fatalf("after it was let go of: %v", got)
	}
	mustOK(t, scene.SetShaderPainter(nil))
	if got := sceneGround(t, scene); got != beside || gpu.native != nil {
		t.Fatalf("given up: %v, and it is open: %v", got, gpu.native != nil)
	}
}
