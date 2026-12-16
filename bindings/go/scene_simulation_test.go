//go:build argand_simulation && argand_spatial

package argand

import (
	"strings"
	"testing"
)

func TestSceneRegistersSimulation(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	help, err := scene.Help()
	mustOK(t, err)
	if !strings.Contains(help, `"op":"simulation-view"`) {
		t.Fatal("the scene has no simulation-view op")
	}
}
