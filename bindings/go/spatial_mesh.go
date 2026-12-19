//go:build argand_spatial

package argand

/*
#include <argand/spatial_mesh.h>
*/
import "C"

import (
	"runtime"
	"sync"
	"unsafe"
)

type SpatialVertex struct {
	Position Vec3
	UV       ContinuousPoint
}

type SpatialFace struct {
	Indices     [3]uint32
	PrimitiveID uint64
}

// SpatialMeshData optionally colors vertices and faces, one color each. A
// fragment's color is the tint times its face color times its interpolated
// vertex colors, so either can carry translucency.
type SpatialMeshData struct {
	Vertices     []SpatialVertex
	Faces        []SpatialFace
	VertexColors []Color
	FaceColors   []Color
}

func nativeColors(arena *RawArena, colors []Color) (*C.ArgandRgba, error) {
	out, err := nativeSlice[C.ArgandRgba](arena, len(colors))
	for i, color := range colors {
		out[i] = color.native()
	}
	return unsafe.SliceData(out), err
}

func colorsFromNative(colors *C.ArgandRgba, count int) []Color {
	if colors == nil {
		return nil
	}
	out := make([]Color, count)
	for i, color := range unsafe.Slice(colors, count) {
		out[i] = colorFromNative(color)
	}
	return out
}

// SpatialMesh owns immutable positions, texture coordinates and triangles.
// Copies share one owner. Close releases the native mesh.
type SpatialMesh struct{ state *spatialMeshState }

type spatialMeshState struct {
	mu     sync.Mutex
	native *C.ArgandSpatialMesh
	uses   int
	closed bool
}

func NewSpatialMesh(data SpatialMeshData) (*SpatialMesh, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	var arena RawArena
	defer arena.close()
	vertices, err := nativeSlice[C.ArgandSpatialVertex](&arena, len(data.Vertices))
	if err != nil {
		return nil, err
	}
	faces, err := nativeSlice[C.ArgandSpatialFace](&arena, len(data.Faces))
	if err != nil {
		return nil, err
	}
	for i, vertex := range data.Vertices {
		vertices[i] = C.ArgandSpatialVertex{position: vertex.Position.native(), uv: vertex.UV.native()}
	}
	for i, face := range data.Faces {
		out := &faces[i]
		for j, index := range face.Indices {
			out.indices[j] = C.uint32_t(index)
		}
		out.primitive_id = C.uint64_t(face.PrimitiveID)
	}
	input := C.ArgandSpatialMeshData{vertices: unsafe.SliceData(vertices), vertex_count: C.size_t(len(vertices)),
		faces: unsafe.SliceData(faces), face_count: C.size_t(len(faces))}
	if input.vertex_colors, err = nativeColors(&arena, data.VertexColors); err != nil {
		return nil, err
	}
	if input.face_colors, err = nativeColors(&arena, data.FaceColors); err != nil {
		return nil, err
	}
	state := &spatialMeshState{}
	if err := check(C.argand_spatial_mesh_create(nil, &input, &state.native)); err != nil {
		return nil, err
	}
	return &SpatialMesh{state}, nil
}

// DecodeSpatialOBJ reads a counted polygonal Wavefront OBJ source. Vertex
// colors written as "v x y z r g b" are kept.
func DecodeSpatialOBJ(source string) (*SpatialMesh, error) {
	return DecodeSpatialOBJWith(source, SpatialOBJOptions{})
}

// SpatialOBJOptions with StrictPolygons rejects nonplanar and
// self-crossing polygons instead of cutting them. MaxNumberBytes is the
// longest number or index, in bytes (zero: 128), and MaxFaceVertices the
// most corners of one face (zero: 256); past either is OutOfRange.
type SpatialOBJOptions struct {
	StrictPolygons  bool
	MaxNumberBytes  uint32
	MaxFaceVertices uint32
}

func DecodeSpatialOBJWith(source string, options SpatialOBJOptions) (*SpatialMesh, error) {
	if err := ensureABI(); err != nil {
		return nil, err
	}
	state := &spatialMeshState{}
	native := C.ArgandSpatialObjOptions{strict_polygons: C.bool(options.StrictPolygons),
		max_number_bytes: C.uint32_t(options.MaxNumberBytes), max_face_vertices: C.uint32_t(options.MaxFaceVertices)}
	err := check(C.argand_spatial_mesh_decode_obj_with(nil, nativeBytes(source), &native, &state.native))
	runtime.KeepAlive(source)
	if err != nil {
		return nil, err
	}
	return &SpatialMesh{state}, nil
}

func (state *spatialMeshState) borrow() (*C.ArgandSpatialMesh, error) {
	if state == nil {
		return nil, StaleReference
	}
	state.mu.Lock()
	defer state.mu.Unlock()
	if state.closed {
		return nil, StaleReference
	}
	state.uses++
	return state.native, nil
}

func (state *spatialMeshState) release() {
	state.mu.Lock()
	defer state.mu.Unlock()
	state.uses--
	state.destroyIfUnused()
}

func (state *spatialMeshState) destroyIfUnused() {
	if state.closed && state.uses == 0 && state.native != nil {
		C.argand_spatial_mesh_destroy(state.native)
		state.native = nil
	}
}

// Data returns copies that remain valid after the mesh is closed.
func (mesh *SpatialMesh) Data() (SpatialMeshData, error) {
	if mesh == nil {
		return SpatialMeshData{}, StaleReference
	}
	native, err := mesh.state.borrow()
	if err != nil {
		return SpatialMeshData{}, err
	}
	defer mesh.state.release()
	var out C.ArgandSpatialMeshData
	if err := check(C.argand_spatial_mesh_data(native, &out)); err != nil {
		return SpatialMeshData{}, err
	}
	data := SpatialMeshData{Vertices: make([]SpatialVertex, int(out.vertex_count)),
		Faces: make([]SpatialFace, int(out.face_count))}
	for i, vertex := range unsafe.Slice(out.vertices, len(data.Vertices)) {
		data.Vertices[i] = SpatialVertex{Position: vecFromNative(vertex.position), UV: plotPointFromNative(vertex.uv)}
	}
	for i, face := range unsafe.Slice(out.faces, len(data.Faces)) {
		result := &data.Faces[i]
		for j, index := range face.indices {
			result.Indices[j] = uint32(index)
		}
		result.PrimitiveID = uint64(face.primitive_id)
	}
	data.VertexColors = colorsFromNative(out.vertex_colors, len(data.Vertices))
	data.FaceColors = colorsFromNative(out.face_colors, len(data.Faces))
	return data, nil
}

// Close invalidates the mesh and releases it once admitted calls finish.
func (mesh *SpatialMesh) Close() {
	if mesh == nil || mesh.state == nil {
		return
	}
	state := mesh.state
	state.mu.Lock()
	defer state.mu.Unlock()
	state.closed = true
	state.destroyIfUnused()
}
