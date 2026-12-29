# Package dependencies

Which part of the SDK may use which, and which CMake target each one is in.
The [package graph](package-dependencies.json) holds the same as data.
Several modules can share one library. The portable core is
`Argand::argand`.
`Argand::gpu` is a separate target that draws shaders on a graphics processor. It links the
core, and finds OpenGL while a program runs (EGL and OpenGL ES, or the OpenGL of macOS), so nothing
of it is needed to build or to start.
Set `ARGAND_BUILD_GPU=OFF` to omit its library, header and CMake component.
`Argand::posix_host` is a separate target on POSIX terminal platforms.
`Argand::web_host` is a separate POSIX target that serves a tree to browsers on a
loopback address. It links the core. Set `ARGAND_BUILD_WEB_HOST=OFF` to omit its
library, header and CMake component.
`Argand::windows_host` is a separate target for the [Windows console](WINDOWS-HOST.md).
Set `ARGAND_BUILD_WINDOWS_HOST=OFF` to omit its library, header and CMake component.
`Argand::graph` is a separate portable target for graph layout and
mounted graph views. It links the core. Set `ARGAND_BUILD_GRAPH=OFF`
to omit its library, header and CMake component.
`Argand::spatial` installs vectors, transforms, distance-sampled paths,
cameras, mesh rendering, swept contact and mounted raster paint. It links
the core. Set `ARGAND_BUILD_SPATIAL=OFF` to omit its library, three public
headers and CMake component.
`Argand::simulation` installs waves, flow, spray, surface transport,
hull immersion, buoyancy, fluid exchange and floating-body steps. It links
`Argand::spatial`. Set `ARGAND_BUILD_SIMULATION=OFF` to omit its library,
public header and CMake component while retaining spatial. Disabling spatial
also disables simulation.
In the package graph, `milestone` is the stage of development a module first
came in.

Base provides common status, geometry, allocator and identifier vocabulary
for new APIs. Motion has the time and path APIs. Text depends on base. Cell storage uses base for value types and
text for validating complete renderable clusters. Paint composes those layers
through frames and an explicit sink. Paint also uses motion's easing, tween and
keyframe sampling for animated fields and opacity. The portable component tree builds on paint and shared
event types. The tree owns eligibility and input state because frame
publication and removal can invalidate focus or capture synchronously.
Tree-level state transitions deliver typed cancellation/loss callbacks.
Event routing consumes the tree's committed path and input-state services and
supplies selection, consumption and traversal policy. The terminal host
handles platform I/O and owns an explicit sink and driver. Application code
may supply its own driver. The POSIX target links the core and can be omitted
by setting `ARGAND_BUILD_POSIX_HOST=OFF`. A fresh install omits its header
and library in that mode. The [C ABI guide](ABI.md) lists the CMake discovery
variables used by language adapters.

Optional 3D geometry and simulation build downstream of portable components.
A simulation consumer can opt into the simulation package and its spatial
dependency. A core consumer can build, install and run with both absent. An
extension may use base units, time, paint, and component hooks without
extending the core's node dispatch. Language SDKs expose equivalent optional
modules through optional dependencies or capability discovery. Standard
bindings themselves require the portable core. A TypeScript/WASM host passes
normalized input and cell frames across its bridge.

Controls, transitions, property binding and styling, data views and visual
effects are public component families. Direct imperative component usage
works without creating a binding or loading a stylesheet. The SDK contains
no dependency on a language adapter or example. Host-specific APIs stay
outside the portable core. Examples may choose a host, load optional modules
and provide their own content, identity, event policies, and application
state. Their source, assets and private headers are outside the public link
and include graph.
