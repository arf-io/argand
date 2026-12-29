# Argand language bindings

Use Argand in the language you enjoy. There are bindings for Go, Rust,
TypeScript and Python, and all of them run the same C library, so a screen comes
out the same in each, and you can start one in Python and finish it in Rust.
In every language your program keeps the clock, and the input and output
too. The rules they share are in [ABI.md](ABI.md) and
[CONTRACTS.md](CONTRACTS.md).

## Versions

The CMake package, the Rust crate `argand`, the Python distribution `argand`
and the npm package `@arf-io/argand` use version `0.6.0`. Go applications
require `github.com/arf-io/argand/bindings/go` at `v0.6.0`, and import it by
that path. Rebuild native consumers against an ABI 3 SDK prefix. Select
matching complete or minimal profiles for the native SDK
and the binding under test. [ABI changes](ABI.md)

## Installed consumers

| Package | Build and install | Signal example |
| --- | --- | --- |
| C and C++ headers | Install the C SDK and use the `Argand::argand` CMake target | [Standalone installed C project](../examples/signal-c) |
| Rust | Build from the local crate with an installed C SDK and `ARGAND_SDK_PREFIX` | [Rust package and example](../bindings/rust/README.md) |
| Python | Install a platform wheel with its CFFI runtime dependency | [Python wheel and example](../bindings/python/README.md) |
| Go | Resolve the installed C SDK with `argand-config` and build with cgo | [Go module and example](../bindings/go/README.md) |
| TypeScript | Install the npm tarball and load its exported wasm32-wasi module | [TypeScript tarball and terminal example](../bindings/typescript/README.md) |

To build the C consumer from a clean project, configure its source
directory with the installed SDK prefix.

```sh
cmake -S examples/signal-c -B build/signal-c -DCMAKE_PREFIX_PATH=/path/to/argand-install
cmake --build build/signal-c
printf '+\n+\n-\nq\n' | build/signal-c/argand_signal
```

Each example mounts a stock label and a custom meter, then dispatches
normalized keys under a caller-driven clock. The five packages render
the same four frames for that input. The fixture is a consumer example
and uses the public package entry points.

On an eligible POSIX terminal, the C example also selects interactive
presentation from the terminal probe. Press **+** or **−** without
Enter, and **q** to quit. The `>` beside the meter identifies keyboard
focus even in monochrome. Redirected input and output retain the
line-oriented demonstration.

## Coverage

| Capability | C | Rust | Python | Go | TypeScript |
| --- | --- | --- | --- | --- | --- |
| Counted UTF-8 and grapheme identities | Public text API | Owned `Text` | Owned `Text` | Owned `Text` | Owned `Text` |
| Line breaks, script runs and bidi paragraph and line analysis | Public text analysis API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `LineBreaks`, `ScriptRuns` and owned `Bidi` | `sdk.lineBreaks`, `sdk.scriptRuns` and `sdk.createBidi` |
| Glyph width, standalone terminal text layout and byte caret mapping | Public text and layout APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `MeasureGlyph` and owned `TextLayout` | `sdk.measureGlyph`, `sdk.layoutText` and `sdk.createTextLayout` |
| Color conversion, interpolation and caller-timed paint sampling | Public color and paint sample APIs | `Color::to_rgba`, `PaintHandle` sampling, and `ColorEffect` with `apply_effects`, `color_effects_valid` and `parse_color_effect`. Interpolation via `raw` | `argand.color` (conversion, palette lookup, `ColorEffect` with `apply_effects`, `color_effects_valid` and `parse_color_effect`) and `argand.material` paint sampling. Interpolation and tracks via `argand.raw` | `PaintColor`, `Palette`, `Gradient`, `PaletteRamp`, `PaintField` and `PaintSource`; `ColorEffect` with `ApplyEffects`, `ColorEffectsValid` and `ParseColorEffect` | Typed color, palette, gradient, field and paint samplers on `sdk`, `channels` paints and `samplePaintIndexRGBA`; `sdk.applyColorEffects`, `colorEffectsValid` and `parseColorEffect` |
| Blend modes and Porter–Duff compositing | Public blend API | Installed declarations via `raw` | `argand.blend` (`parse_blend_mode`, `Composite`, `composite_rgba`) | `ParseBlendMode`, `ParseCompositeOperator`, `CompositeColor` and `CompositeRGBA` | `sdk.parseBlendMode`, `parseCompositeOperator`, `compositeColor` and `compositeRGBA` |
| Clipped subcell canvas, compositing ink and cell reducers | Public canvas API | Owned `Canvas` with depth, fragments and render options, `sample_cell` and `parse_glyph_style` | Owned `Canvas`, `cell_sample` and `parse_glyph_style` in `argand.canvas` | Owned `Canvas`, `ReduceCellSamples` and `ParseGlyphStyle` | `sdk.createCanvas`, `sdk.reduceCellSamples` and `sdk.parseGlyphStyle` |
| Optical falloff, ripple and analytic wave fields with mounted backgrounds | Public field API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `OpticalFalloff.Sample`, `Field.Sample`, `Field.Color`, `Field.Deadline` and `Paint.DrawField` | `sdk.opticalFalloff`, `sampleField`, `fieldColor`, `fieldDeadline` and `paint.drawField` |
| Text span paint with sampled foreground and background | Public text paint APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Surface.PaintText` and `Paint.PaintText` | `surface.paintText` and `paint.paintText` |
| Animated text effects, pose transforms and trails | Public text effect API | `TextEffectView` with pose and schedule closures, and `pose_motion` and `pose_noise` | `argand.text_effect.paint` with `TextEffect`, poses and trails | `Surface.PaintTextEffect`, `Paint.PaintTextEffect` and typed pose helpers | `surface.paintTextEffect`, `paint.paintTextEffect` and typed pose helpers |
| Standalone Unicode editor, selection, undo and submitted history | Public editor API | Owned `Editor` with text, insert, delete and caret moves. The rest via `raw` | Owned `argand.editor.Editor` | Owned `Editor` | `sdk.createEditor` |
| Standalone editor key maps and UTF-8 register banks | Public editor input API | Installed declarations via `raw` | `argand.editor.stock_keys` and `EditorKeys`. Register banks via `argand.raw` | Typed key maps and owned `EditorRegisters` | Typed key maps and `sdk.createEditorRegisters` |
| Mounted Unicode editor and read-only reader | Public editor view API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Typed view with retained editor and optional register bank | Typed view with retained editor and optional register bank |
| Native tree, stock box and label, one-cell reads | Public component and frame APIs | Typed wrappers | Typed wrappers | Typed wrappers | Typed wrappers |
| Configurable boxes, rules and clipped callback placement | Public layouts, widgets and paint APIs | Typed `BoxLayout`, `mount_rule` and `set_rule` | `Tree.mount_box`, `mount_rule` and `mount_panel` with skins. Paint callbacks on `Paint` | Typed configuration, mutation and paint | Typed configuration, mutation and paint |
| Displayed editor caret and viewport geometry | Public editor and viewport APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | Typed selection, caret, scroll and anchors | Typed selection, caret, scroll and anchors |
| Panel and clipped viewport with committed scroll | Public widgets and viewport APIs | Typed `mount_panel` and `set_panel`. Viewport declarations via `raw` | `Tree.mount_panel`. The viewport via `argand.raw` | Typed mounts, setters and viewport state | Typed mounts, setters and viewport state |
| Window workspace, placement, animation, focus and panel content providers | Public window API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Typed mounts, placement, focus, panel replacement and published state | Typed mounts, placement, focus, panel replacement and published state |
| Notification cards, persistent status and user actions | Public notification API | Status areas typed (`mount_status_area`, `post_status`). Cards via `raw` | Status areas through `Tree.mount_status_area`. Notification cards via `argand.raw` | Typed options, state and `DecodeNotificationIntent` | Typed options, state and `sdk.decodeNotificationIntent` |
| Plot projection, clipping, sampling, reveals and fixed-point digits | Public plot API | Typed `mount_plot` and `mount_digits` with ink closures. Projection and clipping via `raw` | `Tree.mount_plot` and `mount_digits` with `PlotOptions` and `DigitsOptions`. Projection and clipping via `argand.raw` | Typed geometry, mounts and setters | Typed geometry, mounts and setters |
| Graph layout snapshots, authored labels, published hits and selection intents | Optional public graph API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Graph.LayoutSnapshot`, `MountGraphView`, `SetGraphView` and typed hit and selection APIs | `sdk.layoutGraph`, `tree.mountGraph`, `setGraph` and typed hit and selection APIs |
| Caller-timed particle recipes and editable radial, sway and glitter motion | Public particle effect API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `ParticleEffectRecipe`, `NewParticleEffectEmitter`, `MountAuthoredParticleEffect`, `SetAuthoredParticleEffect` | `sdk.particleEffectRecipe`, `sdk.createParticleEffectEmitter`, `tree.mountParticleEffect`, `tree.setParticleEffect` |
| Seeded particle schedules, trajectories, trails and deadlines | Public particle API | Owned time-based `ParticleEmitter` with a host `ParticleProgram` | Owned `argand.particle.ParticleEmitter` | Owned `ParticleEmitter` | `sdk.createParticleEmitter` |
| Configurable clocked particle views and mounted emitter paint | Public particle API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `MountParticleView`, `SetParticleView` and `Paint.DrawParticles` | `tree.mountParticleView`, `setParticleView` and `paint.drawParticles` |
| Bounded particle contacts, piles, and secondary releases | Public particle deposit API | Owned `Deposits` with an expiry closure | Owned `argand.deposit.Deposits` (the one deposit store) | Owned `Deposits` with `DepositsOptions.Expired` and `DepositRules.Fade` | Owned `sdk.createDeposits` with an expiry callback, and `sdk.depositFade` |
| Seeded visual branches with explicit reveal, flicker and clipping | Public visual branch API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `VisualBranchOptions` and `Paint.DrawVisualBranch` | `sdk.sampleVisualBranch`, `sdk.visualBranchDeadline` and `paint.drawVisualBranch` |
| Buttons, selectable items, checkboxes, lists, radio groups, selects and progress | Public controls API | Typed mounts, state and `Intent::control_event` | `Tree.mount_button`, `mount_item`, `mount_checkbox`, `mount_choice` and `mount_progress` with state getters | Typed mounts, state and intent decoding | Typed mounts, state and intent decoding |
| Cursor, wait indicator and scrollbar | Public controls API | Typed mounts and setters, scrollbar state | `Tree.mount_cursor`, `mount_wait` and `mount_scrollbar` with setters and getters | Typed mounts and setters, scrollbar state and intents | Typed mounts and setters, scrollbar state and intents |
| Custom measure, layout, update, paint, event and dispose | `ArgandComponentOps` | `Component` trait | `Component` subclass | `Component` interface | `Component` callbacks |
| Host-neutral terminal byte decoding and Escape deadlines | Public input decoder API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Owned `InputDecoder` | `sdk.createInputDecoder` |
| Caller time, focus, normalized input and byte intents | Public component and event APIs | Typed wrappers | Typed wrappers | Typed wrappers | Typed wrappers |
| Links, and copy, cut and select all | Public frame, paint, surface and clipboard APIs | `Frame::links`, `link` on a paint, a surface and a frame, `mount_link`, `copied`, `Event::copy`, `clipboard_key` and `copy_to_terminal` | `Frame.links`, `link` on a paint and a surface, `Tree.mount_label(link=)`, `copied`, `copy`, `takes_text`, and `argand.clipboard` | `Frame.Links`, `Paint.Link`, `Surface.Link`, `Tree.MountLink`, `Copied`, `Copy`, `TakesText`, `Event.Copy`, `ClipboardKey` and `CopyToTerminal` | `frame.links()`, `paint.link`, `surface.link`, `tree.mountLabel` with a link, `copied`, `copy`, `takesText`, `sdk.clipboardKey` and `sdk.copyToTerminal` |
| Bold, italic, underlined and struck letters | `ARGAND_LETTERS_` marks: `argand_frame_letters`, `argand_surface_letters`, `argand_paint_letters`, and members of labels, text styles, tables, Markdown, cells and terminals | `Letters`, `letters` on a paint, a surface and a frame, `Label` with `mount_label_with`, `Cell::letters`, `TableOptions::header_letters`, `MarkdownOptions::plain` | `Letters`, `letters` on a paint, a surface and a frame, `Tree.mount_label(letters=)`, `Cell.letters`, `TableOptions.header_letters`, `MarkdownOptions.plain` | `Letters`, `Paint.Letters`, `Surface.Letters`, `Label` with `MountLabelWith`, `TextPaintStyle.Letters`, `Cell.Letters`, `TableOptions.HeaderLetters`, `MarkdownOptions.Plain`, `TerminalCapabilities.Letters` | `Letters`, `letters` on a paint, a surface and a frame, `tree.mountLabel` with letters, `cell.letters`, `headerLetters`, `plain`, `capabilities.letters` |
| Published node geometry | `argand_tree_geometry` | `Tree::geometry` | `Tree.geometry` | `Tree.Geometry` | `tree.geometry` |
| Scalar tween | `argand_tween_sample` | `sample_tween` | `sample_tween` | `SampleTween` | `sdk.sampleTween` |
| Scalar easing, keyframe tracks, playback clocks and retargetable springs | Public animation API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Ease`, `SampleKeyframes`, `Playback` and `Spring` | `sdk.ease`, `sdk.sampleKeyframes`, `Playback` and `Spring` |
| 2D path movement and panel pose geometry | Public motion and panel transform APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Path`, `PanelPose.Project` and `PanelTransition.Sample` | `sdk.pathLength`, `sdk.samplePath`, `sdk.projectPanelPoint` and `sdk.samplePanelPose` |
| Panel projection from published frames in a mounted paint callback | `argand_paint_project_panels` | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Paint.ProjectPanels` with masks and remaps | `paint.projectPanels` with masks and remaps |
| Owned frames, nested surface masks, layer composition and owner mapping | Public frame and surface APIs | `OffscreenFrame`, `Surface` with masks and taps, and `FrameMut`. Layer composition via `raw` | Owned `OffscreenFrame`, `Surface` views and `SurfaceTap`. Masks and `argand_surface_compose` via `argand.raw` | `OffscreenFrame` and `Surface` | `sdk.createOffscreenFrame` and `Surface` |
| Authored frame cells and RGBA image sources | Public content API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `FrameFromCells` and `ImageView` sampling and rasterization | `sdk.frameFromCells`, `sampleImage` and `rasterizeImage` |
| Nested timeline groups, source timing, seeded tracks and scheduling | Public timeline API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Owned `Timeline`, `NewTimelineTree` and standalone track functions | Owned `Timeline`, `sdk.createTimelineTree` and standalone track functions |
| Stock property reads and writes | Public property API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Typed property values | Typed property values |
| Custom properties and mounted metadata | Descriptor and provider APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Tree.DefineProperties` and `Tree.Properties` | `tree.defineProperties` and `tree.properties` |
| Atomic property assignments and computed binding graphs | Public property and binding APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Tree.ApplyProperties` and owned `BindingGraph` | `tree.applyProperties` and owned `BindingGraph` |
| Scheduled property batches | Public schedule API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Configure, queue, cancel, inspect and run with an explicit budget | Configure, queue, cancel, inspect and run with an explicit budget |
| Typed event rules and scheduled intent subscriptions | Public event rules and schedule APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Event.ApplyRules`, `Event.EmitFields`, typed FIFO reads and budgeted subscription delivery | `event.applyRules`, `event.emitFields`, typed FIFO reads and budgeted subscription delivery |
| Style sheets, live tree ancestry and Unicode cluster selectors | Public style API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Owned `StyleSheet`, `ResolveStyle`, `Tree.ApplyStyles` and `PaintStyledText` | Owned `StyleSheet`, `sdk.resolveStyle`, `tree.applyStyles` and `paintStyledText` |
| Versioned binary state capture, import and atomic restoration | Public state API | Installed declarations via `raw` | Installed declarations via `argand.raw` | Owned `StateSnapshot`, `Tree.CaptureState`, `ImportStateSnapshot` and `Tree.RestoreState` | Owned `StateSnapshot`, `tree.captureState`, `sdk.importStateSnapshot` and `tree.restoreState` |
| Spatial vectors, affine transforms, 3D paths, cameras, frustum clipping and picking | Public spatial geometry API | Installed declarations via `raw` | `argand.spatial.Transform`, `Camera` and `Projection`. Paths, clipping and picking via `argand.raw` | `Vec3`, `SpatialTransform`, `SpatialPath`, `SpatialCamera` and `SpatialProjection` | `sdk.spatial` with typed geometry and owned paths |
| Pictures from PNG, JPEG and GIF files, still and moving | Public picture and picture view APIs | `Picture`, `Tree::mount_picture`, `picture` on a paint, a surface and a frame, `Frame::copy` and `set_cell_pixels` | `Picture`, `Tree.mount_picture`, `picture` on a paint, a surface and a frame, `Frame.copy` and `set_cell_pixels` | `DecodePicture`, `DecodePictureFrames`, `PictureFromPixels`, `Tree.MountPicture`, `Picture` on a paint, a surface and a frame, `Frame.Copy` and `SetCellPixels` | `sdk.decodePicture`, `decodePictureFrames`, `pictureFromPixels`, `tree.mountPicture`, `picture` on a paint, a surface and a frame, `frame.copy()` and `cellPixels` |
| Gradients behind the text, on it and inside the cells, and what the terminal shows | Public gradient, gradient view, tree and cell fit APIs | `Gradient`, `GradientFill`, `GradientText`, `Surface::fill_gradient`, `Tree::mount_gradient_fill`, `mount_gradient_text`, `set_terminal_colors` and `fit_cell_for` | `Gradient`, `GradientFill`, `Surface.fill_gradient`, `Tree.mount_gradient_fill`, `mount_gradient_text`, `set_terminal_colors` and `cell_fit(terminal=)` | `Gradient`, `GradientFill`, `GradientText`, `Surface.FillGradient`, `Tree.MountGradientFill`, `MountGradientText`, `SetTerminalColors` and `FitCellFor` | `surface.fillGradient`, `tree.mountGradientFill`, `mountGradientText`, `terminalColors` and `sdk.fitCellFor` |
| The pixels of lines, blocks, braille and the other characters that are geometry | Public cell shape API | `cell_shape` | `cell_shape` | `CellShape` | `sdk.cellShape` |
| When a scene changes by itself, for a host that sleeps in between | Public scene API | `Scene::next_update` | `Scene.next_update` | `Scene.NextUpdate` | `scene.nextUpdate` |
| Indexed meshes, counted OBJ, textured raster snapshots and mounted raster paint | Public spatial mesh API | Owned `SpatialMesh`, `rasterize` snapshots, `ModelView` and `Paint::paint_raster` | `argand.spatial.Mesh`, `rasterize`, `Raster` and `Raster.paint` | `SpatialMesh`, `SpatialRaster` and `Paint.PaintRaster` | `sdk.spatial.createMesh`, `decodeOBJ`, `rasterize` and `paint.paintRaster` |
| Surface poses and swept point contact | Public spatial surface API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `SpatialSurfaceMotion` and `SweepSpatialPoint` | `sdk.spatial.surfacePose`, `sampleSurface` and `sweepPoint` |
| Serial flow, section thickness and seeded spray | Public simulation API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Flow`, `FlowSectionPoint`, `EmitSpray` and `SprayBatch` | `sdk.sampleFlow`, `flowSectionPoint`, `emitSpray` and `sampleSpray` |
| Surface water, foam and heat transport | Public simulation API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `TransportOptions.Step` and `TransportBudget` | `sdk.stepSurfaceTransport` and `TransportBudget` |
| Hull immersion, buoyancy, body advance and drag exchange | Public simulation API | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Hull`, `HullImmersion.Buoyancy`, `FloatingBody`, `ExchangeLinearDrag` and `ExchangeAngularDrag` | `sdk.createHull`, `hullBuoyancy`, `stepFloatingBody`, `floatingBodyTransform`, `exchangeLinearDrag` and `exchangeAngularDrag` |
| Other data views | Public C headers | Installed declarations via `raw` | Installed declarations via `argand.raw` | C calls via `NativeAPI` | C calls via `sdk.raw` |
| Native ANSI frame encoding and xterm palette | Public frame sink and presenter APIs | Installed declarations via `raw` | Installed declarations via `argand.raw` | `Frame.WriteANSI` and `Xterm256Palette` | `sdk.writeAnsi` and `sdk.xterm256Palette` |
| Only the cells that changed, and pictures with their pixels, for a terminal loop of your own | Public presenter and picture ask APIs | Installed declarations via `raw`, with `Frame::as_ptr` | Installed declarations via `argand.raw` | `ANSIDiff`, `InputDecoder.AskPictures`, `PicturesAnswered`, and `SceneFrame.Frame` for a scene | `sdk.createAnsiDiff`, `decoder.askPictures` and `picturesAnswered` |
| Layers, surfaces and terminal presentation | Public C headers | Installed declarations via `raw` | Installed declarations via `argand.raw` | C calls via `NativeAPI` | WASI surfaces, frame sinks, ANSI presentation and `writeTerminalRows` |
| Optional graph, spatial, simulation and host adapters | Selected installed C targets | Cargo feature selection and installed raw declarations | Wheel selection, typed spatial, camera, backdrop, 3D graph layout and simulation view, installed declarations for the rest | Typed graph, spatial geometry, simulation and POSIX probe wrappers. Raw access to selected modules and native host adapters | Typed graph, spatial geometry and simulation wrappers. Raw access to linked WASI modules. The JavaScript host owns terminal I/O |
| Glyph skins, ramps, patterns, borders and control marks |  | Typed `Glyph`, `GlyphRamp`, `GlyphPattern`, `BorderGlyphs`, `Mark` and `ControlStyle` constructors | `argand.skin`: `GlyphRamp`, `GlyphPattern`, `BorderGlyphs`, `ControlMarks` and `ControlStyle` |  | `sdk.glyph`, `glyphRamp`, `glyphPattern`, `borderGlyphs` and `defaultControlMarks`; ramps, patterns, strokes and marks on the stock control options |
| Paint hooks and surface taps |  | `PaintHook` closures on any node, `SurfaceTap` closures, `Tree::set_post_process` and `FrameMut::map_colors` | `PaintHook` through `Tree.set_paint_hook`, `Tree.set_post_process`, `Surface` with `SurfaceTap`, `Material` |  | `tree.setPaintHook` with glyph, fill, before, after and blend callbacks, `surface.withTap`, and cell shades on panels, `paint.shade` and `surface.shade` |
| Sampler averaging rules and canvas depth |  | `sample_cell`, `Canvas::depth_clear`, `Canvas::fragment` with a blend closure and `Canvas::render_with` | `SampleOptions`, `Canvas.depth_clear`, `Canvas.fragment` with `DepthRule`, `CanvasRender` |  | `sdk.reduceCellSamples` with sample options and cell rules, `canvas.depthClear`, `fragment` with a blend callback, `cell` and `render` options |
| Mesh colors, translucent layers, 3D lines, points, light and shaders |  | `MeshData` colors, `Lines`, `Points`, `SpatialLight`, `RasterOptions::layers` and a fragment shade closure | `Mesh` colors, `RasterOptions` layers, `Lines`, `Points`, `Light` and a Python `shade` |  | Mesh vertex and face colors, `decodeOBJ` options, and `rasterize` lines, points, light, layers, composite and a fragment shade callback |
| Mounted model view |  | `Tree::mount_model_view`, `set_model_view` and `model_view_hit` | `Tree.mount_model_view`, `set_model_view` and `model_view_hit` |  | `tree.mountModelView`, `setModelView` and `modelViewHit` |
| JSON scene layer |  | Owned `Scene` with `command`, `advance`, `render`, `info`, `snapshot`, Rust `SceneOp` and named callbacks from `SceneCallback::function` and `SceneCallback::factory` | `argand.scene.Scene` with Python ops (`SceneOp`) and named callbacks (`SceneCallback`) |  | `sdk.createScene` with `command`, `advance`, `render`, `dispatch`, `info`, `help`, `snapshot`, `restore`, TypeScript ops and named paint hook and digits ink callbacks |
| Shaders and 3D models on a graphics processor |  | `Gpu` (feature `gpu`) and `Scene::set_shader_painter` | `argand.gpu.Gpu` and `Scene.set_shader_painter` | `OpenGPU` (component `gpu`) and `Scene.SetShaderPainter` | `scene.setShaderPainter` with the browser's `Painter` from `@arf-io/argand/webgl`, or a `ShaderPainter` of your own |
| Text transitions |  | `Tree::mount_text_effect_view` with pose and schedule closures | `argand.text_effect` |  | Text effect echo trails, every-phase transforms, hue, flatten ink, rounding and mix rules |
| Window presentation, shades and modal stack |  | `ModalLayer` stack, `WindowChrome` and `PanelBackground` shades | `WindowChrome`, `ModalLayer` and `Tree.mount_modal_stack`, panel background shades |  | `tree.mountModalStack`, `pushModal` with backdrop shades, `dismissModal`, and panel background shades. Window chrome via `sdk.raw` |
| Particle programs and cell layers |  | Owned `CellLayer` and `ParticleEmitter` with a `ParticleProgram`. Stepped emitters via `raw` | `ParticleProgram` with `ParticleEmitter`, `CellLayer` | Owned `CellLayer` | `sdk.createCellLayer`, `sdk.mixRgba` and `sdk.flattenGlyph`. Particle programs via `sdk.raw` |
| Camera rigs and backdrops |  | `CameraPose`, `CameraRig`, `FlightPlan` and `render_field` (field layers); `BackdropOptions` with data-only `StarLayer` (`StarStyle`, `StarDrift`) and `CellStars` layers, a flying view (`BackdropOptions::flying`), `render_backdrop`, `backdrop_animates`, `Tree::mount_backdrop` and `set_backdrop`; `Twinkle`, `twinkle_level` and `CellStars::sample`. Callback starfields and cells and paint layers via `raw` | `argand.camera.CameraRig`, `FlightPlan` (steps, cruise, orbit) and `flight_pose`; `argand.backdrop` field layers, data-only `StarLayer` with `StarStyle` and `StarDrift`, `CellStarsLayer`, a flying `BackdropView` and `backdrop_animates`; `argand.twinkle` (`Twinkle`, `twinkle_level`, `CellStars`). Starfield and cell callbacks and paint layers via `argand.raw` | `CameraPose`, `FlightPlan` (steps, cruise, orbit) with `Pose` and `Duration`; `RenderBackdrop`, `Tree.MountBackdrop`, `SetBackdrop` and `BackdropAnimates` for data-only `StarLayer` (`StarStyle`, `StarDrift`) and `CellStars` layers under a flying `BackdropView`; `Twinkle`, `TwinkleLevel` and `CellStars.Sample`. Rigs, field layers and callback starfields via `NativeAPI` | `sdk.spatial.cameraPoseBasis`, `cameraPoseToSpatial`, `cameraPoseOrient`, `wrapDegrees`, `flightPose` and `flightDuration`; `sdk.spatial.renderBackdrop`, `backdropAnimates`, `tree.mountBackdrop` and `setBackdrop` for data-only star and cell-star layers under a flying view; `sdk.twinkleLevel` and `sampleCellStars`. Rigs, field layers and callback starfields via `sdk.raw` |
| Prompt, cursor and status presentation |  | `Tree::mount_prompt` over an owned `Editor` with the stock key map, caret and ink closures, fill, selection and ink paints, ink index steps, fill rows, stars and paint origin, `mount_cursor` | `Tree.mount_prompt` (with fill, selection and ink paints, ink index steps, fill rows, stars, paint origin and bare marks), `mount_cursor` and `mount_status_area` | `Tree.MountPrompt` and `SetPrompt` with flow, rows, tints, fill, selection and ink paints, ink index steps, fill rows, stars, paint origin and bare marks. Labels, chrome, keys, caret and effects via `NativeAPI` | Cursor glyphs, `tree.mountStatusArea`, `postStatus` and `statusRecord`; `tree.mountPrompt` and `setPrompt` with fill, selection and ink paints, ink index steps, fill rows, stars, paint origin and bare marks. The modal editor via `sdk.raw` |
| TDF, TrueType, palettes, cell art and materials |  | `TdfFontSet`, `OutlineFont`, `PaletteSet`, `CellArt` and `Tree::set_material` (index steps, ink and fill composites and effect lists) | `TdfFontSet`, `OutlineFont`, `PaletteSet`, `CellArt` and `Material` (index steps, ink and fill composites and effect lists) | `DecodeANSIArt`, `DecodeTDF`, `DecodeOutlineFont`, `DecodePalettes` and `Tree.SetMaterial` (index steps, ink and fill composites and effect lists) | `sdk.decodeAnsiArt`, `tree.mountCellArt`, `sdk.decodePalettes`, `parseHexColor`, `xtermColor`, `colorToRGBAWith` and `tree.setMaterial` (index steps, ink and fill composites and effect lists). TDF and outline fonts via `sdk.raw` |
| Deterministic math |  | `argand::math` functions and `Math` | `argand.numeric` and `Math` |  | `sdk.math` with the bundled functions and math sources |
| 3D graph layout and view |  | `graph_spatial_layout` with a placement closure. The mounted scene via `raw` | `argand.graph3d.layout`. The mounted view via `argand.raw` |  | `sdk.spatial.layoutGraph3D`. The mounted graph scene via `sdk.raw` |
| Stage widgets |  | `Tree::mount_status_area`, `post_status`, `status_record` and ink closures | `StatusAreaOptions` status areas and `Material` through `Tree.set_material` |  | Box layout `offset`, control `wrap`, block and cell digit faces, plot ink and turn callbacks, and status areas |
| Surface, flow and hull drawing |  | `SurfaceResponse`, `FoamCell`, `FloatSphere`, `angular_wave_sample` and the mounted `SimulationView` | `argand.simulation_view` (surfaces, flows, sinks, floating bodies, emitters). Hulls via `fill` |  | `sdk.spatial.createLayerRaster` and the mounted `tree.mountSimulationView` |

The Rust and Python raw APIs carry the native lifetime and argument
contracts. Rust raw `ARGAND_CHOICE_NONE` is generated as a signed sentinel.
Use `as usize` to obtain the native `SIZE_MAX` value. Convert
`ARGAND_BIDI_REMOVED_LEVEL` to `u8` when passing it to an eight-bit field.

Go and TypeScript retain typed helpers for common operations. Their native
interfaces additionally expose the full function inventory from the linked
public C headers. Go selects graph, spatial, simulation and the host adapter
for its OS from the installed C SDK. TypeScript reports graph, spatial and
simulation from the installed WASI SDK. Its declarations use the DOM
library's WebAssembly and BufferSource types.

### Native calls from Go and TypeScript

Use `NativeAPI()` in Go or `sdk.raw` in TypeScript to inspect function
signatures, constants, type sizes and field offsets. Layouts come from
the compiler that built the package. Array counts, pointers, unions,
records returned by value and microsecond timestamps use the corresponding
C representation for the target.

Allocate temporary records in `WithArena` or `withArena`. Store each
argument in its own slot. For a pointer argument, the slot holds the
target address. A call returning a value allocates its return slot in
the same arena. `Result` and `result` translate `ArgandResult` statuses.
The C headers specify value sizes, optional pointers, borrowed lifetimes
and destruction. Close native objects before freeing any storage they
borrow. Only give native calls live addresses and values that satisfy the
C contract.

Use `Tree.WithNative` in Go or `tree.withNative` in TypeScript to borrow
the managed tree synchronously. Convert a managed parent to a native value,
call a stock mount, and adopt its returned ID into the managed tree.
Adopted nodes work with ordinary removal and can parent managed custom
components when the native mount allows children. Publish and close a
managed tree through its managed API so frame reference lifetimes remain
tracked.

Raw callback registrations provide native function addresses and an
opaque context. Keep the registration live until all native borrowers
are destroyed. Arguments and result slots expire with the synchronous
callback. Use the registration's `TakeErrors` or `takeErrors` after the
originating call to retrieve foreign failures. A Go callback can return
a native `Result` status. A TypeScript callback writes through its
result slot and returns `undefined` synchronously. Returning a promise
reports callback failure to the originating call. Managed custom
components use their typed callback scopes and `CallError` handling.

## Scalar animation on caller time

The five tween entry points evaluate the same native scalar contract.
Supply unsigned local microseconds (`bigint` in TypeScript), finite endpoints,
and the easing and repeat mode. The returned sample owns its value, uneased
progress, leg index, phase and direction. A zero-duration repeating tween
reports `ARGAND_RESULT_INVALID_ARGUMENT` through the binding's native error type.
See [the animation contract](CONTRACTS.md#easing-tween-and-keyframe-sampling)
for timing boundaries and floating-point behavior.

Go and TypeScript also sample easing curves and ordered keyframes,
pause and seek an explicit playback clock, and sample or retarget
critically damped springs. Playback transitions and spring retargets
return a new value. Applications can keep earlier values for future
sampling and feed a playback's elapsed time to a keyframe track or spring.
See [playback](CONTRACTS.md#playback-control) and
[spring semantics](CONTRACTS.md#springs-and-retargeting).

For composed tracks, use `NewTimelineTree` in Go or
`sdk.createTimelineTree` in TypeScript. Both accept nested sequences
and parallel groups with tween, keyframe and seeded random clips.
Track time applies the rational rate, rounds down to the optional clock
quantum, then applies the ordered dwell and skip edits.
[Timeline and track contracts](CONTRACTS.md#timelines-and-track-modifiers)

A track's sampled scalar can drive a path's signed distance. The sampled
position and travel tangent can drive component placement or a custom pose.
Panel pose sampling applies the caller's reduced-motion preference and
keeps the authored target available at every time.
[Path movement](CONTRACTS.md#path-movement)
· [Panel transform contracts](CONTRACTS.md#panel-projection-and-transitions)

Mounted projection borrows managed published frames through the paint
call. It preserves whole glyphs, uses the active component clip, and
assigns each contribution to the mounted component. Remaps receive
copied sample values and run synchronously. Errors preserve the paint
candidate so the component can choose another way to draw.
[Panel projection contract](CONTRACTS.md#panel-projection-and-transitions)

Offscreen compositions use owned frames and captured views. A view
holds its original clip geometry and alpha samples. Batches hold
their source and destination frames through completion, and same-frame
sources sample the pre-call cells. A synchronous owner mapper can
replace each contributing token or fail the batch.
[Offscreen surface contract](CONTRACTS.md#offscreen-surfaces-clipping-and-layers)

The [installed binding replay](../tests/consumer/binding_replay) compares
wide-glyph cell geometry, clock deadlines, keyboard reservation and intents,
publication after callback failures, disposal counts and fine-grained native
tween samples. It checks exact state and integer fields and applies a finite
absolute tolerance to the floating-point samples.

## Ownership and callback failures

- Close owned text and trees using the wrapper's documented teardown
  operation. The Rust wrapper also releases owned values on drop.
- Text cluster spans count UTF-8 bytes. Frame reads return the requested
  cell or grapheme. Frame publications and callback contexts have their
  documented lifetimes.
- Drive time and supply the normalized input. An admitted callback
  failure can carry a delivery report. A failing native focus
  notification can accompany a committed focus change.
- Preserve the notices bundled with the distributable package. The
  TypeScript build takes the selected WASI runtime notices through
  `ARGAND_WASI_NOTICE_DIR` for distribution builds.

The [release verification guide](RELEASES.md) describes how to reproduce
the installed package and cross-language checks.
