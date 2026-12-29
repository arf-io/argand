//go:build argand_gpu

package argand

/*
#include <argand/gpu.h>
#include <argand/scene.h>
*/
import "C"

import "sync"

func init() { linked.gpu = true }

// GPUOptions says which graphics processor will do.
type GPUOptions struct {
	// HardwareOnly refuses one that draws with the processor.
	HardwareOnly bool
}

// GPU is a graphics processor, without a window: it draws a scene's shaders
// and 3D models, and the SDK shows what it drew in characters, in a terminal
// as in a window. It is OpenGL ES 3, or on macOS the OpenGL 4.1 that the system
// has, found while the program runs. One goroutine at a time uses it and the
// scenes that draw with it.
type GPU struct {
	Renderer, Version string
	// Software says that it draws with the processor.
	Software bool

	mutex  sync.Mutex
	native *C.ArgandGpu
	closed bool
	scenes int
}

// OpenGPU opens one. UnsupportedCapability says that there is none.
func OpenGPU(options GPUOptions) (*GPU, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	gpu := &GPU{}
	native := C.ArgandGpuOptions{hardware_only: C.bool(options.HardwareOnly)}
	if err := check(C.argand_gpu_open(&native, &gpu.native)); err != nil {
		return nil, err
	}
	var info C.ArgandGpuInfo
	if err := check(C.argand_gpu_info(gpu.native, &info)); err != nil {
		C.argand_gpu_close(gpu.native)
		return nil, err
	}
	gpu.Renderer, gpu.Version = C.GoString(&info.renderer[0]), C.GoString(&info.version[0])
	gpu.Software = bool(info.software)
	return gpu, nil
}

// end closes it once it is let go of and no scene draws with it.
func (gpu *GPU) end() {
	if gpu.closed && gpu.scenes == 0 && gpu.native != nil {
		C.argand_gpu_close(gpu.native)
		gpu.native = nil
	}
}

// Close lets go of it. It ends at once, or with the last scene that draws
// with it.
func (gpu *GPU) Close() {
	gpu.mutex.Lock()
	defer gpu.mutex.Unlock()
	gpu.closed = true
	gpu.end()
}

func (gpu *GPU) letGo() {
	gpu.mutex.Lock()
	defer gpu.mutex.Unlock()
	gpu.scenes--
	gpu.end()
}

func (gpu *GPU) hold() error {
	gpu.mutex.Lock()
	defer gpu.mutex.Unlock()
	if gpu.closed || gpu.native == nil {
		return StaleReference
	}
	gpu.scenes++
	return nil
}

// SetShaderPainter draws the scene's shaders and 3D models with a graphics
// processor, or with nil: then a shader shows what its element names beside
// it, and a model is drawn by the processor. Restore and a reset keep it.
func (scene *Scene) SetShaderPainter(gpu *GPU) error {
	if gpu != nil {
		if err := gpu.hold(); err != nil {
			return err
		}
	}
	err := scene.call(func(native *C.ArgandScene) C.ArgandResult {
		if gpu == nil {
			return C.argand_scene_set_shader_painter(native, nil)
		}
		painter := C.argand_gpu_shader_painter(gpu.native)
		return C.argand_scene_set_shader_painter(native, &painter)
	})
	if err != nil {
		if gpu != nil {
			gpu.letGo()
		}
		return err
	}
	// The programs of the one before are gone now.
	if scene.painter != nil {
		scene.painter.letGo()
		scene.painter = nil
	}
	if gpu != nil {
		scene.painter = gpu
	}
	return nil
}
