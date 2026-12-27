package main

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"regexp"

	"github.com/arf-io/argand/apps/players/go/feed"
	argand "github.com/arf-io/argand/bindings/go"
)

var validID = regexp.MustCompile(`^[a-z0-9_]+$`)

// exhibit is one scene document with its feed: the Go twin of Exhibit in
// apps/gallery/exhibit.c.
type exhibit struct {
	id      string
	scene   *argand.Scene
	feed    feed.Feed // nil: the document plays alone
	born    uint64
	started bool
	frame   argand.SceneFrame
	size    argand.Size
}

// openExhibit loads dir/id/scene.json into a scene with the stock vocabulary
// and those of the linked libraries (graph, spatial and simulation with their
// build tags) and sends the document's steps as one command. The steps are
// passed on byte for byte.
func openExhibit(dir, id string) (*exhibit, error) {
	if !validID.MatchString(id) {
		return nil, fmt.Errorf("%q is not an exhibit id (lowercase letters, digits and underscores)", id)
	}
	text, err := os.ReadFile(filepath.Join(dir, id, "scene.json"))
	if err != nil {
		return nil, err
	}
	var document struct {
		Steps json.RawMessage `json:"steps"`
	}
	if err := json.Unmarshal(text, &document); err != nil {
		return nil, fmt.Errorf("%s: scene.json: %w", id, err)
	}
	if len(document.Steps) == 0 {
		return nil, fmt.Errorf("%s: scene.json has no steps", id)
	}
	scene, err := argand.NewScene(nil)
	if err != nil {
		return nil, fmt.Errorf("%s: create: %w", id, err)
	}
	e := &exhibit{id: id, scene: scene, feed: feed.Lookup(id)}
	if e.feed == nil {
		fmt.Fprintf(os.Stderr, "%s: no Go feed (apps/exhibits/%s/feed.go); playing the document only\n", id, id)
	} else if err := e.feed.Open(scene); err != nil {
		e.close()
		return nil, fmt.Errorf("%s: feed open: %w", id, err)
	}
	if err := scene.Command(string(document.Steps)); err != nil {
		e.close()
		return nil, fmt.Errorf("%s: document: %w", id, err)
	}
	return e, nil
}

func (e *exhibit) close() {
	if e.scene != nil {
		_ = e.scene.Close()
		e.scene = nil
	}
	if e.feed != nil {
		e.feed.Close()
		e.feed = nil
	}
}

// advance runs the feed, advances the scene's clock and renders it at size,
// in the order of exhibit_advance. now is the caller's clock; the scene's own
// time starts at the first call.
func (e *exhibit) advance(now uint64, size argand.Size) error {
	if !e.started {
		e.born, e.started = now, true
	}
	local := now - e.born
	if e.feed != nil {
		if err := e.feed.Feed(e.scene, local); err != nil && os.Getenv("ARGAND_KIT_TRACE") != "" {
			fmt.Fprintf(os.Stderr, "exhibit %s: %v\n", e.id, err)
		}
	}
	if err := e.scene.Advance(local, argand.MotionFull); err != nil {
		return fmt.Errorf("%s: advance: %w", e.id, err)
	}
	size.Columns, size.Rows = max(size.Columns, 8), max(size.Rows, 4)
	frame, err := e.scene.Render(size)
	if err != nil {
		return fmt.Errorf("%s: render: %w", e.id, err)
	}
	e.frame, e.size = frame, size
	return nil
}

// dispatch hands one input event to the scene and reports what became of it.
func (e *exhibit) dispatch(now uint64, input argand.Input) argand.Dispatch {
	if !e.started {
		return argand.Dispatch{}
	}
	report, err := e.scene.DispatchReport(now-e.born, input, argand.DispatchPolicy{TraverseFocus: true, Clipboard: true})
	if err != nil && os.Getenv("ARGAND_KIT_TRACE") != "" {
		fmt.Fprintf(os.Stderr, "exhibit %s: dispatch: %v\n", e.id, err)
	}
	return report
}
