package argand

/*
#include <stdlib.h>
#include "bridge.h"
#include <argand/scene_feed.h>
*/
import "C"

import (
	"errors"
	"runtime"
)

// SceneFeeds is live data for a scene, described as data
// (<argand/scene_feed.h>): a JSON array whose entries name an element, the
// option it writes and where the value comes from. Run sends what is due
// before each advance.
type SceneFeeds struct {
	native *C.ArgandSceneFeeds
}

// SceneFeedOptions says what the clock source shows at scene time zero:
// WallSeconds (Unix time) shifted by UTCOffsetSeconds (local time minus UTC).
// Zero, or nil, shows midnight, 1 January 1970, plus the scene's time, the
// same on every machine.
type SceneFeedOptions struct {
	WallSeconds      int64
	UTCOffsetSeconds int32
}

// NewSceneFeeds reads a list. An invalid one is refused with InvalidArgument.
func NewSceneFeeds(list string, options *SceneFeedOptions) (*SceneFeeds, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var native C.ArgandSceneFeedOptions
	if options != nil {
		native.wall_seconds = C.int64_t(options.WallSeconds)
		native.utc_offset_seconds = C.int32_t(options.UTCOffsetSeconds)
	}
	feeds := &SceneFeeds{}
	status := C.argand_scene_feeds_create(nil, nativeBytes(list), &native, &feeds.native)
	runtime.KeepAlive(list)
	if err := check(status); err != nil {
		return nil, err
	}
	return feeds, nil
}

// Len is the number of entries.
func (feeds *SceneFeeds) Len() int {
	if feeds == nil || feeds.native == nil {
		return 0
	}
	return int(C.argand_scene_feeds_count(feeds.native))
}

// Run sends what is due at now, the scene's time in microseconds. Every due
// source runs; the first refused write is returned as a *SceneError whose
// message names the element and field.
func (feeds *SceneFeeds) Run(scene *Scene, now uint64) error {
	if feeds == nil || feeds.native == nil {
		return StaleReference
	}
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		return C.argand_scene_feeds_run(feeds.native, native, C.ArgandTimeUs(now))
	})
	var failure *SceneError
	if errors.As(err, &failure) {
		failure.Message = feeds.LastError()
	}
	return err
}

// LastError is "<id>.<field>: <the scene's reason>" for the last refused
// run, or "".
func (feeds *SceneFeeds) LastError() string {
	if feeds == nil || feeds.native == nil {
		return ""
	}
	return C.GoString(C.argand_scene_feeds_error(feeds.native))
}

// Close releases the list.
func (feeds *SceneFeeds) Close() {
	if feeds != nil && feeds.native != nil {
		C.argand_scene_feeds_destroy(feeds.native)
		feeds.native = nil
	}
}
