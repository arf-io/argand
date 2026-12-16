package argand

import (
	"errors"
	"strings"
	"testing"
)

func TestSceneFeedsPinnedClockAndRefusals(t *testing.T) {
	scene, err := NewScene(nil)
	mustOK(t, err)
	defer scene.Close()
	mustOK(t, scene.Command(sceneBuild))
	feeds, err := NewSceneFeeds(`[{"op":"label","id":"title","field":"text","source":"clock","format":"%H:%M:%S"},
		{"op":"progress","id":"bar","field":"value","source":"counter","min":10,"max":30,"step":10,"intervalUs":100000}]`,
		&SceneFeedOptions{WallSeconds: 3600})
	mustOK(t, err)
	defer feeds.Close()
	if feeds.Len() != 2 {
		t.Fatalf("Len = %d", feeds.Len())
	}
	mustOK(t, feeds.Run(scene, 0))
	if row := sceneRow(t, scene, 0); !strings.Contains(row, "01:00:00") {
		t.Fatalf("row 0 = %q", row)
	}
	mustOK(t, feeds.Run(scene, 1000000))
	if row := sceneRow(t, scene, 0); !strings.Contains(row, "01:00:01") {
		t.Fatalf("row 0 = %q", row)
	}
	info, err := scene.Info()
	mustOK(t, err)
	if !strings.Contains(info, `"value":20`) {
		t.Fatalf("the counter did not write 20: %s", info)
	}
	wrong, err := NewSceneFeeds(`[{"op":"label","id":"title","field":"text","source":"counter"}]`, nil)
	mustOK(t, err)
	defer wrong.Close()
	err = wrong.Run(scene, 2000000)
	var failure *SceneError
	if !errors.As(err, &failure) || !strings.HasPrefix(failure.Message, "title.text: ") || wrong.LastError() != failure.Message {
		t.Fatalf("a refused write: %v", err)
	}
	for _, bad := range []string{"", "{}", `[{"op":"label","id":"title","field":"text","source":"weather"}]`,
		`[{"op":"label","id":"title","source":"walk"}]`} {
		if _, err := NewSceneFeeds(bad, nil); !errors.Is(err, InvalidArgument) {
			t.Fatalf("%q: %v", bad, err)
		}
	}
}
