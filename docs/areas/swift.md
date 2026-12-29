# Argand in Swift

Your Mac program has a sidebar, a toolbar and very good manners. Give it a storm
at sea, in letters. The `Argand` package has a view that shows a tree or a scene,
for SwiftUI, for AppKit and for UIKit:

```swift
import Argand
import SwiftUI

struct Tide: View {
    @State private var scene = try! ArgandScene(json)
    var body: some View { ArgandPanel(scene) }
}
```

`json` is a scene document: one command, or an array of them
([Declarative scenes](scenes.md)). The view runs the scene's clock, tells it how
many cells there are when the room changes, and hands on the keys, the mouse, the
wheel, an input method and the clipboard. While the picture stands still it does
nothing at all.

Without SwiftUI it is a view like any other:

```swift
let view = ArgandView(source: scene)      // an NSView on the Mac, a UIView on iOS
```

## Add the package

The package is this repository: `Package.swift` lies at its top. In Xcode, File >
Add Package Dependencies; or in a package of your own:

```swift
.package(url: "https://github.com/arf-io/argand", branch: "main"),
// and in the target: .product(name: "Argand", package: "argand")
```

Xcode compiles the C library with your program. There is nothing to install
first: no SDK, no CMake. It needs macOS 13 or iOS 16.

## The types

| Type | What it gives you |
|---|---|
| `ArgandPanel` | The view for SwiftUI: a source, options, and `refused` for what the library said no to |
| `ArgandView` | The view for AppKit and UIKit: `source`, `options`, `refused`, `takeError()`, and `cells`, how many there are |
| `ArgandScene` | A scene: `command` with JSON, `register` for a word of your own that a rule can say, `refusal` in plain words |
| `ArgandTree`, `ArgandComponent`, `ArgandPainter` | A tree with components written in Swift: `measure`, `paint`, `event`, `update` |
| `ArgandSource` | What the view shows. Write one of your own to stand between the view and a scene |
| `CArgand` | The whole C library, for all that has no Swift name yet |

A component written in Swift has no children. For one that lays out others, fill
an `ArgandComponentOps` of `CArgand`.

A button in the scene counts bottles in Swift:

```swift
try scene.register("throw-bottle") { _ in bottles += 1 }
```

## How it draws

Core Graphics draws the cells into a picture in memory, on the processor. Letters
come from the font you choose, and from the system for what that font lacks.
Blocks, sextants, wedges, Braille and lines come from
[`argand_cell_shape`](../../include/argand/cell_shape.h) at whole pixels, so
neighbours meet without a seam. Only the cells that changed are drawn again.

## Options

They can change while the program runs.

| Option | Default | What it does |
|---|---|---|
| `font`, `cell` | the system's fixed-width letters, 13 points | The letters, or a cell in pixels of the screen |
| `size` | as many cells as fit | A fixed number of cells |
| `matte` | black | What is behind everything |
| `tab` | on | Tab goes through what the view draws and on to the next view; off, the view is one step |
| `clipboard` | on | Copy, cut, paste and select all, also from the Edit menu |
| `links` | on | Command and a click opens a link: http, https and mailto |
| `keyRelease` | off | The tree also hears when a key is let go, and knows [which keys are down](keys.md) |
| `wheelScale` | 1 | Rows for a notch of the wheel |
| `motion` | `.system` | As the person chose in the system's settings; or always `.full`, or `.reduced` |
| `viewOnly` | off | Only look: no keys, no mouse |
| `optionIsAlt` | off | Option is Alt, as many terminal programs want it; off, it writes the characters of the keyboard |
| `finger` | `.scrolls` | A finger that drags scrolls, and a tap clicks; `.points` makes the finger the mouse |
| `fingerSize` | 44 | How large each hint of a key, such as "n next", is for a finger, in points, however small it is drawn; 0 is as drawn |
| `name` | "Argand" | What VoiceOver calls it. What it reads is the text on the screen |

A view that is alone in its window keeps Tab and goes round. Beside others it
lets Tab out after its last stop, and Escape, when the scene has no use for it,
goes on to your program.

## Run the example

A slider of SwiftUI moves the tide in the scene, and a button in the scene counts
in SwiftUI:

```sh
swift run ArgandExample
swift run ArgandExample apps/exhibits/signal/scene.json
swift run ArgandExample --picture bay.png
```

The last one takes a picture without showing a window.

## Tests

`swift test`, on a Mac, runs the drawing and the input without a window on the
screen: what a partial update leaves is compared with the whole picture, a quiet
view asks for nothing, and keys, Tab, an input method, the mouse, the wheel, copy
and paste, links and VoiceOver's text each have theirs. The view for UIKit is
compiled for iOS and has no test that runs yet.
`python3 tools/swift_sources.py --check` says whether the package has every
source of the library.
