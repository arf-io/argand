// Package feed is the seam between the Go player and an exhibit's live data.
// A feed only ever sends scene commands, so it reads the same in every
// language: build some JSON, hand it to the scene.
//
// An exhibit with a Go feed lives in apps/exhibits/<id>/feed.go, is a Go
// package of its own, and registers itself from init. The player imports it
// (see exhibits.go in apps/players/go).
package feed

import (
	"sort"

	argand "github.com/arf-io/argand/bindings/go"
)

// Feed keeps one exhibit's scene supplied with data.
type Feed interface {
	// Open runs before the document loads: register callbacks, allocate.
	Open(scene *argand.Scene) error
	// Feed runs before every frame with the scene's own time in
	// microseconds. A command for an existing id merges into the element,
	// so a feed sends only what changed. Throttle to what the data needs.
	Feed(scene *argand.Scene, nowUs uint64) error
	// Close runs after the scene is gone.
	Close()
}

var registry = map[string]func() Feed{}

// Register makes the feed of exhibit id available. It is called from init.
func Register(id string, create func() Feed) {
	if _, taken := registry[id]; taken {
		panic("feed: " + id + " registered twice")
	}
	registry[id] = create
}

// Lookup returns a new feed for exhibit id, or nil when there is none and the
// exhibit plays as its document alone.
func Lookup(id string) Feed {
	if create := registry[id]; create != nil {
		return create()
	}
	return nil
}

// IDs lists the exhibits that have a Go feed, sorted.
func IDs() []string {
	ids := make([]string, 0, len(registry))
	for id := range registry {
		ids = append(ids, id)
	}
	sort.Strings(ids)
	return ids
}
